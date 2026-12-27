#include "unciv/logic/civilization/managers/TechManager.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/managers/PolicyManager.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/PolicyBranch.hpp"
#include "unciv/models/ruleset/tech/TechColumn.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <deque>
#include <iterator>
#include <limits>
#include <mutex>
#include <numeric>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::logic::civilization::managers {

namespace {

using city::City;
using map::HexCoord;
using map::MapSize;
using map::TileMap;
using map::mapunit::MapUnit;
using map::tile::ImprovementBuildingProblem;
using map::tile::ImprovementBuildingProblemUtil;
using map::tile::RoadStatus;
using map::tile::RoadStatusUtil;
using map::tile::Tile;
using models::Spy;
using models::ruleset::Building;
using models::ruleset::INonPerpetualConstruction;
using models::ruleset::Policy;
using models::ruleset::PolicyBranch;
using models::ruleset::Ruleset;
using models::ruleset::Speed;
using models::ruleset::nation::Difficulty;
using models::ruleset::tech::Era;
using models::ruleset::tech::TechColumn;
using models::ruleset::tech::Technology;
using models::ruleset::tile::TileImprovement;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;

std::mutex& techManagerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TechManager::RuntimeHooks& techManagerHooksSlot() {
    static TechManager::RuntimeHooks hooks;
    return hooks;
}

TechManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(techManagerHooksMutex());
    return techManagerHooksSlot();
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

int safeDoubleToInt(double value) noexcept {
    if (std::isnan(value)) {
        return 0;
    }
    if (value >= static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(value);
}

bool isConstantsAll(std::string_view value) noexcept {
    return value == "All" || value == "all";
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

float parseJsonFloat(const nlohmann::json& j, float fallback = 0.0f) {
    const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(j);
    if (v.is_number()) {
        return static_cast<float>(v.get<double>());
    }
    if (v.is_string()) {
        if (auto parsed = gdx::str::toFloatOrNull(v.get_ref<const std::string&>())) {
            return *parsed;
        }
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

GameInfo* resolveCivGameInfo(const TechManager::RuntimeHooks& hooks, const Civilization& civ) {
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

const Ruleset* resolveGameInfoRuleset(const TechManager::RuntimeHooks& hooks,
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

int resolveGameInfoTurns(const TechManager::RuntimeHooks& hooks, const GameInfo& gameInfo) {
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

float resolveSpeedScienceCostModifier(const TechManager::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo,
                                      const Civilization& civ) {
    if (hooks.getGameInfoSpeed) {
        if (const Speed* speed = hooks.getGameInfoSpeed(gameInfo)) {
            return speed->scienceCostModifier;
        }
    }
    if (hooks.getGameInfoSpeedScienceCostModifier) {
        return hooks.getGameInfoSpeedScienceCostModifier(gameInfo);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks();
        spyHooks.getGameInfoSpeedScienceCostModifier) {
        return spyHooks.getGameInfoSpeedScienceCostModifier(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.getGameInfoSpeedModifiers) {
        if (const auto mods = condHooks.getGameInfoSpeedModifiers(gameInfo)) {
            return mods->scienceCostModifier;
        }
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoSpeedStatCostModifier) {
        if (const auto mod =
                actionHooks.getGameInfoSpeedStatCostModifier(gameInfo, models::stats::Stat::Science)) {
            return *mod;
        }
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getSpeedStatCostModifier) {
        return triggerHooks.getSpeedStatCostModifier(&civ, models::stats::Stat::Science);
    }
    return 1.0f;
}

const TileMap* resolveGameInfoTileMap(const TechManager::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo) {
    if (hooks.getGameInfoTileMap) {
        return hooks.getGameInfoTileMap(gameInfo);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getGameInfoTileMap) {
        return spyHooks.getGameInfoTileMap(gameInfo);
    }
    return nullptr;
}

std::vector<Civilization*> resolveGameInfoCivilizations(const TechManager::RuntimeHooks& hooks,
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

std::string resolveCivName(const TechManager::RuntimeHooks& hooks, const Civilization& civ) {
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

GameContext resolveCivState(const TechManager::RuntimeHooks& hooks, const Civilization& civ) {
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

PlayerType resolveCivPlayerType(const TechManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivPlayerType) {
        return hooks.getCivPlayerType(civ);
    }
    if (hooks.isCivHuman) {
        return hooks.isCivHuman(civ) ? PlayerType::Human : PlayerType::AI;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivPlayerType) {
        return PlayerTypeUtil::fromMetadataPlayerType(tileHooks.getCivPlayerType(civ));
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivPlayerType) {
        return PlayerTypeUtil::fromMetadataPlayerType(actionHooks.getCivPlayerType(civ));
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivAI) {
        return triggerHooks.isCivAI(&civ) ? PlayerType::AI : PlayerType::Human;
    }
    return PlayerType::AI;
}

bool resolveIsCivHuman(const TechManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivHuman) {
        return hooks.isCivHuman(civ);
    }
    return resolveCivPlayerType(hooks, civ) == PlayerType::Human;
}

bool resolveIsCivMajor(const TechManager::RuntimeHooks& hooks, const Civilization& civ) {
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

bool resolveIsCivSpectator(const TechManager::RuntimeHooks& hooks, const Civilization& civ) {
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

bool resolveIsCivDefeated(const TechManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivDefeated) {
        return hooks.isCivDefeated(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivDefeated) {
        return unitHooks.isCivDefeated(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivDefeated) {
        return tileHooks.isCivDefeated(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.isCivAlive) {
        return !condHooks.isCivAlive(civ);
    }
    return false;
}

std::vector<Civilization*> resolveCivKnownCivs(const TechManager::RuntimeHooks& hooks,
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

std::vector<Civilization*> resolveCivKnownCivsWithSpectators(
    const TechManager::RuntimeHooks& hooks,
    const Civilization& civ) {
    if (hooks.getCivKnownCivsWithSpectators) {
        return hooks.getCivKnownCivsWithSpectators(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivKnownCivsWithSpectators) {
        return spyHooks.getCivKnownCivsWithSpectators(civ);
    }
    return resolveCivKnownCivs(hooks, civ);
}

bool resolveIsCivTechResearched(const TechManager::RuntimeHooks& hooks,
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

std::vector<City*> resolveCivCities(const TechManager::RuntimeHooks& hooks,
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

const BaseUnit* resolveCivEquivalentUnitByName(const TechManager::RuntimeHooks& hooks,
                                               const Civilization& civ,
                                               const std::string& unitName,
                                               const Ruleset& ruleset) {
    if (hooks.getCivEquivalentUnitByName) {
        return hooks.getCivEquivalentUnitByName(civ, unitName);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivEquivalentUnit) {
        return unitHooks.getCivEquivalentUnit(civ, unitName);
    }
    if (const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivEquivalentUnit) {
        return actionHooks.getCivEquivalentUnit(civ, unitName);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivEquivalentUnitByName) {
        return triggerHooks.getCivEquivalentUnitByName(&civ, unitName);
    }
    return ruleset.units.getPtr(unitName);
}

bool resolveIsCivPolicyAdoptable(const TechManager::RuntimeHooks& hooks,
                                 const Civilization& civ,
                                 const Policy& policy) {
    if (hooks.isCivPolicyAdoptable) {
        return hooks.isCivPolicyAdoptable(civ, policy);
    }
    if (hooks.getCivPolicyManager) {
        if (const PolicyManager* pm = hooks.getCivPolicyManager(civ)) {
            return pm->isAdoptable(policy);
        }
    }
    return false;
}

bool resolveCivHasUnique(const TechManager::RuntimeHooks& hooks,
                         const Civilization& civ,
                         UniqueType uniqueType) {
    if (hooks.civHasUnique) {
        return hooks.civHasUnique(civ, uniqueType);
    }
    if (const auto relHooks = city::managers::CityReligionManager::getRuntimeHooks();
        relHooks.civHasUnique) {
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

std::vector<const Unique*> resolveCivMatchingUniques(const TechManager::RuntimeHooks& hooks,
                                                     const Civilization& civ,
                                                     UniqueType uniqueType,
                                                     const GameContext& state) {
    if (hooks.getCivMatchingUniques) {
        return hooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    if (hooks.forEachCivMatchingUnique) {
        std::vector<const Unique*> out;
        hooks.forEachCivMatchingUnique(civ, uniqueType, state,
                                       [&out](const Unique& u) { out.push_back(&u); });
        return out;
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivMatchingUniques) {
        return spyHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    if (const auto buildingHooks = Building::getRuntimeHooks();
        buildingHooks.getCivMatchingUniques) {
        return buildingHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivMatchingUniques) {
        return baseUnitHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivMatchingUnique) {
        std::vector<const Unique*> out;
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, state,
                                           [&out](const Unique& u) { out.push_back(&u); });
        return out;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.forEachCivMatchingUnique) {
        std::vector<const Unique*> out;
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, state,
                                           [&out](const Unique& u) { out.push_back(&u); });
        return out;
    }
    return {};
}

void resolveForEachCivMatchingUnique(const TechManager::RuntimeHooks& hooks,
                                     const Civilization& civ,
                                     UniqueType uniqueType,
                                     const GameContext& state,
                                     const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    for (const Unique* u : resolveCivMatchingUniques(hooks, civ, uniqueType, state)) {
        if (u != nullptr) {
            op(*u);
        }
    }
}

void resolveForEachCivTriggeredUnique(
    const TechManager::RuntimeHooks& hooks,
    const Civilization& civ,
    UniqueType trigger,
    const GameContext& state,
    bool ignoreCities,
    const std::function<bool(const Unique&)>& triggerFilter,
    const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivTriggeredUnique) {
        hooks.forEachCivTriggeredUnique(civ, trigger, state, ignoreCities, triggerFilter, op);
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

void resolveUpdateCivResources(const TechManager::RuntimeHooks& hooks, Civilization& civ) {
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

void resolveAddCivNotification(const TechManager::RuntimeHooks& hooks,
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
            } else if (const auto* techAction = dynamic_cast<const TechAction*>(action.get())) {
                triggerActions.push_back(TriggerNotificationAction::makeTech(techAction->techName()));
            } else if (const auto* policyAction = dynamic_cast<const PolicyAction*>(action.get())) {
                triggerActions.push_back(
                    TriggerNotificationAction::makePolicy(policyAction->select()));
            }
        }
        triggerHooks.addNotification(&civ, text, triggerActions,
                                     NotificationCategoryUtil::toTriggerCategory(category), icons);
    }
}

std::string resolveCityName(const TechManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
    }
    if (const auto relHooks = city::managers::CityReligionManager::getRuntimeHooks();
        relHooks.getCityName) {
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

HexCoord resolveCityLocation(const TechManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityLocation) {
        return hooks.getCityLocation(city);
    }
    if (const auto relHooks = city::managers::CityReligionManager::getRuntimeHooks();
        relHooks.getCityLocation) {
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

bool resolveIsCityPuppet(const TechManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.isCityPuppet) {
        return hooks.isCityPuppet(city);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.isCityPuppet) {
        return baseUnitHooks.isCityPuppet(city);
    }
    return false;
}

void resolveCityReassignPopulationDeferred(const TechManager::RuntimeHooks& hooks, City& city) {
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

bool hasNoImprovementBuildingProblems(const TileImprovement& improvement,
                                      const GameContext& gameContext) {
    for (ImprovementBuildingProblem problem : ImprovementBuildingProblemUtil::entries()) {
        if (ImprovementBuildingProblemUtil::isRelevant(problem, improvement, gameContext, nullptr)) {
            return false;
        }
    }
    return true;
}

} // namespace

// ============================================================================
// Lifecycle & accessors
// ============================================================================

Civilization& TechManager::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("TechManager.civInfo has not been initialized");
    }
    return *civInfo;
}

const Civilization& TechManager::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("TechManager.civInfo has not been initialized");
    }
    return *civInfo;
}

const Ruleset& TechManager::getRuleset() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr) {
        throw std::logic_error("TechManager requires an initialized civInfo.gameInfo");
    }
    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, *gameInfo);
    if (ruleset == nullptr) {
        throw std::logic_error("TechManager requires an initialized gameInfo.ruleset");
    }
    return *ruleset;
}

TechManager TechManager::clone() const {
    TechManager toReturn;
    for (const std::string& techName : techsResearched) {
        toReturn.techsResearched.insert(techName);
    }
    toReturn.freeTechs = freeTechs;
    toReturn.repeatingTechsResearched = repeatingTechsResearched;
    for (const auto& [techName, progress] : techsInProgress) {
        toReturn.techsInProgress.insertOrAssign(techName, progress);
    }
    toReturn.techsToResearch = techsToResearch;
    toReturn.scienceOfLast8Turns = scienceOfLast8Turns;
    toReturn.scienceFromResearchAgreements = scienceFromResearchAgreements;
    toReturn.overflowScience_ = overflowScience_;
    toReturn.goldPercentConvertedToScience = goldPercentConvertedToScience;
    return toReturn;
}

// ============================================================================
// Technology cost & research queries
// ============================================================================

float TechManager::getScienceModifier(std::string_view techName) const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);

    int numberOfCivsResearchedThisTech = 0;
    for (const Civilization* knownCiv : resolveCivKnownCivs(hooks, civ)) {
        if (knownCiv != nullptr && resolveIsCivMajor(hooks, *knownCiv) &&
            resolveIsCivTechResearched(hooks, *knownCiv, techName)) {
            ++numberOfCivsResearchedThisTech;
        }
    }

    int numberOfCivsRemaining = 0;
    if (gameInfo != nullptr) {
        for (const Civilization* otherCiv : resolveGameInfoCivilizations(hooks, *gameInfo)) {
            if (otherCiv != nullptr && resolveIsCivMajor(hooks, *otherCiv) &&
                !resolveIsCivDefeated(hooks, *otherCiv)) {
                ++numberOfCivsRemaining;
            }
        }
    }

    if (numberOfCivsRemaining == 0) {
        return 1.0f;
    }
    return 1.0f + static_cast<float>(numberOfCivsResearchedThisTech) /
                      static_cast<float>(numberOfCivsRemaining) * 0.3f;
}

int TechManager::costOfTech(const std::string& techName) const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const Ruleset& ruleset = getRuleset();

    const auto* techEntry = ruleset.technologies.getPtr(techName);
    if (techEntry == nullptr || *techEntry == nullptr) {
        throw std::out_of_range("Technology not found in ruleset: " + techName);
    }

    float techCost = static_cast<float>((*techEntry)->cost);
    if (resolveIsCivHuman(hooks, civ) && hooks.getCivDifficulty) {
        if (const Difficulty* difficulty = hooks.getCivDifficulty(civ)) {
            techCost *= difficulty->researchCostModifier;
        }
    }
    if (gameInfo != nullptr) {
        techCost *= resolveSpeedScienceCostModifier(hooks, *gameInfo, civ);
    }
    techCost /= getScienceModifier(techName);

    MapSize::Predefined predefinedSize = MapSize::Predefined::Medium;
    if (gameInfo != nullptr) {
        if (const TileMap* tileMap = resolveGameInfoTileMap(hooks, *gameInfo)) {
            predefinedSize = tileMap->mapParameters.mapSize.getPredefinedOrNextSmaller();
        }
    }
    const MapSize::PredefinedInfo& mapSizePredef = MapSize::predefinedInfo(predefinedSize);
    techCost *= mapSizePredef.techCostMultiplier;

    int nonPuppetCities = 0;
    for (const City* city : resolveCivCities(hooks, civ)) {
        if (city != nullptr && !resolveIsCityPuppet(hooks, *city)) {
            ++nonPuppetCities;
        }
    }
    float cityModifier =
        static_cast<float>(nonPuppetCities - 1) * mapSizePredef.techCostPerCityModifier;

    const GameContext civState = resolveCivState(hooks, civ);
    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::LessTechCostFromCities, civState,
        [&cityModifier](const Unique& unique) {
            if (!unique.params.empty()) {
                cityModifier *= 1.0f - parseFloatStrict(unique.params[0]) / 100.0f;
            }
        });
    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::LessTechCost, civState,
        [&techCost](const Unique& unique) {
            if (!unique.params.empty()) {
                techCost *= toPercentMultiplier(parseFloatStrict(unique.params[0]));
            }
        });

    techCost *= 1.0f + cityModifier;
    return safeFloatToInt(techCost);
}

const Technology* TechManager::currentTechnology() const {
    const std::optional<std::string> currentName = currentTechnologyName();
    if (!currentName.has_value()) {
        return nullptr;
    }
    const auto* entry = getRuleset().technologies.getPtr(*currentName);
    return (entry != nullptr && *entry != nullptr) ? entry->get() : nullptr;
}

std::optional<std::string> TechManager::currentTechnologyName() const {
    if (techsToResearch.empty()) {
        return std::nullopt;
    }
    return techsToResearch.front();
}

int TechManager::researchOfTech(const std::optional<std::string>& techName) const {
    if (!techName.has_value()) {
        return 0;
    }
    return researchOfTech(*techName);
}

int TechManager::researchOfTech(const std::string& techName) const {
    return techsInProgress.getOrDefault(techName, 0);
}

int TechManager::remainingScienceToTech(const std::string& techName) const {
    const int spareScience = canBeResearched(techName) ? getOverflowScience() : 0;
    return costOfTech(techName) - researchOfTech(techName) - spareScience;
}

std::string TechManager::turnsToTech(const std::string& techName) const {
    const double remainingCost = static_cast<double>(remainingScienceToTech(techName));
    if (remainingCost <= 0.0) {
        return models::translations::tr(0);
    }

    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const float sciencePerTurn =
        hooks.getCivScienceForNextTurn ? hooks.getCivScienceForNextTurn(civ) : 0.0f;
    if (sciencePerTurn <= 0.0f) {
        return std::string(INFINITY_SYMBOL);
    }

    const int turns =
        std::max(1, safeDoubleToInt(std::ceil(remainingCost / static_cast<double>(sciencePerTurn))));
    return models::translations::tr(turns);
}

bool TechManager::isResearched(const std::string& techName) const {
    return techsResearched.contains(techName);
}

bool TechManager::isResearched(const INonPerpetualConstruction& construction) const {
    for (const std::string& requiredTech : construction.requiredTechs()) {
        if (!isResearched(requiredTech)) {
            return false;
        }
    }
    return true;
}

bool TechManager::isRevealed(const TileResource& resource) const {
    if (!resource.revealedBy.has_value()) {
        return true;
    }
    return isResearched(*resource.revealedBy);
}

bool TechManager::isObsolete(const BaseUnit& unit) const {
    for (const std::string& obsoleteTech : unit.techsThatObsoleteThis()) {
        if (isResearched(obsoleteTech)) {
            return true;
        }
    }
    return false;
}

bool TechManager::isUnresearchable(const Technology& tech) const {
    const Civilization& civ = getCivInfo();
    const GameContext civState = resolveCivState(currentHooks(), civ);

    const auto onlyAvailable =
        tech.getMatchingUniques(UniqueType::OnlyAvailable,
                                GameContext::ignoreConditionalsContext());
    for (const Unique* unique : onlyAvailable) {
        if (unique != nullptr && !unique->conditionalsApply(civState)) {
            return true;
        }
    }
    if (tech.hasUnique(UniqueType::Unavailable, civState)) {
        return true;
    }
    return false;
}

bool TechManager::canBeResearched(const std::string& techName) const {
    const auto* entry = getRuleset().technologies.getPtr(techName);
    if (entry == nullptr || *entry == nullptr) {
        throw std::out_of_range("Technology not found in ruleset: " + techName);
    }
    const Technology& tech = **entry;

    if (isUnresearchable(tech)) {
        return false;
    }
    if (isResearched(tech.name) && !tech.isContinuallyResearchable()) {
        return false;
    }

    for (const std::string& prereq : tech.prerequisites) {
        if (!isResearched(prereq)) {
            return false;
        }
    }
    return true;
}

std::vector<const Technology*> TechManager::getRequiredTechsToDestination(
    const Technology& destinationTech) const {
    std::vector<const Technology*> prerequisites;
    std::deque<const Technology*> checkPrerequisites;

    if (isUnresearchable(destinationTech)) {
        return {};
    }
    checkPrerequisites.push_back(&destinationTech);

    const Ruleset& ruleset = getRuleset();
    while (!checkPrerequisites.empty()) {
        const Technology* techToCheck = checkPrerequisites.front();
        checkPrerequisites.pop_front();

        if (isUnresearchable(*techToCheck)) {
            return {};
        }

        // Future tech can have been researched even when we're researching it, so skipping it
        // would leave 0 techs in required techs.
        const bool alreadyAdded =
            std::find(prerequisites.begin(), prerequisites.end(), techToCheck) !=
            prerequisites.end();
        if (!techToCheck->isContinuallyResearchable() &&
            (isResearched(techToCheck->name) || alreadyAdded)) {
            continue; // No need to add or check prerequisites.
        }

        for (const std::string& prerequisite : techToCheck->prerequisites) {
            const auto* entry = ruleset.technologies.getPtr(prerequisite);
            if (entry == nullptr || *entry == nullptr) {
                throw std::out_of_range("Prerequisite technology not found in ruleset: " +
                                        prerequisite);
            }
            checkPrerequisites.push_back(entry->get());
        }
        prerequisites.push_back(techToCheck);
    }

    std::stable_sort(prerequisites.begin(), prerequisites.end(),
                     [](const Technology* lhs, const Technology* rhs) {
                         if (lhs->column == nullptr || rhs->column == nullptr) {
                             throw std::logic_error("Technology.column is not initialized");
                         }
                         return lhs->column->columnNumber < rhs->column->columnNumber;
                     });
    return prerequisites;
}

int TechManager::getScienceFromGreatScientist() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const int sumLast8 =
        std::accumulate(scienceOfLast8Turns.begin(), scienceOfLast8Turns.end(), 0);
    const float speedMod =
        gameInfo != nullptr ? resolveSpeedScienceCostModifier(hooks, *gameInfo, civ) : 1.0f;
    return safeFloatToInt(static_cast<float>(sumLast8) * speedMod);
}

void TechManager::addCurrentScienceToScienceOfLast8Turns(int science) {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const int turns = gameInfo != nullptr ? resolveGameInfoTurns(hooks, *gameInfo) : 0;
    const int slot = ((turns % 8) + 8) % 8;
    scienceOfLast8Turns[static_cast<std::size_t>(slot)] = science;
}

int TechManager::limitOverflowScience(int overflowScienceArg) const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const float scienceForNextTurn =
        hooks.getCivScienceForNextTurn ? hooks.getCivScienceForNextTurn(civ) : 0.0f;

    const std::optional<std::string> currentName = currentTechnologyName();
    if (!currentName.has_value()) {
        throw std::logic_error("limitOverflowScience requires an active currentTechnologyName");
    }
    const auto* techEntry = getRuleset().technologies.getPtr(*currentName);
    if (techEntry == nullptr || *techEntry == nullptr) {
        throw std::out_of_range("Technology not found in ruleset: " + *currentName);
    }

    // Intentionally uses the absolute ruleset tech cost, not costOfTech().
    const int cap = std::max(safeFloatToInt(scienceForNextTurn) * 5, (*techEntry)->cost);
    return std::min(overflowScienceArg, cap);
}

int TechManager::calculateScienceFromResearchAgreements() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);

    float researchAgreementModifier = 0.5f;
    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::ScienceFromResearchAgreements, civState,
        [&researchAgreementModifier](const Unique& unique) {
            if (!unique.params.empty()) {
                researchAgreementModifier += parseFloatStrict(unique.params[0]) / 200.0f;
            }
        });
    return safeFloatToInt(static_cast<float>(scienceFromResearchAgreements / 3) *
                          researchAgreementModifier);
}

// ============================================================================
// Research progression & technology completion
// ============================================================================

void TechManager::endTurn(int scienceForNewTurn) {
    addCurrentScienceToScienceOfLast8Turns(scienceForNewTurn);
    if (!currentTechnologyName().has_value()) {
        return;
    }

    int finalScienceToAdd = scienceForNewTurn;

    if (scienceFromResearchAgreements != 0) {
        const int scienceBoost = calculateScienceFromResearchAgreements();
        finalScienceToAdd += scienceBoost;
        scienceFromResearchAgreements = 0;
        resolveAddCivNotification(
            currentHooks(), getCivInfo(),
            "We gained [" + std::to_string(scienceBoost) + "] Science from Research Agreement",
            {}, NotificationCategory::General, {NotificationIcon::Science});
    }
    if (overflowScience_ != 0) {
        finalScienceToAdd += getOverflowScience();
        overflowScience_ = 0;
    }

    addScience(finalScienceToAdd);
}

void TechManager::addScience(int scienceGet) {
    const std::optional<std::string> currentTechOpt = currentTechnologyName();
    if (!currentTechOpt.has_value()) {
        overflowScience_ += scienceGet;
        return;
    }

    const std::string& currentTech = *currentTechOpt;
    const int updatedProgress = researchOfTech(currentTech) + scienceGet;
    techsInProgress.insertOrAssign(currentTech, updatedProgress);

    const int requiredCost = costOfTech(currentTech);
    if (updatedProgress < requiredCost) {
        return;
    }

    // Completed the technology.
    const int extraScienceLeftOver = updatedProgress - requiredCost;
    overflowScience_ += limitOverflowScience(extraScienceLeftOver);
    addTechnology(currentTech);
}

void TechManager::updateResearchProgress() {
    const std::optional<std::string> currentTechOpt = currentTechnologyName();
    if (!currentTechOpt.has_value()) {
        return;
    }
    const int realOverflow = getOverflowScience();
    const int scienceSpent = researchOfTech(*currentTechOpt) + realOverflow;
    if (scienceSpent >= costOfTech(*currentTechOpt)) {
        overflowScience_ = 0;
        addScience(realOverflow);
    }
}

void TechManager::getFreeTechnology(const std::string& techName) {
    --freeTechs;
    addTechnology(techName);
}

void TechManager::addTechnology(const std::string& techName, bool showNotification) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const Ruleset& ruleset = getRuleset();

    const bool isNewTech = techsResearched.insert(techName);

    const auto* techEntry = ruleset.technologies.getPtr(techName);
    if (techEntry == nullptr || *techEntry == nullptr) {
        throw std::out_of_range("Technology not found in ruleset: " + techName);
    }
    const Technology* newTech = techEntry->get();

    if (!newTech->isContinuallyResearchable()) {
        const auto it = std::find(techsToResearch.begin(), techsToResearch.end(), techName);
        if (it != techsToResearch.end()) {
            techsToResearch.erase(it);
        }
    } else {
        ++repeatingTechsResearched;
    }

    techsInProgress.erase(techName);
    // Use withItem to avoid concurrent modification issues.
    researchedTechnologies = utils::withItem(researchedTechnologies, newTech);
    addTechToTransients(*newTech);

    moveToNewEra(showNotification);

    if (!resolveIsCivSpectator(hooks, civ) && showNotification) {
        resolveAddCivNotification(
            hooks, civ, "Research of [" + techName + "] has completed!",
            {std::make_shared<TechAction>(techName)},
            NotificationCategory::General, {NotificationIcon::Science});
    }
    if (isNewTech && hooks.addCivPopupAlert) {
        hooks.addCivPopupAlert(civ, PopupAlert(AlertType::TechResearched, techName));
    }

    const std::string triggerNotificationText = "due to researching [" + techName + "]";
    const GameContext civState = resolveCivState(hooks, civ);
    for (const Unique& unique : newTech->uniqueObjects()) {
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
        hooks, civ, UniqueType::TriggerUponResearch, civState, true,
        [newTech, &civState](const Unique& triggerUnique) {
            return !triggerUnique.params.empty() &&
                   newTech->matchesFilter(triggerUnique.params[0], civState);
        },
        [&civ, &triggerNotificationText](const Unique& unique) {
            UniqueTriggerActivation::triggerUnique(unique, civ, nullptr, nullptr, std::nullopt,
                                                   std::nullopt, triggerNotificationText);
        });

    if (resolveCivPlayerType(hooks, civ) == PlayerType::Human && hooks.notifyExploredResources) {
        if (GameInfo* gameInfo = resolveCivGameInfo(hooks, civ)) {
            for (const auto& [resName, resource] : ruleset.tileResources) {
                (void)resName;
                if (resource.revealedBy.has_value() && *resource.revealedBy == techName) {
                    hooks.notifyExploredResources(*gameInfo, civ, resource, 5);
                }
            }
        }
    }

    updateTransientBooleans();

    // When hurrying research, resource availability may now be out of date.
    resolveUpdateCivResources(hooks, civ);

    for (City* city : resolveCivCities(hooks, civ)) {
        if (city != nullptr) {
            resolveCityReassignPopulationDeferred(hooks, *city);
        }
    }

    obsoleteOldUnits(techName);

    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::MayanGainGreatPerson, civState,
        [&hooks, &civ, &techName](const Unique& unique) {
            if (unique.params.size() > 1 && unique.params[1] == techName) {
                resolveAddCivNotification(
                    hooks, civ, "You have unlocked [The Long Count]!",
                    {std::make_shared<MayaLongCountAction>()},
                    NotificationCategory::General, {MAYA_CALENDAR_NOTIFICATION_ICON});
            }
        });

    updateResearchProgress();
}

void TechManager::obsoleteOldUnits(const std::string& techName) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const Ruleset& ruleset = getRuleset();

    // Build a map from obsoleted unit names to their (nation-specific) upgrades.
    gdx::OrderedMap<std::string, const BaseUnit*> obsoleteUnits;
    for (const auto& [unitKey, baseUnit] : ruleset.units) {
        const std::optional<std::string> upgradesTo =
            baseUnit.automaticallyUpgradedInProductionToUnitByTech(techName);
        if (!upgradesTo.has_value()) {
            continue;
        }
        const BaseUnit* equivalent =
            resolveCivEquivalentUnitByName(hooks, civ, *upgradesTo, ruleset);
        if (equivalent != nullptr) {
            obsoleteUnits.insertOrAssign(unitKey, equivalent);
        }
    }
    if (obsoleteUnits.empty()) {
        return;
    }

    // Apply each upgrade to all city construction queues and record which cities changed.
    gdx::OrderedMap<std::string, gdx::OrderedSet<City*>> unitUpgrades;
    for (const auto& [unitKey, upgradeUnit] : obsoleteUnits) {
        (void)upgradeUnit;
        unitUpgrades.insertOrAssign(unitKey, gdx::OrderedSet<City*>{});
    }

    auto transformConstruction = [&](const std::string& oldName,
                                     City* city) -> std::optional<std::string> {
        auto* citySet = unitUpgrades.getPtr(oldName);
        if (citySet == nullptr) {
            return oldName; // Entry OK, not obsolete.
        }
        citySet->insert(city); // Remember city updated its queue.
        const BaseUnit* const* replacement = obsoleteUnits.getPtr(oldName);
        if (replacement != nullptr && *replacement != nullptr) {
            return (*replacement)->name;
        }
        return std::nullopt; // Remove from queue.
    };

    if (hooks.editCityConstructionQueue) {
        for (City* city : resolveCivCities(hooks, civ)) {
            if (city == nullptr) {
                continue;
            }
            hooks.editCityConstructionQueue(*city, [&](std::vector<std::string>& queue) {
                std::vector<std::string> transformed;
                transformed.reserve(queue.size());
                for (const std::string& item : queue) {
                    if (auto mapped = transformConstruction(item, city)) {
                        transformed.push_back(std::move(*mapped));
                    }
                }
                queue.clear();
                queue.insert(queue.end(), std::make_move_iterator(transformed.begin()),
                             std::make_move_iterator(transformed.end()));
            });
        }
    }

    // Add notifications for obsolete units/constructions.
    for (const auto& [unitName, cities] : unitUpgrades) {
        if (cities.empty()) {
            continue;
        }

        // Validate immediately for mid-turn free tech picks (e.g. Oxford University) so hammers
        // transfer to the upgraded unit right away.
        if (hooks.validateCityInProgressConstructions) {
            for (City* city : cities) {
                if (city != nullptr) {
                    hooks.validateCityInProgressConstructions(*city);
                }
            }
        }

        std::vector<HexCoord> cityLocations;
        cityLocations.reserve(cities.size());
        for (const City* city : cities) {
            if (city != nullptr) {
                cityLocations.push_back(resolveCityLocation(hooks, *city));
            }
        }
        const auto locationActions = LocationAction::toActions(cityLocations);

        const City* firstCity = *cities.begin();
        const std::string cityText =
            (cities.size() == 1 && firstCity != nullptr)
                ? ("[" + resolveCityName(hooks, *firstCity) + "]")
                : ("[" + std::to_string(cities.size()) + "] cities");

        const BaseUnit* const* newUnitPtr = obsoleteUnits.getPtr(unitName);
        const bool hasReplacement = (newUnitPtr != nullptr && *newUnitPtr != nullptr);
        const std::string text =
            hasReplacement
                ? (cityText + " changed production from [" + unitName + "] to [" +
                   (*newUnitPtr)->name + "]")
                : ("[" + unitName + "] has become obsolete and was removed from the queue in " +
                   cityText + "!");
        const std::vector<std::string> icons =
            hasReplacement
                ? std::vector<std::string>{unitName, NotificationIcon::Construction,
                                           (*newUnitPtr)->name}
                : std::vector<std::string>{NotificationIcon::Construction};

        resolveAddCivNotification(hooks, civ, text, locationActions,
                                  NotificationCategory::Production, icons);
    }
}

void TechManager::moveToNewEra(bool showNotification) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const Ruleset& ruleset = getRuleset();

    const Era previousEra = era;
    updateEra();
    const Era currentEra = era;
    if (previousEra == currentEra) {
        return;
    }

    if (showNotification) {
        const bool isSpectator = resolveIsCivSpectator(hooks, civ);
        if (!isSpectator) {
            resolveAddCivNotification(
                hooks, civ, "You have entered the [" + currentEra.name + "]!",
                {}, NotificationCategory::General, {NotificationIcon::Science});
        }
        if (resolveIsCivMajor(hooks, civ)) {
            const std::string civName = resolveCivName(hooks, civ);
            for (Civilization* knownCiv : resolveCivKnownCivsWithSpectators(hooks, civ)) {
                if (knownCiv != nullptr) {
                    resolveAddCivNotification(
                        hooks, *knownCiv,
                        "[" + civName + "] has entered the [" + currentEra.name + "]!",
                        {}, NotificationCategory::General, {civName, NotificationIcon::Science});
                }
            }
        }

        for (const auto& [branchName, branchPtr] : ruleset.policyBranches) {
            (void)branchName;
            if (branchPtr != nullptr && branchPtr->era == currentEra.name &&
                resolveIsCivPolicyAdoptable(hooks, civ, *branchPtr)) {
                if (!isSpectator) {
                    resolveAddCivNotification(
                        hooks, civ,
                        "[" + branchPtr->name + "] policy branch unlocked!",
                        {std::make_shared<PolicyAction>(branchPtr->name)},
                        NotificationCategory::General, {NotificationIcon::Culture});
                }
            }
        }
    }

    std::vector<const Era*> erasPassed;
    for (const auto& [eraName, eraObj] : ruleset.eras) {
        (void)eraName;
        if (eraObj.eraNumber > previousEra.eraNumber && eraObj.eraNumber <= currentEra.eraNumber) {
            erasPassed.push_back(&eraObj);
        }
    }
    std::stable_sort(erasPassed.begin(), erasPassed.end(),
                     [](const Era* lhs, const Era* rhs) {
                         return lhs->eraNumber < rhs->eraNumber;
                     });

    const GameContext civState = resolveCivState(hooks, civ);
    for (const Era* passedEra : erasPassed) {
        const std::string triggerText = "due to entering the [" + passedEra->name + "]";
        for (const Unique& unique : passedEra->uniqueObjects()) {
            if (unique.hasTriggerConditional() || !unique.conditionalsApply(civState)) {
                continue;
            }
            const int multiplier = unique.getUniqueMultiplier(civState);
            for (int i = 0; i < multiplier; ++i) {
                UniqueTriggerActivation::triggerUnique(unique, civ, nullptr, nullptr, std::nullopt,
                                                       std::nullopt, triggerText);
            }
        }

        resolveForEachCivTriggeredUnique(
            hooks, civ, UniqueType::TriggerUponEnteringEra, civState, true,
            [passedEra](const Unique& triggerUnique) {
                return !triggerUnique.params.empty() && triggerUnique.params[0] == passedEra->name;
            },
            [&civ, &triggerText](const Unique& unique) {
                UniqueTriggerActivation::triggerUnique(unique, civ, nullptr, nullptr, std::nullopt,
                                                       std::nullopt, triggerText);
            });
    }

    // The unfiltered version.
    const std::string currentEraTriggerText = "due to entering the [" + currentEra.name + "]";
    resolveForEachCivTriggeredUnique(
        hooks, civ, UniqueType::TriggerUponEnteringEraUnfiltered, civState, false,
        [](const Unique&) { return true; },
        [&civ, &currentEraTriggerText](const Unique& unique) {
            UniqueTriggerActivation::triggerUnique(unique, civ, nullptr, nullptr, std::nullopt,
                                                   std::nullopt, currentEraTriggerText);
        });
}

void TechManager::updateEra() {
    const Ruleset& ruleset = getRuleset();
    if (ruleset.technologies.empty() || researchedTechnologies.empty()) {
        return;
    }

    const TechColumn* maxResearchedCol = nullptr;
    std::unordered_set<const Technology*> researchedPtrs;
    std::unordered_set<std::string> researchedNames;
    researchedPtrs.reserve(researchedTechnologies.size());
    researchedNames.reserve(researchedTechnologies.size());

    for (const Technology* tech : researchedTechnologies) {
        if (tech == nullptr) {
            continue;
        }
        researchedPtrs.insert(tech);
        researchedNames.insert(tech->name);
        if (tech->column == nullptr) {
            throw std::logic_error("Technology.column is not initialized for " + tech->name);
        }
        if (maxResearchedCol == nullptr ||
            tech->column->columnNumber > maxResearchedCol->columnNumber) {
            maxResearchedCol = tech->column;
        }
    }
    if (maxResearchedCol == nullptr) {
        return;
    }

    const Era* maxEraPtr = ruleset.eras.getPtr(maxResearchedCol->era);
    if (maxEraPtr == nullptr) {
        throw std::out_of_range("Era not found in ruleset: " + maxResearchedCol->era);
    }

    const TechColumn* minNonResearchedCol = nullptr;
    for (const auto& [techName, techPtr] : ruleset.technologies) {
        (void)techName;
        if (techPtr == nullptr) {
            continue;
        }
        if (researchedPtrs.find(techPtr.get()) != researchedPtrs.end() ||
            researchedNames.find(techPtr->name) != researchedNames.end()) {
            continue;
        }
        if (techPtr->column == nullptr) {
            throw std::logic_error("Technology.column is not initialized for " + techPtr->name);
        }
        if (minNonResearchedCol == nullptr ||
            techPtr->column->columnNumber < minNonResearchedCol->columnNumber) {
            minNonResearchedCol = techPtr->column;
        }
    }

    if (minNonResearchedCol == nullptr) {
        era = *maxEraPtr;
        return;
    }

    const Era* minEraPtr = ruleset.eras.getPtr(minNonResearchedCol->era);
    if (minEraPtr == nullptr) {
        throw std::out_of_range("Era not found in ruleset: " + minNonResearchedCol->era);
    }

    era = (minEraPtr->eraNumber <= maxEraPtr->eraNumber) ? *maxEraPtr : *minEraPtr;
}

void TechManager::addTechToTransients(const Technology& tech) {
    techUniques.addUniques(tech.uniqueObjects());
}

void TechManager::setTransients(Civilization& civInfoRef) {
    setTransients(&civInfoRef);
}

void TechManager::setTransients(Civilization* civInfoPtr) {
    civInfo = civInfoPtr;
    researchedTechnologies.clear();
    techUniques.clear();
    if (civInfo == nullptr) {
        return;
    }

    const Ruleset& ruleset = getRuleset();
    researchedTechnologies.reserve(techsResearched.size());
    for (const std::string& techName : techsResearched) {
        const auto* entry = ruleset.technologies.getPtr(techName);
        if (entry == nullptr || *entry == nullptr) {
            throw std::out_of_range("Researched technology not found in ruleset: " + techName);
        }
        researchedTechnologies.push_back(entry->get());
    }
    for (const Technology* tech : researchedTechnologies) {
        addTechToTransients(*tech);
    }

    updateEra(); // Before updateTransientBooleans so era-based conditionals can work.
    updateTransientBooleans();
}

void TechManager::updateTransientBooleans() {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);

    unitsCanEmbark = resolveCivHasUnique(hooks, civ, UniqueType::LandUnitEmbarkation);

    const std::vector<const Unique*> enterOceanUniques =
        resolveCivMatchingUniques(hooks, civ, UniqueType::UnitsMayEnterOcean, civState);
    allUnitsCanEnterOcean = std::any_of(
        enterOceanUniques.begin(), enterOceanUniques.end(),
        [](const Unique* u) {
            return u != nullptr && !u->params.empty() && isConstantsAll(u->params[0]);
        });
    embarkedUnitsCanEnterOcean =
        allUnitsCanEnterOcean ||
        std::any_of(enterOceanUniques.begin(), enterOceanUniques.end(), [](const Unique* u) {
            return u != nullptr && !u->params.empty() && u->params[0] == "Embarked";
        });
    specificUnitsCanEnterOcean = std::any_of(
        enterOceanUniques.begin(), enterOceanUniques.end(),
        [](const Unique* u) {
            return u != nullptr && !u->params.empty() && !isConstantsAll(u->params[0]) &&
                   u->params[0] != "Embarked";
        });

    movementSpeedOnRoads =
        resolveCivHasUnique(hooks, civ, UniqueType::RoadMovementSpeed)
            ? RoadStatusUtil::movementImproved(RoadStatus::Road)
            : RoadStatusUtil::movement(RoadStatus::Road);
    roadsConnectAcrossRivers =
        resolveCivHasUnique(hooks, civ, UniqueType::RoadsConnectAcrossRivers);

    const Ruleset& ruleset = getRuleset();
    allTechsAreResearched_ = true;
    for (const auto& [techName, techPtr] : ruleset.technologies) {
        (void)techName;
        if (techPtr != nullptr && !isResearched(techPtr->name) && canBeResearched(techPtr->name)) {
            allTechsAreResearched_ = false;
            break;
        }
    }
}

RoadStatus TechManager::getBestRoadAvailable() const {
    const Civilization& civ = getCivInfo();
    const GameContext civState = resolveCivState(currentHooks(), civ);
    const Ruleset& ruleset = getRuleset();

    const TileImprovement* railroadImprovement = ruleset.railroadImprovement(); // May not exist in mods.
    if (railroadImprovement != nullptr &&
        (!railroadImprovement->techRequired.has_value() ||
         isResearched(*railroadImprovement->techRequired)) &&
        hasNoImprovementBuildingProblems(*railroadImprovement, civState)) {
        return RoadStatus::Railroad;
    }

    const TileImprovement* roadImprovement = ruleset.roadImprovement();
    if (roadImprovement != nullptr &&
        (!roadImprovement->techRequired.has_value() ||
         isResearched(*roadImprovement->techRequired)) &&
        hasNoImprovementBuildingProblems(*roadImprovement, civState)) {
        return RoadStatus::Road;
    }

    return RoadStatus::None;
}

bool TechManager::canResearchTech() const {
    const Ruleset& ruleset = getRuleset();
    for (const auto& [techName, techPtr] : ruleset.technologies) {
        (void)techName;
        if (techPtr != nullptr && canBeResearched(techPtr->name)) {
            return true;
        }
    }
    return false;
}

// ============================================================================
// Equality & JSON serialization
// ============================================================================

bool TechManager::equals(const TechManager& other) const {
    return freeTechs == other.freeTechs &&
           repeatingTechsResearched == other.repeatingTechsResearched &&
           scienceOfLast8Turns == other.scienceOfLast8Turns &&
           scienceFromResearchAgreements == other.scienceFromResearchAgreements &&
           techsResearched == other.techsResearched &&
           techsToResearch == other.techsToResearch &&
           overflowScience_ == other.overflowScience_ &&
           techsInProgress == other.techsInProgress &&
           goldPercentConvertedToScience == other.goldPercentConvertedToScience;
}

nlohmann::json TechManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    if (freeTechs != 0) {
        j["freeTechs"] = freeTechs;
    }
    if (repeatingTechsResearched != 0) {
        j["repeatingTechsResearched"] = repeatingTechsResearched;
    }

    const bool anyScienceHistory = std::any_of(
        scienceOfLast8Turns.begin(), scienceOfLast8Turns.end(), [](int v) { return v != 0; });
    if (anyScienceHistory) {
        nlohmann::json arr = nlohmann::json::array();
        for (int v : scienceOfLast8Turns) {
            arr.push_back(v);
        }
        j["scienceOfLast8Turns"] = std::move(arr);
    }

    if (scienceFromResearchAgreements != 0) {
        j["scienceFromResearchAgreements"] = scienceFromResearchAgreements;
    }
    if (!techsResearched.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& techName : techsResearched) {
            arr.push_back(techName);
        }
        j["techsResearched"] = std::move(arr);
    }
    if (!techsToResearch.empty()) {
        j["techsToResearch"] = techsToResearch;
    }
    if (overflowScience_ != 0) {
        j["overflowScience"] = overflowScience_;
    }
    if (!techsInProgress.empty()) {
        nlohmann::json obj = nlohmann::json::object();
        for (const auto& [techName, progress] : techsInProgress) {
            obj[techName] = progress;
        }
        j["techsInProgress"] = std::move(obj);
    }
    if (goldPercentConvertedToScience != 0.6f) {
        j["goldPercentConvertedToScience"] = goldPercentConvertedToScience;
    }

    return j;
}

void TechManager::loadFromJson(const nlohmann::json& j) {
    era = Era();
    researchedTechnologies.clear();
    techUniques.clear();
    unitsCanEmbark = false;
    embarkedUnitsCanEnterOcean = false;
    allUnitsCanEnterOcean = false;
    specificUnitsCanEnterOcean = false;
    movementSpeedOnRoads = 1.0f;
    roadsConnectAcrossRivers = false;
    allTechsAreResearched_ = false;

    freeTechs = 0;
    repeatingTechsResearched = 0;
    scienceOfLast8Turns.fill(0);
    scienceFromResearchAgreements = 0;
    techsResearched.clear();
    techsToResearch.clear();
    overflowScience_ = 0;
    techsInProgress.clear();
    goldPercentConvertedToScience = 0.6f;

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (const auto it = obj.find("freeTechs"); it != obj.end() && !it->is_null()) {
        freeTechs = parseJsonInt(*it, 0);
    }
    if (const auto it = obj.find("repeatingTechsResearched"); it != obj.end() && !it->is_null()) {
        repeatingTechsResearched = parseJsonInt(*it, 0);
    }
    if (const auto it = obj.find("scienceOfLast8Turns"); it != obj.end() && !it->is_null()) {
        if (const nlohmann::json* arr = extractJsonArray(*it)) {
            const std::size_t count = std::min<std::size_t>(arr->size(), 8);
            for (std::size_t i = 0; i < count; ++i) {
                scienceOfLast8Turns[i] = parseJsonInt((*arr)[i], 0);
            }
        }
    }
    if (const auto it = obj.find("scienceFromResearchAgreements");
        it != obj.end() && !it->is_null()) {
        scienceFromResearchAgreements = parseJsonInt(*it, 0);
    }
    if (const auto it = obj.find("techsResearched"); it != obj.end() && !it->is_null()) {
        if (const nlohmann::json* arr = extractJsonArray(*it)) {
            for (const auto& elem : *arr) {
                const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(elem);
                if (val.is_string()) {
                    techsResearched.insert(val.get<std::string>());
                }
            }
        }
    }
    if (const auto it = obj.find("techsToResearch"); it != obj.end() && !it->is_null()) {
        if (const nlohmann::json* arr = extractJsonArray(*it)) {
            techsToResearch.reserve(arr->size());
            for (const auto& elem : *arr) {
                const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(elem);
                if (val.is_string()) {
                    techsToResearch.push_back(val.get<std::string>());
                }
            }
        }
    }
    if (const auto it = obj.find("overflowScience"); it != obj.end() && !it->is_null()) {
        overflowScience_ = parseJsonInt(*it, 0);
    }
    if (const auto it = obj.find("techsInProgress"); it != obj.end() && !it->is_null()) {
        const nlohmann::json& mapObj = unciv::json::detail::unwrapGdxValue(*it);
        if (mapObj.is_object()) {
            for (auto mit = mapObj.begin(); mit != mapObj.end(); ++mit) {
                techsInProgress.insertOrAssign(mit.key(), parseJsonInt(mit.value(), 0));
            }
        }
    }
    if (const auto it = obj.find("goldPercentConvertedToScience");
        it != obj.end() && !it->is_null()) {
        goldPercentConvertedToScience = parseJsonFloat(*it, 0.6f);
    }
}

TechManager TechManager::fromJson(const nlohmann::json& j) {
    TechManager manager;
    manager.loadFromJson(j);
    return manager;
}

void to_json(nlohmann::json& j, const TechManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, TechManager& manager) {
    manager.loadFromJson(j);
}

// ============================================================================
// Runtime hook management
// ============================================================================

void TechManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(techManagerHooksMutex());
    techManagerHooksSlot() = std::move(hooks);
}

TechManager::RuntimeHooks TechManager::getRuntimeHooks() {
    return currentHooks();
}

void TechManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(techManagerHooksMutex());
    techManagerHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::civilization::managers
