#include "unciv/logic/map/mapunit/actions/UnitActionsPillage.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit::actions {

namespace {

using models::ruleset::IConstruction;
using models::ruleset::tile::TileImprovement;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::TriggerNotificationCategory;
using models::ruleset::unique::TriggerNotificationIcon;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::stats::Stat;
using models::stats::Stats;
using models::stats::StatUtil;

constexpr float toPercentMultiplier(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

TriggerNotificationAction makeLocationAction(const HexCoord& coord) noexcept {
    return TriggerNotificationAction::makeLocation(TriggerHexCoord(coord.x, coord.y));
}

GameInfo* resolveCivGameInfo(const UnitActionRuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivGameInfo) {
        return mapUnitHooks.getCivGameInfo(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

int resolveGameInfoTurns(const UnitActionRuntimeHooks& hooks, const GameInfo& gameInfo) {
    if (hooks.getGameInfoTurns) {
        return hooks.getGameInfoTurns(gameInfo);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoTurns) {
        return condHooks.getGameInfoTurns(gameInfo);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getGameInfoTurns) {
        if (const auto turns = ctxHooks.getGameInfoTurns(&gameInfo)) {
            return *turns;
        }
    }
    return 0;
}

float resolveCivSpeedModifier(const UnitActionRuntimeHooks& hooks,
                              const civilization::Civilization& civ) {
    if (const GameInfo* gi = resolveCivGameInfo(hooks, civ)) {
        if (hooks.getGameInfoSpeedModifier) {
            return hooks.getGameInfoSpeedModifier(*gi);
        }
        const auto mapUnitHooks = MapUnit::getRuntimeHooks();
        if (mapUnitHooks.getGameInfoSpeedModifier) {
            return mapUnitHooks.getGameInfoSpeedModifier(*gi);
        }
        const auto tileHooks = tile::Tile::getRuntimeHooks();
        if (tileHooks.getGameInfoSpeedModifier) {
            return tileHooks.getGameInfoSpeedModifier(*gi);
        }
        const auto constructionHooks = IConstruction::getRuntimeHooks();
        if (constructionHooks.getGameInfoSpeedModifier) {
            return constructionHooks.getGameInfoSpeedModifier(*gi);
        }
        const auto impHooks = TileImprovement::getRuntimeHooks();
        if (impHooks.getGameInfoSpeedModifier) {
            return impHooks.getGameInfoSpeedModifier(*gi);
        }
        const auto condHooks = Conditionals::getRuntimeHooks();
        if (condHooks.getGameInfoSpeedModifiers) {
            if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gi)) {
                return mods->modifier;
            }
        }
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getSpeedModifier) {
        return triggerHooks.getSpeedModifier(&civ);
    }
    return 1.0f;
}

bool resolveIsCivAtWarWith(const UnitActionRuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const civilization::Civilization& other) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.isCivAtWarWith) {
        return mapUnitHooks.isCivAtWarWith(civ, other);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, other);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivAtWarWith) {
        return triggerHooks.isCivAtWarWith(&civ, &other);
    }
    return false;
}

std::vector<city::City*> resolveCivCities(const UnitActionRuntimeHooks& hooks,
                                          const civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivCities) {
        return mapUnitHooks.getCivCities(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

tile::Tile* resolveCityCenterTile(const UnitActionRuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityCenterTile) {
        return mapUnitHooks.getCityCenterTile(city);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityCenterTile) {
        return tileHooks.getCityCenterTile(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCenterTileOrNull) {
        return ctxHooks.getCityCenterTileOrNull(&city);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityCenterTile) {
        return triggerHooks.getCityCenterTile(&city);
    }
    return nullptr;
}

std::string resolveCityName(const UnitActionRuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityName) {
        return tileHooks.getCityName(city);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityName) {
        return triggerHooks.getCityName(&city);
    }
    return {};
}

void resolveAddCivStat(const UnitActionRuntimeHooks& hooks,
                       civilization::Civilization& civ,
                       Stat stat,
                       int amount) {
    if (hooks.addCivStat) {
        hooks.addCivStat(civ, stat, amount);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addCivStat) {
        triggerHooks.addCivStat(&civ, stat, amount);
        return;
    }
    if (stat == Stat::Gold) {
        if (hooks.addCivGold) {
            hooks.addCivGold(civ, amount);
            return;
        }
        const auto mapUnitHooks = MapUnit::getRuntimeHooks();
        if (mapUnitHooks.addCivGold) {
            mapUnitHooks.addCivGold(civ, amount);
        }
    }
}

void resolveAddCityStat(const UnitActionRuntimeHooks& hooks,
                        city::City& city,
                        Stat stat,
                        int amount) {
    if (hooks.addCityStat) {
        hooks.addCityStat(city, stat, amount);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.addCityStat) {
        tileHooks.addCityStat(city, stat, amount);
    }
}

void resolveUpdateCivResources(const UnitActionRuntimeHooks& hooks,
                               civilization::Civilization& civ) {
    if (hooks.updateCivResources) {
        hooks.updateCivResources(civ);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.updateCivResources) {
        tileHooks.updateCivResources(civ);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.updateCivResources) {
        triggerHooks.updateCivResources(&civ);
    }
}

void resolveAddNotification(const UnitActionRuntimeHooks& hooks,
                            civilization::Civilization& civ,
                            const std::string& text,
                            const std::vector<TriggerNotificationAction>& actions,
                            TriggerNotificationCategory category,
                            const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.addCivNotification) {
        mapUnitHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addNotification) {
        triggerHooks.addNotification(&civ, text, actions, category, icons);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.addCivNotification) {
        std::vector<HexCoord> locations;
        locations.reserve(actions.size());
        for (const auto& act : actions) {
            locations.emplace_back(act.location.x, act.location.y);
        }
        tileHooks.addCivNotification(civ, text, locations, category, icons);
    }
}

} // namespace

std::optional<UnitActionData> UnitActionsPillage::getPillageAction(MapUnit& unit,
                                                                   tile::Tile& tile) {
    const std::optional<std::string> improvementName = tile.getImprovementToPillageName();
    if (unit.isCivilian() || !improvementName.has_value() || tile.getOwner() == unit.civ) {
        return std::nullopt;
    }

    const std::string title = unitActionTypeName(UnitActionType::Pillage) + " [" +
                              *improvementName + "]";
    const UnitActionConfirmation confirmation(
        "Are you sure you want to pillage this [" + *improvementName + "]?", "Pillage");

    UnitActionData::ActionCallback callback;
    if (unit.hasMovement() && canPillage(unit, tile)) {
        MapUnit* unitPtr = &unit;
        tile::Tile* tilePtr = &tile;
        callback = [unitPtr, tilePtr]() {
            const auto execHooks = getUnitActionRuntimeHooks();
            const std::optional<std::string> pillagedOpt = tilePtr->getImprovementToPillageName();
            if (!pillagedOpt.has_value()) {
                return;
            }
            const std::string& pillagedImprovement = *pillagedOpt;
            const bool pillagingImprovement = tilePtr->canPillageTileImprovement();
            const std::string pillageText =
                "An enemy [" + unitPtr->getBaseUnit().name + "] has pillaged our [" +
                pillagedImprovement + "]";
            const std::string icon = "ImprovementIcons/" + pillagedImprovement;
            if (civilization::Civilization* owner = tilePtr->getOwner()) {
                resolveAddNotification(
                    execHooks,
                    *owner,
                    pillageText,
                    {makeLocationAction(tilePtr->position)},
                    TriggerNotificationCategory::War,
                    {icon,
                     std::string(TriggerNotificationIcon::War),
                     unitPtr->getBaseUnit().name});
            }

            pillageLooting(*tilePtr, *unitPtr);
            tilePtr->setPillaged(); // Also triggers reassignPopulation
            if (tilePtr->resource.has_value()) {
                if (civilization::Civilization* owner = tilePtr->getOwner()) {
                    resolveUpdateCivResources(execHooks, *owner); // this might take away a resource
                }
            }

            const bool freePillage =
                unitPtr->hasUnique(UniqueType::NoMovementToPillage, /*checkCivInfoUniques=*/true);
            if (!freePillage) {
                unitPtr->useMovementPoints(1.0f);
            }

            if (pillagingImprovement) { // only Improvements heal HP
                float healAmount = 25.0f;
                unitPtr->forEachMatchingUnique(
                    UniqueType::PercentHealthFromPillaging,
                    /*checkCivInfoUniques=*/true,
                    [&](const Unique& unique) {
                        if (!unique.params.empty()) {
                            if (const auto pct = gdx::str::toFloatOrNull(unique.params[0])) {
                                healAmount *= toPercentMultiplier(*pct);
                            }
                        }
                    });
                unitPtr->healBy(static_cast<int>(healAmount));
            }

            if (const TileImprovement* impToPillage = tilePtr->getImprovementToPillage();
                impToPillage != nullptr &&
                impToPillage->hasUnique(UniqueType::DestroyedWhenPillaged)) {
                tilePtr->removeImprovement();
            }
        };
    }

    return UnitActionData(UnitActionType::Pillage,
                          title,
                          false,
                          std::nullopt,
                          confirmation,
                          std::nullopt,
                          std::move(callback));
}

void UnitActionsPillage::pillageLooting(tile::Tile& tile, MapUnit& unit) {
    const auto hooks = getUnitActionRuntimeHooks();
    const TileImprovement* improvement = tile.getImprovementToPillage();
    if (improvement == nullptr) {
        return;
    }

    city::City* closestCity = nullptr;
    if (unit.civ != nullptr) {
        int bestDistance = std::numeric_limits<int>::max();
        for (city::City* city : resolveCivCities(hooks, *unit.civ)) {
            if (city == nullptr) {
                continue;
            }
            const tile::Tile* centerTile = resolveCityCenterTile(hooks, *city);
            if (centerTile == nullptr) {
                continue;
            }
            const int dist = centerTile->aerialDistanceTo(tile);
            if (closestCity == nullptr || dist < bestDistance) {
                bestDistance = dist;
                closestCity = city;
            }
        }
    }

    // Accumulate the loot
    Stats pillageYield;
    const GameContext& stateForConditionals = unit.cache.state;

    int turns = 0;
    float speedModifier = 1.0f;
    if (unit.civ != nullptr) {
        if (const GameInfo* gi = resolveCivGameInfo(hooks, *unit.civ)) {
            turns = resolveGameInfoTurns(hooks, *gi);
        }
        speedModifier = resolveCivSpeedModifier(hooks, *unit.civ);
    }

    const std::int64_t seed =
        static_cast<std::int64_t>(turns) * static_cast<std::int64_t>(tile.position.hashCode());
    gdx::Random random(seed);

    improvement->forEachMatchingUnique(
        UniqueType::PillageYieldRandom,
        stateForConditionals,
        [&](const Unique& unique) {
            for (const auto& [stat, value] : unique.stats()) {
                Stats yieldsToAdd;
                // Unique text says "approximately [X]", so we add 0..X twice (like 2d12)
                const int bound = static_cast<int>(value + 1.0f);
                const float rolled =
                    bound > 0 ? static_cast<float>(random.nextInt(bound) + random.nextInt(bound))
                              : 0.0f;
                yieldsToAdd.add(stat, rolled);
                if (unique.isModifiedByGameSpeed()) {
                    yieldsToAdd *= speedModifier;
                }
                if (unique.isModifiedByGameProgress() && unit.civ != nullptr) {
                    yieldsToAdd *= unique.getGameProgressModifier(*unit.civ);
                }
                pillageYield.add(yieldsToAdd);
            }
        });

    improvement->forEachMatchingUnique(
        UniqueType::PillageYieldFixed,
        stateForConditionals,
        [&](const Unique& unique) {
            Stats yieldsToAdd = unique.stats();
            if (unique.isModifiedByGameSpeed()) {
                yieldsToAdd *= speedModifier;
            }
            if (unique.isModifiedByGameProgress() && unit.civ != nullptr) {
                yieldsToAdd *= unique.getGameProgressModifier(*unit.civ);
            }
            pillageYield.add(yieldsToAdd);
        });

    // Multiply according to uniques
    unit.forEachMatchingUnique(
        UniqueType::PercentYieldFromPillaging,
        /*checkCivInfoUniques=*/true,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                if (const auto pct = gdx::str::toFloatOrNull(unique.params[0])) {
                    pillageYield *= toPercentMultiplier(*pct);
                }
            }
        });

    // No notification when there is no loot
    if (pillageYield.isEmpty()) {
        return;
    }

    // Distribute the loot and record what went to civ/city for notifications
    Stats globalPillageYield;
    Stats toCityPillageYield;
    for (const auto& [stat, value] : pillageYield) {
        if (StatUtil::hasCivWideField(stat)) {
            if (unit.civ != nullptr) {
                resolveAddCivStat(hooks, *unit.civ, stat, static_cast<int>(value));
            }
            globalPillageYield[stat] += value;
        } else if (closestCity != nullptr) {
            resolveAddCityStat(hooks, *closestCity, stat, static_cast<int>(value));
            toCityPillageYield[stat] += value;
        }
    }

    // Notify the civilization about looted yields
    auto notify = [&](const Stats& lootStats, const std::string& suffix) {
        if (lootStats.isEmpty() || unit.civ == nullptr) {
            return;
        }
        const std::string text = "We have looted [" + lootStats.toStringWithoutIcons() +
                                 "] from a [" + improvement->name + "]" + suffix;
        resolveAddNotification(
            hooks,
            *unit.civ,
            text,
            {makeLocationAction(tile.position)},
            TriggerNotificationCategory::War,
            {"ImprovementIcons/" + improvement->name, std::string(TriggerNotificationIcon::War)});
    };

    const std::string closestCityName =
        closestCity != nullptr ? resolveCityName(hooks, *closestCity) : "null";
    notify(toCityPillageYield, " which has been sent to [" + closestCityName + "]");
    notify(globalPillageYield, "");
}

bool UnitActionsPillage::canPillage(const MapUnit& unit, const tile::Tile& tile) {
    if (unit.isTransported) {
        return false;
    }
    if (!tile.canPillageTile()) {
        return false;
    }
    if (unit.hasUnique(UniqueType::CannotPillage, /*checkCivInfoUniques=*/true)) {
        return false;
    }
    const civilization::Civilization* tileOwner = tile.getOwner();
    // Cannot pillage friendly tiles, just like you cannot attack them - it is an act of war
    if (tileOwner == nullptr) {
        return true;
    }
    if (unit.civ == nullptr) {
        return false;
    }
    const auto hooks = getUnitActionRuntimeHooks();
    return resolveIsCivAtWarWith(hooks, *unit.civ, *tileOwner);
}

} // namespace unciv::logic::map::mapunit::actions
