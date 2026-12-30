#include "unciv/logic/map/mapunit/MapUnit.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/CarrierSlotMatcher.hpp"
#include "unciv/logic/map/MapPathing.hpp"
#include "unciv/logic/map/MapVisualization.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit {

namespace {

using models::ruleset::Ruleset;
using models::ruleset::tile::Terrain;
using models::ruleset::tile::TileImprovement;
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
using models::ruleset::unique::UnitUpgradeCandidate;
using models::ruleset::unit::BaseUnit;
using models::ruleset::unit::Promotion;

// Canonical string constants mirroring com.unciv.Constants and com.unciv.models.UnitActionType
constexpr std::string_view kConstWounded = "Wounded";
constexpr std::string_view kConstWoundedUnits = "wounded units";
constexpr std::string_view kConstFortified = "Fortified";
constexpr std::string_view kConstBarbarians = "Barbarians";
constexpr std::string_view kConstBarbarian = "Barbarian";
constexpr std::string_view kConstCityState = "City-State";
constexpr std::string_view kConstEmbarked = "Embarked";
constexpr std::string_view kConstNonCity = "Non-City";
constexpr std::string_view kConstOther = "other";
constexpr std::string_view kConstCancelImprovementOrder = "Cancel improvement order";
constexpr std::string_view kConstRepair = "Repair";
constexpr std::string_view kConstConnectRoadAction = "Connect road";

constexpr std::string_view kActionAutomate = "Automate";
constexpr std::string_view kActionFortify = "Fortify";
constexpr std::string_view kActionFortifyUntilHealed = "Fortify until healed";
constexpr std::string_view kActionGuard = "Guard";
constexpr std::string_view kActionSleep = "Sleep";
constexpr std::string_view kActionExplore = "Explore";
constexpr std::string_view kActionParadrop = "Paradrop";
constexpr std::string_view kActionAirSweep = "Air Sweep";
constexpr std::string_view kActionSetUp = "Set up";
constexpr std::string_view kActionUntilHealedSuffix = "until healed";
constexpr std::string_view kActionMoveToPrefix = "moveTo";
constexpr std::string_view kActionMoveToPrefixWithSpace = "moveTo ";

// MultiFilter delimiters mirroring com.unciv.logic.MultiFilter
constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

constexpr float toPercentMultiplier(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

std::mutex& mapUnitHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapUnit::RuntimeHooks& mapUnitHooksSlot() {
    static MapUnit::RuntimeHooks hooks;
    return hooks;
}

MapUnit::RuntimeHooks currentMapUnitHooks() {
    std::lock_guard<std::mutex> lock(mapUnitHooksMutex());
    return mapUnitHooksSlot();
}

void ensureMapUnitRuntimeHooksOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { MapUnit::registerRuntimeHooks(); });
}

bool isMultiFilterAnd(std::string_view input) noexcept {
    return input.size() >= 5 &&
           input.front() == '{' &&
           input.back() == '}' &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == ']' &&
           gdx::str::startsWith(input, kNotPrefix);
}

template <typename Predicate>
bool evalMultiFilter(std::string_view input, const Predicate& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = inner.find(kAndSeparator, pos);
            if (next == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, next - pos), filterFunction)) {
                return false;
            }
            pos = next + kAndSeparator.size();
        }
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner =
            input.substr(kNotPrefix.size(), input.size() - kNotPrefix.size() - 1);
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

void runTimed(const MapUnit::RuntimeHooks& hooks,
              std::string_view spanName,
              const std::function<void()>& body) {
    if (hooks.timeThis) {
        hooks.timeThis(spanName, body);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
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

// ============================================================================
// Cross-layer RuntimeHooks resolvers with graceful fallbacks
// ============================================================================

const models::metadata::GameSettings* resolveGameSettings(const MapUnit::RuntimeHooks& hooks) {
    if (hooks.getGameSettings) {
        return hooks.getGameSettings();
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getGameSettings) {
        return condHooks.getGameSettings();
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getGameSettings) {
        return baseUnitHooks.getGameSettings();
    }
    return nullptr;
}

GameInfo* resolveCivGameInfo(const MapUnit::RuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveGameInfoRuleset(const MapUnit::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getGameInfoRuleset) {
        return tileHooks.getGameInfoRuleset(gameInfo);
    }
    const auto tileMapHooks = TileMap::getRuntimeHooks();
    if (tileMapHooks.getGameInfoRuleset) {
        return tileMapHooks.getGameInfoRuleset(gameInfo);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoRuleset) {
        return condHooks.getGameInfoRuleset(gameInfo);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getGameInfoRuleset) {
        return triggerHooks.getGameInfoRuleset(&gameInfo);
    }
    return nullptr;
}

const Ruleset* resolveRulesetFromCiv(const MapUnit::RuntimeHooks& hooks,
                                     const civilization::Civilization& civ) {
    if (const GameInfo* gi = resolveCivGameInfo(hooks, civ)) {
        if (const Ruleset* rs = resolveGameInfoRuleset(hooks, *gi)) {
            return rs;
        }
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getCivRuleset) {
        return baseUnitHooks.getCivRuleset(civ);
    }
    return nullptr;
}

std::string resolveCivId(const MapUnit::RuntimeHooks& hooks,
                         const civilization::Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    const auto tileMapHooks = TileMap::getRuntimeHooks();
    if (tileMapHooks.getCivId) {
        return tileMapHooks.getCivId(civ);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivId) {
        if (const auto id = ctxHooks.getCivId(&civ)) {
            return *id;
        }
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivId) {
        return triggerHooks.getCivId(&civ);
    }
    return {};
}

GameContext resolveCivState(const MapUnit::RuntimeHooks& hooks,
                            const civilization::Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getCivState) {
        return baseUnitHooks.getCivState(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivState) {
        return triggerHooks.getCivState(&civ);
    }
    const auto pathHooks = MapPathing::getRuntimeHooks();
    if (pathHooks.getCivState) {
        return pathHooks.getCivState(civ);
    }
    return GameContext(const_cast<civilization::Civilization*>(&civ));
}

bool resolveIsCivSpectator(const MapUnit::RuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.isCivSpectator) {
        return hooks.isCivSpectator(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivSpectator) {
        return tileHooks.isCivSpectator(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivSpectator) {
        return triggerHooks.isCivSpectator(&civ);
    }
    return false;
}

bool resolveIsCivBarbarian(const MapUnit::RuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.isCivBarbarian) {
        return hooks.isCivBarbarian(civ);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.isCivBarbarian) {
        return baseUnitHooks.isCivBarbarian(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivBarbarian) {
        return triggerHooks.isCivBarbarian(&civ);
    }
    return false;
}

bool resolveIsCivCityState(const MapUnit::RuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.isCivCityState) {
        return baseUnitHooks.isCivCityState(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivCityState) {
        return triggerHooks.isCivCityState(&civ);
    }
    return false;
}

bool resolveIsCivMajor(const MapUnit::RuntimeHooks& hooks,
                       const civilization::Civilization& civ) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.isCivMajor) {
        return condHooks.isCivMajor(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isMajorCiv) {
        return triggerHooks.isMajorCiv(&civ);
    }
    return false;
}

bool resolveIsCivDefeated(const MapUnit::RuntimeHooks& hooks,
                          const civilization::Civilization& civ) {
    if (hooks.isCivDefeated) {
        return hooks.isCivDefeated(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivDefeated) {
        return tileHooks.isCivDefeated(civ);
    }
    return false;
}

std::vector<city::City*> resolveCivCities(const MapUnit::RuntimeHooks& hooks,
                                          const civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getCivCities) {
        return baseUnitHooks.getCivCities(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

bool resolveIsCivAtWarWith(const MapUnit::RuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const civilization::Civilization& other) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, other);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivAtWarWith) {
        return triggerHooks.isCivAtWarWith(&civ, &other);
    }
    return false;
}

bool resolveCivMatchesFilter(const MapUnit::RuntimeHooks& hooks,
                             const civilization::Civilization& civ,
                             std::string_view filter,
                             const GameContext& state,
                             bool multiFilter) {
    if (hooks.civMatchesFilter) {
        return hooks.civMatchesFilter(civ, filter, state, multiFilter);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.civMatchesFilter) {
        return tileHooks.civMatchesFilter(civ, filter, state, multiFilter);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.civMatchesFilter) {
        return baseUnitHooks.civMatchesFilter(civ, filter, state);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.civMatchesFilter) {
        return condHooks.civMatchesFilter(civ, filter, state);
    }
    return false;
}

void resolveUpdateCivViewableTiles(const MapUnit::RuntimeHooks& hooks,
                                   civilization::Civilization& civ,
                                   const std::optional<HexCoord>& explorerPosition) {
    if (hooks.updateCivViewableTiles) {
        hooks.updateCivViewableTiles(civ, explorerPosition);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.updateCivViewableTiles) {
        triggerHooks.updateCivViewableTiles(&civ);
    }
}

void resolveForEachCivMatchingUnique(const MapUnit::RuntimeHooks& hooks,
                                     const civilization::Civilization& civ,
                                     UniqueType uniqueType,
                                     const GameContext& gameContext,
                                     const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getCivMatchingUniques) {
        for (const Unique* u : baseUnitHooks.getCivMatchingUniques(civ, uniqueType, gameContext)) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

void resolveForEachCivTriggeredUnique(const MapUnit::RuntimeHooks& hooks,
                                      const civilization::Civilization& civ,
                                      UniqueType trigger,
                                      const GameContext& gameContext,
                                      const std::function<bool(const Unique&)>& triggerFilter,
                                      const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivTriggeredUnique) {
        hooks.forEachCivTriggeredUnique(civ, trigger, gameContext, triggerFilter, op);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivTriggeredUniques) {
        for (const Unique* u :
             tileHooks.getCivTriggeredUniques(civ, trigger, gameContext, triggerFilter)) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

void resolveRemoveUnitFromCiv(const MapUnit::RuntimeHooks& hooks,
                              civilization::Civilization& civ,
                              MapUnit& unit,
                              bool updateCivInfo) {
    if (hooks.removeUnitFromCiv) {
        hooks.removeUnitFromCiv(civ, unit, updateCivInfo);
        return;
    }
    const auto tileMapHooks = TileMap::getRuntimeHooks();
    if (tileMapHooks.removeUnitFromCiv) {
        tileMapHooks.removeUnitFromCiv(civ, unit, updateCivInfo);
    }
}

void resolveAddCivGold(const MapUnit::RuntimeHooks& hooks,
                       civilization::Civilization& civ,
                       int amount) {
    if (hooks.addCivGold) {
        hooks.addCivGold(civ, amount);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addCivStat) {
        triggerHooks.addCivStat(&civ, models::stats::Stat::Gold, amount);
    }
}

void resolveAddCivNotification(const MapUnit::RuntimeHooks& hooks,
                               civilization::Civilization& civ,
                               const std::string& text,
                               const std::vector<TriggerNotificationAction>& actions,
                               TriggerNotificationCategory category,
                               const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addNotification) {
        triggerHooks.addNotification(&civ, text, actions, category, icons);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.addCivNotification) {
        std::vector<HexCoord> locations;
        locations.reserve(actions.size());
        for (const auto& act : actions) {
            locations.emplace_back(act.location.x, act.location.y);
        }
        tileHooks.addCivNotification(civ, text, locations, category, icons);
    }
}

civilization::Civilization* resolveCityCiv(const MapUnit::RuntimeHooks& hooks,
                                           const city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityCiv) {
        return tileHooks.getCityCiv(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityCiv) {
        return triggerHooks.getCityCiv(&city);
    }
    return nullptr;
}

tile::Tile* resolveCityCenterTile(const MapUnit::RuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityCenterTile) {
        return tileHooks.getCityCenterTile(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCenterTileOrNull) {
        return ctxHooks.getCityCenterTileOrNull(&city);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityCenterTile) {
        return triggerHooks.getCityCenterTile(&city);
    }
    return nullptr;
}

GameContext resolveCityState(const MapUnit::RuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getCityState) {
        return baseUnitHooks.getCityState(city);
    }
    const auto constructionHooks = models::ruleset::IConstruction::getRuntimeHooks();
    if (constructionHooks.getCityState) {
        return constructionHooks.getCityState(city);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityState) {
        return triggerHooks.getCityState(&city);
    }
    return GameContext(const_cast<city::City*>(&city));
}

void resolveForEachCityMatchingUnique(const MapUnit::RuntimeHooks& hooks,
                                      const city::City& city,
                                      UniqueType uniqueType,
                                      const GameContext& gameContext,
                                      const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCityMatchingUnique) {
        hooks.forEachCityMatchingUnique(city, uniqueType, gameContext, op);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.forEachCityMatchingUnique) {
        tileHooks.forEachCityMatchingUnique(city, uniqueType, gameContext, op);
        return;
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getCityMatchingUniques) {
        for (const Unique* u : baseUnitHooks.getCityMatchingUniques(city, uniqueType, gameContext)) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

float resolveSpeedGoldCostModifier(const MapUnit::RuntimeHooks& hooks,
                                   const civilization::Civilization& civ) {
    if (const GameInfo* gi = resolveCivGameInfo(hooks, civ)) {
        if (hooks.getGameInfoSpeedGoldCostModifier) {
            return hooks.getGameInfoSpeedGoldCostModifier(*gi);
        }
        const auto condHooks = Conditionals::getRuntimeHooks();
        if (condHooks.getGameInfoSpeedModifiers) {
            if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gi)) {
                return mods->goldCostModifier;
            }
        }
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getSpeedStatCostModifier) {
        return triggerHooks.getSpeedStatCostModifier(&civ, models::stats::Stat::Gold);
    }
    return 1.0f;
}

// JSON primitive extraction helpers tolerating LibGDX typed wrappers
std::optional<std::string> readJsonOptionalString(const nlohmann::json& j,
                                                  const std::string& key) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return std::nullopt;
    }
    const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
    if (val.is_string()) {
        return val.get<std::string>();
    }
    return std::nullopt;
}

int readJsonInt(const nlohmann::json& j, const std::string& key, int fallback) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return fallback;
    }
    const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
    if (val.is_number_integer()) {
        return val.get<int>();
    }
    if (val.is_number()) {
        return static_cast<int>(val.get<double>());
    }
    if (val.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(val.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    return fallback;
}

float readJsonFloat(const nlohmann::json& j, const std::string& key, float fallback) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return fallback;
    }
    const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
    if (val.is_number()) {
        return static_cast<float>(val.get<double>());
    }
    if (val.is_string()) {
        if (const auto parsed = gdx::str::toFloatOrNull(val.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    return fallback;
}

bool readJsonBool(const nlohmann::json& j, const std::string& key, bool fallback) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return fallback;
    }
    const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
    if (val.is_boolean()) {
        return val.get<bool>();
    }
    if (val.is_string()) {
        const std::string trimmed = gdx::str::trim(val.get_ref<const std::string&>());
        if (gdx::str::equalsIgnoreCase(trimmed, "true")) return true;
        if (gdx::str::equalsIgnoreCase(trimmed, "false")) return false;
    }
    if (val.is_number()) {
        return val.get<double>() != 0.0;
    }
    return fallback;
}

} // namespace

// ============================================================================
// UnitMovementMemoryType utilities
// ============================================================================

const std::string& unitMovementMemoryTypeName(UnitMovementMemoryType type) {
    static const std::string kMoved = "UnitMoved";
    static const std::string kAttacked = "UnitAttacked";
    static const std::string kWithdrew = "UnitWithdrew";
    static const std::string kTeleported = "UnitTeleported";
    switch (type) {
        case UnitMovementMemoryType::UnitMoved:
            return kMoved;
        case UnitMovementMemoryType::UnitAttacked:
            return kAttacked;
        case UnitMovementMemoryType::UnitWithdrew:
            return kWithdrew;
        case UnitMovementMemoryType::UnitTeleported:
            return kTeleported;
    }
    return kMoved;
}

UnitMovementMemoryType unitMovementMemoryTypeValueOf(std::string_view name) {
    if (const auto parsed = unitMovementMemoryTypeSafeValueOf(name)) {
        return *parsed;
    }
    throw std::invalid_argument("Invalid UnitMovementMemoryType: " + std::string(name));
}

std::optional<UnitMovementMemoryType> unitMovementMemoryTypeSafeValueOf(std::string_view name) {
    if (name == "UnitMoved") return UnitMovementMemoryType::UnitMoved;
    if (name == "UnitAttacked") return UnitMovementMemoryType::UnitAttacked;
    if (name == "UnitWithdrew") return UnitMovementMemoryType::UnitWithdrew;
    if (name == "UnitTeleported") return UnitMovementMemoryType::UnitTeleported;
    return std::nullopt;
}

std::ostream& operator<<(std::ostream& os, UnitMovementMemoryType type) {
    return os << unitMovementMemoryTypeName(type);
}

void to_json(nlohmann::json& j, UnitMovementMemoryType type) {
    j = unitMovementMemoryTypeName(type);
}

void from_json(const nlohmann::json& j, UnitMovementMemoryType& type) {
    const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(j);
    if (val.is_string()) {
        if (const auto parsed = unitMovementMemoryTypeSafeValueOf(val.get_ref<const std::string&>())) {
            type = *parsed;
            return;
        }
    }
    throw std::invalid_argument("Invalid UnitMovementMemoryType JSON value");
}

// ============================================================================
// MapUnit::UnitStatus
// ============================================================================

void MapUnit::UnitStatus::setTransients(const MapUnit& unit) {
    if (const Ruleset* ruleset = unit.getRulesetOrNull()) {
        setTransients(*ruleset);
    } else {
        uniques.clear();
    }
}

void MapUnit::UnitStatus::setTransients(const Ruleset& ruleset) {
    if (const Promotion* promo = ruleset.unitPromotions.getPtr(name)) {
        uniques = promo->uniqueObjects();
    } else {
        uniques.clear();
    }
}

nlohmann::json MapUnit::UnitStatus::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!name.empty()) {
        j["name"] = name;
    }
    if (turnsLeft != 1) {
        j["turnsLeft"] = turnsLeft;
    }
    return j;
}

MapUnit::UnitStatus MapUnit::UnitStatus::fromJson(const nlohmann::json& j) {
    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return UnitStatus{};
    }
    UnitStatus status;
    status.name = readJsonOptionalString(obj, "name").value_or("");
    status.turnsLeft = readJsonInt(obj, "turnsLeft", 1);
    return status;
}

// ============================================================================
// MapUnit::UnitMovementMemory
// ============================================================================

std::string MapUnit::UnitMovementMemory::toString() const {
    return "UnitMovementMemory(" + position.toString() + ", " +
           unitMovementMemoryTypeName(type) + ")";
}

nlohmann::json MapUnit::UnitMovementMemory::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (position != HexCoord::Zero) {
        j["position"] = position.toJson();
    }
    if (type != UnitMovementMemoryType::UnitMoved) {
        j["type"] = unitMovementMemoryTypeName(type);
    }
    return j;
}

MapUnit::UnitMovementMemory MapUnit::UnitMovementMemory::fromJson(const nlohmann::json& j) {
    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    UnitMovementMemory memory;
    if (!obj.is_object()) {
        return memory;
    }
    if (const auto posIt = obj.find("position"); posIt != obj.end() && !posIt->is_null()) {
        memory.position = HexCoord::fromJson(*posIt);
    }
    if (const auto typeStr = readJsonOptionalString(obj, "type")) {
        if (const auto parsed = unitMovementMemoryTypeSafeValueOf(*typeStr)) {
            memory.type = *parsed;
        }
    }
    return memory;
}

// ============================================================================
// MapUnit::MovementProxy
// ============================================================================

movement::UnitMovement* MapUnit::MovementProxy::getImpl() const {
    if (!impl_ && unit_ != nullptr) {
        const auto hooks = currentMapUnitHooks();
        if (hooks.createUnitMovement) {
            impl_ = hooks.createUnitMovement(*unit_);
        }
    }
    return impl_.get();
}

void MapUnit::MovementProxy::clearPathfindingCache() {
    if (unit_ == nullptr) {
        return;
    }
    const auto hooks = currentMapUnitHooks();
    if (hooks.clearUnitPathfindingCache) {
        hooks.clearUnitPathfindingCache(*unit_);
    }
}

bool MapUnit::MovementProxy::canMoveTo(const tile::Tile& tile, bool allowSwap) const {
    if (unit_ == nullptr) {
        return false;
    }
    const auto hooks = currentMapUnitHooks();
    if (hooks.canUnitMoveTo) {
        return hooks.canUnitMoveTo(*unit_, tile, allowSwap);
    }
    const auto tileMapHooks = TileMap::getRuntimeHooks();
    if (tileMapHooks.canUnitMoveTo) {
        return tileMapHooks.canUnitMoveTo(*unit_, tile);
    }
    return true;
}

std::string MapUnit::MovementProxy::getCannotMoveToReason(const tile::Tile& tile) const {
    if (unit_ == nullptr) {
        return "Unit is null";
    }
    const auto hooks = currentMapUnitHooks();
    if (hooks.getCannotMoveToReason) {
        return hooks.getCannotMoveToReason(*unit_, tile);
    }
    return "Cannot move to tile";
}

bool MapUnit::MovementProxy::canPassThrough(const tile::Tile& tile) const {
    if (unit_ == nullptr) {
        return false;
    }
    const auto hooks = currentMapUnitHooks();
    if (hooks.canUnitPassThrough) {
        return hooks.canUnitPassThrough(*unit_, tile);
    }
    const auto tileMapHooks = TileMap::getRuntimeHooks();
    if (tileMapHooks.canUnitPassThrough) {
        return tileMapHooks.canUnitPassThrough(*unit_, tile);
    }
    return true;
}

bool MapUnit::MovementProxy::canReach(const tile::Tile& tile) const {
    if (unit_ == nullptr) {
        return false;
    }
    const auto hooks = currentMapUnitHooks();
    if (hooks.canUnitReach) {
        return hooks.canUnitReach(*unit_, tile);
    }
    return false;
}

tile::Tile& MapUnit::MovementProxy::headTowards(tile::Tile& destination) {
    if (unit_ == nullptr) {
        throw std::logic_error("MapUnit::MovementProxy::headTowards: unit is null");
    }
    const auto hooks = currentMapUnitHooks();
    if (hooks.headUnitTowards) {
        return hooks.headUnitTowards(*unit_, destination);
    }
    return unit_->getTile();
}

void MapUnit::MovementProxy::moveToTile(tile::Tile& destination, bool considerZoneOfControl) {
    if (unit_ == nullptr) {
        return;
    }
    const auto hooks = currentMapUnitHooks();
    if (hooks.moveUnitToTile) {
        hooks.moveUnitToTile(*unit_, destination, considerZoneOfControl);
    }
}

void MapUnit::MovementProxy::teleportToClosestMoveableTile() {
    if (unit_ == nullptr) {
        return;
    }
    const auto hooks = currentMapUnitHooks();
    if (hooks.teleportUnitToClosestMoveableTile) {
        hooks.teleportUnitToClosestMoveableTile(*unit_);
    }
}

std::vector<tile::Tile*> MapUnit::MovementProxy::getDistanceToTilesKeys() const {
    if (unit_ == nullptr) {
        return {};
    }
    const auto hooks = currentMapUnitHooks();
    if (hooks.getUnitDistanceToTilesKeys) {
        return hooks.getUnitDistanceToTilesKeys(*unit_);
    }
    return {};
}

// ============================================================================
// MapUnit lifecycle
// ============================================================================

MapUnit::MapUnit()
    : movement(*this), upgrade(*this), cache(*this) {
    ensureMapUnitRuntimeHooksOnce();
    promotions.setTransients(*this);
}

MapUnit::MapUnit(const MapUnit& other)
    : std::enable_shared_from_this<MapUnit>(),
      owner(other.owner),
      originalOwner(other.originalOwner),
      name(other.name),
      instanceName(other.instanceName),
      currentMovement(other.currentMovement),
      health(other.health),
      id(other.id),
      action(other.action),
      automated(other.automated),
      automatedRoadConnectionDestination(other.automatedRoadConnectionDestination),
      attacksThisTurn(other.attacksThisTurn),
      promotions(other.promotions),
      due(other.due),
      isTransported(other.isTransported),
      turnsFortified(other.turnsFortified),
      abilityToTimesUsed(other.abilityToTimesUsed),
      religion(other.religion),
      religiousStrengthLost(other.religiousStrengthLost),
      movementMemories(other.movementMemories),
      mostRecentMoveType(other.mostRecentMoveType),
      attacksSinceTurnStart(other.attacksSinceTurnStart),
      statusMap(other.statusMap),
      civ(other.civ),
      baseUnit(other.baseUnit),
      currentTile(other.currentTile),
      movement(*this),
      upgrade(*this),
      isDestroyed(other.isDestroyed),
      cache(other.cache),
      viewableTiles(other.viewableTiles),
      escorting_(other.escorting_),
      tempUniquesMap_(other.tempUniquesMap_),
      nonUnitUniquesMap_(other.nonUnitUniquesMap_),
      rulesetHint_(other.rulesetHint_),
      originalOwningCivComputed_(other.originalOwningCivComputed_),
      cachedOriginalOwner_(other.cachedOriginalOwner_),
      originalOwningCivCache_(other.originalOwningCivCache_) {
    promotions.setTransients(*this);
    cache.rebindMapUnit(*this);
    if (cache.state.unit == &other) {
        cache.state.unit = this;
        cache.state.invalidateCache();
    }
}

MapUnit& MapUnit::operator=(const MapUnit& other) {
    if (this == &other) {
        return *this;
    }
    owner = other.owner;
    originalOwner = other.originalOwner;
    name = other.name;
    instanceName = other.instanceName;
    currentMovement = other.currentMovement;
    health = other.health;
    id = other.id;
    action = other.action;
    automated = other.automated;
    automatedRoadConnectionDestination = other.automatedRoadConnectionDestination;
    attacksThisTurn = other.attacksThisTurn;
    promotions = other.promotions;
    due = other.due;
    isTransported = other.isTransported;
    turnsFortified = other.turnsFortified;
    abilityToTimesUsed = other.abilityToTimesUsed;
    religion = other.religion;
    religiousStrengthLost = other.religiousStrengthLost;
    movementMemories = other.movementMemories;
    mostRecentMoveType = other.mostRecentMoveType;
    attacksSinceTurnStart = other.attacksSinceTurnStart;
    statusMap = other.statusMap;
    civ = other.civ;
    baseUnit = other.baseUnit;
    currentTile = other.currentTile;
    isDestroyed = other.isDestroyed;
    cache = other.cache;
    viewableTiles = other.viewableTiles;
    escorting_ = other.escorting_;
    tempUniquesMap_ = other.tempUniquesMap_;
    nonUnitUniquesMap_ = other.nonUnitUniquesMap_;
    rulesetHint_ = other.rulesetHint_;
    originalOwningCivComputed_ = other.originalOwningCivComputed_;
    cachedOriginalOwner_ = other.cachedOriginalOwner_;
    originalOwningCivCache_ = other.originalOwningCivCache_;

    promotions.setTransients(*this);
    movement.rebindUnit(*this);
    upgrade.rebindUnit(*this);
    cache.rebindMapUnit(*this);
    if (cache.state.unit == &other) {
        cache.state.unit = this;
        cache.state.invalidateCache();
    }
    return *this;
}

MapUnit::MapUnit(MapUnit&& other) noexcept
    : std::enable_shared_from_this<MapUnit>(),
      owner(std::move(other.owner)),
      originalOwner(std::move(other.originalOwner)),
      name(std::move(other.name)),
      instanceName(std::move(other.instanceName)),
      currentMovement(other.currentMovement),
      health(other.health),
      id(other.id),
      action(std::move(other.action)),
      automated(other.automated),
      automatedRoadConnectionDestination(std::move(other.automatedRoadConnectionDestination)),
      attacksThisTurn(other.attacksThisTurn),
      promotions(std::move(other.promotions)),
      due(other.due),
      isTransported(other.isTransported),
      turnsFortified(other.turnsFortified),
      abilityToTimesUsed(std::move(other.abilityToTimesUsed)),
      religion(std::move(other.religion)),
      religiousStrengthLost(other.religiousStrengthLost),
      movementMemories(std::move(other.movementMemories)),
      mostRecentMoveType(other.mostRecentMoveType),
      attacksSinceTurnStart(std::move(other.attacksSinceTurnStart)),
      statusMap(std::move(other.statusMap)),
      civ(other.civ),
      baseUnit(other.baseUnit),
      currentTile(other.currentTile),
      movement(*this),
      upgrade(*this),
      isDestroyed(other.isDestroyed),
      cache(std::move(other.cache)),
      viewableTiles(std::move(other.viewableTiles)),
      escorting_(other.escorting_),
      tempUniquesMap_(std::move(other.tempUniquesMap_)),
      nonUnitUniquesMap_(std::move(other.nonUnitUniquesMap_)),
      rulesetHint_(other.rulesetHint_),
      originalOwningCivComputed_(other.originalOwningCivComputed_),
      cachedOriginalOwner_(std::move(other.cachedOriginalOwner_)),
      originalOwningCivCache_(other.originalOwningCivCache_) {
    promotions.setTransients(*this);
    cache.rebindMapUnit(*this);
    if (cache.state.unit == &other) {
        cache.state.unit = this;
        cache.state.invalidateCache();
    }
}

MapUnit& MapUnit::operator=(MapUnit&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    owner = std::move(other.owner);
    originalOwner = std::move(other.originalOwner);
    name = std::move(other.name);
    instanceName = std::move(other.instanceName);
    currentMovement = other.currentMovement;
    health = other.health;
    id = other.id;
    action = std::move(other.action);
    automated = other.automated;
    automatedRoadConnectionDestination = std::move(other.automatedRoadConnectionDestination);
    attacksThisTurn = other.attacksThisTurn;
    promotions = std::move(other.promotions);
    due = other.due;
    isTransported = other.isTransported;
    turnsFortified = other.turnsFortified;
    abilityToTimesUsed = std::move(other.abilityToTimesUsed);
    religion = std::move(other.religion);
    religiousStrengthLost = other.religiousStrengthLost;
    movementMemories = std::move(other.movementMemories);
    mostRecentMoveType = other.mostRecentMoveType;
    attacksSinceTurnStart = std::move(other.attacksSinceTurnStart);
    statusMap = std::move(other.statusMap);
    civ = other.civ;
    baseUnit = other.baseUnit;
    currentTile = other.currentTile;
    isDestroyed = other.isDestroyed;
    cache = std::move(other.cache);
    viewableTiles = std::move(other.viewableTiles);
    escorting_ = other.escorting_;
    tempUniquesMap_ = std::move(other.tempUniquesMap_);
    nonUnitUniquesMap_ = std::move(other.nonUnitUniquesMap_);
    rulesetHint_ = other.rulesetHint_;
    originalOwningCivComputed_ = other.originalOwningCivComputed_;
    cachedOriginalOwner_ = std::move(other.cachedOriginalOwner_);
    originalOwningCivCache_ = other.originalOwningCivCache_;

    promotions.setTransients(*this);
    movement.rebindUnit(*this);
    upgrade.rebindUnit(*this);
    cache.rebindMapUnit(*this);
    if (cache.state.unit == &other) {
        cache.state.unit = this;
        cache.state.invalidateCache();
    }
    return *this;
}

// ============================================================================
// Accessors
// ============================================================================

const BaseUnit& MapUnit::getBaseUnit() const {
    if (baseUnit == nullptr) {
        throw std::logic_error("MapUnit::getBaseUnit: baseUnit is not initialized for unit '" +
                               name + "'");
    }
    return *baseUnit;
}

civilization::Civilization& MapUnit::getCiv() const {
    if (civ == nullptr) {
        throw std::logic_error("MapUnit::getCiv: civ is not initialized for unit '" + name + "'");
    }
    return *civ;
}

const Ruleset* MapUnit::getRulesetOrNull() const {
    if (civ != nullptr) {
        const auto hooks = currentMapUnitHooks();
        if (const Ruleset* rs = resolveRulesetFromCiv(hooks, *civ)) {
            return rs;
        }
    }
    if (baseUnit != nullptr && baseUnit->hasRuleset()) {
        return baseUnit->getRulesetPtr();
    }
    if (currentTile != nullptr && currentTile->ruleset != nullptr) {
        return currentTile->ruleset;
    }
    return rulesetHint_;
}

civilization::Civilization* MapUnit::originalOwningCiv() const {
    if (originalOwningCivComputed_ && cachedOriginalOwner_ == originalOwner) {
        return originalOwningCivCache_;
    }
    cachedOriginalOwner_ = originalOwner;
    originalOwningCivCache_ = nullptr;
    if (originalOwner.has_value() && civ != nullptr) {
        const auto hooks = currentMapUnitHooks();
        if (GameInfo* gi = resolveCivGameInfo(hooks, *civ)) {
            if (hooks.getGameInfoCivilization) {
                originalOwningCivCache_ = hooks.getGameInfoCivilization(*gi, *originalOwner);
            } else {
                const auto tileHooks = tile::Tile::getRuntimeHooks();
                if (tileHooks.getGameInfoCivilization) {
                    originalOwningCivCache_ = tileHooks.getGameInfoCivilization(*gi, *originalOwner);
                } else {
                    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
                    if (triggerHooks.getCivilizationOrNull) {
                        originalOwningCivCache_ =
                            triggerHooks.getCivilizationOrNull(gi, *originalOwner);
                    }
                }
            }
        }
    }
    originalOwningCivComputed_ = true;
    return originalOwningCivCache_;
}

// ============================================================================
// Pure / readonly queries
// ============================================================================

std::string MapUnit::toString() const {
    return name + " - " + owner;
}

std::string MapUnit::displayName() const {
    const std::string baseName =
        !instanceName.has_value() ? ("[" + name + "]")
                                  : (*instanceName + " ([" + name + "])");
    if (!religion.has_value()) {
        return baseName;
    }
    const auto relName = getReligionDisplayName();
    return baseName + " ([" + relName.value_or("null") + "])";
}

std::string MapUnit::shortDisplayName() const {
    if (instanceName.has_value()) {
        return "[" + *instanceName + "]";
    }
    return "[" + name + "]";
}

MapUnit MapUnit::clone() const {
    MapUnit toReturn;
    toReturn.baseUnit = baseUnit;
    toReturn.name = name;
    toReturn.civ = civ;
    toReturn.id = id;
    toReturn.owner = owner;
    toReturn.originalOwner = originalOwner;
    toReturn.instanceName = instanceName;
    toReturn.currentMovement = currentMovement;
    toReturn.health = health;
    toReturn.action = action;
    toReturn.automated = automated;
    toReturn.escorting_ = escorting_;
    toReturn.automatedRoadConnectionDestination = automatedRoadConnectionDestination;
    toReturn.attacksThisTurn = attacksThisTurn;
    toReturn.turnsFortified = turnsFortified;
    toReturn.promotions = promotions.clone(toReturn);
    toReturn.isTransported = isTransported;
    toReturn.abilityToTimesUsed = abilityToTimesUsed;
    toReturn.religion = religion;
    toReturn.religiousStrengthLost = religiousStrengthLost;
    toReturn.movementMemories.reserve(movementMemories.size());
    for (const UnitMovementMemory& mem : movementMemories) {
        toReturn.movementMemories.push_back(mem.clone());
    }
    for (const auto& [statusKey, status] : statusMap) {
        toReturn.statusMap.put(statusKey, status.clone());
    }
    toReturn.mostRecentMoveType = mostRecentMoveType;
    toReturn.attacksSinceTurnStart = attacksSinceTurnStart;
    toReturn.rulesetHint_ = rulesetHint_;
    return toReturn;
}

std::shared_ptr<MapUnit> MapUnit::cloneShared() const {
    return std::make_shared<MapUnit>(clone());
}

std::string MapUnit::getMovementString() const {
    const auto hooks = currentMapUnitHooks();
    const models::metadata::GameSettings* settings = resolveGameSettings(hooks);
    models::metadata::Locale activeLocale = models::metadata::Locale::getDefault();
    if (settings != nullptr && settings->locale.has_value()) {
        activeLocale = *settings->locale;
    }
    models::metadata::DecimalFormat format =
        models::metadata::DecimalFormat::forLocale(activeLocale);
    format.minimumFractionDigits = 0;
    format.maximumFractionDigits = 1;
    format.groupingUsed = false;
    return format.format(static_cast<double>(currentMovement)) + "/" +
           format.format(static_cast<std::int64_t>(getMaxMovement()));
}

tile::Tile& MapUnit::getTile() {
    if (currentTile == nullptr) {
        throw std::logic_error("MapUnit::getTile: currentTile is not initialized for unit '" +
                               name + "'");
    }
    return *currentTile;
}

const tile::Tile& MapUnit::getTile() const {
    if (currentTile == nullptr) {
        throw std::logic_error("MapUnit::getTile: currentTile is not initialized for unit '" +
                               name + "'");
    }
    return *currentTile;
}

city::City* MapUnit::getClosestCity() const {
    if (civ == nullptr || currentTile == nullptr) {
        return nullptr;
    }
    const auto hooks = currentMapUnitHooks();
    city::City* closest = nullptr;
    int bestDistance = std::numeric_limits<int>::max();
    for (city::City* city : resolveCivCities(hooks, *civ)) {
        if (city == nullptr) {
            continue;
        }
        const tile::Tile* centerTile = resolveCityCenterTile(hooks, *city);
        if (centerTile == nullptr) {
            continue;
        }
        const int dist = centerTile->aerialDistanceTo(*currentTile);
        if (closest == nullptr || dist < bestDistance) {
            bestDistance = dist;
            closest = city;
        }
    }
    return closest;
}

bool MapUnit::isActionUntilHealed() const {
    return action.has_value() && gdx::str::endsWith(*action, kActionUntilHealedSuffix);
}

bool MapUnit::isFortified() const {
    return action.has_value() && gdx::str::startsWith(*action, kActionFortify);
}

bool MapUnit::isGuarding() const {
    return action.has_value() && *action == kActionGuard;
}

bool MapUnit::isFortifyingUntilHealed() const {
    return isFortified() && isActionUntilHealed();
}

int MapUnit::getFortificationTurns() const {
    if (!(isFortified() || isGuarding())) {
        return 0;
    }
    return turnsFortified;
}

bool MapUnit::isSleeping() const {
    return action.has_value() && gdx::str::startsWith(*action, kActionSleep);
}

bool MapUnit::isSleepingUntilHealed() const {
    return isSleeping() && isActionUntilHealed();
}

bool MapUnit::isMoving() const {
    return action.has_value() && gdx::str::startsWith(*action, kActionMoveToPrefix);
}

tile::Tile& MapUnit::getMovementDestination() const {
    if (!action.has_value()) {
        throw std::logic_error("MapUnit::getMovementDestination: action is null");
    }
    if (currentTile == nullptr || currentTile->tileMap == nullptr) {
        throw std::logic_error("MapUnit::getMovementDestination: currentTile/tileMap not initialized");
    }
    const std::string stripped = gdx::str::replaceAll(*action, kActionMoveToPrefixWithSpace, "");
    std::vector<std::string> destination = gdx::str::split(stripped, ',');
    while (!destination.empty() && destination.back().empty()) {
        destination.pop_back();
    }
    if (destination.size() < 2) {
        throw std::invalid_argument("Invalid movement destination action: " + *action);
    }
    const auto xFloat = gdx::str::toFloatOrNull(destination[0]);
    const auto yFloat = gdx::str::toFloatOrNull(destination[1]);
    if (!xFloat.has_value() || !yFloat.has_value()) {
        throw std::invalid_argument("Invalid numeric movement destination in action: " + *action);
    }
    const HexCoord destinationVector(static_cast<int>(*xFloat), static_cast<int>(*yFloat));
    return currentTile->tileMap->get(destinationVector);
}

bool MapUnit::isAutomatingRoadConnection() const {
    return action.has_value() && *action == kConstConnectRoadAction;
}

bool MapUnit::isExploring() const {
    return action.has_value() && *action == kActionExplore;
}

bool MapUnit::isPreparingParadrop() const {
    return action.has_value() && *action == kActionParadrop;
}

bool MapUnit::isPreparingAirSweep() const {
    return action.has_value() && *action == kActionAirSweep;
}

bool MapUnit::isSetUpForSiege() const {
    return action.has_value() && *action == kActionSetUp;
}

bool MapUnit::isIdle(bool includeOtherEscortUnit) const {
    if (!hasMovement()) {
        return false;
    }
    const tile::Tile& tile = getTile();
    if (tile.getImprovementInProgress().has_value()) {
        const TileImprovement* imp = tile.getTileImprovementInProgress();
        if (imp != nullptr && canBuildImprovement(*imp) && !tile.isMarkedForCreatesOneImprovement()) {
            return false;
        }
    }
    if (includeOtherEscortUnit && isEscorting()) {
        const MapUnit* other = getOtherEscortUnit();
        if (other != nullptr && !other->isIdle(false)) {
            return false;
        }
    }
    return !(isFortified() || isExploring() || isSleeping() || isAutomated() || isMoving() ||
             isGuarding());
}

std::vector<const Unique*> MapUnit::getUniques() const {
    return tempUniquesMap_.getAllUniques();
}

std::vector<const Unique*> MapUnit::getMatchingUniques(UniqueType uniqueType) const {
    return getMatchingUniques(uniqueType, cache.state, false);
}

std::vector<const Unique*> MapUnit::getMatchingUniques(UniqueType uniqueType,
                                                       bool checkCivInfoUniques) const {
    return getMatchingUniques(uniqueType, cache.state, checkCivInfoUniques);
}

std::vector<const Unique*> MapUnit::getMatchingUniques(UniqueType uniqueType,
                                                       const GameContext& gameContext,
                                                       bool checkCivInfoUniques) const {
    std::vector<const Unique*> result = tempUniquesMap_.getMatchingUniques(uniqueType, gameContext);
    if (checkCivInfoUniques && civ != nullptr) {
        const auto hooks = currentMapUnitHooks();
        if (hooks.forEachCivMatchingUnique) {
            hooks.forEachCivMatchingUnique(*civ, uniqueType, gameContext, [&](const Unique& u) {
                result.push_back(&u);
            });
        } else {
            const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
            if (baseUnitHooks.getCivMatchingUniques) {
                const auto civUniques =
                    baseUnitHooks.getCivMatchingUniques(*civ, uniqueType, gameContext);
                result.insert(result.end(), civUniques.begin(), civUniques.end());
            } else {
                const auto tileHooks = tile::Tile::getRuntimeHooks();
                if (tileHooks.forEachCivMatchingUnique) {
                    tileHooks.forEachCivMatchingUnique(
                        *civ, uniqueType, gameContext, [&](const Unique& u) {
                            result.push_back(&u);
                        });
                }
            }
        }
    }
    return result;
}

void MapUnit::forEachMatchingUnique(UniqueType uniqueType,
                                    const std::function<void(const Unique&)>& op) const {
    forEachMatchingUnique(uniqueType, cache.state, false, op);
}

void MapUnit::forEachMatchingUnique(UniqueType uniqueType,
                                    bool checkCivInfoUniques,
                                    const std::function<void(const Unique&)>& op) const {
    forEachMatchingUnique(uniqueType, cache.state, checkCivInfoUniques, op);
}

void MapUnit::forEachMatchingUnique(UniqueType uniqueType,
                                    const GameContext& gameContext,
                                    const std::function<void(const Unique&)>& op) const {
    forEachMatchingUnique(uniqueType, gameContext, false, op);
}

void MapUnit::forEachMatchingUnique(UniqueType uniqueType,
                                    const GameContext& gameContext,
                                    bool checkCivInfoUniques,
                                    const std::function<void(const Unique&)>& op) const {
    tempUniquesMap_.forEachMatchingUnique(uniqueType, gameContext, op);
    if (checkCivInfoUniques && civ != nullptr) {
        const auto hooks = currentMapUnitHooks();
        resolveForEachCivMatchingUnique(hooks, *civ, uniqueType, gameContext, op);
    }
}

bool MapUnit::hasUnique(UniqueType uniqueType) const {
    return hasUnique(uniqueType, cache.state, false);
}

bool MapUnit::hasUnique(UniqueType uniqueType, bool checkCivInfoUniques) const {
    return hasUnique(uniqueType, cache.state, checkCivInfoUniques);
}

bool MapUnit::hasUnique(UniqueType uniqueType,
                        const GameContext& gameContext,
                        bool checkCivInfoUniques) const {
    if (tempUniquesMap_.hasMatchingUnique(uniqueType, gameContext)) {
        return true;
    }
    if (checkCivInfoUniques && civ != nullptr) {
        bool found = false;
        const auto hooks = currentMapUnitHooks();
        resolveForEachCivMatchingUnique(hooks, *civ, uniqueType, gameContext, [&](const Unique&) {
            found = true;
        });
        return found;
    }
    return false;
}

std::vector<const Unique*> MapUnit::getTriggeredUniques(
    UniqueType trigger,
    const std::function<bool(const Unique&)>& triggerFilter) const {
    return getTriggeredUniques(trigger, cache.state, triggerFilter);
}

std::vector<const Unique*> MapUnit::getTriggeredUniques(
    UniqueType trigger,
    const GameContext& gameContext,
    const std::function<bool(const Unique&)>& triggerFilter) const {
    return tempUniquesMap_.getTriggeredUniques(trigger, gameContext, triggerFilter);
}

models::Counter<std::string> MapUnit::getResourceRequirementsPerTurn() const {
    models::Counter<std::string> resourceRequirements;
    if (baseUnit != nullptr && baseUnit->requiredResource.has_value()) {
        resourceRequirements[*baseUnit->requiredResource] = 1;
    }
    forEachMatchingUnique(
        UniqueType::ConsumesResources,
        cache.state,
        [&](const Unique& unique) {
            if (unique.params.size() >= 2) {
                if (const auto amount = gdx::str::toIntOrNull(unique.params[0])) {
                    resourceRequirements.add(unique.params[1], *amount);
                }
            }
        });
    return resourceRequirements;
}

bool MapUnit::requiresResource(const std::string& resource) const {
    if (getResourceRequirementsPerTurn().contains(resource)) {
        return true;
    }
    bool found = false;
    forEachMatchingUnique(
        UniqueType::CostsResources,
        cache.state,
        [&](const Unique& unique) {
            if (!found && unique.params.size() >= 2 && unique.params[1] == resource) {
                found = true;
            }
        });
    return found;
}

int MapUnit::getMaxMovement(bool ignoreOtherUnit) const {
    int movementVal = isEmbarked() ? 2 : getBaseUnit().movement;

    forEachMatchingUnique(
        UniqueType::Movement,
        /*checkCivInfoUniques=*/true,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                if (const auto delta = gdx::str::toIntOrNull(unique.params[0])) {
                    movementVal += *delta;
                }
            }
        });

    if (movementVal < 1) {
        movementVal = 1;
    }

    // Hakkapeliitta movement boost:
    // For every double-stacked tile, check if our cohabitant can boost our speed.
    if (!ignoreOtherUnit && currentTile != nullptr) {
        for (const MapUnit* boostingUnit : currentTile->getUnits()) {
            if (boostingUnit == nullptr || boostingUnit == this) {
                continue;
            }
            bool canBoost = false;
            boostingUnit->forEachMatchingUnique(
                UniqueType::TransferMovement,
                [&](const Unique& unique) {
                    if (!canBoost && !unique.params.empty() && matchesFilter(unique.params[0])) {
                        canBoost = true;
                    }
                });
            if (!canBoost) {
                continue;
            }
            movementVal = std::max(movementVal, boostingUnit->getMaxMovement(/*ignoreOtherUnit=*/true));
        }
    }

    return movementVal;
}

bool MapUnit::hasUnitMovedThisTurn() const {
    const float maxVal = static_cast<float>(getMaxMovement());
    const float ulp = std::nextafter(maxVal, std::numeric_limits<float>::infinity()) - maxVal;
    return currentMovement < maxVal - ulp;
}

int MapUnit::getVisibilityRange() const {
    int visibilityRange = 2;

    const GameContext& conditionalState = cache.state;
    forEachMatchingUnique(
        UniqueType::Sight,
        conditionalState,
        /*checkCivInfoUniques=*/true,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                if (const auto delta = gdx::str::toIntOrNull(unique.params[0])) {
                    visibilityRange += *delta;
                }
            }
        });

    for (const Unique* unique : getTile().getMatchingUniques(UniqueType::Sight, conditionalState)) {
        if (unique != nullptr && !unique->params.empty()) {
            if (const auto delta = gdx::str::toIntOrNull(unique->params[0])) {
                visibilityRange += *delta;
            }
        }
    }

    if (visibilityRange < 1) {
        visibilityRange = 1;
    }

    return visibilityRange;
}

int MapUnit::maxAttacksPerTurn() const {
    int extra = 0;
    forEachMatchingUnique(
        UniqueType::AdditionalAttacks,
        /*checkCivInfoUniques=*/true,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                if (const auto delta = gdx::str::toIntOrNull(unique.params[0])) {
                    extra += *delta;
                }
            }
        });
    return 1 + extra;
}

bool MapUnit::canAttack() const {
    if (!hasMovement()) {
        return false;
    }
    if (isCivilian()) {
        return false;
    }
    return attacksThisTurn < maxAttacksPerTurn();
}

int MapUnit::getRange() const {
    if (getBaseUnit().isMelee()) {
        return 1;
    }
    int rangeVal = getBaseUnit().range;
    forEachMatchingUnique(
        UniqueType::Range,
        /*checkCivInfoUniques=*/true,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                if (const auto delta = gdx::str::toIntOrNull(unique.params[0])) {
                    rangeVal += *delta;
                }
            }
        });
    return rangeVal;
}

bool MapUnit::isEmbarked() const {
    return currentTile != nullptr && isEmbarkedAt(*currentTile);
}

bool MapUnit::isEmbarkedAt(const tile::Tile& tile) const {
    if (!getBaseUnit().isLandUnit()) {
        return false;
    }
    if (cache.canMoveOnWater) {
        return false;
    }
    return tile.isWater;
}

bool MapUnit::hasActiveInvisibilityUnique(const civilization::Civilization& to) const {
    const auto hooks = currentMapUnitHooks();
    if (hasUnique(UniqueType::Invisible) && !resolveIsCivSpectator(hooks, to)) {
        return true;
    }
    if (hasUnique(UniqueType::InvisibleToNonAdjacent) && !resolveIsCivSpectator(hooks, to)) {
        const auto tiles = getTile().getTilesInDistance(1);
        for (const tile::Tile* t : tiles) {
            if (t == nullptr) {
                continue;
            }
            for (const MapUnit* u : t->getUnits()) {
                if (u != nullptr && u->civ == &to) {
                    return false;
                }
            }
        }
        return true;
    }
    return false;
}

bool MapUnit::isVisibleTo(const civilization::Civilization& civParam) const {
    if (&civParam == this->civ) {
        return true;
    }
    if (!getTile().isVisible(civParam)) {
        return false;
    }
    if (!hasActiveInvisibilityUnique(civParam)) {
        return true;
    }
    // viewableInvisibleUnitsTiles records which unit filters *could* be detected on each tile
    const auto hooks = currentMapUnitHooks();
    if (!hooks.getCivViewableInvisibleUnitFilters) {
        return false;
    }
    const auto filters = hooks.getCivViewableInvisibleUnitFilters(civParam, getTile());
    return std::any_of(filters.begin(), filters.end(), [&](const std::string& filter) {
        return matchesFilter(filter);
    });
}

bool MapUnit::canFortify(bool ignoreAlreadyFortified) const {
    if (getBaseUnit().isWaterUnit()) return false;
    if (isCivilian()) return false;
    if (getBaseUnit().isAirUnit()) return false;
    if (isEmbarked()) return false;
    if (hasUnique(UniqueType::NoDefensiveTerrainBonus, /*checkCivInfoUniques=*/true)) return false;
    if (ignoreAlreadyFortified) return true;
    if (isFortified()) return false;
    return true;
}

int MapUnit::adjacentHealingBonus() const {
    int bonus = 0;
    forEachMatchingUnique(UniqueType::HealAdjacentUnits, [&](const Unique& unique) {
        if (!unique.params.empty()) {
            if (const auto delta = gdx::str::toIntOrNull(unique.params[0])) {
                bonus += *delta;
            }
        }
    });
    return bonus;
}

int MapUnit::getHealAmountForCurrentTile() const {
    return healingAmountForTile(getTile(), /*noTerrainDamage=*/true);
}

int MapUnit::healingAmountForTile(const tile::Tile& tile, bool noTerrainDamage) const {
    if (isEmbarkedAt(tile)) return 0; // Embarked units cannot heal
    if (health >= 100) return 0;      // No need to heal if at max health
    if (hasUnique(UniqueType::HealOnlyByPillaging, /*checkCivInfoUniques=*/true)) return 0;

    const bool isFriendlyTerritory = civ != nullptr && tile.isFriendlyTerritory(*civ);

    int healing = 0;
    if (tile.isCityCenter()) {
        healing = 25;
    } else if (tile.isWater && isFriendlyTerritory &&
               (getBaseUnit().isWaterUnit() || isTransported)) {
        healing = 20; // Water unit on friendly water
    } else if (tile.isWater && isFriendlyTerritory && cache.canMoveOnWater) {
        healing = 20; // Treated as a water unit on friendly water
    } else if (tile.isWater) {
        healing = 0;  // All other water cases
    } else if (isFriendlyTerritory) {
        healing = 20; // Allied territory
    } else if (tile.getOwner() == nullptr) {
        healing = 10; // Neutral territory
    } else {
        healing = 10; // Enemy territory
    }

    const bool mayHeal =
        healing > 0 ||
        (tile.isWater &&
         hasUnique(UniqueType::HealsOutsideFriendlyTerritory, /*checkCivInfoUniques=*/true));
    if (!mayHeal) {
        return healing;
    }

    forEachMatchingUnique(
        UniqueType::Heal,
        /*checkCivInfoUniques=*/true,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                if (const auto delta = gdx::str::toIntOrNull(unique.params[0])) {
                    healing += *delta;
                }
            }
        });

    const auto hooks = currentMapUnitHooks();
    const city::City* healingCity = nullptr;
    for (const tile::Tile* t : tile.getTilesInDistance(1)) {
        if (t == nullptr || !t->isCityCenter()) {
            continue;
        }
        const city::City* candidateCity = t->getCity();
        if (candidateCity == nullptr) {
            continue;
        }
        bool hasCityHealUnique = false;
        const GameContext cityState = resolveCityState(hooks, *candidateCity);
        resolveForEachCityMatchingUnique(
            hooks, *candidateCity, UniqueType::CityHealingUnits, cityState, [&](const Unique&) {
                hasCityHealUnique = true;
            });
        if (hasCityHealUnique) {
            healingCity = candidateCity;
            break;
        }
    }

    if (healingCity != nullptr) {
        const GameContext cityState = resolveCityState(hooks, *healingCity);
        const civilization::Civilization* cityCiv = resolveCityCiv(hooks, *healingCity);
        resolveForEachCityMatchingUnique(
            hooks,
            *healingCity,
            UniqueType::CityHealingUnits,
            cityState,
            [&](const Unique& unique) {
                if (unique.params.size() >= 2 && matchesFilter(unique.params[0]) &&
                    cityCiv != nullptr && isAlly(*cityCiv)) {
                    if (const auto delta = gdx::str::toIntOrNull(unique.params[1])) {
                        healing += *delta;
                    }
                }
            });
    }

    std::optional<int> maxAdjacentHealingBonus;
    for (const tile::Tile* neighbor : tile.neighbors()) {
        if (neighbor == nullptr) {
            continue;
        }
        for (const MapUnit* neighborUnit : neighbor->getUnits()) {
            if (neighborUnit == nullptr || neighborUnit->civ != civ) {
                continue;
            }
            const int bonus = neighborUnit->adjacentHealingBonus();
            if (!maxAdjacentHealingBonus.has_value() || bonus > *maxAdjacentHealingBonus) {
                maxAdjacentHealingBonus = bonus;
            }
        }
    }
    if (maxAdjacentHealingBonus.has_value()) {
        healing += *maxAdjacentHealingBonus;
    }

    if (noTerrainDamage) {
        return healing;
    }
    healing -= getDamageFromTerrain(tile);
    return healing;
}

bool MapUnit::canIntercept(const tile::Tile& attackedTile) const {
    if (!canIntercept()) {
        return false;
    }
    if (getTile().aerialDistanceTo(attackedTile) > getInterceptionRange()) {
        return false;
    }
    return true;
}

int MapUnit::getInterceptionRange() const {
    int rangeFromUniques = 0;
    forEachMatchingUnique(
        UniqueType::AirInterceptionRange,
        /*checkCivInfoUniques=*/true,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                if (const auto delta = gdx::str::toIntOrNull(unique.params[0])) {
                    rangeFromUniques += *delta;
                }
            }
        });
    return getBaseUnit().interceptRange + rangeFromUniques;
}

bool MapUnit::canIntercept() const {
    if (interceptChance() == 0) {
        return false;
    }
    // Air units can only intercept if they did not exhaust movement this turn
    if (getBaseUnit().isAirUnit() && !hasMovement()) {
        return false;
    }
    int extraInterceptions = 0;
    forEachMatchingUnique(UniqueType::ExtraInterceptionsPerTurn, [&](const Unique& unique) {
        if (!unique.params.empty()) {
            if (const auto delta = gdx::str::toIntOrNull(unique.params[0])) {
                extraInterceptions += *delta;
            }
        }
    });
    const int maxInterceptionsPerTurn = 1 + extraInterceptions;
    return attacksThisTurn < maxInterceptionsPerTurn;
}

int MapUnit::interceptChance() const {
    int chance = 0;
    forEachMatchingUnique(UniqueType::ChanceInterceptAirAttacks, [&](const Unique& unique) {
        if (!unique.params.empty()) {
            if (const auto delta = gdx::str::toIntOrNull(unique.params[0])) {
                chance += *delta;
            }
        }
    });
    return chance;
}

int MapUnit::interceptDamagePercentBonus() const {
    int bonus = 0;
    forEachMatchingUnique(UniqueType::DamageWhenIntercepting, [&](const Unique& unique) {
        if (!unique.params.empty()) {
            if (const auto delta = gdx::str::toIntOrNull(unique.params[0])) {
                bonus += *delta;
            }
        }
    });
    return bonus;
}

float MapUnit::receivedInterceptDamageFactor() const {
    float damageFactor = 1.0f;
    forEachMatchingUnique(UniqueType::DamageFromInterceptionReduced, [&](const Unique& unique) {
        if (!unique.params.empty()) {
            if (const auto pct = gdx::str::toFloatOrNull(unique.params[0])) {
                damageFactor *= 1.0f - *pct / 100.0f;
            }
        }
    });
    return std::max(0.0f, damageFactor);
}

int MapUnit::getDamageFromTerrain() const {
    return getDamageFromTerrain(getTile());
}

int MapUnit::getDamageFromTerrain(const tile::Tile& tile) const {
    int total = 0;
    for (const Terrain* terrain : tile.allTerrains) {
        if (terrain != nullptr) {
            total += terrain->damagePerTurn;
        }
    }
    return total;
}

bool MapUnit::isTransportTypeOf(const MapUnit& mapUnit) const {
    // Currently, only missiles and airplanes can be carried
    if (!mapUnit.getBaseUnit().isAirUnit()) {
        return false;
    }
    if (cannotCarry(mapUnit)) {
        return false;
    }
    bool canCarryType = false;
    forEachMatchingUnique(UniqueType::CarryAirUnits, [&](const Unique& unique) {
        if (!canCarryType && unique.params.size() >= 2 && mapUnit.matchesFilter(unique.params[1])) {
            canCarryType = true;
        }
    });
    return canCarryType;
}

int MapUnit::checkCarryCapacity(const MapUnit& unit) const {
    std::vector<const MapUnit*> carriedUnits;
    if (currentTile != nullptr) {
        carriedUnits.reserve(currentTile->airUnits.size());
        for (const auto& airUnit : currentTile->airUnits) {
            if (airUnit != nullptr && airUnit->isTransported) {
                carriedUnits.push_back(airUnit.get());
            }
        }
    }
    return checkCarryCapacity(unit, carriedUnits);
}

int MapUnit::checkCarryCapacity(const MapUnit& unit,
                                const std::vector<const MapUnit*>& carriedUnits) const {
    // Fetch ALL slots, not only those the new unit could occupy, for optimal bipartite allocation
    std::vector<CarrierSlotMatcher::SlotRule> slots;
    auto collectSlots = [&](UniqueType uniqueType) {
        forEachMatchingUnique(uniqueType, [&](const Unique& unique) {
            if (unique.params.size() >= 2) {
                if (const auto cap = gdx::str::toIntOrNull(unique.params[0])) {
                    slots.emplace_back(unique.params[1], *cap);
                }
            }
        });
    };
    collectSlots(UniqueType::CarryAirUnits);
    collectSlots(UniqueType::CarryExtraAirUnits);
    if (slots.empty()) {
        return 0;
    }

    return CarrierSlotMatcher::availableCapacity(
        slots,
        carriedUnits,
        unit,
        [](const MapUnit& candidate, const std::string& filter) {
            return candidate.matchesFilter(filter);
        });
}

bool MapUnit::cannotCarry(const MapUnit& unit) const {
    bool blocked = false;
    unit.forEachMatchingUnique(UniqueType::CannotBeCarriedBy, [&](const Unique& unique) {
        if (!blocked && !unique.params.empty() && matchesFilter(unique.params[0])) {
            blocked = true;
        }
    });
    return blocked;
}

bool MapUnit::canTransport(const MapUnit& unit) const {
    if (owner != unit.owner) {
        return false;
    }
    if (!isTransportTypeOf(unit)) {
        return false;
    }
    if (checkCarryCapacity(unit) <= 0) {
        return false;
    }
    return true;
}

int MapUnit::getNukeBlastRadius() const {
    std::optional<int> radius;
    forEachMatchingUnique(UniqueType::BlastRadius, [&](const Unique& unique) {
        if (!radius.has_value() && !unique.params.empty()) {
            radius = gdx::str::toIntOrNull(unique.params[0]);
        }
    });
    return radius.value_or(2);
}

bool MapUnit::isAlly(const civilization::Civilization& otherCiv) const {
    if (civ == nullptr) {
        return false;
    }
    if (&otherCiv == civ) {
        return true;
    }
    const auto hooks = currentMapUnitHooks();
    if (resolveIsCivCityState(hooks, otherCiv) && hooks.getCivAllyCiv &&
        hooks.getCivAllyCiv(otherCiv) == civ) {
        return true;
    }
    if (resolveIsCivCityState(hooks, *civ) && hooks.getCivAllyCiv &&
        hooks.getCivAllyCiv(*civ) == &otherCiv) {
        return true;
    }
    return false;
}

bool MapUnit::matchesFilter(std::string_view filter,
                            bool multiFilter,
                            const GameContext& state) const {
    if (multiFilter) {
        return evalMultiFilter(filter, [&](std::string_view single) {
            return matchesSingleFilter(single, state);
        });
    }
    return matchesSingleFilter(filter, state);
}

bool MapUnit::matchesSingleFilter(std::string_view filter, const GameContext& state) const {
    if (filter == kConstOther) {
        return state.unit != this;
    }
    if (filter == kConstWounded || filter == kConstWoundedUnits) {
        return health < 100;
    }
    if (filter == kConstFortified) {
        return isFortified();
    }
    if (filter == kConstBarbarians || filter == kConstBarbarian) {
        return civ != nullptr && resolveIsCivBarbarian(currentMapUnitHooks(), *civ);
    }
    if (filter == kConstCityState) {
        return civ != nullptr && resolveIsCivCityState(currentMapUnitHooks(), *civ);
    }
    if (filter == kConstEmbarked) {
        return isEmbarked();
    }
    if (filter == kConstNonCity) {
        return true;
    }

    // Use the passed state for civ-relative filters (e.g. "Friendly", "Hostile")
    // when available, so in-radius checks evaluate from the triggering unit's perspective.
    const GameContext& stateForCivFilter = state.civInfo != nullptr ? state : cache.state;
    if (baseUnit != nullptr && baseUnit->matchesFilter(filter, cache.state, /*multiFilter=*/false)) {
        return true;
    }
    if (civ != nullptr &&
        resolveCivMatchesFilter(currentMapUnitHooks(), *civ, filter, stateForCivFilter, false)) {
        return true;
    }
    if (nonUnitUniquesMap_.hasUnique(filter, cache.state)) {
        return true;
    }
    if (promotions.promotions.contains(std::string(filter))) {
        return true;
    }
    if (hasStatus(filter)) {
        return true;
    }
    return false;
}

bool MapUnit::canBuildImprovement(const TileImprovement& improvement) const {
    return canBuildImprovement(improvement, getTile());
}

bool MapUnit::canBuildImprovement(const TileImprovement& improvement,
                                  const tile::Tile& tile) const {
    if (civ != nullptr && resolveIsCivBarbarian(currentMapUnitHooks(), *civ)) {
        return false;
    }

    // Workers (and similar) should never be able to (instantly) construct things, only build them.
    // HOWEVER, they should be able to repair such things if they are pillaged.
    const auto inProgress = tile.getImprovementInProgress();
    if (improvement.turnsToBuild == -1 &&
        improvement.name != kConstCancelImprovementOrder &&
        (!inProgress.has_value() || *inProgress != improvement.name)) {
        return false;
    }

    const auto buildImprovementUniques = getMatchingUniques(UniqueType::BuildImprovements);
    if (inProgress.has_value() && *inProgress == kConstRepair) {
        if (civ != nullptr && tile.isEnemyTerritory(*civ)) {
            return false;
        }
        return !buildImprovementUniques.empty();
    }

    // Validate that the improvement is available for the unit
    for (const Unique* unique : improvement.getMatchingUniques(
             UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext())) {
        if (unique != nullptr && !unique->conditionalsApply(cache.state)) {
            return false;
        }
    }
    for (const Unique* unique : improvement.getMatchingUniques(
             UniqueType::Unavailable, GameContext::ignoreConditionalsContext())) {
        if (unique != nullptr && unique->conditionalsApply(cache.state)) {
            return false;
        }
    }

    return std::any_of(
        buildImprovementUniques.begin(),
        buildImprovementUniques.end(),
        [&](const Unique* unique) {
            if (unique == nullptr || unique->params.empty()) {
                return false;
            }
            // Engage MultiFilter on the entire filter prior to checking individual filters
            return evalMultiFilter(unique->params[0], [&](std::string_view part) {
                return improvement.matchesFilter(part, cache.state) ||
                       tile.matchesTerrainFilter(part, civ);
            });
        });
}

std::optional<std::string> MapUnit::getReligionDisplayName() const {
    if (!religion.has_value() || civ == nullptr) {
        return std::nullopt;
    }
    const auto hooks = currentMapUnitHooks();
    if (const GameInfo* gi = resolveCivGameInfo(hooks, *civ)) {
        if (hooks.getGameInfoReligionDisplayName) {
            return hooks.getGameInfoReligionDisplayName(*gi, *religion);
        }
    }
    return religion;
}

int MapUnit::getForceEvaluation() const {
    const float promotionBonus =
        std::pow(static_cast<float>(promotions.numberOfPromotions + 1), 0.3f);
    int power = static_cast<int>(static_cast<float>(getBaseUnit().getForceEvaluation()) *
                                 promotionBonus);
    power *= health;
    power /= 100;
    return power;
}

MapUnit* MapUnit::getOtherEscortUnit() const {
    if (currentTile == nullptr) {
        return nullptr; // In some cases we might not have the unit placed on the map yet
    }
    if (isCivilian()) {
        return currentTile->militaryUnit.get();
    }
    if (isMilitary()) {
        return currentTile->civilianUnit.get();
    }
    return nullptr;
}

bool MapUnit::isEscorting() const {
    if (escorting_) {
        if (getOtherEscortUnit() != nullptr) {
            return true;
        }
        escorting_ = false;
    }
    return false;
}

bool MapUnit::threatensCiv(const civilization::Civilization& civInfo) const {
    if (getTile().getOwner() == &civInfo) {
        return true;
    }
    for (const tile::Tile* neighbor : getTile().neighbors()) {
        if (neighbor != nullptr && neighbor->getOwner() == &civInfo) {
            return true;
        }
    }
    return false;
}

bool MapUnit::isNuclearWeapon() const {
    return hasUnique(UniqueType::NuclearWeapon);
}

// ============================================================================
// State-changing functions
// ============================================================================

void MapUnit::setTransients(const Ruleset& ruleset) {
    rulesetHint_ = &ruleset;
    originalOwningCivCache_ = nullptr;
    promotions.setTransients(*this);
    baseUnit = ruleset.units.getPtr(name);
    if (baseUnit == nullptr) {
        throw std::runtime_error("Unit " + name + " is not found!");
    }

    for (auto& [statusKey, status] : statusMap) {
        (void)statusKey;
        status.setTransients(ruleset);
    }
    updateUniques();
    if (action.has_value() && *action == kActionAutomate) {
        automated = true;
        action.reset();
    }
}

void MapUnit::updateUniques() {
    std::vector<Unique> otherUniqueSources;
    for (const Promotion* promo : promotions.getPromotions(/*sorted=*/true)) {
        if (promo != nullptr) {
            const auto& promoUniques = promo->uniqueObjects();
            otherUniqueSources.insert(
                otherUniqueSources.end(), promoUniques.begin(), promoUniques.end());
        }
    }
    for (const auto& [statusKey, status] : statusMap) {
        (void)statusKey;
        otherUniqueSources.insert(
            otherUniqueSources.end(), status.uniques.begin(), status.uniques.end());
    }

    std::vector<Unique> uniqueSources;
    if (baseUnit != nullptr) {
        const auto& baseUniques = baseUnit->hasRuleset() ? baseUnit->rulesetUniqueObjects()
                                                         : baseUnit->uniqueObjects();
        uniqueSources.reserve(baseUniques.size() + otherUniqueSources.size());
        uniqueSources.insert(uniqueSources.end(), baseUniques.begin(), baseUniques.end());
    }
    uniqueSources.insert(uniqueSources.end(), otherUniqueSources.begin(), otherUniqueSources.end());

    tempUniquesMap_ = UniqueMap(uniqueSources);
    nonUnitUniquesMap_ = UniqueMap(otherUniqueSources);
    cache.updateUniques();
}

void MapUnit::copyStatisticsTo(MapUnit& newUnit) {
    newUnit.health = health;
    newUnit.instanceName = instanceName;
    newUnit.currentMovement = currentMovement;
    newUnit.attacksThisTurn = attacksThisTurn;
    newUnit.isTransported = isTransported;
    for (const std::string& promotion : newUnit.promotions.promotions.toVector()) {
        if (!promotions.promotions.contains(promotion)) {
            promotions.addPromotion(promotion, /*isFree=*/true);
        }
    }

    newUnit.promotions = promotions.clone(newUnit);
    newUnit.automated = automated;
    newUnit.action = action; // Needed too for Unit Overview action column

    newUnit.updateUniques();
    if (newUnit.hasTile()) {
        newUnit.updateVisibleTiles();
    }
}

void MapUnit::updateVisibleTiles(bool updateCivViewableTiles,
                                 std::optional<HexCoord> explorerPosition) {
    const auto hooks = currentMapUnitHooks();
    runTimed(hooks, "MapUnit.updateVisibleTiles", [&]() {
        const std::unordered_set<tile::Tile*> oldViewableTiles = viewableTiles;

        viewableTiles.clear();
        if (hasUnique(UniqueType::NoSight)) {
            // 0 sight distance still means we can see the Tile we are in
            viewableTiles.insert(&getTile());
        } else if (hasUnique(UniqueType::CanSeeOverObstacles)) {
            for (tile::Tile* t : getTile().getTilesInDistance(getVisibilityRange())) {
                if (t != nullptr) {
                    viewableTiles.insert(t);
                }
            }
        } else {
            for (tile::Tile* t : getTile().getViewableTilesList(getVisibilityRange())) {
                if (t != nullptr) {
                    viewableTiles.insert(t);
                }
            }
        }

        const bool tilesChanged = oldViewableTiles != viewableTiles;
        bool anyOutsideOurBorders = true;
        if (tilesChanged && civ != nullptr && hooks.civOurTilesAndNeighboringTilesContains) {
            anyOutsideOurBorders =
                std::any_of(oldViewableTiles.begin(),
                            oldViewableTiles.end(),
                            [&](const tile::Tile* t) {
                                return t != nullptr &&
                                       !hooks.civOurTilesAndNeighboringTilesContains(*civ, *t);
                            }) ||
                std::any_of(viewableTiles.begin(),
                            viewableTiles.end(),
                            [&](const tile::Tile* t) {
                                return t != nullptr &&
                                       !hooks.civOurTilesAndNeighboringTilesContains(*civ, *t);
                            });
        }

        const bool shouldUpdateTiles =
            updateCivViewableTiles && tilesChanged && anyOutsideOurBorders;
        if (!shouldUpdateTiles) {
            return;
        }

        const auto unfilteredTriggeredUniques = getTriggeredUniques(
            UniqueType::TriggerUponDiscoveringTile, GameContext::ignoreConditionalsContext());
        if (!unfilteredTriggeredUniques.empty() && civ != nullptr) {
            std::vector<tile::Tile*> newlyExploredTiles;
            for (tile::Tile* tile : viewableTiles) {
                if (tile != nullptr && !tile->isExplored(*civ)) {
                    newlyExploredTiles.push_back(tile);
                }
            }
            for (tile::Tile* tile : newlyExploredTiles) {
                const GameContext& state = cache.state;
                for (const Unique* unique : unfilteredTriggeredUniques) {
                    if (unique == nullptr) {
                        continue;
                    }
                    const auto& mods = unique->getModifiers(UniqueType::TriggerUponDiscoveringTile);
                    const bool matchesTile = std::any_of(
                        mods.begin(),
                        mods.end(),
                        [&](const Unique& mod) {
                            return !mod.params.empty() && tile->matchesFilter(mod.params[0], civ);
                        });
                    if (matchesTile && unique->conditionalsApply(state)) {
                        UniqueTriggerActivation::triggerUnique(*unique, *this);
                    }
                }
            }
        }

        if (civ != nullptr) {
            resolveUpdateCivViewableTiles(hooks, *civ, explorerPosition);
        }
    });
}

void MapUnit::useMovementPoints(float amount) {
    turnsFortified = 0;
    currentMovement -= amount;
    if (currentMovement < 0.0f) {
        currentMovement = 0.0f;
    }
    if (amount < 0.0f) {
        const float maxMovement = static_cast<float>(getMaxMovement());
        if (currentMovement > maxMovement) {
            currentMovement = maxMovement;
        }
    }
}

void MapUnit::fortify() {
    action = std::string(kActionFortify);
}

void MapUnit::fortifyUntilHealed() {
    action = std::string(kActionFortifyUntilHealed);
}

void MapUnit::fortifyIfCan() {
    if (canFortify()) {
        fortify();
    }
}

void MapUnit::doAction() {
    if (!action.has_value() && !isAutomated()) {
        return;
    }
    if (!hasMovement()) {
        return; // Already acted this turn and cannot move further
    }
    if (isEscorting()) {
        const MapUnit* other = getOtherEscortUnit();
        if (other != nullptr && !other->hasMovement()) {
            return;
        }
    }

    const auto hooks = currentMapUnitHooks();
    if (civ != nullptr) {
        const auto reachableTiles = movement.getDistanceToTilesKeys();
        const bool hasEnemyInWalkingDistance = std::any_of(
            reachableTiles.begin(),
            reachableTiles.end(),
            [&](const tile::Tile* t) {
                return t != nullptr &&
                       t->militaryUnit != nullptr &&
                       t->militaryUnit->civ != nullptr &&
                       resolveIsCivAtWarWith(hooks, *civ, *t->militaryUnit->civ);
            });
        if (hasEnemyInWalkingDistance) {
            if (isMoving()) {
                action.reset(); // Stop on enemy in sight
            }
            if (!(isExploring() || isAutomated())) {
                return;
            }
        }
    }

    tile::Tile& curTile = getTile();

    if (isMoving()) {
        tile::Tile& destinationTile = getMovementDestination();
        if (!movement.canReach(destinationTile)) {
            // Destination tile is now unreachable
            action.reset();
            return;
        }
        tile::Tile& gotTo = movement.headTowards(destinationTile);
        if (&gotTo == &curTile) {
            // Pathway blocked: cancel if still at the same spot as start of turn
            if (!movementMemories.empty() && movementMemories.back().position == curTile.position) {
                action.reset();
            }
            return;
        }
        if (gotTo.position == destinationTile.position) {
            action.reset();
        }
        if (hasMovement()) {
            doAction();
        }
        return;
    }

    if (isAutomated() && hooks.automateUnitMoves) {
        hooks.automateUnitMoves(*this);
    }

    if (isExploring() && hooks.automatedExplore) {
        hooks.automatedExplore(*this);
    }
}

void MapUnit::healBy(int amount) {
    const int multiplier =
        hasUnique(UniqueType::HealingEffectsDoubled, /*checkCivInfoUniques=*/true) ? 2 : 1;
    health += amount * multiplier;
    if (health > 100) {
        health = 100;
    }
    cache.updateUniques();
}

void MapUnit::takeDamage(int amount) {
    health -= amount;
    if (health > 100) {
        health = 100; // Clamp against negative tile damage from mods
    }
    if (health < 0) {
        health = 0;
    }
    if (health == 0) {
        destroy();
    } else {
        cache.updateUniques();
    }
}

void MapUnit::destroy(bool destroyTransportedUnit) {
    // Keep this unit alive across removeFromTile() (which releases the tile's owning shared_ptr)
    // until post-removal cleanup and isDestroyed flag update complete.
    const std::shared_ptr<MapUnit> selfGuard = selfSharedPtr();
    const auto hooks = currentMapUnitHooks();
    stopEscorting();
    currentMovement = 0.0f;
    if (civ != nullptr) {
        resolveRemoveUnitFromCiv(hooks, *civ, *this, /*updateCivInfo=*/true);
    }
    if (hasTile()) {
        const HexCoord currentPosition = getTile().position;
        if (civ != nullptr && hooks.addCivHistoricalAttackMemory) {
            for (const HexCoord& attackCoord : attacksSinceTurnStart) {
                hooks.addCivHistoricalAttackMemory(*civ, name, currentPosition, attackCoord);
            }
        }
        removeFromTile();
        if (civ != nullptr) {
            resolveUpdateCivViewableTiles(hooks, *civ, std::nullopt);
        }
        if (destroyTransportedUnit && currentTile != nullptr) {
            // Snapshot owning shared_ptrs of transported units before destroying them
            std::vector<std::shared_ptr<MapUnit>> transportedUnits;
            for (const std::shared_ptr<MapUnit>& u : currentTile->getUnitsShared()) {
                if (u != nullptr && u.get() != this && u->isTransported && isTransportTypeOf(*u)) {
                    transportedUnits.push_back(u);
                }
            }
            for (const std::shared_ptr<MapUnit>& u : transportedUnits) {
                if (!u->isDestroyed) {
                    u->destroy();
                }
            }
        }
    }

    isDestroyed = true;
}

void MapUnit::gift(civilization::Civilization& recipient) {
    const std::shared_ptr<MapUnit> selfGuard = selfSharedPtr();
    const auto hooks = currentMapUnitHooks();
    stopEscorting();
    if (civ != nullptr) {
        resolveRemoveUnitFromCiv(hooks, *civ, *this, /*updateCivInfo=*/true);
        resolveUpdateCivViewableTiles(hooks, *civ, std::nullopt);
    }
    if (hasTile()) {
        // Snapshot owning shared_ptrs of transported units before gifting
        std::vector<std::shared_ptr<MapUnit>> transportedUnits;
        for (const std::shared_ptr<MapUnit>& u : currentTile->getUnitsShared()) {
            if (u != nullptr && u.get() != this && u->isTransported && isTransportTypeOf(*u)) {
                transportedUnits.push_back(u);
            }
        }
        for (const std::shared_ptr<MapUnit>& u : transportedUnits) {
            if (!u->isDestroyed) {
                u->gift(recipient);
            }
        }
    }
    assignOwner(recipient);
    resolveUpdateCivViewableTiles(hooks, recipient, std::nullopt);
}

void MapUnit::consume() {
    const std::shared_ptr<MapUnit> selfGuard = selfSharedPtr();
    if (civ != nullptr) {
        const auto hooks = currentMapUnitHooks();
        const GameContext civState = resolveCivState(hooks, *civ);
        const std::string triggerNotificationText = "due to expending our [" + name + "]";
        resolveForEachCivTriggeredUnique(
            hooks,
            *civ,
            UniqueType::TriggerUponExpendingUnit,
            civState,
            [&](const Unique& u) { return !u.params.empty() && matchesFilter(u.params[0]); },
            [&](const Unique& unique) {
                UniqueTriggerActivation::triggerUnique(
                    unique, *this, std::nullopt, triggerNotificationText);
            });
    }
    destroy();
}

void MapUnit::removeFromTile() {
    if (currentTile != nullptr) {
        currentTile->removeUnit(this);
    }
}

MapUnit* MapUnit::getUnguardedCivilian(const tile::Tile& tile, const MapUnit& attacker) {
    if (tile.militaryUnit != nullptr && tile.militaryUnit.get() != &attacker) {
        return nullptr;
    }
    if (tile.civilianUnit != nullptr) {
        return tile.civilianUnit.get();
    }
    return nullptr;
}

void MapUnit::moveThroughTile(tile::Tile& tile) {
    // addPromotion and getAncientRuinBonus require currentTile and cache.state to be valid first
    currentTile = &tile;
    cache.state = GameContext(this);
    // Cache improvement pointer before ruins/encampment handling may remove it
    const TileImprovement* improvement = tile.getTileImprovement();

    // Allow triggering on barb camps and ruins before entering clears them
    const auto triggeredUniques = getTriggeredUniques(
        UniqueType::TriggerUponEnteringTile,
        cache.state,
        [&](const Unique& u) { return !u.params.empty() && tile.matchesFilter(u.params[0]); });
    for (const Unique* triggeredUnique : triggeredUniques) {
        if (triggeredUnique != nullptr) {
            UniqueTriggerActivation::triggerUnique(*triggeredUnique, *this);
        }
    }

    const auto hooks = currentMapUnitHooks();

    // clearEncampment must run before ruins/quests invalidation
    if (civ != nullptr && !resolveIsCivBarbarian(hooks, *civ) && tile.isBarbarianEncampment()) {
        clearEncampment(tile);
    }
    if (civ != nullptr && resolveIsCivMajor(hooks, *civ) && improvement != nullptr &&
        improvement->isAncientRuinsEquivalent(cache.state)) {
        getAncientRuinBonus(tile);
    }

    // Capture enemy civilian unit if moving onto an unguarded civilian
    MapUnit* unguardedCivilian = getUnguardedCivilian(tile, *this);
    if (isMilitary() && unguardedCivilian != nullptr && civ != nullptr &&
        unguardedCivilian->civ != nullptr &&
        resolveIsCivAtWarWith(hooks, *civ, *unguardedCivilian->civ)) {
        if (hooks.captureCivilianUnit && tile.civilianUnit != nullptr) {
            hooks.captureCivilianUnit(*this, *tile.civilianUnit);
        }
    }

    // Adjacent terrain promotion grants (e.g. Fountain of Youth / Mt. Kilimanjaro)
    std::vector<std::string> grantedPromotions;
    for (const tile::Tile* neighbor : tile.neighbors()) {
        if (neighbor == nullptr) {
            continue;
        }
        for (const Terrain* terrain : neighbor->allTerrains) {
            if (terrain == nullptr) {
                continue;
            }
            for (const Unique* unique :
                 terrain->getMatchingUniques(UniqueType::TerrainGrantsPromotion)) {
                if (unique != nullptr && unique->params.size() >= 3 &&
                    matchesFilter(unique->params[2])) {
                    grantedPromotions.push_back(unique->params[0]);
                }
            }
        }
    }
    for (const std::string& promo : grantedPromotions) {
        promotions.addPromotion(promo, /*isFree=*/true);
    }

    updateVisibleTiles(/*updateCivViewableTiles=*/true, currentTile->position);
}

void MapUnit::putInTile(tile::Tile& tile) {
    if (!movement.canMoveTo(tile)) {
        const std::string curTileStr = hasTile() ? currentTile->toString() : "null";
        const std::string civIdStr =
            civ != nullptr ? resolveCivId(currentMapUnitHooks(), *civ) : owner;
        throw std::logic_error(
            "Unit " + name + " of " + civIdStr + " at " + curTileStr +
            " can't be put in tile " + tile.toString() +
            ", reason: " + movement.getCannotMoveToReason(tile));
    }

    std::shared_ptr<MapUnit> self = selfSharedPtr();
    if (getBaseUnit().isAirUnit()) {
        tile.airUnits.push_back(self);
    } else if (isCivilian()) {
        tile.civilianUnit = self;
    } else {
        tile.militaryUnit = self;
    }

    // Prevent loading a freshly built air unit into a carrier when city air capacity remains
    if (getBaseUnit().isAirUnit()) {
        if (!tile.isCityCenter()) {
            isTransported = true;
        } else {
            int currentUntransportedUnits = 0;
            for (const MapUnit* u : tile.getUnits()) {
                if (u != nullptr && u->type().isAirUnit() && !u->isTransported) {
                    currentUntransportedUnits++;
                }
            }
            int maxAirUnits = models::ModConstants::defaults.cityAirUnitCapacity;
            if (const Ruleset* rs = getRulesetOrNull()) {
                maxAirUnits = rs->modOptions.constants.cityAirUnitCapacity;
            }
            const auto hooks = currentMapUnitHooks();
            if (const city::City* city = tile.getCity(); city != nullptr && hooks.getCityMaxAirUnits) {
                maxAirUnits = hooks.getCityMaxAirUnits(*city);
            }
            // Tile units includes this unit, which was just added
            isTransported = currentUntransportedUnits > maxAirUnits;
        }
    }

    moveThroughTile(tile);
    cache.updateUniques();
}

void MapUnit::startEscorting() {
    MapUnit* other = getOtherEscortUnit();
    if (other != nullptr) {
        escorting_ = true;
        other->escorting_ = true;
    } else {
        escorting_ = false;
    }
    movement.clearPathfindingCache();
}

void MapUnit::stopEscorting() {
    if (MapUnit* other = getOtherEscortUnit()) {
        other->escorting_ = false;
    }
    escorting_ = false;
    if (hasTile()) {
        movement.clearPathfindingCache();
    }
}

void MapUnit::clearEncampment(tile::Tile& tile) {
    if (civ == nullptr) {
        return;
    }
    const auto hooks = currentMapUnitHooks();

    // Notify City-States before removing the improvement so quests are not obsoleted first
    if (const GameInfo* gi = resolveCivGameInfo(hooks, *civ)) {
        std::vector<civilization::Civilization*> aliveCityStates;
        if (hooks.getGameInfoAliveCityStates) {
            aliveCityStates = hooks.getGameInfoAliveCityStates(*gi);
        } else {
            const auto tileHooks = tile::Tile::getRuntimeHooks();
            if (tileHooks.getGameInfoAliveCityStates) {
                aliveCityStates = tileHooks.getGameInfoAliveCityStates(*gi);
            }
        }
        if (hooks.notifyCityStateBarbarianCampCleared) {
            for (civilization::Civilization* cs : aliveCityStates) {
                if (cs != nullptr) {
                    hooks.notifyCityStateBarbarianCampCleared(*cs, *civ, tile.position);
                }
            }
        }
    }

    tile.removeImprovement();

    int campReward = models::ruleset::nation::Difficulty().clearBarbarianCampReward;
    if (hooks.getCivDifficultyClearBarbarianCampReward) {
        campReward = hooks.getCivDifficultyClearBarbarianCampReward(*civ);
    }
    float goldGained = static_cast<float>(campReward);

    // German unique (GainFromEncampment)
    const GameContext civState = resolveCivState(hooks, *civ);
    resolveForEachCivMatchingUnique(
        hooks,
        *civ,
        UniqueType::GainFromEncampment,
        civState,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                if (const auto bonusGold = gdx::str::toIntOrNull(unique.params[0])) {
                    goldGained += static_cast<float>(*bonusGold);
                }
            }
            if (GameInfo* gi = resolveCivGameInfo(hooks, *civ);
                gi != nullptr && hooks.spawnBarbarian) {
                MapUnit* recruitedUnit = hooks.spawnBarbarian(*gi, tile, *civ);
                if (recruitedUnit == nullptr) {
                    return;
                }
                recruitedUnit->health = 100;
                recruitedUnit->currentMovement = 0.0f;
                const TriggerHexCoord pos =
                    recruitedUnit->hasTile()
                        ? TriggerHexCoord(recruitedUnit->currentTile->position.x,
                                          recruitedUnit->currentTile->position.y)
                        : TriggerHexCoord(tile.position.x, tile.position.y);
                resolveAddCivNotification(
                    hooks,
                    *civ,
                    "An enemy [" + recruitedUnit->name + "] has joined us!",
                    {TriggerNotificationAction::makeMapUnit(pos, recruitedUnit->id)},
                    TriggerNotificationCategory::War,
                    {recruitedUnit->name});
            }
        });

    goldGained *= resolveSpeedGoldCostModifier(hooks, *civ);

    // Songhai unique (GoldFromEncampmentsAndCities)
    resolveForEachCivMatchingUnique(
        hooks,
        *civ,
        UniqueType::GoldFromEncampmentsAndCities,
        cache.state,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                if (const auto pct = gdx::str::toFloatOrNull(unique.params[0])) {
                    goldGained *= toPercentMultiplier(*pct);
                }
            }
        });

    const int finalGold = static_cast<int>(goldGained);
    resolveAddCivGold(hooks, *civ, finalGold);
    resolveAddCivNotification(
        hooks,
        *civ,
        "We have captured a barbarian encampment and recovered [" + std::to_string(finalGold) +
            "] gold!",
        {TriggerNotificationAction::makeLocation(TriggerHexCoord(tile.position.x, tile.position.y))},
        TriggerNotificationCategory::War,
        {std::string(TriggerNotificationIcon::Gold)});
}

void MapUnit::disband() {
    // Safeguard against running on already destroyed instances
    if (isDestroyed) {
        return;
    }

    // Evacuate transported units before disbanding, if possible
    if (hasTile()) {
        std::vector<MapUnit*> transportedUnits;
        for (MapUnit* u : currentTile->getUnits()) {
            if (u != nullptr && u != this && u->isTransported && isTransportTypeOf(*u)) {
                transportedUnits.push_back(u);
            }
        }
        for (MapUnit* carried : transportedUnits) {
            // If disbanded inside a city that can hold the carried air unit, keep it in the city
            if (currentTile->isCityCenter() && carried->movement.canMoveTo(*currentTile)) {
                carried->isTransported = false;
                continue;
            }
            // If no fuel to escape, disband as well
            if (carried->currentMovement < MINIMUM_MOVEMENT_EPSILON) {
                carried->disband();
                continue;
            }
            // Find closest city or another carrier where it can be evacuated
            tile::Tile* tileCanMoveTo = nullptr;
            if (carried->hasTile()) {
                for (tile::Tile* candidate :
                     carried->currentTile->getTilesInDistance(carried->getAirUnitMovementRange())) {
                    if (candidate != nullptr && candidate != currentTile &&
                        carried->movement.canMoveTo(*candidate)) {
                        tileCanMoveTo = candidate;
                        break;
                    }
                }
            }

            if (tileCanMoveTo != nullptr) {
                carried->movement.moveToTile(*tileCanMoveTo);
            } else {
                carried->disband();
            }
        }
    }

    destroy();

    const auto hooks = currentMapUnitHooks();
    if (civ != nullptr) {
        if (hasTile() && currentTile->getOwner() == civ && hasBaseUnit()) {
            resolveAddCivGold(hooks, *civ, getBaseUnit().getDisbandGold(*civ));
        }
        if (resolveIsCivDefeated(hooks, *civ) && hooks.destroyCiv) {
            hooks.destroyCiv(*civ);
        }
    }
}

void MapUnit::getAncientRuinBonus(tile::Tile& tile) {
    tile.removeImprovement();
    if (civ == nullptr) {
        return;
    }
    const auto hooks = currentMapUnitHooks();
    if (hooks.selectNextRuinsReward) {
        hooks.selectNextRuinsReward(*civ, *this);
    }
}

void MapUnit::assignOwner(civilization::Civilization& civInfo, bool updateCivInfo) {
    const auto hooks = currentMapUnitHooks();
    owner = resolveCivId(hooks, civInfo);
    civ = &civInfo;
    if (hooks.addUnitToCiv) {
        hooks.addUnitToCiv(civInfo, *this, updateCivInfo);
    }
    // GameInfo.setTransients may invoke assignOwner before our own setTransients
    if (hasBaseUnit()) {
        cache.updateUniques();
    }
}

void MapUnit::capturedBy(civilization::Civilization& captor) {
    const auto hooks = currentMapUnitHooks();
    if (civ != nullptr) {
        resolveRemoveUnitFromCiv(hooks, *civ, *this, /*updateCivInfo=*/true);
    }
    assignOwner(captor);
    currentMovement = 0.0f;
    // The unit may no longer be able to stand on its tile (e.g. embarked without embarkation tech)
    if (hasTile() && !movement.canPassThrough(getTile())) {
        movement.teleportToClosestMoveableTile();
    }
}

void MapUnit::addMovementMemory() {
    movementMemories.emplace_back(getTile().position, mostRecentMoveType);
    while (movementMemories.size() > 2) {
        movementMemories.erase(movementMemories.begin());
    }
}

MapUnit::UnitStatus* MapUnit::getStatus(std::string_view statusName) {
    return statusMap.getPtr(std::string(statusName));
}

const MapUnit::UnitStatus* MapUnit::getStatus(std::string_view statusName) const {
    return statusMap.getPtr(std::string(statusName));
}

bool MapUnit::hasStatus(std::string_view statusName) const {
    return getStatus(statusName) != nullptr;
}

void MapUnit::setStatus(const std::string& statusName, int turns) {
    if (UnitStatus* existingStatus = getStatus(statusName)) {
        if (turns > existingStatus->turnsLeft) {
            existingStatus->turnsLeft = turns;
        }
        return;
    }

    UnitStatus status(statusName, turns);
    status.setTransients(*this);
    const std::string key = status.name;
    statusMap.put(key, std::move(status));
    updateUniques();

    for (const Unique* unique : getTriggeredUniques(
             UniqueType::TriggerUponStatusGain,
             cache.state,
             [&](const Unique& u) { return !u.params.empty() && u.params[0] == statusName; })) {
        if (unique != nullptr) {
            UniqueTriggerActivation::triggerUnique(*unique, *this);
        }
    }
}

void MapUnit::removeStatus(const std::string& statusName) {
    if (!statusMap.erase(statusName)) {
        return;
    }

    updateUniques();

    for (const Unique* unique : getTriggeredUniques(
             UniqueType::TriggerUponStatusLoss,
             cache.state,
             [&](const Unique& u) { return !u.params.empty() && u.params[0] == statusName; })) {
        if (unique != nullptr) {
            UniqueTriggerActivation::triggerUnique(*unique, *this);
        }
    }
}

void MapUnit::forEachCivMatchingUnique(UniqueType uniqueType,
                                       const GameContext& gameContext,
                                       const std::function<void(const Unique&)>& op) const {
    if (civ == nullptr) {
        return;
    }
    const auto hooks = currentMapUnitHooks();
    resolveForEachCivMatchingUnique(hooks, *civ, uniqueType, gameContext, op);
}

void MapUnit::forEachCivMatchingUnique(UniqueType uniqueType,
                                       const std::function<void(const Unique&)>& op) const {
    if (civ == nullptr) {
        return;
    }
    const auto hooks = currentMapUnitHooks();
    const GameContext civState = resolveCivState(hooks, *civ);
    resolveForEachCivMatchingUnique(hooks, *civ, uniqueType, civState, op);
}

std::shared_ptr<MapUnit> MapUnit::selfSharedPtr() {
    if (auto sp = weak_from_this().lock()) {
        return sp;
    }
    // Non-owning aliasing shared_ptr for stack-allocated or externally-owned instances
    return std::shared_ptr<MapUnit>(std::shared_ptr<void>{}, this);
}

// ============================================================================
// JSON serialization
// ============================================================================

nlohmann::json MapUnit::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!owner.empty()) {
        j["owner"] = owner;
    }
    if (originalOwner.has_value()) {
        j["originalOwner"] = *originalOwner;
    }
    if (!name.empty()) {
        j["name"] = name;
    }
    if (instanceName.has_value()) {
        j["instanceName"] = *instanceName;
    }
    if (currentMovement != 0.0f) {
        j["currentMovement"] = currentMovement;
    }
    if (health != 100) {
        j["health"] = health;
    }
    if (id != NO_ID) {
        j["id"] = id;
    }
    if (action.has_value()) {
        j["action"] = *action;
    }
    if (automated) {
        j["automated"] = true;
    }
    if (escorting_) {
        j["escorting"] = true;
    }
    if (automatedRoadConnectionDestination.has_value()) {
        j["automatedRoadConnectionDestination"] = automatedRoadConnectionDestination->toJson();
    }
    if (attacksThisTurn != 0) {
        j["attacksThisTurn"] = attacksThisTurn;
    }
    if (promotions != UnitPromotions()) {
        j["promotions"] = promotions.toJson();
    }
    if (!due) {
        j["due"] = false;
    }
    if (isTransported) {
        j["isTransported"] = true;
    }
    if (turnsFortified != 0) {
        j["turnsFortified"] = turnsFortified;
    }
    if (!abilityToTimesUsed.empty()) {
        nlohmann::json mapJson = nlohmann::json::object();
        for (const auto& [ability, count] : abilityToTimesUsed) {
            mapJson[ability] = count;
        }
        j["abilityToTimesUsed"] = std::move(mapJson);
    }
    if (religion.has_value()) {
        j["religion"] = *religion;
    }
    if (religiousStrengthLost != 0) {
        j["religiousStrengthLost"] = religiousStrengthLost;
    }
    if (!movementMemories.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const UnitMovementMemory& mem : movementMemories) {
            arr.push_back(mem.toJson());
        }
        j["movementMemories"] = std::move(arr);
    }
    if (mostRecentMoveType != UnitMovementMemoryType::UnitMoved) {
        j["mostRecentMoveType"] = unitMovementMemoryTypeName(mostRecentMoveType);
    }
    if (!attacksSinceTurnStart.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const HexCoord& coord : attacksSinceTurnStart) {
            arr.push_back(coord.toJson());
        }
        j["attacksSinceTurnStart"] = std::move(arr);
    }
    if (!statusMap.empty()) {
        nlohmann::json mapJson = nlohmann::json::object();
        for (const auto& [statusName, status] : statusMap) {
            mapJson[statusName] = status.toJson();
        }
        j["statusMap"] = std::move(mapJson);
    }
    return j;
}

void MapUnit::loadFromJson(const nlohmann::json& j) {
    // Reset persisted fields to upstream defaults
    owner.clear();
    originalOwner.reset();
    name.clear();
    instanceName.reset();
    currentMovement = 0.0f;
    health = 100;
    id = NO_ID;
    action.reset();
    automated = false;
    escorting_ = false;
    automatedRoadConnectionDestination.reset();
    attacksThisTurn = 0;
    promotions = UnitPromotions();
    promotions.setTransients(*this);
    due = true;
    isTransported = false;
    turnsFortified = 0;
    abilityToTimesUsed.clear();
    religion.reset();
    religiousStrengthLost = 0;
    movementMemories.clear();
    mostRecentMoveType = UnitMovementMemoryType::UnitMoved;
    attacksSinceTurnStart.clear();
    statusMap.clear();
    originalOwningCivComputed_ = false;
    cachedOriginalOwner_.reset();
    originalOwningCivCache_ = nullptr;

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    owner = readJsonOptionalString(obj, "owner").value_or("");
    originalOwner = readJsonOptionalString(obj, "originalOwner");
    name = readJsonOptionalString(obj, "name").value_or("");
    instanceName = readJsonOptionalString(obj, "instanceName");
    currentMovement = readJsonFloat(obj, "currentMovement", 0.0f);
    health = readJsonInt(obj, "health", 100);
    id = readJsonInt(obj, "id", NO_ID);
    action = readJsonOptionalString(obj, "action");
    automated = readJsonBool(obj, "automated", false);
    escorting_ = readJsonBool(obj, "escorting", false);

    if (const auto destIt = obj.find("automatedRoadConnectionDestination");
        destIt != obj.end() && !destIt->is_null()) {
        automatedRoadConnectionDestination = HexCoord::fromJson(*destIt);
    }

    attacksThisTurn = readJsonInt(obj, "attacksThisTurn", 0);

    if (const auto promoIt = obj.find("promotions");
        promoIt != obj.end() && !promoIt->is_null()) {
        promotions.loadFromJson(*promoIt);
        promotions.setTransients(*this);
    }

    due = readJsonBool(obj, "due", true);
    isTransported = readJsonBool(obj, "isTransported", false);
    turnsFortified = readJsonInt(obj, "turnsFortified", 0);

    if (const auto abilIt = obj.find("abilityToTimesUsed");
        abilIt != obj.end() && !abilIt->is_null()) {
        const nlohmann::json& mapObj = unciv::json::detail::unwrapGdxValue(*abilIt);
        if (mapObj.is_object()) {
            for (const auto& [k, v] : mapObj.items()) {
                if (k == "class") {
                    continue;
                }
                const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(v);
                if (unwrapped.is_number_integer()) {
                    abilityToTimesUsed.put(k, unwrapped.get<int>());
                } else if (unwrapped.is_number()) {
                    abilityToTimesUsed.put(k, static_cast<int>(unwrapped.get<double>()));
                } else if (unwrapped.is_string()) {
                    if (const auto parsed =
                            gdx::str::toIntOrNull(unwrapped.get_ref<const std::string&>())) {
                        abilityToTimesUsed.put(k, *parsed);
                    }
                }
            }
        }
    }

    religion = readJsonOptionalString(obj, "religion");
    religiousStrengthLost = readJsonInt(obj, "religiousStrengthLost", 0);

    if (const auto memIt = obj.find("movementMemories");
        memIt != obj.end() && !memIt->is_null()) {
        const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*memIt);
        if (unwrapped.is_array()) {
            movementMemories.reserve(unwrapped.size());
            for (const auto& elem : unwrapped) {
                movementMemories.push_back(UnitMovementMemory::fromJson(elem));
            }
        }
    }

    if (const auto moveTypeStr = readJsonOptionalString(obj, "mostRecentMoveType")) {
        if (const auto parsed = unitMovementMemoryTypeSafeValueOf(*moveTypeStr)) {
            mostRecentMoveType = *parsed;
        }
    }

    if (const auto atkIt = obj.find("attacksSinceTurnStart");
        atkIt != obj.end() && !atkIt->is_null()) {
        const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*atkIt);
        if (unwrapped.is_array()) {
            attacksSinceTurnStart.reserve(unwrapped.size());
            for (const auto& elem : unwrapped) {
                attacksSinceTurnStart.push_back(HexCoord::fromJson(elem));
            }
        }
    }

    if (const auto statusIt = obj.find("statusMap");
        statusIt != obj.end() && !statusIt->is_null()) {
        const nlohmann::json& mapObj = unciv::json::detail::unwrapGdxValue(*statusIt);
        if (mapObj.is_object()) {
            for (const auto& [k, v] : mapObj.items()) {
                if (k == "class") {
                    continue;
                }
                UnitStatus st = UnitStatus::fromJson(v);
                if (st.name.empty()) {
                    st.name = k;
                }
                statusMap.put(k, std::move(st));
            }
        }
    }
}

MapUnit MapUnit::fromJson(const nlohmann::json& j) {
    MapUnit unit;
    unit.loadFromJson(j);
    return unit;
}

std::shared_ptr<MapUnit> MapUnit::fromJsonShared(const nlohmann::json& j) {
    auto unit = std::make_shared<MapUnit>();
    unit->loadFromJson(j);
    return unit;
}

// ============================================================================
// RuntimeHooks registration & management
// ============================================================================

void MapUnit::registerRuntimeHooks() {
    // 1. GameContext unit hooks
    {
        auto hooks = GameContext::getRuntimeHooks();
        if (!hooks.getUnitCiv) {
            hooks.getUnitCiv = [](const MapUnit* unit) -> civilization::Civilization* {
                return unit != nullptr ? unit->civ : nullptr;
            };
        }
        if (!hooks.unitHasTile) {
            hooks.unitHasTile = [](const MapUnit* unit) {
                return unit != nullptr && unit->hasTile();
            };
        }
        if (!hooks.getUnitTile) {
            hooks.getUnitTile = [](const MapUnit* unit) -> tile::Tile* {
                return unit != nullptr ? unit->currentTile : nullptr;
            };
        }
        if (!hooks.getUnitName) {
            hooks.getUnitName = [](const MapUnit* unit) {
                return unit != nullptr ? unit->name : std::string();
            };
        }
        if (!hooks.getUnitCurrentMovement) {
            hooks.getUnitCurrentMovement = [](const MapUnit* unit) {
                return unit != nullptr ? unit->currentMovement : 0.0f;
            };
        }
        GameContext::setRuntimeHooks(std::move(hooks));
    }

    // 2. Conditionals unit hooks
    {
        auto hooks = Conditionals::getRuntimeHooks();
        if (!hooks.unitMatchesFilter) {
            hooks.unitMatchesFilter = [](const MapUnit& unit, std::string_view filter) {
                return unit.matchesFilter(filter);
            };
        }
        if (!hooks.unitHasPromotion) {
            hooks.unitHasPromotion = [](const MapUnit& unit, std::string_view promotionName) {
                return unit.promotions.promotions.contains(std::string(promotionName));
            };
        }
        if (!hooks.unitHasStatus) {
            hooks.unitHasStatus = [](const MapUnit& unit, std::string_view statusName) {
                return unit.hasStatus(statusName);
            };
        }
        if (!hooks.getUnitHealth) {
            hooks.getUnitHealth = [](const MapUnit& unit) { return unit.health; };
        }
        if (!hooks.getUnitCurrentMovement) {
            hooks.getUnitCurrentMovement = [](const MapUnit& unit) { return unit.currentMovement; };
        }
        if (!hooks.unitAbilityToTimesUsedIsEmpty) {
            hooks.unitAbilityToTimesUsedIsEmpty = [](const MapUnit& unit) {
                return unit.abilityToTimesUsed.empty();
            };
        }
        if (!hooks.isUnitTransported) {
            hooks.isUnitTransported = [](const MapUnit& unit) { return unit.isTransported; };
        }
        if (!hooks.unitCanGarrison) {
            hooks.unitCanGarrison = [](const MapUnit& unit) { return unit.canGarrison(); };
        }
        if (!hooks.getUnitTile) {
            hooks.getUnitTile = [](const MapUnit& unit) -> const tile::Tile* {
                return unit.currentTile;
            };
        }
        if (!hooks.getUnitCiv) {
            hooks.getUnitCiv = [](const MapUnit& unit) -> const civilization::Civilization* {
                return unit.civ;
            };
        }
        Conditionals::setRuntimeHooks(std::move(hooks));
    }

    // 3. UniqueTriggerActivation unit hooks
    {
        auto hooks = UniqueTriggerActivation::getRuntimeHooks();
        if (!hooks.getUnitCiv) {
            hooks.getUnitCiv = [](const MapUnit* unit) -> civilization::Civilization* {
                return unit != nullptr ? unit->civ : nullptr;
            };
        }
        if (!hooks.getUnitCurrentTile) {
            hooks.getUnitCurrentTile = [](const MapUnit* unit) -> tile::Tile* {
                return unit != nullptr ? unit->currentTile : nullptr;
            };
        }
        if (!hooks.getUnitId) {
            hooks.getUnitId = [](const MapUnit* unit) {
                return unit != nullptr ? unit->id : MapUnit::NO_ID;
            };
        }
        if (!hooks.getUnitName) {
            hooks.getUnitName = [](const MapUnit* unit) {
                return unit != nullptr ? unit->name : std::string();
            };
        }
        if (!hooks.getUnitTypeName) {
            hooks.getUnitTypeName = [](const MapUnit* unit) {
                return (unit != nullptr && unit->hasBaseUnit()) ? unit->type().name : std::string();
            };
        }
        if (!hooks.getUnitState) {
            hooks.getUnitState = [](const MapUnit* unit) {
                return unit != nullptr ? unit->cache.state : GameContext::emptyState();
            };
        }
        if (!hooks.unitMatchesFilter) {
            hooks.unitMatchesFilter = [](const MapUnit* unit,
                                         const std::string& filter,
                                         const std::optional<GameContext>& state) {
                if (unit == nullptr) {
                    return false;
                }
                return unit->matchesFilter(filter, true, state.value_or(GameContext::emptyState()));
            };
        }
        if (!hooks.getUnitHealth) {
            hooks.getUnitHealth = [](const MapUnit* unit) {
                return unit != nullptr ? unit->health : 0;
            };
        }
        if (!hooks.healUnitBy) {
            hooks.healUnitBy = [](MapUnit* unit, int amount) {
                if (unit != nullptr) {
                    unit->healBy(amount);
                }
            };
        }
        if (!hooks.unitTakeDamage) {
            hooks.unitTakeDamage = [](MapUnit* unit, int amount) {
                if (unit != nullptr) {
                    unit->takeDamage(amount);
                }
            };
        }
        if (!hooks.addUnitXP) {
            hooks.addUnitXP = [](MapUnit* unit, int amount) {
                if (unit != nullptr) {
                    unit->promotions.XP += amount;
                }
            };
        }
        if (!hooks.unitUseMovementPoints) {
            hooks.unitUseMovementPoints = [](MapUnit* unit, float amount) {
                if (unit != nullptr) {
                    unit->useMovementPoints(amount);
                }
            };
        }
        if (!hooks.unitSetStatus) {
            hooks.unitSetStatus = [](MapUnit* unit, const std::string& statusName, int turns) {
                if (unit != nullptr) {
                    unit->setStatus(statusName, turns);
                }
            };
        }
        if (!hooks.unitHasStatus) {
            hooks.unitHasStatus = [](const MapUnit* unit, const std::string& statusName) {
                return unit != nullptr && unit->hasStatus(statusName);
            };
        }
        if (!hooks.unitRemoveStatus) {
            hooks.unitRemoveStatus = [](MapUnit* unit, const std::string& statusName) {
                if (unit != nullptr) {
                    unit->removeStatus(statusName);
                }
            };
        }
        if (!hooks.destroyUnit) {
            hooks.destroyUnit = [](MapUnit* unit) {
                if (unit != nullptr) {
                    unit->destroy();
                }
            };
        }
        if (!hooks.getUnitUpgradesOfKind) {
            hooks.getUnitUpgradesOfKind = [](const MapUnit* unit, bool isSpecial) {
                std::vector<UnitUpgradeCandidate> out;
                if (unit == nullptr) {
                    return out;
                }
                for (const PossibleUpgrade& upg : unit->upgrade.getUpgradesOfKind(isSpecial)) {
                    UnitUpgradeCandidate cand;
                    if (upg.upgradedUnit != nullptr) {
                        cand.upgradedUnitName = upg.upgradedUnit->name;
                        cand.upgradedUnitCost = upg.upgradedUnit->cost;
                    }
                    cand.upgradeHandle = std::make_shared<PossibleUpgrade>(upg);
                    out.push_back(std::move(cand));
                }
                return out;
            };
        }
        if (!hooks.canUnitPerformUpgrade) {
            hooks.canUnitPerformUpgrade =
                [](const MapUnit* unit, const UnitUpgradeCandidate& cand, bool isFree) {
                    if (unit == nullptr || !cand.upgradeHandle) {
                        return false;
                    }
                    const auto upg = std::static_pointer_cast<PossibleUpgrade>(cand.upgradeHandle);
                    return unit->upgrade.canPerformUpgrade(*upg, isFree);
                };
        }
        if (!hooks.performUnitUpgrade) {
            hooks.performUnitUpgrade =
                [](MapUnit* unit, const UnitUpgradeCandidate& cand, bool isFree) {
                    if (unit == nullptr || !cand.upgradeHandle) {
                        return;
                    }
                    const auto upg = std::static_pointer_cast<PossibleUpgrade>(cand.upgradeHandle);
                    unit->upgrade.performUpgrade(*upg, isFree);
                };
        }
        if (!hooks.unitHasPromotion) {
            hooks.unitHasPromotion = [](const MapUnit* unit, const std::string& promotionName) {
                return unit != nullptr && unit->promotions.promotions.contains(promotionName);
            };
        }
        if (!hooks.addUnitPromotion) {
            hooks.addUnitPromotion = [](MapUnit* unit, const std::string& promotionName, bool isFree) {
                if (unit != nullptr) {
                    unit->promotions.addPromotion(promotionName, isFree);
                }
            };
        }
        if (!hooks.removeUnitPromotion) {
            hooks.removeUnitPromotion = [](MapUnit* unit, const std::string& promotionName) {
                if (unit != nullptr) {
                    unit->promotions.removePromotion(promotionName);
                }
            };
        }
        if (!hooks.canUnitPassThroughTile) {
            hooks.canUnitPassThroughTile = [](const MapUnit* unit, const tile::Tile* tile) {
                return unit != nullptr && tile != nullptr && unit->movement.canPassThrough(*tile);
            };
        }
        if (!hooks.teleportUnitToClosestMoveableTile) {
            hooks.teleportUnitToClosestMoveableTile = [](MapUnit* unit) {
                if (unit != nullptr) {
                    unit->movement.teleportToClosestMoveableTile();
                }
            };
        }
        if (!hooks.setUnitInstanceName) {
            hooks.setUnitInstanceName = [](MapUnit* unit, const std::string& instanceNameVal) {
                if (unit != nullptr) {
                    unit->instanceName = instanceNameVal;
                }
            };
        }
        UniqueTriggerActivation::setRuntimeHooks(std::move(hooks));
    }

    // 4. BaseUnit hooks
    {
        auto hooks = BaseUnit::getRuntimeHooks();
        if (!hooks.createMapUnit) {
            hooks.createMapUnit = [](const BaseUnit& baseUnitObj,
                                     civilization::Civilization& civInfo,
                                     std::optional<int> unitId) -> std::shared_ptr<MapUnit> {
                const auto unitHooks = currentMapUnitHooks();
                auto unit = std::make_shared<MapUnit>();
                unit->name = baseUnitObj.name;
                unit->civ = &civInfo;
                unit->owner = resolveCivId(unitHooks, civInfo);
                if (unitId.has_value()) {
                    unit->id = *unitId;
                } else if (GameInfo* gi = resolveCivGameInfo(unitHooks, civInfo);
                           gi != nullptr && unitHooks.getGameInfoNextUnitId) {
                    unit->id = unitHooks.getGameInfoNextUnitId(*gi);
                }
                if (const Ruleset* rs = resolveRulesetFromCiv(unitHooks, civInfo)) {
                    unit->setTransients(*rs);
                } else if (baseUnitObj.hasRuleset()) {
                    unit->setTransients(baseUnitObj.getRuleset());
                } else {
                    unit->baseUnit = &baseUnitObj;
                    unit->promotions.setTransients(*unit);
                    unit->updateUniques();
                }
                return unit;
            };
        }
        if (!hooks.mapUnitHasUnique) {
            hooks.mapUnitHasUnique = [](const MapUnit& unit, UniqueType uniqueType) {
                return unit.hasUnique(uniqueType);
            };
        }
        if (!hooks.setMapUnitCurrentMovement) {
            hooks.setMapUnitCurrentMovement = [](MapUnit& unit, float value) {
                unit.currentMovement = value;
            };
        }
        if (!hooks.mapUnitMatchesFilter) {
            hooks.mapUnitMatchesFilter = [](const MapUnit& unit, std::string_view filter) {
                return unit.matchesFilter(filter);
            };
        }
        if (!hooks.getMapUnitTypeName) {
            hooks.getMapUnitTypeName = [](const MapUnit& unit) {
                return unit.hasBaseUnit() ? unit.type().name : std::string();
            };
        }
        if (!hooks.setMapUnitPromotionsXp) {
            hooks.setMapUnitPromotionsXp = [](MapUnit& unit, int xp) {
                unit.promotions.XP = xp;
            };
        }
        if (!hooks.addMapUnitPromotion) {
            hooks.addMapUnitPromotion =
                [](MapUnit& unit, const std::string& promotionName, bool isFree) {
                    unit.promotions.addPromotion(promotionName, isFree);
                };
        }
        BaseUnit::setRuntimeHooks(std::move(hooks));
    }

    // 5. TileImprovement unit hooks
    {
        auto hooks = TileImprovement::getRuntimeHooks();
        if (!hooks.getUnitMatchingUniques) {
            hooks.getUnitMatchingUniques = [](const MapUnit& unit,
                                              UniqueType uniqueType,
                                              const GameContext& state,
                                              bool checkCivInfoUniques) {
                return unit.getMatchingUniques(uniqueType, state, checkCivInfoUniques);
            };
        }
        TileImprovement::setRuntimeHooks(std::move(hooks));
    }

    // 6. Tile unit hooks
    {
        auto hooks = tile::Tile::getRuntimeHooks();
        if (!hooks.cloneUnit) {
            hooks.cloneUnit = [](const MapUnit& unit) { return unit.cloneShared(); };
        }
        if (!hooks.getUnitCiv) {
            hooks.getUnitCiv = [](const MapUnit& unit) -> civilization::Civilization* {
                return unit.civ;
            };
        }
        if (!hooks.isUnitEmbarked) {
            hooks.isUnitEmbarked = [](const MapUnit& unit) { return unit.isEmbarked(); };
        }
        if (!hooks.getUnitState) {
            hooks.getUnitState = [](const MapUnit& unit) { return unit.cache.state; };
        }
        if (!hooks.setUnitCurrentTile) {
            hooks.setUnitCurrentTile = [](MapUnit& unit, tile::Tile& tile) {
                unit.currentTile = &tile;
            };
        }
        if (!hooks.getUnitOwnerName) {
            hooks.getUnitOwnerName = [](const MapUnit& unit) { return unit.owner; };
        }
        if (!hooks.assignUnitOwner) {
            hooks.assignUnitOwner = [](MapUnit& unit,
                                       civilization::Civilization& civInfo,
                                       bool updateCivInfoEntities) {
                unit.assignOwner(civInfo, updateCivInfoEntities);
            };
        }
        if (!hooks.setUnitTransients) {
            hooks.setUnitTransients = [](MapUnit& unit, const Ruleset& ruleset) {
                unit.setTransients(ruleset);
            };
        }
        if (!hooks.clearUnitPathfindingCache) {
            hooks.clearUnitPathfindingCache = [](MapUnit& unit) {
                unit.movement.clearPathfindingCache();
            };
        }
        if (!hooks.getUnitName) {
            hooks.getUnitName = [](const MapUnit& unit) { return unit.name; };
        }
        if (!hooks.getUnitTriggeredUniques) {
            hooks.getUnitTriggeredUniques =
                [](const MapUnit& unit,
                   UniqueType trigger,
                   const GameContext& state,
                   const std::function<bool(const Unique&)>& filter) {
                    return unit.getTriggeredUniques(trigger, state, filter);
                };
        }
        if (!hooks.serializeUnit) {
            hooks.serializeUnit = [](const MapUnit& unit) { return unit.toJson(); };
        }
        if (!hooks.deserializeUnit) {
            hooks.deserializeUnit = [](const nlohmann::json& j) {
                return MapUnit::fromJsonShared(j);
            };
        }
        tile::Tile::setRuntimeHooks(std::move(hooks));
    }

    // 7. TileMap unit hooks
    {
        auto hooks = TileMap::getRuntimeHooks();
        if (!hooks.assignUnitOwner) {
            hooks.assignUnitOwner = [](MapUnit& unit,
                                       civilization::Civilization& civInfo,
                                       bool updateCivInfo) {
                unit.assignOwner(civInfo, updateCivInfo);
            };
        }
        if (!hooks.setUnitOriginalOwner) {
            hooks.setUnitOriginalOwner = [](MapUnit& unit,
                                            const civilization::Civilization& civInfo) {
                unit.originalOwner = resolveCivId(currentMapUnitHooks(), civInfo);
            };
        }
        if (!hooks.setUnitCurrentTile) {
            hooks.setUnitCurrentTile = [](MapUnit& unit, tile::Tile& tile) {
                unit.currentTile = &tile;
            };
        }
        if (!hooks.setUnitCacheState) {
            hooks.setUnitCacheState = [](MapUnit& unit, const GameContext& state) {
                unit.cache.state = state;
            };
        }
        if (!hooks.canUnitMoveOnWater) {
            hooks.canUnitMoveOnWater = [](const MapUnit& unit) {
                return unit.cache.canMoveOnWater;
            };
        }
        if (!hooks.putUnitInTile) {
            hooks.putUnitInTile = [](const std::shared_ptr<MapUnit>& unit, tile::Tile& tile) {
                if (unit != nullptr) {
                    unit->putInTile(tile);
                }
            };
        }
        if (!hooks.resetUnitMovementToMax) {
            hooks.resetUnitMovementToMax = [](MapUnit& unit) {
                unit.currentMovement = static_cast<float>(unit.getMaxMovement());
            };
        }
        if (!hooks.addUnitMovementMemory) {
            hooks.addUnitMovementMemory = [](MapUnit& unit) { unit.addMovementMemory(); };
        }
        if (!hooks.addUnitPromotion) {
            hooks.addUnitPromotion =
                [](MapUnit& unit, const std::string& promotionName, bool isFree) {
                    unit.promotions.addPromotion(promotionName, isFree);
                };
        }
        if (!hooks.unitMatchesFilter) {
            hooks.unitMatchesFilter = [](const MapUnit& unit, std::string_view filter) {
                return unit.matchesFilter(filter);
            };
        }
        if (!hooks.unitHasResourceRequirementsPerTurn) {
            hooks.unitHasResourceRequirementsPerTurn = [](const MapUnit& unit) {
                return unit.getResourceRequirementsPerTurn().isNotEmpty();
            };
        }
        if (!hooks.getUnitOwner) {
            hooks.getUnitOwner = [](const MapUnit& unit) { return unit.owner; };
        }
        if (!hooks.removeUnitFromTile) {
            hooks.removeUnitFromTile = [](MapUnit& unit) { unit.removeFromTile(); };
        }
        if (!hooks.reassignUnitToCivilization) {
            hooks.reassignUnitToCivilization = [](MapUnit& unit,
                                                  civilization::Civilization& newCiv) {
                const auto unitHooks = currentMapUnitHooks();
                unit.owner = resolveCivId(unitHooks, newCiv);
                unit.civ = &newCiv;
                if (const Ruleset* rs = resolveRulesetFromCiv(unitHooks, newCiv)) {
                    unit.setTransients(*rs);
                }
            };
        }
        TileMap::setRuntimeHooks(std::move(hooks));
    }

    // 8. CarrierSlotMatcher hooks
    {
        auto hooks = CarrierSlotMatcher::getRuntimeHooks();
        if (!hooks.unitMatchesFilter) {
            hooks.unitMatchesFilter = [](const MapUnit& unit, const std::string& filter) {
                return unit.matchesFilter(filter);
            };
        }
        CarrierSlotMatcher::setRuntimeHooks(std::move(hooks));
    }

    // 9. MapVisualization hooks
    {
        auto hooks = MapVisualization::getRuntimeHooks();
        if (!hooks.getUnitCiv) {
            hooks.getUnitCiv = [](const MapUnit& unit) -> const civilization::Civilization* {
                return unit.civ;
            };
        }
        if (!hooks.getUnitMovementMemoryPositions) {
            hooks.getUnitMovementMemoryPositions = [](const MapUnit& unit) {
                std::vector<HexCoord> out;
                out.reserve(unit.movementMemories.size());
                for (const UnitMovementMemory& mem : unit.movementMemories) {
                    out.push_back(mem.position);
                }
                return out;
            };
        }
        if (!hooks.getUnitTilePosition) {
            hooks.getUnitTilePosition = [](const MapUnit& unit) {
                return unit.getTile().position;
            };
        }
        if (!hooks.isUnitVisibleTo) {
            hooks.isUnitVisibleTo = [](const MapUnit& unit,
                                       const civilization::Civilization& viewingCiv) {
                return unit.isVisibleTo(viewingCiv);
            };
        }
        MapVisualization::setRuntimeHooks(std::move(hooks));
    }
}

void MapUnit::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapUnitHooksMutex());
    mapUnitHooksSlot() = std::move(hooks);
}

MapUnit::RuntimeHooks MapUnit::getRuntimeHooks() {
    return currentMapUnitHooks();
}

void MapUnit::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapUnitHooksMutex());
    mapUnitHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// Stream & ADL JSON hooks
// ============================================================================

std::ostream& operator<<(std::ostream& os, const MapUnit::UnitMovementMemory& memory) {
    return os << memory.toString();
}

std::ostream& operator<<(std::ostream& os, const MapUnit& unit) {
    return os << unit.toString();
}

void to_json(nlohmann::json& j, const MapUnit::UnitStatus& status) {
    j = status.toJson();
}

void from_json(const nlohmann::json& j, MapUnit::UnitStatus& status) {
    status = MapUnit::UnitStatus::fromJson(j);
}

void to_json(nlohmann::json& j, const MapUnit::UnitMovementMemory& memory) {
    j = memory.toJson();
}

void from_json(const nlohmann::json& j, MapUnit::UnitMovementMemory& memory) {
    memory = MapUnit::UnitMovementMemory::fromJson(j);
}

void to_json(nlohmann::json& j, const MapUnit& unit) {
    j = unit.toJson();
}

void from_json(const nlohmann::json& j, MapUnit& unit) {
    unit.loadFromJson(j);
}

} // namespace unciv::logic::map::mapunit
