#include "unciv/logic/city/managers/CityConquestFunctions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityFocus.hpp"
#include "unciv/logic/city/managers/CityEspionageManager.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::city::managers {

namespace {

using models::ruleset::Building;
using models::ruleset::Speed;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;

constexpr const char* kOpenBordersOffer = "Open Borders";
constexpr const char* kPeaceTreatyOffer = "Peace Treaty";
constexpr const char* kModCapturedOurCities = "CapturedOurCities";
constexpr const char* kModSharedEnemy = "SharedEnemy";
constexpr const char* kModWarMongerer = "WarMongerer";
constexpr const char* kModLiberatedCity = "LiberatedCity";

float toPercentMultiplier(std::string_view percentParam) {
    const std::string s(percentParam);
    return 1.0f + std::stof(s) / 100.0f;
}

int parseIntStrict(std::string_view text) {
    const std::string s(text);
    return std::stoi(s);
}

std::int64_t initialRandomSeedForCity(const City* cityPtr) noexcept {
    if (cityPtr == nullptr) {
        return 0;
    }
    if (const map::tile::Tile* center = cityPtr->getCenterTileOrNull(); center != nullptr) {
        return static_cast<std::int64_t>(center->position.hashCode());
    }
    return static_cast<std::int64_t>(cityPtr->location.hashCode());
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
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    return nullptr;
}

std::string resolveCivId(const City::RuntimeHooks& hooks,
                         const civilization::Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    return {};
}

std::string resolveCivName(const City::RuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    return resolveCivId(hooks, civ);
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

bool resolveIsCivMajor(const City::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.isCivMajor) {
        return unitHooks.isCivMajor(civ);
    }
    return false;
}

bool resolveIsCivDefeated(const City::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.isCivDefeated) {
        return hooks.isCivDefeated(civ);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.isCivDefeated) {
        return unitHooks.isCivDefeated(civ);
    }
    return false;
}

bool resolveIsCivAtWarWith(const City::RuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, otherCiv);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, otherCiv);
    }
    return false;
}

GameContext resolveCivState(const City::RuntimeHooks& hooks,
                            const civilization::Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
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

std::shared_ptr<City> obtainCitySharedHandle(City& c) {
    try {
        return c.shared_from_this();
    } catch (const std::bad_weak_ptr&) {
        return std::shared_ptr<City>(&c, [](City*) {});
    }
}

} // namespace

// ============================================================================
// CityConquestFunctions lifecycle
// ============================================================================

CityConquestFunctions::CityConquestFunctions(City& cityRef)
    : city(&cityRef), tileBasedRandom_(initialRandomSeedForCity(&cityRef)) {}

CityConquestFunctions::CityConquestFunctions(City* cityPtr)
    : city(cityPtr), tileBasedRandom_(initialRandomSeedForCity(cityPtr)) {}

City& CityConquestFunctions::getCity() {
    if (city == nullptr) {
        throw std::logic_error("CityConquestFunctions::city is not initialized");
    }
    return *city;
}

const City& CityConquestFunctions::getCity() const {
    if (city == nullptr) {
        throw std::logic_error("CityConquestFunctions::city is not initialized");
    }
    return *city;
}

// ============================================================================
// Conquest & transfer calculations
// ============================================================================

int CityConquestFunctions::getGoldForCapturingCity(
    const civilization::Civilization& conqueringCiv) const {
    const City& c = getCity();
    const auto hooks = City::getRuntimeHooks();

    const int baseGold = 20 + 10 * c.population.population + tileBasedRandom_.nextInt(40);
    int gameTurns = 0;
    if (c.civ != nullptr) {
        if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, *c.civ);
            gameInfo != nullptr && hooks.getGameInfoTurns) {
            gameTurns = hooks.getGameInfoTurns(*gameInfo);
        }
    }
    const float turnModifier =
        static_cast<float>(std::max(0, std::min(50, gameTurns - c.turnAcquired))) / 50.0f;

    float cityModifier = 1.0f;
    c.forEachMatchingUnique(UniqueType::GoldFromCapturingCity, c.state, [&](const Unique& unique) {
        if (!unique.params.empty()) {
            cityModifier *= toPercentMultiplier(unique.params[0]);
        }
    });

    float conqueringCivModifier = 1.0f;
    const GameContext conqueringState = resolveCivState(hooks, conqueringCiv);
    resolveForEachCivMatchingUnique(
        hooks,
        conqueringCiv,
        UniqueType::GoldFromEncampmentsAndCities,
        conqueringState,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                conqueringCivModifier *= toPercentMultiplier(unique.params[0]);
            }
        });

    const float goldPlundered =
        static_cast<float>(baseGold) * turnModifier * cityModifier * conqueringCivModifier;
    return static_cast<int>(goldPlundered);
}

void CityConquestFunctions::destroyBuildingsOnCapture() {
    City& c = getCity();
    for (const Building* building : c.cityConstructions.getBuiltBuildings()) {
        if (building == nullptr) {
            continue;
        }
        if (building->hasUnique(UniqueType::NotDestroyedWhenCityCaptured) ||
            building->type() == Building::BuildingType::Wonder) {
            continue;
        }
        // Palace needs to stay just a bit longer so moveToCiv is not confused.
        if (building->hasUnique(UniqueType::IndicatesCapital, c.state)) {
            continue;
        }
        // Will move to the civ's new capital.
        if (building->hasUnique(UniqueType::MovesToNewCapital, c.state)) {
            continue;
        }
        if (building->hasUnique(UniqueType::DestroyedWhenCityCaptured)) {
            c.cityConstructions.removeBuilding(*building);
        } else if (tileBasedRandom_.nextInt(100) < 34) {
            // Regular buildings have a 34% chance of removal.
            c.cityConstructions.removeBuilding(*building);
        }
    }
}

void CityConquestFunctions::removeAutoPromotion() {
    City& c = getCity();
    c.unitShouldUseSavedPromotion.clear();
    c.unitToPromotions.clear();
}

void CityConquestFunctions::removeBuildingsOnMoveToCiv() {
    City& c = getCity();
    const auto hooks = City::getRuntimeHooks();

    // Remove all buildings provided for free to this city.
    if (c.civ != nullptr && hooks.getCivFreeBuildingNames) {
        for (const std::string& buildingName : hooks.getCivFreeBuildingNames(*c.civ, c)) {
            c.cityConstructions.removeBuilding(buildingName);
        }
    }
    c.cityConstructions.freeBuildingsProvidedFromThisCity.clear();

    const std::vector<City*> civCities =
        c.civ != nullptr ? resolveCivCities(hooks, *c.civ) : std::vector<City*>{};

    for (const Building* building : c.cityConstructions.getBuiltBuildings()) {
        if (building == nullptr) {
            continue;
        }
        // Remove national wonders unless explicitly protected.
        if (building->type() == Building::BuildingType::NationalWonder &&
            !building->hasUnique(UniqueType::NotDestroyedWhenCityCaptured)) {
            c.cityConstructions.removeBuilding(*building);
        }

        // Check if we exceed MaxNumberBuildable for any buildings.
        building->forEachMatchingUnique(
            UniqueType::MaxNumberBuildable,
            GameContext::emptyState(),
            [&](const Unique& unique) {
                if (unique.params.empty()) {
                    return;
                }
                const int limit = parseIntStrict(unique.params[0]);
                int count = 0;
                for (const City* otherCity : civCities) {
                    if (otherCity != nullptr &&
                        (otherCity->cityConstructions.containsBuildingOrEquivalent(building->name) ||
                         otherCity->cityConstructions.isBeingConstructedOrEnqueued(
                             building->name))) {
                        ++count;
                    }
                }
                if (count >= limit) {
                    // Destroy in new city even if currently constructing in own cities.
                    c.cityConstructions.removeBuilding(*building);
                }
            });
    }
}

void CityConquestFunctions::conquerCity(civilization::Civilization& conqueringCiv,
                                        civilization::Civilization& conqueredCiv,
                                        civilization::Civilization& receivingCiv) {
    City& c = getCity();
    const auto hooks = City::getRuntimeHooks();

    c.espionage.removeAllPresentSpies(SpyFleeReason::CityCaptured);

    // Gain gold for plundering city.
    const int goldPlundered = getGoldForCapturingCity(conqueringCiv);
    if (hooks.addCivGold) {
        hooks.addCivGold(conqueringCiv, goldPlundered);
    }
    if (hooks.addCivNotification) {
        const map::HexCoord notifPos =
            c.getCenterTileOrNull() != nullptr ? c.getCenterTile().position : c.location;
        hooks.addCivNotification(
            conqueringCiv,
            "Received [" + std::to_string(goldPlundered) + "] Gold for capturing [" + c.name + "]",
            {std::make_shared<civilization::LocationAction>(notifPos)},
            civilization::NotificationCategory::General,
            {civilization::NotificationIcon::Gold});
    }

    const bool reconqueredCityWhileStillInResistance =
        c.previousOwner == resolveCivId(hooks, receivingCiv) && c.isInResistance();

    destroyBuildingsOnCapture();

    c.moveToCiv(receivingCiv);

    if (hooks.battleDestroyIfDefeated) {
        hooks.battleDestroyIfDefeated(conqueredCiv, conqueringCiv, c.location);
    }

    c.health = c.getMaxHealth() / 2;
    c.avoidGrowth = false;
    c.setCityFocus(CityFocus::NoFocus);
    // Keep half the population, rounded down, at least 1 (Civ V CITY_CAPTURE_POPULATION_PERCENT = 50).
    if (c.population.population > 1) {
        c.population.addPopulation(-c.population.population +
                                   std::max(1, c.population.population / 2));
    }
    c.reassignAllPopulation();

    if (!reconqueredCityWhileStillInResistance && c.getFoundingCivObject() != &receivingCiv) {
        // Add resistance (applies even when puppeting).
        c.setFlag(CityFlags::Resistance, c.population.population);
    } else {
        // Reconquering or liberating a city in resistance eliminates resistance.
        c.removeFlag(CityFlags::Resistance);
    }

    if (hooks.forEachCivTriggeredUnique) {
        const GameContext conqueredContext(&conqueredCiv);
        hooks.forEachCivTriggeredUnique(
            conqueredCiv,
            UniqueType::TriggerUponLosingCity,
            conqueredContext,
            {},
            false,
            [&](const Unique& unique) {
                UniqueTriggerActivation::triggerUnique(unique, conqueredCiv);
            });
    }
}

void CityConquestFunctions::puppetCity(civilization::Civilization& conqueringCiv) {
    City& c = getCity();
    if (c.civ == nullptr) {
        return;
    }
    civilization::Civilization& oldCiv = *c.civ;

    // Must run before moving the city to the conquering civ so repercussions are checked properly.
    diplomaticRepercussionsForConqueringCity(oldCiv, conqueringCiv);

    conquerCity(conqueringCiv, oldCiv, conqueringCiv);
    makePuppet();
    c.cityStats.update();
}

void CityConquestFunctions::makePuppet() {
    City& c = getCity();
    c.isPuppet = true;
    // The city could be producing something that puppets shouldn't, like units.
    c.cityConstructions.removeAll();
}

void CityConquestFunctions::annexCity() {
    City& c = getCity();
    const auto hooks = City::getRuntimeHooks();
    c.isPuppet = false;
    if (!c.isInResistance()) {
        c.shouldReassignPopulation = true;
    }
    c.avoidGrowth = false;
    c.setCityFocus(CityFocus::NoFocus);
    c.cityStats.update();
    if (hooks.setUpdateWorldOnNextRender) {
        hooks.setUpdateWorldOnNextRender();
    }
}

void CityConquestFunctions::diplomaticRepercussionsForConqueringCity(
    civilization::Civilization& oldCiv,
    civilization::Civilization& conqueringCiv) {
    City& c = getCity();
    const auto hooks = City::getRuntimeHooks();

    const int currentPopulation = c.population.population;
    int totalOldCivPopulation = 0;
    for (const City* oldCity : resolveCivCities(hooks, oldCiv)) {
        if (oldCity != nullptr) {
            totalOldCivPopulation += oldCity->population.population;
        }
    }
    const float percentageOfCivPopulationInThatCity =
        totalOldCivPopulation > 0
            ? static_cast<float>(currentPopulation) * 100.0f /
                  static_cast<float>(totalOldCivPopulation)
            : 100.0f;
    const float aggroGenerated =
        10.0f + static_cast<float>(std::lround(percentageOfCivPopulationInThatCity));

    // Guard against conquering a city without having met its owner yet.
    if (hooks.civKnowsCiv && !hooks.civKnowsCiv(conqueringCiv, oldCiv)) {
        if (hooks.makeCivilizationsMeet) {
            hooks.makeCivilizationsMeet(conqueringCiv, oldCiv);
        }
    }

    // Civ V awards no warmongering for retaking a city one founded.
    const bool retaking = (c.getFoundingCivObject() == &conqueringCiv);
    if (!retaking && hooks.addDiplomacyModifier) {
        hooks.addDiplomacyModifier(oldCiv, conqueringCiv, kModCapturedOurCities, -aggroGenerated);
    }

    if (hooks.getCivKnownCivs && hooks.addDiplomacyModifier) {
        for (civilization::Civilization* thirdPartyCiv : hooks.getCivKnownCivs(conqueringCiv)) {
            if (thirdPartyCiv == nullptr || !resolveIsCivMajor(hooks, *thirdPartyCiv)) {
                continue;
            }
            const float aggroGeneratedForOtherCivs =
                static_cast<float>(std::lround(aggroGenerated / 10.0f));
            if (resolveIsCivAtWarWith(hooks, *thirdPartyCiv, oldCiv)) {
                // Shared enemies appreciate the conquest.
                hooks.addDiplomacyModifier(
                    *thirdPartyCiv, conqueringCiv, kModSharedEnemy, aggroGeneratedForOtherCivs);
            } else if (!retaking) {
                hooks.addDiplomacyModifier(
                    *thirdPartyCiv, conqueringCiv, kModWarMongerer, -aggroGeneratedForOtherCivs);
            }
        }
    }
}

void CityConquestFunctions::liberateCity(civilization::Civilization& conqueringCiv) {
    City& c = getCity();
    civilization::Civilization* foundingCivPtr = c.getFoundingCivObject();
    if (foundingCivPtr == nullptr) {
        // Should never happen, fall back to puppeting and annexing.
        puppetCity(conqueringCiv);
        annexCity();
        return;
    }
    if (c.civ == nullptr) {
        return;
    }

    const auto hooks = City::getRuntimeHooks();
    civilization::Civilization& foundingCiv = *foundingCivPtr;
    civilization::Civilization& oldCiv = *c.civ;

    diplomaticRepercussionsForLiberatingCity(conqueringCiv, oldCiv);

    conquerCity(conqueringCiv, oldCiv, foundingCiv);

    if (resolveCivCities(hooks, foundingCiv).size() == 1) {
        // Resurrection!
        if (hooks.getCivCapitalCityIndicator) {
            if (const Building* capitalCityIndicator =
                    hooks.getCivCapitalCityIndicator(conqueringCiv, &c);
                capitalCityIndicator != nullptr) {
                c.cityConstructions.addBuilding(*capitalCityIndicator);
            }
        }

        if (const GameInfo* gameInfo =
                c.civ != nullptr ? resolveCivGameInfo(hooks, *c.civ) : nullptr;
            gameInfo != nullptr && hooks.getGameInfoCivilizations && hooks.addCivNotification) {
            const std::string conqueringName = resolveCivName(hooks, conqueringCiv);
            const std::string foundingName = resolveCivName(hooks, foundingCiv);

            for (civilization::Civilization* observerCiv :
                 hooks.getGameInfoCivilizations(*gameInfo)) {
                if (observerCiv == nullptr || observerCiv == &foundingCiv ||
                    observerCiv == &conqueringCiv) {
                    continue;
                }
                const bool knowsConqueror =
                    hooks.civKnowsCiv && hooks.civKnowsCiv(*observerCiv, conqueringCiv);
                const bool knowsFounder =
                    hooks.civKnowsCiv && hooks.civKnowsCiv(*observerCiv, foundingCiv);

                if (knowsConqueror && knowsFounder) {
                    hooks.addCivNotification(
                        *observerCiv,
                        "[" + conqueringName + "] has liberated [" + foundingName + "]",
                        {},
                        civilization::NotificationCategory::Diplomacy,
                        {foundingName, civilization::NotificationIcon::Diplomacy, conqueringName});
                } else if (knowsConqueror && !knowsFounder) {
                    hooks.addCivNotification(
                        *observerCiv,
                        "[" + conqueringName + "] has liberated [an unknown civilization]",
                        {},
                        civilization::NotificationCategory::Diplomacy,
                        {civilization::NotificationIcon::Diplomacy, conqueringName});
                } else if (!knowsConqueror && knowsFounder) {
                    hooks.addCivNotification(
                        *observerCiv,
                        "[An unknown civilization] has liberated [" + foundingName + "]",
                        {},
                        civilization::NotificationCategory::Diplomacy,
                        {civilization::NotificationIcon::Diplomacy, foundingName});
                }
            }
        }
    }

    c.isPuppet = false;
    c.cityStats.update();

    // Move units out of the city when liberated.
    if (map::tile::Tile* center = c.getCenterTileOrNull(); center != nullptr) {
        const auto centerUnits = center->getUnits();
        for (map::mapunit::MapUnit* unit : centerUnits) {
            if (unit != nullptr) {
                unit->movement.teleportToClosestMoveableTile();
            }
        }
    }
    std::vector<map::mapunit::MapUnit*> allCityTileUnits;
    for (const map::tile::Tile* tile : c.getTiles()) {
        if (tile == nullptr) {
            continue;
        }
        auto tileUnits = tile->getUnits();
        allCityTileUnits.insert(allCityTileUnits.end(), tileUnits.begin(), tileUnits.end());
    }
    for (map::mapunit::MapUnit* unit : allCityTileUnits) {
        if (unit != nullptr && unit->currentTile != nullptr &&
            !unit->movement.canPassThrough(*unit->currentTile)) {
            unit->movement.teleportToClosestMoveableTile();
        }
    }
}

void CityConquestFunctions::diplomaticRepercussionsForLiberatingCity(
    civilization::Civilization& conqueringCiv,
    civilization::Civilization& conqueredCiv) {
    City& c = getCity();
    civilization::Civilization* foundingCivPtr = c.getFoundingCivObject();
    if (foundingCivPtr == nullptr) {
        return;
    }
    civilization::Civilization& foundingCiv = *foundingCivPtr;
    const auto hooks = City::getRuntimeHooks();

    int foundingCivPop = 0;
    for (const City* fc : resolveCivCities(hooks, foundingCiv)) {
        if (fc != nullptr) {
            foundingCivPop += fc->population.population;
        }
    }
    const int denomPop = foundingCivPop + c.population.population;
    const float percentageOfCivPopulationInThatCity =
        denomPop > 0 ? static_cast<float>(c.population.population) * 100.0f /
                           static_cast<float>(denomPop)
                     : 100.0f;
    const float respectForLiberatingOurCity =
        10.0f + static_cast<float>(std::lround(percentageOfCivPopulationInThatCity));

    const GameInfo* conqueringGameInfo = resolveCivGameInfo(hooks, conqueringCiv);
    const Speed defaultSpeed;
    const Speed* speedPtr =
        (conqueringGameInfo != nullptr && hooks.getGameInfoSpeed)
            ? hooks.getGameInfoSpeed(*conqueringGameInfo)
            : nullptr;
    const Speed& speed = speedPtr != nullptr ? *speedPtr : defaultSpeed;

    if (resolveIsCivMajor(hooks, foundingCiv)) {
        if (resolveIsCivDefeated(hooks, foundingCiv)) {
            // Resurrected major civ: make peace on war entries and clear all flags/modifiers on both sides.
            if (hooks.resetResurrectedCivDiplomacy) {
                hooks.resetResurrectedCivDiplomacy(foundingCiv);
            }
        }

        // Establish diplomatic relations if not yet met and award positive modifier.
        if (hooks.addDiplomacyModifierOrMeet) {
            hooks.addDiplomacyModifierOrMeet(
                foundingCiv, conqueringCiv, kModCapturedOurCities, respectForLiberatingOurCity);
        } else if (hooks.addDiplomacyModifier) {
            if (hooks.civKnowsCiv && !hooks.civKnowsCiv(foundingCiv, conqueringCiv) &&
                hooks.makeCivilizationsMeet) {
                hooks.makeCivilizationsMeet(foundingCiv, conqueringCiv);
            }
            hooks.addDiplomacyModifier(
                foundingCiv, conqueringCiv, kModCapturedOurCities, respectForLiberatingOurCity);
        }

        trade::TradeLogic openBordersTrade(foundingCiv, conqueringCiv);
        openBordersTrade.currentTrade.ourOffers.add(
            trade::TradeOffer(kOpenBordersOffer, trade::TradeOfferType::Agreement, speed));
        openBordersTrade.acceptTrade(false);
    } else {
        // Liberating a city-state grants major influence and peace with existing war opponents.
        float maxOtherInfluence = MINOR_FRIENDSHIP_AT_WAR;
        if (hooks.getCityStateOtherAliveMajorInfluences) {
            for (float influence :
                 hooks.getCityStateOtherAliveMajorInfluences(foundingCiv, conqueringCiv)) {
                maxOtherInfluence = std::max(maxOtherInfluence, influence);
            }
        }

        const float liberatorOldInfluence =
            hooks.getCityStateDiplomacyInfluenceOrMeet
                ? hooks.getCityStateDiplomacyInfluenceOrMeet(foundingCiv, conqueringCiv)
                : 0.0f;
        const float liberatorNewInfluence = std::max(
            std::max(maxOtherInfluence, liberatorOldInfluence) + MINOR_LIBERATION_FRIENDSHIP,
            MINOR_LIBERATION_MIN_INFLUENCE);
        if (hooks.setCityStateDiplomacyInfluenceOrMeet) {
            hooks.setCityStateDiplomacyInfluenceOrMeet(
                foundingCiv, conqueringCiv, liberatorNewInfluence);
        }

        // Make peace with any alive civilization the liberated city-state is currently at war with.
        if (hooks.getCivAliveWarOpponents) {
            const auto civsToMakePeaceWith = hooks.getCivAliveWarOpponents(foundingCiv);
            for (civilization::Civilization* opponent : civsToMakePeaceWith) {
                if (opponent == nullptr) {
                    continue;
                }
                trade::TradeLogic tradeLogic(foundingCiv, *opponent);
                tradeLogic.currentTrade.ourOffers.add(
                    trade::TradeOffer(kPeaceTreatyOffer, trade::TradeOfferType::Treaty, speed));
                tradeLogic.currentTrade.theirOffers.add(
                    trade::TradeOffer(kPeaceTreatyOffer, trade::TradeOfferType::Treaty, speed));
                tradeLogic.acceptTrade(false);
            }
        }
    }

    const float otherCivsRespectForLiberating =
        static_cast<float>(std::lround(respectForLiberatingOurCity / 10.0f));
    if (hooks.getCivKnownCivs && hooks.addDiplomacyModifier) {
        for (civilization::Civilization* thirdPartyCiv : hooks.getCivKnownCivs(conqueringCiv)) {
            if (thirdPartyCiv == nullptr || thirdPartyCiv == &conqueredCiv ||
                !resolveIsCivMajor(hooks, *thirdPartyCiv)) {
                continue;
            }
            hooks.addDiplomacyModifier(
                *thirdPartyCiv, conqueringCiv, kModLiberatedCity, otherCivsRespectForLiberating);
        }
    }
}

void CityConquestFunctions::moveToCiv(civilization::Civilization& newCiv) {
    City& c = getCity();
    if (c.civ == nullptr) {
        return;
    }
    const auto hooks = City::getRuntimeHooks();
    civilization::Civilization& oldCiv = *c.civ;

    // Remove/relocate palace for old civ BEFORE moving cities between civs so
    // capitalCityIndicator recognizes unique buildings of the conquered civ.
    if (c.isCapital() && hooks.moveCivCapitalToNextLargest) {
        hooks.moveCivCapitalToNextLargest(oldCiv, &c);
    }

    // Hold a strong reference across removal/re-insertion so the City stays alive.
    std::shared_ptr<City> cityHandle = obtainCitySharedHandle(c);
    if (hooks.removeCivCity) {
        hooks.removeCivCity(oldCiv, c);
    }
    if (hooks.addCivCity) {
        hooks.addCivCity(newCiv, cityHandle);
    }

    c.civ = &newCiv;
    if (c.id == City::NO_ID) {
        c.id = City::pseudoRandomId(newCiv);
    }
    c.state = GameContext(c);
    c.hasJustBeenConquered = false;
    if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, newCiv);
        gameInfo != nullptr && hooks.getGameInfoTurns) {
        c.turnAcquired = hooks.getGameInfoTurns(*gameInfo);
    }
    c.previousOwner = resolveCivId(hooks, oldCiv);

    // Reassign population away from worked tiles no longer owned by this city.
    std::vector<map::tile::Tile*> invalidWorkedTiles;
    for (map::tile::Tile* tile : c.getWorkedTiles()) {
        if (tile != nullptr && !c.tiles.contains(tile->position)) {
            invalidWorkedTiles.push_back(tile);
        }
    }
    for (map::tile::Tile* tile : invalidWorkedTiles) {
        c.stopWorkingTile(*tile);
        c.population.autoAssignPopulation();
    }

    // Stop We Love The King Day if active.
    c.resetWLTKD();

    // Remove free buildings and over-limit buildings.
    removeBuildingsOnMoveToCiv();

    // Remove auto-promotion preferences from moved city.
    removeAutoPromotion();

    // Catch-all spy evacuation.
    c.espionage.removeAllPresentSpies(SpyFleeReason::Other);

    // Place palace for newCiv if this is the only city they have.
    if (resolveCivCities(hooks, newCiv).size() == 1 && hooks.moveCivCapitalTo) {
        hooks.moveCivCapitalTo(newCiv, c, nullptr);
    }

    // Add free buildings to this city and free buildings provided by this city to other cities.
    if (hooks.civTryAddFreeBuildings) {
        hooks.civTryAddFreeBuildings(newCiv);
    }

    c.isBeingRazed = false;

    // Transfer unique buildings to equivalents of the new owner.
    if (hooks.getCivEquivalentBuilding) {
        const auto builtSnapshot = c.cityConstructions.getBuiltBuildings();
        for (const Building* building : builtSnapshot) {
            if (building == nullptr) {
                continue;
            }
            const Building* civEquivalentBuilding =
                hooks.getCivEquivalentBuilding(newCiv, *building);
            if (civEquivalentBuilding != nullptr && civEquivalentBuilding != building) {
                c.cityConstructions.removeBuilding(*building);
                c.cityConstructions.addBuilding(*civEquivalentBuilding);
            }
        }
    }

    if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, newCiv);
        gameInfo != nullptr && hooks.isGameInfoReligionEnabled &&
        hooks.isGameInfoReligionEnabled(*gameInfo)) {
        c.religion.removeUnknownPantheons();
    }

    if (hooks.civHasUnique && hooks.civHasUnique(newCiv, UniqueType::MayNotAnnexCities)) {
        makePuppet();
    }

    c.tryUpdateRoadStatus();
    c.cityStats.update();

    // Update proximity rankings.
    if (hooks.updateCivProximityBothWays) {
        hooks.updateCivProximityBothWays(newCiv, oldCiv);
    }

    // Record tile ownership history.
    for (map::tile::Tile* tile : c.getTiles()) {
        if (tile != nullptr) {
            tile->history.recordTakeOwnership(*tile);
        }
    }

    c.resetDisabledConstructions();
    c.resetSpecialistsControl();

    if (hooks.updateCivOurTiles) {
        hooks.updateCivOurTiles(newCiv);
        hooks.updateCivOurTiles(oldCiv);
    }
}

} // namespace unciv::logic::city::managers
