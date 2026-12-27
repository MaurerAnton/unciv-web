#include "unciv/logic/civilization/CivConstructions.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::civilization {

namespace {

using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Counter;
using models::ruleset::Building;
using models::ruleset::IConstruction;
using models::ruleset::INonPerpetualConstruction;
using models::ruleset::Milestone;
using models::ruleset::Ruleset;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::stats::Stat;
using models::stats::StatUtil;

std::mutex& civConstructionsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CivConstructions::RuntimeHooks& civConstructionsHooksSlot() {
    static CivConstructions::RuntimeHooks hooks;
    return hooks;
}

CivConstructions::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(civConstructionsHooksMutex());
    return civConstructionsHooksSlot();
}

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer parameter: " + std::string(text));
    }
    return *parsed;
}

std::string parseJsonString(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(j);
    if (unwrapped.is_string()) {
        return unwrapped.get<std::string>();
    }
    return {};
}

nlohmann::json mapOfSetsToJson(
    const gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>>& map) {
    nlohmann::json obj = nlohmann::json::object();
    for (const auto& [key, values] : map) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& elem : values) {
            arr.push_back(elem);
        }
        obj[key] = std::move(arr);
    }
    return obj;
}

void readMapOfSetsFromJson(
    const nlohmann::json& j,
    gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>>& target) {
    target.clear();
    const nlohmann::json& unwrappedObj = json::detail::unwrapGdxValue(j);
    if (!unwrappedObj.is_object()) {
        return;
    }
    for (auto it = unwrappedObj.begin(); it != unwrappedObj.end(); ++it) {
        if (it.key() == "class") {
            continue;
        }
        const nlohmann::json& rawSet = json::detail::unwrapGdxValue(it.value());
        gdx::OrderedSet<std::string> set;
        const nlohmann::json* itemsArray = nullptr;
        if (rawSet.is_array()) {
            itemsArray = &rawSet;
        } else if (rawSet.is_object() && rawSet.contains("items") &&
                   rawSet.at("items").is_array()) {
            itemsArray = &rawSet.at("items");
        }
        if (itemsArray != nullptr) {
            for (const nlohmann::json& elem : *itemsArray) {
                std::string value = parseJsonString(elem);
                if (!value.empty()) {
                    set.insert(std::move(value));
                }
            }
        }
        target.insertOrAssign(it.key(), std::move(set));
    }
}

GameInfo* resolveCivGameInfo(const CivConstructions::RuntimeHooks& hooks,
                             const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveCivRuleset(const CivConstructions::RuntimeHooks& hooks,
                                 const Civilization& civ) {
    if (hooks.getCivRuleset) {
        return hooks.getCivRuleset(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivRuleset) {
        return baseUnitHooks.getCivRuleset(civ);
    }
    if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ)) {
        if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoRuleset) {
            return tileHooks.getGameInfoRuleset(*gameInfo);
        }
        if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoRuleset) {
            return unitHooks.getGameInfoRuleset(*gameInfo);
        }
        if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
            triggerHooks.getGameInfoRuleset) {
            return triggerHooks.getGameInfoRuleset(gameInfo);
        }
    }
    return nullptr;
}

GameContext resolveCivState(const CivConstructions::RuntimeHooks& hooks,
                            const Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto bldHooks = Building::getRuntimeHooks(); bldHooks.getCivState) {
        return bldHooks.getCivState(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivState) {
        return baseUnitHooks.getCivState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivState) {
        return triggerHooks.getCivState(&civ);
    }
    return GameContext(const_cast<Civilization*>(&civ));
}

std::vector<city::City*> resolveCivCities(const CivConstructions::RuntimeHooks& hooks,
                                          const Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivCities) {
        return popupHooks.getCivCities(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    if (const auto bldHooks = Building::getRuntimeHooks(); bldHooks.getCivCities) {
        return bldHooks.getCivCities(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivCities) {
        return baseUnitHooks.getCivCities(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

std::vector<MapUnit*> resolveCivUnits(const CivConstructions::RuntimeHooks& hooks,
                                      const Civilization& civ) {
    if (hooks.getCivUnits) {
        return hooks.getCivUnits(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivUnits) {
        return tileHooks.getCivUnits(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivUnits) {
        return triggerHooks.getCivUnits(&civ);
    }
    return {};
}

std::vector<const Unique*> resolveCivMatchingUniques(const CivConstructions::RuntimeHooks& hooks,
                                                     const Civilization& civ,
                                                     UniqueType uniqueType,
                                                     const GameContext& gameContext) {
    if (hooks.getCivMatchingUniques) {
        return hooks.getCivMatchingUniques(civ, uniqueType, gameContext);
    }
    if (const auto bldHooks = Building::getRuntimeHooks(); bldHooks.getCivMatchingUniques) {
        return bldHooks.getCivMatchingUniques(civ, uniqueType, gameContext);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivMatchingUniques) {
        return baseUnitHooks.getCivMatchingUniques(civ, uniqueType, gameContext);
    }
    std::vector<const Unique*> result;
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext,
                                           [&](const Unique& u) { result.push_back(&u); });
        return result;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivMatchingUnique) {
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext,
                                           [&](const Unique& u) { result.push_back(&u); });
        return result;
    }
    return result;
}

const Building* resolveCivEquivalentBuildingByName(const CivConstructions::RuntimeHooks& hooks,
                                                   const Civilization& civ,
                                                   const std::string& buildingName) {
    if (hooks.getCivEquivalentBuildingByName) {
        return hooks.getCivEquivalentBuildingByName(civ, buildingName);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivEquivalentBuilding) {
        return triggerHooks.getCivEquivalentBuilding(&civ, buildingName);
    }
    const Ruleset* ruleset = resolveCivRuleset(hooks, civ);
    if (ruleset != nullptr) {
        if (const auto bldHooks = Building::getRuntimeHooks();
            bldHooks.getCivEquivalentBuildingName) {
            const std::string equivName = bldHooks.getCivEquivalentBuildingName(civ, buildingName);
            if (const Building* equiv = ruleset->buildings.getPtr(equivName)) {
                return equiv;
            }
        }
        if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
            baseUnitHooks.getCivEquivalentBuildingName) {
            const std::string equivName =
                baseUnitHooks.getCivEquivalentBuildingName(civ, buildingName);
            if (const Building* equiv = ruleset->buildings.getPtr(equivName)) {
                return equiv;
            }
        }
        return ruleset->buildings.getPtr(buildingName);
    }
    return nullptr;
}

const Building& resolveCivEquivalentBuilding(const CivConstructions::RuntimeHooks& hooks,
                                             const Civilization& civ,
                                             const Building& building) {
    if (hooks.getCivEquivalentBuilding) {
        if (const Building* equiv = hooks.getCivEquivalentBuilding(civ, building)) {
            return *equiv;
        }
    }
    if (const Building* equiv = resolveCivEquivalentBuildingByName(hooks, civ, building.name)) {
        return *equiv;
    }
    return building;
}

std::string resolveCivEquivalentBuildingName(const CivConstructions::RuntimeHooks& hooks,
                                             const Civilization& civ,
                                             const std::string& buildingName) {
    if (const Building* equiv = resolveCivEquivalentBuildingByName(hooks, civ, buildingName)) {
        return equiv->name;
    }
    if (const auto bldHooks = Building::getRuntimeHooks();
        bldHooks.getCivEquivalentBuildingName) {
        const std::string equivName = bldHooks.getCivEquivalentBuildingName(civ, buildingName);
        if (!equivName.empty()) {
            return equivName;
        }
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivEquivalentBuildingName) {
        const std::string equivName =
            baseUnitHooks.getCivEquivalentBuildingName(civ, buildingName);
        if (!equivName.empty()) {
            return equivName;
        }
    }
    return buildingName;
}

int resolveSpaceshipPartCount(const CivConstructions::RuntimeHooks& hooks,
                              const Civilization& civ,
                              const std::string& constructionName) {
    if (hooks.getCivSpaceshipPartCount) {
        return hooks.getCivSpaceshipPartCount(civ, constructionName);
    }
    if (hooks.getCivVictoryManager) {
        if (const managers::VictoryManager* vm = hooks.getCivVictoryManager(civ)) {
            return vm->currentsSpaceshipParts[constructionName];
        }
    }
    if (const auto milestoneHooks = Milestone::getRuntimeHooks();
        milestoneHooks.getCivCurrentSpaceshipParts) {
        return milestoneHooks.getCivCurrentSpaceshipParts(civ)[constructionName];
    }
    return 0;
}

std::string resolveCityId(const CivConstructions::RuntimeHooks& hooks, const city::City& cityObj) {
    if (hooks.getCityId) {
        return hooks.getCityId(cityObj);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCityId) {
        return ctxHooks.getCityId(&cityObj).value_or("");
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCityId) {
        return triggerHooks.getCityId(&cityObj);
    }
    return {};
}

Civilization* resolveCityCiv(const CivConstructions::RuntimeHooks& hooks,
                             const city::City& cityObj,
                             Civilization* fallbackCiv) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(cityObj);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCityCiv) {
        return tileHooks.getCityCiv(cityObj);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCityCiv) {
        return unitHooks.getCityCiv(cityObj);
    }
    if (const auto bldHooks = Building::getRuntimeHooks(); bldHooks.getCityCiv) {
        return bldHooks.getCityCiv(cityObj);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&cityObj);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCityCiv) {
        return triggerHooks.getCityCiv(&cityObj);
    }
    return fallbackCiv;
}

GameContext resolveCityState(const CivConstructions::RuntimeHooks& hooks,
                             const city::City& cityObj) {
    if (hooks.getCityState) {
        return hooks.getCityState(cityObj);
    }
    if (const auto popHooks = city::managers::CityPopulationManager::getRuntimeHooks();
        popHooks.getCityState) {
        return popHooks.getCityState(cityObj);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCityState) {
        return unitHooks.getCityState(cityObj);
    }
    if (const auto bldHooks = Building::getRuntimeHooks(); bldHooks.getCityState) {
        return bldHooks.getCityState(cityObj);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCityState) {
        return baseUnitHooks.getCityState(cityObj);
    }
    if (const auto constrHooks = IConstruction::getRuntimeHooks(); constrHooks.getCityState) {
        return constrHooks.getCityState(cityObj);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCityState) {
        return triggerHooks.getCityState(&cityObj);
    }
    return GameContext(const_cast<city::City*>(&cityObj));
}

bool resolveCityMatchesInFilter(const CivConstructions::RuntimeHooks& hooks,
                                const city::City& cityObj,
                                std::string_view filter) {
    if (hooks.cityMatchesInFilter) {
        return hooks.cityMatchesInFilter(cityObj, filter);
    }
    if (const auto popHooks = city::managers::CityPopulationManager::getRuntimeHooks();
        popHooks.cityMatchesInFilter) {
        return popHooks.cityMatchesInFilter(cityObj, filter);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.cityMatchesInFilter) {
        return tileHooks.cityMatchesInFilter(cityObj, filter);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.cityMatchesInFilter) {
        return baseUnitHooks.cityMatchesInFilter(cityObj, filter);
    }
    if (const auto constrHooks = IConstruction::getRuntimeHooks();
        constrHooks.cityMatchesInFilter) {
        return constrHooks.cityMatchesInFilter(cityObj, std::string(filter));
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.cityMatchesInFilter) {
        return triggerHooks.cityMatchesInFilter(&cityObj, std::string(filter));
    }
    return false;
}

const city::CityConstructions* resolveCityConstructions(const CivConstructions::RuntimeHooks& hooks,
                                                        const city::City& cityObj) {
    if (hooks.getCityConstructions) {
        return hooks.getCityConstructions(cityObj);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCityConstructions) {
        return baseUnitHooks.getCityConstructions(cityObj);
    }
    return nullptr;
}

std::vector<std::string> resolveCityConstructionQueue(const CivConstructions::RuntimeHooks& hooks,
                                                      const city::City& cityObj) {
    if (hooks.getCityConstructionQueue) {
        return hooks.getCityConstructionQueue(cityObj);
    }
    if (const city::CityConstructions* cityConstructions =
            resolveCityConstructions(hooks, cityObj)) {
        if (const auto constrHooks = IConstruction::getRuntimeHooks();
            constrHooks.getConstructionQueue) {
            return constrHooks.getConstructionQueue(*cityConstructions);
        }
    }
    return {};
}

bool resolveCityContainsBuildingOrEquivalent(const CivConstructions::RuntimeHooks& hooks,
                                             const city::City& cityObj,
                                             const std::string& buildingName) {
    if (hooks.cityContainsBuildingOrEquivalent) {
        return hooks.cityContainsBuildingOrEquivalent(cityObj, buildingName);
    }
    if (const auto bldHooks = Building::getRuntimeHooks();
        bldHooks.cityContainsBuildingOrEquivalent) {
        return bldHooks.cityContainsBuildingOrEquivalent(cityObj, buildingName);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.cityContainsBuildingOrEquivalent) {
        return baseUnitHooks.cityContainsBuildingOrEquivalent(cityObj, buildingName);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.cityContainsBuildingOrEquivalent) {
        return triggerHooks.cityContainsBuildingOrEquivalent(&cityObj, buildingName);
    }
    return false;
}

bool resolveIsBuildingBuildableInCity(const CivConstructions::RuntimeHooks& hooks,
                                      const city::City& cityObj,
                                      const Building& building) {
    if (hooks.isBuildingBuildableInCity) {
        return hooks.isBuildingBuildableInCity(cityObj, building);
    }
    if (const city::CityConstructions* cityConstructions =
            resolveCityConstructions(hooks, cityObj)) {
        return building.isBuildable(*cityConstructions);
    }
    return false;
}

void resolveCompleteCityConstruction(const CivConstructions::RuntimeHooks& hooks,
                                     city::City& cityObj,
                                     const Building& building) {
    if (hooks.completeCityConstruction) {
        hooks.completeCityConstruction(cityObj, building);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.completeCityConstruction) {
        triggerHooks.completeCityConstruction(&cityObj, &building);
    }
}

void resolveAddFreeBuildingProvidedFromCity(const CivConstructions::RuntimeHooks& hooks,
                                            city::City& providerCity,
                                            const std::string& targetCityId,
                                            const std::string& buildingName) {
    if (hooks.addFreeBuildingProvidedFromCity) {
        hooks.addFreeBuildingProvidedFromCity(providerCity, targetCityId, buildingName);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addFreeBuildingProvidedFromCity) {
        triggerHooks.addFreeBuildingProvidedFromCity(&providerCity, targetCityId, buildingName);
    }
}

} // namespace

Civilization& CivConstructions::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("CivConstructions.civInfo has not been initialized");
    }
    return *civInfo;
}

const Civilization& CivConstructions::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("CivConstructions.civInfo has not been initialized");
    }
    return *civInfo;
}

CivConstructions CivConstructions::clone() const {
    CivConstructions toReturn;
    toReturn.civInfo = civInfo;
    for (const auto& [cityId, buildingSet] : freeBuildings_) {
        toReturn.freeBuildings_.insertOrAssign(cityId, buildingSet);
    }
    for (const auto& [statName, cityIdSet] : freeStatBuildingsProvided_) {
        toReturn.freeStatBuildingsProvided_.insertOrAssign(statName, cityIdSet);
    }
    for (const auto& [buildingName, cityIdSet] : freeSpecificBuildingsProvided_) {
        toReturn.freeSpecificBuildingsProvided_.insertOrAssign(buildingName, cityIdSet);
    }
    toReturn.boughtItemsWithIncreasingPrice.add(boughtItemsWithIncreasingPrice);
    toReturn.builtItemsWithIncreasingCost.add(builtItemsWithIncreasingCost);
    return toReturn;
}

void CivConstructions::setTransients(Civilization& civ) {
    civInfo = &civ;
}

void CivConstructions::startTurn() {
    tryAddFreeBuildings();
}

void CivConstructions::tryAddFreeBuildings() {
    addFreeStatsBuildings();
    addFreeSpecificBuildings();
    addFreeBuildings();
}

void CivConstructions::forEachFreeBuildingName(
    const std::string& cityId,
    const std::function<bool(const std::string&)>& visitor) const {
    if (const gdx::OrderedSet<std::string>* nationWide = freeBuildings_.getPtr(cityId)) {
        for (const std::string& name : *nationWide) {
            if (visitor(name)) {
                return;
            }
        }
    }

    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    if (!hooks.getCityFreeBuildingsProvidedFromThisCity) {
        return;
    }

    for (const city::City* cityObj : resolveCivCities(hooks, civ)) {
        if (cityObj == nullptr) {
            continue;
        }
        const gdx::OrderedSet<std::string> provided =
            hooks.getCityFreeBuildingsProvidedFromThisCity(*cityObj, cityId);
        for (const std::string& name : provided) {
            if (visitor(name)) {
                return;
            }
        }
    }
}

gdx::OrderedSet<std::string> CivConstructions::getFreeBuildingNames(
    const city::City& cityObj) const {
    const RuntimeHooks hooks = currentHooks();
    const std::string cityId = resolveCityId(hooks, cityObj);
    gdx::OrderedSet<std::string> result;
    forEachFreeBuildingName(cityId, [&](const std::string& name) {
        result.insert(name);
        return false;
    });
    return result;
}

bool CivConstructions::hasFreeBuilding(const city::City& cityObj,
                                       const Building& building) const {
    const RuntimeHooks hooks = currentHooks();
    return hasFreeBuildingByName(resolveCityId(hooks, cityObj), building.name);
}

bool CivConstructions::hasFreeBuildingByName(const std::string& cityId,
                                             std::string_view buildingName) const {
    bool found = false;
    forEachFreeBuildingName(cityId, [&](const std::string& name) {
        if (name == buildingName) {
            found = true;
            return true;
        }
        return false;
    });
    return found;
}

void CivConstructions::addFreeBuilding(const std::string& cityId, const std::string& building) {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const std::string equivalentName = resolveCivEquivalentBuildingName(hooks, civ, building);
    utils::addToMapOfSets(freeBuildings_, cityId, equivalentName);
}

void CivConstructions::addFreeStatsBuildings() {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);

    gdx::OrderedMap<std::string, int> statAmountsByName;
    for (const Unique* unique :
         resolveCivMatchingUniques(hooks, civ, UniqueType::FreeStatBuildings, civState)) {
        if (unique == nullptr || unique->hasTriggerConditional() || unique->params.size() < 2) {
            continue;
        }
        statAmountsByName[unique->params[0]] += parseIntStrict(unique->params[1]);
    }

    for (const auto& [statNameStr, amount] : statAmountsByName) {
        const Stat stat = StatUtil::valueOf(statNameStr);
        addFreeStatBuildings(stat, amount);
    }
}

void CivConstructions::addFreeStatBuildings(Stat stat, int amount) {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const std::string& statName = StatUtil::name(stat);

    const gdx::OrderedSet<std::string>* existingGranted =
        freeStatBuildingsProvided_.getPtr(statName);
    const gdx::OrderedSet<std::string> grantedSnapshot =
        existingGranted != nullptr ? *existingGranted : gdx::OrderedSet<std::string>{};

    const int remaining = amount - static_cast<int>(grantedSnapshot.size());
    if (remaining <= 0) {
        return;
    }

    // Eagerly filter and take(remaining) matching Kotlin List.filter(...).take(remaining).
    std::vector<city::City*> eligibleCities;
    eligibleCities.reserve(static_cast<std::size_t>(remaining));
    for (city::City* cityObj : resolveCivCities(hooks, civ)) {
        if (cityObj == nullptr) {
            continue;
        }
        const std::string cityId = resolveCityId(hooks, *cityObj);
        if (!grantedSnapshot.contains(cityId)) {
            eligibleCities.push_back(cityObj);
            if (static_cast<int>(eligibleCities.size()) >= remaining) {
                break;
            }
        }
    }

    for (city::City* cityObj : eligibleCities) {
        const Building* building = hooks.getCityCheapestStatBuilding
                                       ? hooks.getCityCheapestStatBuilding(*cityObj, stat)
                                       : nullptr;
        if (building == nullptr) {
            continue;
        }

        const std::string cityId = resolveCityId(hooks, *cityObj);
        utils::addToMapOfSets(freeStatBuildingsProvided_, statName, cityId);
        addFreeBuilding(cityId, building->name);
        resolveCompleteCityConstruction(hooks, *cityObj, *building);
    }
}

void CivConstructions::addFreeSpecificBuildings() {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);

    gdx::OrderedMap<std::string, int> buildingsUniquesData;
    for (const Unique* unique :
         resolveCivMatchingUniques(hooks, civ, UniqueType::FreeSpecificBuildings, civState)) {
        if (unique == nullptr || unique->hasTriggerConditional() || unique->params.size() < 2) {
            continue;
        }
        buildingsUniquesData[unique->params[0]] += parseIntStrict(unique->params[1]);
    }

    for (const auto& [buildingName, amount] : buildingsUniquesData) {
        const Building* civBuildingEquivalent =
            resolveCivEquivalentBuildingByName(hooks, civ, buildingName);
        if (civBuildingEquivalent == nullptr) {
            throw std::runtime_error("No building by the name of " + buildingName + " exists!");
        }
        addFreeBuildings(*civBuildingEquivalent, amount);
    }
}

void CivConstructions::addFreeBuildings(const Building& building, int amount) {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const Building& equivalentBuilding = resolveCivEquivalentBuilding(hooks, civ, building);

    const gdx::OrderedSet<std::string>* existingGranted =
        freeSpecificBuildingsProvided_.getPtr(equivalentBuilding.name);
    const gdx::OrderedSet<std::string> grantedSnapshot =
        existingGranted != nullptr ? *existingGranted : gdx::OrderedSet<std::string>{};

    const int remaining = amount - static_cast<int>(grantedSnapshot.size());
    if (remaining <= 0) {
        return;
    }

    // Eagerly filter and take(remaining) matching Kotlin List.filter(...).take(remaining).
    std::vector<city::City*> eligibleCities;
    eligibleCities.reserve(static_cast<std::size_t>(remaining));
    for (city::City* cityObj : resolveCivCities(hooks, civ)) {
        if (cityObj == nullptr) {
            continue;
        }
        const std::string cityId = resolveCityId(hooks, *cityObj);
        if (!grantedSnapshot.contains(cityId)) {
            eligibleCities.push_back(cityObj);
            if (static_cast<int>(eligibleCities.size()) >= remaining) {
                break;
            }
        }
    }

    for (city::City* cityObj : eligibleCities) {
        if (resolveCityContainsBuildingOrEquivalent(hooks, *cityObj, building.name)) {
            continue;
        }

        const std::string cityId = resolveCityId(hooks, *cityObj);
        utils::addToMapOfSets(freeSpecificBuildingsProvided_, equivalentBuilding.name, cityId);
        addFreeBuilding(cityId, equivalentBuilding.name);
        resolveCompleteCityConstruction(hooks, *cityObj, equivalentBuilding);
    }
}

void CivConstructions::addFreeBuildings() {
    Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();

    std::vector<const Building*> autoGrantedBuildings;
    if (const Ruleset* ruleset = resolveCivRuleset(hooks, civ)) {
        for (const auto& [name, building] : ruleset->buildings) {
            (void)name;
            if (building.hasUnique(UniqueType::GainBuildingWhereBuildable)) {
                autoGrantedBuildings.push_back(&building);
            }
        }
    }

    // "Gain a free [buildingName] [inCityFilter]"
    const GameContext& ignoreConds = GameContext::ignoreConditionalsContext();
    const std::vector<city::City*> cities = resolveCivCities(hooks, civ);
    for (city::City* cityObj : cities) {
        if (cityObj == nullptr) {
            continue;
        }

        const GameContext cityState = resolveCityState(hooks, *cityObj);

        // Re-evaluate civ uniques per city (matching Kotlin's lazy Sequence re-iteration)
        // and materialize into a value-copied list before mutating constructions.
        std::vector<Unique> freeBuildingUniques;
        auto appendMatching = [&](const std::vector<const Unique*>& source) {
            for (const Unique* unique : source) {
                if (unique == nullptr || unique->params.size() < 2) {
                    continue;
                }
                if (resolveCityMatchesInFilter(hooks, *cityObj, unique->params[1]) &&
                    unique->conditionalsApply(cityState) && !unique->hasTriggerConditional()) {
                    freeBuildingUniques.push_back(*unique);
                }
            }
        };

        appendMatching(
            resolveCivMatchingUniques(hooks, civ, UniqueType::GainFreeBuildings, ignoreConds));
        if (hooks.getCityLocalMatchingUniques) {
            appendMatching(hooks.getCityLocalMatchingUniques(*cityObj,
                                                             UniqueType::GainFreeBuildings,
                                                             ignoreConds));
        }

        const std::string cityId = resolveCityId(hooks, *cityObj);
        Civilization* cityCiv = resolveCityCiv(hooks, *cityObj, &civ);
        for (const Unique& unique : freeBuildingUniques) {
            const Building* freeBuilding =
                cityCiv != nullptr
                    ? resolveCivEquivalentBuildingByName(hooks, *cityCiv, unique.params[0])
                    : nullptr;
            if (freeBuilding == nullptr) {
                throw std::runtime_error("No building by the name of " + unique.params[0] +
                                         " exists!");
            }

            resolveAddFreeBuildingProvidedFromCity(hooks, *cityObj, cityId, freeBuilding->name);

            if (resolveCityContainsBuildingOrEquivalent(hooks, *cityObj, freeBuilding->name)) {
                continue;
            }
            resolveCompleteCityConstruction(hooks, *cityObj, *freeBuilding);
        }

        for (const Building* building : autoGrantedBuildings) {
            if (building != nullptr && resolveIsBuildingBuildableInCity(hooks, *cityObj, *building)) {
                resolveCompleteCityConstruction(hooks, *cityObj, *building);
            }
        }
    }
}

int CivConstructions::countConstructedObjects(
    const INonPerpetualConstruction& objectToCount,
    const city::City* checkedCity,
    const std::vector<std::string>* checkedCityQueue) const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();

    const int amountInSpaceShip = resolveSpaceshipPartCount(hooks, civ, objectToCount.name);

    auto getQueue = [&](const city::City& cityObj) -> std::vector<std::string> {
        if (&cityObj == checkedCity && checkedCityQueue != nullptr) {
            return *checkedCityQueue;
        }
        return resolveCityConstructionQueue(hooks, cityObj);
    };

    const std::vector<city::City*> cities = resolveCivCities(hooks, civ);

    if (dynamic_cast<const Building*>(&objectToCount) != nullptr) {
        int count = 0;
        for (const city::City* cityObj : cities) {
            if (cityObj == nullptr) {
                continue;
            }
            if (resolveCityContainsBuildingOrEquivalent(hooks, *cityObj, objectToCount.name)) {
                ++count;
                continue;
            }
            const std::vector<std::string> queue = getQueue(*cityObj);
            if (std::find(queue.begin(), queue.end(), objectToCount.name) != queue.end()) {
                ++count;
            }
        }
        return amountInSpaceShip + count;
    }

    if (dynamic_cast<const BaseUnit*>(&objectToCount) != nullptr) {
        int unitCount = 0;
        for (const MapUnit* unit : resolveCivUnits(hooks, civ)) {
            if (unit != nullptr && unit->name == objectToCount.name) {
                ++unitCount;
            }
        }
        int queuedCount = 0;
        for (const city::City* cityObj : cities) {
            if (cityObj == nullptr) {
                continue;
            }
            const std::vector<std::string> queue = getQueue(*cityObj);
            for (const std::string& entry : queue) {
                if (entry == objectToCount.name) {
                    ++queuedCount;
                }
            }
        }
        return amountInSpaceShip + unitCount + queuedCount;
    }

    return amountInSpaceShip;
}

nlohmann::json CivConstructions::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!boughtItemsWithIncreasingPrice.isEmpty()) {
        j["boughtItemsWithIncreasingPrice"] = boughtItemsWithIncreasingPrice.toJson();
    }
    if (!builtItemsWithIncreasingCost.isEmpty()) {
        j["builtItemsWithIncreasingCost"] = builtItemsWithIncreasingCost.toJson();
    }
    if (!freeBuildings_.empty()) {
        j["freeBuildings"] = mapOfSetsToJson(freeBuildings_);
    }
    if (!freeStatBuildingsProvided_.empty()) {
        j["freeStatBuildingsProvided"] = mapOfSetsToJson(freeStatBuildingsProvided_);
    }
    if (!freeSpecificBuildingsProvided_.empty()) {
        j["freeSpecificBuildingsProvided"] = mapOfSetsToJson(freeSpecificBuildingsProvided_);
    }
    return j;
}

void CivConstructions::loadFromJson(const nlohmann::json& j) {
    boughtItemsWithIncreasingPrice.clear();
    builtItemsWithIncreasingCost.clear();
    freeBuildings_.clear();
    freeStatBuildingsProvided_.clear();
    freeSpecificBuildingsProvided_.clear();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("boughtItemsWithIncreasingPrice");
        it != j.end() && !it->is_null()) {
        boughtItemsWithIncreasingPrice.readFromJson(json::detail::unwrapGdxValue(*it));
    }
    if (const auto it = j.find("builtItemsWithIncreasingCost");
        it != j.end() && !it->is_null()) {
        builtItemsWithIncreasingCost.readFromJson(json::detail::unwrapGdxValue(*it));
    }
    if (const auto it = j.find("freeBuildings"); it != j.end() && !it->is_null()) {
        readMapOfSetsFromJson(*it, freeBuildings_);
    }
    if (const auto it = j.find("freeStatBuildingsProvided"); it != j.end() && !it->is_null()) {
        readMapOfSetsFromJson(*it, freeStatBuildingsProvided_);
    }
    if (const auto it = j.find("freeSpecificBuildingsProvided");
        it != j.end() && !it->is_null()) {
        readMapOfSetsFromJson(*it, freeSpecificBuildingsProvided_);
    }
}

CivConstructions CivConstructions::fromJson(const nlohmann::json& j) {
    CivConstructions result;
    result.loadFromJson(j);
    return result;
}

void CivConstructions::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(civConstructionsHooksMutex());
    civConstructionsHooksSlot() = std::move(hooks);
}

CivConstructions::RuntimeHooks CivConstructions::getRuntimeHooks() {
    return currentHooks();
}

void CivConstructions::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(civConstructionsHooksMutex());
    civConstructionsHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const CivConstructions& constructions) {
    j = constructions.toJson();
}

void from_json(const nlohmann::json& j, CivConstructions& constructions) {
    constructions.loadFromJson(j);
}

} // namespace unciv::logic::civilization
