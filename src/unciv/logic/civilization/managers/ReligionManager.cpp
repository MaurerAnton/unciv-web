#include "unciv/logic/civilization/managers/ReligionManager.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/ExploredRegion.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <mutex>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::logic::civilization::managers {

namespace {

using city::City;
using city::managers::CityReligionManager;
using map::HexCoord;
using map::mapunit::MapUnit;
using map::mapunit::actions::UnitActionModifiers;
using map::tile::Tile;
using models::Counter;
using models::Religion;
using models::Spy;
using models::metadata::GameParameters;
using models::ruleset::Belief;
using models::ruleset::BeliefType;
using models::ruleset::BeliefTypeUtil;
using models::ruleset::Building;
using models::ruleset::Ruleset;
using models::ruleset::Speed;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::TriggerNotificationCategory;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;

// --- ReligionState lookup tables ---

std::size_t religionStateIndex(ReligionState state) {
    const int raw = static_cast<int>(state);
    if (raw < 0 || raw >= static_cast<int>(RELIGION_STATE_COUNT)) {
        throw std::invalid_argument("Invalid ReligionState enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, RELIGION_STATE_COUNT>& religionStateNames() {
    static const std::array<std::string, RELIGION_STATE_COUNT> kNames = {
        "None",
        "Pantheon",
        "FoundingReligion",
        "Religion",
        "EnhancingReligion",
        "EnhancedReligion"
    };
    return kNames;
}

const std::array<std::string, RELIGION_STATE_COUNT>& religionStateStrings() {
    static const std::array<std::string, RELIGION_STATE_COUNT> kStrings = {
        "None",
        "Pantheon",
        "Founding religion",
        "Religion",
        "Enhancing religion",
        "Enhanced religion"
    };
    return kStrings;
}

const std::unordered_map<std::string, ReligionState>& religionStateMap() {
    static const std::unordered_map<std::string, ReligionState> kMap = [] {
        std::unordered_map<std::string, ReligionState> map;
        map.reserve(RELIGION_STATE_COUNT);
        const auto& allEntries = ReligionStateUtil::entries();
        const auto& allNames = religionStateNames();
        for (std::size_t i = 0; i < RELIGION_STATE_COUNT; ++i) {
            map.emplace(allNames[i], allEntries[i]);
        }
        return map;
    }();
    return kMap;
}

// --- Runtime hook storage ---

std::mutex& religionManagerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ReligionManager::RuntimeHooks& religionManagerHooksSlot() {
    static ReligionManager::RuntimeHooks hooks;
    return hooks;
}

ReligionManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(religionManagerHooksMutex());
    return religionManagerHooksSlot();
}

// --- Numeric and JSON helpers ---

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

/** Formats a float closely matching JVM/Kotlin `Float.toString()` (e.g. `0.5f -> "0.5"`, `1.0f -> "1.0"`). */
std::string kotlinFloatToString(float value) {
    std::ostringstream oss;
    oss << std::setprecision(7) << value;
    std::string out = oss.str();
    if (out.find('.') == std::string::npos && out.find('e') == std::string::npos &&
        out.find('E') == std::string::npos && out != "nan" && out != "inf" && out != "-inf") {
        out += ".0";
    }
    return out;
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

// --- Runtime hook fallback resolvers ---

GameInfo* resolveCivGameInfo(const ReligionManager::RuntimeHooks& hooks,
                             const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.getCivGameInfo) {
        return relHooks.getCivGameInfo(civ);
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

const Ruleset* resolveGameInfoRuleset(const ReligionManager::RuntimeHooks& hooks,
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
    if (const auto relHooks = Religion::getRuntimeHooks(); relHooks.getGameInfoRuleset) {
        return relHooks.getGameInfoRuleset(gameInfo);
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

int resolveGameInfoTurns(const ReligionManager::RuntimeHooks& hooks, const GameInfo& gameInfo) {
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

bool resolveIsGameInfoReligionEnabled(const ReligionManager::RuntimeHooks& hooks,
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

float resolveSpeedFaithCostModifier(const ReligionManager::RuntimeHooks& hooks,
                                    const GameInfo& gameInfo,
                                    const Civilization& civ) {
    if (hooks.getGameInfoSpeed) {
        if (const Speed* speed = hooks.getGameInfoSpeed(gameInfo)) {
            return speed->faithCostModifier;
        }
    }
    if (hooks.getGameInfoSpeedFaithCostModifier) {
        return hooks.getGameInfoSpeedFaithCostModifier(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.getGameInfoSpeedModifiers) {
        if (const auto mods = condHooks.getGameInfoSpeedModifiers(gameInfo)) {
            return mods->faithCostModifier;
        }
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoSpeedStatCostModifier) {
        if (const auto mod =
                actionHooks.getGameInfoSpeedStatCostModifier(gameInfo, models::stats::Stat::Faith)) {
            return *mod;
        }
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getSpeedStatCostModifier) {
        return triggerHooks.getSpeedStatCostModifier(&civ, models::stats::Stat::Faith);
    }
    return 1.0f;
}

const GameParameters* resolveGameInfoParameters(const ReligionManager::RuntimeHooks& hooks,
                                                const GameInfo& gameInfo) {
    if (hooks.getGameInfoParameters) {
        return hooks.getGameInfoParameters(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoParameters) {
        return condHooks.getGameInfoParameters(gameInfo);
    }
    return nullptr;
}

std::vector<Civilization*> resolveGameInfoCivilizations(
    const ReligionManager::RuntimeHooks& hooks,
    const GameInfo& gameInfo) {
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoCivilizations) {
        return tileHooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivilizations) {
        return triggerHooks.getCivilizations(&gameInfo);
    }
    return {};
}

std::vector<City*> resolveGameInfoCities(const ReligionManager::RuntimeHooks& hooks,
                                         const GameInfo& gameInfo) {
    if (hooks.getGameInfoCities) {
        return hooks.getGameInfoCities(gameInfo);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.getGameInfoCities) {
        const auto constCities = relHooks.getGameInfoCities(gameInfo);
        std::vector<City*> out;
        out.reserve(constCities.size());
        for (const City* c : constCities) {
            out.push_back(const_cast<City*>(c));
        }
        return out;
    }
    if (const auto buildingHooks = Building::getRuntimeHooks(); buildingHooks.getGameInfoCities) {
        const auto constCities = buildingHooks.getGameInfoCities(gameInfo);
        std::vector<City*> out;
        out.reserve(constCities.size());
        for (const City* c : constCities) {
            out.push_back(const_cast<City*>(c));
        }
        return out;
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoCities) {
        const auto constCities = condHooks.getGameInfoCities(gameInfo);
        std::vector<City*> out;
        out.reserve(constCities.size());
        for (const City* c : constCities) {
            out.push_back(const_cast<City*>(c));
        }
        return out;
    }
    return {};
}

Religion* resolveGameInfoReligionByName(const ReligionManager::RuntimeHooks& hooks,
                                        const GameInfo& gameInfo,
                                        const std::string& religionName) {
    if (hooks.getGameInfoReligionByName) {
        return hooks.getGameInfoReligionByName(gameInfo, religionName);
    }
    if (hooks.getGameInfoReligions) {
        for (Religion* rel : hooks.getGameInfoReligions(gameInfo)) {
            if (rel != nullptr && rel->name == religionName) {
                return rel;
            }
        }
        return nullptr;
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoReligion) {
        return actionHooks.getGameInfoReligion(gameInfo, religionName);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks();
        relHooks.getGameInfoReligion) {
        return const_cast<Religion*>(relHooks.getGameInfoReligion(gameInfo, religionName));
    }
    return nullptr;
}

std::string resolveCivName(const ReligionManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivName) {
        return popupHooks.getCivName(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivName) {
        return spyHooks.getCivName(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivName) {
        return triggerHooks.getCivName(&civ);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivName) {
        return actionHooks.getCivName(civ);
    }
    return {};
}

GameContext resolveCivState(const ReligionManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.getCivState) {
        return relHooks.getCivState(civ);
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

bool resolveIsCivMajor(const ReligionManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isMajorCiv) {
        return popupHooks.isMajorCiv(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivMajor) {
        return unitHooks.isCivMajor(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.isCivMajor) {
        return spyHooks.isCivMajor(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.isCivMajor) {
        return condHooks.isCivMajor(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isMajorCiv) {
        return triggerHooks.isMajorCiv(&civ);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.isCivMajor) {
        return actionHooks.isCivMajor(civ);
    }
    return false;
}

bool resolveIsCivHuman(const ReligionManager::RuntimeHooks& hooks, const Civilization& civ) {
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

std::vector<Civilization*> resolveCivKnownCivs(const ReligionManager::RuntimeHooks& hooks,
                                               const Civilization& civ) {
    if (hooks.getCivKnownCivs) {
        return hooks.getCivKnownCivs(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivKnownCivs) {
        return spyHooks.getCivKnownCivs(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivKnownCivs) {
        return triggerHooks.getCivKnownCivs(&civ);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivKnownCivs) {
        return actionHooks.getCivKnownCivs(civ);
    }
    return {};
}

bool resolveCivKnowsCiv(const ReligionManager::RuntimeHooks& hooks,
                        const Civilization& civ,
                        const Civilization& otherCiv) {
    if (hooks.civKnowsCiv) {
        return hooks.civKnowsCiv(civ, otherCiv);
    }
    if (hooks.getCivKnownCivs) {
        const auto known = hooks.getCivKnownCivs(civ);
        return std::find(known.begin(), known.end(), &otherCiv) != known.end();
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.civKnowsCiv) {
        return tileHooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto relHooks = Religion::getRuntimeHooks(); relHooks.civKnowsCiv) {
        return relHooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.civKnowsCiv) {
        return triggerHooks.civKnowsCiv(&civ, &otherCiv);
    }
    const auto known = resolveCivKnownCivs(hooks, civ);
    return std::find(known.begin(), known.end(), &otherCiv) != known.end();
}

bool resolveCivHasExplored(const ReligionManager::RuntimeHooks& hooks,
                           const Civilization& civ,
                           const Tile& tile) {
    if (hooks.civHasExplored) {
        return hooks.civHasExplored(civ, tile);
    }
    if (const auto exploredHooks = ExploredRegion::getRuntimeHooks();
        exploredHooks.civHasExplored) {
        return exploredHooks.civHasExplored(civ, tile);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.civHasExplored) {
        return relHooks.civHasExplored(civ, tile);
    }
    if (const auto expHooks = city::managers::CityExpansionManager::getRuntimeHooks();
        expHooks.civHasExplored) {
        return expHooks.civHasExplored(civ, tile);
    }
    return tile.isExplored(civ);
}

std::vector<City*> resolveCivCities(const ReligionManager::RuntimeHooks& hooks,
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

City* resolveCivCapital(const ReligionManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivCapital) {
        return hooks.getCivCapital(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getCivCapital) {
        return const_cast<City*>(condHooks.getCivCapital(civ));
    }
    return nullptr;
}

std::vector<MapUnit*> resolveCivUnits(const ReligionManager::RuntimeHooks& hooks,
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

const BaseUnit* resolveCivEquivalentUnit(const ReligionManager::RuntimeHooks& hooks,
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

MapUnit* resolveAddUnitToCiv(const ReligionManager::RuntimeHooks& hooks,
                             Civilization& civ,
                             const BaseUnit& baseUnit,
                             City* city) {
    if (hooks.addUnitToCiv) {
        return hooks.addUnitToCiv(civ, baseUnit, city);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addUnitToCiv) {
        return triggerHooks.addUnitToCiv(&civ, &baseUnit, city);
    }
    if (city != nullptr) {
        if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.addUnitToCity) {
            return baseUnitHooks.addUnitToCity(baseUnit, civ, *city);
        }
    }
    return nullptr;
}

bool resolveCivHasUnique(const ReligionManager::RuntimeHooks& hooks,
                         const Civilization& civ,
                         UniqueType uniqueType) {
    if (hooks.civHasUnique) {
        return hooks.civHasUnique(civ, uniqueType);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.civHasUnique) {
        return relHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.civHasUnique) {
        return popupHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto buildingHooks = Building::getRuntimeHooks(); buildingHooks.civHasUnique) {
        return buildingHooks.civHasUnique(civ, uniqueType);
    }
    return false;
}

void resolveForEachCivMatchingUnique(const ReligionManager::RuntimeHooks& hooks,
                                     const Civilization& civ,
                                     UniqueType uniqueType,
                                     const GameContext& state,
                                     const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks();
        relHooks.forEachCivMatchingUnique) {
        relHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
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

void resolveForEachCivTriggeredUnique(const ReligionManager::RuntimeHooks& hooks,
                                      const Civilization& civ,
                                      UniqueType trigger,
                                      const GameContext& state,
                                      bool ignoreCities,
                                      const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivTriggeredUnique) {
        hooks.forEachCivTriggeredUnique(civ, trigger, state, ignoreCities, op);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivTriggeredUnique) {
        unitHooks.forEachCivTriggeredUnique(
            civ, trigger, state, [](const Unique&) { return true; }, op);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivTriggeredUniques) {
        for (const Unique* u : tileHooks.getCivTriggeredUniques(
                 civ, trigger, state, [](const Unique&) { return true; })) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

void resolveAddCivNotification(const ReligionManager::RuntimeHooks& hooks,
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
            if (const auto* locAction = dynamic_cast<const LocationAction*>(action.get())) {
                triggerActions.push_back(TriggerNotificationAction::makeLocation(
                    TriggerHexCoord(locAction->location().x, locAction->location().y)));
            }
        }
        triggerHooks.addNotification(&civ, text, triggerActions,
                                     NotificationCategoryUtil::toTriggerCategory(category), icons);
    }
}

std::string resolveCityId(const ReligionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityId) {
        return hooks.getCityId(city);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCityId) {
        return triggerHooks.getCityId(&city);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCityId) {
        if (auto id = ctxHooks.getCityId(&city)) {
            return *id;
        }
    }
    return {};
}

std::string resolveCityName(const ReligionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.getCityName) {
        return relHooks.getCityName(city);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCityName) {
        return tileHooks.getCityName(city);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCityName) {
        return spyHooks.getCityName(city);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityName) {
        return actionHooks.getCityName(city);
    }
    return {};
}

Tile* resolveCityCenterTile(const ReligionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.getCityCenterTile) {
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

HexCoord resolveCityLocation(const ReligionManager::RuntimeHooks& hooks, const City& city) {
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
    if (const Tile* center = resolveCityCenterTile(hooks, city)) {
        return center->position;
    }
    return HexCoord::Zero;
}

Civilization* resolveCityCiv(const ReligionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.getCityCiv) {
        return relHooks.getCityCiv(city);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCityCiv) {
        return tileHooks.getCityCiv(city);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCityCiv) {
        return unitHooks.getCityCiv(city);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityCiv) {
        return actionHooks.getCityCiv(city);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    return nullptr;
}

int resolveCityPopulation(const ReligionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityPopulation) {
        return hooks.getCityPopulation(city);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.getCityPopulation) {
        return relHooks.getCityPopulation(city);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCityPopulation) {
        return baseUnitHooks.getCityPopulation(city);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityPopulation) {
        return actionHooks.getCityPopulation(city);
    }
    return 1;
}

CityReligionManager* resolveCityReligionManager(const ReligionManager::RuntimeHooks& hooks,
                                                City& city) {
    if (hooks.getCityReligionManager) {
        return hooks.getCityReligionManager(city);
    }
    if (const auto popHooks = city::managers::CityPopulationManager::getRuntimeHooks();
        popHooks.getCityReligionManager) {
        return popHooks.getCityReligionManager(city);
    }
    return nullptr;
}

const CityReligionManager* resolveCityReligionManagerConst(
    const ReligionManager::RuntimeHooks& hooks,
    const City& city) {
    if (hooks.getCityReligionManagerConst) {
        return hooks.getCityReligionManagerConst(city);
    }
    if (hooks.getCityReligionManager) {
        return hooks.getCityReligionManager(const_cast<City&>(city));
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks();
        relHooks.getCityReligionManager) {
        return relHooks.getCityReligionManager(city);
    }
    if (const auto popHooks = city::managers::CityPopulationManager::getRuntimeHooks();
        popHooks.getCityReligionManagerConst) {
        return popHooks.getCityReligionManagerConst(city);
    }
    return nullptr;
}

const Religion* resolveCityMajorityReligion(const ReligionManager::RuntimeHooks& hooks,
                                            const City& city) {
    if (const CityReligionManager* crm = resolveCityReligionManagerConst(hooks, city)) {
        return crm->getMajorityReligion();
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityMajorityReligion) {
        return actionHooks.getCityMajorityReligion(city);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.getCityMajorityReligion) {
        return condHooks.getCityMajorityReligion(city);
    }
    return nullptr;
}

bool resolveIsCityHolyCity(const ReligionManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.isCityHolyCity) {
        return hooks.isCityHolyCity(city);
    }
    if (const CityReligionManager* crm = resolveCityReligionManagerConst(hooks, city)) {
        return crm->religionThisIsTheHolyCityOf.has_value() && !crm->isBlockedHolyCity;
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks(); relHooks.isCityHolyCity) {
        return relHooks.isCityHolyCity(city);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityReligionHolyCityOf && actionHooks.isCityBlockedHolyCity) {
        return actionHooks.getCityReligionHolyCityOf(city).has_value() &&
               !actionHooks.isCityBlockedHolyCity(city);
    }
    return false;
}

bool resolveIsCityHolyCityOf(const ReligionManager::RuntimeHooks& hooks,
                             const City& city,
                             std::string_view religionName) {
    if (hooks.isCityHolyCityOf) {
        return hooks.isCityHolyCityOf(city, religionName);
    }
    if (const CityReligionManager* crm = resolveCityReligionManagerConst(hooks, city)) {
        return !crm->isBlockedHolyCity && crm->religionThisIsTheHolyCityOf.has_value() &&
               *crm->religionThisIsTheHolyCityOf == religionName;
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityReligionHolyCityOf && actionHooks.isCityBlockedHolyCity) {
        const auto holyOf = actionHooks.getCityReligionHolyCityOf(city);
        return !actionHooks.isCityBlockedHolyCity(city) && holyOf.has_value() &&
               *holyOf == religionName;
    }
    return false;
}

bool resolveCityMatchesInFilter(const ReligionManager::RuntimeHooks& hooks,
                                const City& city,
                                std::string_view cityFilter,
                                const Civilization& viewingCiv) {
    if (hooks.cityMatchesInFilter) {
        return hooks.cityMatchesInFilter(city, cityFilter, viewingCiv);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.cityMatchesInFilter) {
        return spyHooks.cityMatchesInFilter(city, cityFilter, &viewingCiv);
    }
    if (const auto relHooks = CityReligionManager::getRuntimeHooks();
        relHooks.cityMatchesInFilter) {
        return relHooks.cityMatchesInFilter(city, cityFilter);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.cityMatchesInFilter) {
        return tileHooks.cityMatchesInFilter(city, cityFilter);
    }
    return false;
}

void resolveAddCityReligionPressure(const ReligionManager::RuntimeHooks& hooks,
                                    City& city,
                                    const std::string& religionName,
                                    int pressure) {
    if (CityReligionManager* crm = resolveCityReligionManager(hooks, city)) {
        crm->addPressure(religionName, pressure);
        return;
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.addCityReligionPressure) {
        actionHooks.addCityReligionPressure(city, religionName, pressure);
    }
}

void resolveAddUnitConstructionBonuses(const ReligionManager::RuntimeHooks& hooks,
                                       const BaseUnit& prophetUnit,
                                       MapUnit& prophet,
                                       const City& birthCity) {
    if (hooks.addUnitConstructionBonuses) {
        hooks.addUnitConstructionBonuses(prophetUnit, prophet, birthCity);
        return;
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCityConstructions) {
        if (const city::CityConstructions* constructions =
                baseUnitHooks.getCityConstructions(birthCity)) {
            prophetUnit.addConstructionBonuses(prophet, *constructions);
        }
    }
}

} // namespace

// ============================================================================
// ReligionStateUtil & free helpers
// ============================================================================

const std::array<ReligionState, RELIGION_STATE_COUNT>& ReligionStateUtil::entries() {
    static const std::array<ReligionState, RELIGION_STATE_COUNT> kEntries = {
        ReligionState::None,
        ReligionState::Pantheon,
        ReligionState::FoundingReligion,
        ReligionState::Religion,
        ReligionState::EnhancingReligion,
        ReligionState::EnhancedReligion
    };
    return kEntries;
}

const std::array<ReligionState, RELIGION_STATE_COUNT>& ReligionStateUtil::values() {
    return entries();
}

const std::string& ReligionStateUtil::name(ReligionState state) {
    return religionStateNames()[religionStateIndex(state)];
}

const std::string& ReligionStateUtil::toString(ReligionState state) {
    return religionStateStrings()[religionStateIndex(state)];
}

int ReligionStateUtil::ordinal(ReligionState state) {
    return static_cast<int>(religionStateIndex(state));
}

ReligionState ReligionStateUtil::valueOf(std::string_view stateName) {
    const auto parsed = safeValueOf(stateName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::managers::ReligionState." +
            std::string(stateName));
    }
    return *parsed;
}

std::optional<ReligionState> ReligionStateUtil::safeValueOf(std::string_view stateName) {
    const auto& map = religionStateMap();
    const auto it = map.find(std::string(stateName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool ReligionStateUtil::isValid(std::string_view stateName) {
    return safeValueOf(stateName).has_value();
}

const gdx::OrderedSet<std::string>& ReligionStateUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const std::string& entryName : religionStateNames()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json ReligionStateUtil::toJson(ReligionState state) {
    return nlohmann::json(name(state));
}

ReligionState ReligionStateUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(j);
    if (!val.is_string()) {
        throw std::invalid_argument("Expected JSON string for ReligionState");
    }
    return valueOf(val.get_ref<const std::string&>());
}

const std::string& religionStateName(ReligionState state) {
    return ReligionStateUtil::name(state);
}

const std::string& religionStateToString(ReligionState state) {
    return ReligionStateUtil::toString(state);
}

int religionStateOrdinal(ReligionState state) {
    return ReligionStateUtil::ordinal(state);
}

ReligionState religionStateValueOf(std::string_view stateName) {
    return ReligionStateUtil::valueOf(stateName);
}

std::optional<ReligionState> religionStateSafeValueOf(std::string_view stateName) {
    return ReligionStateUtil::safeValueOf(stateName);
}

std::ostream& operator<<(std::ostream& os, ReligionState state) {
    return os << ReligionStateUtil::toString(state);
}

void to_json(nlohmann::json& j, ReligionState state) {
    j = ReligionStateUtil::toJson(state);
}

void from_json(const nlohmann::json& j, ReligionState& state) {
    state = ReligionStateUtil::fromJson(j);
}

// ============================================================================
// ReligionManager lifecycle & helpers
// ============================================================================

Civilization& ReligionManager::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("ReligionManager.civInfo has not been initialized");
    }
    return *civInfo;
}

const Civilization& ReligionManager::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("ReligionManager.civInfo has not been initialized");
    }
    return *civInfo;
}

GameInfo& ReligionManager::requireGameInfo() const {
    const Civilization& civ = getCivInfo();
    GameInfo* gameInfo = resolveCivGameInfo(currentHooks(), civ);
    if (gameInfo == nullptr) {
        throw std::logic_error("ReligionManager requires an initialized civInfo.gameInfo");
    }
    return *gameInfo;
}

const Ruleset& ReligionManager::requireRuleset() const {
    const GameInfo& gameInfo = requireGameInfo();
    const Ruleset* ruleset = resolveGameInfoRuleset(currentHooks(), gameInfo);
    if (ruleset == nullptr) {
        throw std::logic_error("ReligionManager requires an initialized gameInfo.ruleset");
    }
    return *ruleset;
}

ReligionManager ReligionManager::clone() const {
    ReligionManager cloned;
    cloned.foundingCityId_ = foundingCityId_;
    cloned.shouldChoosePantheonBelief_ = shouldChoosePantheonBelief_;
    cloned.storedFaith = storedFaith;
    cloned.religionState_ = religionState_;
    cloned.freeBeliefs.putAll(freeBeliefs);
    return cloned;
}

void ReligionManager::setTransients(Civilization& civInfoRef) {
    setTransients(&civInfoRef);
}

void ReligionManager::setTransients(Civilization* civInfoPtr) {
    civInfo = civInfoPtr;
    religion = nullptr;
    if (civInfo == nullptr) {
        return;
    }
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, *civInfo);
    if (gameInfo == nullptr || !hooks.getGameInfoReligions) {
        return;
    }

    const std::vector<Religion*> allReligions = hooks.getGameInfoReligions(*gameInfo);
    // Find our religion from the map of founded religions.
    // First check if there is any major religion.
    for (Religion* candidate : allReligions) {
        if (candidate != nullptr && candidate->foundingCivPtr() == civInfo &&
            candidate->isMajorReligion()) {
            religion = candidate;
            return;
        }
    }
    // If there isn't, check for just pantheons.
    for (Religion* candidate : allReligions) {
        if (candidate != nullptr && candidate->foundingCivPtr() == civInfo) {
            religion = candidate;
            return;
        }
    }
}

void ReligionManager::startTurn() {
    if (canGenerateProphet()) {
        generateProphet();
    }
}

void ReligionManager::endTurn(int faithFromNewTurn) {
    storedFaith += faithFromNewTurn;
}

// ============================================================================
// Pantheon, faith costs, and Great Prophet generation
// ============================================================================

bool ReligionManager::isMajorityReligionForCiv(const Religion& rel) const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const std::vector<City*> cities = resolveCivCities(hooks, civ);
    int matchingCities = 0;
    for (const City* city : cities) {
        if (city == nullptr) {
            continue;
        }
        const Religion* cityMajority = resolveCityMajorityReligion(hooks, *city);
        if (cityMajority != nullptr && (cityMajority == &rel || cityMajority->name == rel.name)) {
            ++matchingCities;
        }
    }
    return matchingCities > static_cast<int>(cities.size()) / 2;
}

Counter<BeliefType> ReligionManager::freeBeliefsAsEnums() const {
    Counter<BeliefType> toReturn;
    for (const auto& [beliefTypeName, count] : freeBeliefs.entries()) {
        toReturn.add(BeliefTypeUtil::valueOf(beliefTypeName), count);
    }
    return toReturn;
}

bool ReligionManager::hasFreeBeliefs() const {
    return freeBeliefs.sumValues() > 0;
}

bool ReligionManager::usingFreeBeliefs() const {
    return (religionState_ == ReligionState::None && storedFaith < faithForPantheon()) ||
           religionState_ == ReligionState::Pantheon ||
           religionState_ == ReligionState::Religion ||
           religionState_ == ReligionState::EnhancedReligion;
}

int ReligionManager::faithForPantheon(int additionalCivs) const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();
    const Ruleset& ruleset = requireRuleset();

    int numCivs = additionalCivs;
    for (const Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (otherCiv == nullptr || !resolveIsCivMajor(hooks, *otherCiv)) {
            continue;
        }
        const ReligionManager* otherMgr =
            (otherCiv == &civ)
                ? this
                : (hooks.getCivReligionManager ? hooks.getCivReligionManager(*otherCiv) : nullptr);
        if (otherMgr != nullptr && otherMgr->religion != nullptr) {
            ++numCivs;
        }
    }

    const int cost = ruleset.modOptions.constants.pantheonBase +
                     numCivs * ruleset.modOptions.constants.pantheonGrowth;
    const float speedMod = resolveSpeedFaithCostModifier(hooks, gameInfo, civ);
    return kotlinRoundToInt(static_cast<double>(static_cast<float>(cost) * speedMod));
}

bool ReligionManager::canFoundOrExpandPantheon() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();

    if (!resolveIsGameInfoReligionEnabled(hooks, gameInfo)) {
        return false;
    }
    if (religionState_ > ReligionState::Pantheon) {
        return false;
    }
    if (!resolveIsCivMajor(hooks, civ)) {
        return false;
    }
    if (numberOfBeliefsAvailable(BeliefType::Pantheon) == 0) {
        return false; // No more available pantheons.
    }

    bool anyEnhanced = false;
    int pantheonOrHigherCount = 0;
    for (const Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (otherCiv == nullptr) {
            continue;
        }
        const ReligionManager* otherMgr =
            (otherCiv == &civ)
                ? this
                : (hooks.getCivReligionManager ? hooks.getCivReligionManager(*otherCiv) : nullptr);
        if (otherMgr == nullptr) {
            continue;
        }
        if (otherMgr->religionState_ == ReligionState::EnhancedReligion) {
            anyEnhanced = true;
        }
        if (otherMgr->religionState_ >= ReligionState::Pantheon) {
            ++pantheonOrHigherCount;
        }
    }
    if (anyEnhanced && pantheonOrHigherCount >= maxNumberOfReligions()) {
        return false;
    }

    return (religionState_ == ReligionState::None && storedFaith >= faithForPantheon()) ||
           freeBeliefs[BeliefTypeUtil::name(BeliefType::Pantheon)] > 0;
}

void ReligionManager::foundPantheon(const std::string& beliefName, bool useFreeBelief) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    GameInfo& gameInfo = requireGameInfo();

    if (!useFreeBelief) {
        // Paid for the initial pantheon using faith.
        storedFaith -= faithForPantheon();
    }

    Religion newPantheon(beliefName, gameInfo, civ, resolveGameInfoTurns(hooks, gameInfo));
    if (hooks.putGameInfoReligion) {
        religion = hooks.putGameInfoReligion(gameInfo, beliefName, std::move(newPantheon));
    }

    for (City* city : resolveCivCities(hooks, civ)) {
        if (city != nullptr) {
            resolveAddCityReligionPressure(hooks, *city, beliefName,
                                           200 * resolveCityPopulation(hooks, *city));
        }
    }

    const std::string civName = resolveCivName(hooks, civ);
    const std::vector<std::shared_ptr<NotificationAction>> actions = {
        std::make_shared<ReligionAction>(beliefName)
    };
    const std::vector<std::string> icons = {NotificationIcon::Faith};

    for (Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (otherCiv == nullptr || otherCiv == &civ || !resolveIsCivHuman(hooks, *otherCiv)) {
            continue;
        }
        const std::string text = resolveCivKnowsCiv(hooks, *otherCiv, civ)
                                     ? ("[" + civName + "]")
                                     : "[An unknown civilization]";
        resolveAddCivNotification(hooks, *otherCiv,
                                  text + " has founded pantheon [" + beliefName + "]!",
                                  actions, NotificationCategory::Religion, icons);
    }
}

int ReligionManager::greatProphetsEarned() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    if (!hooks.getCivBoughtItemsWithIncreasingPrice) {
        return 0;
    }
    const BaseUnit* prophet = getGreatProphetEquivalent();
    return hooks.getCivBoughtItemsWithIncreasingPrice(civ, prophet != nullptr ? prophet->name : "");
}

int ReligionManager::faithForNextGreatProphet() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();
    const int earned = greatProphetsEarned();

    float faithCost =
        (200.0f + static_cast<float>(100 * earned * (earned + 1)) / 2.0f) *
        resolveSpeedFaithCostModifier(hooks, gameInfo, civ);

    const GameContext civState = resolveCivState(hooks, civ);
    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::FaithCostOfGreatProphetChange, civState,
        [&faithCost](const Unique& unique) {
            if (!unique.params.empty()) {
                faithCost *= toPercentMultiplier(parseFloatStrict(unique.params[0]));
            }
        });

    return safeFloatToInt(faithCost);
}

bool ReligionManager::canGenerateProphet(bool ignoreFaithAmount) const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();

    if (!resolveIsGameInfoReligionEnabled(hooks, gameInfo)) {
        return false; // No religion, no prophets.
    }
    if (getGreatProphetEquivalent() == nullptr) {
        return false;
    }
    if (!ignoreFaithAmount && storedFaith < faithForNextGreatProphet()) {
        return false;
    }
    if (!resolveIsCivMajor(hooks, civ)) {
        return false;
    }
    if (resolveCivHasUnique(hooks, civ, UniqueType::MayNotGenerateGreatProphet)) {
        return false;
    }
    // No pantheon needed, as in Civ V: a civ without a religion only needs one still to found,
    // and picks its pantheon belief when founding.
    if (religionState_ < ReligionState::Religion && remainingFoundableReligions() == 0) {
        return false; // Too many have been founded.
    }
    return true;
}

const BaseUnit* ReligionManager::getGreatProphetEquivalent() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const Ruleset& ruleset = requireRuleset();

    const BaseUnit* baseUnit = nullptr;
    for (const auto& [unitName, unit] : ruleset.units) {
        (void)unitName;
        if (unit.hasUnique(UniqueType::MayFoundReligion)) {
            baseUnit = &unit;
            break;
        }
    }
    if (baseUnit == nullptr) {
        return nullptr;
    }
    return resolveCivEquivalentUnit(hooks, civ, *baseUnit);
}

void ReligionManager::generateProphet() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();

    const BaseUnit* prophetUnit = getGreatProphetEquivalent();
    if (prophetUnit == nullptr) {
        return; // No prophet units in this mod.
    }

    const int prophetCost = faithForNextGreatProphet();
    const float prophetSpawnChance =
        (5.0f + static_cast<float>(storedFaith - prophetCost)) / 100.0f;

    gdx::Random rng(static_cast<std::int64_t>(resolveGameInfoTurns(hooks, gameInfo)));
    if (rng.nextFloat() < prophetSpawnChance) {
        City* birthCity = nullptr;
        if (religionState_ <= ReligionState::Pantheon) {
            birthCity = resolveCivCapital(hooks, civ);
        } else {
            City* holyCity = getHolyCity();
            if (holyCity != nullptr && resolveCityCiv(hooks, *holyCity) == &civ) {
                birthCity = holyCity; // If we have a holy city, use it.
            } else {
                birthCity = resolveCivCapital(hooks, civ); // Default to capital.
            }
        }

        MapUnit* prophet = resolveAddUnitToCiv(hooks, civ, *prophetUnit, birthCity);
        if (prophet == nullptr) {
            return;
        }
        if (birthCity != nullptr) {
            // e.g. Mosque of Djenne bonuses.
            resolveAddUnitConstructionBonuses(hooks, *prophetUnit, *prophet, *birthCity);
        }
        prophet->religion =
            religion != nullptr ? std::optional<std::string>(religion->name) : std::nullopt;
        storedFaith -= prophetCost;
        if (hooks.addCivBoughtItemWithIncreasingPrice) {
            hooks.addCivBoughtItemWithIncreasingPrice(civ, prophetUnit->name, 1);
        }
    }
}

// ============================================================================
// Religion limits, belief availability, founding, and enhancing
// ============================================================================

int ReligionManager::maxNumberOfReligions() const {
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();
    const Ruleset& ruleset = requireRuleset();

    const float multiplier = ruleset.modOptions.constants.religionLimitMultiplier;
    const int base = ruleset.modOptions.constants.religionLimitBase;
    int civCount = 0;
    for (const Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (otherCiv != nullptr && resolveIsCivMajor(hooks, *otherCiv)) {
            ++civCount;
        }
    }
    return std::min(static_cast<int>(ruleset.religions.size()),
                    base + safeFloatToInt(static_cast<float>(civCount) * multiplier));
}

int ReligionManager::foundedReligionsCount() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();

    int count = 0;
    for (const Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (otherCiv == nullptr) {
            continue;
        }
        const ReligionManager* otherMgr =
            (otherCiv == &civ)
                ? this
                : (hooks.getCivReligionManager ? hooks.getCivReligionManager(*otherCiv) : nullptr);
        if (otherMgr != nullptr && otherMgr->religion != nullptr &&
            otherMgr->religionState_ >= ReligionState::Religion) {
            ++count;
        }
    }
    return count;
}

int ReligionManager::remainingFoundableReligions() const {
    // Count the number of foundable religions left given defined ruleset religions and number of civs in game.
    const int maxNumberOfAdditionalReligions = maxNumberOfReligions() - foundedReligionsCount();
    const int availableBeliefsToFound = std::min(numberOfBeliefsAvailable(BeliefType::Follower),
                                                 numberOfBeliefsAvailable(BeliefType::Founder));
    return std::min(maxNumberOfAdditionalReligions, availableBeliefsToFound);
}

std::vector<std::pair<std::string, int>>
ReligionManager::remainingFoundableReligionsBreakdown() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();
    const Ruleset& ruleset = requireRuleset();

    std::vector<std::pair<std::string, int>> result;
    result.reserve(5);

    result.emplace_back("Available religion symbols", static_cast<int>(ruleset.religions.size()));

    const float multiplier = ruleset.modOptions.constants.religionLimitMultiplier;
    const int base = ruleset.modOptions.constants.religionLimitBase;
    const std::string multStr = kotlinFloatToString(multiplier);
    const std::string baseStr = std::to_string(base);

    const bool hideCivCount =
        hooks.shouldCivHideCivCount ? hooks.shouldCivHideCivCount(civ) : false;
    if (hideCivCount) {
        int knownMajorCivs = 0;
        for (const Civilization* known : resolveCivKnownCivs(hooks, civ)) {
            if (known != nullptr && resolveIsCivMajor(hooks, *known)) {
                ++knownMajorCivs;
            }
        }
        const int knownCivs = 1 + knownMajorCivs;
        int minPlayers = 3;
        int maxPlayers = 3;
        if (const GameParameters* params = resolveGameInfoParameters(hooks, gameInfo)) {
            minPlayers = params->minNumberOfPlayers;
            maxPlayers = params->maxNumberOfPlayers;
        }
        const int estimatedCivCount =
            (std::max(minPlayers, knownCivs) + maxPlayers - 1) / 2 + 1;
        const int civsAndBase =
            base + safeFloatToInt(static_cast<float>(estimatedCivCount) * multiplier);
        result.emplace_back(
            "Estimated number of civilizations * [" + multStr + "] + [" + baseStr + "]",
            civsAndBase);
    } else {
        int civCount = 0;
        for (const Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
            if (otherCiv != nullptr && resolveIsCivMajor(hooks, *otherCiv)) {
                ++civCount;
            }
        }
        const int civsAndBase =
            base + safeFloatToInt(static_cast<float>(civCount) * multiplier);
        result.emplace_back(
            "Number of civilizations * [" + multStr + "] + [" + baseStr + "]",
            civsAndBase);
    }

    result.emplace_back("Religions already founded", foundedReligionsCount());
    result.emplace_back("Available founder beliefs", numberOfBeliefsAvailable(BeliefType::Founder));
    result.emplace_back("Available follower beliefs",
                        numberOfBeliefsAvailable(BeliefType::Follower));
    return result;
}

int ReligionManager::numberOfBeliefsAvailable(BeliefType type) const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const Ruleset& ruleset = requireRuleset();
    const GameContext civState = resolveCivState(hooks, civ);

    int count = 0;
    for (const auto& [beliefName, belief] : ruleset.beliefs) {
        (void)beliefName;
        if (type != BeliefType::Any && belief.type != type) {
            continue;
        }
        if (getReligionWithBelief(belief) != nullptr) {
            continue;
        }
        const auto onlyAvailable =
            belief.getMatchingUniques(UniqueType::OnlyAvailable,
                                      GameContext::ignoreConditionalsContext());
        bool allOnlyAvailableApply = true;
        for (const Unique* unique : onlyAvailable) {
            if (unique != nullptr && !unique->conditionalsApply(civState)) {
                allOnlyAvailableApply = false;
                break;
            }
        }
        if (!allOnlyAvailableApply) {
            continue;
        }
        if (!belief.getMatchingUniques(UniqueType::Unavailable, civState).empty()) {
            continue;
        }
        ++count;
    }
    return count;
}

Religion* ReligionManager::getReligionWithBelief(const Belief& belief) const {
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();
    if (!hooks.getGameInfoReligions) {
        return nullptr;
    }
    for (Religion* rel : hooks.getGameInfoReligions(gameInfo)) {
        if (rel != nullptr && rel->hasBelief(belief.name)) {
            return rel;
        }
    }
    return nullptr;
}

bool ReligionManager::mayFoundReligionAtAll() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();

    if (!resolveIsGameInfoReligionEnabled(hooks, gameInfo)) {
        return false; // No religion.
    }
    if (religionState_ >= ReligionState::Religion) {
        return false; // Already created a major religion.
    }
    if (!resolveIsCivMajor(hooks, civ)) {
        return false; // Only major civs may use religion.
    }
    if (remainingFoundableReligions() == 0) {
        return false; // Too many religions have already been founded.
    }
    return true;
}

bool ReligionManager::mayFoundReligionHere(const Tile& tile) const {
    if (!mayFoundReligionAtAll()) {
        return false;
    }
    if (!tile.isCityCenter()) {
        return false;
    }
    const City* city = tile.getCity();
    if (city == nullptr) {
        throw std::logic_error("City center tile has no owning city");
    }
    if (resolveIsCityHolyCity(currentHooks(), *city)) {
        return false; // No double holy cities.
    }
    return true;
}

void ReligionManager::foundReligion(const MapUnit& prophet) {
    const Tile& tile = prophet.getTile();
    if (!mayFoundReligionHere(tile)) {
        return; // How did you do this?
    }
    if (religionState_ == ReligionState::None) {
        shouldChoosePantheonBelief_ = true;
    }
    religionState_ = ReligionState::FoundingReligion;
    const City* city = tile.getCity();
    if (city == nullptr) {
        throw std::logic_error("City center tile has no owning city");
    }
    foundingCityId_ = resolveCityId(currentHooks(), *city);
}

bool ReligionManager::mayEnhanceReligionAtAll() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();

    if (!resolveIsGameInfoReligionEnabled(hooks, gameInfo)) {
        return false;
    }
    if (religion == nullptr) {
        return false; // First found a pantheon.
    }
    if (religionState_ != ReligionState::Religion) {
        return false; // First found an actual religion.
    }
    if (!resolveIsCivMajor(hooks, civ)) {
        return false; // Only major civs.
    }
    if (numberOfBeliefsAvailable(BeliefType::Follower) == 0) {
        return false; // Mod maker did not provide enough follower beliefs.
    }
    if (numberOfBeliefsAvailable(BeliefType::Enhancer) == 0) {
        return false; // Mod maker did not provide enough enhancer beliefs.
    }
    return true;
}

bool ReligionManager::mayEnhanceReligionHere(const Tile& tile) const {
    if (!mayEnhanceReligionAtAll()) {
        return false;
    }
    if (!tile.isCityCenter()) {
        return false;
    }
    return true;
}

void ReligionManager::useProphetForEnhancingReligion(const MapUnit& prophet) {
    const Tile& currentTile = prophet.getTile();
    if (!mayEnhanceReligionHere(currentTile)) {
        return; // How did you do this?
    }
    religionState_ = ReligionState::EnhancingReligion;

    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();
    if (religion == nullptr) {
        throw std::logic_error("ReligionManager.religion is null while enhancing religion");
    }

    const std::string civName = resolveCivName(hooks, civ);
    const std::string displayNameText = religion->displayName.value_or("null");
    const std::vector<std::shared_ptr<NotificationAction>> actions = {
        std::make_shared<ReligionAction>(religion->displayName)
    };
    const std::vector<std::string> icons = {NotificationIcon::Faith};

    for (Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (otherCiv == nullptr || otherCiv == &civ || !resolveIsCivHuman(hooks, *otherCiv)) {
            continue;
        }
        const std::string text = resolveCivKnowsCiv(hooks, *otherCiv, civ)
                                     ? ("[" + civName + "]")
                                     : "[An unknown civilization]";
        resolveAddCivNotification(hooks, *otherCiv,
                                  text + " has enhanced [" + displayNameText + "]!",
                                  actions, NotificationCategory::Religion, icons);
    }
}

Counter<BeliefType> ReligionManager::getBeliefsToChooseAtProphetUse(bool enhancingReligion) const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const std::string_view action = enhancingReligion ? "enhancing" : "founding";
    Counter<BeliefType> beliefsToChoose;

    // Counter of the number of available beliefs of each type.
    Counter<BeliefType> availableBeliefs;
    for (BeliefType type : BeliefTypeUtil::entries()) {
        if (type == BeliefType::None) {
            continue;
        }
        availableBeliefs[type] = numberOfBeliefsAvailable(type);
    }

    auto chooseBeliefToAdd = [&beliefsToChoose, &availableBeliefs](BeliefType type, int number) {
        const int available = availableBeliefs.get(type);
        const int numberToAdd = std::min(number, available);
        beliefsToChoose.add(type, numberToAdd);
        availableBeliefs[type] = available - numberToAdd;
        if (type != BeliefType::Any) {
            // Deduct from BeliefType::Any as well.
            availableBeliefs[BeliefType::Any] =
                availableBeliefs.get(BeliefType::Any) - numberToAdd;
        }
    };

    if (enhancingReligion) {
        chooseBeliefToAdd(BeliefType::Enhancer, 1);
    } else {
        chooseBeliefToAdd(BeliefType::Founder, 1);
        if (shouldChoosePantheonBelief_) {
            chooseBeliefToAdd(BeliefType::Pantheon, 1);
        }
    }
    chooseBeliefToAdd(BeliefType::Follower, 1);

    const GameContext civState = resolveCivState(hooks, civ);
    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::FreeExtraBeliefs, civState,
        [&](const Unique& unique) {
            if (unique.params.size() >= 3 && unique.params[2] == action) {
                const BeliefType type = BeliefTypeUtil::valueOf(unique.params[1]);
                chooseBeliefToAdd(type, parseIntStrict(unique.params[0]));
            }
        });
    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::FreeExtraAnyBeliefs, civState,
        [&](const Unique& unique) {
            if (unique.params.size() >= 2 && unique.params[1] == action) {
                chooseBeliefToAdd(BeliefType::Any, parseIntStrict(unique.params[0]));
            }
        });

    const Counter<BeliefType> freeBeliefsEnums = freeBeliefsAsEnums();
    for (const auto& [type, count] : freeBeliefsEnums.entries()) {
        chooseBeliefToAdd(type, count);
    }

    return beliefsToChoose;
}

Counter<BeliefType> ReligionManager::getBeliefsToChooseAtFounding() const {
    return getBeliefsToChooseAtProphetUse(false);
}

Counter<BeliefType> ReligionManager::getBeliefsToChooseAtEnhancing() const {
    return getBeliefsToChooseAtProphetUse(true);
}

void ReligionManager::chooseBeliefs(const std::vector<const Belief*>& beliefs,
                                    bool useFreeBeliefs) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    // Remove the free beliefs in case we had them; must be done first in case we gain more later.
    freeBeliefs.clear();

    if (religionState_ == ReligionState::None) {
        if (beliefs.empty() || beliefs[0] == nullptr) {
            throw std::invalid_argument("chooseBeliefs requires at least one belief to found a pantheon");
        }
        foundPantheon(beliefs[0]->name, useFreeBeliefs); // makes religion non-null
    }

    if (religion != nullptr) {
        religion->addBeliefs(beliefs);
    }

    const GameContext civState = resolveCivState(hooks, civ);
    switch (religionState_) {
        case ReligionState::None:
            religionState_ = ReligionState::Pantheon;
            resolveForEachCivTriggeredUnique(
                hooks, civ, UniqueType::TriggerUponFoundingPantheon, civState, false,
                [&civ](const Unique& unique) {
                    UniqueTriggerActivation::triggerUnique(unique, civ);
                });
            break;
        case ReligionState::FoundingReligion:
            religionState_ = ReligionState::Religion;
            resolveForEachCivTriggeredUnique(
                hooks, civ, UniqueType::TriggerUponFoundingReligion, civState, false,
                [&civ](const Unique& unique) {
                    UniqueTriggerActivation::triggerUnique(unique, civ);
                });
            break;
        case ReligionState::EnhancingReligion:
            religionState_ = ReligionState::EnhancedReligion;
            resolveForEachCivTriggeredUnique(
                hooks, civ, UniqueType::TriggerUponEnhancingReligion, civState, false,
                [&civ](const Unique& unique) {
                    UniqueTriggerActivation::triggerUnique(unique, civ);
                });
            break;
        default:
            break;
    }

    resolveForEachCivTriggeredUnique(
        hooks, civ, UniqueType::TriggerUponAdoptingPolicyOrBelief, civState, false,
        [&](const Unique& unique) {
            const auto& modifiers = unique.getModifiers(UniqueType::TriggerUponAdoptingPolicyOrBelief);
            for (const Belief* belief : beliefs) {
                if (belief == nullptr) {
                    continue;
                }
                const bool matches = std::any_of(
                    modifiers.begin(), modifiers.end(),
                    [belief](const Unique& mod) {
                        return !mod.params.empty() && mod.params[0] == belief->name;
                    });
                if (matches) {
                    UniqueTriggerActivation::triggerUnique(
                        unique, civ, nullptr, nullptr, std::nullopt, std::nullopt,
                        "due to adopting [" + belief->name + "]");
                }
            }
        });

    for (const Belief* belief : beliefs) {
        if (belief == nullptr) {
            continue;
        }
        for (const Unique& unique : belief->uniqueObjects()) {
            if (unique.hasTriggerConditional() || !unique.conditionalsApply(civState)) {
                continue;
            }
            const int multiplier = unique.getUniqueMultiplier(civState);
            for (int i = 0; i < multiplier; ++i) {
                UniqueTriggerActivation::triggerUnique(unique, civ);
            }
        }
    }

    if (hooks.updateCivStatsForNextTurn) {
        hooks.updateCivStatsForNextTurn(civ); // A belief can have an immediate effect on stats.
    }
}

void ReligionManager::chooseBeliefs(const std::vector<Belief>& beliefs, bool useFreeBeliefs) {
    std::vector<const Belief*> ptrs;
    ptrs.reserve(beliefs.size());
    for (const Belief& belief : beliefs) {
        ptrs.push_back(&belief);
    }
    chooseBeliefs(ptrs, useFreeBeliefs);
}

void ReligionManager::foundReligion(const std::string& displayName, const std::string& name) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    GameInfo& gameInfo = requireGameInfo();

    const int foundingTurn = religion != nullptr
                                 ? religion->foundingTurn
                                 : resolveGameInfoTurns(hooks, gameInfo);
    Religion newReligion(name, gameInfo, civ, foundingTurn);
    newReligion.displayName = displayName;
    if (religion != nullptr) {
        newReligion.addBeliefs(religion->getAllBeliefsOrdered());
    }

    if (hooks.putGameInfoReligion) {
        religion = hooks.putGameInfoReligion(gameInfo, name, std::move(newReligion));
    }

    City* holyCity = nullptr;
    for (City* candidate : resolveCivCities(hooks, civ)) {
        if (candidate != nullptr && foundingCityId_.has_value() &&
            resolveCityId(hooks, *candidate) == *foundingCityId_) {
            holyCity = candidate;
            break;
        }
    }
    if (holyCity == nullptr) {
        throw std::logic_error("Founding holy city not found in civInfo.cities");
    }

    const std::string resolvedName = religion != nullptr ? religion->name : name;
    if (CityReligionManager* crm = resolveCityReligionManager(hooks, *holyCity)) {
        crm->religionThisIsTheHolyCityOf = resolvedName;
        crm->addPressure(name, resolveCityPopulation(hooks, *holyCity) * 500);
    } else {
        resolveAddCityReligionPressure(hooks, *holyCity, name,
                                       resolveCityPopulation(hooks, *holyCity) * 500);
    }

    foundingCityId_.reset();
    shouldChoosePantheonBelief_ = false;

    for (MapUnit* unit : resolveCivUnits(hooks, civ)) {
        if (unit != nullptr && unit->hasUnique(UniqueType::ReligiousUnit) &&
            unit->hasUnique(UniqueType::TakeReligionOverBirthCity)) {
            unit->religion = resolvedName;
        }
    }

    const std::string civName = resolveCivName(hooks, civ);
    const std::string holyCityName = resolveCityName(hooks, *holyCity);
    const HexCoord holyCityLoc = resolveCityLocation(hooks, *holyCity);
    const Tile* holyCityCenter = resolveCityCenterTile(hooks, *holyCity);
    const std::vector<std::string> icons = {NotificationIcon::Faith};

    for (Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (otherCiv == nullptr || otherCiv == &civ || !resolveIsCivHuman(hooks, *otherCiv)) {
            continue;
        }
        if (resolveCivKnowsCiv(hooks, *otherCiv, civ)) {
            if (holyCityCenter != nullptr && resolveCivHasExplored(hooks, *otherCiv, *holyCityCenter)) {
                resolveAddCivNotification(
                    hooks, *otherCiv,
                    "[" + civName + "] has founded [" + displayName + "] in [" + holyCityName + "]!",
                    ReligionAction::withLocation(holyCityLoc, name),
                    NotificationCategory::Religion, icons);
            } else {
                resolveAddCivNotification(
                    hooks, *otherCiv,
                    "[" + civName + "] has founded [" + displayName + "]!",
                    {std::make_shared<ReligionAction>(name)},
                    NotificationCategory::Religion, icons);
            }
        } else {
            resolveAddCivNotification(
                hooks, *otherCiv,
                "[An unknown civilization] has founded [" + displayName + "]!",
                {std::make_shared<ReligionAction>(name)},
                NotificationCategory::Religion, icons);
        }
    }
}

// ============================================================================
// Spreading, follower counts, Holy City, and majority religion queries
// ============================================================================

bool ReligionManager::maySpreadReligionAtAll(const MapUnit& missionary) const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();

    if (!resolveIsCivMajor(hooks, civ)) {
        return false; // Only major civs.
    }
    if (!resolveIsGameInfoReligionEnabled(hooks, gameInfo)) {
        return false; // No religion, no spreading.
    }
    if (!missionary.religion.has_value()) {
        return false;
    }

    const GameInfo* missionaryGameInfo =
        missionary.civ != nullptr ? resolveCivGameInfo(hooks, *missionary.civ) : &gameInfo;
    if (missionaryGameInfo == nullptr) {
        return false;
    }

    const Religion* rel =
        resolveGameInfoReligionByName(hooks, *missionaryGameInfo, *missionary.religion);
    if (rel == nullptr || rel->isPantheon()) {
        return false;
    }
    if (UnitActionModifiers::getUsableUnitActionUniques(missionary, UniqueType::CanSpreadReligion)
            .empty()) {
        return false;
    }
    return true;
}

bool ReligionManager::maySpreadReligionNow(const MapUnit& missionary) const {
    if (!maySpreadReligionAtAll(missionary)) {
        return false;
    }
    const Tile& tile = missionary.getTile();
    if (tile.getOwner() == nullptr) {
        return false;
    }

    const auto hooks = currentHooks();
    if (missionary.currentTile != nullptr && missionary.currentTile->owningCity != nullptr) {
        const Religion* owningMajority =
            resolveCityMajorityReligion(hooks, *missionary.currentTile->owningCity);
        if (owningMajority != nullptr && missionary.religion.has_value() &&
            owningMajority->name == *missionary.religion) {
            return false;
        }
    }

    const City* tileCity = tile.getCity();
    if (tileCity == nullptr) {
        throw std::logic_error("Owned tile has no owning city");
    }
    if (const CityReligionManager* crm = resolveCityReligionManagerConst(hooks, *tileCity)) {
        if (crm->isProtectedByInquisitor(missionary.religion)) {
            return false;
        }
    }
    return true;
}

int ReligionManager::numberOfCitiesFollowingThisReligion() const {
    if (religion == nullptr) {
        return 0;
    }
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();

    int count = 0;
    for (const City* city : resolveGameInfoCities(hooks, gameInfo)) {
        if (city == nullptr) {
            continue;
        }
        const Religion* cityMajority = resolveCityMajorityReligion(hooks, *city);
        if (cityMajority != nullptr &&
            (cityMajority == religion || cityMajority->name == religion->name)) {
            ++count;
        }
    }
    return count;
}

int ReligionManager::numberOfFollowersFollowingThisReligion(std::string_view cityFilter) const {
    if (religion == nullptr) {
        return 0;
    }
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();

    int sum = 0;
    for (const City* city : resolveGameInfoCities(hooks, gameInfo)) {
        if (city == nullptr || !resolveCityMatchesInFilter(hooks, *city, cityFilter, civ)) {
            continue;
        }
        if (const CityReligionManager* crm = resolveCityReligionManagerConst(hooks, *city)) {
            sum += crm->getFollowersOf(religion->name);
        }
    }
    return sum;
}

City* ReligionManager::getHolyCity() const {
    if (religion == nullptr) {
        return nullptr;
    }
    const auto hooks = currentHooks();
    const GameInfo& gameInfo = requireGameInfo();

    for (City* city : resolveGameInfoCities(hooks, gameInfo)) {
        if (city != nullptr && resolveIsCityHolyCityOf(hooks, *city, religion->name)) {
            return city;
        }
    }
    return nullptr;
}

const Religion* ReligionManager::getMajorityReligion() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const std::vector<City*> cities = resolveCivCities(hooks, civ);

    // Count each religion present as a city majority religion.
    Counter<std::string> religionCounter;
    std::unordered_map<std::string, const Religion*> religionByName;
    for (const City* city : cities) {
        if (city == nullptr) {
            continue;
        }
        const Religion* cityMajorityReligion = resolveCityMajorityReligion(hooks, *city);
        if (cityMajorityReligion == nullptr) {
            continue;
        }
        religionCounter.add(cityMajorityReligion->name, 1);
        if (religionByName.find(cityMajorityReligion->name) == religionByName.end()) {
            religionByName.emplace(cityMajorityReligion->name, cityMajorityReligion);
        }
    }

    // Find the max-counted religion (first max entry wins, matching Kotlin's `maxByOrNull`).
    const std::string* maxName = nullptr;
    int maxCount = 0;
    for (const auto& [relName, count] : religionCounter.entries()) {
        if (maxName == nullptr || count > maxCount) {
            maxName = &relName;
            maxCount = count;
        }
    }
    if (maxName == nullptr) {
        return nullptr;
    }

    if (maxCount > static_cast<int>(cities.size()) / 2) {
        return religionByName[*maxName];
    }
    return nullptr;
}

// ============================================================================
// Equality & JSON serialization
// ============================================================================

bool ReligionManager::equals(const ReligionManager& other) const {
    return storedFaith == other.storedFaith &&
           religionState_ == other.religionState_ &&
           freeBeliefs == other.freeBeliefs &&
           foundingCityId_ == other.foundingCityId_ &&
           shouldChoosePantheonBelief_ == other.shouldChoosePantheonBelief_;
}

nlohmann::json ReligionManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    if (storedFaith != 0) {
        j["storedFaith"] = storedFaith;
    }
    if (religionState_ != ReligionState::None) {
        j["religionState"] = ReligionStateUtil::toJson(religionState_);
    }
    if (!freeBeliefs.isEmpty()) {
        j["freeBeliefs"] = freeBeliefs.toJson();
    }
    if (foundingCityId_.has_value()) {
        j["foundingCityId"] = *foundingCityId_;
    }
    if (shouldChoosePantheonBelief_) {
        j["shouldChoosePantheonBelief"] = shouldChoosePantheonBelief_;
    }

    return j;
}

void ReligionManager::loadFromJson(const nlohmann::json& j) {
    storedFaith = 0;
    religion = nullptr;
    religionState_ = ReligionState::None;
    freeBeliefs.clear();
    foundingCityId_.reset();
    shouldChoosePantheonBelief_ = false;

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (const auto it = obj.find("storedFaith"); it != obj.end() && !it->is_null()) {
        storedFaith = parseJsonInt(*it, 0);
    }
    if (const auto it = obj.find("religionState"); it != obj.end() && !it->is_null()) {
        religionState_ = ReligionStateUtil::fromJson(*it);
    }
    if (const auto it = obj.find("freeBeliefs"); it != obj.end() && !it->is_null()) {
        freeBeliefs.readFromJson(unciv::json::detail::unwrapGdxValue(*it));
    }
    if (const auto it = obj.find("foundingCityId"); it != obj.end() && !it->is_null()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_string()) {
            foundingCityId_ = val.get<std::string>();
        }
    }
    if (const auto it = obj.find("shouldChoosePantheonBelief"); it != obj.end() && !it->is_null()) {
        shouldChoosePantheonBelief_ = parseJsonBool(*it, false);
    }
}

ReligionManager ReligionManager::fromJson(const nlohmann::json& j) {
    ReligionManager manager;
    manager.loadFromJson(j);
    return manager;
}

void to_json(nlohmann::json& j, const ReligionManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, ReligionManager& manager) {
    manager.loadFromJson(j);
}

// ============================================================================
// Runtime hook management
// ============================================================================

void ReligionManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(religionManagerHooksMutex());
    religionManagerHooksSlot() = std::move(hooks);
}

ReligionManager::RuntimeHooks ReligionManager::getRuntimeHooks() {
    return currentHooks();
}

void ReligionManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(religionManagerHooksMutex());
    religionManagerHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::civilization::managers
