#include "unciv/logic/city/managers/CityPopulationManager.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/city/GreatPersonPointsBreakdown.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::logic::city::managers {

namespace {

using map::HexCoord;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Counter;
using models::ruleset::Building;
using models::ruleset::Ruleset;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::TriggerNotificationCategory;
using models::ruleset::unique::TriggerNotificationIcon;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::stats::Stats;

std::mutex& populationHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityPopulationManager::RuntimeHooks& populationHooksSlot() {
    static CityPopulationManager::RuntimeHooks hooks;
    return hooks;
}

CityPopulationManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(populationHooksMutex());
    return populationHooksSlot();
}

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer parameter: " + std::string(text));
    }
    return *parsed;
}

void runTimed(const CityPopulationManager::RuntimeHooks& hooks,
              std::string_view spanName,
              const std::function<void()>& body) {
    if (hooks.timeThis) {
        hooks.timeThis(spanName, body);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.timeThis) {
        mapUnitHooks.timeThis(spanName, body);
        return;
    }
    const auto tileHooks = Tile::getRuntimeHooks();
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

TriggerNotificationAction makeLocationAction(const HexCoord& coord) noexcept {
    return TriggerNotificationAction::makeLocation(TriggerHexCoord(coord.x, coord.y));
}

civilization::Civilization* resolveCityCiv(const CityPopulationManager::RuntimeHooks& hooks,
                                           const City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityCiv) {
        return resHooks.getCityCiv(city);
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.getCityCiv) {
        return expHooks.getCityCiv(city);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getCityCiv) {
        return tileHooks.getCityCiv(city);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityCiv) {
        return mapUnitHooks.getCityCiv(city);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCityCiv) {
        return buildingHooks.getCityCiv(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    return nullptr;
}

std::string resolveCityName(const CityPopulationManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.getCityName) {
        return expHooks.getCityName(city);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getCityName) {
        return tileHooks.getCityName(city);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCityName) {
        return buildingHooks.getCityName(city);
    }
    return {};
}

Tile* resolveCityCenterTile(const CityPopulationManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.getCityCenterTile) {
        return expHooks.getCityCenterTile(city);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getCityCenterTile) {
        return tileHooks.getCityCenterTile(city);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityCenterTile) {
        return mapUnitHooks.getCityCenterTile(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCenterTileOrNull) {
        return ctxHooks.getCityCenterTileOrNull(&city);
    }
    return nullptr;
}

HexCoord resolveCityLocation(const CityPopulationManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityLocation) {
        return hooks.getCityLocation(city);
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.getCityLocation) {
        return expHooks.getCityLocation(city);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getCityLocation) {
        return tileHooks.getCityLocation(city);
    }
    if (const Tile* center = resolveCityCenterTile(hooks, city)) {
        return center->position;
    }
    return HexCoord::Zero;
}

std::vector<Tile*> resolveCityWorkedTiles(const CityPopulationManager::RuntimeHooks& hooks,
                                          const City& city) {
    if (hooks.getCityWorkedTiles) {
        return hooks.getCityWorkedTiles(city);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityWorkedTiles) {
        return resHooks.getCityWorkedTiles(city);
    }
    return {};
}

std::vector<Tile*> resolveCityWorkableTiles(const CityPopulationManager::RuntimeHooks& hooks,
                                            const City& city) {
    if (hooks.getCityWorkableTiles) {
        return hooks.getCityWorkableTiles(city);
    }
    return {};
}

GameInfo* resolveCivGameInfo(const CityPopulationManager::RuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.getCivGameInfo) {
        return expHooks.getCivGameInfo(civ);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivGameInfo) {
        return mapUnitHooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveCityRuleset(const CityPopulationManager::RuntimeHooks& hooks,
                                  const City& city) {
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityRuleset) {
        return resHooks.getCityRuleset(city);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCityRuleset) {
        return buildingHooks.getCityRuleset(city);
    }
    if (const auto* civ = resolveCityCiv(hooks, city)) {
        if (const auto* gameInfo = resolveCivGameInfo(hooks, *civ)) {
            const auto tileHooks = Tile::getRuntimeHooks();
            if (tileHooks.getGameInfoRuleset) {
                return tileHooks.getGameInfoRuleset(*gameInfo);
            }
            const auto mapUnitHooks = MapUnit::getRuntimeHooks();
            if (mapUnitHooks.getGameInfoRuleset) {
                return mapUnitHooks.getGameInfoRuleset(*gameInfo);
            }
        }
    }
    return nullptr;
}

int resolveCityWorkRange(const CityPopulationManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityWorkRange) {
        return hooks.getCityWorkRange(city);
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.getCityWorkRange) {
        return expHooks.getCityWorkRange(city);
    }
    if (const Ruleset* ruleset = resolveCityRuleset(hooks, city)) {
        return ruleset->modOptions.constants.cityWorkRange;
    }
    return models::ModConstants{}.cityWorkRange;
}

float resolveGameInfoSpeedModifier(const CityPopulationManager::RuntimeHooks& hooks,
                                   const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return 1.0f;
    }
    if (hooks.getGameInfoSpeedModifier) {
        return hooks.getGameInfoSpeedModifier(*gameInfo);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getGameInfoSpeedModifier) {
        return tileHooks.getGameInfoSpeedModifier(*gameInfo);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getGameInfoSpeedModifier) {
        return mapUnitHooks.getGameInfoSpeedModifier(*gameInfo);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoSpeedModifiers) {
        if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gameInfo)) {
            return mods->modifier;
        }
    }
    return 1.0f;
}

bool resolveIsGameInfoReligionEnabled(const CityPopulationManager::RuntimeHooks& hooks,
                                      const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return false;
    }
    if (hooks.isGameInfoReligionEnabled) {
        return hooks.isGameInfoReligionEnabled(*gameInfo);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.isGameInfoReligionEnabled) {
        return condHooks.isGameInfoReligionEnabled(*gameInfo);
    }
    return false;
}

bool resolveIsCivCityState(const CityPopulationManager::RuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.isCivCityState) {
        return resHooks.isCivCityState(civ);
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.isCivCityState) {
        return expHooks.isCivCityState(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.isCivCityState) {
        return mapUnitHooks.isCivCityState(civ);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.isCivCityState) {
        return buildingHooks.isCivCityState(civ);
    }
    return false;
}

bool resolveIsCivHuman(const CityPopulationManager::RuntimeHooks& hooks,
                       const civilization::Civilization& civ) {
    if (hooks.isCivHuman) {
        return hooks.isCivHuman(civ);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.isCivHuman) {
        return buildingHooks.isCivHuman(civ);
    }
    const auto moveHooks = map::mapunit::movement::UnitMovement::getRuntimeHooks();
    if (moveHooks.isCivHuman) {
        return moveHooks.isCivHuman(civ);
    }
    return false;
}

int resolveCityFoodForNextTurn(const CityPopulationManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityFoodForNextTurn) {
        return hooks.getCityFoodForNextTurn(city);
    }
    return 0;
}

GameContext resolveCityState(const CityPopulationManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityState) {
        return resHooks.getCityState(city);
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.getCityState) {
        return expHooks.getCityState(city);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityState) {
        return mapUnitHooks.getCityState(city);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCityState) {
        return buildingHooks.getCityState(city);
    }
    return GameContext(const_cast<City*>(&city));
}

void resolveForEachCityMatchingUnique(const CityPopulationManager::RuntimeHooks& hooks,
                                      const City& city,
                                      UniqueType uniqueType,
                                      const GameContext& state,
                                      const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCityMatchingUnique) {
        hooks.forEachCityMatchingUnique(city, uniqueType, state, op);
        return;
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.forEachCityMatchingUnique) {
        resHooks.forEachCityMatchingUnique(city, uniqueType, state, true, op);
        return;
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.forEachCityMatchingUnique) {
        expHooks.forEachCityMatchingUnique(city, uniqueType, state, op);
        return;
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.forEachCityMatchingUnique) {
        tileHooks.forEachCityMatchingUnique(city, uniqueType, state, op);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.forEachCityMatchingUnique) {
        mapUnitHooks.forEachCityMatchingUnique(city, uniqueType, state, op);
        return;
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCityMatchingUniques) {
        for (const Unique* u : buildingHooks.getCityMatchingUniques(city, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

bool resolveCityMatchesInFilter(const CityPopulationManager::RuntimeHooks& hooks,
                                const City& city,
                                std::string_view filter) {
    if (hooks.cityMatchesInFilter) {
        return hooks.cityMatchesInFilter(city, filter);
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.cityMatchesInFilter) {
        return expHooks.cityMatchesInFilter(city, filter);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.cityMatchesInFilter) {
        return tileHooks.cityMatchesInFilter(city, filter);
    }
    return false;
}

void resolveUpdateCityStats(const CityPopulationManager::RuntimeHooks& hooks,
                            City& city,
                            bool updateCivStats) {
    if (hooks.updateCityStats) {
        hooks.updateCityStats(city, updateCivStats);
        return;
    }
    if (updateCivStats) {
        const auto expHooks = CityExpansionManager::getRuntimeHooks();
        if (expHooks.updateCityStats) {
            expHooks.updateCityStats(city);
            return;
        }
        const auto tileHooks = Tile::getRuntimeHooks();
        if (tileHooks.updateCityStats) {
            tileHooks.updateCityStats(city);
        }
    }
}

std::vector<const Building*> resolveCityBuiltBuildings(
    const CityPopulationManager::RuntimeHooks& hooks,
    const City& city) {
    if (hooks.getCityBuiltBuildings) {
        return hooks.getCityBuiltBuildings(city);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityBuiltBuildings) {
        return resHooks.getCityBuiltBuildings(city);
    }
    return {};
}

void resolveStopCityWorkingTile(const CityPopulationManager::RuntimeHooks& hooks,
                                City& city,
                                Tile& tile) {
    if (hooks.stopCityWorkingTile) {
        hooks.stopCityWorkingTile(city, tile);
        return;
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.stopCityWorkingTile) {
        expHooks.stopCityWorkingTile(city, tile);
    }
}

void resolveAddCivNotification(const CityPopulationManager::RuntimeHooks& hooks,
                               civilization::Civilization& civ,
                               const std::string& text,
                               const std::vector<TriggerNotificationAction>& actions,
                               TriggerNotificationCategory category,
                               const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.addCivNotification) {
        expHooks.addCivNotification(civ, text, actions, category, icons);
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
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.addCivNotification) {
        std::vector<HexCoord> locs;
        locs.reserve(actions.size());
        for (const auto& action : actions) {
            locs.emplace_back(action.location.x, action.location.y);
        }
        tileHooks.addCivNotification(civ, text, locs, category, icons);
    }
}

float rankStatsForWork(const CityPopulationManager::RuntimeHooks& hooks,
                       const Stats& stats,
                       const City& city,
                       const std::shared_ptr<void>& rankingContext,
                       bool areWeRankingSpecialist) {
    if (rankingContext && hooks.rankStatsForCityWorkWithContext) {
        return hooks.rankStatsForCityWorkWithContext(stats, rankingContext, areWeRankingSpecialist);
    }
    if (hooks.rankStatsForCityWork) {
        return hooks.rankStatsForCityWork(stats, city, areWeRankingSpecialist);
    }
    return stats.sum();
}

float rankSpecialistForWork(const CityPopulationManager::RuntimeHooks& hooks,
                            const std::string& specialist,
                            const City& city,
                            const std::shared_ptr<void>& rankingContext) {
    if (rankingContext && hooks.rankSpecialistWithContext) {
        return hooks.rankSpecialistWithContext(specialist, rankingContext);
    }
    if (hooks.rankSpecialist) {
        return hooks.rankSpecialist(specialist, city);
    }
    return 0.0f;
}

float rankTileForWork(const CityPopulationManager::RuntimeHooks& hooks,
                      const Tile& tile,
                      const City& city,
                      const civilization::Civilization* civ) {
    if (hooks.rankTileForCityWork) {
        return hooks.rankTileForCityWork(tile, city);
    }
    const Stats stats = tile.stats.getTileStats(&city, civ);
    if (hooks.rankStatsForCityWork) {
        return hooks.rankStatsForCityWork(stats, city, false);
    }
    return stats.sum();
}

} // namespace

City& CityPopulationManager::getCity() {
    if (city == nullptr) {
        throw std::logic_error("CityPopulationManager.city has not been initialized");
    }
    return *city;
}

const City& CityPopulationManager::getCity() const {
    if (city == nullptr) {
        throw std::logic_error("CityPopulationManager.city has not been initialized");
    }
    return *city;
}

CityPopulationManager CityPopulationManager::clone() const {
    CityPopulationManager toReturn;
    toReturn.specialistAllocations.add(specialistAllocations);
    toReturn.population = population;
    toReturn.foodStored = foodStored;
    return toReturn;
}

int CityPopulationManager::getFreePopulation() const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();
    const int workingPopulation = static_cast<int>(resolveCityWorkedTiles(hooks, targetCity).size());
    return population - workingPopulation - getNumberOfSpecialists();
}

int CityPopulationManager::getFoodToNextPopulation() const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    // Civ V math: 15 + 8 * (pop - 1) + floor((pop - 1)^1.5)
    const double popMinusOne = static_cast<double>(population - 1);
    double foodRequired = 15.0 + 8.0 * popMinusOne + std::floor(std::pow(popMinusOne, 1.5));

    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;

    foodRequired *= static_cast<double>(resolveGameInfoSpeedModifier(hooks, gameInfo));

    if (civ != nullptr && resolveIsCivCityState(hooks, *civ)) {
        foodRequired *= static_cast<double>(1.5f);
    }
    if (civ != nullptr && !resolveIsCivHuman(hooks, *civ)) {
        const float aiGrowthMod =
            (gameInfo != nullptr && hooks.getGameInfoAiCityGrowthModifier)
                ? hooks.getGameInfoAiCityGrowthModifier(*gameInfo)
                : 1.0f;
        foodRequired *= static_cast<double>(aiGrowthMod);
    }

    return static_cast<int>(foodRequired);
}

std::optional<int> CityPopulationManager::getNumTurnsToStarvation() const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    const int foodPerTurn = resolveCityFoodForNextTurn(hooks, targetCity);
    const bool starving = hooks.isCityStarving ? hooks.isCityStarving(targetCity) : (foodPerTurn < 0);
    if (!starving || foodPerTurn >= 0) {
        return std::nullopt;
    }
    return foodStored / -foodPerTurn + 1;
}

std::optional<int> CityPopulationManager::getNumTurnsToNewPopulation() const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    const int foodPerTurn = resolveCityFoodForNextTurn(hooks, targetCity);
    const bool growing = hooks.isCityGrowing ? hooks.isCityGrowing(targetCity) : (foodPerTurn > 0);
    if (!growing || foodPerTurn <= 0) {
        return std::nullopt;
    }
    const float roundedFoodPerTurn = static_cast<float>(foodPerTurn);
    const int remainingFood = getFoodToNextPopulation() - foodStored;
    int turnsToGrowth =
        static_cast<int>(std::ceil(static_cast<float>(remainingFood) / roundedFoodPerTurn));
    if (turnsToGrowth < 1) {
        turnsToGrowth = 1;
    }
    return turnsToGrowth;
}

int CityPopulationManager::getPopulationFilterAmount(std::string_view filter) const {
    if (filter == "Specialists") {
        return getNumberOfSpecialists();
    }
    if (filter == "Population") {
        return population;
    }
    if (filter == "Followers of the Majority Religion" ||
        filter == "Followers of this Religion") {
        const City& targetCity = getCity();
        const auto hooks = currentHooks();
        if (hooks.getCityFollowersOfMajorityReligion) {
            return hooks.getCityFollowersOfMajorityReligion(targetCity);
        }
        if (hooks.getCityReligionManagerConst) {
            if (const CityReligionManager* relMgr = hooks.getCityReligionManagerConst(targetCity)) {
                return relMgr->getFollowersOfMajorityReligion();
            }
        }
        if (hooks.getCityReligionManager) {
            if (const CityReligionManager* relMgr =
                    hooks.getCityReligionManager(const_cast<City&>(targetCity))) {
                return relMgr->getFollowersOfMajorityReligion();
            }
        }
        return 0;
    }
    if (filter == "Unemployed") {
        return getFreePopulation();
    }
    return specialistAllocations[std::string(filter)];
}

void CityPopulationManager::nextTurn(int food) {
    City& targetCity = getCity();
    const auto hooks = currentHooks();

    foodStored += food;
    if (food < 0) {
        if (civilization::Civilization* civ = resolveCityCiv(hooks, targetCity)) {
            const std::string cityName = resolveCityName(hooks, targetCity);
            const HexCoord cityLoc = resolveCityLocation(hooks, targetCity);
            resolveAddCivNotification(
                hooks,
                *civ,
                "[" + cityName + "] is starving!",
                {makeLocationAction(cityLoc)},
                TriggerNotificationCategory::Cities,
                {std::string(TriggerNotificationIcon::Growth),
                 std::string(TriggerNotificationIcon::Death)});
        }
    }
    if (foodStored < 0) { // starvation!
        if (population > 1) {
            addPopulation(-1);
        }
        foodStored = 0;
    }
    const int foodNeededToGrow = getFoodToNextPopulation();
    if (foodStored < foodNeededToGrow) {
        return;
    }

    // What if the stores are already over foodNeededToGrow but NullifiesGrowth is in effect?
    // We could simply test food == 0 - but this way NullifiesStat(food) will still allow growth.
    const GameContext cityState = resolveCityState(hooks, targetCity);
    bool growthNullified = false;
    resolveForEachCityMatchingUnique(
        hooks,
        targetCity,
        UniqueType::NullifiesGrowth,
        cityState,
        [&](const Unique&) { growthNullified = true; });
    if (growthNullified) {
        return;
    }

    // Hard block growth when using Avoid Growth, cap stored food.
    if (hooks.isCityAvoidGrowth && hooks.isCityAvoidGrowth(targetCity)) {
        foodStored = foodNeededToGrow;
        return;
    }

    // Growth!
    foodStored -= foodNeededToGrow;
    int percentOfFoodCarriedOver = 0;
    resolveForEachCityMatchingUnique(
        hooks,
        targetCity,
        UniqueType::CarryOverFood,
        cityState,
        [&](const Unique& unique) {
            if (unique.params.size() >= 2 &&
                resolveCityMatchesInFilter(hooks, targetCity, unique.params[1])) {
                percentOfFoodCarriedOver += parseIntStrict(unique.params[0]);
            }
        });
    // Try to avoid runaway food gain in mods, just in case.
    percentOfFoodCarriedOver = std::min(percentOfFoodCarriedOver, 95);
    foodStored +=
        static_cast<int>(static_cast<float>(foodNeededToGrow * percentOfFoodCarriedOver) / 100.0f);
    addPopulation(1);
    if (hooks.setCityShouldReassignPopulation) {
        hooks.setCityShouldReassignPopulation(targetCity, true);
    } else {
        const auto mapUnitHooks = MapUnit::getRuntimeHooks();
        if (mapUnitHooks.setCityShouldReassignPopulation) {
            mapUnitHooks.setCityShouldReassignPopulation(targetCity);
        }
    }
    if (civilization::Civilization* civ = resolveCityCiv(hooks, targetCity)) {
        const std::string cityName = resolveCityName(hooks, targetCity);
        const HexCoord cityLoc = resolveCityLocation(hooks, targetCity);
        resolveAddCivNotification(
            hooks,
            *civ,
            "[" + cityName + "] has grown!",
            {makeLocationAction(cityLoc)},
            TriggerNotificationCategory::Cities,
            {std::string(TriggerNotificationIcon::Growth)});
    }
}

void CityPopulationManager::addPopulation(int count) {
    City& targetCity = getCity();
    const auto hooks = currentHooks();

    const int changedAmount = std::max(count, 1 - population);
    population += changedAmount;
    const int freePopulation = getFreePopulation();
    if (freePopulation < 0) {
        unassignExtraPopulation();
        resolveUpdateCityStats(hooks, targetCity, true);
    } else {
        autoAssignPopulation();
    }

    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;
    if (resolveIsGameInfoReligionEnabled(hooks, gameInfo)) {
        if (hooks.updateCityReligionPressureOnPopulationChange) {
            hooks.updateCityReligionPressureOnPopulationChange(targetCity, changedAmount);
        } else if (hooks.getCityReligionManager) {
            if (CityReligionManager* relMgr = hooks.getCityReligionManager(targetCity)) {
                relMgr->updatePressureOnPopulationChange(changedAmount);
            }
        }
    }
}

void CityPopulationManager::setPopulation(int count) {
    addPopulation(-population + count);
}

void CityPopulationManager::autoAssignPopulation() {
    City& targetCity = getCity();
    const auto hooks = currentHooks();

    runTimed(hooks, "CityPopulationManager.autoAssignPopulation", [&]() {
        const int freePopulation = getFreePopulation();
        if (freePopulation <= 0) {
            resolveUpdateCityStats(hooks, targetCity, true);
            return;
        }
        // Calculate current stats with current assignments; civ stats updated at end.
        resolveUpdateCityStats(hooks, targetCity, false);

        Stats* cityStats =
            hooks.getCityCurrentCityStats ? hooks.getCityCurrentCityStats(targetCity) : nullptr;

        // Pre-calculate for use in Automation.rankSpecialist.
        const int gppBonus = hooks.getCityGreatPersonPercentageBonus
                                 ? hooks.getCityGreatPersonPercentageBonus(targetCity)
                                 : GreatPersonPointsBreakdown::getGreatPersonPercentageBonus(
                                       targetCity);
        if (hooks.setCityCurrentGPPBonus) {
            hooks.setCityCurrentGPPBonus(targetCity, gppBonus);
        }

        float specialistFoodBonus = 2.0f; // See CityStats.calcFoodEaten()
        specialistFoodBonus = 2.0f - specialistFoodBonus;

        const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);

        std::vector<Tile*> tilesToEvaluate;
        for (Tile* tile : resolveCityWorkableTiles(hooks, targetCity)) {
            if (tile != nullptr && !tile->isBlockaded()) {
                tilesToEvaluate.push_back(tile);
            }
        }

        // Calculate stats once - the ranking of those stats is dynamic and depends on city needs.
        std::unordered_map<Tile*, Stats> tileStats;
        tileStats.reserve(tilesToEvaluate.size());
        for (Tile* tile : tilesToEvaluate) {
            if (!tile->providesYield()) {
                tileStats.emplace(tile, tile->stats.getTileStats(&targetCity, civ));
            }
        }

        const Counter<std::string> maxSpecialists = getMaxSpecialists();
        const std::shared_ptr<void> rankingContext =
            hooks.createCityWorkRankingContext ? hooks.createCityWorkRankingContext(targetCity)
                                               : std::shared_ptr<void>{};
        const bool manualSpecialists =
            hooks.isCityManualSpecialists && hooks.isCityManualSpecialists(targetCity);

        for (int i = 0; i < freePopulation; ++i) {
            // Evaluate tiles.
            Tile* bestTile = nullptr;
            float bestTileRank = 0.0f;
            int bestTileLon = 0;
            int bestTileLat = 0;

            for (Tile* tile : tilesToEvaluate) {
                if (tile->providesYield()) { // Changes with every tile assigned.
                    continue;
                }
                auto statsIt = tileStats.find(tile);
                if (statsIt == tileStats.end()) {
                    statsIt = tileStats.emplace(tile, tile->stats.getTileStats(&targetCity, civ))
                                  .first;
                }
                const float rank =
                    rankStatsForWork(hooks, statsIt->second, targetCity, rankingContext, false);
                const int lon = tile->longitude();
                const int lat = tile->latitude();
                // Deterministic tie-breaking by (rank, longitude, latitude) matching Kotlin.
                if (bestTile == nullptr ||
                    rank > bestTileRank ||
                    (rank == bestTileRank &&
                     (lon > bestTileLon || (lon == bestTileLon && lat > bestTileLat)))) {
                    bestTile = tile;
                    bestTileRank = rank;
                    bestTileLon = lon;
                    bestTileLat = lat;
                }
            }
            const float valueBestTile = bestTile != nullptr ? bestTileRank : 0.0f;

            // Evaluate specialists.
            std::optional<std::string> bestJob;
            float bestJobRank = 0.0f;
            if (!manualSpecialists) {
                for (const auto& [specName, maxCount] : maxSpecialists) {
                    if (specialistAllocations[specName] < maxCount) {
                        const float rank =
                            rankSpecialistForWork(hooks, specName, targetCity, rankingContext);
                        if (!bestJob.has_value() || rank > bestJobRank) {
                            bestJob = specName;
                            bestJobRank = rank;
                        }
                    }
                }
            }
            const float valueBestSpecialist = bestJob.has_value() ? bestJobRank : 0.0f;

            // Assign population.
            if (valueBestTile > valueBestSpecialist) {
                if (bestTile != nullptr) {
                    if (hooks.workCityTile) {
                        hooks.workCityTile(targetCity, *bestTile);
                    }
                    if (cityStats != nullptr) {
                        const auto statsIt = tileStats.find(bestTile);
                        if (statsIt != tileStats.end()) {
                            cityStats->food += statsIt->second.food;
                        }
                    }
                }
            } else if (bestJob.has_value()) {
                specialistAllocations.add(*bestJob, 1);
                if (cityStats != nullptr) {
                    cityStats->food += specialistFoodBonus;
                }
            }
        }

        resolveUpdateCityStats(hooks, targetCity, true);
    });
}

void CityPopulationManager::unassignExtraPopulation() {
    City& targetCity = getCity();
    const auto hooks = currentHooks();

    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const Tile* centerTile = resolveCityCenterTile(hooks, targetCity);
    const int workRange = resolveCityWorkRange(hooks, targetCity);

    // Snapshot worked tiles because stopWorkingTile modifies the underlying set.
    const std::vector<Tile*> workedSnapshot = resolveCityWorkedTiles(hooks, targetCity);
    for (Tile* tile : workedSnapshot) {
        if (tile == nullptr) {
            continue;
        }
        if (tile->getOwner() != civ || tile->getWorkingCity() != &targetCity ||
            (centerTile != nullptr && tile->aerialDistanceTo(*centerTile) > workRange)) {
            resolveStopCityWorkingTile(hooks, targetCity, *tile);
        }
    }

    // Unassign specialists that cannot exist (e.g. a specialist building was destroyed).
    for (const auto& [specialistName, maxAmount] : getMaxSpecialists()) {
        if (specialistAllocations[specialistName] > maxAmount) {
            specialistAllocations.put(specialistName, maxAmount);
        }
    }

    const bool manualSpecialists =
        hooks.isCityManualSpecialists && hooks.isCityManualSpecialists(targetCity);

    while (getFreePopulation() < 0) {
        // Evaluate worked tiles (locked tiles receive +10 protection during selection).
        Tile* worstWorkedTile = nullptr;
        float worstTileSelectionScore = 0.0f;
        for (Tile* tile : resolveCityWorkedTiles(hooks, targetCity)) {
            if (tile == nullptr) {
                continue;
            }
            const float selectionScore =
                rankTileForWork(hooks, *tile, targetCity, civ) + (tile->isLocked() ? 10.0f : 0.0f);
            if (worstWorkedTile == nullptr || selectionScore < worstTileSelectionScore) {
                worstWorkedTile = tile;
                worstTileSelectionScore = selectionScore;
            }
        }
        const float valueWorstTile =
            worstWorkedTile == nullptr ? 0.0f : rankTileForWork(hooks, *worstWorkedTile, targetCity, civ);

        // Evaluate specialists.
        std::optional<std::string> worstAutoJob;
        float worstAutoJobRank = 0.0f;
        if (!manualSpecialists) {
            for (const std::string& specName : specialistAllocations.keys()) {
                const float rank = rankSpecialistForWork(hooks, specName, targetCity, {});
                if (!worstAutoJob.has_value() || rank < worstAutoJobRank) {
                    worstAutoJob = specName;
                    worstAutoJobRank = rank;
                }
            }
        }
        float valueWorstSpecialist = 0.0f;
        if (worstAutoJob.has_value()) {
            valueWorstSpecialist = rankSpecialistForWork(hooks, *worstAutoJob, targetCity, {});
        }

        // Unassign population.
        if (worstAutoJob.has_value() && worstWorkedTile != nullptr) {
            // Choose between removing a specialist and removing a tile.
            if (valueWorstTile < valueWorstSpecialist) {
                resolveStopCityWorkingTile(hooks, targetCity, *worstWorkedTile);
            } else {
                specialistAllocations.add(*worstAutoJob, -1);
            }
        } else if (worstAutoJob.has_value()) {
            specialistAllocations.add(*worstAutoJob, -1);
        } else if (worstWorkedTile != nullptr) {
            resolveStopCityWorkingTile(hooks, targetCity, *worstWorkedTile);
        } else {
            // Happens when manualSpecialists == true and population drops below specialist count
            // (e.g. city is being razed). Fall back to removing the worst specialist.
            std::optional<std::string> worstJob;
            float worstJobRank = 0.0f;
            for (const std::string& specName : specialistAllocations.keys()) {
                const float rank = rankSpecialistForWork(hooks, specName, targetCity, {});
                if (!worstJob.has_value() || rank < worstJobRank) {
                    worstJob = specName;
                    worstJobRank = rank;
                }
            }
            if (!worstJob.has_value()) {
                break;
            }
            specialistAllocations.add(*worstJob, -1);
        }
    }
}

Counter<std::string> CityPopulationManager::getMaxSpecialists() const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    Counter<std::string> counter;
    for (const Building* building : resolveCityBuiltBuildings(hooks, targetCity)) {
        if (building != nullptr) {
            counter.add(building->newSpecialists());
        }
    }
    return counter;
}

nlohmann::json CityPopulationManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (population != 1) {
        j["population"] = population;
    }
    if (foodStored != 0) {
        j["foodStored"] = foodStored;
    }
    if (!specialistAllocations.isEmpty()) {
        j["specialistAllocations"] = specialistAllocations.toJson();
    }
    return j;
}

void CityPopulationManager::loadFromJson(const nlohmann::json& j) {
    population = 1;
    foodStored = 0;
    specialistAllocations.clear();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("population"); it != j.end() && !it->is_null()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_number_integer()) {
            population = val.get<int>();
        } else if (val.is_number()) {
            population = static_cast<int>(val.get<double>());
        } else if (val.is_string()) {
            if (const auto parsed = gdx::str::toIntOrNull(val.get_ref<const std::string&>())) {
                population = *parsed;
            }
        }
    }

    if (const auto it = j.find("foodStored"); it != j.end() && !it->is_null()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_number_integer()) {
            foodStored = val.get<int>();
        } else if (val.is_number()) {
            foodStored = static_cast<int>(val.get<double>());
        } else if (val.is_string()) {
            if (const auto parsed = gdx::str::toIntOrNull(val.get_ref<const std::string&>())) {
                foodStored = *parsed;
            }
        }
    }

    if (const auto it = j.find("specialistAllocations"); it != j.end() && !it->is_null()) {
        const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*it);
        specialistAllocations.readFromJson(unwrapped);
    }
}

CityPopulationManager CityPopulationManager::fromJson(const nlohmann::json& j) {
    CityPopulationManager result;
    result.loadFromJson(j);
    return result;
}

void CityPopulationManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(populationHooksMutex());
    populationHooksSlot() = std::move(hooks);
}

CityPopulationManager::RuntimeHooks CityPopulationManager::getRuntimeHooks() {
    return currentHooks();
}

void CityPopulationManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(populationHooksMutex());
    populationHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const CityPopulationManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, CityPopulationManager& manager) {
    manager.loadFromJson(j);
}

} // namespace unciv::logic::city::managers
