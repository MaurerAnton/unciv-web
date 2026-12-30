#include "unciv/logic/city/managers/CityTurnManager.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/managers/CityEspionageManager.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::city::managers {

namespace {

using models::ruleset::Building;
using models::ruleset::IConstruction;
using models::ruleset::INonPerpetualConstruction;
using models::ruleset::Ruleset;
using models::ruleset::tile::ResourceType;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;

void runTimedVoid(const City::RuntimeHooks& hooks,
                  std::string_view spanName,
                  const std::function<void()>& body) {
    if (hooks.timeThis) {
        hooks.timeThis(spanName, body);
        return;
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.timeThis) {
        tileHooks.timeThis(spanName, body);
        return;
    }
    const auto uniqueHooks = Unique::getRuntimeHooks();
    if (uniqueHooks.timeThis) {
        uniqueHooks.timeThis(spanName, body);
        return;
    }
    body();
}

int parseIntStrict(std::string_view text) {
    const std::string s(text);
    return std::stoi(s);
}

GameInfo* resolveCivGameInfo(const City::RuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    return nullptr;
}

std::vector<City*> resolveCivCities(const City::RuntimeHooks& hooks,
                                    const civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    return {};
}

GameContext resolveCivState(const City::RuntimeHooks& hooks,
                            const civilization::Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    return GameContext(&const_cast<civilization::Civilization&>(civ));
}

void resolveForEachCivMatchingUnique(
    const City::RuntimeHooks& hooks,
    const civilization::Civilization& civ,
    UniqueType uniqueType,
    const GameContext& gameContext,
    const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    if (hooks.getCivMatchingUniques) {
        for (const Unique* u : hooks.getCivMatchingUniques(civ, uniqueType, gameContext)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
    }
}

} // namespace

// ============================================================================
// CityTurnManager
// ============================================================================

City& CityTurnManager::getCity() {
    if (city == nullptr) {
        throw std::logic_error("CityTurnManager::city is not initialized");
    }
    return *city;
}

const City& CityTurnManager::getCity() const {
    if (city == nullptr) {
        throw std::logic_error("CityTurnManager::city is not initialized");
    }
    return *city;
}

void CityTurnManager::startTurn() {
    City& c = getCity();
    const std::shared_ptr<City> cityGuard = c.weak_from_this().lock();
    const auto hooks = City::getRuntimeHooks();

    runTimedVoid(hooks, "CityTurnManager.startTurn", [&]() {
        c.clearCaches();

        for (const auto& supply : c.getResourcesGeneratedByCity()) {
            if (supply.resource.isStockpiled() &&
                supply.resource.isCityWide()) {
                c.gainStockpiledResource(supply.resource, supply.amount);
            }
        }

        const auto turnStartUniques =
            c.getTriggeredUniques(UniqueType::TriggerUponTurnStart, false);
        for (const Unique* unique : turnStartUniques) {
            if (unique != nullptr) {
                UniqueTriggerActivation::triggerUnique(*unique, c);
            }
        }

        // Construct units at the beginning of the turn so they are not spawned vulnerable.
        c.cityConstructions.constructIfEnough();

        c.tryUpdateRoadStatus();
        c.attackedThisTurn = false;

        // Intentional ordering: you get a turn without WLTKD even if you already have the next resource.
        // Also resolve end of resistance before updating citizens.
        if (!c.hasFlag(CityFlags::WeLoveTheKing)) {
            tryWeLoveTheKing();
        }
        nextTurnFlags();

        const bool civIsAI = c.civ != nullptr && hooks.isCivAI && hooks.isCivAI(*c.civ);
        if (c.isPuppet) {
            c.setCityFocus(CityFocus::GoldFocus);
            c.reassignAllPopulation();
        } else if (c.shouldReassignPopulation || civIsAI) {
            if (civIsAI) {
                c.setCityFocus(chooseCityFocus());
            }
            c.reassignPopulation(); // Includes cityStats.update().
        } else {
            c.cityStats.update();
        }

        // Seed resource demand countdown.
        if (c.demandedResource.empty() && !c.hasFlag(CityFlags::ResourceDemand)) {
            setWltkResourceDemandCooldown(true);
        }
    });
}

CityFocus CityTurnManager::chooseCityFocus() const {
    const City& c = getCity();
    // Small cities focus on growing, following Vox Populi.
    if (c.population.population <= 3) {
        return CityFocus::NoFocus;
    }
    const IConstruction& construction = c.cityConstructions.getCurrentConstruction();
    // Focus citizens on production while building a world wonder or spaceship part.
    if (const auto* building = dynamic_cast<const Building*>(&construction);
        building != nullptr && building->type() == Building::BuildingType::Wonder) {
        return CityFocus::ProductionFocus;
    }
    if (const auto* nonPerp = dynamic_cast<const INonPerpetualConstruction*>(&construction);
        nonPerp != nullptr && nonPerp->hasUnique(UniqueType::SpaceshipPart)) {
        return CityFocus::ProductionFocus;
    }
    return CityFocus::NoFocus;
}

void CityTurnManager::setWltkResourceDemandCooldown(bool isNewCity) {
    City& c = getCity();
    auto rng = c.state.stateBasedRandom("CityTurnManager.setWltkResourceDemandCooldown");
    // Demand a new resource in ~20 turns on Standard speed.
    int duration = 15 + rng.nextInt(10);
    if (isNewCity && c.isCapital()) {
        duration += 10;
    }
    c.setFlag(CityFlags::ResourceDemand, duration, true);
}

void CityTurnManager::tryWeLoveTheKing() {
    City& c = getCity();
    if (c.demandedResource.empty()) {
        return;
    }
    if (c.getAvailableResourceAmount(c.demandedResource) <= 0) {
        return;
    }

    const auto hooks = City::getRuntimeHooks();
    float speedModifier = 1.0f;
    if (c.civ != nullptr) {
        if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, *c.civ);
            gameInfo != nullptr && hooks.getGameInfoSpeed) {
            if (const auto* speed = hooks.getGameInfoSpeed(*gameInfo); speed != nullptr) {
                speedModifier = speed->modifier;
            }
        }
    }

    // Manually adjust with game speed because of the +1 at the end
    // (+1 because it will be decremented by 1 in the same startTurn()).
    const int duration = static_cast<int>(std::lround(20.0f * speedModifier)) + 1;
    c.setFlag(CityFlags::WeLoveTheKing, duration);
    // Prevent ResourceDemand from expiring mid-celebration and overwriting demandedResource.
    c.removeFlag(CityFlags::ResourceDemand);

    if (c.civ != nullptr && hooks.addCivNotification) {
        hooks.addCivNotification(
            *c.civ,
            "Because they have [" + c.demandedResource + "], the citizens of [" + c.name +
                "] are celebrating We Love The King Day!",
            civilization::CityAction::withLocation(c),
            civilization::NotificationCategory::General,
            {civilization::NotificationIcon::City, civilization::NotificationIcon::Happiness});
    }
}

void CityTurnManager::nextTurnFlags() {
    City& c = getCity();
    const auto hooks = City::getRuntimeHooks();
    const std::vector<std::string> flagKeys = c.flagsCountdown.keys();

    for (const std::string& flag : flagKeys) {
        int* remaining = c.flagsCountdown.getPtr(flag);
        if (remaining == nullptr) {
            continue;
        }
        if (*remaining > 0) {
            *remaining -= 1;
        }

        if (*remaining == 0) {
            c.flagsCountdown.erase(flag);

            if (flag == cityFlagsName(CityFlags::ResourceDemand)) {
                // WLTKD end already demands the next resource; demanding while celebrating
                // overwrites demandedResource and mislabels the active celebration in UI.
                if (!c.hasFlag(CityFlags::WeLoveTheKing)) {
                    demandNewResource();
                }
            } else if (flag == cityFlagsName(CityFlags::WeLoveTheKing)) {
                if (c.civ != nullptr && hooks.addCivNotification) {
                    hooks.addCivNotification(
                        *c.civ,
                        "We Love The King Day in [" + c.name + "] has ended.",
                        civilization::CityAction::withLocation(c),
                        civilization::NotificationCategory::General,
                        {civilization::NotificationIcon::City});
                }
                demandNewResource();
            } else if (flag == cityFlagsName(CityFlags::Resistance)) {
                c.shouldReassignPopulation = true;
                if (c.civ != nullptr && hooks.addCivNotification) {
                    hooks.addCivNotification(
                        *c.civ,
                        "The resistance in [" + c.name + "] has ended!",
                        civilization::CityAction::withLocation(c),
                        civilization::NotificationCategory::General,
                        {"StatIcons/Resistance"});
                }
            }
        }
    }
}

void CityTurnManager::demandNewResource() {
    City& c = getCity();
    const Ruleset* ruleset = c.getRulesetOrNull();
    if (ruleset == nullptr || c.tileMap == nullptr || c.getCenterTileOrNull() == nullptr) {
        return;
    }

    const auto hooks = City::getRuntimeHooks();
    auto rng = c.state.stateBasedRandom("CityTurnManager.demandNewResource");

    const auto& mapResources = c.tileMap->resourceObjects();
    const auto nearbyTiles = c.getCenterTile().getTilesInDistance(c.getWorkRange());

    std::vector<const TileResource*> candidates;
    for (const auto& [resName, res] : ruleset->tileResources) {
        (void)resName;
        if (res.resourceType != ResourceType::Luxury) {
            continue; // Must be luxury.
        }
        if (res.hasUnique(UniqueType::CityStateOnlyResource)) {
            continue; // Not a city-state-only resource (e.g., Jewelry).
        }
        if (res.name == c.demandedResource) {
            continue; // Not the same as last time.
        }
        if (!mapResources.contains(&res)) {
            continue; // Must exist somewhere on the map.
        }
        const bool inCityRadius = std::any_of(
            nearbyTiles.begin(),
            nearbyTiles.end(),
            [&res](const map::tile::Tile* nearTile) {
                return nearTile != nullptr && nearTile->tileResource() == &res;
            });
        if (inCityRadius) {
            continue; // Not in this city's work radius.
        }
        candidates.push_back(&res);
    }

    std::vector<const TileResource*> missingResources;
    for (const TileResource* candidate : candidates) {
        const bool civHas =
            c.civ != nullptr && hooks.civHasResource && hooks.civHasResource(*c.civ, *candidate);
        if (!civHas) {
            missingResources.push_back(candidate);
        }
    }

    if (missingResources.empty()) {
        // Civ already owns all candidate luxuries; pick a random candidate for next turn's WLTKD.
        if (candidates.empty()) {
            c.demandedResource.clear();
        } else {
            const auto idx = static_cast<std::size_t>(
                rng.nextInt(static_cast<int>(candidates.size())));
            c.demandedResource = candidates[idx]->name;
        }
        return; // Triggering WLTKD happens in tryWeLoveTheKing() on the next turn.
    }

    const auto chosenIdx = static_cast<std::size_t>(
        rng.nextInt(static_cast<int>(missingResources.size())));
    const TileResource* chosenResource = missingResources[chosenIdx];

    c.demandedResource = chosenResource != nullptr ? chosenResource->name : std::string{};
    setWltkResourceDemandCooldown(false);

    if (!c.demandedResource.empty() && c.civ != nullptr && hooks.addCivNotification) {
        hooks.addCivNotification(
            *c.civ,
            "[" + c.name + "] demands [" + c.demandedResource + "]!",
            {std::make_shared<civilization::LocationAction>(c.location),
             std::make_shared<civilization::OverviewAction>(
                 civilization::EmpireOverviewCategories::Resources)},
            civilization::NotificationCategory::General,
            {civilization::NotificationIcon::City, "ResourceIcons/" + c.demandedResource});
    }
}

void CityTurnManager::endTurn() {
    City& c = getCity();
    const std::shared_ptr<City> cityGuard = c.weak_from_this().lock();
    const auto hooks = City::getRuntimeHooks();

    runTimedVoid(hooks, "CityTurnManager.endTurn", [&]() {
        const auto turnEndUniques =
            c.getTriggeredUniques(UniqueType::TriggerUponTurnEnd, false);
        for (const Unique* unique : turnEndUniques) {
            if (unique != nullptr) {
                UniqueTriggerActivation::triggerUnique(*unique, c);
            }
        }

        const models::stats::Stats& stats = c.cityStats.currentCityStats;

        c.cityConstructions.endTurn(stats);
        c.expansion.nextTurn(stats.culture);

        if (c.isBeingRazed) {
            int removedPopulation = 1;
            if (c.civ != nullptr) {
                const GameContext civState = resolveCivState(hooks, *c.civ);
                resolveForEachCivMatchingUnique(
                    hooks,
                    *c.civ,
                    UniqueType::CitiesAreRazedXTimesFaster,
                    civState,
                    [&](const Unique& unique) {
                        if (!unique.params.empty()) {
                            removedPopulation += parseIntStrict(unique.params[0]) - 1;
                        }
                    });
            }

            if (c.population.population <= removedPopulation) {
                c.espionage.removeAllPresentSpies(SpyFleeReason::Other);
                if (c.civ != nullptr && hooks.addCivNotification) {
                    hooks.addCivNotification(
                        *c.civ,
                        "[" + c.name + "] has been razed to the ground!",
                        {std::make_shared<civilization::LocationAction>(c.location)},
                        civilization::NotificationCategory::General,
                        {"OtherIcons/Fire"});
                }
                c.destroyCity();
            } else {
                // Not razed yet: shrink population and cap granary surplus below new growth threshold.
                c.population.addPopulation(-removedPopulation);
                const int foodToNext = c.population.getFoodToNextPopulation();
                if (c.population.foodStored >= foodToNext) {
                    c.population.foodStored = foodToNext - 1;
                }
            }
        } else {
            c.population.nextTurn(c.foodForNextTurn());
        }

        // Runs after population change since population affects follower counts.
        if (c.civ != nullptr) {
            if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, *c.civ);
                gameInfo != nullptr && hooks.isGameInfoReligionEnabled &&
                hooks.isGameInfoReligionEnabled(*gameInfo)) {
                c.religion.endTurn();
            }
        }

        // Check whether city still belongs to civ (was not destroyed).
        bool cityStillAlive = false;
        if (c.civ != nullptr) {
            for (const City* owned : resolveCivCities(hooks, *c.civ)) {
                if (owned == &c) {
                    cityStillAlive = true;
                    break;
                }
            }
        }
        if (cityStillAlive) {
            c.health = std::min(c.health + 20, c.getMaxHealth());
            c.population.unassignExtraPopulation();
        }

        c.clearCaches();
    });
}

} // namespace unciv::logic::city::managers
