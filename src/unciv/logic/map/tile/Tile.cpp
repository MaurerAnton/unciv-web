#include "unciv/logic/map/tile/Tile.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/mapgenerator/MapResourceSetting.hpp"
#include "unciv/logic/map/tile/TileNormalizer.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/utils/CollectionExtensions.hpp"
#include "unciv/utils/DebugUtils.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace unciv::logic::map::tile {

namespace {

// Canonical string constants mirroring com.unciv.Constants and com.unciv.logic.MultiFilter.
constexpr std::string_view kConstUppercaseAll = "All";
constexpr std::string_view kConstLowercaseAll = "all";
constexpr std::string_view kConstImpassable = "Impassable";
constexpr std::string_view kConstCoastal = "Coastal";
constexpr std::string_view kConstRiver = "River";
constexpr std::string_view kConstForest = "Forest";
constexpr std::string_view kConstJungle = "Jungle";
constexpr std::string_view kConstFreshWater = "Fresh water";
constexpr std::string_view kConstFreshWaterFilter = "Fresh Water";
constexpr std::string_view kConstRepair = "Repair";

// U+23F3 hourglass glyph matching com.unciv.ui.components.fonts.Fonts.turn.
constexpr const char* kFontsTurnGlyph = "\xE2\x8F\xB3";

constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

std::mutex& tileHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Tile::RuntimeHooks& tileHooksSlot() {
    static Tile::RuntimeHooks hooks;
    return hooks;
}

Tile::RuntimeHooks currentTileHooks() {
    std::lock_guard<std::mutex> lock(tileHooksMutex());
    return tileHooksSlot();
}

void ensureTileRuntimeHooksOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { Tile::registerRuntimeHooks(); });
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

template <typename Fn>
auto runTimed(const Tile::RuntimeHooks& hooks, std::string_view spanName, Fn&& fn)
    -> decltype(fn()) {
    if (hooks.timeThis) {
        using ResultT = decltype(fn());
        if constexpr (std::is_void_v<ResultT>) {
            hooks.timeThis(spanName, [&]() { fn(); });
            return;
        } else {
            std::optional<ResultT> result;
            hooks.timeThis(spanName, [&]() { result.emplace(fn()); });
            return std::move(*result);
        }
    }
    const auto uniqueHooks = models::ruleset::unique::Unique::getRuntimeHooks();
    if (uniqueHooks.timeThis) {
        using ResultT = decltype(fn());
        if constexpr (std::is_void_v<ResultT>) {
            uniqueHooks.timeThis(spanName, [&]() { fn(); });
            return;
        } else {
            std::optional<ResultT> result;
            uniqueHooks.timeThis(spanName, [&]() { result.emplace(fn()); });
            return std::move(*result);
        }
    }
    return fn();
}

// --- Cross-layer RuntimeHooks helpers with graceful fallbacks ---

bool tileMapHasGameInfo(const Tile::RuntimeHooks& hooks, const TileMap& tileMap) {
    if (hooks.tileMapHasGameInfo) {
        return hooks.tileMapHasGameInfo(tileMap);
    }
    if (hooks.getTileMapGameInfo) {
        return hooks.getTileMapGameInfo(tileMap) != nullptr;
    }
    return false;
}

GameInfo* getTileMapGameInfo(const Tile::RuntimeHooks& hooks, const TileMap& tileMap) {
    if (hooks.getTileMapGameInfo) {
        return hooks.getTileMapGameInfo(tileMap);
    }
    return nullptr;
}

std::string getCivId(const Tile::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivId) {
        if (const auto id = ctxHooks.getCivId(&civ)) {
            return *id;
        }
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivId) {
        return triggerHooks.getCivId(&civ);
    }
    return {};
}

GameInfo* getCivGameInfo(const Tile::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

bool isCivSpectator(const Tile::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.isCivSpectator) {
        return hooks.isCivSpectator(civ);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivSpectator) {
        return triggerHooks.isCivSpectator(&civ);
    }
    return false;
}

models::metadata::PlayerType getCivPlayerType(const Tile::RuntimeHooks& hooks,
                                              const civilization::Civilization& civ) {
    if (hooks.getCivPlayerType) {
        return hooks.getCivPlayerType(civ);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivAI) {
        return triggerHooks.isCivAI(&civ) ? models::metadata::PlayerType::AI
                                          : models::metadata::PlayerType::Human;
    }
    return models::metadata::PlayerType::AI;
}

bool civKnowsCiv(const Tile::RuntimeHooks& hooks,
                 const civilization::Civilization& civ,
                 const civilization::Civilization& other) {
    if (hooks.civKnowsCiv) {
        return hooks.civKnowsCiv(civ, other);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.civKnowsCiv) {
        return triggerHooks.civKnowsCiv(&civ, &other);
    }
    return false;
}

bool isCivAtWarWith(const Tile::RuntimeHooks& hooks,
                    const civilization::Civilization& civ,
                    const civilization::Civilization& other) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivAtWarWith) {
        return triggerHooks.isCivAtWarWith(&civ, &other);
    }
    return false;
}

bool civIsTechResearched(const Tile::RuntimeHooks& hooks,
                         const civilization::Civilization& civ,
                         std::string_view techName) {
    if (hooks.civIsTechResearched) {
        return hooks.civIsTechResearched(civ, techName);
    }
    const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
    if (condHooks.civIsTechResearched) {
        return condHooks.civIsTechResearched(civ, techName);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isTechResearched) {
        return triggerHooks.isTechResearched(&civ, std::string(techName));
    }
    return false;
}

bool canCivSeeResource(const Tile::RuntimeHooks& hooks,
                       const civilization::Civilization& civ,
                       const models::ruleset::tile::TileResource* resource) {
    if (resource == nullptr) {
        return false;
    }
    if (hooks.canCivSeeResource) {
        return hooks.canCivSeeResource(civ, resource);
    }
    if (!resource->revealedBy.has_value()) {
        return true;
    }
    return civIsTechResearched(hooks, civ, *resource->revealedBy);
}

bool civMatchesFilter(const Tile::RuntimeHooks& hooks,
                      const civilization::Civilization& civ,
                      std::string_view filter,
                      const models::ruleset::unique::GameContext& state,
                      bool multiFilter) {
    if (hooks.civMatchesFilter) {
        return hooks.civMatchesFilter(civ, filter, state, multiFilter);
    }
    const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
    if (condHooks.civMatchesFilter) {
        return condHooks.civMatchesFilter(civ, filter, state);
    }
    return false;
}

std::vector<city::City*> getCivCities(const Tile::RuntimeHooks& hooks,
                                      const civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

int getCivResourceAmount(const Tile::RuntimeHooks& hooks,
                         const civilization::Civilization& civ,
                         const std::string& resourceName) {
    if (hooks.getCivResourceAmount) {
        return hooks.getCivResourceAmount(civ, resourceName);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivResourceAmount) {
        return ctxHooks.getCivResourceAmount(&civ, resourceName);
    }
    return 0;
}

void civGainStockpiledResource(const Tile::RuntimeHooks& hooks,
                               civilization::Civilization& civ,
                               const models::ruleset::tile::TileResource& resource,
                               int amount) {
    if (hooks.civGainStockpiledResource) {
        hooks.civGainStockpiledResource(civ, resource, amount);
        return;
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.civGainStockpiledResource) {
        triggerHooks.civGainStockpiledResource(&civ, &resource, amount);
    }
}

void updateCivResources(const Tile::RuntimeHooks& hooks, civilization::Civilization& civ) {
    if (hooks.updateCivResources) {
        hooks.updateCivResources(civ);
        return;
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.updateCivResources) {
        triggerHooks.updateCivResources(&civ);
    }
}

bool isCivAlive(const Tile::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.isCivAlive) {
        return hooks.isCivAlive(civ);
    }
    const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
    if (condHooks.isCivAlive) {
        return condHooks.isCivAlive(civ);
    }
    return true;
}

std::vector<mapunit::MapUnit*> getCivUnits(const Tile::RuntimeHooks& hooks,
                                           const civilization::Civilization& civ) {
    if (hooks.getCivUnits) {
        return hooks.getCivUnits(civ);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivUnits) {
        return triggerHooks.getCivUnits(&civ);
    }
    return {};
}

civilization::Civilization* getCityCiv(const Tile::RuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityCiv) {
        return triggerHooks.getCityCiv(&city);
    }
    return nullptr;
}

HexCoord getCityLocation(const Tile::RuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityLocation) {
        return hooks.getCityLocation(city);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityLocation) {
        const auto loc = triggerHooks.getCityLocation(&city);
        return HexCoord::of(loc.x, loc.y);
    }
    return HexCoord::Zero;
}

std::string getCityName(const Tile::RuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityName) {
        return triggerHooks.getCityName(&city);
    }
    return {};
}

civilization::Civilization* getUnitCiv(const Tile::RuntimeHooks& hooks,
                                       const mapunit::MapUnit& unit) {
    if (hooks.getUnitCiv) {
        return hooks.getUnitCiv(unit);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getUnitCiv) {
        return ctxHooks.getUnitCiv(&unit);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getUnitCiv) {
        return triggerHooks.getUnitCiv(&unit);
    }
    return nullptr;
}

std::string getUnitName(const Tile::RuntimeHooks& hooks, const mapunit::MapUnit& unit) {
    if (hooks.getUnitName) {
        return hooks.getUnitName(unit);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getUnitName) {
        return ctxHooks.getUnitName(&unit);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getUnitName) {
        return triggerHooks.getUnitName(&unit);
    }
    return {};
}

models::ruleset::unique::GameContext getUnitState(const Tile::RuntimeHooks& hooks,
                                                  const mapunit::MapUnit& unit,
                                                  const models::ruleset::unique::GameContext& fallback) {
    if (hooks.getUnitState) {
        return hooks.getUnitState(unit);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getUnitState) {
        return triggerHooks.getUnitState(&unit);
    }
    return fallback;
}

const models::ruleset::Ruleset* getGameInfoRuleset(const Tile::RuntimeHooks& hooks,
                                                   const GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoRuleset) {
        return condHooks.getGameInfoRuleset(gameInfo);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getGameInfoRuleset) {
        return triggerHooks.getGameInfoRuleset(&gameInfo);
    }
    return nullptr;
}

civilization::Civilization* getGameInfoCivilization(const Tile::RuntimeHooks& hooks,
                                                    GameInfo& gameInfo,
                                                    const std::string& civName) {
    if (hooks.getGameInfoCivilization) {
        return hooks.getGameInfoCivilization(gameInfo, civName);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivilizationOrNull) {
        return triggerHooks.getCivilizationOrNull(&gameInfo, civName);
    }
    return nullptr;
}

std::vector<civilization::Civilization*> getGameInfoCivilizations(const Tile::RuntimeHooks& hooks,
                                                                  const GameInfo& gameInfo) {
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(gameInfo);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivilizations) {
        return triggerHooks.getCivilizations(&gameInfo);
    }
    return {};
}

int getNeighborClockPosition(const Tile::RuntimeHooks& hooks,
                             const Tile& tile,
                             const Tile& otherTile) {
    if (tile.tileMap != nullptr && hooks.getNeighborTileClockPosition) {
        return hooks.getNeighborTileClockPosition(*tile.tileMap, tile, otherTile);
    }
    if (const auto clockPos = tile.position.clockPositionTo(otherTile.position)) {
        return *clockPos;
    }
    return -1;
}

// --- JSON parsing helpers ---

std::string parseJsonString(const nlohmann::json& elem) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(elem);
    if (unwrapped.is_string()) {
        return unciv::json::internString(unwrapped.get_ref<const std::string&>());
    }
    return {};
}

std::optional<std::string> parseOptionalJsonString(const nlohmann::json& elem) {
    if (elem.is_null()) {
        return std::nullopt;
    }
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(elem);
    if (unwrapped.is_null()) {
        return std::nullopt;
    }
    if (unwrapped.is_string()) {
        return unciv::json::internString(unwrapped.get_ref<const std::string&>());
    }
    return std::nullopt;
}

int parseJsonInt(const nlohmann::json& elem, int fallback) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(elem);
    if (unwrapped.is_number_integer()) {
        return unwrapped.get<int>();
    }
    if (unwrapped.is_number_unsigned()) {
        return static_cast<int>(unwrapped.get<std::uint64_t>());
    }
    if (unwrapped.is_number_float()) {
        return static_cast<int>(unwrapped.get<double>());
    }
    if (unwrapped.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(unwrapped.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    return fallback;
}

bool parseJsonBool(const nlohmann::json& elem, bool fallback) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(elem);
    if (unwrapped.is_boolean()) {
        return unwrapped.get<bool>();
    }
    if (unwrapped.is_string()) {
        const std::string lower = gdx::str::toLower(unwrapped.get_ref<const std::string&>());
        if (lower == "true") {
            return true;
        }
        if (lower == "false") {
            return false;
        }
    }
    if (unwrapped.is_number()) {
        return unwrapped.get<double>() != 0.0;
    }
    return fallback;
}

} // namespace

// --- TerrainListData ---

const TerrainListData& TerrainListData::empty() {
    static const TerrainListData kEmpty{};
    return kEmpty;
}

std::shared_ptr<const TerrainListData> TerrainListData::emptyPtr() {
    static const std::shared_ptr<const TerrainListData> kEmptyPtr =
        std::make_shared<const TerrainListData>();
    return kEmptyPtr;
}

// --- Tile::ImprovementQueueEntry ---

std::string Tile::ImprovementQueueEntry::toString() const {
    return improvement + ": " + std::to_string(turnsToImprovement_) + kFontsTurnGlyph;
}

bool Tile::ImprovementQueueEntry::countDown() noexcept {
    turnsToImprovement_ = std::max(0, turnsToImprovement_ - 1);
    return turnsToImprovement_ > 0;
}

Tile::ImprovementQueueEntry Tile::ImprovementQueueEntry::clone() const {
    return ImprovementQueueEntry(improvement, turnsToImprovement_);
}

nlohmann::json Tile::ImprovementQueueEntry::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (!improvement.empty()) {
        obj["improvement"] = improvement;
    }
    if (turnsToImprovement_ != 0) {
        obj["turnsToImprovement"] = turnsToImprovement_;
    }
    return obj;
}

Tile::ImprovementQueueEntry Tile::ImprovementQueueEntry::fromJson(const nlohmann::json& j) {
    if (!j.is_object()) {
        return ImprovementQueueEntry();
    }
    std::string imp;
    if (j.contains("improvement")) {
        imp = parseJsonString(j.at("improvement"));
    }
    int turns = 0;
    if (j.contains("turnsToImprovement")) {
        turns = parseJsonInt(j.at("turnsToImprovement"), 0);
    }
    return ImprovementQueueEntry(std::move(imp), turns);
}

// --- Tile lifecycle ---

Tile::Tile()
    : improvementFunctions(*this),
      stats(*this),
      cachedTerrainData_(TerrainListData::emptyPtr()) {
    ensureTileRuntimeHooksOnce();
}

Tile::Tile(const Tile& other)
    : TileInterface<Tile>(other),
      militaryUnit(other.militaryUnit),
      civilianUnit(other.civilianUnit),
      airUnits(other.airUnits),
      position(other.position),
      baseTerrain(other.baseTerrain),
      terrainFeatures(other.terrainFeatures),
      naturalWonder(other.naturalWonder),
      resource(other.resource),
      resourceAmount(other.resourceAmount),
      improvement(other.improvement),
      improvementIsPillaged(other.improvementIsPillaged),
      improvementQueue(other.improvementQueue),
      roadStatus(other.roadStatus),
      roadIsPillaged(other.roadIsPillaged),
      hasBottomRightRiver(other.hasBottomRightRiver),
      hasBottomRiver(other.hasBottomRiver),
      hasBottomLeftRiver(other.hasBottomLeftRiver),
      history(other.history),
      tileMap(other.tileMap),
      zeroBasedIndex(other.zeroBasedIndex),
      ruleset(other.ruleset),
      improvementFunctions(*this),
      stats(*this),
      owningCity(other.owningCity),
      isLand(other.isLand),
      isWater(other.isWater),
      isOcean(other.isOcean),
      unitHeight(other.unitHeight),
      tileHeight(other.tileHeight),
      terrainFeatureObjects(other.terrainFeatureObjects),
      allTerrains(other.allTerrains),
      lastTerrain(other.lastTerrain),
      humidity(other.humidity),
      temperature(other.temperature),
      hasVegetation(other.hasVegetation),
      stateThisTile(other.stateThisTile),
      exploredBy_(other.exploredBy_),
      roadOwner_(other.roadOwner_),
      continent_(other.continent_),
      roadOwnerObject_(other.roadOwnerObject_),
      isCityCenterInternal_(other.isCityCenterInternal_),
      baseTerrainObject_(other.baseTerrainObject_),
      cachedTerrainData_(other.cachedTerrainData_ ? other.cachedTerrainData_
                                                  : TerrainListData::emptyPtr()),
      tileResourceCache_(nullptr),
      tileImprovementCache_(nullptr),
      isAdjacentToRiver_(other.isAdjacentToRiver_),
      isAdjacentToRiverKnown_(other.isAdjacentToRiverKnown_) {
    if (stateThisTile.tile == &other) {
        stateThisTile.tile = this;
        stateThisTile.invalidateCache();
    }
}

Tile& Tile::operator=(const Tile& other) {
    if (this == &other) {
        return *this;
    }
    militaryUnit = other.militaryUnit;
    civilianUnit = other.civilianUnit;
    airUnits = other.airUnits;
    position = other.position;
    baseTerrain = other.baseTerrain;
    terrainFeatures = other.terrainFeatures;
    naturalWonder = other.naturalWonder;
    resource = other.resource;
    resourceAmount = other.resourceAmount;
    improvement = other.improvement;
    improvementIsPillaged = other.improvementIsPillaged;
    improvementQueue = other.improvementQueue;
    roadStatus = other.roadStatus;
    roadIsPillaged = other.roadIsPillaged;
    hasBottomRightRiver = other.hasBottomRightRiver;
    hasBottomRiver = other.hasBottomRiver;
    hasBottomLeftRiver = other.hasBottomLeftRiver;
    history = other.history;
    tileMap = other.tileMap;
    zeroBasedIndex = other.zeroBasedIndex;
    ruleset = other.ruleset;
    owningCity = other.owningCity;
    isLand = other.isLand;
    isWater = other.isWater;
    isOcean = other.isOcean;
    unitHeight = other.unitHeight;
    tileHeight = other.tileHeight;
    terrainFeatureObjects = other.terrainFeatureObjects;
    allTerrains = other.allTerrains;
    lastTerrain = other.lastTerrain;
    humidity = other.humidity;
    temperature = other.temperature;
    hasVegetation = other.hasVegetation;
    stateThisTile = other.stateThisTile;
    if (stateThisTile.tile == &other) {
        stateThisTile.tile = this;
        stateThisTile.invalidateCache();
    }
    exploredBy_ = other.exploredBy_;
    roadOwner_ = other.roadOwner_;
    continent_ = other.continent_;
    roadOwnerObject_ = other.roadOwnerObject_;
    isCityCenterInternal_ = other.isCityCenterInternal_;
    baseTerrainObject_ = other.baseTerrainObject_;
    cachedTerrainData_ =
        other.cachedTerrainData_ ? other.cachedTerrainData_ : TerrainListData::emptyPtr();
    neighborsCache_.reset();
    isAdjacentToCoastCache_.reset();
    tileResourceCache_ = nullptr;
    tileImprovementCache_ = nullptr;
    isAdjacentToRiver_ = other.isAdjacentToRiver_;
    isAdjacentToRiverKnown_ = other.isAdjacentToRiverKnown_;
    stats.invalidateCache();
    return *this;
}

Tile::Tile(Tile&& other) noexcept
    : TileInterface<Tile>(std::move(other)),
      militaryUnit(std::move(other.militaryUnit)),
      civilianUnit(std::move(other.civilianUnit)),
      airUnits(std::move(other.airUnits)),
      position(other.position),
      baseTerrain(std::move(other.baseTerrain)),
      terrainFeatures(std::move(other.terrainFeatures)),
      naturalWonder(std::move(other.naturalWonder)),
      resource(std::move(other.resource)),
      resourceAmount(other.resourceAmount),
      improvement(std::move(other.improvement)),
      improvementIsPillaged(other.improvementIsPillaged),
      improvementQueue(std::move(other.improvementQueue)),
      roadStatus(other.roadStatus),
      roadIsPillaged(other.roadIsPillaged),
      hasBottomRightRiver(other.hasBottomRightRiver),
      hasBottomRiver(other.hasBottomRiver),
      hasBottomLeftRiver(other.hasBottomLeftRiver),
      history(std::move(other.history)),
      tileMap(other.tileMap),
      zeroBasedIndex(other.zeroBasedIndex),
      ruleset(other.ruleset),
      improvementFunctions(*this),
      stats(*this),
      owningCity(other.owningCity),
      isLand(other.isLand),
      isWater(other.isWater),
      isOcean(other.isOcean),
      unitHeight(other.unitHeight),
      tileHeight(other.tileHeight),
      terrainFeatureObjects(std::move(other.terrainFeatureObjects)),
      allTerrains(std::move(other.allTerrains)),
      lastTerrain(other.lastTerrain),
      humidity(other.humidity),
      temperature(other.temperature),
      hasVegetation(other.hasVegetation),
      stateThisTile(std::move(other.stateThisTile)),
      exploredBy_(std::move(other.exploredBy_)),
      roadOwner_(std::move(other.roadOwner_)),
      continent_(other.continent_),
      roadOwnerObject_(other.roadOwnerObject_),
      isCityCenterInternal_(other.isCityCenterInternal_),
      baseTerrainObject_(other.baseTerrainObject_),
      cachedTerrainData_(other.cachedTerrainData_ ? std::move(other.cachedTerrainData_)
                                                  : TerrainListData::emptyPtr()),
      tileResourceCache_(nullptr),
      tileImprovementCache_(nullptr),
      isAdjacentToRiver_(other.isAdjacentToRiver_),
      isAdjacentToRiverKnown_(other.isAdjacentToRiverKnown_) {
    if (stateThisTile.tile == &other) {
        stateThisTile.tile = this;
        stateThisTile.invalidateCache();
    }
    other.cachedTerrainData_ = TerrainListData::emptyPtr();
}

Tile& Tile::operator=(Tile&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    militaryUnit = std::move(other.militaryUnit);
    civilianUnit = std::move(other.civilianUnit);
    airUnits = std::move(other.airUnits);
    position = other.position;
    baseTerrain = std::move(other.baseTerrain);
    terrainFeatures = std::move(other.terrainFeatures);
    naturalWonder = std::move(other.naturalWonder);
    resource = std::move(other.resource);
    resourceAmount = other.resourceAmount;
    improvement = std::move(other.improvement);
    improvementIsPillaged = other.improvementIsPillaged;
    improvementQueue = std::move(other.improvementQueue);
    roadStatus = other.roadStatus;
    roadIsPillaged = other.roadIsPillaged;
    hasBottomRightRiver = other.hasBottomRightRiver;
    hasBottomRiver = other.hasBottomRiver;
    hasBottomLeftRiver = other.hasBottomLeftRiver;
    history = std::move(other.history);
    tileMap = other.tileMap;
    zeroBasedIndex = other.zeroBasedIndex;
    ruleset = other.ruleset;
    owningCity = other.owningCity;
    isLand = other.isLand;
    isWater = other.isWater;
    isOcean = other.isOcean;
    unitHeight = other.unitHeight;
    tileHeight = other.tileHeight;
    terrainFeatureObjects = std::move(other.terrainFeatureObjects);
    allTerrains = std::move(other.allTerrains);
    lastTerrain = other.lastTerrain;
    humidity = other.humidity;
    temperature = other.temperature;
    hasVegetation = other.hasVegetation;
    stateThisTile = std::move(other.stateThisTile);
    if (stateThisTile.tile == &other) {
        stateThisTile.tile = this;
        stateThisTile.invalidateCache();
    }
    exploredBy_ = std::move(other.exploredBy_);
    roadOwner_ = std::move(other.roadOwner_);
    continent_ = other.continent_;
    roadOwnerObject_ = other.roadOwnerObject_;
    isCityCenterInternal_ = other.isCityCenterInternal_;
    baseTerrainObject_ = other.baseTerrainObject_;
    cachedTerrainData_ =
        other.cachedTerrainData_ ? std::move(other.cachedTerrainData_) : TerrainListData::emptyPtr();
    other.cachedTerrainData_ = TerrainListData::emptyPtr();
    neighborsCache_.reset();
    isAdjacentToCoastCache_.reset();
    tileResourceCache_ = nullptr;
    tileImprovementCache_ = nullptr;
    isAdjacentToRiver_ = other.isAdjacentToRiver_;
    isAdjacentToRiverKnown_ = other.isAdjacentToRiverKnown_;
    stats.invalidateCache();
    return *this;
}

Tile::~Tile() = default;

// --- Derived & cached property accessors ---

const std::vector<Tile*>& Tile::neighbors() const {
    if (!neighborsCache_.has_value()) {
        if (!isTilemapInitialized()) {
            neighborsCache_.emplace();
        } else {
            neighborsCache_ = getTilesAtDistance(1);
        }
    }
    return *neighborsCache_;
}

std::vector<Tile*> Tile::getNeighbors() const {
    return neighbors();
}

void Tile::invalidateNeighborsCache() const noexcept {
    neighborsCache_.reset();
    isAdjacentToCoastCache_.reset();
}

const TerrainListData& Tile::cachedTerrainData() const noexcept {
    return cachedTerrainData_ ? *cachedTerrainData_ : TerrainListData::empty();
}

const models::ruleset::tile::TileResource* Tile::getTileResource() const {
    if (!resource.has_value()) {
        tileResourceCache_ = nullptr;
        return nullptr;
    }
    if (tileResourceCache_ != nullptr && tileResourceCache_->name == *resource) {
        return tileResourceCache_;
    }
    if (ruleset != nullptr) {
        tileResourceCache_ = ruleset->tileResources.getPtr(*resource);
    } else {
        tileResourceCache_ = nullptr;
    }
    return tileResourceCache_;
}

void Tile::setTileResourceObject(const models::ruleset::tile::TileResource* value) {
    if (value == nullptr) {
        resource = std::nullopt;
        tileResourceCache_ = nullptr;
    } else {
        resource = value->name;
        tileResourceCache_ = value;
    }
}

void Tile::clearTileResource() noexcept {
    resource = std::nullopt;
    tileResourceCache_ = nullptr;
}

const models::ruleset::tile::TileImprovement* Tile::getTileImprovement() const {
    if (!improvement.has_value()) {
        tileImprovementCache_ = nullptr;
        return nullptr;
    }
    if (tileImprovementCache_ != nullptr && tileImprovementCache_->name == *improvement) {
        return tileImprovementCache_;
    }
    if (ruleset != nullptr) {
        tileImprovementCache_ = ruleset->tileImprovements.getPtr(*improvement);
    } else {
        tileImprovementCache_ = nullptr;
    }
    return tileImprovementCache_;
}

std::optional<std::string> Tile::getImprovementInProgress() const {
    if (improvementQueue.empty()) {
        return std::nullopt;
    }
    return improvementQueue.front().improvement;
}

int Tile::getTurnsToImprovement() const noexcept {
    if (improvementQueue.empty()) {
        return 0;
    }
    return improvementQueue.front().getTurnsToImprovement();
}

// --- Pure / readonly queries ---

Tile Tile::clone(bool addUnits) const {
    const RuntimeHooks hooks = currentTileHooks();
    Tile toReturn;
    toReturn.tileMap = tileMap;
    toReturn.ruleset = ruleset;
    toReturn.isCityCenterInternal_ = isCityCenterInternal_;
    toReturn.owningCity = owningCity;
    toReturn.baseTerrainObject_ = baseTerrainObject_;
    toReturn.isLand = isLand;
    toReturn.isWater = isWater;
    toReturn.isOcean = isOcean;
    if (addUnits && hooks.cloneUnit) {
        if (militaryUnit != nullptr) {
            toReturn.militaryUnit = hooks.cloneUnit(*militaryUnit);
        }
        if (civilianUnit != nullptr) {
            toReturn.civilianUnit = hooks.cloneUnit(*civilianUnit);
        }
        toReturn.airUnits.reserve(airUnits.size());
        for (const auto& airUnit : airUnits) {
            if (airUnit != nullptr) {
                toReturn.airUnits.push_back(hooks.cloneUnit(*airUnit));
            }
        }
    }
    toReturn.position = position;
    toReturn.baseTerrain = baseTerrain;
    toReturn.terrainFeatures = terrainFeatures;
    toReturn.terrainFeatureObjects = terrainFeatureObjects;
    toReturn.allTerrains = allTerrains;
    toReturn.lastTerrain = lastTerrain;
    toReturn.cachedTerrainData_ =
        cachedTerrainData_ ? cachedTerrainData_ : TerrainListData::emptyPtr();
    toReturn.unitHeight = unitHeight;
    toReturn.tileHeight = tileHeight;
    toReturn.naturalWonder = naturalWonder;
    toReturn.resource = resource;
    toReturn.resourceAmount = resourceAmount;
    toReturn.improvement = improvement;
    toReturn.improvementQueue.reserve(improvementQueue.size());
    for (const ImprovementQueueEntry& entry : improvementQueue) {
        toReturn.improvementQueue.push_back(entry.clone());
    }
    toReturn.improvementIsPillaged = improvementIsPillaged;
    toReturn.roadStatus = roadStatus;
    toReturn.roadIsPillaged = roadIsPillaged;
    toReturn.roadOwner_ = roadOwner_;
    toReturn.hasBottomLeftRiver = hasBottomLeftRiver;
    toReturn.hasBottomRightRiver = hasBottomRightRiver;
    toReturn.hasBottomRiver = hasBottomRiver;
    toReturn.continent_ = continent_;
    toReturn.exploredBy_ = exploredBy_;
    toReturn.history = history.clone();
    // Clear transient ruleset pointer caches so cloned tiles re-resolve lazily
    // against their current ruleset without risking dangling pointers after re-transienting.
    toReturn.tileResourceCache_ = nullptr;
    toReturn.tileImprovementCache_ = nullptr;
    return toReturn;
}

const models::ruleset::tile::Terrain* Tile::getHillTerrain() const {
    const models::ruleset::tile::Terrain& base = getBaseTerrain();
    if (base.isHill()) {
        return &base;
    }
    for (const models::ruleset::tile::Terrain* feature : terrainFeatureObjects) {
        if (feature != nullptr && feature->isHill()) {
            return feature;
        }
    }
    return nullptr;
}

bool Tile::isHill() const {
    return getHillTerrain() != nullptr;
}

std::vector<mapunit::MapUnit*> Tile::getUnits() const {
    if (militaryUnit == nullptr && civilianUnit == nullptr && airUnits.empty()) {
        return {};
    }
    std::vector<mapunit::MapUnit*> result;
    result.reserve(2 + airUnits.size());
    if (militaryUnit != nullptr) {
        result.push_back(militaryUnit.get());
    }
    if (civilianUnit != nullptr) {
        result.push_back(civilianUnit.get());
    }
    for (const auto& airUnit : airUnits) {
        if (airUnit != nullptr) {
            result.push_back(airUnit.get());
        }
    }
    return result;
}

std::vector<std::shared_ptr<mapunit::MapUnit>> Tile::getUnitsShared() const {
    if (militaryUnit == nullptr && civilianUnit == nullptr && airUnits.empty()) {
        return {};
    }
    std::vector<std::shared_ptr<mapunit::MapUnit>> result;
    result.reserve(2 + airUnits.size());
    if (militaryUnit != nullptr) {
        result.push_back(militaryUnit);
    }
    if (civilianUnit != nullptr) {
        result.push_back(civilianUnit);
    }
    for (const auto& airUnit : airUnits) {
        if (airUnit != nullptr) {
            result.push_back(airUnit);
        }
    }
    return result;
}

mapunit::MapUnit* Tile::getFirstUnit() const noexcept {
    if (militaryUnit != nullptr) {
        return militaryUnit.get();
    }
    if (civilianUnit != nullptr) {
        return civilianUnit.get();
    }
    if (!airUnits.empty()) {
        return airUnits.front().get();
    }
    return nullptr;
}

const models::ruleset::tile::Terrain& Tile::getNaturalWonder() const {
    if (!naturalWonder.has_value()) {
        throw std::runtime_error("No natural wonder exists for this tile!");
    }
    if (ruleset == nullptr) {
        throw std::runtime_error("Ruleset is not initialized for tile with natural wonder " +
                                 *naturalWonder);
    }
    const models::ruleset::tile::Terrain* wonder = ruleset->terrains.getPtr(*naturalWonder);
    if (wonder == nullptr) {
        throw std::runtime_error("Natural wonder terrain does not exist in ruleset: " +
                                 *naturalWonder);
    }
    return *wonder;
}

bool Tile::isVisible(const civilization::Civilization& player) const {
    if (utils::DebugUtils::VISIBLE_MAP) {
        return true;
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.civViewableTilesContains) {
        return hooks.civViewableTilesContains(player, *this);
    }
    return false;
}

bool Tile::isExplored(const civilization::Civilization& player) const {
    const RuntimeHooks hooks = currentTileHooks();
    if (utils::DebugUtils::VISIBLE_MAP || isCivSpectator(hooks, player)) {
        return true;
    }
    return exploredBy_.contains(getCivId(hooks, player));
}

bool Tile::isImpassible() const noexcept {
    return lastTerrain != nullptr && lastTerrain->impassable;
}

bool Tile::isBarbarianEncampment() const {
    const models::ruleset::tile::TileImprovement* imp = getTileImprovement();
    return imp != nullptr && imp->isBarbarianCampEquivalent(stateThisTile);
}

const models::ruleset::tile::TileImprovement* Tile::getTileImprovementInProgress() const {
    if (improvementQueue.empty() || ruleset == nullptr) {
        return nullptr;
    }
    return ruleset->tileImprovements.getPtr(improvementQueue.front().improvement);
}

std::optional<std::string> Tile::getUnpillagedImprovement() const {
    if (improvementIsPillaged) {
        return std::nullopt;
    }
    return improvement;
}

const models::ruleset::tile::TileImprovement* Tile::getUnpillagedTileImprovement() const {
    if (improvementIsPillaged) {
        return nullptr;
    }
    return getTileImprovement();
}

const models::ruleset::tile::TileImprovement* Tile::getRoadTileImprovement() const {
    if (roadStatus == RoadStatus::None || ruleset == nullptr) {
        return nullptr;
    }
    return ruleset->tileImprovements.getPtr(RoadStatusUtil::name(roadStatus));
}

RoadStatus Tile::getUnpillagedRoad() const noexcept {
    return roadIsPillaged ? RoadStatus::None : roadStatus;
}

const models::ruleset::tile::TileImprovement* Tile::getUnpillagedRoadImprovement() const {
    return roadIsPillaged ? nullptr : getRoadTileImprovement();
}

const models::ruleset::tile::TileImprovement* Tile::getImprovementToPillage() const {
    if (canPillageTileImprovement()) {
        return getTileImprovement();
    }
    if (canPillageRoad()) {
        return getRoadTileImprovement();
    }
    return nullptr;
}

std::optional<std::string> Tile::getImprovementToPillageName() const {
    if (canPillageTileImprovement()) {
        return improvement;
    }
    if (canPillageRoad()) {
        return RoadStatusUtil::name(roadStatus);
    }
    return std::nullopt;
}

const models::ruleset::tile::TileImprovement* Tile::getImprovementToRepair() const {
    if (improvement.has_value() && improvementIsPillaged) {
        return getTileImprovement();
    }
    if (roadStatus != RoadStatus::None && roadIsPillaged) {
        return getRoadTileImprovement();
    }
    return nullptr;
}

bool Tile::canPillageTile() const {
    return canPillageTileImprovement() || canPillageRoad();
}

bool Tile::canPillageTileImprovement() const {
    const models::ruleset::tile::TileImprovement* imp = getTileImprovement();
    if (imp == nullptr) {
        return false;
    }
    return !improvementIsPillaged &&
           !imp->hasUnique(models::ruleset::unique::UniqueType::Unpillagable) &&
           !imp->hasUnique(models::ruleset::unique::UniqueType::Irremovable);
}

bool Tile::canPillageRoad() const {
    if (roadStatus == RoadStatus::None || roadIsPillaged) {
        return false;
    }
    const models::ruleset::tile::TileImprovement* roadImp = getRoadTileImprovement();
    if (roadImp == nullptr) {
        return false;
    }
    return !roadImp->hasUnique(models::ruleset::unique::UniqueType::Unpillagable) &&
           !roadImp->hasUnique(models::ruleset::unique::UniqueType::Irremovable);
}

std::optional<std::string> Tile::getShownImprovement(
    const civilization::Civilization* viewingCiv) const {
    const RuntimeHooks hooks = currentTileHooks();
    if (viewingCiv == nullptr ||
        getCivPlayerType(hooks, *viewingCiv) == models::metadata::PlayerType::AI ||
        isCivSpectator(hooks, *viewingCiv)) {
        return improvement;
    }
    if (hooks.getCivLastSeenImprovement) {
        return hooks.getCivLastSeenImprovement(*viewingCiv, position);
    }
    return std::nullopt;
}

bool Tile::hasFalloutEquivalent() const {
    if (ruleset == nullptr) {
        return false;
    }
    for (const std::string& feature : terrainFeatures) {
        const models::ruleset::tile::Terrain* terrain = ruleset->terrains.getPtr(feature);
        if (terrain != nullptr &&
            terrain->hasUnique(models::ruleset::unique::UniqueType::NullifyYields)) {
            return true;
        }
    }
    return false;
}

const models::ruleset::tile::Terrain& Tile::getBaseTerrain() const {
    if (baseTerrainObject_ == nullptr) {
        throw std::logic_error("Tile baseTerrainObject has not been initialized!");
    }
    return *baseTerrainObject_;
}

civilization::Civilization* Tile::getOwner() const {
    const city::City* city = getCity();
    if (city == nullptr) {
        return nullptr;
    }
    const RuntimeHooks hooks = currentTileHooks();
    return getCityCiv(hooks, *city);
}

civilization::Civilization* Tile::getRoadOwner() const {
    return roadOwnerObject_ != nullptr ? roadOwnerObject_ : getOwner();
}

bool Tile::isFriendlyTerritory(const civilization::Civilization& civInfo) const {
    const civilization::Civilization* tileOwner = getOwner();
    if (tileOwner == nullptr) {
        return false;
    }
    if (tileOwner == &civInfo) {
        return true;
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (!civKnowsCiv(hooks, civInfo, *tileOwner)) {
        return false;
    }
    if (hooks.isDiplomacyFriendlyTerritory) {
        return hooks.isDiplomacyFriendlyTerritory(*tileOwner, civInfo);
    }
    return false;
}

bool Tile::isEnemyTerritory(const civilization::Civilization& civInfo) const {
    const civilization::Civilization* tileOwner = getOwner();
    if (tileOwner == nullptr) {
        return false;
    }
    const RuntimeHooks hooks = currentTileHooks();
    return isCivAtWarWith(hooks, civInfo, *tileOwner);
}

bool Tile::isRoughTerrain() const {
    return std::any_of(allTerrains.begin(),
                       allTerrains.end(),
                       [](const models::ruleset::tile::Terrain* terrain) {
                           return terrain != nullptr && terrain->isRough();
                       });
}

bool Tile::terrainHasUnique(models::ruleset::unique::UniqueType uniqueType) const {
    return terrainHasUnique(uniqueType, stateThisTile);
}

bool Tile::terrainHasUnique(models::ruleset::unique::UniqueType uniqueType,
                            const models::ruleset::unique::GameContext& state) const {
    return cachedTerrainData().uniques.hasMatchingUnique(uniqueType, state);
}

std::vector<const models::ruleset::unique::Unique*> Tile::getTerrainMatchingUniques(
    models::ruleset::unique::UniqueType uniqueType) const {
    return getTerrainMatchingUniques(uniqueType, stateThisTile);
}

std::vector<const models::ruleset::unique::Unique*> Tile::getTerrainMatchingUniques(
    models::ruleset::unique::UniqueType uniqueType,
    const models::ruleset::unique::GameContext& gameContext) const {
    return cachedTerrainData().uniques.getMatchingUniques(uniqueType, gameContext);
}

std::vector<const models::ruleset::unique::Unique*> Tile::getMatchingUniques(
    models::ruleset::unique::UniqueType uniqueType) const {
    return getMatchingUniques(uniqueType, stateThisTile);
}

std::vector<const models::ruleset::unique::Unique*> Tile::getMatchingUniques(
    models::ruleset::unique::UniqueType uniqueType,
    const models::ruleset::unique::GameContext& gameContext) const {
    auto uniques = getTerrainMatchingUniques(uniqueType, gameContext);
    if (const models::ruleset::tile::TileImprovement* imp = getUnpillagedTileImprovement()) {
        auto impUniques = imp->getMatchingUniques(uniqueType, gameContext);
        uniques.insert(uniques.end(), impUniques.begin(), impUniques.end());
    }
    if (const models::ruleset::tile::TileResource* res = getTileResource()) {
        auto resUniques = res->getMatchingUniques(uniqueType, gameContext);
        uniques.insert(uniques.end(), resUniques.begin(), resUniques.end());
    }
    return uniques;
}

city::City* Tile::getWorkingCity() const {
    const civilization::Civilization* civInfo = getOwner();
    if (civInfo == nullptr) {
        return nullptr;
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (!hooks.isCityWorkingTile) {
        return nullptr;
    }
    if (owningCity != nullptr && hooks.isCityWorkingTile(*owningCity, *this)) {
        return owningCity; // Common case
    }
    for (city::City* city : getCivCities(hooks, *civInfo)) {
        if (city != nullptr && city != owningCity && hooks.isCityWorkingTile(*city, *this)) {
            return city;
        }
    }
    return nullptr;
}

bool Tile::isBlockaded() const {
    const civilization::Civilization* owner = getOwner();
    if (owner == nullptr) {
        return false;
    }
    const RuntimeHooks hooks = currentTileHooks();

    if (militaryUnit != nullptr) {
        const civilization::Civilization* unitCiv = getUnitCiv(hooks, *militaryUnit);
        if (unitCiv == nullptr || unitCiv == owner) {
            return false; // Own unit unblocks tile
        }
        return isCivAtWarWith(hooks, *unitCiv, *owner); // Enemy blocks, neutral unblocks
    }
    if (isLand) {
        // Only water tiles are blockaded if empty
        return false;
    }

    // For water tiles, enemy military naval units blockade all adjacent water tiles
    for (const Tile* neighbor : neighbors()) {
        if (neighbor == nullptr || !neighbor->isWater) {
            continue;
        }
        if (neighbor->militaryUnit == nullptr) {
            continue;
        }
        const civilization::Civilization* neighborCiv = getUnitCiv(hooks, *neighbor->militaryUnit);
        const bool embarked = hooks.isUnitEmbarked && hooks.isUnitEmbarked(*neighbor->militaryUnit);
        // Embarked units do not blockade adjacent tiles
        if (neighborCiv != nullptr && isCivAtWarWith(hooks, *neighborCiv, *owner) && !embarked) {
            return true;
        }
    }
    return false;
}

bool Tile::isWorked() const {
    return getWorkingCity() != nullptr;
}

bool Tile::providesYield() const {
    if (getCity() == nullptr) {
        return false;
    }
    if (isCityCenter() || isWorked()) {
        return true;
    }
    if (const models::ruleset::tile::TileImprovement* imp = getUnpillagedTileImprovement();
        imp != nullptr &&
        imp->hasUnique(models::ruleset::unique::UniqueType::TileProvidesYieldWithoutPopulation,
                       stateThisTile)) {
        return true;
    }
    return terrainHasUnique(
        models::ruleset::unique::UniqueType::TileProvidesYieldWithoutPopulation);
}

bool Tile::isLocked() const {
    const city::City* workingCity = getWorkingCity();
    if (workingCity == nullptr) {
        return false;
    }
    const RuntimeHooks hooks = currentTileHooks();
    return hooks.cityLockedTilesContains && hooks.cityLockedTilesContains(*workingCity, position);
}

bool Tile::providesResources(const civilization::Civilization& civInfo) const {
    const RuntimeHooks hooks = currentTileHooks();
    const models::ruleset::tile::TileResource* res = getTileResource();
    if (!canCivSeeResource(hooks, civInfo, res)) {
        return false;
    }
    if (isCityCenter()) {
        const auto& possibleImprovements = res->getImprovements();
        if (possibleImprovements.empty()) {
            return true;
        }
        // Per Civ V, resources under city tiles require a worker-buildable improvement with researched tech
        if (ruleset == nullptr) {
            return false;
        }
        for (const std::string& impName : possibleImprovements) {
            const models::ruleset::tile::TileImprovement* imp =
                ruleset->tileImprovements.getPtr(impName);
            if (imp != nullptr && imp->turnsToBuild != -1 &&
                (!imp->techRequired.has_value() ||
                 civIsTechResearched(hooks, civInfo, *imp->techRequired))) {
                return true;
            }
        }
        return false;
    }

    const models::ruleset::tile::TileImprovement* imp = getUnpillagedTileImprovement();
    if (imp != nullptr && res->getImprovements().contains(imp->name) &&
        (!imp->techRequired.has_value() ||
         civIsTechResearched(hooks, civInfo, *imp->techRequired))) {
        return true;
    }

    return res->resourceType == models::ruleset::tile::ResourceType::Strategic &&
           imp != nullptr &&
           imp->isGreatImprovement();
}

bool Tile::isAdjacentTo(std::string_view terrainFilter,
                        const civilization::Civilization* observingCiv) const {
    // Rivers are edge properties rather than tile properties, yet count towards adjacency
    if (terrainFilter == kConstRiver) {
        return isAdjacentToRiver();
    }
    if (terrainFilter == kConstFreshWater && isAdjacentToRiver()) {
        return true;
    }
    for (const Tile* neighbor : neighbors()) {
        if (neighbor != nullptr && neighbor->matchesFilter(terrainFilter, observingCiv)) {
            return true;
        }
    }
    return false;
}

bool Tile::matchesFilter(std::string_view filter,
                         const civilization::Civilization* civInfo) const {
    const RuntimeHooks hooks = currentTileHooks();
    return runTimed(hooks, "Tile.matchesFilter", [&]() {
        return evalMultiFilter(filter, [&](std::string_view single) {
            return matchesSingleFilter(single, civInfo);
        });
    });
}

bool Tile::matchesSingleFilter(std::string_view filter,
                               const civilization::Civilization* civInfo) const {
    const RuntimeHooks hooks = currentTileHooks();
    return runTimed(hooks, "Tile.matchesSingleFilter", [&]() {
        if (matchesSingleTerrainFilter(filter, civInfo)) {
            return true;
        }
        if ((!improvement.has_value() || improvementIsPillaged) && filter == "unimproved") {
            return true;
        }
        if (improvement.has_value() && !improvementIsPillaged && filter == "improved") {
            return true;
        }
        if (isPillaged() && filter == "pillaged") {
            return true;
        }
        if (filter == "worked" && isWorked()) {
            return true;
        }
        if (const models::ruleset::tile::TileImprovement* imp = getUnpillagedTileImprovement();
            imp != nullptr && imp->matchesFilter(filter, stateThisTile, false)) {
            return true;
        }
        if (const models::ruleset::tile::TileImprovement* roadImp = getUnpillagedRoadImprovement();
            roadImp != nullptr && roadImp->matchesFilter(filter, stateThisTile, false)) {
            return true;
        }
        return false;
    });
}

bool Tile::matchesTerrainFilter(std::string_view filter,
                                const civilization::Civilization* observingCiv,
                                bool multiFilter) const {
    if (multiFilter) {
        return evalMultiFilter(filter, [&](std::string_view single) {
            return matchesSingleTerrainFilter(single, observingCiv);
        });
    }
    return matchesSingleTerrainFilter(filter, observingCiv);
}

bool Tile::matchesSingleTerrainFilter(std::string_view filter,
                                      const civilization::Civilization* observingCiv) const {
    const RuntimeHooks hooks = currentTileHooks();

    // Fast checks for well-known constant filter strings
    if (filter == "Terrain" || filter == kConstUppercaseAll || filter == kConstLowercaseAll) {
        return true;
    }
    if (filter == "Water") {
        return isWater;
    }
    if (filter == "Land") {
        return isLand;
    }
    if (filter == kConstCoastal) {
        return isAdjacentToCoast();
    }
    if (filter == kConstRiver) {
        return isAdjacentToRiver();
    }
    if (filter == "Unowned") {
        return getOwner() == nullptr;
    }
    if (filter == "your") {
        return observingCiv != nullptr && getOwner() == observingCiv;
    }
    if (filter == "Foreign Land" || filter == "Foreign") {
        return observingCiv != nullptr && !isFriendlyTerritory(*observingCiv);
    }
    if (filter == "Friendly Land" || filter == "Friendly") {
        return observingCiv != nullptr && isFriendlyTerritory(*observingCiv);
    }
    if (filter == "Enemy Land" || filter == "Enemy") {
        return observingCiv != nullptr && isEnemyTerritory(*observingCiv);
    }
    if (filter == "resource") {
        return observingCiv != nullptr &&
               canCivSeeResource(hooks, *observingCiv, getTileResource());
    }
    if (filter == "Water resource") {
        return isWater && observingCiv != nullptr &&
               canCivSeeResource(hooks, *observingCiv, getTileResource());
    }
    if (filter == "Featureless") {
        return terrainFeatures.empty();
    }
    if (filter == "Open terrain") {
        return std::all_of(allTerrains.begin(),
                           allTerrains.end(),
                           [](const models::ruleset::tile::Terrain* terrain) {
                               return terrain == nullptr || !terrain->isRough();
                           });
    }
    if (filter == kConstFreshWaterFilter) {
        return isAdjacentTo(kConstFreshWater, observingCiv);
    }

    if (filter == baseTerrain) {
        return true;
    }
    if (resource.has_value() && filter == *resource) {
        return observingCiv == nullptr ||
               canCivSeeResource(hooks, *observingCiv, getTileResource());
    }

    for (const models::ruleset::tile::Terrain* terrain : allTerrains) {
        if (terrain != nullptr && terrain->matchesFilter(filter, stateThisTile, false)) {
            return true;
        }
    }

    if (const civilization::Civilization* owner = getOwner()) {
        if (civMatchesFilter(hooks, *owner, filter, stateThisTile, false)) {
            return true;
        }
    }

    // Resource filter check (including 'Luxury resource', 'Strategic resource', 'Bonus resource')
    const models::ruleset::tile::TileResource* resourceObject = getTileResource();
    if (resourceObject == nullptr) {
        return false;
    }
    const bool hasResourceWithFilter =
        resourceObject->name == filter ||
        resourceObject->hasTagUnique(filter, stateThisTile) ||
        gdx::str::removeSuffix(filter, " resource") ==
            models::ruleset::tile::ResourceTypeUtil::name(resourceObject->resourceType);
    if (!hasResourceWithFilter) {
        return false;
    }

    // Check resource visibility for the observer
    if (!resourceObject->revealedBy.has_value()) {
        return true;
    }
    if (observingCiv == nullptr) {
        return true;
    }
    return canCivSeeResource(hooks, *observingCiv, resourceObject);
}

bool Tile::isAdjacentToCoast() const {
    if (!isLand) {
        return false;
    }
    if (!isAdjacentToCoastCache_.has_value()) {
        bool adjacent = false;
        for (const Tile* neighbor : neighbors()) {
            if (neighbor != nullptr && neighbor->isBaseTerrainObjectInitialized() &&
                neighbor->getBaseTerrain().isCoast()) {
                adjacent = true;
                break;
            }
        }
        isAdjacentToCoastCache_ = adjacent;
    }
    return *isAdjacentToCoastCache_;
}

std::vector<Tile*> Tile::getViewableTilesList(int distance) const {
    if (tileMap == nullptr) {
        return {};
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.getTileMapViewableTiles) {
        return hooks.getTileMapViewableTiles(*tileMap, position, distance);
    }
    return {};
}

std::vector<Tile*> Tile::getTilesInDistance(int distance) const {
    if (tileMap == nullptr) {
        return {};
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.getTileMapTilesInDistance) {
        return hooks.getTileMapTilesInDistance(*tileMap, position, distance);
    }
    return {};
}

std::vector<Tile*> Tile::getTilesInDistanceRange(int minDistance, int maxDistance) const {
    if (tileMap == nullptr || maxDistance < minDistance) {
        return {};
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.getTileMapTilesInDistanceRange) {
        return hooks.getTileMapTilesInDistanceRange(*tileMap, position, minDistance, maxDistance);
    }
    return {};
}

std::vector<Tile*> Tile::getTilesAtDistance(int distance) const {
    if (tileMap == nullptr) {
        return {};
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.getTileMapTilesAtDistance) {
        return hooks.getTileMapTilesAtDistance(*tileMap, position, distance);
    }
    return {};
}

void Tile::forEachTileInDistance(int distance, const std::function<void(Tile&)>& op) const {
    if (tileMap == nullptr) {
        return;
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.forEachTileMapTileInDistance) {
        hooks.forEachTileMapTileInDistance(*tileMap, position, distance, op);
        return;
    }
    for (Tile* tile : getTilesInDistance(distance)) {
        if (tile != nullptr) {
            op(*tile);
        }
    }
}

void Tile::forEachTileInDistance(int distance,
                                 const std::function<bool(const Tile&)>& filter,
                                 const std::function<void(Tile&)>& op) const {
    if (tileMap == nullptr) {
        return;
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.forEachTileMapTileInDistanceFiltered) {
        hooks.forEachTileMapTileInDistanceFiltered(*tileMap, position, distance, filter, op);
        return;
    }
    for (Tile* tile : getTilesInDistance(distance)) {
        if (tile != nullptr && filter(*tile)) {
            op(*tile);
        }
    }
}

void Tile::forEachTileInDistanceRange(int minDistance,
                                      int maxDistance,
                                      const std::function<void(Tile&)>& op) const {
    if (tileMap == nullptr || maxDistance < minDistance) {
        return;
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.forEachTileMapTileInDistanceRange) {
        hooks.forEachTileMapTileInDistanceRange(*tileMap, position, minDistance, maxDistance, op);
        return;
    }
    for (Tile* tile : getTilesInDistanceRange(minDistance, maxDistance)) {
        if (tile != nullptr) {
            op(*tile);
        }
    }
}

void Tile::forEachTileInDistanceRange(int minDistance,
                                      int maxDistance,
                                      const std::function<bool(const Tile&)>& filter,
                                      const std::function<void(Tile&)>& op) const {
    if (tileMap == nullptr || maxDistance < minDistance) {
        return;
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.forEachTileMapTileInDistanceRangeFiltered) {
        hooks.forEachTileMapTileInDistanceRangeFiltered(
            *tileMap, position, minDistance, maxDistance, filter, op);
        return;
    }
    for (Tile* tile : getTilesInDistanceRange(minDistance, maxDistance)) {
        if (tile != nullptr && filter(*tile)) {
            op(*tile);
        }
    }
}

void Tile::forEachTileAtDistance(int distance, const std::function<void(Tile&)>& op) const {
    if (tileMap == nullptr) {
        return;
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.forEachTileMapTileAtDistance) {
        hooks.forEachTileMapTileAtDistance(*tileMap, position, distance, op);
        return;
    }
    for (Tile* tile : getTilesAtDistance(distance)) {
        if (tile != nullptr) {
            op(*tile);
        }
    }
}

void Tile::forEachTileAtDistance(int distance,
                                 const std::function<bool(const Tile&)>& filter,
                                 const std::function<void(Tile&)>& op) const {
    if (tileMap == nullptr) {
        return;
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.forEachTileMapTileAtDistanceFiltered) {
        hooks.forEachTileMapTileAtDistanceFiltered(*tileMap, position, distance, filter, op);
        return;
    }
    for (Tile* tile : getTilesAtDistance(distance)) {
        if (tile != nullptr && filter(*tile)) {
            op(*tile);
        }
    }
}

float Tile::getDefensiveBonus(bool includeImprovementBonus, const mapunit::MapUnit* unit) const {
    float bonus = baseTerrainObject_ != nullptr ? baseTerrainObject_->defenceBonus : 0.0f;
    if (!terrainFeatureObjects.empty()) {
        float otherTerrainBonus = -std::numeric_limits<float>::infinity();
        bool foundFeature = false;
        for (const models::ruleset::tile::Terrain* feature : terrainFeatureObjects) {
            if (feature != nullptr) {
                if (!foundFeature || feature->defenceBonus > otherTerrainBonus) {
                    otherTerrainBonus = feature->defenceBonus;
                    foundFeature = true;
                }
            }
        }
        if (foundFeature && otherTerrainBonus != 0.0f) {
            bonus = otherTerrainBonus; // Replaces baseTerrainObject bonus
        }
    }
    if (naturalWonder.has_value()) {
        bonus += getNaturalWonder().defenceBonus;
    }
    const models::ruleset::tile::TileImprovement* imp = getUnpillagedTileImprovement();
    if (imp != nullptr && includeImprovementBonus) {
        const RuntimeHooks hooks = currentTileHooks();
        const models::ruleset::unique::GameContext ctx =
            unit != nullptr ? getUnitState(hooks, *unit, stateThisTile) : stateThisTile;
        imp->forEachMatchingUnique(
            models::ruleset::unique::UniqueType::DefensiveBonus,
            ctx,
            [&](const models::ruleset::unique::Unique& unique) {
                if (!unique.params.empty()) {
                    if (const auto pct = gdx::str::toFloatOrNull(unique.params[0])) {
                        bonus += *pct / 100.0f;
                    }
                }
            });
    }
    return bonus;
}

int Tile::aerialDistanceTo(const Tile& otherTile) const {
    const HexCoord positionHexcoord = position;
    const HexCoord otherPositionHexcoord = otherTile.position;

    const int xDelta = positionHexcoord.x - otherPositionHexcoord.x;
    const int yDelta = positionHexcoord.y - otherPositionHexcoord.y;
    const int distance = std::max({std::abs(xDelta), std::abs(yDelta), std::abs(xDelta - yDelta)});

    if (tileMap == nullptr) {
        return distance;
    }

    const RuntimeHooks hooks = currentTileHooks();
    const MapParameters* mapParams =
        hooks.getTileMapParameters ? hooks.getTileMapParameters(*tileMap) : nullptr;
    const int mapWidth = hooks.getTileMapWidth ? hooks.getTileMapWidth(*tileMap) : 0;

    if (mapParams == nullptr || !mapParams->worldWrap || distance <= mapWidth / 2) {
        return distance;
    }

    const HexCoord otherTileUnwrappedPos =
        hooks.getTileMapUnwrappedPosition
            ? hooks.getTileMapUnwrappedPosition(*tileMap, otherPositionHexcoord)
            : otherPositionHexcoord;
    const int xDeltaWrapped = positionHexcoord.x - otherTileUnwrappedPos.x;
    const int yDeltaWrapped = positionHexcoord.y - otherTileUnwrappedPos.y;
    const int wrappedDistance = std::max(
        {std::abs(xDeltaWrapped), std::abs(yDeltaWrapped), std::abs(xDeltaWrapped - yDeltaWrapped)});

    return std::min(distance, wrappedDistance);
}

bool Tile::canBeSettled(const civilization::Civilization& civ) const {
    const RuntimeHooks hooks = currentTileHooks();
    const models::ruleset::Ruleset* activeRuleset = ruleset;
    if (tileMap != nullptr && tileMapHasGameInfo(hooks, *tileMap)) {
        if (const GameInfo* gi = getTileMapGameInfo(hooks, *tileMap)) {
            if (const models::ruleset::Ruleset* giRuleset = getGameInfoRuleset(hooks, *gi)) {
                activeRuleset = giRuleset;
            }
        }
    }
    const models::ModConstants& modConstants =
        activeRuleset != nullptr ? activeRuleset->modOptions.constants
                                 : models::ModConstants::defaults;

    if (isWater || isImpassible()) {
        return false;
    }
    for (const Tile* t : getTilesInDistance(modConstants.minimalCityDistanceOnDifferentContinents)) {
        if (t != nullptr && t->isCityCenter() && t->getContinent() != getContinent()) {
            return false;
        }
    }
    for (const Tile* t : getTilesInDistance(modConstants.minimalCityDistance)) {
        if (t != nullptr && t->isCityCenter() && t->getContinent() == getContinent()) {
            return false;
        }
    }
    // Cannot settle in someone else's territory
    if (owningCity != nullptr && getCityCiv(hooks, *owningCity) != &civ) {
        return false;
    }
    return true;
}

bool Tile::isConnectedByRiver(const Tile& otherTile) const {
    if (&otherTile == this) {
        throw std::runtime_error("Should not be called to compare to self!");
    }

    const RuntimeHooks hooks = currentTileHooks();
    switch (getNeighborClockPosition(hooks, *this, otherTile)) {
        case 2:
            return otherTile.hasBottomLeftRiver; // We're to the bottom-left of it
        case 4:
            return hasBottomRightRiver; // We're to the top-left of it
        case 6:
            return hasBottomRiver; // We're directly above it
        case 8:
            return hasBottomLeftRiver; // We're to the top-right of it
        case 10:
            return otherTile.hasBottomRightRiver; // We're to the bottom-right of it
        case 12:
            return otherTile.hasBottomRiver; // We're directly below it
        default:
            throw std::runtime_error("Should never call this function on a non-neighbor!");
    }
}

bool Tile::isAdjacentToRiver() const {
    if (!isAdjacentToRiverKnown_) {
        bool adjacent = hasBottomLeftRiver || hasBottomRiver || hasBottomRightRiver;
        if (!adjacent) {
            for (const Tile* neighbor : neighbors()) {
                if (neighbor != nullptr && isConnectedByRiver(*neighbor)) {
                    adjacent = true;
                    break;
                }
            }
        }
        isAdjacentToRiver_ = adjacent;
        isAdjacentToRiverKnown_ = true;
    }
    return isAdjacentToRiver_;
}

void Tile::resetAdjacentToRiverTransient(bool isKnownTrue) noexcept {
    isAdjacentToRiver_ = isKnownTrue;
    isAdjacentToRiverKnown_ = isKnownTrue;
}

bool Tile::canCivPassThrough(const civilization::Civilization& civInfo) const {
    const civilization::Civilization* tileOwner = getOwner();
    if (tileOwner == nullptr || tileOwner == &civInfo) {
        return true;
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (isCityCenter() && isCivAtWarWith(hooks, civInfo, *tileOwner)) {
        const city::City* city = getCity();
        const bool justConquered =
            city != nullptr && hooks.cityHasJustBeenConquered &&
            hooks.cityHasJustBeenConquered(*city);
        if (!justConquered) {
            return false;
        }
    }
    if (hooks.canCivPassThroughTiles) {
        return hooks.canCivPassThroughTiles(civInfo, *tileOwner);
    }
    return false;
}

bool Tile::hasConnection(const civilization::Civilization& civInfo) const {
    return getUnpillagedRoad() != RoadStatus::None || forestOrJungleAreRoads(civInfo);
}

bool Tile::hasRoadConnection(const civilization::Civilization& civInfo,
                             bool mustBeUnpillaged) const {
    if (mustBeUnpillaged) {
        return getUnpillagedRoad() == RoadStatus::Road || forestOrJungleAreRoads(civInfo);
    }
    return roadStatus == RoadStatus::Road || forestOrJungleAreRoads(civInfo);
}

bool Tile::hasRailroadConnection(bool mustBeUnpillaged) const noexcept {
    if (mustBeUnpillaged) {
        return getUnpillagedRoad() == RoadStatus::Railroad;
    }
    return roadStatus == RoadStatus::Railroad;
}

RoadStatus Tile::getConnectionStatus(const civilization::Civilization& civInfo) const {
    const RoadStatus roadType = getUnpillagedRoad();
    if (roadType != RoadStatus::None) {
        return roadType;
    }
    if (forestOrJungleAreRoads(civInfo)) {
        return RoadStatus::Road;
    }
    return RoadStatus::None;
}

bool Tile::forestOrJungleAreRoads(const civilization::Civilization& civInfo) const {
    const RuntimeHooks hooks = currentTileHooks();
    if (!hooks.civForestsAndJunglesAreRoads || !hooks.civForestsAndJunglesAreRoads(civInfo)) {
        return false;
    }
    const bool hasForestOrJungle =
        gdx::contains(terrainFeatures, std::string(kConstJungle)) ||
        gdx::contains(terrainFeatures, std::string(kConstForest));
    return hasForestOrJungle && isFriendlyTerritory(civInfo);
}

gdx::OrderedSet<std::string> Tile::getRulesetIncompatibility(
    const models::ruleset::Ruleset& rulesetArg) const {
    gdx::OrderedSet<std::string> incompatibilities;
    if (!rulesetArg.terrains.contains(baseTerrain)) {
        incompatibilities.insert("Base terrain [" + baseTerrain + "] does not exist in ruleset!");
    }
    for (const std::string& terrainFeature : terrainFeatures) {
        if (!rulesetArg.terrains.contains(terrainFeature)) {
            incompatibilities.insert("Terrain feature [" + terrainFeature +
                                     "] does not exist in ruleset!");
        }
    }
    if (resource.has_value() && !rulesetArg.tileResources.contains(*resource)) {
        incompatibilities.insert("Resource [" + *resource + "] does not exist in ruleset!");
    }
    if (improvement.has_value() && !rulesetArg.tileImprovements.contains(*improvement)) {
        incompatibilities.insert("Improvement [" + *improvement + "] does not exist in ruleset!");
    }
    if (naturalWonder.has_value() && !rulesetArg.terrains.contains(*naturalWonder)) {
        incompatibilities.insert("Natural Wonder [" + *naturalWonder +
                                 "] does not exist in ruleset!");
    }
    return incompatibilities;
}

bool Tile::isMarkedForCreatesOneImprovement() const {
    return getTurnsToImprovement() < 0 && getImprovementInProgress().has_value();
}

bool Tile::isMarkedForCreatesOneImprovement(std::string_view improvementName) const {
    const auto inProgress = getImprovementInProgress();
    return getTurnsToImprovement() < 0 && inProgress.has_value() && *inProgress == improvementName;
}

double Tile::approximateMajorDepositDistribution() const {
    // Approximate major deposit probability per tile from MajorStrategicFrequency uniques
    double probability = 0.0;
    for (const models::ruleset::tile::Terrain* terrain : allTerrains) {
        if (terrain == nullptr) {
            continue;
        }
        for (const models::ruleset::unique::Unique* unique :
             terrain->getMatchingUniques(
                 models::ruleset::unique::UniqueType::MajorStrategicFrequency)) {
            if (unique == nullptr || unique->params.empty()) {
                continue;
            }
            const auto frequency = gdx::str::toIntOrNull(unique->params[0]);
            if (!frequency.has_value() || *frequency <= 0) {
                continue;
            }
            // Unique param is "every N tiles", giving probability p = 1 / frequency
            probability += 1.0 / static_cast<double>(*frequency);
        }
    }
    return probability == 0.0 ? 0.04 : probability; // Default: 1 per 25 tiles
}

// --- State-changing functions ---

void Tile::setTransients() {
    setTerrainTransients();
    setUnitTransients(true);
    setOwnerTransients();
}

void Tile::setTerrainTransients() {
    // Invalidate cached raw pointers derived from ruleset / tileMap before rebuilding transients,
    // because ruleset may have been replaced or cloned since the previous setTransients() call.
    tileResourceCache_ = nullptr;
    tileImprovementCache_ = nullptr;
    neighborsCache_.reset();
    isAdjacentToCoastCache_.reset();
    if (ruleset == nullptr || !ruleset->terrains.contains(baseTerrain)) {
        throw std::runtime_error("Terrain " + baseTerrain + " does not exist in ruleset!");
    }
    stats.invalidateCache();
    baseTerrainObject_ = ruleset->terrains.getPtr(baseTerrain);
    setTerrainFeatures(terrainFeatures);
    isWater = getBaseTerrain().type == models::ruleset::tile::TerrainType::Water;
    isLand = getBaseTerrain().type == models::ruleset::tile::TerrainType::Land;
    isOcean = getBaseTerrain().isOcean();

    // Missing resource amount from an old save or legacy mapgen: default to small deposit
    if (isTilemapInitialized()) {
        const models::ruleset::tile::TileResource* res = getTileResource();
        if (res != nullptr &&
            res->resourceType == models::ruleset::tile::ResourceType::Strategic &&
            resourceAmount == 0) {
            setTileResource(*res, false);
        }
    }
}

void Tile::setUnitTransients(bool unitCivTransients) {
    const RuntimeHooks hooks = currentTileHooks();
    GameInfo* gameInfo = (tileMap != nullptr && tileMapHasGameInfo(hooks, *tileMap))
                             ? getTileMapGameInfo(hooks, *tileMap)
                             : nullptr;
    for (mapunit::MapUnit* unit : getUnits()) {
        if (unit == nullptr) {
            continue;
        }
        if (hooks.setUnitCurrentTile) {
            hooks.setUnitCurrentTile(*unit, *this);
        }
        if (unitCivTransients && gameInfo != nullptr && hooks.getUnitOwnerName &&
            hooks.assignUnitOwner) {
            const std::string ownerName = hooks.getUnitOwnerName(*unit);
            if (civilization::Civilization* civ =
                    getGameInfoCivilization(hooks, *gameInfo, ownerName)) {
                hooks.assignUnitOwner(*unit, *civ, false);
            }
        }
        if (ruleset != nullptr && hooks.setUnitTransients) {
            hooks.setUnitTransients(*unit, *ruleset);
        }
    }
}

void Tile::setOwnerTransients() {
    const RuntimeHooks hooks = currentTileHooks();
    const bool hasGi = tileMap != nullptr && tileMapHasGameInfo(hooks, *tileMap);
    GameInfo* gi = hasGi ? getTileMapGameInfo(hooks, *tileMap) : nullptr;

    // If it has an owning city, the state was already set in setOwningCity
    if (owningCity == nullptr) {
        stateThisTile = models::ruleset::unique::GameContext(
            models::ruleset::unique::GameContext::Params{.tile = this, .gameInfo = gi});
    }

    if (owningCity == nullptr && !roadOwner_.empty()) {
        if (roadOwnerObject_ == nullptr && gi != nullptr) {
            roadOwnerObject_ = getGameInfoCivilization(hooks, *gi, roadOwner_);
        }
        if (civilization::Civilization* owner = getRoadOwner();
            owner != nullptr && hooks.addCivNeutralRoad) {
            hooks.addCivNeutralRoad(*owner, position);
        }
    }
}

void Tile::setOwningCity(city::City* city) {
    const RuntimeHooks hooks = currentTileHooks();
    GameInfo* gi = (tileMap != nullptr && tileMapHasGameInfo(hooks, *tileMap))
                       ? getTileMapGameInfo(hooks, *tileMap)
                       : nullptr;

    if (!roadOwner_.empty() && roadOwnerObject_ == nullptr && gi != nullptr) {
        roadOwnerObject_ = getGameInfoCivilization(hooks, *gi, roadOwner_);
    }

    if (city != nullptr) {
        if (roadStatus != RoadStatus::None && !roadOwner_.empty()) {
            // Remove previous neutral tile road owner
            if (civilization::Civilization* prevOwner = getRoadOwner();
                prevOwner != nullptr && hooks.removeCivNeutralRoad) {
                hooks.removeCivNeutralRoad(*prevOwner, position);
            }
        }
        civilization::Civilization* cityCiv = getCityCiv(hooks, *city);
        roadOwner_ = cityCiv != nullptr ? getCivId(hooks, *cityCiv) : std::string();
        roadOwnerObject_ = cityCiv;
    } else if (roadStatus != RoadStatus::None && owningCity != nullptr) {
        // Razing city: clear road owner
        roadOwner_.clear();
        roadOwnerObject_ = nullptr;
    }

    owningCity = city;
    stateThisTile = models::ruleset::unique::GameContext(
        models::ruleset::unique::GameContext::Params{.city = city, .tile = this, .gameInfo = gi});
    isCityCenterInternal_ = (city != nullptr && getCityLocation(hooks, *city) == position);
}

void Tile::setTileResource(const std::optional<std::string>& newResource, bool updateCache) {
    if (updateCache) {
        const models::ruleset::tile::TileResource* res =
            (newResource.has_value() && ruleset != nullptr)
                ? ruleset->tileResources.getPtr(*newResource)
                : nullptr;
        setTileResourceObject(res);
        return;
    }
    resource = newResource;
    if (!resource.has_value() ||
        (tileResourceCache_ != nullptr && tileResourceCache_->name != *resource)) {
        tileResourceCache_ = nullptr;
    }
}

void Tile::setTileResource(std::nullptr_t, bool updateCache) {
    setTileResource(std::optional<std::string>(std::nullopt), updateCache);
}

void Tile::setTileResource(const models::ruleset::tile::TileResource& newResource,
                           std::optional<bool> majorDeposit) {
    setTileResource(newResource, majorDeposit, gdx::Random::Default());
}

void Tile::setTileResource(const models::ruleset::tile::TileResource& newResource,
                           std::optional<bool> majorDeposit,
                           gdx::Random& rng) {
    setTileResourceObject(&newResource);

    if (newResource.resourceType != models::ruleset::tile::ResourceType::Strategic) {
        resourceAmount = 0;
        return;
    }

    for (const models::ruleset::unique::Unique* unique : newResource.getMatchingUniques(
             models::ruleset::unique::UniqueType::ResourceAmountOnTiles, stateThisTile)) {
        if (unique != nullptr && unique->params.size() >= 2 &&
            matchesTerrainFilter(unique->params[0], nullptr)) {
            if (const auto amount = gdx::str::toIntOrNull(unique->params[1])) {
                resourceAmount = *amount;
                return;
            }
        }
    }

    const bool majorDepositFinal = majorDeposit.has_value()
                                       ? *majorDeposit
                                       : (rng.nextDouble() < approximateMajorDepositDistribution());
    const models::ruleset::tile::TileResource::DepositAmount& depositAmounts =
        majorDepositFinal ? newResource.majorDepositAmount : newResource.minorDepositAmount;

    const RuntimeHooks hooks = currentTileHooks();
    const MapParameters* mapParams =
        (tileMap != nullptr && hooks.getTileMapParameters) ? hooks.getTileMapParameters(*tileMap)
                                                           : nullptr;
    const std::string_view mapResourcesLabel =
        mapParams != nullptr ? std::string_view(mapParams->mapResources)
                             : std::string_view(MapParameters::kDefaultMapResourcesLabel);

    if (mapResourcesLabel ==
        mapgenerator::MapResourceSettingUtil::label(mapgenerator::MapResourceSetting::Sparse)) {
        resourceAmount = depositAmounts.sparse;
    } else if (mapResourcesLabel == mapgenerator::MapResourceSettingUtil::label(
                                        mapgenerator::MapResourceSetting::Abundant)) {
        resourceAmount = depositAmounts.abundant;
    } else {
        resourceAmount = depositAmounts.defaultAmount;
    }
}

void Tile::setTerrainFeatures(std::vector<std::string> terrainFeatureList) {
    terrainFeatures = std::move(terrainFeatureList);

    terrainFeatureObjects.clear();
    if (ruleset != nullptr) {
        terrainFeatureObjects.reserve(terrainFeatures.size());
        for (const std::string& featureName : terrainFeatures) {
            if (const models::ruleset::tile::Terrain* feature =
                    ruleset->terrains.getPtr(featureName)) {
                terrainFeatureObjects.push_back(feature);
            }
        }
    }

    allTerrains.clear();
    allTerrains.reserve(1 + (naturalWonder.has_value() ? 1u : 0u) + terrainFeatureObjects.size());
    if (baseTerrainObject_ != nullptr) {
        allTerrains.push_back(baseTerrainObject_);
    }
    if (naturalWonder.has_value() && ruleset != nullptr) {
        allTerrains.push_back(&getNaturalWonder());
    }
    for (const models::ruleset::tile::Terrain* feature : terrainFeatureObjects) {
        allTerrains.push_back(feature);
    }

    updateUniqueMap();

    if (!terrainFeatures.empty()) {
        const models::ruleset::tile::Terrain* lastFeat =
            ruleset != nullptr ? ruleset->terrains.getPtr(terrainFeatures.back()) : nullptr;
        lastTerrain = lastFeat != nullptr ? lastFeat : baseTerrainObject_;
    } else if (naturalWonder.has_value() && ruleset != nullptr) {
        lastTerrain = &getNaturalWonder();
    } else {
        lastTerrain = baseTerrainObject_;
    }

    int heightSum = 0;
    for (const models::ruleset::tile::Terrain* terrain : allTerrains) {
        if (terrain == nullptr) {
            continue;
        }
        for (const models::ruleset::unique::Unique* unique :
             terrain->getMatchingUniques(
                 models::ruleset::unique::UniqueType::VisibilityElevation)) {
            if (unique != nullptr && !unique->params.empty()) {
                if (const auto elev = gdx::str::toIntOrNull(unique->params[0])) {
                    heightSum += *elev;
                }
            }
        }
    }
    unitHeight = heightSum;
    tileHeight =
        terrainHasUnique(models::ruleset::unique::UniqueType::BlocksLineOfSightAtSameElevation)
            ? unitHeight + 1
            : unitHeight;
}

void Tile::setBaseTerrain(const models::ruleset::tile::Terrain& baseTerrainObj) {
    baseTerrain = baseTerrainObj.name;
    baseTerrainObject_ = &baseTerrainObj;
    if (ruleset != nullptr) {
        TileNormalizer::normalizeToRuleset(*this, *ruleset);
    }
    setTerrainFeatures(terrainFeatures);
    setTerrainTransients();
}

void Tile::updateUniqueMap() {
    if (!isTilemapInitialized()) {
        return; // Standalone/fake tile (e.g. map editor, civilopedia)
    }

    std::vector<std::string> terrainNameList;
    terrainNameList.reserve(allTerrains.size());
    for (const models::ruleset::tile::Terrain* terrain : allTerrains) {
        if (terrain != nullptr) {
            terrainNameList.push_back(terrain->name);
        }
    }

    auto factory = [&]() -> std::shared_ptr<const TerrainListData> {
        models::ruleset::unique::UniqueMap map;
        for (const models::ruleset::tile::Terrain* terrain : allTerrains) {
            if (terrain != nullptr) {
                map.addUniques(terrain->uniqueObjects());
            }
        }
        gdx::OrderedSet<std::string> nameSet;
        for (const std::string& name : terrainNameList) {
            nameSet.insert(name);
        }
        return std::make_shared<const TerrainListData>(std::move(map), std::move(nameSet));
    };

    const RuntimeHooks hooks = currentTileHooks();
    if (hooks.getOrPutTileUniqueMapCache) {
        auto cached = hooks.getOrPutTileUniqueMapCache(*tileMap, terrainNameList, factory);
        cachedTerrainData_ = cached ? std::move(cached) : TerrainListData::emptyPtr();
    } else {
        cachedTerrainData_ = factory();
    }
}

void Tile::addTerrainFeature(const std::string& terrainFeature) {
    if (!gdx::contains(terrainFeatures, terrainFeature)) {
        std::vector<std::string> updated = terrainFeatures;
        updated.push_back(terrainFeature);
        setTerrainFeatures(std::move(updated));
    }
}

void Tile::removeTerrainFeature(const std::string& terrainFeature) {
    auto it = std::find(terrainFeatures.begin(), terrainFeatures.end(), terrainFeature);
    if (it != terrainFeatures.end()) {
        std::vector<std::string> updated = terrainFeatures;
        updated.erase(updated.begin() + std::distance(terrainFeatures.begin(), it));
        setTerrainFeatures(std::move(updated));
    }
}

void Tile::removeTerrainFeatures() {
    setTerrainFeatures({});
}

void Tile::removeMissingTerrainModReferences(const models::ruleset::Ruleset& rulesetArg) {
    std::vector<std::string> validFeatures;
    validFeatures.reserve(terrainFeatures.size());
    for (const std::string& feature : terrainFeatures) {
        if (rulesetArg.terrains.contains(feature)) {
            validFeatures.push_back(feature);
        }
    }
    terrainFeatures = std::move(validFeatures);

    if (resource.has_value() && !rulesetArg.tileResources.contains(*resource)) {
        clearTileResource();
    }
    if (improvement.has_value() && !rulesetArg.tileImprovements.contains(*improvement)) {
        improvement = std::nullopt;
        tileImprovementCache_ = nullptr;
    }
    const bool hasInvalidQueuedImp = std::any_of(
        improvementQueue.begin(),
        improvementQueue.end(),
        [&](const ImprovementQueueEntry& entry) {
            return !rulesetArg.tileImprovements.contains(entry.improvement);
        });
    if (hasInvalidQueuedImp) {
        improvementQueue.clear();
    }
    if (naturalWonder.has_value() && !rulesetArg.terrains.contains(*naturalWonder)) {
        naturalWonder = std::nullopt;
    }
}

void Tile::removeUnit(const mapunit::MapUnit* mapUnit) {
    if (mapUnit == nullptr) {
        return;
    }
    const auto airIt = std::find_if(
        airUnits.begin(),
        airUnits.end(),
        [mapUnit](const std::shared_ptr<mapunit::MapUnit>& ptr) { return ptr.get() == mapUnit; });
    if (airIt != airUnits.end()) {
        airUnits.erase(airIt);
    } else if (civilianUnit.get() == mapUnit) {
        civilianUnit.reset();
    } else if (militaryUnit.get() == mapUnit) {
        militaryUnit.reset();
    }
}

void Tile::removeUnit(const std::shared_ptr<mapunit::MapUnit>& mapUnit) {
    removeUnit(mapUnit.get());
}

void Tile::setImprovementBasic(const models::ruleset::tile::TileImprovement* tileImprovementVal) {
    if (tileImprovementVal == nullptr) {
        tileImprovementCache_ = nullptr;
        improvement = std::nullopt;
    } else {
        tileImprovementCache_ = tileImprovementVal;
        improvement = tileImprovementVal->name;
    }
}

void Tile::setImprovementBasic(const models::ruleset::tile::TileImprovement& tileImprovementVal) {
    setImprovementBasic(&tileImprovementVal);
}

void Tile::setImprovementBasic(std::nullptr_t) {
    setImprovementBasic(static_cast<const models::ruleset::tile::TileImprovement*>(nullptr));
}

void Tile::setImprovementBasic(std::string_view improvementName) {
    const models::ruleset::tile::TileImprovement* imp =
        ruleset != nullptr ? ruleset->tileImprovements.getPtr(std::string(improvementName))
                           : nullptr;
    tileImprovementCache_ = imp;
    improvement = imp != nullptr ? std::optional<std::string>(imp->name) : std::nullopt;
}

void Tile::removeImprovement() {
    improvementFunctions.setImprovement(nullptr);
}

void Tile::setImprovement(std::string_view improvementName,
                          civilization::Civilization* civToHandleCompletion,
                          mapunit::MapUnit* unit) {
    improvementFunctions.setImprovement(improvementName, civToHandleCompletion, unit);
}

void Tile::setImprovement(const models::ruleset::tile::TileImprovement* improvementVal,
                          civilization::Civilization* civToHandleCompletion,
                          mapunit::MapUnit* unit) {
    improvementFunctions.setImprovement(improvementVal, civToHandleCompletion, unit);
}

void Tile::setImprovement(const models::ruleset::tile::TileImprovement& improvementVal,
                          civilization::Civilization* civToHandleCompletion,
                          mapunit::MapUnit* unit) {
    improvementFunctions.setImprovement(&improvementVal, civToHandleCompletion, unit);
}

void Tile::setImprovement(std::nullptr_t,
                          civilization::Civilization* civToHandleCompletion,
                          mapunit::MapUnit* unit) {
    improvementFunctions.setImprovement(nullptr, civToHandleCompletion, unit);
}

void Tile::removeRoad() {
    setRoadStatus(RoadStatus::None, nullptr);
}

void Tile::setRoadStatus(RoadStatus newRoadStatus, civilization::Civilization* creatingCivInfo) {
    roadStatus = newRoadStatus;
    roadIsPillaged = false;
    const RuntimeHooks hooks = currentTileHooks();
    civilization::Civilization* currentOwner = getOwner();

    if (newRoadStatus == RoadStatus::None && owningCity == nullptr) {
        if (civilization::Civilization* roadOwner = getRoadOwner();
            roadOwner != nullptr && hooks.removeCivNeutralRoad) {
            hooks.removeCivNeutralRoad(*roadOwner, position);
        }
    } else if (currentOwner != nullptr) {
        // Owned tiles must not fall through to the neutral-road branch just because
        // the owner field is already correct (city founding sets ownership first).
        if (currentOwner != roadOwnerObject_) {
            roadOwner_ = getCivId(hooks, *currentOwner);
            roadOwnerObject_ = currentOwner;
        }
    } else if (creatingCivInfo != nullptr) {
        roadOwner_ = getCivId(hooks, *creatingCivInfo); // Neutral tile: use building unit's civ
        roadOwnerObject_ = creatingCivInfo;
        if (hooks.addCivNeutralRoad) {
            hooks.addCivNeutralRoad(*creatingCivInfo, position);
        }
    }
}

void Tile::removeRoadOwner() {
    roadOwner_.clear();
    roadOwnerObject_ = nullptr;
}

void Tile::startWorkingOnImprovement(
    const models::ruleset::tile::TileImprovement& improvementArg,
    civilization::Civilization& civInfo,
    mapunit::MapUnit& unit) {
    if (isMarkedForCreatesOneImprovement()) {
        return;
    }

    const RuntimeHooks hooks = currentTileHooks();
    const models::ruleset::unique::GameContext gameContext(
        models::ruleset::unique::GameContext::Params{
            .civInfo = &civInfo, .unit = &unit, .tile = this});
    const models::Counter<std::string> stockpiledResourceRequirements =
        improvementArg.getStockpiledResourceRequirements(gameContext);

    for (const auto& [resourceName, amount] : stockpiledResourceRequirements) {
        if (getCivResourceAmount(hooks, civInfo, resourceName) < amount) {
            return;
        }
    }
    if (ruleset != nullptr) {
        for (const auto& [resourceName, amount] : stockpiledResourceRequirements) {
            const models::ruleset::tile::TileResource* res =
                ruleset->tileResources.getPtr(resourceName);
            if (res == nullptr) {
                continue;
            }
            civGainStockpiledResource(hooks, civInfo, *res, -amount);
        }
    }

    improvementQueue.clear();
    queueImprovement(improvementArg, civInfo, unit);
}

void Tile::stopWorkingOnImprovement() {
    if (isMarkedForCreatesOneImprovement()) {
        return;
    }
    improvementQueue.clear();
}

void Tile::queueImprovement(const models::ruleset::tile::TileImprovement& improvementArg,
                            const civilization::Civilization& civInfo,
                            const mapunit::MapUnit& unit) {
    const RuntimeHooks hooks = currentTileHooks();
    const GameInfo* gi = getCivGameInfo(hooks, civInfo);
    const int turns = (gi != nullptr && hooks.isGameInfoGodMode && hooks.isGameInfoGodMode(*gi))
                          ? 1
                          : improvementArg.getTurnsToBuild(civInfo, unit);
    queueImprovement(improvementArg.name, turns);
}

void Tile::queueImprovement(const std::string& improvementName, int turnsToImprovementVal) {
    improvementQueue.emplace_back(improvementName, turnsToImprovementVal);
}

bool Tile::doWorkerTurn(mapunit::MapUnit& worker) {
    if (isMarkedForCreatesOneImprovement()) {
        return false;
    }
    if (improvementQueue.empty()) {
        return false;
    }

    if (improvementQueue.front().countDown()) {
        return false;
    }
    const ImprovementQueueEntry queueEntry = improvementQueue.front();
    improvementQueue.erase(improvementQueue.begin());

    const RuntimeHooks hooks = currentTileHooks();
    civilization::Civilization* workerCiv = getUnitCiv(hooks, worker);
    if (workerCiv != nullptr && hooks.isCivCurrentPlayer && hooks.isCivCurrentPlayer(*workerCiv)) {
        if (hooks.addCompletedTutorialTask) {
            hooks.addCompletedTutorialTask("Construct an improvement");
        } else {
            const auto triggerHooks =
                models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
            if (triggerHooks.addCompletedTutorialTask) {
                triggerHooks.addCompletedTutorialTask("Construct an improvement");
            }
        }
    }

    setImprovement(queueEntry.improvement, workerCiv, &worker);
    return true;
}

void Tile::setPillaged() {
    if (!canPillageTile()) {
        return;
    }
    const RuntimeHooks hooks = currentTileHooks();

    // Naval improvements are destroyed upon pillage
    if (!isLand) {
        removeImprovement();
        if (owningCity != nullptr && hooks.cityReassignPopulationDeferred) {
            hooks.cityReassignPopulationDeferred(*owningCity);
        }
        return;
    }

    // Setting turnsToImprovement might interfere with UniqueType::CreatesOneImprovement
    improvementFunctions.removeCreatesOneImprovementMarker();
    improvementQueue.clear();

    // If no Repair action exists in ruleset, destroy improvements instead
    if (ruleset == nullptr || !ruleset->tileImprovements.contains(std::string(kConstRepair))) {
        if (canPillageTileImprovement()) {
            removeImprovement();
        } else {
            removeRoad();
        }
    } else {
        if (canPillageTileImprovement()) {
            improvementIsPillaged = true;
        } else {
            roadIsPillaged = true;
            clearAllPathfindingCaches();
        }
    }

    if (owningCity != nullptr) {
        if (hooks.cityReassignPopulationDeferred) {
            hooks.cityReassignPopulationDeferred(*owningCity);
        }
        if (civilization::Civilization* ownerCiv = getCityCiv(hooks, *owningCity)) {
            updateCivResources(hooks, *ownerCiv);
        }
    }
}

void Tile::setRepaired() {
    improvementQueue.clear();
    if (improvementIsPillaged) {
        improvementIsPillaged = false;
    } else {
        roadIsPillaged = false;
    }

    if (owningCity != nullptr) {
        const RuntimeHooks hooks = currentTileHooks();
        if (hooks.cityReassignPopulationDeferred) {
            hooks.cityReassignPopulationDeferred(*owningCity);
        }
    }
}

void Tile::clearAllPathfindingCaches() {
    if (tileMap == nullptr) {
        return;
    }
    const RuntimeHooks hooks = currentTileHooks();
    if (!tileMapHasGameInfo(hooks, *tileMap)) {
        return;
    }
    const GameInfo* gameInfo = getTileMapGameInfo(hooks, *tileMap);
    if (gameInfo == nullptr) {
        return;
    }

    std::vector<mapunit::MapUnit*> units;
    for (civilization::Civilization* civ : getGameInfoCivilizations(hooks, *gameInfo)) {
        if (civ == nullptr || !isCivAlive(hooks, *civ)) {
            continue;
        }
        auto civUnits = getCivUnits(hooks, *civ);
        for (mapunit::MapUnit* unit : civUnits) {
            if (unit != nullptr) {
                units.push_back(unit);
            }
        }
    }

    utils::Log::debug("%s: road pillaged, clearing cache for %d units",
                      *this,
                      [&]() { return units.size(); });

    if (hooks.clearUnitPathfindingCache) {
        for (mapunit::MapUnit* otherUnit : units) {
            hooks.clearUnitPathfindingCache(*otherUnit);
        }
    }
}

void Tile::setExplored(civilization::Civilization& player,
                       bool isExploredVal,
                       const std::optional<HexCoord>& explorerPosition) {
    const RuntimeHooks hooks = currentTileHooks();
    const std::string civId = getCivId(hooks, player);
    if (isExploredVal) {
        // Disable the undo button if a new tile has been explored
        if (!exploredBy_.contains(civId)) {
            if (hooks.clearUndoCheckpoints) {
                hooks.clearUndoCheckpoints();
            }
            exploredBy_ = utils::withItem(exploredBy_, civId);
        }

        if (getCivPlayerType(hooks, player) == models::metadata::PlayerType::Human &&
            hooks.expandCivExploredRegion) {
            hooks.expandCivExploredRegion(player, position, explorerPosition);
        }
    } else {
        exploredBy_ = utils::withoutItem(exploredBy_, civId);
    }
}

void Tile::setContinent(int continentVal) {
    if (continent_ != -1) {
        throw std::runtime_error("Continent already assigned @ " + position.toString());
    }
    continent_ = continentVal;
}

bool Tile::setConnectedByRiver(Tile& otherTile, bool newValue, bool convertTerrains) {
    const RuntimeHooks hooks = currentTileHooks();
    bool* field = nullptr;
    switch (getNeighborClockPosition(hooks, *this, otherTile)) {
        case 2:
            field = &otherTile.hasBottomLeftRiver; // We're to the bottom-left of it
            break;
        case 4:
            field = &hasBottomRightRiver; // We're to the top-left of it
            break;
        case 6:
            field = &hasBottomRiver; // We're directly above it
            break;
        case 8:
            field = &hasBottomLeftRiver; // We're to the top-right of it
            break;
        case 10:
            field = &otherTile.hasBottomRightRiver; // We're to the bottom-right of it
            break;
        case 12:
            field = &otherTile.hasBottomRiver; // We're directly below it
            break;
        default:
            return false;
    }

    if (*field == newValue) {
        return false;
    }
    *field = newValue;

    std::vector<Tile*> affectedTiles = {this, &otherTile};
    for (Tile* tile : affectedTiles) {
        tile->resetAdjacentToRiverTransient(newValue);
    }
    if (convertTerrains && ruleset != nullptr && hooks.convertTerrains) {
        hooks.convertTerrains(*ruleset, affectedTiles);
    }
    return true;
}

// --- Debugging & string representation ---

std::string Tile::toString() const {
    const RuntimeHooks hooks = currentTileHooks();
    std::vector<std::string> lineList;
    lineList.push_back("Tile @" + position.toString());
    if (baseTerrain.empty()) {
        return lineList[0] + ", uninitialized";
    }
    if (isCityCenter() && getCity() != nullptr) {
        lineList.push_back(getCityName(hooks, *getCity()));
    }
    lineList.push_back(baseTerrain);
    for (const std::string& terrainFeature : terrainFeatures) {
        lineList.push_back(terrainFeature);
    }
    if (const models::ruleset::tile::TileResource* res = getTileResource(); res != nullptr) {
        if (res->resourceType == models::ruleset::tile::ResourceType::Strategic) {
            lineList.push_back("{" + std::to_string(resourceAmount) + "} {" +
                               resource.value_or("") + "}");
        } else {
            lineList.push_back(resource.value_or(res->name));
        }
    }
    if (naturalWonder.has_value()) {
        lineList.push_back(*naturalWonder);
    }
    if (roadStatus != RoadStatus::None && !isCityCenter()) {
        lineList.push_back(RoadStatusUtil::name(roadStatus));
    }
    if (improvement.has_value()) {
        lineList.push_back(*improvement);
    }
    if (civilianUnit != nullptr) {
        const civilization::Civilization* unitCiv = getUnitCiv(hooks, *civilianUnit);
        lineList.push_back(getUnitName(hooks, *civilianUnit) + " - " +
                           (unitCiv != nullptr ? getCivId(hooks, *unitCiv) : std::string()));
    }
    if (militaryUnit != nullptr) {
        const civilization::Civilization* unitCiv = getUnitCiv(hooks, *militaryUnit);
        lineList.push_back(getUnitName(hooks, *militaryUnit) + " - " +
                           (unitCiv != nullptr ? getCivId(hooks, *unitCiv) : std::string()));
    }
    if (baseTerrainObject_ != nullptr && isImpassible()) {
        lineList.push_back(std::string(kConstImpassable));
    }
    return gdx::str::join(lineList, ", ");
}

// --- JSON serialization ---

nlohmann::json Tile::toJson() const {
    const RuntimeHooks hooks = currentTileHooks();
    nlohmann::json obj = nlohmann::json::object();

    if (militaryUnit != nullptr && hooks.serializeUnit) {
        obj["militaryUnit"] = hooks.serializeUnit(*militaryUnit);
    }
    if (civilianUnit != nullptr && hooks.serializeUnit) {
        obj["civilianUnit"] = hooks.serializeUnit(*civilianUnit);
    }
    if (!airUnits.empty() && hooks.serializeUnit) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& airUnit : airUnits) {
            if (airUnit != nullptr) {
                arr.push_back(hooks.serializeUnit(*airUnit));
            }
        }
        if (!arr.empty()) {
            obj["airUnits"] = std::move(arr);
        }
    }
    if (position != HexCoord::Zero) {
        obj["position"] = position.toJson();
    }
    if (!baseTerrain.empty()) {
        obj["baseTerrain"] = baseTerrain;
    }
    if (!terrainFeatures.empty()) {
        obj["terrainFeatures"] = terrainFeatures;
    }
    if (!exploredBy_.empty()) {
        obj["exploredBy"] = exploredBy_.toVector();
    }
    if (naturalWonder.has_value()) {
        obj["naturalWonder"] = *naturalWonder;
    }
    if (resource.has_value()) {
        obj["resource"] = *resource;
    }
    if (resourceAmount != 0) {
        obj["resourceAmount"] = resourceAmount;
    }
    if (improvement.has_value()) {
        obj["improvement"] = *improvement;
    }
    if (improvementIsPillaged) {
        obj["improvementIsPillaged"] = true;
    }
    if (!improvementQueue.empty()) {
        nlohmann::json queueArr = nlohmann::json::array();
        for (const ImprovementQueueEntry& entry : improvementQueue) {
            queueArr.push_back(entry.toJson());
        }
        obj["improvementQueue"] = std::move(queueArr);
    }
    if (roadStatus != RoadStatus::None) {
        obj["roadStatus"] = RoadStatusUtil::toJson(roadStatus);
    }
    if (roadIsPillaged) {
        obj["roadIsPillaged"] = true;
    }
    if (!roadOwner_.empty()) {
        obj["roadOwner"] = roadOwner_;
    }
    if (hasBottomRightRiver) {
        obj["hasBottomRightRiver"] = true;
    }
    if (hasBottomRiver) {
        obj["hasBottomRiver"] = true;
    }
    if (hasBottomLeftRiver) {
        obj["hasBottomLeftRiver"] = true;
    }
    if (!history.empty()) {
        obj["history"] = history.toJson();
    }
    if (continent_ != -1) {
        obj["continent"] = continent_;
    }

    return obj;
}

void Tile::loadFromJson(const nlohmann::json& j) {
    const RuntimeHooks hooks = currentTileHooks();

    // Reset serialized and transient fields to prototype defaults
    militaryUnit.reset();
    civilianUnit.reset();
    airUnits.clear();
    position = HexCoord::Zero;
    baseTerrain.clear();
    terrainFeatures.clear();
    exploredBy_.clear();
    naturalWonder = std::nullopt;
    resource = std::nullopt;
    resourceAmount = 0;
    improvement = std::nullopt;
    improvementIsPillaged = false;
    improvementQueue.clear();
    roadStatus = RoadStatus::None;
    roadIsPillaged = false;
    roadOwner_.clear();
    roadOwnerObject_ = nullptr;
    hasBottomRightRiver = false;
    hasBottomRiver = false;
    hasBottomLeftRiver = false;
    history.clear();
    continent_ = -1;

    isCityCenterInternal_ = false;
    owningCity = nullptr;
    baseTerrainObject_ = nullptr;
    isLand = false;
    isWater = false;
    isOcean = false;
    unitHeight = 0;
    tileHeight = 0;
    terrainFeatureObjects.clear();
    allTerrains.clear();
    lastTerrain = nullptr;
    cachedTerrainData_ = TerrainListData::emptyPtr();
    neighborsCache_.reset();
    isAdjacentToCoastCache_.reset();
    tileResourceCache_ = nullptr;
    tileImprovementCache_ = nullptr;
    isAdjacentToRiver_ = false;
    isAdjacentToRiverKnown_ = false;
    stats.invalidateCache();

    if (!j.is_object()) {
        return;
    }

    if (j.contains("militaryUnit") && !j.at("militaryUnit").is_null() && hooks.deserializeUnit) {
        militaryUnit = hooks.deserializeUnit(j.at("militaryUnit"));
    }
    if (j.contains("civilianUnit") && !j.at("civilianUnit").is_null() && hooks.deserializeUnit) {
        civilianUnit = hooks.deserializeUnit(j.at("civilianUnit"));
    }
    if (j.contains("airUnits") && j.at("airUnits").is_array() && hooks.deserializeUnit) {
        airUnits.reserve(j.at("airUnits").size());
        for (const nlohmann::json& unitJson : j.at("airUnits")) {
            if (!unitJson.is_null()) {
                if (auto unitPtr = hooks.deserializeUnit(unitJson)) {
                    airUnits.push_back(std::move(unitPtr));
                }
            }
        }
    }
    if (j.contains("position") && !j.at("position").is_null()) {
        position = HexCoord::fromJson(j.at("position"));
    }
    if (j.contains("baseTerrain") && !j.at("baseTerrain").is_null()) {
        baseTerrain = parseJsonString(j.at("baseTerrain"));
    }
    if (j.contains("terrainFeatures") && j.at("terrainFeatures").is_array()) {
        terrainFeatures.reserve(j.at("terrainFeatures").size());
        for (const nlohmann::json& featElem : j.at("terrainFeatures")) {
            std::string feat = parseJsonString(featElem);
            if (!feat.empty()) {
                terrainFeatures.push_back(std::move(feat));
            }
        }
    }
    if (j.contains("exploredBy") && !j.at("exploredBy").is_null()) {
        const nlohmann::json& exploredVal = j.at("exploredBy");
        if (exploredVal.is_array()) {
            for (const nlohmann::json& civElem : exploredVal) {
                std::string civId = parseJsonString(civElem);
                if (!civId.empty()) {
                    exploredBy_.insert(std::move(civId));
                }
            }
        } else if (exploredVal.is_object() && exploredVal.contains("items") &&
                   exploredVal.at("items").is_array()) {
            for (const nlohmann::json& civElem : exploredVal.at("items")) {
                std::string civId = parseJsonString(civElem);
                if (!civId.empty()) {
                    exploredBy_.insert(std::move(civId));
                }
            }
        }
    }
    if (j.contains("naturalWonder")) {
        naturalWonder = parseOptionalJsonString(j.at("naturalWonder"));
    }
    if (j.contains("resource")) {
        resource = parseOptionalJsonString(j.at("resource"));
    }
    if (j.contains("resourceAmount")) {
        resourceAmount = parseJsonInt(j.at("resourceAmount"), 0);
    }
    if (j.contains("improvement")) {
        improvement = parseOptionalJsonString(j.at("improvement"));
    }
    if (j.contains("improvementIsPillaged")) {
        improvementIsPillaged = parseJsonBool(j.at("improvementIsPillaged"), false);
    }
    if (j.contains("improvementQueue") && j.at("improvementQueue").is_array()) {
        improvementQueue.reserve(j.at("improvementQueue").size());
        for (const nlohmann::json& entryJson : j.at("improvementQueue")) {
            improvementQueue.push_back(ImprovementQueueEntry::fromJson(entryJson));
        }
    }
    if (j.contains("roadStatus") && !j.at("roadStatus").is_null()) {
        roadStatus = RoadStatusUtil::fromJson(j.at("roadStatus"));
    }
    if (j.contains("roadIsPillaged")) {
        roadIsPillaged = parseJsonBool(j.at("roadIsPillaged"), false);
    }
    if (j.contains("roadOwner") && !j.at("roadOwner").is_null()) {
        roadOwner_ = parseJsonString(j.at("roadOwner"));
    }
    if (j.contains("hasBottomRightRiver")) {
        hasBottomRightRiver = parseJsonBool(j.at("hasBottomRightRiver"), false);
    }
    if (j.contains("hasBottomRiver")) {
        hasBottomRiver = parseJsonBool(j.at("hasBottomRiver"), false);
    }
    if (j.contains("hasBottomLeftRiver")) {
        hasBottomLeftRiver = parseJsonBool(j.at("hasBottomLeftRiver"), false);
    }
    if (j.contains("history") && !j.at("history").is_null()) {
        history = TileHistory::fromJson(j.at("history"));
    }
    if (j.contains("continent")) {
        continent_ = parseJsonInt(j.at("continent"), -1);
    }
}

Tile Tile::fromJson(const nlohmann::json& j) {
    Tile tile;
    tile.loadFromJson(j);
    return tile;
}

// --- RuntimeHooks registration and management ---

void Tile::registerRuntimeHooks() {
    // 1. HexMath hooks
    {
        auto hooks = HexMath::getRuntimeHooks();
        if (!hooks.getTileZeroBasedIndex) {
            hooks.getTileZeroBasedIndex = [](const Tile& tile) { return tile.zeroBasedIndex; };
        }
        if (!hooks.getNeighborTileClockPosition) {
            hooks.getNeighborTileClockPosition = [](const Tile& tile, const Tile& neighbor) {
                return getNeighborClockPosition(currentTileHooks(), tile, neighbor);
            };
        }
        HexMath::setRuntimeHooks(std::move(hooks));
    }

    // 2. TileHistory hooks
    {
        auto hooks = TileHistory::getRuntimeHooks();
        if (!hooks.getTileOwnerCivId) {
            hooks.getTileOwnerCivId = [](const Tile& tile) -> std::optional<std::string> {
                if (const civilization::Civilization* owner = tile.getOwner()) {
                    std::string id = getCivId(currentTileHooks(), *owner);
                    if (!id.empty()) {
                        return id;
                    }
                }
                return std::nullopt;
            };
        }
        if (!hooks.isTileCityCenter) {
            hooks.isTileCityCenter = [](const Tile& tile) { return tile.isCityCenter(); };
        }
        if (!hooks.isTileCityCapital) {
            hooks.isTileCityCapital = [](const Tile& tile) {
                const city::City* city = tile.getCity();
                if (city == nullptr) {
                    return false;
                }
                const auto triggerHooks =
                    models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
                return triggerHooks.isCityCapital && triggerHooks.isCityCapital(city);
            };
        }
        if (!hooks.getTileTurn) {
            hooks.getTileTurn = [](const Tile& tile) -> int {
                const auto tHooks = currentTileHooks();
                if (tile.tileMap == nullptr || !tileMapHasGameInfo(tHooks, *tile.tileMap)) {
                    return 0;
                }
                const GameInfo* gi = getTileMapGameInfo(tHooks, *tile.tileMap);
                if (gi == nullptr) {
                    return 0;
                }
                const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
                if (ctxHooks.getGameInfoTurns) {
                    if (const auto turns = ctxHooks.getGameInfoTurns(gi)) {
                        return *turns;
                    }
                }
                const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
                if (condHooks.getGameInfoTurns) {
                    return condHooks.getGameInfoTurns(*gi);
                }
                return 0;
            };
        }
        TileHistory::setRuntimeHooks(std::move(hooks));
    }

    // 3. TileNormalizer hooks
    {
        auto hooks = TileNormalizer::getRuntimeHooks();
        if (!hooks.getNaturalWonderName) {
            hooks.getNaturalWonderName = [](const Tile& tile) { return tile.naturalWonder; };
        }
        if (!hooks.setNaturalWonderName) {
            hooks.setNaturalWonderName = [](Tile& tile, std::optional<std::string> nameVal) {
                tile.naturalWonder = std::move(nameVal);
            };
        }
        if (!hooks.getNaturalWonder) {
            hooks.getNaturalWonder =
                [](const Tile& tile) -> const models::ruleset::tile::Terrain* {
                if (!tile.isNaturalWonder() || tile.ruleset == nullptr) {
                    return nullptr;
                }
                return tile.ruleset->terrains.getPtr(*tile.naturalWonder);
            };
        }
        if (!hooks.getBaseTerrain) {
            hooks.getBaseTerrain = [](const Tile& tile) { return tile.baseTerrain; };
        }
        if (!hooks.setBaseTerrain) {
            hooks.setBaseTerrain = [](Tile& tile, const std::string& baseTerrainName) {
                tile.baseTerrain = baseTerrainName;
            };
        }
        if (!hooks.getTerrainFeatures) {
            hooks.getTerrainFeatures = [](const Tile& tile) { return tile.terrainFeatures; };
        }
        if (!hooks.setTerrainFeatures) {
            hooks.setTerrainFeatures = [](Tile& tile, const std::vector<std::string>& features) {
                tile.setTerrainFeatures(features);
            };
        }
        if (!hooks.removeTerrainFeatures) {
            hooks.removeTerrainFeatures = [](Tile& tile) { tile.removeTerrainFeatures(); };
        }
        if (!hooks.getResource) {
            hooks.getResource = [](const Tile& tile) { return tile.resource; };
        }
        if (!hooks.getTileResource) {
            hooks.getTileResource = [](const Tile& tile) { return tile.getTileResource(); };
        }
        if (!hooks.clearTileResource) {
            hooks.clearTileResource = [](Tile& tile) { tile.clearTileResource(); };
        }
        if (!hooks.getImprovement) {
            hooks.getImprovement = [](const Tile& tile) { return tile.improvement; };
        }
        if (!hooks.setImprovementName) {
            hooks.setImprovementName = [](Tile& tile, std::optional<std::string> nameVal) {
                tile.improvement = std::move(nameVal);
                tile.invalidateTileImprovementCache();
            };
        }
        if (!hooks.stopWorkingOnImprovement) {
            hooks.stopWorkingOnImprovement = [](Tile& tile) { tile.stopWorkingOnImprovement(); };
        }
        if (!hooks.getImprovementInProgress) {
            hooks.getImprovementInProgress = [](const Tile& tile) {
                return tile.getImprovementInProgress();
            };
        }
        if (!hooks.getImprovementQueue) {
            hooks.getImprovementQueue = [](const Tile& tile) {
                std::vector<TileNormalizer::ImprovementQueueItem> out;
                out.reserve(tile.improvementQueue.size());
                for (const Tile::ImprovementQueueEntry& entry : tile.improvementQueue) {
                    out.push_back(TileNormalizer::ImprovementQueueItem{
                        entry.improvement, entry.getTurnsToImprovement()});
                }
                return out;
            };
        }
        if (!hooks.clearImprovementQueue) {
            hooks.clearImprovementQueue = [](Tile& tile) { tile.improvementQueue.clear(); };
        }
        if (!hooks.addImprovementQueueEntry) {
            hooks.addImprovementQueueEntry =
                [](Tile& tile, const TileNormalizer::ImprovementQueueItem& item) {
                    tile.queueImprovement(item.improvement, item.turnsToImprovement);
                };
        }
        if (!hooks.canImprovementBeBuiltHere) {
            hooks.canImprovementBeBuiltHere =
                [](const Tile& tile,
                   const models::ruleset::tile::TileImprovement& imp,
                   const models::ruleset::unique::GameContext& ctx,
                   bool isNormalizeCheck) {
                    return tile.improvementFunctions.canImprovementBeBuiltHere(
                        imp, ctx, isNormalizeCheck);
                };
        }
        if (!hooks.isWater) {
            hooks.isWater = [](const Tile& tile) { return tile.isWater; };
        }
        if (!hooks.isImpassible) {
            hooks.isImpassible = [](const Tile& tile) { return tile.isImpassible(); };
        }
        if (!hooks.removeRoad) {
            hooks.removeRoad = [](Tile& tile) { tile.removeRoad(); };
        }
        TileNormalizer::setRuntimeHooks(std::move(hooks));
    }

    // 4. TileResource hooks
    {
        auto hooks = models::ruleset::tile::TileResource::getRuntimeHooks();
        if (!hooks.canTileBuildImprovement) {
            hooks.canTileBuildImprovement =
                [](const Tile& tile,
                   const models::ruleset::tile::TileImprovement& imp,
                   const models::ruleset::unique::GameContext& ctx) {
                    return tile.improvementFunctions.canBuildImprovement(imp, ctx);
                };
        }
        if (!hooks.getTileLastTerrainName) {
            hooks.getTileLastTerrainName = [](const Tile& tile) {
                return tile.lastTerrain != nullptr ? tile.lastTerrain->name : tile.baseTerrain;
            };
        }
        if (!hooks.getTileAllTerrains) {
            hooks.getTileAllTerrains = [](const Tile& tile) { return tile.allTerrains; };
        }
        if (!hooks.getTileContinent) {
            hooks.getTileContinent = [](const Tile& tile) { return tile.getContinent(); };
        }
        if (!hooks.getTileTemperature) {
            hooks.getTileTemperature = [](const Tile& tile) { return tile.temperature; };
        }
        if (!hooks.getTileHumidity) {
            hooks.getTileHumidity = [](const Tile& tile) { return tile.humidity; };
        }
        models::ruleset::tile::TileResource::setRuntimeHooks(std::move(hooks));
    }

    // 5. GameContext hooks
    {
        auto hooks = models::ruleset::unique::GameContext::getRuntimeHooks();
        if (!hooks.getTileCity) {
            hooks.getTileCity = [](const Tile* tile) -> city::City* {
                return tile != nullptr ? tile->getCity() : nullptr;
            };
        }
        if (!hooks.getTileMapGameInfo) {
            hooks.getTileMapGameInfo = [](const Tile* tile) -> GameInfo* {
                if (tile == nullptr || tile->tileMap == nullptr) {
                    return nullptr;
                }
                const auto tHooks = currentTileHooks();
                if (!tileMapHasGameInfo(tHooks, *tile->tileMap)) {
                    return nullptr;
                }
                return getTileMapGameInfo(tHooks, *tile->tileMap);
            };
        }
        if (!hooks.getTilePositionHash) {
            hooks.getTilePositionHash = [](const Tile* tile) -> std::optional<std::int32_t> {
                return tile != nullptr ? std::optional<std::int32_t>(tile->position.hashCode())
                                       : std::nullopt;
            };
        }
        models::ruleset::unique::GameContext::setRuntimeHooks(std::move(hooks));
    }

    // 6. Unique hooks
    {
        auto hooks = models::ruleset::unique::Unique::getRuntimeHooks();
        if (!hooks.countAdjacentTilesMatchingFilter) {
            hooks.countAdjacentTilesMatchingFilter = [](const Tile& tile,
                                                        const std::string& filter) {
                int count = 0;
                for (const Tile* neighbor : tile.neighbors()) {
                    if (neighbor != nullptr && neighbor->matchesFilter(filter)) {
                        ++count;
                    }
                }
                return count;
            };
        }
        models::ruleset::unique::Unique::setRuntimeHooks(std::move(hooks));
    }

    // 7. Conditionals hooks
    {
        auto hooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
        if (!hooks.getTileUnits) {
            hooks.getTileUnits = [](const Tile& tile) {
                std::vector<const mapunit::MapUnit*> out;
                for (mapunit::MapUnit* u : tile.getUnits()) {
                    if (u != nullptr) {
                        out.push_back(u);
                    }
                }
                return out;
            };
        }
        if (!hooks.getTileMilitaryUnit) {
            hooks.getTileMilitaryUnit = [](const Tile& tile) -> const mapunit::MapUnit* {
                return tile.militaryUnit.get();
            };
        }
        if (!hooks.tileMatchesFilter) {
            hooks.tileMatchesFilter = [](const Tile& tile,
                                         std::string_view filter,
                                         const civilization::Civilization* observingCiv) {
                return tile.matchesFilter(filter, observingCiv);
            };
        }
        if (!hooks.tileIsAdjacentTo) {
            hooks.tileIsAdjacentTo = [](const Tile& tile,
                                        std::string_view terrainFilter,
                                        const civilization::Civilization* observingCiv) {
                return tile.isAdjacentTo(terrainFilter, observingCiv);
            };
        }
        if (!hooks.getTilesInDistance) {
            hooks.getTilesInDistance = [](const Tile& tile, int distance) {
                std::vector<const Tile*> out;
                for (Tile* t : tile.getTilesInDistance(distance)) {
                    if (t != nullptr) {
                        out.push_back(t);
                    }
                }
                return out;
            };
        }
        if (!hooks.getTileNeighbors) {
            hooks.getTileNeighbors = [](const Tile& tile) {
                std::vector<const Tile*> out;
                for (Tile* n : tile.neighbors()) {
                    if (n != nullptr) {
                        out.push_back(n);
                    }
                }
                return out;
            };
        }
        if (!hooks.getTileContinent) {
            hooks.getTileContinent = [](const Tile& tile) { return tile.getContinent(); };
        }
        models::ruleset::unique::Conditionals::setRuntimeHooks(std::move(hooks));
    }

    // 8. UniqueTriggerActivation tile hooks
    {
        auto hooks = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
        if (!hooks.getTileCity) {
            hooks.getTileCity = [](const Tile* tile) -> city::City* {
                return tile != nullptr ? tile->getCity() : nullptr;
            };
        }
        if (!hooks.getTileOwningCity) {
            hooks.getTileOwningCity = [](const Tile* tile) -> city::City* {
                return tile != nullptr ? tile->owningCity : nullptr;
            };
        }
        if (!hooks.getTileOwner) {
            hooks.getTileOwner = [](const Tile* tile) -> civilization::Civilization* {
                return tile != nullptr ? tile->getOwner() : nullptr;
            };
        }
        if (!hooks.getTilePosition) {
            hooks.getTilePosition = [](const Tile* tile) {
                return tile != nullptr ? models::ruleset::unique::TriggerHexCoord(
                                             tile->position.x, tile->position.y)
                                       : models::ruleset::unique::TriggerHexCoord();
            };
        }
        if (!hooks.getTilePositionHash) {
            hooks.getTilePositionHash = [](const Tile* tile) -> std::optional<std::int32_t> {
                return tile != nullptr ? std::optional<std::int32_t>(tile->position.hashCode())
                                       : std::nullopt;
            };
        }
        if (!hooks.getTilesInDistance) {
            hooks.getTilesInDistance = [](const Tile* tile, int radius) {
                return tile != nullptr ? tile->getTilesInDistance(radius) : std::vector<Tile*>{};
            };
        }
        if (!hooks.getTilesAtDistance) {
            hooks.getTilesAtDistance = [](const Tile* tile, int distance) {
                return tile != nullptr ? tile->getTilesAtDistance(distance) : std::vector<Tile*>{};
            };
        }
        if (!hooks.getTileNeighbors) {
            hooks.getTileNeighbors = [](const Tile* tile) {
                return tile != nullptr ? tile->getNeighbors() : std::vector<Tile*>{};
            };
        }
        if (!hooks.getTileAerialDistance) {
            hooks.getTileAerialDistance = [](const Tile* a, const Tile* b) {
                return (a != nullptr && b != nullptr) ? a->aerialDistanceTo(*b) : 0;
            };
        }
        if (!hooks.getTileUnits) {
            hooks.getTileUnits = [](const Tile* tile) {
                return tile != nullptr ? tile->getUnits() : std::vector<mapunit::MapUnit*>{};
            };
        }
        if (!hooks.isTileExplored) {
            hooks.isTileExplored = [](const Tile* tile, const civilization::Civilization* civ) {
                return tile != nullptr && civ != nullptr && tile->isExplored(*civ);
            };
        }
        if (!hooks.setTileExplored) {
            hooks.setTileExplored = [](Tile* tile, civilization::Civilization* civ, bool explored) {
                if (tile != nullptr && civ != nullptr) {
                    tile->setExplored(*civ, explored);
                }
            };
        }
        if (!hooks.tileMatchesFilter) {
            hooks.tileMatchesFilter = [](const Tile* tile,
                                         const std::string& filter,
                                         const civilization::Civilization* civ) {
                return tile != nullptr && tile->matchesFilter(filter, civ);
            };
        }
        if (!hooks.getTileImprovementName) {
            hooks.getTileImprovementName = [](const Tile* tile) -> std::optional<std::string> {
                return tile != nullptr ? tile->improvement : std::nullopt;
            };
        }
        if (!hooks.getTileResource) {
            hooks.getTileResource =
                [](const Tile* tile) -> const models::ruleset::tile::TileResource* {
                return tile != nullptr ? tile->getTileResource() : nullptr;
            };
        }
        if (!hooks.clearTileResource) {
            hooks.clearTileResource = [](Tile* tile) {
                if (tile != nullptr) {
                    tile->clearTileResource();
                }
            };
        }
        if (!hooks.setTileResource) {
            hooks.setTileResource = [](Tile* tile,
                                       const models::ruleset::tile::TileResource* res,
                                       bool majorDeposit) {
                if (tile == nullptr) {
                    return;
                }
                if (res != nullptr) {
                    tile->setTileResource(*res, majorDeposit);
                } else {
                    tile->clearTileResource();
                }
            };
        }
        if (!hooks.getTileImprovement) {
            hooks.getTileImprovement =
                [](const Tile* tile) -> const models::ruleset::tile::TileImprovement* {
                return tile != nullptr ? tile->getTileImprovement() : nullptr;
            };
        }
        if (!hooks.removeTileImprovement) {
            hooks.removeTileImprovement = [](Tile* tile) {
                if (tile != nullptr) {
                    tile->removeImprovement();
                }
            };
        }
        if (!hooks.removeTileRoad) {
            hooks.removeTileRoad = [](Tile* tile) {
                if (tile != nullptr) {
                    tile->removeRoad();
                }
            };
        }
        if (!hooks.getTileBaseTerrainName) {
            hooks.getTileBaseTerrainName = [](const Tile* tile) {
                return tile != nullptr ? tile->baseTerrain : std::string();
            };
        }
        if (!hooks.isTileCityCenter) {
            hooks.isTileCityCenter = [](const Tile* tile) {
                return tile != nullptr && tile->isCityCenter();
            };
        }
        if (!hooks.tileHasTerrainFeature) {
            hooks.tileHasTerrainFeature = [](const Tile* tile, const std::string& terrainName) {
                return tile != nullptr && gdx::contains(tile->terrainFeatures, terrainName);
            };
        }
        if (!hooks.getTileLastTerrainName) {
            hooks.getTileLastTerrainName = [](const Tile* tile) {
                if (tile == nullptr) {
                    return std::string();
                }
                return tile->lastTerrain != nullptr ? tile->lastTerrain->name : tile->baseTerrain;
            };
        }
        if (!hooks.setTileBaseTerrain) {
            hooks.setTileBaseTerrain = [](Tile* tile,
                                          const models::ruleset::tile::Terrain* terrain) {
                if (tile != nullptr && terrain != nullptr) {
                    tile->setBaseTerrain(*terrain);
                }
            };
        }
        if (!hooks.addTileTerrainFeature) {
            hooks.addTileTerrainFeature = [](Tile* tile, const std::string& terrainName) {
                if (tile != nullptr) {
                    tile->addTerrainFeature(terrainName);
                }
            };
        }
        if (!hooks.normalizeTileToRuleset) {
            hooks.normalizeTileToRuleset = [](Tile* tile, const models::ruleset::Ruleset* rs) {
                if (tile != nullptr && rs != nullptr) {
                    TileNormalizer::normalizeToRuleset(*tile, *rs);
                }
            };
        }
        if (!hooks.isTileLand) {
            hooks.isTileLand = [](const Tile* tile) { return tile != nullptr && tile->isLand; };
        }
        if (!hooks.isTileConnectedByRiver) {
            hooks.isTileConnectedByRiver = [](const Tile* tile, const Tile* neighbor) {
                return tile != nullptr && neighbor != nullptr &&
                       tile->isConnectedByRiver(*neighbor);
            };
        }
        models::ruleset::unique::UniqueTriggerActivation::setRuntimeHooks(std::move(hooks));
    }
}

void Tile::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tileHooksMutex());
    tileHooksSlot() = std::move(hooks);
}

Tile::RuntimeHooks Tile::getRuntimeHooks() {
    return currentTileHooks();
}

void Tile::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tileHooksMutex());
    tileHooksSlot() = RuntimeHooks{};
}

std::ostream& operator<<(std::ostream& os, const Tile::ImprovementQueueEntry& entry) {
    return os << entry.toString();
}

std::ostream& operator<<(std::ostream& os, const Tile& tile) {
    return os << tile.toString();
}

void to_json(nlohmann::json& j, const Tile::ImprovementQueueEntry& entry) {
    j = entry.toJson();
}

void from_json(const nlohmann::json& j, Tile::ImprovementQueueEntry& entry) {
    entry = Tile::ImprovementQueueEntry::fromJson(j);
}

void to_json(nlohmann::json& j, const Tile& tile) {
    j = tile.toJson();
}

void from_json(const nlohmann::json& j, Tile& tile) {
    tile.loadFromJson(j);
}

} // namespace unciv::logic::map::tile
