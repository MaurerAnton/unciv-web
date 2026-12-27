#include "unciv/logic/city/managers/CityExpansionManager.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <unordered_set>
#include <utility>

namespace unciv::logic::city::managers {

namespace {

using map::HexCoord;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::ruleset::Building;
using models::ruleset::Ruleset;
using models::ruleset::tile::ResourceType;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::TriggerNotificationCategory;
using models::ruleset::unique::TriggerNotificationIcon;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;

std::mutex& expansionHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityExpansionManager::RuntimeHooks& expansionHooksSlot() {
    static CityExpansionManager::RuntimeHooks hooks;
    return hooks;
}

CityExpansionManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(expansionHooksMutex());
    return expansionHooksSlot();
}

constexpr float toPercentMultiplier(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

float parseFloatStrict(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float parameter: " + std::string(text));
    }
    return *parsed;
}

/** Exact mirror of Kotlin's `Double.roundToInt()` (Java `Math.round` / floor(x + 0.5)). */
int kotlinRoundToInt(double value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value to Int");
    }
    if (value > static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value < static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(value + 0.5));
}

TriggerNotificationAction makeLocationAction(const HexCoord& coord) noexcept {
    return TriggerNotificationAction::makeLocation(TriggerHexCoord(coord.x, coord.y));
}

civilization::Civilization* resolveCityCiv(const CityExpansionManager::RuntimeHooks& hooks,
                                           const City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityCiv) {
        return resHooks.getCityCiv(city);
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

std::string resolveCityId(const CityExpansionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityId) {
        return hooks.getCityId(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityId) {
        if (const auto id = ctxHooks.getCityId(&city)) {
            return *id;
        }
    }
    return {};
}

std::string resolveCityName(const CityExpansionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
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

Tile* resolveCityCenterTile(const CityExpansionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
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

HexCoord resolveCityLocation(const CityExpansionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityLocation) {
        return hooks.getCityLocation(city);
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

std::vector<Tile*> resolveCityTiles(const CityExpansionManager::RuntimeHooks& hooks,
                                    const City& city) {
    if (hooks.getCityTiles) {
        return hooks.getCityTiles(city);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityTiles) {
        return resHooks.getCityTiles(city);
    }
    const auto moveHooks = map::mapunit::movement::UnitMovement::getRuntimeHooks();
    if (moveHooks.getCityTiles) {
        return moveHooks.getCityTiles(city);
    }
    return {};
}

std::vector<HexCoord> resolveCityTilePositions(const CityExpansionManager::RuntimeHooks& hooks,
                                               const City& city) {
    if (hooks.getCityTilePositions) {
        return hooks.getCityTilePositions(city);
    }
    const auto tiles = resolveCityTiles(hooks, city);
    std::vector<HexCoord> positions;
    positions.reserve(tiles.size());
    for (const Tile* t : tiles) {
        if (t != nullptr) {
            positions.push_back(t->position);
        }
    }
    return positions;
}

GameInfo* resolveCivGameInfo(const CityExpansionManager::RuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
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

const Ruleset* resolveCityRuleset(const CityExpansionManager::RuntimeHooks& hooks,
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

int resolveCityWorkRange(const CityExpansionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityWorkRange) {
        return hooks.getCityWorkRange(city);
    }
    if (const Ruleset* ruleset = resolveCityRuleset(hooks, city)) {
        return ruleset->modOptions.constants.cityWorkRange;
    }
    return models::ModConstants{}.cityWorkRange;
}

int resolveCityExpandRange(const CityExpansionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityExpandRange) {
        return hooks.getCityExpandRange(city);
    }
    if (const Ruleset* ruleset = resolveCityRuleset(hooks, city)) {
        return ruleset->modOptions.constants.cityExpandRange;
    }
    return models::ModConstants{}.cityExpandRange;
}

float resolveSpeedCultureCostModifier(const CityExpansionManager::RuntimeHooks& hooks,
                                      const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return 1.0f;
    }
    if (hooks.getGameInfoSpeedCultureCostModifier) {
        return hooks.getGameInfoSpeedCultureCostModifier(*gameInfo);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoSpeedModifiers) {
        if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gameInfo)) {
            return mods->cultureCostModifier;
        }
    }
    return 1.0f;
}

float resolveSpeedGoldCostModifier(const CityExpansionManager::RuntimeHooks& hooks,
                                   const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return 1.0f;
    }
    if (hooks.getGameInfoSpeedGoldCostModifier) {
        return hooks.getGameInfoSpeedGoldCostModifier(*gameInfo);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getGameInfoSpeedGoldCostModifier) {
        return mapUnitHooks.getGameInfoSpeedGoldCostModifier(*gameInfo);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoSpeedModifiers) {
        if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gameInfo)) {
            return mods->goldCostModifier;
        }
    }
    return 1.0f;
}

bool resolveIsGameInfoGodMode(const CityExpansionManager::RuntimeHooks& hooks,
                              const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return false;
    }
    if (hooks.isGameInfoGodMode) {
        return hooks.isGameInfoGodMode(*gameInfo);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.isGameInfoGodMode) {
        return tileHooks.isGameInfoGodMode(*gameInfo);
    }
    return false;
}

bool resolveIsCivCityState(const CityExpansionManager::RuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.isCivCityState) {
        return resHooks.isCivCityState(civ);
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

int resolveCivGold(const CityExpansionManager::RuntimeHooks& hooks,
                   const civilization::Civilization& civ) {
    if (hooks.getCivGold) {
        return hooks.getCivGold(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivGold) {
        return mapUnitHooks.getCivGold(civ);
    }
    return 0;
}

void resolveAddCivGold(const CityExpansionManager::RuntimeHooks& hooks,
                       civilization::Civilization& civ,
                       int amount) {
    if (hooks.addCivGold) {
        hooks.addCivGold(civ, amount);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.addCivGold) {
        mapUnitHooks.addCivGold(civ, amount);
    }
}

bool resolveCanCivSeeResource(const CityExpansionManager::RuntimeHooks& hooks,
                              const civilization::Civilization& civ,
                              const TileResource* resource) {
    if (resource == nullptr) {
        return false;
    }
    if (hooks.canCivSeeResource) {
        return hooks.canCivSeeResource(civ, resource);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.canCivSeeResource) {
        return tileHooks.canCivSeeResource(civ, resource);
    }
    return false;
}

bool resolveCivHasExplored(const CityExpansionManager::RuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const Tile& tile) {
    if (hooks.civHasExplored) {
        return hooks.civHasExplored(civ, tile);
    }
    const auto moveHooks = map::mapunit::movement::UnitMovement::getRuntimeHooks();
    if (moveHooks.civHasExplored) {
        return moveHooks.civHasExplored(civ, tile);
    }
    return tile.isExplored(civ);
}

std::vector<City*> resolveCivCities(const CityExpansionManager::RuntimeHooks& hooks,
                                    const civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivCities) {
        return mapUnitHooks.getCivCities(civ);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCivCities) {
        return buildingHooks.getCivCities(civ);
    }
    return {};
}

bool resolveIsCityPuppet(const CityExpansionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.isCityPuppet) {
        return hooks.isCityPuppet(city);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.isCityPuppet) {
        return buildingHooks.isCityPuppet(city);
    }
    return false;
}

bool resolveIsCityWorkingTile(const CityExpansionManager::RuntimeHooks& hooks,
                              const City& city,
                              const Tile& tile) {
    if (hooks.isCityWorkingTile) {
        return hooks.isCityWorkingTile(city, tile);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.isCityWorkingTile) {
        return tileHooks.isCityWorkingTile(city, tile);
    }
    return false;
}

GameContext resolveCityState(const CityExpansionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityState) {
        return resHooks.getCityState(city);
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

void resolveForEachCityMatchingUnique(const CityExpansionManager::RuntimeHooks& hooks,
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

bool resolveCityMatchesInFilter(const CityExpansionManager::RuntimeHooks& hooks,
                                const City& city,
                                std::string_view filter) {
    if (hooks.cityMatchesInFilter) {
        return hooks.cityMatchesInFilter(city, filter);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.cityMatchesInFilter) {
        return tileHooks.cityMatchesInFilter(city, filter);
    }
    return false;
}

void resolveCityReassignPopulationDeferred(const CityExpansionManager::RuntimeHooks& hooks,
                                           City& city) {
    if (hooks.cityReassignPopulationDeferred) {
        hooks.cityReassignPopulationDeferred(city);
        return;
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.cityReassignPopulationDeferred) {
        tileHooks.cityReassignPopulationDeferred(city);
    }
}

void resolveCityAutoAssignPopulation(const CityExpansionManager::RuntimeHooks& hooks, City& city) {
    if (hooks.cityAutoAssignPopulation) {
        hooks.cityAutoAssignPopulation(city);
        return;
    }
    if (hooks.getCityPopulationManager) {
        if (CityPopulationManager* popMgr = hooks.getCityPopulationManager(city)) {
            popMgr->autoAssignPopulation();
        }
    }
}

void resolveUpdateCityStats(const CityExpansionManager::RuntimeHooks& hooks, City& city) {
    if (hooks.updateCityStats) {
        hooks.updateCityStats(city);
        return;
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.updateCityStats) {
        tileHooks.updateCityStats(city);
    }
}

bool resolveCanCivPassThroughTiles(const CityExpansionManager::RuntimeHooks& hooks,
                                   const civilization::Civilization& passingCiv,
                                   const civilization::Civilization& tileOwner) {
    if (hooks.canCivPassThroughTiles) {
        return hooks.canCivPassThroughTiles(passingCiv, tileOwner);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.canCivPassThroughTiles) {
        return tileHooks.canCivPassThroughTiles(passingCiv, tileOwner);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.canCivPassThroughTiles) {
        return mapUnitHooks.canCivPassThroughTiles(passingCiv, tileOwner);
    }
    return false;
}

void resolveAddCivNotification(const CityExpansionManager::RuntimeHooks& hooks,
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

} // namespace

City& CityExpansionManager::getCity() {
    if (city == nullptr) {
        throw std::logic_error("CityExpansionManager.city has not been initialized");
    }
    return *city;
}

const City& CityExpansionManager::getCity() const {
    if (city == nullptr) {
        throw std::logic_error("CityExpansionManager.city has not been initialized");
    }
    return *city;
}

CityExpansionManager CityExpansionManager::clone() const {
    CityExpansionManager toReturn;
    toReturn.cultureStored = cultureStored;
    return toReturn;
}

int CityExpansionManager::tilesClaimed() const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    std::unordered_set<HexCoord> tilesAroundCity;
    if (const Tile* centerTile = resolveCityCenterTile(hooks, targetCity)) {
        for (const Tile* neighbor : centerTile->neighbors()) {
            if (neighbor != nullptr) {
                tilesAroundCity.insert(neighbor->position);
            }
        }
    }

    const HexCoord cityLocation = resolveCityLocation(hooks, targetCity);
    int count = 0;
    for (const HexCoord& pos : resolveCityTilePositions(hooks, targetCity)) {
        if (pos != cityLocation && tilesAroundCity.find(pos) == tilesAroundCity.end()) {
            ++count;
        }
    }
    return count;
}

int CityExpansionManager::getCultureToNextTile() const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    double cultureToNextTile =
        6.0 * std::pow(static_cast<double>(std::max(0, tilesClaimed())) + 1.4813, 1.3);

    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;
    cultureToNextTile *= static_cast<double>(resolveSpeedCultureCostModifier(hooks, gameInfo));

    if (civ != nullptr && resolveIsCivCityState(hooks, *civ)) {
        cultureToNextTile *= static_cast<double>(1.5f); // City-states grow slower (150% cost)
    }

    const GameContext cityState = resolveCityState(hooks, targetCity);
    resolveForEachCityMatchingUnique(
        hooks,
        targetCity,
        UniqueType::BorderGrowthPercentage,
        cityState,
        [&](const Unique& unique) {
            if (unique.params.size() >= 2 &&
                resolveCityMatchesInFilter(hooks, targetCity, unique.params[1])) {
                cultureToNextTile *=
                    static_cast<double>(toPercentMultiplier(parseFloatStrict(unique.params[0])));
            }
        });

    return kotlinRoundToInt(cultureToNextTile);
}

bool CityExpansionManager::canBuyTile(const Tile& tile) const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    if (resolveIsCityPuppet(hooks, targetCity) ||
        (hooks.isCityBeingRazed && hooks.isCityBeingRazed(targetCity))) {
        return false;
    }
    if (tile.getOwner() != nullptr) {
        return false;
    }
    if (hooks.isCityInResistance && hooks.isCityInResistance(targetCity)) {
        return false;
    }

    bool inRange = false;
    if (hooks.cityTilesInRangeContains) {
        inRange = hooks.cityTilesInRangeContains(targetCity, tile);
    } else if (const Tile* centerTile = resolveCityCenterTile(hooks, targetCity)) {
        inRange = tile.aerialDistanceTo(*centerTile) <= resolveCityWorkRange(hooks, targetCity);
    }
    if (!inRange) {
        return false;
    }

    for (const Tile* neighbor : tile.neighbors()) {
        if (neighbor != nullptr && neighbor->getCity() == &targetCity) {
            return true;
        }
    }
    return false;
}

void CityExpansionManager::buyTile(Tile& tile) {
    City& targetCity = getCity();
    const auto hooks = currentHooks();

    const int goldCost = getGoldCostOfTile(tile);
    const std::string cityName = resolveCityName(hooks, targetCity);

    bool hasOwnedNeighbor = false;
    for (const Tile* neighbor : tile.neighbors()) {
        if (neighbor != nullptr && neighbor->getCity() == &targetCity) {
            hasOwnedNeighbor = true;
            break;
        }
    }
    if (!hasOwnedNeighbor) {
        throw TriedToBuyNonContiguousTileException(
            cityName + " tried to buy " + tile.toString() + ", but it owns none of the neighbors");
    }

    civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;
    const int civGold = civ != nullptr ? resolveCivGold(hooks, *civ) : 0;
    const bool godMode = resolveIsGameInfoGodMode(hooks, gameInfo);

    if (civGold < goldCost && !godMode) {
        throw NotEnoughGoldToBuyTileException(
            cityName + " tried to buy " + tile.toString() + ", but lacks gold (cost " +
            std::to_string(goldCost) + ", has " + std::to_string(civGold) + ")");
    }

    if (civ != nullptr) {
        resolveAddCivGold(hooks, *civ, -goldCost);
    }
    takeOwnership(tile);

    // Reapply worked tiles optimization (aka CityFocus) - doing it here means AI profits too.
    resolveCityReassignPopulationDeferred(hooks, targetCity);
}

int CityExpansionManager::getGoldCostOfTile(const Tile& tile, int extraTiles) const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    constexpr int baseCost = 50;
    const Tile* centerTile = resolveCityCenterTile(hooks, targetCity);
    const int distanceFromCenter = centerTile != nullptr ? tile.aerialDistanceTo(*centerTile) : 0;
    double cost = static_cast<double>(baseCost * (distanceFromCenter - 1)) +
                  static_cast<double>(tilesClaimed() + extraTiles) * 5.0;

    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;
    cost *= static_cast<double>(resolveSpeedGoldCostModifier(hooks, gameInfo));

    const GameContext cityState = resolveCityState(hooks, targetCity);
    resolveForEachCityMatchingUnique(
        hooks,
        targetCity,
        UniqueType::TileCostPercentage,
        cityState,
        [&](const Unique& unique) {
            if (unique.params.size() >= 2 &&
                resolveCityMatchesInFilter(hooks, targetCity, unique.params[1])) {
                cost *=
                    static_cast<double>(toPercentMultiplier(parseFloatStrict(unique.params[0])));
            }
        });

    return kotlinRoundToInt(cost);
}

std::vector<Tile*> CityExpansionManager::getChoosableTiles() const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();
    std::vector<Tile*> result;

    const Tile* centerTile = resolveCityCenterTile(hooks, targetCity);
    if (centerTile == nullptr) {
        return result;
    }

    const int expandRange = resolveCityExpandRange(hooks, targetCity);
    for (Tile* tile : centerTile->getTilesInDistance(expandRange)) {
        if (tile != nullptr && tile->getOwner() == nullptr) {
            result.push_back(tile);
        }
    }
    return result;
}

Tile* CityExpansionManager::chooseNewTileToOwn() const {
    Tile* bestTile = nullptr;
    int bestRank = std::numeric_limits<int>::max();

    for (Tile* tile : getChoosableTiles()) {
        if (tile == nullptr) {
            continue;
        }
        const int rank = rankTileForExpansion(*tile);
        if (bestTile == nullptr || rank < bestRank) {
            bestTile = tile;
            bestRank = rank;
        }
    }
    return bestTile;
}

int CityExpansionManager::rankTileForExpansion(const Tile& tile) const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    const Tile* centerTile = resolveCityCenterTile(hooks, targetCity);
    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const int workRange = resolveCityWorkRange(hooks, targetCity);

    const int distance = centerTile != nullptr ? tile.aerialDistanceTo(*centerTile) : 0;

    // Higher score means tile is less likely to be picked.
    int score = distance * 100;

    // Resources are good: fewer points.
    const TileResource* resource = tile.tileResource();
    if (civ != nullptr && resolveCanCivSeeResource(hooks, *civ, resource)) {
        if (resource->resourceType != ResourceType::Bonus) {
            score -= 105;
        } else if (distance <= workRange) {
            score -= 104;
        }
    } else {
        // Water tiles without resources aren't great unless they're Atolls.
        if (tile.isWater) {
            score += 3;
        }
        // Can't work it anyway.
        if (distance > workRange) {
            score += 100;
        }
    }

    if (tile.naturalWonder.has_value()) {
        score -= 105;
    }

    // Straight up take the sum of all yields.
    score -= static_cast<int>(tile.stats.getTileStats(&targetCity, civ).sum());

    // Check if we get access to better tiles from this tile.
    bool adjacentNaturalWonder = false;
    bool isContested = false;

    for (const Tile* adjacentTile : tile.neighbors()) {
        if (adjacentTile == nullptr) {
            continue;
        }
        if (civ == nullptr || !resolveCivHasExplored(hooks, *civ, *adjacentTile) ||
            adjacentTile->getOwner() == civ) {
            continue;
        }
        // The neighbor tile is owned by another civ.
        if (adjacentTile->getOwner() != nullptr) {
            isContested = true;
            continue;
        }
        // The neighbor tile is not owned by anyone.
        const int adjacentDistance =
            centerTile != nullptr ? centerTile->aerialDistanceTo(*adjacentTile) : 0;
        const TileResource* adjacentResource = adjacentTile->tileResource();
        if (resolveCanCivSeeResource(hooks, *civ, adjacentResource) &&
            (adjacentDistance <= workRange ||
             adjacentResource->resourceType != ResourceType::Bonus)) {
            score -= 1;
        }
        if (adjacentTile->naturalWonder.has_value()) {
            if (adjacentDistance <= workRange) {
                adjacentNaturalWonder = true;
            }
            score -= 1;
        }
    }
    if (adjacentNaturalWonder) {
        score -= 1;
    }
    if (isContested) {
        score -= 1;
    }

    // Tiles not adjacent to owned land are very hard to acquire.
    const std::string cityId = resolveCityId(hooks, targetCity);
    bool adjacentToOwnCity = false;
    for (const Tile* neighbor : tile.neighbors()) {
        if (neighbor == nullptr) {
            continue;
        }
        const City* neighborCity = neighbor->getCity();
        if (neighborCity == nullptr) {
            continue;
        }
        if (!cityId.empty()) {
            if (resolveCityId(hooks, *neighborCity) == cityId) {
                adjacentToOwnCity = true;
                break;
            }
        } else if (neighborCity == &targetCity) {
            adjacentToOwnCity = true;
            break;
        }
    }
    if (!adjacentToOwnCity) {
        score += 1000;
    }

    return score;
}

void CityExpansionManager::reset() {
    City& targetCity = getCity();
    const auto hooks = currentHooks();

    // Snapshot tiles because relinquishOwnership mutates city.tiles.
    const std::vector<Tile*> ownedTiles = resolveCityTiles(hooks, targetCity);
    for (Tile* tile : ownedTiles) {
        if (tile != nullptr) {
            relinquishOwnership(*tile);
        }
    }

    // The only way to create a city inside an owned tile is if it's in your territory.
    // Assign control of the central tile to the city so it stays valid and visible.
    Tile* centerTile = resolveCityCenterTile(hooks, targetCity);
    if (centerTile != nullptr) {
        takeOwnership(*centerTile);

        // Can't take ownership of tiles already owned by other cities.
        centerTile->forEachTileInDistance(
            1,
            [](const Tile& t) { return t.getCity() == nullptr; },
            [this](Tile& t) { takeOwnership(t); });
    }
}

std::optional<HexCoord> CityExpansionManager::addNewTileWithCulture() {
    Tile* chosenTile = chooseNewTileToOwn();
    if (chosenTile != nullptr) {
        cultureStored -= getCultureToNextTile();
        takeOwnership(*chosenTile);
        return chosenTile->position;
    }
    return std::nullopt;
}

void CityExpansionManager::relinquishOwnership(Tile& tile) {
    City& targetCity = getCity();
    const auto hooks = currentHooks();

    if (hooks.removeCityTilePosition) {
        hooks.removeCityTilePosition(targetCity, tile.position);
    }

    civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    if (civ != nullptr) {
        for (City* civCity : resolveCivCities(hooks, *civ)) {
            if (civCity != nullptr && resolveIsCityWorkingTile(hooks, *civCity, tile)) {
                if (hooks.stopCityWorkingTile) {
                    hooks.stopCityWorkingTile(*civCity, tile);
                }
                resolveCityAutoAssignPopulation(hooks, *civCity);
            }
        }
    }

    tile.improvementFunctions.removeCreatesOneImprovementMarker();

    tile.setOwningCity(nullptr);

    if (civ != nullptr && hooks.updateCivOurTiles) {
        hooks.updateCivOurTiles(*civ);
    }
    resolveUpdateCityStats(hooks, targetCity);

    tile.history.recordRelinquishOwnership(tile);
}

void CityExpansionManager::takeOwnership(Tile& tile) {
    if (tile.isCityCenter()) {
        throw std::logic_error("Trying to found a city in a tile that already has one");
    }

    City& targetCity = getCity();
    const auto hooks = currentHooks();

    if (City* previousCity = tile.getCity(); previousCity != nullptr) {
        if (previousCity == &targetCity) {
            relinquishOwnership(tile);
        } else if (hooks.getCityExpansionManager) {
            if (CityExpansionManager* prevExpansion =
                    hooks.getCityExpansionManager(*previousCity)) {
                prevExpansion->relinquishOwnership(tile);
            }
        } else if (hooks.relinquishCityTileOwnership) {
            hooks.relinquishCityTileOwnership(*previousCity, tile);
        }
    }

    if (tile.isBarbarianEncampment()) {
        tile.removeImprovement();
    }

    if (hooks.addCityTilePosition) {
        hooks.addCityTilePosition(targetCity, tile.position);
    }
    tile.setOwningCity(&targetCity);
    resolveCityAutoAssignPopulation(hooks, targetCity);

    civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    if (civ != nullptr && hooks.updateCivOurTiles) {
        hooks.updateCivOurTiles(*civ);
    }
    resolveUpdateCityStats(hooks, targetCity);

    // tile.getUnits() returns a freshly allocated snapshot vector, safe while displacing units.
    for (MapUnit* unit : tile.getUnits()) {
        if (unit == nullptr || unit->civ == nullptr || civ == nullptr) {
            continue;
        }
        if (!resolveCanCivPassThroughTiles(hooks, *unit->civ, *civ)) {
            unit->movement.teleportToClosestMoveableTile();
        } else if (unit->civ == civ && unit->isSleeping()) {
            // If the unit is sleeping and is a worker, it might want to build on this tile.
            // Wake it up for the player to notice it.
            if (unit->cache.hasUniqueToBuildImprovements ||
                unit->cache.hasUniqueToCreateWaterImprovements) {
                unit->due = true;
                unit->action = std::nullopt;
            }
        }
    }

    tile.history.recordTakeOwnership(tile);
}

void CityExpansionManager::nextTurn(float culture) {
    City& targetCity = getCity();
    const auto hooks = currentHooks();

    cultureStored += static_cast<int>(culture);
    if (cultureStored >= getCultureToNextTile()) {
        const std::optional<HexCoord> location = addNewTileWithCulture();
        if (location.has_value()) {
            if (civilization::Civilization* civ = resolveCityCiv(hooks, targetCity)) {
                const HexCoord cityLoc = resolveCityLocation(hooks, targetCity);
                const std::string cityName = resolveCityName(hooks, targetCity);
                resolveAddCivNotification(
                    hooks,
                    *civ,
                    "[" + cityName + "] has expanded its borders!",
                    {makeLocationAction(*location), makeLocationAction(cityLoc)},
                    TriggerNotificationCategory::Cities,
                    {std::string(TriggerNotificationIcon::Culture)});
            }
        }
    }
}

void CityExpansionManager::setTransients() {
    City& targetCity = getCity();
    const auto hooks = currentHooks();
    for (Tile* tile : resolveCityTiles(hooks, targetCity)) {
        if (tile != nullptr) {
            tile->setOwningCity(&targetCity);
        }
    }
}

nlohmann::json CityExpansionManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (cultureStored != 0) {
        j["cultureStored"] = cultureStored;
    }
    return j;
}

void CityExpansionManager::loadFromJson(const nlohmann::json& j) {
    cultureStored = 0;
    if (!j.is_object()) {
        return;
    }
    if (const auto it = j.find("cultureStored"); it != j.end() && !it->is_null()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_number_integer()) {
            cultureStored = val.get<int>();
        } else if (val.is_number()) {
            cultureStored = static_cast<int>(val.get<double>());
        } else if (val.is_string()) {
            if (const auto parsed = gdx::str::toIntOrNull(val.get_ref<const std::string&>())) {
                cultureStored = *parsed;
            }
        }
    }
}

CityExpansionManager CityExpansionManager::fromJson(const nlohmann::json& j) {
    CityExpansionManager result;
    result.loadFromJson(j);
    return result;
}

void CityExpansionManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(expansionHooksMutex());
    expansionHooksSlot() = std::move(hooks);
}

CityExpansionManager::RuntimeHooks CityExpansionManager::getRuntimeHooks() {
    return currentHooks();
}

void CityExpansionManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(expansionHooksMutex());
    expansionHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const CityExpansionManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, CityExpansionManager& manager) {
    manager.loadFromJson(j);
}

} // namespace unciv::logic::city::managers
