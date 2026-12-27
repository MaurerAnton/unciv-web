#include "unciv/logic/civilization/managers/UnitManager.hpp"

#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::civilization::managers {

namespace {

using city::City;
using city::managers::CityReligionManager;
using map::HexCoord;
using map::TileMap;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Religion;
using models::Spy;
using models::ruleset::Building;
using models::ruleset::Ruleset;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTarget;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;

std::mutex& unitManagerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitManager::RuntimeHooks& unitManagerHooksSlot() {
    static UnitManager::RuntimeHooks hooks;
    return hooks;
}

UnitManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(unitManagerHooksMutex());
    return unitManagerHooksSlot();
}

// --- Runtime hook fallback resolvers ---

GameInfo* resolveCivGameInfo(const UnitManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivGameInfo) {
        return spyHooks.getCivGameInfo(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivGameInfo) {
        return actionHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveGameInfoRuleset(const UnitManager::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoRuleset) {
        return unitHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoRuleset) {
        return tileHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getGameInfoRuleset) {
        return spyHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoRuleset) {
        return condHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getGameInfoRuleset) {
        return triggerHooks.getGameInfoRuleset(&gameInfo);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoRuleset) {
        return actionHooks.getGameInfoRuleset(gameInfo);
    }
    return nullptr;
}

TileMap* resolveGameInfoTileMap(const UnitManager::RuntimeHooks& hooks,
                                GameInfo& gameInfo,
                                Civilization& civ) {
    if (hooks.getGameInfoTileMap) {
        return hooks.getGameInfoTileMap(gameInfo);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getGameInfoTileMap) {
        return spyHooks.getGameInfoTileMap(gameInfo);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivTileMap) {
        return popupHooks.getCivTileMap(civ);
    }
    return nullptr;
}

bool resolveIsGameInfoReligionEnabled(const UnitManager::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo) {
    if (hooks.isGameInfoReligionEnabled) {
        return hooks.isGameInfoReligionEnabled(gameInfo);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks();
        relHooks.isGameInfoReligionEnabled) {
        return relHooks.isGameInfoReligionEnabled(gameInfo);
    }
    if (const auto popHooks = city::managers::CityPopulationManager::getRuntimeHooks();
        popHooks.isGameInfoReligionEnabled) {
        return popHooks.isGameInfoReligionEnabled(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.isGameInfoReligionEnabled) {
        return condHooks.isGameInfoReligionEnabled(gameInfo);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.isGameInfoReligionEnabled) {
        return actionHooks.isGameInfoReligionEnabled(gameInfo);
    }
    return false;
}

std::vector<Civilization*> resolveGameInfoAliveCityStates(const UnitManager::RuntimeHooks& hooks,
                                                          const GameInfo& gameInfo) {
    if (hooks.getGameInfoAliveCityStates) {
        return hooks.getGameInfoAliveCityStates(gameInfo);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoAliveCityStates) {
        return unitHooks.getGameInfoAliveCityStates(gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoAliveCityStates) {
        return tileHooks.getGameInfoAliveCityStates(gameInfo);
    }
    return {};
}

GameContext resolveCivState(const UnitManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivState) {
        return spyHooks.getCivState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivState) {
        return triggerHooks.getCivState(&civ);
    }
    if (const auto buildingHooks = Building::getRuntimeHooks(); buildingHooks.getCivState) {
        return buildingHooks.getCivState(civ);
    }
    return GameContext(const_cast<Civilization*>(&civ));
}

std::vector<City*> resolveCivCities(const UnitManager::RuntimeHooks& hooks,
                                    const Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivCities) {
        return popupHooks.getCivCities(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivCities) {
        return actionHooks.getCivCities(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivCities) {
        return baseUnitHooks.getCivCities(civ);
    }
    return {};
}

const BaseUnit* resolveCivEquivalentUnit(const UnitManager::RuntimeHooks& hooks,
                                         const Civilization& civ,
                                         const BaseUnit& baseUnit) {
    if (hooks.getCivEquivalentUnit) {
        if (const BaseUnit* eq = hooks.getCivEquivalentUnit(civ, baseUnit)) {
            return eq;
        }
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivEquivalentUnit) {
        if (const BaseUnit* eq = triggerHooks.getCivEquivalentUnit(&civ, &baseUnit)) {
            return eq;
        }
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivEquivalentUnit) {
        if (const BaseUnit* eq = unitHooks.getCivEquivalentUnit(civ, baseUnit.name)) {
            return eq;
        }
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivEquivalentUnit) {
        if (const BaseUnit* eq = actionHooks.getCivEquivalentUnit(civ, baseUnit.name)) {
            return eq;
        }
    }
    return &baseUnit;
}

const Religion* resolveCivReligion(const UnitManager::RuntimeHooks& hooks,
                                   const Civilization& civ) {
    if (hooks.getCivReligion) {
        return hooks.getCivReligion(civ);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivReligion) {
        return actionHooks.getCivReligion(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getCivReligion) {
        return condHooks.getCivReligion(civ);
    }
    return nullptr;
}

void resolveForEachCivMatchingUnique(const UnitManager::RuntimeHooks& hooks,
                                     const Civilization& civ,
                                     UniqueType uniqueType,
                                     const GameContext& state,
                                     const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivMatchingUnique) {
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.forEachCivMatchingUnique) {
        spyHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    } else if (spyHooks.getCivMatchingUniques) {
        for (const Unique* u : spyHooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    if (const auto buildingHooks = Building::getRuntimeHooks();
        buildingHooks.getCivMatchingUniques) {
        for (const Unique* u : buildingHooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

void resolveForEachCivTriggeredUnique(
    const UnitManager::RuntimeHooks& hooks,
    const Civilization& civ,
    UniqueType trigger,
    const GameContext& state,
    const std::function<bool(const Unique&)>& triggerFilter,
    const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivTriggeredUnique) {
        hooks.forEachCivTriggeredUnique(civ, trigger, state, triggerFilter, op);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivTriggeredUnique) {
        unitHooks.forEachCivTriggeredUnique(civ, trigger, state, triggerFilter, op);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivTriggeredUniques) {
        for (const Unique* u : tileHooks.getCivTriggeredUniques(civ, trigger, state, triggerFilter)) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

void resolveUpdateCivResources(const UnitManager::RuntimeHooks& hooks, Civilization& civ) {
    if (hooks.updateCivResources) {
        hooks.updateCivResources(civ);
        return;
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.updateCivResources) {
        relHooks.updateCivResources(civ);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.updateCivResources) {
        tileHooks.updateCivResources(civ);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.updateCivResources) {
        triggerHooks.updateCivResources(&civ);
        return;
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.updateCivResources) {
        actionHooks.updateCivResources(civ);
    }
}

void resolveUpdateCivStatsForNextTurn(const UnitManager::RuntimeHooks& hooks, Civilization& civ) {
    if (hooks.updateCivStatsForNextTurn) {
        hooks.updateCivStatsForNextTurn(civ);
        return;
    }
    if (const auto tileMapHooks = TileMap::getRuntimeHooks();
        tileMapHooks.updateCivStatsForNextTurn) {
        tileMapHooks.updateCivStatsForNextTurn(civ);
    }
}

void resolveAddCivNotification(const UnitManager::RuntimeHooks& hooks,
                               Civilization& civ,
                               const std::string& text,
                               const std::vector<std::shared_ptr<NotificationAction>>& actions,
                               NotificationCategory category,
                               const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.addCivNotification) {
        popupHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addNotification) {
        std::vector<TriggerNotificationAction> triggerActions;
        for (const auto& action : actions) {
            if (const auto* unitAction = dynamic_cast<const MapUnitAction*>(action.get())) {
                triggerActions.push_back(TriggerNotificationAction::makeMapUnit(
                    TriggerHexCoord(unitAction->location().x, unitAction->location().y),
                    unitAction->id()));
            } else if (const auto* locAction = dynamic_cast<const LocationAction*>(action.get())) {
                triggerActions.push_back(TriggerNotificationAction::makeLocation(
                    TriggerHexCoord(locAction->location().x, locAction->location().y)));
            }
        }
        triggerHooks.addNotification(&civ, text, triggerActions,
                                     NotificationCategoryUtil::toTriggerCategory(category), icons);
    }
}

std::string resolveCityName(const UnitManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.getCityName) {
        return relHooks.getCityName(city);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCityName) {
        return tileHooks.getCityName(city);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityName) {
        return actionHooks.getCityName(city);
    }
    return {};
}

HexCoord resolveCityLocation(const UnitManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityLocation) {
        return hooks.getCityLocation(city);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.getCityLocation) {
        return relHooks.getCityLocation(city);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCityLocation) {
        return tileHooks.getCityLocation(city);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCityLocation) {
        return popupHooks.getCityLocation(city);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityLocation) {
        return actionHooks.getCityLocation(city);
    }
    return HexCoord::Zero;
}

GameContext resolveCityState(const UnitManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.getCityState) {
        return relHooks.getCityState(city);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCityState) {
        return unitHooks.getCityState(city);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCityState) {
        return baseUnitHooks.getCityState(city);
    }
    if (const auto buildingHooks = Building::getRuntimeHooks(); buildingHooks.getCityState) {
        return buildingHooks.getCityState(city);
    }
    return GameContext(const_cast<City*>(&city));
}

bool resolveIsCityNaval(const UnitManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.isCityNaval) {
        return hooks.isCityNaval(city);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.isCityNaval) {
        return baseUnitHooks.isCityNaval(city);
    }
    return false;
}

std::optional<std::string> resolveCityMajorityReligionName(
    const UnitManager::RuntimeHooks& hooks,
    const City& city) {
    if (hooks.getCityMajorityReligionName) {
        return hooks.getCityMajorityReligionName(city);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks();
        relHooks.getCityReligionManager) {
        if (const CityReligionManager* crm = relHooks.getCityReligionManager(city)) {
            return crm->getMajorityReligionName();
        }
    }
    if (const auto popHooks = city::managers::CityPopulationManager::getRuntimeHooks();
        popHooks.getCityReligionManagerConst) {
        if (const CityReligionManager* crm = popHooks.getCityReligionManagerConst(city)) {
            return crm->getMajorityReligionName();
        }
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityMajorityReligion) {
        if (const Religion* rel = actionHooks.getCityMajorityReligion(city)) {
            return rel->name;
        }
    }
    return std::nullopt;
}

} // namespace

// ============================================================================
// Lifecycle & accessors
// ============================================================================

Civilization& UnitManager::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("UnitManager.civInfo has not been initialized");
    }
    return *civInfo;
}

const Civilization& UnitManager::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("UnitManager.civInfo has not been initialized");
    }
    return *civInfo;
}

GameInfo& UnitManager::requireGameInfo() const {
    const Civilization& civ = getCivInfo();
    GameInfo* gameInfo = resolveCivGameInfo(currentHooks(), civ);
    if (gameInfo == nullptr) {
        throw std::logic_error("UnitManager requires an initialized civInfo.gameInfo");
    }
    return *gameInfo;
}

const Ruleset& UnitManager::requireRuleset() const {
    const GameInfo& gameInfo = requireGameInfo();
    const Ruleset* ruleset = resolveGameInfoRuleset(currentHooks(), gameInfo);
    if (ruleset == nullptr) {
        throw std::logic_error("UnitManager requires an initialized gameInfo.ruleset");
    }
    return *ruleset;
}

// ============================================================================
// Unit creation, placement, and list management
// ============================================================================

MapUnit* UnitManager::addUnit(const std::string& unitName, City* city) {
    const BaseUnit* unit = requireRuleset().units.getPtr(unitName);
    if (unit == nullptr) {
        return nullptr;
    }
    return addUnit(*unit, city);
}

MapUnit* UnitManager::addUnit(const BaseUnit& baseUnit, City* city) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const std::vector<City*> cities = resolveCivCities(hooks, civ);
    if (cities.empty()) {
        return nullptr;
    }

    gdx::Random rng = (city != nullptr ? resolveCityState(hooks, *city)
                                       : resolveCivState(hooks, civ))
                          .stateBasedRandom("UnitManager.addUnit");

    const BaseUnit* unit = resolveCivEquivalentUnit(hooks, civ, baseUnit);
    if (unit == nullptr) {
        return nullptr;
    }

    std::vector<City*> citiesNotInResistance;
    citiesNotInResistance.reserve(cities.size());
    for (City* candidate : cities) {
        if (candidate != nullptr &&
            (!hooks.isCityInResistance || !hooks.isCityInResistance(*candidate))) {
            citiesNotInResistance.push_back(candidate);
        }
    }

    // To allow cities on water tiles to be able to build water units.
    const bool canSpawnUnitOnWater = (city != nullptr && resolveIsCityNaval(hooks, *city));

    City* cityToAddTo = nullptr;
    if (unit->isWaterUnit() && canSpawnUnitOnWater) {
        cityToAddTo = city;
    } else if (unit->isWaterUnit()) {
        std::vector<City*> navalNonResistance;
        for (City* candidate : citiesNotInResistance) {
            if (resolveIsCityNaval(hooks, *candidate)) {
                navalNonResistance.push_back(candidate);
            }
        }
        if (!navalNonResistance.empty()) {
            cityToAddTo = rng.random(navalNonResistance);
        } else {
            std::vector<City*> navalAll;
            for (City* candidate : cities) {
                if (candidate != nullptr && resolveIsCityNaval(hooks, *candidate)) {
                    navalAll.push_back(candidate);
                }
            }
            if (!navalAll.empty()) {
                cityToAddTo = rng.random(navalAll);
            }
        }
    } else if (city != nullptr) {
        cityToAddTo = city;
    } else if (!citiesNotInResistance.empty()) {
        cityToAddTo = rng.random(citiesNotInResistance);
    } else {
        cityToAddTo = rng.random(cities);
    }

    if (cityToAddTo == nullptr) {
        return nullptr; // E.g. free water unit with no coastal city to place it in.
    }

    MapUnit* placedUnit =
        placeUnitNearTile(resolveCityLocation(hooks, *cityToAddTo), unit->name);
    if (placedUnit == nullptr) {
        return nullptr; // Silently bail if no tile to place the unit is found.
    }

    const GameInfo& gameInfo = requireGameInfo();

    if (unit->isGreatPerson()) {
        resolveAddCivNotification(
            hooks, civ,
            "A [" + unit->name + "] has been born in [" + resolveCityName(hooks, *cityToAddTo) +
                "]!",
            {std::make_shared<MapUnitAction>(*placedUnit)},
            NotificationCategory::General, {unit->name});

        if (hooks.handleCityStateIndividualQuests) {
            for (Civilization* cityState : resolveGameInfoAliveCityStates(hooks, gameInfo)) {
                if (cityState != nullptr) {
                    hooks.handleCityStateIndividualQuests(*cityState);
                }
            }
        }
    }

    if (placedUnit->hasUnique(UniqueType::ReligiousUnit) &&
        resolveIsGameInfoReligionEnabled(hooks, gameInfo)) {
        const Religion* civReligion = resolveCivReligion(hooks, civ);
        // Exact match to Kotlin `civInfo.religionManager.religion?.isMajorReligion() == false`:
        // true only when `religion` is non-null AND not a major religion (i.e. a pantheon).
        const bool hasNonMajorReligion =
            (civReligion != nullptr && !civReligion->isMajorReligion());
        if (!placedUnit->hasUnique(UniqueType::TakeReligionOverBirthCity) ||
            hasNonMajorReligion) {
            placedUnit->religion = resolveCityMajorityReligionName(hooks, *cityToAddTo);
        }
    }

    return placedUnit;
}

MapUnit* UnitManager::placeUnitNearTile(const HexCoord& location, const std::string& unitName) {
    const BaseUnit* unit = requireRuleset().units.getPtr(unitName);
    if (unit == nullptr) {
        throw std::out_of_range("Unit not found in ruleset: " + unitName);
    }
    return placeUnitNearTile(location, *unit);
}

MapUnit* UnitManager::placeUnitNearTile(const HexCoord& location,
                                        const BaseUnit& baseUnit,
                                        std::optional<int> unitId,
                                        MapUnit* copiedFrom) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    GameInfo& gameInfo = requireGameInfo();

    TileMap* tileMap = resolveGameInfoTileMap(hooks, gameInfo, civ);
    if (tileMap == nullptr) {
        throw std::logic_error("UnitManager.placeUnitNearTile requires gameInfo.tileMap");
    }

    MapUnit* unit = tileMap->placeUnitNearTile(location, baseUnit, civ, unitId);
    if (unit == nullptr) {
        return nullptr;
    }

    // Must happen before triggers so promotion-dependent triggers observe copied promotions/state.
    if (copiedFrom != nullptr) {
        copiedFrom->copyStatisticsTo(*unit);
    }

    const std::string triggerNotificationText = "due to gaining a [" + unit->name + "]";
    // Snapshot uniques by value so mutations during trigger execution cannot invalidate pointers.
    std::vector<Unique> unitUniquesSnapshot;
    const std::vector<const Unique*> rawUniques = unit->getUniques();
    unitUniquesSnapshot.reserve(rawUniques.size());
    for (const Unique* u : rawUniques) {
        if (u != nullptr) {
            unitUniquesSnapshot.push_back(*u);
        }
    }

    for (const Unique& unique : unitUniquesSnapshot) {
        // Promotion triggerables are ALREADY handled in placeUnitNearTile -> addPromotion.
        if (unique.hasTriggerConditional() ||
            unique.sourceObjectType == UniqueTarget::Promotion ||
            !unique.conditionalsApply(unit->cache.state)) {
            continue;
        }
        const int multiplier = unique.getUniqueMultiplier(unit->cache.state);
        for (int i = 0; i < multiplier; ++i) {
            UniqueTriggerActivation::triggerUnique(unique, *unit, std::nullopt,
                                                   triggerNotificationText);
        }
    }

    resolveForEachCivTriggeredUnique(
        hooks, civ, UniqueType::TriggerUponGainingUnit, unit->cache.state,
        [unit](const Unique& triggerUnique) {
            return !triggerUnique.params.empty() && unit->matchesFilter(triggerUnique.params[0]);
        },
        [unit, &triggerNotificationText](const Unique& unique) {
            UniqueTriggerActivation::triggerUnique(unique, *unit, std::nullopt,
                                                   triggerNotificationText);
        });

    if (!unit->getResourceRequirementsPerTurn().isEmpty()) {
        resolveUpdateCivResources(hooks, civ);
    }

    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::LandUnitsCrossTerrainAfterUnitGained, unit->cache.state,
        [&hooks, &civ, unit](const Unique& unique) {
            if (unique.params.size() >= 2 && unit->matchesFilter(unique.params[1])) {
                if (hooks.unlockCivPassableImpassable) {
                    hooks.unlockCivPassableImpassable(civ, unique.params[0]);
                }
            }
        });

    if (unit->hasUnique(UniqueType::ReligiousUnit) &&
        resolveIsGameInfoReligionEnabled(hooks, gameInfo)) {
        const Religion* civReligion = resolveCivReligion(hooks, civ);
        unit->religion =
            civReligion != nullptr ? std::optional<std::string>(civReligion->name) : std::nullopt;
    }

    return unit;
}

std::vector<MapUnit*> UnitManager::getCivGreatPeople() const {
    std::vector<MapUnit*> result;
    for (MapUnit* mapUnit : unitList_) {
        if (mapUnit != nullptr && mapUnit->isGreatPerson()) {
            result.push_back(mapUnit);
        }
    }
    return result;
}

void UnitManager::addUnit(MapUnit& mapUnit, bool updateCivInfo) {
    // Create a new list (avoiding comodification issues).
    std::vector<MapUnit*> newList = unitList_;
    newList.push_back(&mapUnit);
    unitList_ = std::move(newList);

    if (updateCivInfo) {
        // Not relevant when updating Tile transients, since some info of the civ itself isn't yet available,
        // and in any case it will be updated once civ info transients are.
        Civilization& civ = getCivInfo();
        const auto hooks = currentHooks();
        resolveUpdateCivStatsForNextTurn(hooks, civ); // Unit upkeep.
        if (!mapUnit.getResourceRequirementsPerTurn().isEmpty()) {
            resolveUpdateCivResources(hooks, civ);
        }
    }
}

void UnitManager::addUnit(MapUnit* mapUnit, bool updateCivInfo) {
    if (mapUnit != nullptr) {
        addUnit(*mapUnit, updateCivInfo);
    }
}

void UnitManager::removeUnit(MapUnit& mapUnit, bool updateCivInfo) {
    // See comment in addUnit().
    std::vector<MapUnit*> newList = unitList_;
    const auto it = std::find(newList.begin(), newList.end(), &mapUnit);
    if (it != newList.end()) {
        newList.erase(it);
    }
    unitList_ = std::move(newList);

    if (!updateCivInfo) {
        return;
    }

    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    resolveUpdateCivStatsForNextTurn(hooks, civ); // Unit upkeep.
    if (!mapUnit.getResourceRequirementsPerTurn().isEmpty()) {
        resolveUpdateCivResources(hooks, civ);
    }

    resolveForEachCivTriggeredUnique(
        hooks, civ, UniqueType::TriggerUponLosingUnit, mapUnit.cache.state,
        [&mapUnit](const Unique& triggerUnique) {
            return !triggerUnique.params.empty() && mapUnit.matchesFilter(triggerUnique.params[0]);
        },
        [&mapUnit](const Unique& unique) {
            UniqueTriggerActivation::triggerUnique(unique, mapUnit);
        });
}

void UnitManager::removeUnit(MapUnit* mapUnit, bool updateCivInfo) {
    if (mapUnit != nullptr) {
        removeUnit(*mapUnit, updateCivInfo);
    }
}

std::vector<MapUnit*> UnitManager::getIdleUnits() const {
    std::vector<MapUnit*> result;
    for (MapUnit* unit : unitList_) {
        if (unit != nullptr && unit->isIdle()) {
            result.push_back(unit);
        }
    }
    return result;
}

MapUnit* UnitManager::getUnitById(int id) const {
    for (MapUnit* unit : unitList_) {
        if (unit != nullptr && unit->id == id) {
            return unit;
        }
    }
    return nullptr;
}

// ============================================================================
// Runtime hook management
// ============================================================================

void UnitManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(unitManagerHooksMutex());
    unitManagerHooksSlot() = std::move(hooks);
}

UnitManager::RuntimeHooks UnitManager::getRuntimeHooks() {
    return currentHooks();
}

void UnitManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitManagerHooksMutex());
    unitManagerHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::civilization::managers
