#include "unciv/models/Spy.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models {

namespace {

using logic::map::HexCoord;
using logic::map::TileMap;
using ruleset::Ruleset;
using ruleset::unique::Conditionals;
using ruleset::unique::GameContext;
using ruleset::unique::TriggerHexCoord;
using ruleset::unique::TriggerNotificationAction;
using ruleset::unique::TriggerNotificationCategory;
using ruleset::unique::TriggerNotificationIcon;
using ruleset::unique::Unique;
using ruleset::unique::UniqueTriggerActivation;
using ruleset::unique::UniqueType;

constexpr const char* kConstantsSpyHideout = "Spy Hideout";
constexpr const char* kCivFlagTurnsTillCityStateElection = "TurnsTillCityStateElection";
constexpr const char* kDiplomacyFlagDiscoveredSpies = "DiscoveredSpiesInOurCities";
constexpr const char* kDiplomacyFlagAgreedToNotSendSpies = "AgreedToNotSendSpies";
constexpr const char* kDiplomaticModifierSpiedOnUs = "SpiedOnUs";

std::mutex& spyHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Spy::RuntimeHooks& spyHooksSlot() {
    static Spy::RuntimeHooks hooks;
    return hooks;
}

Spy::RuntimeHooks currentSpyHooks() {
    std::lock_guard<std::mutex> lock(spyHooksMutex());
    return spyHooksSlot();
}

std::size_t spyActionIndex(SpyAction action) {
    const int raw = static_cast<int>(action);
    if (raw < 0 || raw >= static_cast<int>(SPY_ACTION_COUNT)) {
        throw std::invalid_argument("Invalid SpyAction enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<SpyActionMetadata, SPY_ACTION_COUNT>& spyActionTable() {
    static const std::array<SpyActionMetadata, SPY_ACTION_COUNT> kTable = {{
        {SpyAction::None, "None", "None", false, false, false, false},
        {SpyAction::Moving, "Moving", "Moving", true, true, false, true},
        {SpyAction::EstablishNetwork, "EstablishNetwork", "Establishing Network", true, true, false, true},
        {SpyAction::Surveillance, "Surveillance", "Observing City", false, false, true, false},
        {SpyAction::StealingTech, "StealingTech", "Stealing Tech", false, true, true, true},
        {SpyAction::RiggingElections, "RiggingElections", "Rigging Elections", false, true, true, false},
        {SpyAction::Coup, "Coup", "Coup", false, false, true, true},
        {SpyAction::CounterIntelligence, "CounterIntelligence", "Counter-intelligence", false, false, true, false},
        {SpyAction::Dead, "Dead", "Dead", true, true, false, false}
    }};
    return kTable;
}

int parseIntParam(std::string_view s) {
    if (const auto parsed = gdx::str::toIntOrNull(s)) {
        return *parsed;
    }
    throw std::invalid_argument("Invalid integer parameter in spy unique: " + std::string(s));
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

// --- Runtime hook fallback resolvers ---

logic::GameInfo* resolveCivGameInfo(const Spy::RuntimeHooks& hooks,
                                    const logic::civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivGameInfo) {
        return actionHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveGameInfoRuleset(const Spy::RuntimeHooks& hooks,
                                      const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.getGameInfoRuleset) {
        return tileHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getGameInfoRuleset) {
        return unitHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoRuleset) {
        return condHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getGameInfoRuleset) {
        return triggerHooks.getGameInfoRuleset(&gameInfo);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoRuleset) {
        return actionHooks.getGameInfoRuleset(gameInfo);
    }
    return nullptr;
}

int resolveGameInfoTurns(const Spy::RuntimeHooks& hooks, const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoTurns) {
        return hooks.getGameInfoTurns(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoTurns) {
        return condHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoTurns) {
        return actionHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getGameInfoTurns) {
        if (const auto turns = ctxHooks.getGameInfoTurns(&gameInfo)) {
            return *turns;
        }
    }
    return 0;
}

float resolveSpeedScienceCostModifier(const Spy::RuntimeHooks& hooks,
                                      const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoSpeedScienceCostModifier) {
        return hooks.getGameInfoSpeedScienceCostModifier(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.getGameInfoSpeedModifiers) {
        if (const auto mods = condHooks.getGameInfoSpeedModifiers(gameInfo)) {
            return mods->scienceCostModifier;
        }
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoSpeedStatCostModifier) {
        if (const auto mod =
                actionHooks.getGameInfoSpeedStatCostModifier(gameInfo, stats::Stat::Science)) {
            return *mod;
        }
    }
    return 1.0f;
}

std::string resolveCivId(const Spy::RuntimeHooks& hooks,
                         const logic::civilization::Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks(); triggerHooks.getCivId) {
        return triggerHooks.getCivId(&civ);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivId) {
        return actionHooks.getCivId(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivId) {
        if (auto id = ctxHooks.getCivId(&civ)) {
            return *id;
        }
    }
    return {};
}

std::string resolveCivName(const Spy::RuntimeHooks& hooks,
                           const logic::civilization::Civilization& civ) {
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivName) {
        return triggerHooks.getCivName(&civ);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivName) {
        return actionHooks.getCivName(civ);
    }
    return resolveCivId(hooks, civ);
}

GameContext resolveCivState(const Spy::RuntimeHooks& hooks,
                            const logic::civilization::Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivState) {
        return triggerHooks.getCivState(&civ);
    }
    return GameContext(const_cast<logic::civilization::Civilization*>(&civ));
}

bool resolveIsCivMajor(const Spy::RuntimeHooks& hooks,
                       const logic::civilization::Civilization& civ) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks(); tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.isCivMajor) {
        return unitHooks.isCivMajor(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.isCivMajor) {
        return condHooks.isCivMajor(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isMajorCiv) {
        return triggerHooks.isMajorCiv(&civ);
    }
    return false;
}

bool resolveIsCivCityState(const Spy::RuntimeHooks& hooks,
                           const logic::civilization::Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.isCivCityState) {
        return unitHooks.isCivCityState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivCityState) {
        return triggerHooks.isCivCityState(&civ);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.isCivCityState) {
        return actionHooks.isCivCityState(civ);
    }
    return false;
}

bool resolveIsCivAtWarWith(const Spy::RuntimeHooks& hooks,
                           const logic::civilization::Civilization& civ,
                           const logic::civilization::Civilization& other) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, other);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.isCivAtWarWith) {
        return unitHooks.isCivAtWarWith(civ, other);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivAtWarWith) {
        return triggerHooks.isCivAtWarWith(&civ, &other);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.isCivAtWarWith) {
        return actionHooks.isCivAtWarWith(civ, other);
    }
    return false;
}

logic::civilization::Civilization* resolveCivAllyCiv(
    const Spy::RuntimeHooks& hooks, const logic::civilization::Civilization& civ) {
    if (hooks.getCivAllyCiv) {
        return hooks.getCivAllyCiv(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getCivAllyCiv) {
        return const_cast<logic::civilization::Civilization*>(unitHooks.getCivAllyCiv(civ));
    }
    return nullptr;
}

std::vector<logic::civilization::Civilization*> resolveCivKnownCivs(
    const Spy::RuntimeHooks& hooks, const logic::civilization::Civilization& civ) {
    if (hooks.getCivKnownCivs) {
        return hooks.getCivKnownCivs(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivKnownCivs) {
        return triggerHooks.getCivKnownCivs(&civ);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCivKnownCivs) {
        return actionHooks.getCivKnownCivs(civ);
    }
    return {};
}

std::vector<logic::civilization::Civilization*> resolveCivKnownCivsWithSpectators(
    const Spy::RuntimeHooks& hooks, const logic::civilization::Civilization& civ) {
    if (hooks.getCivKnownCivsWithSpectators) {
        return hooks.getCivKnownCivsWithSpectators(civ);
    }
    return resolveCivKnownCivs(hooks, civ);
}

logic::civilization::Civilization* resolveCityCiv(const Spy::RuntimeHooks& hooks,
                                                  const logic::city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks(); tileHooks.getCityCiv) {
        return tileHooks.getCityCiv(city);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getCityCiv) {
        return unitHooks.getCityCiv(city);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCityCiv) {
        return triggerHooks.getCityCiv(&city);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityCiv) {
        return actionHooks.getCityCiv(city);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    return nullptr;
}

std::string resolveCityName(const Spy::RuntimeHooks& hooks, const logic::city::City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks(); tileHooks.getCityName) {
        return tileHooks.getCityName(city);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCityName) {
        return triggerHooks.getCityName(&city);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityName) {
        return actionHooks.getCityName(city);
    }
    return {};
}

HexCoord resolveCityLocation(const Spy::RuntimeHooks& hooks, const logic::city::City& city) {
    if (hooks.getCityLocation) {
        return hooks.getCityLocation(city);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.getCityLocation) {
        return tileHooks.getCityLocation(city);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityLocation) {
        return actionHooks.getCityLocation(city);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCityLocation) {
        const TriggerHexCoord c = triggerHooks.getCityLocation(&city);
        return HexCoord(c.x, c.y);
    }
    return HexCoord::Zero;
}

logic::map::tile::Tile* resolveCityCenterTile(const Spy::RuntimeHooks& hooks,
                                              const logic::city::City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.getCityCenterTile) {
        return tileHooks.getCityCenterTile(city);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getCityCenterTile) {
        return unitHooks.getCityCenterTile(city);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCityCenterTile) {
        return triggerHooks.getCityCenterTile(&city);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getCityCenterTile) {
        return actionHooks.getCityCenterTile(city);
    }
    return nullptr;
}

GameContext resolveCityState(const Spy::RuntimeHooks& hooks, const logic::city::City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getCityState) {
        return unitHooks.getCityState(city);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCityState) {
        return triggerHooks.getCityState(&city);
    }
    return GameContext(const_cast<logic::city::City*>(&city));
}

bool resolveCityMatchesFilter(const Spy::RuntimeHooks& hooks,
                              const logic::city::City& city,
                              std::string_view filter,
                              const logic::civilization::Civilization* viewingCiv) {
    if (hooks.cityMatchesFilter) {
        return hooks.cityMatchesFilter(city, filter, viewingCiv);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.cityMatchesFilter) {
        return condHooks.cityMatchesFilter(city, filter, viewingCiv);
    }
    return false;
}

bool resolveCityMatchesInFilter(const Spy::RuntimeHooks& hooks,
                                const logic::city::City& city,
                                std::string_view filter,
                                const logic::civilization::Civilization* viewingCiv) {
    if (hooks.cityMatchesInFilter) {
        return hooks.cityMatchesInFilter(city, filter, viewingCiv);
    }
    if (viewingCiv == nullptr) {
        if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
            tileHooks.cityMatchesInFilter) {
            return tileHooks.cityMatchesInFilter(city, filter);
        }
        if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
            triggerHooks.cityMatchesInFilter) {
            return triggerHooks.cityMatchesInFilter(&city, std::string(filter));
        }
    }
    return false;
}

void resolveForEachCivMatchingUnique(const Spy::RuntimeHooks& hooks,
                                     const logic::civilization::Civilization& civ,
                                     UniqueType uniqueType,
                                     const GameContext& state,
                                     const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (hooks.getCivMatchingUniques) {
        for (const Unique* u : hooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.forEachCivMatchingUnique) {
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto bHooks = ruleset::Building::getRuntimeHooks(); bHooks.getCivMatchingUniques) {
        for (const Unique* u : bHooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

std::vector<const Unique*> resolveGetCivMatchingUniques(
    const Spy::RuntimeHooks& hooks,
    const logic::civilization::Civilization& civ,
    UniqueType uniqueType,
    const GameContext& state) {
    if (hooks.getCivMatchingUniques) {
        return hooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    if (const auto bHooks = ruleset::Building::getRuntimeHooks(); bHooks.getCivMatchingUniques) {
        return bHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    std::vector<const Unique*> collected;
    resolveForEachCivMatchingUnique(hooks, civ, uniqueType, state, [&](const Unique& u) {
        collected.push_back(&u);
    });
    return collected;
}

void resolveForEachCityMatchingUnique(const Spy::RuntimeHooks& hooks,
                                      const logic::city::City& city,
                                      UniqueType uniqueType,
                                      const GameContext& state,
                                      bool includeCivUniques,
                                      const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCityMatchingUnique) {
        hooks.forEachCityMatchingUnique(city, uniqueType, state, includeCivUniques, op);
        return;
    }
    if (hooks.getCityMatchingUniques) {
        for (const Unique* u :
             hooks.getCityMatchingUniques(city, uniqueType, state, includeCivUniques)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.forEachCityMatchingUnique) {
        tileHooks.forEachCityMatchingUnique(city, uniqueType, state, op);
        return;
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.forEachCityMatchingUnique) {
        unitHooks.forEachCityMatchingUnique(city, uniqueType, state, op);
    }
}

std::vector<const Unique*> resolveGetCityMatchingUniques(
    const Spy::RuntimeHooks& hooks,
    const logic::city::City& city,
    UniqueType uniqueType,
    const GameContext& state,
    bool includeCivUniques) {
    if (hooks.getCityMatchingUniques) {
        return hooks.getCityMatchingUniques(city, uniqueType, state, includeCivUniques);
    }
    std::vector<const Unique*> collected;
    resolveForEachCityMatchingUnique(
        hooks, city, uniqueType, state, includeCivUniques, [&](const Unique& u) {
            collected.push_back(&u);
        });
    return collected;
}

Spy* resolveCivSpyAssignedToCity(const Spy::RuntimeHooks& hooks,
                                 logic::civilization::Civilization& civ,
                                 const logic::city::City& city) {
    if (hooks.getCivEspionageManager && hooks.getEspionageSpyAssignedToCity) {
        if (auto* mgr = hooks.getCivEspionageManager(civ)) {
            return hooks.getEspionageSpyAssignedToCity(*mgr, city);
        }
    }
    if (hooks.getCivSpyAssignedToCity) {
        return hooks.getCivSpyAssignedToCity(civ, city);
    }
    return nullptr;
}

void resolveAddLocationNotification(const Spy::RuntimeHooks& hooks,
                                    logic::civilization::Civilization& civ,
                                    const std::string& text,
                                    const HexCoord& location,
                                    TriggerNotificationCategory category,
                                    const std::vector<std::string>& icons) {
    if (hooks.addCivLocationNotification) {
        hooks.addCivLocationNotification(civ, text, location, category, icons);
        return;
    }
    const std::vector<TriggerNotificationAction> actions = {
        TriggerNotificationAction::makeLocation(TriggerHexCoord(location.x, location.y))
    };
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addNotification) {
        triggerHooks.addNotification(&civ, text, actions, category, icons);
        return;
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.addCivNotification) {
        actionHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.addCivNotification) {
        unitHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.addCivNotification) {
        tileHooks.addCivNotification(civ, text, {location}, category, icons);
    }
}

void resolveAddDiplomacyModifier(const Spy::RuntimeHooks& hooks,
                                 logic::civilization::Civilization& ownerCiv,
                                 const logic::civilization::Civilization& otherCiv,
                                 const std::string& modifierName,
                                 float amount) {
    if (hooks.addDiplomacyModifier) {
        hooks.addDiplomacyModifier(ownerCiv, otherCiv, modifierName, amount);
        return;
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.addDiplomacyModifier) {
        actionHooks.addDiplomacyModifier(ownerCiv, otherCiv, modifierName, amount);
    }
}

void resolveAddDiplomacyModifierOrMeet(const Spy::RuntimeHooks& hooks,
                                       logic::civilization::Civilization& ownerCiv,
                                       logic::civilization::Civilization& otherCiv,
                                       const std::string& modifierName,
                                       float amount) {
    if (hooks.addDiplomacyModifierOrMeet) {
        hooks.addDiplomacyModifierOrMeet(ownerCiv, otherCiv, modifierName, amount);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addDiplomaticModifierOrMeet) {
        triggerHooks.addDiplomaticModifierOrMeet(&ownerCiv, &otherCiv, modifierName, amount);
        return;
    }
    resolveAddDiplomacyModifier(hooks, ownerCiv, otherCiv, modifierName, amount);
}

void resolveDiplomacySetFlag(const Spy::RuntimeHooks& hooks,
                             logic::civilization::Civilization& ownerCiv,
                             const logic::civilization::Civilization& otherCiv,
                             const std::string& flagName,
                             int turns,
                             bool adjustWithGameSpeed) {
    if (hooks.diplomacySetFlag) {
        hooks.diplomacySetFlag(ownerCiv, otherCiv, flagName, turns, adjustWithGameSpeed);
        return;
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.diplomacySetFlag) {
        actionHooks.diplomacySetFlag(ownerCiv, otherCiv, flagName, turns, adjustWithGameSpeed);
    }
}

} // namespace

// ============================================================================
// SpyAction utilities
// ============================================================================

const std::array<SpyAction, SPY_ACTION_COUNT>& SpyActionUtil::entries() {
    static const std::array<SpyAction, SPY_ACTION_COUNT> kEntries = {
        SpyAction::None,
        SpyAction::Moving,
        SpyAction::EstablishNetwork,
        SpyAction::Surveillance,
        SpyAction::StealingTech,
        SpyAction::RiggingElections,
        SpyAction::Coup,
        SpyAction::CounterIntelligence,
        SpyAction::Dead
    };
    return kEntries;
}

const std::array<SpyAction, SPY_ACTION_COUNT>& SpyActionUtil::values() {
    return entries();
}

const SpyActionMetadata& SpyActionUtil::metadata(SpyAction action) {
    return spyActionTable()[spyActionIndex(action)];
}

const std::string& SpyActionUtil::name(SpyAction action) {
    return metadata(action).name;
}

const std::string& SpyActionUtil::displayString(SpyAction action) {
    return metadata(action).displayString;
}

bool SpyActionUtil::hasCountdownTurns(SpyAction action) {
    return metadata(action).hasCountdownTurns;
}

bool SpyActionUtil::showTurns(SpyAction action) {
    return metadata(action).showTurns;
}

bool SpyActionUtil::isSetUp(SpyAction action) {
    return metadata(action).isSetUp;
}

bool SpyActionUtil::isDoingWork(SpyAction action, const Spy& spy) {
    if (action == SpyAction::RiggingElections) {
        const Spy::RuntimeHooks hooks = currentSpyHooks();
        const logic::city::City& currentCity = spy.getCity();
        const logic::civilization::Civilization* cityCiv = resolveCityCiv(hooks, currentCity);
        if (cityCiv == nullptr) {
            return true;
        }
        return !resolveIsCivAtWarWith(hooks, spy.civInfo(), *cityCiv);
    }
    if (action == SpyAction::CounterIntelligence) {
        return spy.turnsRemainingForAction() > 0;
    }
    return metadata(action).defaultIsDoingWork;
}

int SpyActionUtil::ordinal(SpyAction action) {
    return static_cast<int>(spyActionIndex(action));
}

SpyAction SpyActionUtil::valueOf(std::string_view enumName) {
    if (const auto parsed = safeValueOf(enumName)) {
        return *parsed;
    }
    throw std::invalid_argument("Unknown SpyAction: " + std::string(enumName));
}

std::optional<SpyAction> SpyActionUtil::safeValueOf(std::string_view enumName) {
    static const std::unordered_map<std::string, SpyAction> kByName = []() {
        std::unordered_map<std::string, SpyAction> map;
        map.reserve(SPY_ACTION_COUNT);
        for (const auto& meta : spyActionTable()) {
            map.emplace(meta.name, meta.action);
        }
        return map;
    }();
    const auto it = kByName.find(std::string(enumName));
    if (it == kByName.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<SpyAction> SpyActionUtil::fromDisplayString(std::string_view displayStr) {
    for (const auto& meta : spyActionTable()) {
        if (gdx::str::equalsIgnoreCase(meta.displayString, displayStr)) {
            return meta.action;
        }
    }
    return std::nullopt;
}

bool SpyActionUtil::isValid(std::string_view enumName) {
    return safeValueOf(enumName).has_value();
}

const gdx::OrderedSet<std::string>& SpyActionUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = []() {
        gdx::OrderedSet<std::string> set;
        for (const auto& meta : spyActionTable()) {
            set.insert(meta.name);
        }
        return set;
    }();
    return kNames;
}

nlohmann::json SpyActionUtil::toJson(SpyAction action) {
    return name(action);
}

SpyAction SpyActionUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (unwrapped.is_string()) {
        return valueOf(unwrapped.get_ref<const std::string&>());
    }
    throw std::invalid_argument("Invalid SpyAction JSON value");
}

const SpyActionMetadata& spyActionMetadata(SpyAction action) {
    return SpyActionUtil::metadata(action);
}

const std::string& spyActionName(SpyAction action) {
    return SpyActionUtil::name(action);
}

const std::string& spyActionDisplayString(SpyAction action) {
    return SpyActionUtil::displayString(action);
}

bool spyActionHasCountdownTurns(SpyAction action) {
    return SpyActionUtil::hasCountdownTurns(action);
}

bool spyActionShowTurns(SpyAction action) {
    return SpyActionUtil::showTurns(action);
}

bool spyActionIsSetUp(SpyAction action) {
    return SpyActionUtil::isSetUp(action);
}

bool spyActionIsDoingWork(SpyAction action, const Spy& spy) {
    return SpyActionUtil::isDoingWork(action, spy);
}

SpyAction spyActionValueOf(std::string_view enumName) {
    return SpyActionUtil::valueOf(enumName);
}

std::optional<SpyAction> spyActionSafeValueOf(std::string_view enumName) {
    return SpyActionUtil::safeValueOf(enumName);
}

std::ostream& operator<<(std::ostream& os, SpyAction action) {
    return os << spyActionName(action);
}

void to_json(nlohmann::json& j, SpyAction action) {
    j = SpyActionUtil::toJson(action);
}

void from_json(const nlohmann::json& j, SpyAction& action) {
    action = SpyActionUtil::fromJson(j);
}

// ============================================================================
// Spy lifecycle & accessors
// ============================================================================

Spy::Spy(std::string nameValue, int rankValue)
    : name_(std::move(nameValue)), rank_(rankValue) {}

logic::civilization::Civilization& Spy::civInfo() const {
    if (civInfo_ == nullptr) {
        throw std::logic_error("Spy::civInfo: civInfo is not initialized (call setTransients)");
    }
    return *civInfo_;
}

logic::GameInfo& Spy::requireGameInfo() const {
    logic::GameInfo* gi = resolveCivGameInfo(currentSpyHooks(), civInfo());
    if (gi == nullptr) {
        throw std::logic_error("Spy: GameInfo could not be resolved from civInfo");
    }
    return *gi;
}

const Ruleset& Spy::requireRuleset() const {
    const Ruleset* rs = resolveGameInfoRuleset(currentSpyHooks(), requireGameInfo());
    if (rs == nullptr) {
        throw std::logic_error("Spy: Ruleset could not be resolved from GameInfo");
    }
    return *rs;
}

Spy Spy::clone() const {
    Spy toReturn(name_, rank_);
    toReturn.location_ = location_;
    toReturn.action_ = action_;
    toReturn.turnsRemainingForAction_ = turnsRemainingForAction_;
    toReturn.progressTowardsStealingTech_ = progressTowardsStealingTech_;
    return toReturn;
}

void Spy::setTransients(logic::civilization::Civilization& civInfoRef) {
    setTransients(&civInfoRef);
}

void Spy::setTransients(logic::civilization::Civilization* civInfoPtr) {
    civInfo_ = civInfoPtr;
    city_ = nullptr;
    const RuntimeHooks hooks = currentSpyHooks();
    if (civInfoPtr != nullptr && hooks.getCivEspionageManager) {
        espionageManager_ = hooks.getCivEspionageManager(*civInfoPtr);
    } else {
        espionageManager_ = nullptr;
    }
}

void Spy::setAction(SpyAction newAction, int turns) {
    // hasCountdownTurns==false with turns > 0 is allowed (CounterIntelligence);
    // hasCountdownTurns==true with turns == 0 is not.
    assert(!spyActionHasCountdownTurns(newAction) || turns > 0);
    action_ = newAction;
    turnsRemainingForAction_ = turns;
}

// ============================================================================
// Turn processing & tech stealing
// ============================================================================

void Spy::endTurn() {
    if (spyActionHasCountdownTurns(action_) && --turnsRemainingForAction_ > 0) {
        return;
    }
    const RuntimeHooks hooks = currentSpyHooks();
    switch (action_) {
        case SpyAction::None:
            return;

        case SpyAction::Moving: {
            const logic::city::City& currentCity = getCity();
            if (resolveCityCiv(hooks, currentCity) == civInfo_) {
                // Your own cities are certainly familiar surroundings, so skip establishing a network.
                setAction(SpyAction::CounterIntelligence, 10);
            } else {
                // Should depend on cultural familiarity level if that is ever implemented inter-civ.
                setAction(SpyAction::EstablishNetwork, 3);
            }
            break;
        }

        case SpyAction::EstablishNetwork: {
            const logic::city::City& currentCity = getCity();
            const logic::civilization::Civilization* cityCiv = resolveCityCiv(hooks, currentCity);
            if (cityCiv != nullptr && resolveIsCivCityState(hooks, *cityCiv)) {
                const int electionTurns =
                    hooks.getCivFlagCountdown
                        ? hooks.getCivFlagCountdown(*cityCiv, kCivFlagTurnsTillCityStateElection)
                              .value_or(1)
                        : 1;
                setAction(SpyAction::RiggingElections, electionTurns - 1);
            } else if (cityCiv == civInfo_) {
                setAction(SpyAction::CounterIntelligence, 10);
            } else {
                startStealingTech();
            }
            break;
        }

        case SpyAction::Surveillance: {
            const logic::city::City& currentCity = getCity();
            const logic::civilization::Civilization* cityCiv = resolveCityCiv(hooks, currentCity);
            if (cityCiv == nullptr || !resolveIsCivMajor(hooks, *cityCiv)) {
                return;
            }
            if (canStealTech() != CanStealTech::Yes) {
                return;
            }
            setAction(SpyAction::StealingTech); // There are new techs to steal!
            break;
        }

        case SpyAction::StealingTech: {
            const CanStealTech canStealTechResult = canStealTech();
            if (canStealTechResult != CanStealTech::Yes) {
                setAction(SpyAction::Surveillance);
                if (canStealTechResult == CanStealTech::NoTechsToSteal) {
                    const logic::city::City& currentCity = getCity();
                    const logic::civilization::Civilization* cityCiv =
                        resolveCityCiv(hooks, currentCity);
                    const std::string cityCivStr =
                        cityCiv != nullptr ? resolveCivId(hooks, *cityCiv) : std::string();
                    addNotification("Your spy [" + name_ +
                                    "] cannot steal any more techs from [" + cityCivStr +
                                    "] as we've already researched all the technology they know!");
                }
                return;
            }

            turnsRemainingForAction_ = incrementTechStealingProgress();
            if (turnsRemainingForAction_ == 0) {
                stealTech();
            }
            break;
        }

        case SpyAction::RiggingElections: {
            // Handled in CityStateFunctions.nextTurnElections().
            // Spies may update before the flag is created in the city-state.
            const logic::city::City& currentCity = getCity();
            const logic::civilization::Civilization* cityCiv = resolveCityCiv(hooks, currentCity);
            const int electionTurns =
                (cityCiv != nullptr && hooks.getCivFlagCountdown)
                    ? hooks.getCivFlagCountdown(*cityCiv, kCivFlagTurnsTillCityStateElection)
                          .value_or(0)
                    : 0;
            turnsRemainingForAction_ = electionTurns - 1;
            break;
        }

        case SpyAction::Coup: {
            initiateCoup();
            break;
        }

        case SpyAction::Dead: {
            const std::string oldSpyName = name_;
            if (espionageManager_ != nullptr && hooks.getEspionageSpyName) {
                name_ = hooks.getEspionageSpyName(*espionageManager_);
            }
            setAction(SpyAction::None);
            rank_ = (espionageManager_ != nullptr && hooks.getEspionageStartingSpyRank)
                        ? hooks.getEspionageStartingSpyRank(*espionageManager_)
                        : 1;
            addNotification("We have recruited a new spy name [" + name_ + "] after [" +
                            oldSpyName + "] was killed.");
            break;
        }

        case SpyAction::CounterIntelligence: {
            // Counter-intelligence spies track how long they have been stationed for AI heuristics;
            // once turnsRemainingForAction <= 0 they are no longer considered to be doing work.
            --turnsRemainingForAction_;
            return;
        }
    }
}

void Spy::startStealingTech() {
    progressTowardsStealingTech_ = 0;
    setAction(SpyAction::StealingTech);
}

Spy::CanStealTech Spy::canStealTech() const {
    const RuntimeHooks hooks = currentSpyHooks();
    const logic::city::City& currentCity = getCity();
    const logic::civilization::Civilization* cityCiv = resolveCityCiv(hooks, currentCity);
    if (cityCiv == nullptr || espionageManager_ == nullptr || !hooks.getEspionageTechsToSteal) {
        return CanStealTech::NoTechsToSteal;
    }

    const std::vector<std::string> stealableTechs =
        hooks.getEspionageTechsToSteal(*espionageManager_, *cityCiv);
    if (stealableTechs.empty()) {
        return CanStealTech::NoTechsToSteal;
    }

    const float cityScience = hooks.getCityScience ? hooks.getCityScience(currentCity) : 0.0f;
    if (cityScience <= 0.0f) {
        return CanStealTech::NoScienceInCity;
    }

    return CanStealTech::Yes;
}

int Spy::incrementTechStealingProgress() {
    assert(canStealTech() == CanStealTech::Yes);

    const RuntimeHooks hooks = currentSpyHooks();
    const logic::city::City& currentCity = getCity();
    const logic::civilization::Civilization* cityCiv = resolveCityCiv(hooks, currentCity);
    const logic::GameInfo& gameInfoRef = requireGameInfo();
    const Ruleset& ruleset = requireRuleset();

    float progressThisTurn = hooks.getCityScience ? hooks.getCityScience(currentCity) : 0.0f;
    // 25% spy bonus for each level (default spyRankStealPercentBonus == 25)
    const int rankTechStealModifier =
        rank_ * ruleset.modOptions.constants.spyRankStealPercentBonus;
    progressThisTurn *= (static_cast<float>(rankTechStealModifier) + 75.0f) / 100.0f;
    progressThisTurn *= static_cast<float>(getEfficiencyModifier());
    progressTowardsStealingTech_ += static_cast<int>(progressThisTurn);

    std::vector<std::string> stealableTechs;
    if (cityCiv != nullptr && espionageManager_ != nullptr && hooks.getEspionageTechsToSteal) {
        stealableTechs = hooks.getEspionageTechsToSteal(*espionageManager_, *cityCiv);
    }

    int maxTechCost = 0;
    bool foundTech = false;
    for (const std::string& techName : stealableTechs) {
        const auto* techPtr = ruleset.technologies.getPtr(techName);
        if (techPtr == nullptr || *techPtr == nullptr) {
            throw std::logic_error("Spy::incrementTechStealingProgress: unknown technology '" +
                                   techName + "'");
        }
        const int cost = (*techPtr)->cost;
        if (!foundTech || cost > maxTechCost) {
            maxTechCost = cost;
            foundTech = true;
        }
    }
    if (!foundTech) {
        throw std::logic_error("Spy::incrementTechStealingProgress: no stealable technologies");
    }

    float techStealCost = static_cast<float>(maxTechCost);
    const float techStealCostModifier =
        ruleset.modOptions.constants.spyTechStealCostModifier; // 1.25f in Civ5 GlobalDefines.XML
    const float techSpeedModifier = resolveSpeedScienceCostModifier(hooks, gameInfoRef);
    techStealCost *= techStealCostModifier * techSpeedModifier;

    const float remainingCost = techStealCost - static_cast<float>(progressTowardsStealingTech_);
    if (remainingCost <= 0.0f) {
        return 0;
    }
    if (progressThisTurn <= 0.0f) {
        return std::numeric_limits<int>::max();
    }
    return static_cast<int>(std::ceil(remainingCost / progressThisTurn));
}

void Spy::stealTech() {
    const RuntimeHooks hooks = currentSpyHooks();
    const logic::city::City& currentCity = getCity();
    logic::civilization::Civilization* otherCiv = resolveCityCiv(hooks, currentCity);
    if (otherCiv == nullptr) {
        throw std::logic_error("Spy::stealTech: city owning civilization is null");
    }
    const std::int32_t seed = randomSeed();

    std::optional<std::string> stolenTech;
    if (espionageManager_ != nullptr && hooks.getEspionageTechsToSteal) {
        const std::vector<std::string> techs =
            hooks.getEspionageTechsToSteal(*espionageManager_, *otherCiv);
        if (!techs.empty()) {
            gdx::Random techRng(static_cast<std::int64_t>(seed));
            stolenTech = techRng.random(techs);
        }
    }

    Spy* defendingSpy = resolveCivSpyAssignedToCity(hooks, *otherCiv, currentCity);
    int catchPercent = 0;
    const GameContext cityState = resolveCityState(hooks, currentCity);
    resolveForEachCityMatchingUnique(
        hooks,
        currentCity,
        UniqueType::CounterIntelligenceEffectiveness,
        cityState,
        /*includeCivUniques=*/true,
        [&](const Unique& unique) {
            if (unique.params.size() >= 2 &&
                resolveCityMatchesInFilter(hooks, currentCity, unique.params[1], nullptr)) {
                catchPercent += parseIntParam(unique.params[0]);
            }
        });

    const GameContext ourState = resolveCivState(hooks, civInfo());
    resolveForEachCivMatchingUnique(
        hooks,
        civInfo(),
        UniqueType::EnemyCounterEffectiveness,
        ourState,
        [&](const Unique& unique) {
            if (unique.params.size() >= 2 &&
                resolveCityMatchesInFilter(hooks, currentCity, unique.params[1], civInfo_)) {
                catchPercent += parseIntParam(unique.params[0]);
            }
        });

    const int rankBonus = requireRuleset().modOptions.constants.spyRankSkillPercentBonus;
    gdx::Random rollRng(static_cast<std::int64_t>(seed));
    int roll = rollRng.nextInt(300);
    if (defendingSpy != nullptr) {
        roll += (defendingSpy->getEffectiveRank() - 1) * rankBonus;
    }
    roll = roll * (100 + catchPercent) / 100;

    const bool killed = defendingSpy != nullptr && roll >= 200;
    const bool identified = defendingSpy != nullptr ? (roll >= 100) : (roll >= 200);
    const bool detected = defendingSpy != nullptr || roll >= 100;

    const std::string ourCivName = resolveCivName(hooks, civInfo());
    const std::string cityName = resolveCityName(hooks, currentCity);
    const HexCoord cityLoc = resolveCityLocation(hooks, currentCity);

    std::optional<std::string> detectionString;
    if (killed) {
        detectionString = "A spy from [" + ourCivName + "] was found and killed by [" +
                          defendingSpy->name() + "] trying to steal Technology in [" + cityName +
                          "]!";
    } else if (!stolenTech.has_value()) {
        detectionString = std::nullopt; // Nothing to steal
    } else if (!detected) {
        detectionString = std::nullopt;
    } else if (!identified) {
        detectionString = "An unidentified spy stole the Technology [" + *stolenTech +
                          "] from [" + cityName + "]!";
    } else {
        detectionString = "A spy from [" + ourCivName + "] stole the Technology [" + *stolenTech +
                          "] from [" + cityName + "]!";
    }

    if (detectionString.has_value()) {
        // Not using Spy::addNotification; victim's notification should not open espionage screen.
        resolveAddLocationNotification(
            hooks,
            *otherCiv,
            *detectionString,
            cityLoc,
            TriggerNotificationCategory::Espionage,
            {std::string(TriggerNotificationIcon::Spy)});
    }

    if (!killed && stolenTech.has_value()) {
        if (hooks.addCivTechnology) {
            hooks.addCivTechnology(civInfo(), *stolenTech);
        }
        addNotification("Your spy [" + name_ + "] stole the Technology [" + *stolenTech +
                        "] from [" + cityName + "]!");
        levelUpSpy();
    }

    if (killed) {
        addNotification("Your spy [" + name_ + "] was killed trying to steal Technology in [" +
                        cityName + "]!");
        defendingSpy->levelUpSpy();
        killSpy();
    } else {
        startStealingTech(); // reset progress
    }

    // Identified or killed: the victim knows who spied on them.
    if (identified) {
        demandToNotBeSpiedOn(*otherCiv);
    }
}

void Spy::demandToNotBeSpiedOn(logic::civilization::Civilization& otherCiv) {
    const RuntimeHooks hooks = currentSpyHooks();
    resolveAddDiplomacyModifier(hooks, otherCiv, civInfo(), kDiplomaticModifierSpiedOnUs, -15.0f);
    resolveDiplomacySetFlag(
        hooks, otherCiv, civInfo(), kDiplomacyFlagDiscoveredSpies, 30, /*adjustWithGameSpeed=*/true);
}

// ============================================================================
// City-state coups
// ============================================================================

void Spy::applyCoupSuccessInfluence(logic::civilization::Civilization& cityState,
                                    logic::civilization::Civilization& plotter) {
    const RuntimeHooks hooks = currentSpyHooks();
    logic::civilization::Civilization* allyCiv = resolveCivAllyCiv(hooks, cityState);

    const float ourInfluence =
        hooks.getDiplomacyInfluence ? hooks.getDiplomacyInfluence(cityState, plotter) : 0.0f;
    const float previousInfluence =
        (allyCiv != nullptr && hooks.getDiplomacyInfluence)
            ? hooks.getDiplomacyInfluence(cityState, *allyCiv)
            : 80.0f;

    if (hooks.setDiplomacyInfluence) {
        hooks.setDiplomacyInfluence(cityState, plotter, previousInfluence);
    }
    if (allyCiv != nullptr) {
        if (hooks.setDiplomacyInfluenceOrMeet) {
            hooks.setDiplomacyInfluenceOrMeet(cityState, *allyCiv, ourInfluence);
        } else if (hooks.setDiplomacyInfluence) {
            hooks.setDiplomacyInfluence(cityState, *allyCiv, ourInfluence);
        }
    }

    const std::vector<logic::civilization::Civilization*> knownCivs =
        resolveCivKnownCivs(hooks, cityState);
    for (logic::civilization::Civilization* civ : knownCivs) {
        if (civ == nullptr || civ == &plotter || !resolveIsCivMajor(hooks, *civ)) {
            continue;
        }
        if (hooks.reduceDiplomacyInfluence) {
            hooks.reduceDiplomacyInfluence(cityState, *civ, COUP_OTHERS_INFLUENCE_DROP);
        }
    }

    if (hooks.updateAllyCivForCityState) {
        hooks.updateAllyCivForCityState(cityState);
    }
}

bool Spy::canDoCoup() const {
    const logic::city::City* currentCity = getCityOrNull();
    if (currentCity == nullptr) {
        return false;
    }
    const RuntimeHooks hooks = currentSpyHooks();
    const logic::civilization::Civilization* cityCiv = resolveCityCiv(hooks, *currentCity);
    if (cityCiv == nullptr || !resolveIsCivCityState(hooks, *cityCiv) || !isSetUp()) {
        return false;
    }
    const logic::civilization::Civilization* allyCiv = resolveCivAllyCiv(hooks, *cityCiv);
    return allyCiv != nullptr && allyCiv != civInfo_;
}

void Spy::initiateCoup() {
    if (!canDoCoup()) {
        // Maybe we are the new ally of the city-state; we know we are still in the city.
        setAction(SpyAction::RiggingElections, 10);
        return;
    }

    const RuntimeHooks hooks = currentSpyHooks();
    const logic::city::City& currentCity = getCity();
    logic::civilization::Civilization* cityState = resolveCityCiv(hooks, currentCity);
    if (cityState == nullptr) {
        setAction(SpyAction::RiggingElections, 10);
        return;
    }
    logic::civilization::Civilization* allyCiv = resolveCivAllyCiv(hooks, *cityState);
    const HexCoord cityLoc = resolveCityLocation(hooks, currentCity);
    const std::string cityStateName = resolveCivName(hooks, *cityState);
    const std::string ourCivName = resolveCivName(hooks, civInfo());

    const float successChance = getCoupChanceOfSuccess(/*includeUnknownFactors=*/true);
    gdx::Random rng(static_cast<std::int64_t>(randomSeed()));
    const float randomValue = rng.nextFloat();

    if (randomValue <= successChance) {
        // Success
        applyCoupSuccessInfluence(*cityState, civInfo());

        resolveAddLocationNotification(
            hooks,
            civInfo(),
            "Your spy [" + name_ + "] successfully staged a coup in [" + cityStateName + "]!",
            cityLoc,
            TriggerNotificationCategory::Espionage,
            {std::string(TriggerNotificationIcon::Spy), cityStateName});

        if (allyCiv != nullptr) {
            resolveAddLocationNotification(
                hooks,
                *allyCiv,
                "A spy from [" + ourCivName +
                    "] successfully staged a coup in our former ally [" + cityStateName + "]!",
                cityLoc,
                TriggerNotificationCategory::Espionage,
                {ourCivName, std::string(TriggerNotificationIcon::Spy), cityStateName});
            resolveAddDiplomacyModifierOrMeet(
                hooks, *allyCiv, civInfo(), kDiplomaticModifierSpiedOnUs, -15.0f);
        }

        for (logic::civilization::Civilization* civ :
             resolveCivKnownCivsWithSpectators(hooks, *cityState)) {
            if (civ == nullptr || civ == allyCiv || civ == civInfo_) {
                continue;
            }
            resolveAddLocationNotification(
                hooks,
                *civ,
                "A spy from [" + ourCivName + "] successfully staged a coup in [" + cityStateName +
                    "]!",
                cityLoc,
                TriggerNotificationCategory::Espionage,
                {ourCivName, std::string(TriggerNotificationIcon::Spy), cityStateName});
        }
        setAction(SpyAction::RiggingElections, 10);
    } else {
        // Failure
        Spy* defendingSpy = allyCiv != nullptr
                                ? resolveCivSpyAssignedToCity(hooks, *allyCiv, currentCity)
                                : nullptr;
        if (hooks.setDiplomacyInfluence) {
            hooks.setDiplomacyInfluence(*cityState, civInfo(), COUP_FAILURE_INFLUENCE);
        }
        if (allyCiv != nullptr) {
            resolveAddLocationNotification(
                hooks,
                *allyCiv,
                "A spy from [" + ourCivName + "] failed to stage a coup in our ally [" +
                    cityStateName + "] and was killed!",
                cityLoc,
                TriggerNotificationCategory::Espionage,
                {ourCivName, std::string(TriggerNotificationIcon::Spy), cityStateName});
            resolveAddDiplomacyModifierOrMeet(
                hooks, *allyCiv, civInfo(), kDiplomaticModifierSpiedOnUs, -10.0f);
        }

        resolveAddLocationNotification(
            hooks,
            civInfo(),
            "Our spy [" + name_ + "] failed to stage a coup in [" + cityStateName +
                "] and was killed!",
            cityLoc,
            TriggerNotificationCategory::Espionage,
            {ourCivName, std::string(TriggerNotificationIcon::Spy), cityStateName});

        killSpy();
        if (defendingSpy != nullptr) {
            // Technically not in Civ V, but analogous to counter-intelligence leveling.
            defendingSpy->levelUpSpy();
        }
    }
}

float Spy::getCoupChanceOfSuccess(bool includeUnknownFactors) const {
    const RuntimeHooks hooks = currentSpyHooks();
    const logic::city::City& currentCity = getCity();
    const logic::civilization::Civilization* cityState = resolveCityCiv(hooks, currentCity);
    if (cityState == nullptr) {
        throw std::logic_error("Spy::getCoupChanceOfSuccess: city civilization is null");
    }

    float successPercentage = 50.0f;

    // Influence difference should always be a positive value.
    logic::civilization::Civilization* allyCiv = resolveCivAllyCiv(hooks, *cityState);
    float influenceDifference =
        (allyCiv != nullptr && hooks.getDiplomacyInfluence)
            ? hooks.getDiplomacyInfluence(*cityState, *allyCiv)
            : 60.0f;
    const float ourInfluence =
        hooks.getDiplomacyInfluence ? hooks.getDiplomacyInfluence(*cityState, civInfo()) : 0.0f;
    influenceDifference -= ourInfluence;
    successPercentage -= influenceDifference / 2.0f;

    // When viewing the success chance we do not reveal that there is a defending spy.
    const Spy* defendingSpy =
        (includeUnknownFactors && allyCiv != nullptr)
            ? resolveCivSpyAssignedToCity(hooks, *allyCiv, currentCity)
            : nullptr;

    const int spyRanks =
        getSkillModifierPercent() -
        (defendingSpy != nullptr ? defendingSpy->getSkillModifierPercent() : 0);
    successPercentage += static_cast<float>(spyRanks) / 2.0f; // Each rank counts for 15%

    successPercentage = std::clamp(successPercentage, 0.0f, 85.0f);
    return successPercentage / 100.0f;
}

// ============================================================================
// Movement, location, rank & efficiency
// ============================================================================

void Spy::moveTo(logic::city::City* targetCity) {
    if (targetCity == nullptr) {
        // Moving to spy hideout
        location_.reset();
        city_ = nullptr;
        setAction(SpyAction::None);
        return;
    }
    location_ = resolveCityLocation(currentSpyHooks(), *targetCity);
    city_ = targetCity;
    setAction(SpyAction::Moving, 1);
}

bool Spy::canDismissAgreementToNotSendSpies(const logic::city::City& targetCity) const {
    const RuntimeHooks hooks = currentSpyHooks();
    const logic::civilization::Civilization* otherCiv = resolveCityCiv(hooks, targetCity);
    if (otherCiv == nullptr) {
        return false;
    }
    if (hooks.hasDiplomacyManager && !hooks.hasDiplomacyManager(*otherCiv, civInfo())) {
        return false;
    }

    bool hasAgreedFlag = false;
    if (hooks.diplomacyHasFlag) {
        hasAgreedFlag =
            hooks.diplomacyHasFlag(*otherCiv, civInfo(), kDiplomacyFlagAgreedToNotSendSpies);
    } else if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
               actionHooks.diplomacyHasFlag) {
        hasAgreedFlag = actionHooks.diplomacyHasFlag(
            *otherCiv, civInfo(), kDiplomacyFlagAgreedToNotSendSpies);
    }
    if (!hasAgreedFlag) {
        return false;
    }

    const float techSize = static_cast<float>(requireRuleset().technologies.size());
    if (techSize <= 0.0f) {
        return false;
    }
    const float ourResearchTechSize =
        hooks.getCivResearchedTechCount ? static_cast<float>(hooks.getCivResearchedTechCount(civInfo()))
                                        : 0.0f;
    const float otherCivResearchTechSize =
        hooks.getCivResearchedTechCount ? static_cast<float>(hooks.getCivResearchedTechCount(*otherCiv))
                                        : 0.0f;

    const float ourTechResearchLevel = (ourResearchTechSize / techSize) * 100.0f;
    const float otherCivTechResearchLevel = (otherCivResearchTechSize / techSize) * 100.0f;

    // If there is >= 10% difference in tech compared to the other civ, AI may bypass the agreement.
    return otherCivTechResearchLevel <= ourTechResearchLevel + 10.0f;
}

bool Spy::canMoveTo(const logic::city::City& targetCity) const {
    if (canDismissAgreementToNotSendSpies(targetCity)) {
        return false;
    }
    if (getCityOrNull() == &targetCity) {
        return true;
    }
    const RuntimeHooks hooks = currentSpyHooks();
    const logic::map::tile::Tile* centerTile = resolveCityCenterTile(hooks, targetCity);
    if (centerTile == nullptr || !centerTile->isExplored(civInfo())) {
        return false;
    }
    if (espionageManager_ != nullptr && hooks.getEspionageSpyAssignedToCity) {
        return hooks.getEspionageSpyAssignedToCity(*espionageManager_, targetCity) == nullptr;
    }
    if (hooks.getCivSpyAssignedToCity) {
        return hooks.getCivSpyAssignedToCity(civInfo(), targetCity) == nullptr;
    }
    return true;
}

bool Spy::isSetUp() const noexcept {
    return spyActionIsSetUp(action_);
}

bool Spy::isIdle() const noexcept {
    return action_ == SpyAction::None;
}

bool Spy::isDoingWork() const {
    return spyActionIsDoingWork(action_, *this);
}

logic::city::City* Spy::getCityOrNull() const {
    if (!location_.has_value()) {
        return nullptr;
    }
    if (city_ == nullptr && civInfo_ != nullptr) {
        const RuntimeHooks hooks = currentSpyHooks();
        if (logic::GameInfo* gi = resolveCivGameInfo(hooks, *civInfo_)) {
            if (hooks.getGameInfoTileMap) {
                if (TileMap* tileMap = hooks.getGameInfoTileMap(*gi)) {
                    city_ = tileMap->get(*location_).getCity();
                }
            } else if (hooks.getCityAtLocation) {
                city_ = hooks.getCityAtLocation(*gi, *location_);
            }
        }
    }
    return city_;
}

logic::city::City& Spy::getCity() const {
    logic::city::City* currentCity = getCityOrNull();
    if (currentCity == nullptr) {
        throw std::logic_error("Spy::getCity: spy '" + name_ + "' is in the hideout");
    }
    return *currentCity;
}

std::string Spy::getLocationName() const {
    const logic::city::City* currentCity = getCityOrNull();
    if (currentCity == nullptr) {
        return kConstantsSpyHideout;
    }
    return resolveCityName(currentSpyHooks(), *currentCity);
}

void Spy::levelUpSpy(int amount) {
    const int maxRank = requireRuleset().modOptions.constants.maxSpyRank;
    if (rank_ >= maxRank) {
        return;
    }
    const int ranksToLevelUp = std::min(amount, maxRank - rank_);

    if (ranksToLevelUp == 1) {
        addNotification("Your spy [" + name_ + "] has leveled up!");
    } else {
        addNotification("Your spy [" + name_ + "] has leveled up [" +
                        std::to_string(ranksToLevelUp) + "] times!");
    }
    rank_ += ranksToLevelUp;
}

int Spy::getEffectiveRank() const {
    const int maxRank = requireRuleset().modOptions.constants.maxSpyRank;
    const int upper = std::max(1, maxRank);
    int effective = rank_;
    const logic::city::City* currentCity = getCityOrNull();
    if (currentCity == nullptr) {
        return std::clamp(effective, 1, upper);
    }

    const RuntimeHooks hooks = currentSpyHooks();
    const GameContext cityState = resolveCityState(hooks, *currentCity);
    const std::string& actionDisplay = spyActionDisplayString(action_);
    resolveForEachCityMatchingUnique(
        hooks,
        *currentCity,
        UniqueType::CounterIntelligenceSpyRankBonus,
        cityState,
        /*includeCivUniques=*/true,
        [&](const Unique& unique) {
            if (unique.params.size() >= 3 &&
                resolveCityMatchesFilter(hooks, *currentCity, unique.params[0], civInfo_) &&
                gdx::str::equalsIgnoreCase(unique.params[2], actionDisplay)) {
                effective += parseIntParam(unique.params[1]);
            }
        });
    return std::clamp(effective, 1, upper);
}

int Spy::getSkillModifierPercent() const {
    return getEffectiveRank() * requireRuleset().modOptions.constants.spyRankSkillPercentBonus;
}

double Spy::getEfficiencyModifier() const {
    const RuntimeHooks hooks = currentSpyHooks();
    std::vector<const Unique*> friendlyUniques;
    std::vector<const Unique*> enemyUniques;

    const logic::city::City* currentCity = getCityOrNull();
    if (currentCity == nullptr) {
        // Spy is in hideout - effectiveness will not matter.
        friendlyUniques = resolveGetCivMatchingUniques(
            hooks, civInfo(), UniqueType::SpyEffectiveness, resolveCivState(hooks, civInfo()));
    } else if (resolveCityCiv(hooks, *currentCity) == civInfo_) {
        // Spy is in our own city.
        friendlyUniques = resolveGetCityMatchingUniques(
            hooks,
            *currentCity,
            UniqueType::SpyEffectiveness,
            resolveCityState(hooks, *currentCity),
            /*includeCivUniques=*/true);
    } else {
        // Spy is active in a foreign city.
        friendlyUniques = resolveGetCivMatchingUniques(
            hooks, civInfo(), UniqueType::SpyEffectiveness, resolveCivState(hooks, civInfo()));
        enemyUniques = resolveGetCityMatchingUniques(
            hooks,
            *currentCity,
            UniqueType::EnemySpyEffectiveness,
            resolveCityState(hooks, *currentCity),
            /*includeCivUniques=*/true);
    }

    int friendlySum = 0;
    for (const Unique* unique : friendlyUniques) {
        if (unique == nullptr || unique->params.size() < 2) {
            continue;
        }
        if (currentCity == nullptr ||
            resolveCityMatchesInFilter(hooks, *currentCity, unique->params[1], civInfo_)) {
            friendlySum += parseIntParam(unique->params[0]);
        }
    }

    int enemySum = 0;
    for (const Unique* unique : enemyUniques) {
        if (unique == nullptr || unique->params.size() < 2) {
            continue;
        }
        if (currentCity != nullptr &&
            resolveCityMatchesInFilter(hooks, *currentCity, unique->params[1], nullptr)) {
            enemySum += parseIntParam(unique->params[0]);
        }
    }

    double totalEfficiency = 1.0;
    totalEfficiency *= (100.0 + static_cast<double>(friendlySum)) / 100.0;
    totalEfficiency *= (100.0 + static_cast<double>(enemySum)) / 100.0;
    return std::max(0.0, totalEfficiency);
}

void Spy::killSpy() {
    // We do not actually remove this spy object; we set them as dead and let them revive.
    moveTo(nullptr);
    setAction(SpyAction::Dead, 5);
    rank_ = 1;
}

void Spy::addNotification(const std::string& text) const {
    const RuntimeHooks hooks = currentSpyHooks();
    const std::vector<std::string> icons = {std::string(TriggerNotificationIcon::Spy)};
    if (hooks.addCivEspionageNotification) {
        hooks.addCivEspionageNotification(
            civInfo(), text, location_, TriggerNotificationCategory::Espionage, icons);
        return;
    }
    if (location_.has_value()) {
        resolveAddLocationNotification(
            hooks, civInfo(), text, *location_, TriggerNotificationCategory::Espionage, icons);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addNotification) {
        triggerHooks.addNotification(
            &civInfo(), text, {}, TriggerNotificationCategory::Espionage, icons);
    }
}

std::int32_t Spy::randomSeed() const {
    const RuntimeHooks hooks = currentSpyHooks();
    const HexCoord cityLoc = resolveCityLocation(hooks, getCity());
    const int turns = resolveGameInfoTurns(hooks, requireGameInfo());
    const float base =
        static_cast<float>(cityLoc.x * cityLoc.y) + 123.0f * static_cast<float>(turns);
    const std::int32_t baseInt = static_cast<std::int32_t>(base);
    const std::int32_t nameHash = GameContext::javaStringHashCode(name_);
    return static_cast<std::int32_t>(
        static_cast<std::uint32_t>(baseInt) + static_cast<std::uint32_t>(nameHash));
}

// ============================================================================
// Equality & JSON serialization
// ============================================================================

bool Spy::equals(const Spy& other) const {
    return name_ == other.name_ &&
           rank_ == other.rank_ &&
           location_ == other.location_ &&
           action_ == other.action_ &&
           turnsRemainingForAction_ == other.turnsRemainingForAction_ &&
           progressTowardsStealingTech_ == other.progressTowardsStealingTech_;
}

nlohmann::json Spy::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!name_.empty()) {
        j["name"] = name_;
    }
    if (rank_ != 1) {
        j["rank"] = rank_;
    }
    if (location_.has_value()) {
        j["location"] = location_->toJson();
    }
    if (action_ != SpyAction::None) {
        j["action"] = spyActionName(action_);
    }
    if (turnsRemainingForAction_ != 0) {
        j["turnsRemainingForAction"] = turnsRemainingForAction_;
    }
    if (progressTowardsStealingTech_ != 0) {
        j["progressTowardsStealingTech"] = progressTowardsStealingTech_;
    }
    return j;
}

void Spy::loadFromJson(const nlohmann::json& j) {
    name_.clear();
    rank_ = 1;
    location_.reset();
    action_ = SpyAction::None;
    turnsRemainingForAction_ = 0;
    progressTowardsStealingTech_ = 0;
    city_ = nullptr;

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (const auto it = obj.find("name"); it != obj.end()) {
        const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(*it);
        if (v.is_string()) {
            name_ = v.get<std::string>();
        }
    }
    if (const auto it = obj.find("rank"); it != obj.end()) {
        rank_ = parseJsonInt(*it, 1);
    }
    if (const auto it = obj.find("location"); it != obj.end() && !it->is_null()) {
        location_ = HexCoord::fromJson(*it);
    }
    if (const auto it = obj.find("action"); it != obj.end() && !it->is_null()) {
        action_ = SpyActionUtil::fromJson(*it);
    }
    if (const auto it = obj.find("turnsRemainingForAction"); it != obj.end()) {
        turnsRemainingForAction_ = parseJsonInt(*it, 0);
    }
    if (const auto it = obj.find("progressTowardsStealingTech"); it != obj.end()) {
        progressTowardsStealingTech_ = parseJsonInt(*it, 0);
    }
}

Spy Spy::fromJson(const nlohmann::json& j) {
    Spy spy;
    spy.loadFromJson(j);
    return spy;
}

void to_json(nlohmann::json& j, const Spy& spy) {
    j = spy.toJson();
}

void from_json(const nlohmann::json& j, Spy& spy) {
    spy.loadFromJson(j);
}

// ============================================================================
// Runtime hook management
// ============================================================================

void Spy::registerRuntimeHooks() {
    auto hooks = UniqueTriggerActivation::getRuntimeHooks();
    if (!hooks.getSpyName) {
        hooks.getSpyName = [](const Spy* spy) -> std::string {
            return spy != nullptr ? spy->name() : std::string();
        };
    }
    if (!hooks.addSpyNotification) {
        hooks.addSpyNotification = [](Spy* spy, const std::string& text) {
            if (spy != nullptr) {
                spy->addNotification(text);
            }
        };
    }
    if (!hooks.levelUpSpy) {
        hooks.levelUpSpy = [](Spy* spy, int amount) {
            if (spy != nullptr) {
                spy->levelUpSpy(amount);
            }
        };
    }
    UniqueTriggerActivation::setRuntimeHooks(std::move(hooks));
}

void Spy::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(spyHooksMutex());
    spyHooksSlot() = std::move(hooks);
}

Spy::RuntimeHooks Spy::getRuntimeHooks() {
    return currentSpyHooks();
}

void Spy::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(spyHooksMutex());
    spyHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::models
