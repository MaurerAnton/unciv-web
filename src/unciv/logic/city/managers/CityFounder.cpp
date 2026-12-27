#include "unciv/logic/city/managers/CityFounder.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace unciv::logic::city::managers {

namespace {

using models::ruleset::Building;
using models::ruleset::Ruleset;
using models::ruleset::nation::Nation;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerReligionState;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;

constexpr const char* kCityCenterImprovement = "City center";
constexpr const char* kDiplomacyFlagSettledCitiesNearUs = "SettledCitiesNearUs";
constexpr const char* kFoundingCityTriggerText = "due to founding a city";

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

const Ruleset* resolveGameInfoRuleset(const City::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getGameInfoRuleset) {
        return tileHooks.getGameInfoRuleset(gameInfo);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getGameInfoRuleset) {
        return unitHooks.getGameInfoRuleset(gameInfo);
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
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    return {};
}

const Nation* resolveCivNation(const City::RuntimeHooks& hooks,
                               const civilization::Civilization& civ) {
    if (hooks.getCivNation) {
        return hooks.getCivNation(civ);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivNation) {
        return unitHooks.getCivNation(civ);
    }
    return nullptr;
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

} // namespace

// ============================================================================
// CityFounder::NamingConstants
// ============================================================================

const std::vector<std::string>& CityFounder::NamingConstants::prefixes() {
    static const std::vector<std::string> kPrefixes = {"New", "Neo", "Nova", "Altera"};
    return kPrefixes;
}

// ============================================================================
// CityFounder
// ============================================================================

std::shared_ptr<City> CityFounder::foundCity(civilization::Civilization& civInfo,
                                             const map::HexCoord& cityLocation,
                                             map::mapunit::MapUnit* unit) {
    const auto hooks = City::getRuntimeHooks();
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civInfo);
    const Ruleset* ruleset =
        gameInfo != nullptr ? resolveGameInfoRuleset(hooks, *gameInfo) : nullptr;

    auto city = std::make_shared<City>();

    city->setFoundingCivObject(&civInfo);
    city->turnAcquired =
        (gameInfo != nullptr && hooks.getGameInfoTurns) ? hooks.getGameInfoTurns(*gameInfo) : 0;
    city->location = cityLocation;
    city->setTransients(civInfo);

    std::vector<const civilization::Civilization*> aliveCivs;
    if (gameInfo != nullptr && hooks.getGameInfoCivilizations) {
        gdx::OrderedSet<const civilization::Civilization*> seenCivs;
        for (const civilization::Civilization* candidate :
             hooks.getGameInfoCivilizations(*gameInfo)) {
            if (candidate != nullptr &&
                (!hooks.isCivAlive || hooks.isCivAlive(*candidate)) &&
                seenCivs.add(candidate)) {
                aliveCivs.push_back(candidate);
            }
        }
    }

    const auto generatedName = generateNewCityName(civInfo, aliveCivs);
    city->name = generatedName.value_or(std::string(NamingConstants::fallback));

    const int citiesCreatedBefore =
        hooks.getCivCitiesCreated ? hooks.getCivCitiesCreated(civInfo) : 0;
    city->isOriginalCapital = (citiesCreatedBefore == 0);
    if (city->isOriginalCapital) {
        if (hooks.setCivHasEverOwnedOriginalCapital) {
            hooks.setCivHasEverOwnedOriginalCapital(civInfo, true);
        }
        // If you have some culture before the 1st city is founded, open the policy picker.
        if (hooks.setCivShouldOpenPolicyPicker) {
            hooks.setCivShouldOpenPolicyPicker(civInfo, true);
        }
    }
    if (hooks.incrementCivCitiesCreated) {
        hooks.incrementCivCitiesCreated(civInfo);
    }

    if (hooks.addCivCity) {
        hooks.addCivCity(civInfo, city);
    }

    const models::metadata::GameParameters* params =
        (gameInfo != nullptr && hooks.getGameInfoParameters)
            ? hooks.getGameInfoParameters(*gameInfo)
            : nullptr;
    const std::string startingEra =
        params != nullptr ? params->startingEra : std::string("Ancient era");

    city->expansion.reset();
    city->tryUpdateRoadStatus();

    if (map::tile::Tile* centerTile = city->getCenterTileOrNull(); centerTile != nullptr) {
        const Ruleset* cityRuleset = city->getRulesetOrNull();
        if (cityRuleset == nullptr) {
            cityRuleset = ruleset;
        }
        const std::vector<std::string> featuresSnapshot = centerTile->terrainFeatures;
        for (const std::string& terrainFeature : featuresSnapshot) {
            if (cityRuleset != nullptr &&
                cityRuleset->tileImprovements.contains("Remove " + terrainFeature)) {
                centerTile->removeTerrainFeature(terrainFeature);
            }
        }

        if (ruleset != nullptr && ruleset->tileImprovements.contains(kCityCenterImprovement)) {
            centerTile->setImprovement(kCityCenterImprovement, &civInfo);
        }
        centerTile->stopWorkingOnImprovement();
    }

    city->workedTiles.clear(); // Reassign 1st working tile.

    if (ruleset != nullptr) {
        if (const auto* era = ruleset->eras.getPtr(startingEra); era != nullptr) {
            city->population.setPopulation(era->settlerPopulation);
        }
    }

    if (hooks.getCivReligionState &&
        hooks.getCivReligionState(civInfo) == TriggerReligionState::Pantheon) {
        if (const models::Religion* rel =
                hooks.getCivReligion ? hooks.getCivReligion(civInfo) : nullptr;
            rel != nullptr) {
            city->religion.addPressure(rel->name, 200 * city->population.population);
        }
    }

    city->population.autoAssignPopulation();

    // Update proximity rankings for all civs.
    if (gameInfo != nullptr && hooks.updateCivProximityBothWays) {
        if (hooks.getGameInfoAliveMajorCivs) {
            for (civilization::Civilization* otherCiv :
                 hooks.getGameInfoAliveMajorCivs(*gameInfo)) {
                if (otherCiv == nullptr) {
                    continue;
                }
                const bool alreadyNeighbors = hooks.isCivProximityNeighbors &&
                                              hooks.isCivProximityNeighbors(civInfo, *otherCiv);
                if (!alreadyNeighbors) {
                    hooks.updateCivProximityBothWays(civInfo, *otherCiv);
                }
            }
        }
        if (hooks.getGameInfoAliveCityStates) {
            for (civilization::Civilization* otherCiv :
                 hooks.getGameInfoAliveCityStates(*gameInfo)) {
                if (otherCiv == nullptr) {
                    continue;
                }
                const bool alreadyNeighbors = hooks.isCivProximityNeighbors &&
                                              hooks.isCivProximityNeighbors(civInfo, *otherCiv);
                if (!alreadyNeighbors) {
                    hooks.updateCivProximityBothWays(civInfo, *otherCiv);
                }
            }
        }
    }

    triggerCitiesSettledNearOtherCiv(*city);

    addStartingBuildings(*city, civInfo, startingEra);

    city->resetDisabledConstructions();
    city->resetSpecialistsControl();

    GameContext::Params foundingParams;
    foundingParams.civInfo = &civInfo;
    foundingParams.city = city.get();
    foundingParams.unit = unit;
    const GameContext foundingContext(foundingParams);
    const std::optional<std::string> triggerText = std::string(kFoundingCityTriggerText);

    if (hooks.forEachCivTriggeredUnique) {
        hooks.forEachCivTriggeredUnique(
            civInfo,
            UniqueType::TriggerUponFoundingCity,
            foundingContext,
            {},
            false,
            [&](const Unique& unique) {
                UniqueTriggerActivation::triggerUnique(
                    unique, civInfo, city.get(), unit, std::nullopt, std::nullopt, triggerText);
            });
    }

    if (unit != nullptr) {
        for (const Unique* unique :
             unit->getTriggeredUniques(UniqueType::TriggerUponFoundingCity, foundingContext)) {
            if (unique != nullptr) {
                UniqueTriggerActivation::triggerUnique(
                    *unique, civInfo, city.get(), unit, std::nullopt, std::nullopt, triggerText);
            }
        }
    }

    return city;
}

std::optional<std::string> CityFounder::generateNewCityName(
    const civilization::Civilization& foundingCiv,
    const std::vector<const civilization::Civilization*>& aliveCivs) const {
    const auto hooks = City::getRuntimeHooks();

    std::unordered_set<std::string> usedCityNames;
    for (const civilization::Civilization* civilization : aliveCivs) {
        if (civilization == nullptr) {
            continue;
        }
        for (const City* existingCity : resolveCivCities(hooks, *civilization)) {
            if (existingCity != nullptr) {
                usedCityNames.insert(existingCity->name);
            }
        }
    }

    const Nation* foundingNation = resolveCivNation(hooks, foundingCiv);
    if (foundingNation == nullptr) {
        return std::nullopt;
    }

    // Attempt to return the first missing name from the list of city names.
    for (const std::string& cityName : foundingNation->cities) {
        if (usedCityNames.find(cityName) == usedCityNames.end()) {
            return cityName;
        }
    }

    // If all names are taken and this nation borrows city names, return a random borrowed name.
    if (hooks.civHasUnique && hooks.civHasUnique(foundingCiv, UniqueType::BorrowsCityNames)) {
        return borrowCityName(foundingCiv, aliveCivs, usedCityNames);
    }

    // Otherwise attach an increasing number of prefixes (1..10) until an unused name is found.
    for (int number = 1; number <= 10; ++number) {
        for (const std::string& prefix : NamingConstants::prefixes()) {
            std::string repeatedPrefix;
            repeatedPrefix.reserve(static_cast<std::size_t>(number) * (prefix.size() + 2));
            for (int i = 0; i < number; ++i) {
                repeatedPrefix += prefix;
                repeatedPrefix += " [";
            }
            const std::string suffix(static_cast<std::size_t>(number), ']');

            for (const std::string& baseName : foundingNation->cities) {
                const std::string candidate = repeatedPrefix + baseName + suffix;
                if (usedCityNames.find(candidate) == usedCityNames.end()) {
                    return candidate;
                }
            }
        }
    }

    // All options exhausted (e.g., ruleset mod without city names).
    return std::nullopt;
}

std::optional<std::string> CityFounder::borrowCityName(
    const civilization::Civilization& foundingCiv,
    const std::vector<const civilization::Civilization*>& aliveCivs,
    const std::unordered_set<std::string>& usedCityNames) const {
    const auto hooks = City::getRuntimeHooks();
    auto rng = resolveCivState(hooks, foundingCiv).stateBasedRandom("CityFounder.borrowCityName");

    const Nation* foundingNation = resolveCivNation(hooks, foundingCiv);

    std::vector<const Nation*> aliveMajorNations;
    std::unordered_set<std::string> aliveMajorNationNames;
    for (const civilization::Civilization* candidateCiv : aliveCivs) {
        if (candidateCiv == nullptr || !resolveIsCivMajor(hooks, *candidateCiv)) {
            continue;
        }
        if (const Nation* nation = resolveCivNation(hooks, *candidateCiv); nation != nullptr) {
            aliveMajorNations.push_back(nation);
            aliveMajorNationNames.insert(nation->name);
        }
    }

    // Take the last unused city name for each other major nation in this game,
    // skipping nations whose names are exhausted, and choose a random one from that pool.
    gdx::OrderedSet<std::string> newCityNames;
    for (const Nation* nation : aliveMajorNations) {
        if (nation == nullptr || nation == foundingNation) {
            continue;
        }
        for (auto it = nation->cities.rbegin(); it != nation->cities.rend(); ++it) {
            if (usedCityNames.find(*it) == usedCityNames.end()) {
                newCityNames.add(*it);
                break;
            }
        }
    }
    if (!newCityNames.empty()) {
        const auto pool = newCityNames.toVector();
        return pool[static_cast<std::size_t>(rng.nextInt(static_cast<int>(pool.size())))];
    }

    // Once names from other in-game major nations are exhausted, borrow from absent major nations.
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, foundingCiv);
    const Ruleset* ruleset =
        gameInfo != nullptr ? resolveGameInfoRuleset(hooks, *gameInfo) : nullptr;
    if (ruleset != nullptr) {
        gdx::OrderedSet<std::string> absentCityNames;
        for (const auto& [nationName, nation] : ruleset->nations) {
            if (!nation.isMajorCiv()) {
                continue;
            }
            if (aliveMajorNationNames.find(nationName) != aliveMajorNationNames.end()) {
                continue;
            }
            for (const std::string& cityName : nation.cities) {
                if (usedCityNames.find(cityName) == usedCityNames.end()) {
                    absentCityNames.add(cityName);
                }
            }
        }
        if (!absentCityNames.empty()) {
            const auto pool = absentCityNames.toVector();
            return pool[static_cast<std::size_t>(rng.nextInt(static_cast<int>(pool.size())))];
        }
    }

    return std::nullopt;
}

void CityFounder::addStartingBuildings(City& city,
                                       civilization::Civilization& civInfo,
                                       const std::string& startingEra) {
    const auto hooks = City::getRuntimeHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civInfo);
    const Ruleset* ruleset =
        gameInfo != nullptr ? resolveGameInfoRuleset(hooks, *gameInfo) : city.getRulesetOrNull();
    if (ruleset == nullptr) {
        return;
    }

    if (resolveCivCities(hooks, civInfo).size() == 1 && hooks.getCivCapitalCityIndicator) {
        if (const Building* capitalCityIndicator = hooks.getCivCapitalCityIndicator(civInfo, &city);
            capitalCityIndicator != nullptr) {
            city.cityConstructions.addBuilding(*capitalCityIndicator, false);
        }
    }

    // Add buildings provided when starting in this era.
    if (const auto* era = ruleset->eras.getPtr(startingEra); era != nullptr) {
        for (const std::string& buildingName : era->settlerBuildings) {
            const Building* building = ruleset->buildings.getPtr(buildingName);
            if (building == nullptr) {
                continue;
            }
            const Building* uniqueBuilding =
                hooks.getCivEquivalentBuilding ? hooks.getCivEquivalentBuilding(civInfo, *building)
                                               : building;
            if (uniqueBuilding != nullptr &&
                uniqueBuilding->isBuildable(city.cityConstructions)) {
                city.cityConstructions.addBuilding(*uniqueBuilding, false);
            }
        }
    }

    if (hooks.civTryAddFreeBuildings) {
        hooks.civTryAddFreeBuildings(civInfo);
    }
}

void CityFounder::triggerCitiesSettledNearOtherCiv(City& city) {
    if (city.civ == nullptr || city.getCenterTileOrNull() == nullptr) {
        return;
    }
    const auto hooks = City::getRuntimeHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, *city.civ);
    if (gameInfo == nullptr || !hooks.getGameInfoCivilizations || !hooks.setDiplomacyFlag) {
        return;
    }

    const map::tile::Tile& newCityCenter = city.getCenterTile();
    for (civilization::Civilization* otherCiv : hooks.getGameInfoCivilizations(*gameInfo)) {
        if (otherCiv == nullptr || otherCiv == city.civ || !resolveIsCivMajor(hooks, *otherCiv)) {
            continue;
        }
        bool hasCityWithin6Tiles = false;
        for (const City* otherCity : resolveCivCities(hooks, *otherCiv)) {
            if (otherCity == nullptr) {
                continue;
            }
            const map::tile::Tile* otherCenter = otherCity->getCenterTileOrNull();
            if (otherCenter != nullptr && otherCenter->aerialDistanceTo(newCityCenter) <= 6) {
                hasCityWithin6Tiles = true;
                break;
            }
        }
        if (!hasCityWithin6Tiles) {
            continue;
        }
        const bool knowsSettler =
            hooks.civKnowsCiv && hooks.civKnowsCiv(*otherCiv, *city.civ);
        const bool hasExploredTile =
            hooks.civHasExplored && hooks.civHasExplored(*otherCiv, newCityCenter);
        if (knowsSettler && hasExploredTile) {
            hooks.setDiplomacyFlag(*otherCiv, *city.civ, kDiplomacyFlagSettledCitiesNearUs, 30, true);
        }
    }
}

} // namespace unciv::logic::city::managers
