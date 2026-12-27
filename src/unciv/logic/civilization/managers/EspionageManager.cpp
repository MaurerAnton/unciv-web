#include "unciv/logic/civilization/managers/EspionageManager.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/ExploredRegion.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <cstddef>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::logic::civilization::managers {

namespace {

using city::City;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Spy;
using models::ruleset::Building;
using models::ruleset::nation::Nation;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;

std::mutex& espionageManagerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

EspionageManager::RuntimeHooks& espionageManagerHooksSlot() {
    static EspionageManager::RuntimeHooks hooks;
    return hooks;
}

EspionageManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(espionageManagerHooksMutex());
    return espionageManagerHooksSlot();
}

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer parameter: " + std::string(text));
    }
    return *parsed;
}

// --- Runtime hook fallback resolvers ---

GameInfo* resolveCivGameInfo(const EspionageManager::RuntimeHooks& hooks,
                             const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivGameInfo) {
        return spyHooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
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

GameContext resolveCivState(const EspionageManager::RuntimeHooks& hooks,
                            const Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivState) {
        return spyHooks.getCivState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivState) {
        return triggerHooks.getCivState(&civ);
    }
    if (const auto buildingHooks = Building::getRuntimeHooks(); buildingHooks.getCivState) {
        return buildingHooks.getCivState(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivState) {
        return baseUnitHooks.getCivState(civ);
    }
    return GameContext(const_cast<Civilization*>(&civ));
}

const Nation* resolveCivNation(const EspionageManager::RuntimeHooks& hooks,
                               const Civilization& civ) {
    if (hooks.getCivNation) {
        return hooks.getCivNation(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivNation) {
        return unitHooks.getCivNation(civ);
    }
    return nullptr;
}

std::vector<City*> resolveCivCities(const EspionageManager::RuntimeHooks& hooks,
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

bool resolveCivHasExplored(const EspionageManager::RuntimeHooks& hooks,
                           const Civilization& civ,
                           const Tile& tile) {
    if (hooks.civHasExplored) {
        return hooks.civHasExplored(civ, tile);
    }
    if (const auto exploredHooks = ExploredRegion::getRuntimeHooks();
        exploredHooks.civHasExplored) {
        return exploredHooks.civHasExplored(civ, tile);
    }
    if (const auto relHooks = city::managers::CityReligionManager::getRuntimeHooks();
        relHooks.civHasExplored) {
        return relHooks.civHasExplored(civ, tile);
    }
    if (const auto expHooks = city::managers::CityExpansionManager::getRuntimeHooks();
        expHooks.civHasExplored) {
        return expHooks.civHasExplored(civ, tile);
    }
    return tile.isExplored(civ);
}

void resolveForEachCivMatchingUnique(const EspionageManager::RuntimeHooks& hooks,
                                     const Civilization& civ,
                                     UniqueType uniqueType,
                                     const GameContext& state,
                                     const std::function<void(const Unique&)>& op) {
    if (hooks.getCivMatchingUniques) {
        for (const Unique* u : hooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivMatchingUniques) {
        for (const Unique* u : spyHooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    } else if (spyHooks.forEachCivMatchingUnique) {
        spyHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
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
    if (const auto buildingHooks = Building::getRuntimeHooks();
        buildingHooks.getCivMatchingUniques) {
        for (const Unique* u : buildingHooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivMatchingUniques) {
        for (const Unique* u : baseUnitHooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

bool resolveIsCivTechResearched(const EspionageManager::RuntimeHooks& hooks,
                                const Civilization& civ,
                                std::string_view techName) {
    if (hooks.isCivTechResearched) {
        return hooks.isCivTechResearched(civ, techName);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.civIsTechResearched) {
        return tileHooks.civIsTechResearched(civ, techName);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.civIsTechResearched) {
        return condHooks.civIsTechResearched(civ, techName);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isTechResearched) {
        return triggerHooks.isTechResearched(&civ, std::string(techName));
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.isCivTechResearched) {
        return baseUnitHooks.isCivTechResearched(civ, std::string(techName));
    }
    return false;
}

bool resolveCanCivResearchTech(const EspionageManager::RuntimeHooks& hooks,
                               const Civilization& civ,
                               std::string_view techName) {
    if (hooks.canCivResearchTech) {
        return hooks.canCivResearchTech(civ, techName);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.canCivResearchTech) {
        return triggerHooks.canCivResearchTech(&civ, std::string(techName));
    }
    return false;
}

std::vector<const City*> resolveGameInfoCities(const EspionageManager::RuntimeHooks& hooks,
                                               const GameInfo& gameInfo) {
    if (hooks.getGameInfoCities) {
        return hooks.getGameInfoCities(gameInfo);
    }
    if (const auto relHooks = city::managers::CityReligionManager::getRuntimeHooks();
        relHooks.getGameInfoCities) {
        return relHooks.getGameInfoCities(gameInfo);
    }
    if (const auto buildingHooks = Building::getRuntimeHooks();
        buildingHooks.getGameInfoCities) {
        return buildingHooks.getGameInfoCities(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoCities) {
        return condHooks.getGameInfoCities(gameInfo);
    }
    return {};
}

Tile* resolveCityCenterTile(const EspionageManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCityCenterTile) {
        return spyHooks.getCityCenterTile(city);
    }
    if (const auto relHooks = city::managers::CityReligionManager::getRuntimeHooks();
        relHooks.getCityCenterTile) {
        return relHooks.getCityCenterTile(city);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCityCenterTile) {
        return tileHooks.getCityCenterTile(city);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCityCenterTile) {
        return unitHooks.getCityCenterTile(city);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityCenterTile) {
        return actionHooks.getCityCenterTile(city);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCityCenterTileOrNull) {
        return ctxHooks.getCityCenterTileOrNull(&city);
    }
    return nullptr;
}

const nlohmann::json* extractJsonArray(const nlohmann::json& value) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(value);
    if (unwrapped.is_array()) {
        return &unwrapped;
    }
    if (unwrapped.is_object()) {
        if (const auto itemsIt = unwrapped.find("items");
            itemsIt != unwrapped.end() && itemsIt->is_array()) {
            return &(*itemsIt);
        }
    }
    return nullptr;
}

} // namespace

// ============================================================================
// Lifecycle
// ============================================================================

EspionageManager::EspionageManager(const EspionageManager& other)
    : erasSpyEarnedFor(other.erasSpyEarnedFor),
      civInfo(other.civInfo),
      dismissedShouldMoveSpies(other.dismissedShouldMoveSpies) {
    spyList.reserve(other.spyList.size());
    for (const auto& spy : other.spyList) {
        if (spy != nullptr) {
            spyList.push_back(std::make_shared<Spy>(*spy));
        }
    }
}

EspionageManager& EspionageManager::operator=(const EspionageManager& other) {
    if (this == &other) {
        return *this;
    }
    spyList.clear();
    spyList.reserve(other.spyList.size());
    for (const auto& spy : other.spyList) {
        if (spy != nullptr) {
            spyList.push_back(std::make_shared<Spy>(*spy));
        }
    }
    erasSpyEarnedFor = other.erasSpyEarnedFor;
    civInfo = other.civInfo;
    dismissedShouldMoveSpies = other.dismissedShouldMoveSpies;
    return *this;
}

Civilization& EspionageManager::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("EspionageManager.civInfo has not been initialized");
    }
    return *civInfo;
}

const Civilization& EspionageManager::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("EspionageManager.civInfo has not been initialized");
    }
    return *civInfo;
}

EspionageManager EspionageManager::clone() const {
    EspionageManager toReturn;
    toReturn.spyList.reserve(spyList.size());
    for (const auto& spy : spyList) {
        if (spy != nullptr) {
            toReturn.spyList.push_back(std::make_shared<Spy>(spy->clone()));
        }
    }
    for (const std::string& era : erasSpyEarnedFor) {
        toReturn.erasSpyEarnedFor.insert(era);
    }
    return toReturn;
}

void EspionageManager::setTransients(Civilization& civInfoRef) {
    setTransients(&civInfoRef);
}

void EspionageManager::setTransients(Civilization* civInfoPtr) {
    civInfo = civInfoPtr;
    for (const auto& spy : spyList) {
        if (spy != nullptr) {
            spy->setTransients(civInfoPtr);
        }
    }
}

// ============================================================================
// Core espionage manager operations
// ============================================================================

void EspionageManager::endTurn() {
    const std::vector<std::shared_ptr<Spy>> snapshot = spyList;
    for (const auto& spy : snapshot) {
        if (spy != nullptr) {
            spy->endTurn();
        }
    }
}

std::string EspionageManager::getSpyName() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    // Exact upstream caller string (including original spelling) for deterministic RNG seeding.
    gdx::Random rng = resolveCivState(hooks, civ).stateBasedRandom("EspianageManager.getSpyName");

    std::unordered_set<std::string> usedSpyNames;
    usedSpyNames.reserve(spyList.size());
    for (const auto& spy : spyList) {
        if (spy != nullptr) {
            usedSpyNames.insert(spy->name());
        }
    }

    std::vector<std::string> validSpyNames;
    if (const Nation* nation = resolveCivNation(hooks, civ)) {
        for (const std::string& candidate : nation->spyNames) {
            if (usedSpyNames.find(candidate) == usedSpyNames.end()) {
                validSpyNames.push_back(candidate);
            }
        }
    }

    if (!validSpyNames.empty()) {
        return rng.random(validSpyNames);
    }
    // +1 as non-programmers count from 1
    return "Spy " + std::to_string(spyList.size() + 1);
}

Spy& EspionageManager::addSpy() {
    Civilization& civ = getCivInfo();
    std::string spyName = getSpyName();
    auto newSpy = std::make_shared<Spy>(std::move(spyName), getStartingSpyRank());
    newSpy->setTransients(civ);
    spyList.push_back(newSpy);
    return *newSpy;
}

std::vector<Tile*> EspionageManager::getTilesVisibleViaSpies() const {
    const auto hooks = currentHooks();
    std::vector<Tile*> visibleTiles;
    for (const auto& spy : spyList) {
        if (spy == nullptr || !spy->isSetUp()) {
            continue;
        }
        City* city = spy->getCityOrNull();
        if (city == nullptr) {
            continue;
        }
        Tile* centerTile = resolveCityCenterTile(hooks, *city);
        if (centerTile == nullptr) {
            continue;
        }
        std::vector<Tile*> ring = centerTile->getTilesInDistance(1);
        visibleTiles.insert(visibleTiles.end(), ring.begin(), ring.end());
    }
    return visibleTiles;
}

gdx::OrderedSet<std::string> EspionageManager::getTechsToSteal(const Civilization& otherCiv) const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    gdx::OrderedSet<std::string> techsToSteal;

    if (!hooks.getCivTechsResearched) {
        return techsToSteal;
    }

    for (const std::string& tech : hooks.getCivTechsResearched(otherCiv)) {
        if (resolveIsCivTechResearched(hooks, civ, tech)) {
            continue;
        }
        if (!resolveCanCivResearchTech(hooks, civ, tech)) {
            continue;
        }
        techsToSteal.insert(tech);
    }
    return techsToSteal;
}

std::vector<Spy*> EspionageManager::getSpiesInCity(const City& city) const {
    std::vector<Spy*> result;
    for (const auto& spy : spyList) {
        if (spy != nullptr && spy->getCityOrNull() == &city) {
            result.push_back(spy.get());
        }
    }
    return result;
}

int EspionageManager::getStartingSpyRank() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext state = resolveCivState(hooks, civ);
    int bonus = 0;
    resolveForEachCivMatchingUnique(hooks, civ, UniqueType::SpyStartingLevel, state,
                                    [&bonus](const Unique& unique) {
                                        if (!unique.params.empty()) {
                                            bonus += parseIntStrict(unique.params[0]);
                                        }
                                    });
    return 1 + bonus;
}

std::vector<City*> EspionageManager::getCitiesWithOurSpies() const {
    std::vector<City*> result;
    for (const auto& spy : spyList) {
        if (spy == nullptr || !spy->isSetUp()) {
            continue;
        }
        if (City* city = spy->getCityOrNull()) {
            result.push_back(city);
        }
    }
    return result;
}

Spy* EspionageManager::getSpyAssignedToCity(const City& city) const {
    for (const auto& spy : spyList) {
        if (spy != nullptr && spy->getCityOrNull() == &city) {
            return spy.get();
        }
    }
    return nullptr;
}

bool EspionageManager::shouldShowMoveSpies() const {
    if (dismissedShouldMoveSpies) {
        return false;
    }

    bool hasIdleSpy = false;
    for (const auto& spy : spyList) {
        if (spy != nullptr && spy->isIdle()) {
            hasIdleSpy = true;
            break;
        }
    }
    if (!hasIdleSpy) {
        return false;
    }

    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr) {
        return false;
    }

    for (const City* city : resolveGameInfoCities(hooks, *gameInfo)) {
        if (city == nullptr) {
            continue;
        }
        const Tile* centerTile = resolveCityCenterTile(hooks, *city);
        if (centerTile != nullptr && resolveCivHasExplored(hooks, civ, *centerTile) &&
            getSpyAssignedToCity(*city) == nullptr) {
            return true;
        }
    }
    return false;
}

std::vector<Spy*> EspionageManager::getIdleSpies() const {
    std::vector<Spy*> result;
    for (const auto& spy : spyList) {
        if (spy != nullptr && spy->isIdle()) {
            result.push_back(spy.get());
        }
    }
    return result;
}

void EspionageManager::removeAllSpies() {
    for (const auto& spy : spyList) {
        if (spy != nullptr) {
            spy->moveTo(nullptr);
        }
    }
}

void EspionageManager::recallAllSpiesFrom(const Civilization& otherCiv) {
    const auto hooks = currentHooks();
    const std::vector<City*> otherCities = resolveCivCities(hooks, otherCiv);
    std::unordered_set<const City*> otherCitySet(otherCities.begin(), otherCities.end());

    std::vector<Spy*> toRecall;
    for (const auto& spy : spyList) {
        if (spy == nullptr) {
            continue;
        }
        const City* stationedCity = spy->getCityOrNull();
        if (stationedCity != nullptr && otherCitySet.find(stationedCity) != otherCitySet.end()) {
            toRecall.push_back(spy.get());
        }
    }

    for (Spy* spy : toRecall) {
        spy->moveTo(nullptr);
    }
}

// ============================================================================
// Equality & JSON serialization
// ============================================================================

bool EspionageManager::equals(const EspionageManager& other) const {
    if (spyList.size() != other.spyList.size()) {
        return false;
    }
    for (std::size_t i = 0; i < spyList.size(); ++i) {
        const bool lhsNull = (spyList[i] == nullptr);
        const bool rhsNull = (other.spyList[i] == nullptr);
        if (lhsNull != rhsNull) {
            return false;
        }
        if (!lhsNull && *spyList[i] != *other.spyList[i]) {
            return false;
        }
    }
    return erasSpyEarnedFor == other.erasSpyEarnedFor;
}

nlohmann::json EspionageManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    if (!spyList.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& spy : spyList) {
            if (spy != nullptr) {
                arr.push_back(spy->toJson());
            }
        }
        if (!arr.empty()) {
            j["spyList"] = std::move(arr);
        }
    }

    if (!erasSpyEarnedFor.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& era : erasSpyEarnedFor) {
            arr.push_back(era);
        }
        j["erasSpyEarnedFor"] = std::move(arr);
    }

    return j;
}

void EspionageManager::loadFromJson(const nlohmann::json& j) {
    spyList.clear();
    erasSpyEarnedFor.clear();
    dismissedShouldMoveSpies = false;

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (const auto it = obj.find("spyList"); it != obj.end() && !it->is_null()) {
        if (const nlohmann::json* arr = extractJsonArray(*it)) {
            spyList.reserve(arr->size());
            for (const auto& elem : *arr) {
                if (!elem.is_null()) {
                    spyList.push_back(std::make_shared<Spy>(Spy::fromJson(elem)));
                }
            }
        }
    }

    if (const auto it = obj.find("erasSpyEarnedFor"); it != obj.end() && !it->is_null()) {
        if (const nlohmann::json* arr = extractJsonArray(*it)) {
            for (const auto& elem : *arr) {
                const nlohmann::json& item = unciv::json::detail::unwrapGdxValue(elem);
                if (item.is_string()) {
                    erasSpyEarnedFor.insert(item.get<std::string>());
                }
            }
        }
    }
}

EspionageManager EspionageManager::fromJson(const nlohmann::json& j) {
    EspionageManager manager;
    manager.loadFromJson(j);
    return manager;
}

void to_json(nlohmann::json& j, const EspionageManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, EspionageManager& manager) {
    manager.loadFromJson(j);
}

// ============================================================================
// Runtime hook management
// ============================================================================

void EspionageManager::registerRuntimeHooks() {
    auto spyHooks = Spy::getRuntimeHooks();
    if (!spyHooks.getEspionageSpyName) {
        spyHooks.getEspionageSpyName = [](const EspionageManager& manager) {
            return manager.getSpyName();
        };
    }
    if (!spyHooks.getEspionageStartingSpyRank) {
        spyHooks.getEspionageStartingSpyRank = [](const EspionageManager& manager) {
            return manager.getStartingSpyRank();
        };
    }
    if (!spyHooks.getEspionageTechsToSteal) {
        spyHooks.getEspionageTechsToSteal = [](const EspionageManager& manager,
                                               const Civilization& targetCiv) {
            return manager.getTechsToSteal(targetCiv).toVector();
        };
    }
    if (!spyHooks.getEspionageSpyAssignedToCity) {
        spyHooks.getEspionageSpyAssignedToCity = [](const EspionageManager& manager,
                                                    const City& city) {
            return manager.getSpyAssignedToCity(city);
        };
    }
    Spy::setRuntimeHooks(std::move(spyHooks));
}

void EspionageManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(espionageManagerHooksMutex());
    espionageManagerHooksSlot() = std::move(hooks);
}

EspionageManager::RuntimeHooks EspionageManager::getRuntimeHooks() {
    return currentHooks();
}

void EspionageManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(espionageManagerHooksMutex());
    espionageManagerHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::civilization::managers
