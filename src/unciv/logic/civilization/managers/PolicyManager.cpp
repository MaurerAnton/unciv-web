#include "unciv/logic/civilization/managers/PolicyManager.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <mutex>
#include <numeric>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::logic::civilization::managers {

namespace {

using city::City;
using map::MapSize;
using map::TileMap;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Spy;
using models::ruleset::Building;
using models::ruleset::Policy;
using models::ruleset::PolicyBranch;
using models::ruleset::Ruleset;
using models::ruleset::Speed;
using models::ruleset::nation::Difficulty;
using models::ruleset::nation::Personality;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::IHasUniques;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;

std::mutex& policyManagerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

PolicyManager::RuntimeHooks& policyManagerHooksSlot() {
    static PolicyManager::RuntimeHooks hooks;
    return hooks;
}

PolicyManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(policyManagerHooksMutex());
    return policyManagerHooksSlot();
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

/** Exact mirror of Kotlin's `Double.roundToInt()` / `Float.roundToInt()` (floor(x + 0.5)). */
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

int parseJsonInt(const nlohmann::json& j, int fallback = 0) {
    const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(j);
    if (v.is_number_integer()) {
        return v.get<int>();
    }
    if (v.is_number_float()) {
        return static_cast<int>(v.get<double>());
    }
    if (v.is_string()) {
        if (auto parsed = gdx::str::toIntOrNull(v.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    return fallback;
}

bool parseJsonBool(const nlohmann::json& j, bool fallback = false) {
    const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(j);
    if (v.is_boolean()) {
        return v.get<bool>();
    }
    if (v.is_string()) {
        const std::string s = gdx::str::trim(v.get_ref<const std::string&>());
        if (gdx::str::equalsIgnoreCase(s, "true")) {
            return true;
        }
        if (gdx::str::equalsIgnoreCase(s, "false")) {
            return false;
        }
    }
    if (v.is_number()) {
        return v.get<double>() != 0.0;
    }
    return fallback;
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

// --- Runtime hook fallback resolvers ---

GameInfo* resolveCivGameInfo(const PolicyManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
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

const Ruleset* resolveGameInfoRuleset(const PolicyManager::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoRuleset) {
        return tileHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoRuleset) {
        return unitHooks.getGameInfoRuleset(gameInfo);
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

GameContext resolveCivState(const PolicyManager::RuntimeHooks& hooks, const Civilization& civ) {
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
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivState) {
        return baseUnitHooks.getCivState(civ);
    }
    return GameContext(const_cast<Civilization*>(&civ));
}

bool resolveIsCivHuman(const PolicyManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivHuman) {
        return hooks.isCivHuman(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivPlayerType) {
        return tileHooks.getCivPlayerType(civ) == models::metadata::PlayerType::Human;
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivPlayerType) {
        return actionHooks.getCivPlayerType(civ) == models::metadata::PlayerType::Human;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivAI) {
        return !triggerHooks.isCivAI(&civ);
    }
    return false;
}

bool resolveIsCivSpectator(const PolicyManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivSpectator) {
        return hooks.isCivSpectator(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivSpectator) {
        return unitHooks.isCivSpectator(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivSpectator) {
        return tileHooks.isCivSpectator(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivSpectator) {
        return triggerHooks.isCivSpectator(&civ);
    }
    return false;
}

int resolveCivEraNumber(const PolicyManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivEraNumber) {
        return hooks.getCivEraNumber(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getCivEraNumber) {
        return condHooks.getCivEraNumber(civ);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivEraNumber) {
        return actionHooks.getCivEraNumber(civ);
    }
    return 0;
}

const Personality* resolveCivPersonality(const PolicyManager::RuntimeHooks& hooks,
                                         const Civilization& civ) {
    if (hooks.getCivPersonality) {
        return hooks.getCivPersonality(civ);
    }
    if (const auto hasUniquesHooks = IHasUniques::getRuntimeHooks();
        hasUniquesHooks.getCivPersonality) {
        return hasUniquesHooks.getCivPersonality(civ);
    }
    return nullptr;
}

std::vector<City*> resolveCivCities(const PolicyManager::RuntimeHooks& hooks,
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

bool resolveIsCityPuppet(const PolicyManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.isCityPuppet) {
        return hooks.isCityPuppet(city);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.isCityPuppet) {
        return baseUnitHooks.isCityPuppet(city);
    }
    return false;
}

int resolveGameInfoTurns(const PolicyManager::RuntimeHooks& hooks, const GameInfo& gameInfo) {
    if (hooks.getGameInfoTurns) {
        return hooks.getGameInfoTurns(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoTurns) {
        return condHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getGameInfoTurns) {
        return spyHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoTurns) {
        return actionHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getGameInfoTurns) {
        if (auto t = ctxHooks.getGameInfoTurns(&gameInfo)) {
            return *t;
        }
    }
    return 0;
}

bool resolveIsGameInfoGodMode(const PolicyManager::RuntimeHooks& hooks,
                              const GameInfo& gameInfo,
                              const Civilization& civ) {
    if (hooks.isGameInfoGodMode) {
        return hooks.isGameInfoGodMode(gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isGameInfoGodMode) {
        return tileHooks.isGameInfoGodMode(gameInfo);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.isCivGodMode) {
        return baseUnitHooks.isCivGodMode(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoParameters) {
        if (const auto* params = condHooks.getGameInfoParameters(gameInfo)) {
            return params->godMode;
        }
    }
    return false;
}

float resolveSpeedCultureCostModifier(const PolicyManager::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo,
                                      const Civilization& civ) {
    if (hooks.getGameInfoSpeed) {
        if (const Speed* speed = hooks.getGameInfoSpeed(gameInfo)) {
            return speed->cultureCostModifier;
        }
    }
    if (hooks.getGameInfoSpeedCultureCostModifier) {
        return hooks.getGameInfoSpeedCultureCostModifier(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.getGameInfoSpeedModifiers) {
        if (const auto mods = condHooks.getGameInfoSpeedModifiers(gameInfo)) {
            return mods->cultureCostModifier;
        }
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoSpeedStatCostModifier) {
        if (const auto mod =
                actionHooks.getGameInfoSpeedStatCostModifier(gameInfo, models::stats::Stat::Culture)) {
            return *mod;
        }
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getSpeedStatCostModifier) {
        return triggerHooks.getSpeedStatCostModifier(&civ, models::stats::Stat::Culture);
    }
    return 1.0f;
}

const TileMap* resolveGameInfoTileMap(const PolicyManager::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo) {
    if (hooks.getGameInfoTileMap) {
        return hooks.getGameInfoTileMap(gameInfo);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getGameInfoTileMap) {
        return spyHooks.getGameInfoTileMap(gameInfo);
    }
    return nullptr;
}

void resolveForEachCivMatchingUnique(const PolicyManager::RuntimeHooks& hooks,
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

void resolveForEachCivTriggeredUnique(
    const PolicyManager::RuntimeHooks& hooks,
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

void resolveUpdateCivResources(const PolicyManager::RuntimeHooks& hooks, Civilization& civ) {
    if (hooks.updateCivResources) {
        hooks.updateCivResources(civ);
        return;
    }
    if (const auto relHooks = city::managers::CityReligionManager::getRuntimeHooks();
        relHooks.updateCivResources) {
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

void resolveUpdateCityStats(const PolicyManager::RuntimeHooks& hooks, City& city) {
    if (hooks.updateCityStats) {
        hooks.updateCityStats(city);
        return;
    }
    if (const auto relHooks = city::managers::CityReligionManager::getRuntimeHooks();
        relHooks.updateCityStats) {
        relHooks.updateCityStats(city);
        return;
    }
    if (const auto popHooks = city::managers::CityPopulationManager::getRuntimeHooks();
        popHooks.updateCityStats) {
        popHooks.updateCityStats(city, true);
        return;
    }
    if (const auto expHooks = city::managers::CityExpansionManager::getRuntimeHooks();
        expHooks.updateCityStats) {
        expHooks.updateCityStats(city);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.updateCityStats) {
        tileHooks.updateCityStats(city);
    }
}

void resolveCityReassignPopulationDeferred(const PolicyManager::RuntimeHooks& hooks, City& city) {
    if (hooks.cityReassignPopulationDeferred) {
        hooks.cityReassignPopulationDeferred(city);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.cityReassignPopulationDeferred) {
        tileHooks.cityReassignPopulationDeferred(city);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks();
        unitHooks.setCityShouldReassignPopulation) {
        unitHooks.setCityShouldReassignPopulation(city);
    }
}

} // namespace

// ============================================================================
// Lifecycle & accessors
// ============================================================================

Civilization& PolicyManager::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("PolicyManager.civInfo has not been initialized");
    }
    return *civInfo;
}

const Civilization& PolicyManager::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("PolicyManager.civInfo has not been initialized");
    }
    return *civInfo;
}

const Ruleset& PolicyManager::requireRuleset() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr) {
        throw std::logic_error("PolicyManager requires an initialized civInfo.gameInfo");
    }
    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, *gameInfo);
    if (ruleset == nullptr) {
        throw std::logic_error("PolicyManager requires an initialized gameInfo.ruleset");
    }
    return *ruleset;
}

const gdx::OrderedMap<std::string, std::shared_ptr<Policy>>&
PolicyManager::getRulesetPolicies() const {
    return requireRuleset().policies;
}

bool PolicyManager::shouldShowPolicyPicker() const {
    return (shouldOpenPolicyPicker || freePolicies > 0) && canAdoptPolicy();
}

gdx::OrderedMap<const PolicyBranch*, int> PolicyManager::priorityMap() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);
    const std::vector<std::string> preferredVictories =
        hooks.getCivPreferredVictoryTypes ? hooks.getCivPreferredVictoryTypes(civ)
                                          : std::vector<std::string>{};
    const Personality* personality = resolveCivPersonality(hooks, civ);

    gdx::OrderedMap<const PolicyBranch*, int> value;
    for (const PolicyBranch* branch : branches()) {
        if (branch == nullptr) {
            continue;
        }
        int victoryPriority = 0;
        for (const std::string& victoryType : preferredVictories) {
            victoryPriority += branch->priorities.getOrDefault(victoryType, 0);
        }
        const int personalityPriority =
            personality != nullptr ? personality->priorities.getOrDefault(branch->name, 0) : 0;
        const float branchPriority =
            static_cast<float>(victoryPriority + personalityPriority) *
            branch->getWeightForAiDecision(civState);
        value.insertOrAssign(branch, kotlinRoundToInt(static_cast<double>(branchPriority)));
    }
    return value;
}

gdx::OrderedSet<const PolicyBranch*> PolicyManager::adoptableBranches() const {
    gdx::OrderedSet<const PolicyBranch*> result;
    for (const PolicyBranch* branch : branches()) {
        if (branch != nullptr && isAdoptable(*branch)) {
            result.insert(branch);
        }
    }
    return result;
}

gdx::OrderedSet<const PolicyBranch*> PolicyManager::incompleteBranches() const {
    gdx::OrderedSet<const PolicyBranch*> value;
    for (const PolicyBranch* branch : branches()) {
        if (branch == nullptr) {
            continue;
        }
        for (const Policy& policy : branch->policies) {
            if (isAdoptable(policy)) {
                value.insert(branch);
                break;
            }
        }
    }
    return value;
}

gdx::OrderedSet<const PolicyBranch*> PolicyManager::completedBranches() const {
    gdx::OrderedSet<const PolicyBranch*> value;
    for (const PolicyBranch* branch : branches()) {
        if (branch == nullptr) {
            continue;
        }
        const bool allAdopted = std::all_of(
            branch->policies.begin(), branch->policies.end(),
            [this](const Policy& policy) { return isAdopted(policy.name); });
        if (allAdopted) {
            value.insert(branch);
        }
    }
    return value;
}

gdx::OrderedMap<const PolicyBranch*, int> PolicyManager::branchCompletionMap() const {
    gdx::OrderedMap<const PolicyBranch*, int> value;
    for (const PolicyBranch* branch : branches()) {
        if (branch == nullptr) {
            continue;
        }
        int count = 0;
        for (const std::string& adoptedName : adoptedPolicies) {
            const Policy& adoptedPolicy = getPolicyByName(adoptedName);
            const bool inBranch = std::any_of(
                branch->policies.begin(), branch->policies.end(),
                [&adoptedPolicy](const Policy& child) {
                    return &child == &adoptedPolicy || child == adoptedPolicy;
                });
            if (inBranch) {
                ++count;
            }
        }
        value.insertOrAssign(branch, count);
    }
    return value;
}

gdx::OrderedSet<const PolicyBranch*> PolicyManager::branches() const {
    gdx::OrderedSet<const PolicyBranch*> result;
    for (const auto& [branchName, branchPtr] : requireRuleset().policyBranches) {
        (void)branchName;
        if (branchPtr != nullptr) {
            result.insert(branchPtr.get());
        }
    }
    return result;
}

PolicyManager PolicyManager::clone() const {
    PolicyManager toReturn;
    toReturn.numberOfAdoptedPolicies_ = numberOfAdoptedPolicies_;
    for (const std::string& policyName : adoptedPolicies) {
        toReturn.adoptedPolicies.insert(policyName);
    }
    toReturn.freePolicies = freePolicies;
    toReturn.shouldOpenPolicyPicker = shouldOpenPolicyPicker;
    toReturn.storedCulture = storedCulture;
    toReturn.cultureOfLast8Turns_ = cultureOfLast8Turns_;
    return toReturn;
}

const Policy& PolicyManager::getPolicyByName(const std::string& name) const {
    const auto& rulesetPolicies = getRulesetPolicies();
    const auto* entry = rulesetPolicies.getPtr(name);
    if (entry == nullptr || *entry == nullptr) {
        throw std::out_of_range("Policy not found in ruleset: " + name);
    }
    return **entry;
}

void PolicyManager::setTransients(Civilization& civInfoRef) {
    setTransients(&civInfoRef);
}

void PolicyManager::setTransients(Civilization* civInfoPtr) {
    civInfo = civInfoPtr;
    policyUniques.clear();
    if (civInfo == nullptr) {
        return;
    }
    for (const std::string& policyName : adoptedPolicies) {
        addPolicyToTransients(getPolicyByName(policyName));
    }
}

void PolicyManager::addPolicyToTransients(const Policy& policy) {
    for (const Unique& unique : policy.uniqueObjects()) {
        policyUniques.addUnique(unique);
    }
}

void PolicyManager::removePolicyFromTransients(const Policy& policy) {
    for (const Unique& unique : policy.uniqueObjects()) {
        policyUniques.removeUnique(unique);
    }
}

// ============================================================================
// Culture progression, cost formulas, and queries
// ============================================================================

void PolicyManager::addCulture(int culture) {
    const bool couldAdoptPolicyBefore = canAdoptPolicy();
    storedCulture += culture;
    if (!couldAdoptPolicyBefore && canAdoptPolicy()) {
        shouldOpenPolicyPicker = true;
    }
}

void PolicyManager::endTurn(int culture) {
    addCulture(culture);
    addCurrentCultureToCultureOfLast8Turns(culture);
}

int PolicyManager::getCultureNeededForNextPolicy() const {
    return getPolicyCultureCost(numberOfAdoptedPolicies_);
}

gdx::OrderedMap<const Policy*, int> PolicyManager::getCultureRefundMap(
    const std::vector<const Policy*>& policiesToRemove,
    int refundPercentage) const {
    int policyCostInput = numberOfAdoptedPolicies_;
    gdx::OrderedMap<const Policy*, int> policyMap;

    for (const Policy* policy : policiesToRemove) {
        if (policy == nullptr) {
            continue;
        }
        if (policy->policyBranchType() == Policy::PolicyBranchType::BranchComplete) {
            continue;
        }
        --policyCostInput;
        const int refund = (policyCostInput < 0)
                               ? FREE_POLICY_MARKER
                               : kotlinRoundToInt(static_cast<double>(
                                     static_cast<float>(getPolicyCultureCost(policyCostInput) *
                                                        refundPercentage) /
                                     100.0f));
        policyMap.insertOrAssign(policy, refund);
    }
    return policyMap;
}

int PolicyManager::getPolicyCultureCost(int numberOfAdoptedPoliciesArg) const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const GameContext civState = resolveCivState(hooks, civ);

    double policyCultureCost =
        25.0 + std::pow(static_cast<double>(numberOfAdoptedPoliciesArg * 3), 2.01);

    float worldSizeModifier =
        MapSize::predefinedInfo(MapSize::Predefined::Medium).policyCostPerCityModifier;
    if (gameInfo != nullptr) {
        if (const TileMap* tileMap = resolveGameInfoTileMap(hooks, *gameInfo)) {
            worldSizeModifier =
                MapSize::predefinedInfo(
                    tileMap->mapParameters.mapSize.getPredefinedOrNextSmaller())
                    .policyCostPerCityModifier;
        }
    }

    int nonPuppetCities = 0;
    for (const City* city : resolveCivCities(hooks, civ)) {
        if (city != nullptr && !resolveIsCityPuppet(hooks, *city)) {
            ++nonPuppetCities;
        }
    }
    float cityModifier = worldSizeModifier * static_cast<float>(nonPuppetCities - 1);

    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::LessPolicyCostFromCities, civState,
        [&cityModifier](const Unique& unique) {
            if (!unique.params.empty()) {
                cityModifier *= 1.0f - parseFloatStrict(unique.params[0]) / 100.0f;
            }
        });

    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::LessPolicyCost, civState,
        [&policyCultureCost](const Unique& unique) {
            if (!unique.params.empty()) {
                policyCultureCost *=
                    static_cast<double>(toPercentMultiplier(parseFloatStrict(unique.params[0])));
            }
        });

    if (resolveIsCivHuman(hooks, civ) && hooks.getCivDifficulty) {
        if (const Difficulty* difficulty = hooks.getCivDifficulty(civ)) {
            policyCultureCost *= static_cast<double>(difficulty->policyCostModifier);
        }
    }

    if (gameInfo != nullptr) {
        policyCultureCost *=
            static_cast<double>(resolveSpeedCultureCostModifier(hooks, *gameInfo, civ));
    }

    const int cost = kotlinRoundToInt(policyCultureCost * (1.0 + static_cast<double>(cityModifier)));
    return cost - (cost % 5);
}

std::vector<const Policy*> PolicyManager::getAdoptedPoliciesMatching(
    std::string_view policyFilter,
    const GameContext& gameContext,
    bool forRemoval) const {
    const auto& rulesetPolicies = getRulesetPolicies();
    std::vector<const Policy*> matchingPolicies;
    for (const std::string& policyName : adoptedPolicies) {
        const auto* entry = rulesetPolicies.getPtr(policyName);
        if (entry == nullptr || *entry == nullptr) {
            continue;
        }
        const Policy* policy = entry->get();
        if (policy->matchesFilter(policyFilter, gameContext)) {
            matchingPolicies.push_back(policy);
        }
    }

    if (!forRemoval) {
        return matchingPolicies;
    }

    std::vector<const Policy*> removable;
    removable.reserve(matchingPolicies.size());
    for (const Policy* policy : matchingPolicies) {
        if (policy->policyBranchType() != Policy::PolicyBranchType::BranchComplete) {
            removable.push_back(policy);
        }
    }

    std::unordered_map<const Policy*, int> indexByPtr;
    std::unordered_map<std::string, int> indexByName;
    int idx = 0;
    for (const auto& [key, policyPtr] : rulesetPolicies) {
        if (policyPtr != nullptr) {
            indexByPtr[policyPtr.get()] = idx;
            indexByName[key] = idx;
        }
        ++idx;
    }

    auto indexOf = [&](const Policy* policy) -> int {
        if (const auto it = indexByPtr.find(policy); it != indexByPtr.end()) {
            return it->second;
        }
        if (const auto it = indexByName.find(policy->name); it != indexByName.end()) {
            return it->second;
        }
        return -1;
    };

    std::stable_sort(removable.begin(), removable.end(),
                     [&](const Policy* lhs, const Policy* rhs) {
                         return indexOf(lhs) > indexOf(rhs);
                     });
    return removable;
}

std::vector<const Policy*> PolicyManager::getAdoptedPoliciesMatching(
    std::string_view policyFilter,
    bool forRemoval) const {
    const Civilization& civ = getCivInfo();
    const GameContext civState = resolveCivState(currentHooks(), civ);
    return getAdoptedPoliciesMatching(policyFilter, civState, forRemoval);
}

bool PolicyManager::isAdopted(const std::string& policyName) const {
    return adoptedPolicies.contains(policyName);
}

bool PolicyManager::isAdoptable(const Policy& policy, bool checkEra) const {
    if (isAdopted(policy.name)) {
        return false;
    }
    if (policy.policyBranchType() == Policy::PolicyBranchType::BranchComplete) {
        return false;
    }
    if (!policy.requiredPolicies.has_value()) {
        throw std::logic_error("Policy.requiredPolicies is not initialized for " + policy.name);
    }
    for (const std::string& req : *policy.requiredPolicies) {
        if (!adoptedPolicies.contains(req)) {
            return false;
        }
    }

    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    if (checkEra) {
        if (policy.branch == nullptr) {
            throw std::logic_error("Policy.branch is not initialized for " + policy.name);
        }
        const Ruleset& ruleset = requireRuleset();
        const auto* eraPtr = ruleset.eras.getPtr(policy.branch->era);
        if (eraPtr == nullptr) {
            throw std::out_of_range("Era not found in ruleset: " + policy.branch->era);
        }
        if (eraPtr->eraNumber > resolveCivEraNumber(hooks, civ)) {
            return false;
        }
    }

    const GameContext civState = resolveCivState(hooks, civ);
    const auto onlyAvailableUniques =
        policy.getMatchingUniques(UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext());
    for (const Unique* unique : onlyAvailableUniques) {
        if (unique != nullptr && !unique->conditionalsApply(civState)) {
            return false;
        }
    }
    if (policy.hasUnique(UniqueType::Unavailable, civState)) {
        return false;
    }
    return true;
}

bool PolicyManager::canAdoptPolicy() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    if (resolveIsCivSpectator(hooks, civ)) {
        return false;
    }
    if (freePolicies == 0 && storedCulture < getCultureNeededForNextPolicy()) {
        return false;
    }
    if (allPoliciesAdopted(true)) {
        return false;
    }
    return true;
}

// ============================================================================
// Adopting & removing policies
// ============================================================================

void PolicyManager::adopt(const Policy& policy, bool branchCompletion) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);

    if (!branchCompletion) {
        if (freePolicies > 0) {
            --freePolicies;
        } else if (gameInfo == nullptr || !resolveIsGameInfoGodMode(hooks, *gameInfo, civ)) {
            const int cultureNeededForNextPolicy = getCultureNeededForNextPolicy();
            if (cultureNeededForNextPolicy > storedCulture) {
                throw std::runtime_error(
                    "Trying to adopt a policy without enough culture????");
            }
            storedCulture -= cultureNeededForNextPolicy;
            ++numberOfAdoptedPolicies_;
        }
    }

    adoptedPolicies.insert(policy.name);
    addPolicyToTransients(policy);

    if (!branchCompletion && policy.branch != nullptr && !policy.branch->policies.empty()) {
        const PolicyBranch& branch = *policy.branch;
        std::size_t adoptedCount = 0;
        for (const Policy& branchPolicy : branch.policies) {
            if (isAdopted(branchPolicy.name)) {
                ++adoptedCount;
            }
        }
        if (adoptedCount == branch.policies.size() - 1) {
            // All done apart from branch completion: add branch completion.
            adopt(branch.policies.back(), true);
        }
    }

    const std::string triggerNotificationText = "due to adopting [" + policy.name + "]";
    const GameContext civState = resolveCivState(hooks, civ);
    for (const Unique& unique : policy.uniqueObjects()) {
        if (!unique.isTriggerable || unique.hasTriggerConditional() ||
            !unique.conditionalsApply(civState)) {
            continue;
        }
        const int multiplier = unique.getUniqueMultiplier(civState);
        for (int i = 0; i < multiplier; ++i) {
            UniqueTriggerActivation::triggerUnique(unique, civ, nullptr, nullptr, std::nullopt,
                                                   std::nullopt, triggerNotificationText);
        }
    }

    resolveForEachCivTriggeredUnique(
        hooks, civ, UniqueType::TriggerUponAdoptingPolicyOrBelief, civState,
        [&policy](const Unique& triggerUnique) {
            return !triggerUnique.params.empty() && triggerUnique.params[0] == policy.name;
        },
        [&civ, &triggerNotificationText](const Unique& unique) {
            UniqueTriggerActivation::triggerUnique(unique, civ, nullptr, nullptr, std::nullopt,
                                                   std::nullopt, triggerNotificationText);
        });

    resolveUpdateCivResources(hooks, civ);

    // This ALSO has the side-effect of updating CivInfo statsForNextTurn so we don't need to call it explicitly.
    for (City* city : resolveCivCities(hooks, civ)) {
        if (city != nullptr) {
            resolveUpdateCityStats(hooks, *city);
            resolveCityReassignPopulationDeferred(hooks, *city);
        }
    }

    if (!canAdoptPolicy()) {
        shouldOpenPolicyPicker = false;
    }
}

void PolicyManager::removePolicy(const Policy& policy, bool branchCompletion, bool assumeWasFree) {
    if (!adoptedPolicies.erase(policy.name)) {
        throw std::logic_error("Attempt to remove non-adopted Policy " + policy.name);
    }

    if (!assumeWasFree && numberOfAdoptedPolicies_ > 0) {
        numberOfAdoptedPolicies_ -= 1;
    }

    removePolicyFromTransients(policy);

    // If a branch is already marked as complete, revert it to incomplete.
    if (!branchCompletion && policy.branch != nullptr && !policy.branch->policies.empty()) {
        const PolicyBranch& branch = *policy.branch;
        std::size_t adoptedCount = 0;
        for (const Policy& branchPolicy : branch.policies) {
            if (isAdopted(branchPolicy.name)) {
                ++adoptedCount;
            }
        }
        if (adoptedCount == branch.policies.size() - 1) {
            removePolicy(branch.policies.back(), true);
        }
    }

    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    resolveUpdateCivResources(hooks, civ);

    // This ALSO has the side-effect of updating CivInfo statsForNextTurn so we don't need to call it explicitly.
    for (City* city : resolveCivCities(hooks, civ)) {
        if (city != nullptr) {
            resolveUpdateCityStats(hooks, *city);
            resolveCityReassignPopulationDeferred(hooks, *city);
        }
    }
}

std::optional<int> PolicyManager::getMaxPriority(
    const gdx::OrderedSet<const PolicyBranch*>& branchesToCompare) const {
    const auto priorities = priorityMap();
    std::optional<int> maxVal;
    for (const auto& [branch, priority] : priorities) {
        if (branchesToCompare.contains(branch)) {
            if (!maxVal.has_value() || priority > *maxVal) {
                maxVal = priority;
            }
        }
    }
    return maxVal;
}

int PolicyManager::getCultureFromGreatWriter() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const int sumLast8 =
        std::accumulate(cultureOfLast8Turns_.begin(), cultureOfLast8Turns_.end(), 0);
    const float speedMod =
        gameInfo != nullptr ? resolveSpeedCultureCostModifier(hooks, *gameInfo, civ) : 1.0f;
    return safeFloatToInt(static_cast<float>(sumLast8) * speedMod);
}

void PolicyManager::addCurrentCultureToCultureOfLast8Turns(int culture) {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const int turns = gameInfo != nullptr ? resolveGameInfoTurns(hooks, *gameInfo) : 0;
    const int slot = ((turns % 8) + 8) % 8;
    cultureOfLast8Turns_[static_cast<std::size_t>(slot)] = culture;
}

bool PolicyManager::allPoliciesAdopted(bool checkEra) const {
    for (const auto& [policyName, policyPtr] : getRulesetPolicies()) {
        (void)policyName;
        if (policyPtr != nullptr && isAdoptable(*policyPtr, checkEra)) {
            return false;
        }
    }
    return true;
}

// ============================================================================
// Equality & JSON serialization
// ============================================================================

bool PolicyManager::equals(const PolicyManager& other) const {
    return freePolicies == other.freePolicies &&
           storedCulture == other.storedCulture &&
           adoptedPolicies == other.adoptedPolicies &&
           numberOfAdoptedPolicies_ == other.numberOfAdoptedPolicies_ &&
           cultureOfLast8Turns_ == other.cultureOfLast8Turns_ &&
           shouldOpenPolicyPicker == other.shouldOpenPolicyPicker;
}

nlohmann::json PolicyManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    if (freePolicies != 0) {
        j["freePolicies"] = freePolicies;
    }
    if (storedCulture != 0) {
        j["storedCulture"] = storedCulture;
    }
    if (!adoptedPolicies.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& policyName : adoptedPolicies) {
            arr.push_back(policyName);
        }
        j["adoptedPolicies"] = std::move(arr);
    }
    if (numberOfAdoptedPolicies_ != 0) {
        j["numberOfAdoptedPolicies"] = numberOfAdoptedPolicies_;
    }

    const bool anyCultureHistory = std::any_of(
        cultureOfLast8Turns_.begin(), cultureOfLast8Turns_.end(), [](int v) { return v != 0; });
    if (anyCultureHistory) {
        nlohmann::json arr = nlohmann::json::array();
        for (int v : cultureOfLast8Turns_) {
            arr.push_back(v);
        }
        j["cultureOfLast8Turns"] = std::move(arr);
    }

    if (shouldOpenPolicyPicker) {
        j["shouldOpenPolicyPicker"] = shouldOpenPolicyPicker;
    }

    return j;
}

void PolicyManager::loadFromJson(const nlohmann::json& j) {
    freePolicies = 0;
    storedCulture = 0;
    adoptedPolicies.clear();
    numberOfAdoptedPolicies_ = 0;
    cultureOfLast8Turns_.fill(0);
    shouldOpenPolicyPicker = false;
    policyUniques.clear();

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (const auto it = obj.find("freePolicies"); it != obj.end() && !it->is_null()) {
        freePolicies = parseJsonInt(*it, 0);
    }
    if (const auto it = obj.find("storedCulture"); it != obj.end() && !it->is_null()) {
        storedCulture = parseJsonInt(*it, 0);
    }
    if (const auto it = obj.find("adoptedPolicies"); it != obj.end() && !it->is_null()) {
        if (const nlohmann::json* arr = extractJsonArray(*it)) {
            for (const auto& elem : *arr) {
                const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(elem);
                if (val.is_string()) {
                    adoptedPolicies.insert(val.get<std::string>());
                }
            }
        }
    }
    if (const auto it = obj.find("numberOfAdoptedPolicies"); it != obj.end() && !it->is_null()) {
        numberOfAdoptedPolicies_ = parseJsonInt(*it, 0);
    }
    if (const auto it = obj.find("cultureOfLast8Turns"); it != obj.end() && !it->is_null()) {
        if (const nlohmann::json* arr = extractJsonArray(*it)) {
            const std::size_t count = std::min<std::size_t>(arr->size(), 8);
            for (std::size_t i = 0; i < count; ++i) {
                cultureOfLast8Turns_[i] = parseJsonInt((*arr)[i], 0);
            }
        }
    }
    if (const auto it = obj.find("shouldOpenPolicyPicker"); it != obj.end() && !it->is_null()) {
        shouldOpenPolicyPicker = parseJsonBool(*it, false);
    }
}

PolicyManager PolicyManager::fromJson(const nlohmann::json& j) {
    PolicyManager manager;
    manager.loadFromJson(j);
    return manager;
}

void to_json(nlohmann::json& j, const PolicyManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, PolicyManager& manager) {
    manager.loadFromJson(j);
}

// ============================================================================
// Runtime hook management
// ============================================================================

void PolicyManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(policyManagerHooksMutex());
    policyManagerHooksSlot() = std::move(hooks);
}

PolicyManager::RuntimeHooks PolicyManager::getRuntimeHooks() {
    return currentHooks();
}

void PolicyManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(policyManagerHooksMutex());
    policyManagerHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::civilization::managers
