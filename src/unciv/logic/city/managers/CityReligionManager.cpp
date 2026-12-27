#include "unciv/logic/city/managers/CityReligionManager.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <array>
#include <cmath>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::city::managers {

namespace {

using map::HexCoord;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Counter;
using models::Religion;
using models::ruleset::Building;
using models::ruleset::Speed;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::TriggerNotificationCategory;
using models::ruleset::unique::TriggerNotificationIcon;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueMap;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::stats::Stats;

std::mutex& religionHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityReligionManager::RuntimeHooks& religionHooksSlot() {
    static CityReligionManager::RuntimeHooks hooks;
    return hooks;
}

CityReligionManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(religionHooksMutex());
    return religionHooksSlot();
}

constexpr float toPercentMultiplier(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer parameter: " + std::string(text));
    }
    return *parsed;
}

float parseFloatStrict(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float parameter: " + std::string(text));
    }
    return *parsed;
}

/** Saturating float-to-int conversion matching JVM `Float.toInt()` without C++ UB. */
int safeFloatToInt(float value) noexcept {
    if (std::isnan(value)) {
        return 0;
    }
    if (value >= static_cast<float>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<float>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(value);
}

TriggerNotificationAction makeLocationAction(const HexCoord& coord) noexcept {
    return TriggerNotificationAction::makeLocation(TriggerHexCoord(coord.x, coord.y));
}

civilization::Civilization* resolveCityCiv(const CityReligionManager::RuntimeHooks& hooks,
                                           const City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto popHooks = CityPopulationManager::getRuntimeHooks();
    if (popHooks.getCityCiv) {
        return popHooks.getCityCiv(city);
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.getCityCiv) {
        return expHooks.getCityCiv(city);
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

std::string resolveCityName(const CityReligionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
    }
    const auto popHooks = CityPopulationManager::getRuntimeHooks();
    if (popHooks.getCityName) {
        return popHooks.getCityName(city);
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

Tile* resolveCityCenterTile(const CityReligionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    const auto popHooks = CityPopulationManager::getRuntimeHooks();
    if (popHooks.getCityCenterTile) {
        return popHooks.getCityCenterTile(city);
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

HexCoord resolveCityLocation(const CityReligionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityLocation) {
        return hooks.getCityLocation(city);
    }
    const auto popHooks = CityPopulationManager::getRuntimeHooks();
    if (popHooks.getCityLocation) {
        return popHooks.getCityLocation(city);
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

GameContext resolveCityState(const CityReligionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    const auto popHooks = CityPopulationManager::getRuntimeHooks();
    if (popHooks.getCityState) {
        return popHooks.getCityState(city);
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

int resolveCityPopulation(const CityReligionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityPopulation) {
        return hooks.getCityPopulation(city);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCityPopulation) {
        return buildingHooks.getCityPopulation(city);
    }
    const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
    if (actionHooks.getCityPopulation) {
        return actionHooks.getCityPopulation(city);
    }
    return 1;
}

GameInfo* resolveCivGameInfo(const CityReligionManager::RuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto popHooks = CityPopulationManager::getRuntimeHooks();
    if (popHooks.getCivGameInfo) {
        return popHooks.getCivGameInfo(civ);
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

bool resolveIsGameInfoReligionEnabled(const CityReligionManager::RuntimeHooks& hooks,
                                      const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return false;
    }
    if (hooks.isGameInfoReligionEnabled) {
        return hooks.isGameInfoReligionEnabled(*gameInfo);
    }
    const auto popHooks = CityPopulationManager::getRuntimeHooks();
    if (popHooks.isGameInfoReligionEnabled) {
        return popHooks.isGameInfoReligionEnabled(*gameInfo);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.isGameInfoReligionEnabled) {
        return condHooks.isGameInfoReligionEnabled(*gameInfo);
    }
    return false;
}

float resolveGameInfoSpeedModifier(const CityReligionManager::RuntimeHooks& hooks,
                                   const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return 1.0f;
    }
    if (hooks.getGameInfoSpeedModifier) {
        return hooks.getGameInfoSpeedModifier(*gameInfo);
    }
    const auto popHooks = CityPopulationManager::getRuntimeHooks();
    if (popHooks.getGameInfoSpeedModifier) {
        return popHooks.getGameInfoSpeedModifier(*gameInfo);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getGameInfoSpeedModifier) {
        return tileHooks.getGameInfoSpeedModifier(*gameInfo);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getGameInfoSpeedModifier) {
        return mapUnitHooks.getGameInfoSpeedModifier(*gameInfo);
    }
    return 1.0f;
}

std::vector<const City*> resolveGameInfoCities(const CityReligionManager::RuntimeHooks& hooks,
                                               const GameInfo& gameInfo) {
    if (hooks.getGameInfoCities) {
        return hooks.getGameInfoCities(gameInfo);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getGameInfoCities) {
        return buildingHooks.getGameInfoCities(gameInfo);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoCities) {
        return condHooks.getGameInfoCities(gameInfo);
    }
    return {};
}

const CityReligionManager* resolveCityReligionManager(
    const CityReligionManager::RuntimeHooks& hooks,
    const City& otherCity) {
    if (hooks.getCityReligionManager) {
        return hooks.getCityReligionManager(otherCity);
    }
    const auto popHooks = CityPopulationManager::getRuntimeHooks();
    if (popHooks.getCityReligionManagerConst) {
        return popHooks.getCityReligionManagerConst(otherCity);
    }
    if (popHooks.getCityReligionManager) {
        return popHooks.getCityReligionManager(const_cast<City&>(otherCity));
    }
    return nullptr;
}

GameContext resolveCivState(const CityReligionManager::RuntimeHooks& hooks,
                            const civilization::Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivState) {
        return mapUnitHooks.getCivState(civ);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCivState) {
        return buildingHooks.getCivState(civ);
    }
    return GameContext(const_cast<civilization::Civilization*>(&civ));
}

bool resolveCivHasUnique(const CityReligionManager::RuntimeHooks& hooks,
                         const civilization::Civilization& civ,
                         UniqueType uniqueType) {
    if (hooks.civHasUnique) {
        return hooks.civHasUnique(civ, uniqueType);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.civHasUnique) {
        return buildingHooks.civHasUnique(civ, uniqueType);
    }
    const auto moveHooks = map::mapunit::movement::UnitMovement::getRuntimeHooks();
    if (moveHooks.civHasUnique) {
        return moveHooks.civHasUnique(civ, uniqueType);
    }
    return false;
}

void resolveForEachCivStatsOnAdoptUnique(const CityReligionManager::RuntimeHooks& hooks,
                                         const civilization::Civilization& civ,
                                         UniqueType uniqueType,
                                         const std::function<void(const Unique&)>& op) {
    if (hooks.getCivMatchingUniques) {
        for (const Unique* u : hooks.getCivMatchingUniques(civ, uniqueType)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCivMatchingUniques) {
        for (const Unique* u :
             buildingHooks.getCivMatchingUniques(civ, uniqueType, resolveCivState(hooks, civ))) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, resolveCivState(hooks, civ), op);
    }
}

void resolveForEachCityMatchingUnique(const CityReligionManager::RuntimeHooks& hooks,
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

void resolveForEachCivMatchingUnique(const CityReligionManager::RuntimeHooks& hooks,
                                     const civilization::Civilization& civ,
                                     UniqueType uniqueType,
                                     const GameContext& state,
                                     const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.forEachCivMatchingUnique) {
        mapUnitHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    const auto moveHooks = map::mapunit::movement::UnitMovement::getRuntimeHooks();
    if (moveHooks.forEachCivMatchingUnique) {
        moveHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCivMatchingUniques) {
        for (const Unique* u : buildingHooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

bool resolveCityMatchesInFilter(const CityReligionManager::RuntimeHooks& hooks,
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

bool resolveCivHasExplored(const CityReligionManager::RuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const Tile& tile) {
    if (hooks.civHasExplored) {
        return hooks.civHasExplored(civ, tile);
    }
    const auto expHooks = CityExpansionManager::getRuntimeHooks();
    if (expHooks.civHasExplored) {
        return expHooks.civHasExplored(civ, tile);
    }
    return tile.isExplored(civ);
}

void resolveUpdateCivResources(const CityReligionManager::RuntimeHooks& hooks,
                               civilization::Civilization& civ) {
    if (hooks.updateCivResources) {
        hooks.updateCivResources(civ);
        return;
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.updateCivResources) {
        tileHooks.updateCivResources(civ);
    }
}

void resolveUpdateCityStats(const CityReligionManager::RuntimeHooks& hooks, City& city) {
    if (hooks.updateCityStats) {
        hooks.updateCityStats(city);
        return;
    }
    const auto popHooks = CityPopulationManager::getRuntimeHooks();
    if (popHooks.updateCityStats) {
        popHooks.updateCityStats(city, true);
        return;
    }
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

void resolveAddCivNotification(const CityReligionManager::RuntimeHooks& hooks,
                               civilization::Civilization& civ,
                               const std::string& text,
                               const std::vector<TriggerNotificationAction>& actions,
                               TriggerNotificationCategory category,
                               const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto popHooks = CityPopulationManager::getRuntimeHooks();
    if (popHooks.addCivNotification) {
        popHooks.addCivNotification(civ, text, actions, category, icons);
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

std::string resolveReligionDisplayName(const CityReligionManager::RuntimeHooks& hooks,
                                       const Religion& religion) {
    if (hooks.getReligionDisplayName) {
        return hooks.getReligionDisplayName(religion);
    }
    const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
    if (actionHooks.getReligionDisplayName) {
        return actionHooks.getReligionDisplayName(religion);
    }
    if (hooks.getReligionName) {
        return hooks.getReligionName(religion);
    }
    return {};
}

civilization::Civilization* resolveReligionFoundingCiv(
    const CityReligionManager::RuntimeHooks& hooks,
    const Religion& religion) {
    if (hooks.getReligionFoundingCiv) {
        return hooks.getReligionFoundingCiv(religion);
    }
    const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
    if (actionHooks.getReligionFoundingCiv) {
        return actionHooks.getReligionFoundingCiv(religion);
    }
    return nullptr;
}

bool resolveIsReligionPantheon(const CityReligionManager::RuntimeHooks& hooks,
                               const Religion& religion) {
    if (hooks.isReligionPantheon) {
        return hooks.isReligionPantheon(religion);
    }
    const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
    if (actionHooks.isReligionPantheon) {
        return actionHooks.isReligionPantheon(religion);
    }
    return false;
}

} // namespace

CityReligionManager::CityReligionManager() {
    clearAllPressures();
}

City& CityReligionManager::getCity() {
    if (city == nullptr) {
        throw std::logic_error("CityReligionManager.city has not been initialized");
    }
    return *city;
}

const City& CityReligionManager::getCity() const {
    if (city == nullptr) {
        throw std::logic_error("CityReligionManager.city has not been initialized");
    }
    return *city;
}

CityReligionManager CityReligionManager::clone() const {
    CityReligionManager toReturn;
    toReturn.city = city;
    for (const std::string& adopted : religionsAtSomePointAdopted_) {
        toReturn.religionsAtSomePointAdopted_.insert(adopted);
    }
    toReturn.pressures_.putAll(pressures_);
    toReturn.followers_.putAll(followers_);
    toReturn.religionThisIsTheHolyCityOf = religionThisIsTheHolyCityOf;
    toReturn.isBlockedHolyCity = isBlockedHolyCity;
    return toReturn;
}

void CityReligionManager::setTransients(City& cityRef) {
    setTransients(&cityRef);
}

void CityReligionManager::setTransients(City* cityPtr) {
    city = cityPtr;
    pressureFromAdjacentCitiesCache_.reset();
    // We don't need to check for changes in the majority religion on load.
    if (city != nullptr) {
        updateNumberOfFollowers(false);
    }
}

void CityReligionManager::endTurn() {
    getAffectedBySurroundingCities();
}

const UniqueMap* CityReligionManager::getMajorityReligionUniqueMap() const {
    const Religion* majorityReligion = getMajorityReligion();
    if (majorityReligion == nullptr) {
        return nullptr;
    }
    const auto hooks = currentHooks();
    if (hooks.getReligionFollowerBeliefUniqueMap) {
        return hooks.getReligionFollowerBeliefUniqueMap(*majorityReligion);
    }
    return nullptr;
}

GameContext CityReligionManager::getCityStateContext() const {
    if (city == nullptr) {
        return GameContext::emptyState();
    }
    return resolveCityState(currentHooks(), *city);
}

std::vector<const Unique*> CityReligionManager::getUniques(UniqueType uniqueType) const {
    const UniqueMap* uniqueMap = getMajorityReligionUniqueMap();
    if (uniqueMap == nullptr) {
        return {};
    }
    return uniqueMap->getUniques(uniqueType);
}

std::vector<const Unique*> CityReligionManager::getAllUniques() const {
    const UniqueMap* uniqueMap = getMajorityReligionUniqueMap();
    if (uniqueMap == nullptr) {
        return {};
    }
    return uniqueMap->getAllUniques();
}

void CityReligionManager::clearAllPressures() {
    pressures_.clear();
    // Add pressure for following no religion as a failsafe so there is always some
    // pressure and we never divide by 0. Removed when updating followers so it never
    // becomes the majority religion (`std::nullopt` is used instead).
    pressures_.add(std::string(NO_RELIGION_NAME), 100);
}

void CityReligionManager::addPressure(const std::string& religionName,
                                      int amount,
                                      bool shouldUpdateFollowers) {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();
    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;
    if (!resolveIsGameInfoReligionEnabled(hooks, gameInfo)) {
        return; // No religion, no pressures.
    }

    pressures_.add(religionName, amount);

    if (shouldUpdateFollowers) {
        updateNumberOfFollowers();
    }
}

void CityReligionManager::removeAllPressuresExceptFor(const std::string& religion) {
    const std::string noReligion(NO_RELIGION_NAME);
    const int pressureFromThisReligion = pressures_[religion];
    // Atheism is never removed.
    const int pressureFromAtheism = pressures_[noReligion];
    clearAllPressures();
    pressures_.add(religion, pressureFromThisReligion);
    if (pressureFromAtheism != 0) {
        pressures_.put(noReligion, pressureFromAtheism);
    }
    updateNumberOfFollowers();
}

void CityReligionManager::updatePressureOnPopulationChange(int populationChangeAmount) {
    const std::optional<std::string> majorityName = getMajorityReligionName();
    const std::string majorityReligion =
        majorityName.has_value() ? *majorityName : std::string(NO_RELIGION_NAME);

    if (populationChangeAmount > 0) {
        addPressure(majorityReligion, 100 * populationChangeAmount);
    } else {
        updateNumberOfFollowers();
    }
}

void CityReligionManager::triggerReligionAdoption(const std::string& newMajorityReligion) {
    City& targetCity = getCity();
    const auto hooks = currentHooks();

    civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;
    const Religion* newMajorityReligionObject =
        (gameInfo != nullptr && hooks.getGameInfoReligion)
            ? hooks.getGameInfoReligion(*gameInfo, newMajorityReligion)
            : nullptr;

    const std::string cityName = resolveCityName(hooks, targetCity);
    const HexCoord cityLoc = resolveCityLocation(hooks, targetCity);
    const std::string displayName =
        newMajorityReligionObject != nullptr
            ? resolveReligionDisplayName(hooks, *newMajorityReligionObject)
            : newMajorityReligion;

    if (civ != nullptr) {
        resolveAddCivNotification(
            hooks,
            *civ,
            "Your city [" + cityName + "] was converted to [" + displayName + "]!",
            {makeLocationAction(cityLoc)},
            TriggerNotificationCategory::Religion,
            {std::string(TriggerNotificationIcon::Faith)});
    }

    if (religionsAtSomePointAdopted_.contains(newMajorityReligion)) {
        return;
    }

    civilization::Civilization* religionOwningCiv =
        newMajorityReligionObject != nullptr
            ? resolveReligionFoundingCiv(hooks, *newMajorityReligionObject)
            : nullptr;

    if (religionOwningCiv != nullptr &&
        resolveCivHasUnique(hooks, *religionOwningCiv, UniqueType::StatsWhenAdoptingReligion)) {
        const float speedMod = resolveGameInfoSpeedModifier(hooks, gameInfo);
        Stats statsGranted;
        bool hasAnyUnique = false;
        resolveForEachCivStatsOnAdoptUnique(
            hooks,
            *religionOwningCiv,
            UniqueType::StatsWhenAdoptingReligion,
            [&](const Unique& unique) {
                hasAnyUnique = true;
                const float mult = !unique.isModifiedByGameSpeed() ? 1.0f : speedMod;
                statsGranted.add(unique.stats().times(mult));
            });
        if (hasAnyUnique) {
            for (const auto& [statKey, value] : statsGranted) {
                if (hooks.addCivStat) {
                    hooks.addCivStat(*religionOwningCiv, statKey, static_cast<int>(value));
                }
            }

            const std::string statsText = statsGranted.toString();
            const Tile* centerTile = resolveCityCenterTile(hooks, targetCity);
            if (centerTile != nullptr &&
                resolveCivHasExplored(hooks, *religionOwningCiv, *centerTile)) {
                resolveAddCivNotification(
                    hooks,
                    *religionOwningCiv,
                    "You gained [" + statsText + "] as your religion was spread to [" +
                        cityName + "]",
                    {makeLocationAction(cityLoc)},
                    TriggerNotificationCategory::Religion,
                    {std::string(TriggerNotificationIcon::Faith)});
            } else {
                resolveAddCivNotification(
                    hooks,
                    *religionOwningCiv,
                    "You gained [" + statsText +
                        "] as your religion was spread to an unknown city",
                    {makeLocationAction(cityLoc)},
                    TriggerNotificationCategory::Religion,
                    {std::string(TriggerNotificationIcon::Faith)});
            }
        }
    }

    religionsAtSomePointAdopted_.insert(newMajorityReligion);
}

void CityReligionManager::updateNumberOfFollowers(bool checkForReligionAdoption) {
    City& targetCity = getCity();
    const auto hooks = currentHooks();

    const std::optional<std::string> oldMajorityReligion =
        checkForReligionAdoption ? getMajorityReligionName() : std::nullopt;

    const Counter<std::string> previousFollowers = followers_.clone();
    followers_.clear();

    const int population = resolveCityPopulation(hooks, targetCity);
    if (population <= 0) {
        return;
    }

    gdx::OrderedMap<std::string, float> remainders;
    const int pressurePerFollower = pressures_.sumValues() / population;

    // First give each religion an approximate share based on pressure.
    for (const auto& [religion, pressure] : pressures_) {
        const float quotient =
            pressurePerFollower != 0
                ? static_cast<float>(pressure) / static_cast<float>(pressurePerFollower)
                : (pressure > 0 ? std::numeric_limits<float>::infinity()
                                : (pressure < 0 ? -std::numeric_limits<float>::infinity() : 0.0f));
        const int followersOfThisReligion = safeFloatToInt(quotient);
        followers_.add(religion, followersOfThisReligion);
        remainders.put(
            religion,
            static_cast<float>(pressure) -
                static_cast<float>(followersOfThisReligion) *
                    static_cast<float>(pressurePerFollower));
    }

    int unallocatedPopulation = population - followers_.sumValues();

    // Divide up the remaining population by largest remainder.
    while (unallocatedPopulation > 0) {
        const std::string* largestKey = nullptr;
        float largestVal = 0.0f;
        for (const auto& [relKey, remVal] : remainders) {
            if (largestKey == nullptr || remVal > largestVal) {
                largestKey = &relKey;
                largestVal = remVal;
            }
        }
        if (largestKey == nullptr) {
            followers_.add(std::string(NO_RELIGION_NAME), unallocatedPopulation);
            break;
        }
        const std::string chosenKey = *largestKey;
        followers_.add(chosenKey, 1);
        remainders.put(chosenKey, 0.0f);
        unallocatedPopulation -= 1;
    }

    followers_.remove(std::string(NO_RELIGION_NAME));

    if (checkForReligionAdoption) {
        const std::optional<std::string> newMajorityReligion = getMajorityReligionName();
        if (oldMajorityReligion != newMajorityReligion && newMajorityReligion.has_value()) {
            triggerReligionAdoption(*newMajorityReligion);
        }
        if (oldMajorityReligion != newMajorityReligion) {
            if (civilization::Civilization* civ = resolveCityCiv(hooks, targetCity)) {
                // Follower uniques can provide resources.
                resolveUpdateCivResources(hooks, *civ);
            }
        }
        if (followers_ != previousFollowers) {
            resolveUpdateCityStats(hooks, targetCity);
        }
    }
}

int CityReligionManager::getFollowersOfMajorityReligion() const {
    const std::optional<std::string> majorityReligion = getMajorityReligionName();
    if (!majorityReligion.has_value()) {
        return 0;
    }
    return followers_[*majorityReligion];
}

int CityReligionManager::getFollowersOfOtherReligionsThan(std::string_view religion) const {
    int sum = 0;
    for (const auto& [key, count] : followers_) {
        if (key != religion) {
            sum += count;
        }
    }
    return sum;
}

void CityReligionManager::removeUnknownPantheons() {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;

    // Copy the keys because we might modify pressures_.
    for (const std::string& pressure : pressures_.keys()) {
        if (pressure == NO_RELIGION_NAME) {
            continue;
        }
        const Religion* correspondingReligion =
            (gameInfo != nullptr && hooks.getGameInfoReligion)
                ? hooks.getGameInfoReligion(*gameInfo, pressure)
                : nullptr;
        if (correspondingReligion != nullptr &&
            resolveIsReligionPantheon(hooks, *correspondingReligion) &&
            resolveReligionFoundingCiv(hooks, *correspondingReligion) != civ) {
            pressures_.remove(pressure);
        }
    }
    updateNumberOfFollowers();
}

std::optional<std::string> CityReligionManager::getMajorityReligionName() const {
    if (followers_.isEmpty()) {
        return std::nullopt;
    }

    const City& targetCity = getCity();
    const auto hooks = currentHooks();
    const int population = resolveCityPopulation(hooks, targetCity);

    int maxFollowers = 0;
    int religiousFollowers = 0;
    for (const auto& [religion, count] : followers_) {
        (void)religion;
        religiousFollowers += count;
        if (count > maxFollowers) {
            maxFollowers = count;
        }
    }
    if (maxFollowers * 2 < population) {
        return std::nullopt;
    }

    // `followers_` omits NO_RELIGION_NAME; atheists are the remaining population.
    const int atheists = population - religiousFollowers;
    if (atheists > maxFollowers) {
        return std::nullopt;
    }

    std::optional<std::string> winner;
    int winnerPressure = -1;
    bool tied = false;
    for (const auto& [religion, count] : followers_) {
        if (count != maxFollowers) {
            continue;
        }
        const int pressure = pressures_[religion];
        if (!winner.has_value() || pressure > winnerPressure) {
            winner = religion;
            winnerPressure = pressure;
            tied = false;
        } else if (pressure == winnerPressure) {
            tied = true;
        }
    }
    if (atheists == maxFollowers) {
        const int atheistPressure = pressures_[std::string(NO_RELIGION_NAME)];
        if (atheistPressure > winnerPressure) {
            return std::nullopt;
        }
        if (atheistPressure == winnerPressure) {
            tied = true;
        }
    }
    return tied ? std::nullopt : winner;
}

const Religion* CityReligionManager::getMajorityReligion() const {
    const std::optional<std::string> majorityReligionName = getMajorityReligionName();
    if (!majorityReligionName.has_value()) {
        return nullptr;
    }
    const City& targetCity = getCity();
    const auto hooks = currentHooks();
    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;
    if (gameInfo == nullptr || !hooks.getGameInfoReligion) {
        return nullptr;
    }
    return hooks.getGameInfoReligion(*gameInfo, *majorityReligionName);
}

int CityReligionManager::getPressureFromAdjacentCities() const {
    if (pressureFromAdjacentCitiesCache_.has_value()) {
        return *pressureFromAdjacentCitiesCache_;
    }
    const City& targetCity = getCity();
    const auto hooks = currentHooks();
    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;
    const int value = (gameInfo != nullptr && hooks.getGameInfoReligiousPressureAdjacentCity)
                          ? hooks.getGameInfoReligiousPressureAdjacentCity(*gameInfo)
                          : Speed::DEFAULT_RELIGIOUS_PRESSURE_ADJACENT_CITY;
    pressureFromAdjacentCitiesCache_ = value;
    return value;
}

void CityReligionManager::getAffectedBySurroundingCities() {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();
    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;
    if (!resolveIsGameInfoReligionEnabled(hooks, gameInfo)) {
        return; // No religion, no spreading.
    }

    // Do not update followers until all surrounding pressures have been added so only
    // the final majority religion triggers adoption notifications.
    const bool holyCity = hooks.isCityHolyCity
                              ? hooks.isCityHolyCity(targetCity)
                              : (religionThisIsTheHolyCityOf.has_value() && !isBlockedHolyCity);
    if (holyCity && religionThisIsTheHolyCityOf.has_value()) {
        addPressure(*religionThisIsTheHolyCityOf, 5 * getPressureFromAdjacentCities(), false);
    }

    const Tile* thisCenter = resolveCityCenterTile(hooks, targetCity);
    if (gameInfo != nullptr && thisCenter != nullptr) {
        for (const City* otherCity : resolveGameInfoCities(hooks, *gameInfo)) {
            if (otherCity == nullptr || otherCity == &targetCity) {
                continue;
            }
            const CityReligionManager* otherReligion = resolveCityReligionManager(hooks, *otherCity);
            if (otherReligion == nullptr) {
                continue;
            }
            const std::optional<std::string> majorityReligionOfCity =
                otherReligion->getMajorityReligionName();
            if (!majorityReligionOfCity.has_value()) {
                continue;
            }
            const Religion* relObj = hooks.getGameInfoReligion
                                         ? hooks.getGameInfoReligion(*gameInfo, *majorityReligionOfCity)
                                         : nullptr;
            if (relObj == nullptr ||
                !hooks.isReligionMajorReligion ||
                !hooks.isReligionMajorReligion(*relObj)) {
                continue;
            }
            const Tile* otherCenter = resolveCityCenterTile(hooks, *otherCity);
            if (otherCenter == nullptr) {
                continue;
            }
            if (otherCenter->aerialDistanceTo(*thisCenter) > otherReligion->getSpreadRange()) {
                continue;
            }
            addPressure(
                *majorityReligionOfCity,
                otherReligion->pressureAmountToAdjacentCities(targetCity),
                false);
        }
    }

    updateNumberOfFollowers();
}

int CityReligionManager::getSpreadRange() const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    int spreadRange = 10;

    const GameContext cityState = resolveCityState(hooks, targetCity);
    resolveForEachCityMatchingUnique(
        hooks,
        targetCity,
        UniqueType::ReligionSpreadDistance,
        cityState,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                spreadRange += parseIntStrict(unique.params[0]);
            }
        });

    if (const Religion* majorityReligion = getMajorityReligion()) {
        if (const civilization::Civilization* foundingCiv =
                resolveReligionFoundingCiv(hooks, *majorityReligion)) {
            resolveForEachCivMatchingUnique(
                hooks,
                *foundingCiv,
                UniqueType::ReligionSpreadDistance,
                resolveCivState(hooks, *foundingCiv),
                [&](const Unique& unique) {
                    if (!unique.params.empty()) {
                        spreadRange += parseIntStrict(unique.params[0]);
                    }
                });
        }
    }

    return spreadRange;
}

Counter<std::string> CityReligionManager::getPressuresFromSurroundingCities() const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    Counter<std::string> addedPressure;
    const bool holyCity = hooks.isCityHolyCity
                              ? hooks.isCityHolyCity(targetCity)
                              : (religionThisIsTheHolyCityOf.has_value() && !isBlockedHolyCity);
    if (holyCity && religionThisIsTheHolyCityOf.has_value()) {
        addedPressure.put(*religionThisIsTheHolyCityOf, 5 * getPressureFromAdjacentCities());
    }

    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    const GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;
    const Tile* thisCenter = resolveCityCenterTile(hooks, targetCity);

    if (gameInfo != nullptr && thisCenter != nullptr) {
        for (const City* otherCity : resolveGameInfoCities(hooks, *gameInfo)) {
            if (otherCity == nullptr || otherCity == &targetCity) {
                continue;
            }
            const CityReligionManager* otherReligion = resolveCityReligionManager(hooks, *otherCity);
            if (otherReligion == nullptr) {
                continue;
            }
            const Tile* otherCenter = resolveCityCenterTile(hooks, *otherCity);
            if (otherCenter == nullptr) {
                continue;
            }
            if (otherCenter->aerialDistanceTo(*thisCenter) > otherReligion->getSpreadRange()) {
                continue;
            }
            const Religion* majorityReligionOfCity = otherReligion->getMajorityReligion();
            if (majorityReligionOfCity == nullptr ||
                !hooks.isReligionMajorReligion ||
                !hooks.isReligionMajorReligion(*majorityReligionOfCity)) {
                continue;
            }
            const std::string relName =
                hooks.getReligionName ? hooks.getReligionName(*majorityReligionOfCity)
                                      : otherReligion->getMajorityReligionName().value_or("");
            if (!relName.empty()) {
                addedPressure.add(
                    relName, otherReligion->pressureAmountToAdjacentCities(targetCity));
            }
        }
    }

    return addedPressure;
}

bool CityReligionManager::isProtectedByInquisitor(
    const std::optional<std::string>& fromReligion) const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    const Tile* centerTile = resolveCityCenterTile(hooks, targetCity);
    if (centerTile == nullptr) {
        return false;
    }

    for (const Tile* tile : centerTile->getTilesInDistance(1)) {
        if (tile == nullptr) {
            continue;
        }
        const std::array<const MapUnit*, 2> units = {
            tile->civilianUnit.get(), tile->militaryUnit.get()
        };
        for (const MapUnit* unit : units) {
            if (unit != nullptr &&
                unit->religion.has_value() &&
                (!fromReligion.has_value() || *unit->religion != *fromReligion) &&
                unit->hasUnique(UniqueType::PreventSpreadingReligion)) {
                return true;
            }
        }
    }
    return false;
}

int CityReligionManager::pressureAmountToAdjacentCities(const City& pressuredCity) const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    float pressure = static_cast<float>(getPressureFromAdjacentCities());

    // Follower beliefs of this religion.
    const GameContext cityState = resolveCityState(hooks, targetCity);
    resolveForEachCityMatchingUnique(
        hooks,
        targetCity,
        UniqueType::NaturalReligionSpreadStrength,
        cityState,
        [&](const Unique& unique) {
            if (unique.params.size() >= 2 &&
                resolveCityMatchesInFilter(hooks, pressuredCity, unique.params[1])) {
                pressure *= toPercentMultiplier(parseFloatStrict(unique.params[0]));
            }
        });

    // Founder beliefs of this religion.
    if (const Religion* majorityReligion = getMajorityReligion()) {
        if (const civilization::Civilization* foundingCiv =
                resolveReligionFoundingCiv(hooks, *majorityReligion)) {
            resolveForEachCivMatchingUnique(
                hooks,
                *foundingCiv,
                UniqueType::NaturalReligionSpreadStrength,
                resolveCivState(hooks, *foundingCiv),
                [&](const Unique& unique) {
                    if (unique.params.size() >= 2 &&
                        resolveCityMatchesInFilter(hooks, pressuredCity, unique.params[1])) {
                        pressure *= toPercentMultiplier(parseFloatStrict(unique.params[0]));
                    }
                });
        }
    }

    return static_cast<int>(pressure);
}

int CityReligionManager::getPressureDeficit(const std::optional<std::string>& otherReligion) const {
    const Counter<std::string> pressures = getPressures();
    const std::optional<std::string> majorityName = getMajorityReligionName();
    const int majorityPressure = majorityName.has_value() ? pressures[*majorityName] : 0;
    const int otherPressure = otherReligion.has_value() ? pressures[*otherReligion] : 0;
    return majorityPressure - otherPressure;
}

nlohmann::json CityReligionManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    if (!religionsAtSomePointAdopted_.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& rel : religionsAtSomePointAdopted_) {
            arr.push_back(rel);
        }
        j["religionsAtSomePointAdopted"] = std::move(arr);
    }

    if (!pressures_.isEmpty()) {
        j["pressures"] = pressures_.toJson();
    }

    if (religionThisIsTheHolyCityOf.has_value()) {
        j["religionThisIsTheHolyCityOf"] = *religionThisIsTheHolyCityOf;
    }

    if (isBlockedHolyCity) {
        j["isBlockedHolyCity"] = isBlockedHolyCity;
    }

    return j;
}

void CityReligionManager::loadFromJson(const nlohmann::json& j) {
    religionsAtSomePointAdopted_.clear();
    clearAllPressures();
    followers_.clear();
    pressureFromAdjacentCitiesCache_.reset();
    religionThisIsTheHolyCityOf = std::nullopt;
    isBlockedHolyCity = false;

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("religionsAtSomePointAdopted"); it != j.end() && !it->is_null()) {
        const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*it);
        const nlohmann::json* arrayPtr = nullptr;
        if (unwrapped.is_array()) {
            arrayPtr = &unwrapped;
        } else if (unwrapped.is_object()) {
            if (const auto itemsIt = unwrapped.find("items");
                itemsIt != unwrapped.end() && itemsIt->is_array()) {
                arrayPtr = &(*itemsIt);
            }
        }
        if (arrayPtr != nullptr) {
            for (const auto& elem : *arrayPtr) {
                const nlohmann::json& elemVal = unciv::json::detail::unwrapGdxValue(elem);
                if (elemVal.is_string()) {
                    religionsAtSomePointAdopted_.insert(elemVal.get<std::string>());
                }
            }
        }
    }

    if (const auto it = j.find("pressures"); it != j.end() && !it->is_null()) {
        const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*it);
        pressures_.clear();
        pressures_.readFromJson(unwrapped);
    }

    if (const auto it = j.find("religionThisIsTheHolyCityOf"); it != j.end() && !it->is_null()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_string()) {
            religionThisIsTheHolyCityOf = val.get<std::string>();
        }
    }

    if (const auto it = j.find("isBlockedHolyCity"); it != j.end() && !it->is_null()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_boolean()) {
            isBlockedHolyCity = val.get<bool>();
        } else if (val.is_string()) {
            isBlockedHolyCity = gdx::str::equalsIgnoreCase(
                gdx::str::trim(val.get_ref<const std::string&>()), "true");
        } else if (val.is_number()) {
            isBlockedHolyCity = val.get<double>() != 0.0;
        }
    }
}

CityReligionManager CityReligionManager::fromJson(const nlohmann::json& j) {
    CityReligionManager result;
    result.loadFromJson(j);
    return result;
}

void CityReligionManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(religionHooksMutex());
    religionHooksSlot() = std::move(hooks);
}

CityReligionManager::RuntimeHooks CityReligionManager::getRuntimeHooks() {
    return currentHooks();
}

void CityReligionManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(religionHooksMutex());
    religionHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const CityReligionManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, CityReligionManager& manager) {
    manager.loadFromJson(j);
}

} // namespace unciv::logic::city::managers
