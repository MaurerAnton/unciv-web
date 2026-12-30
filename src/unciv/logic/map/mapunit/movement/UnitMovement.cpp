#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/BFS.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapPathing.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/MapUnitCache.hpp"
#include "unciv/logic/map/mapunit/movement/MovementCost.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <array>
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
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit::movement {

namespace {

using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;

// Canonical UnitActionType.Automate.value
constexpr std::string_view kActionAutomate = "Automate";

// Canonical ordinal for RelationshipLevel::Friend (0=Unforgivable..6=Friend, 7=Ally)
constexpr std::int32_t kRelationshipFriendOrdinal = 6;

constexpr civilization::diplomacy::RelationshipLevel friendRelationship() noexcept {
    return static_cast<civilization::diplomacy::RelationshipLevel>(kRelationshipFriendOrdinal);
}

std::mutex& unitMovementHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitMovement::RuntimeHooks& unitMovementHooksSlot() {
    static UnitMovement::RuntimeHooks hooks;
    return hooks;
}

UnitMovement::RuntimeHooks currentUnitMovementHooks() {
    std::lock_guard<std::mutex> lock(unitMovementHooksMutex());
    return unitMovementHooksSlot();
}

void ensureUnitMovementRuntimeHooksOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { UnitMovement::registerRuntimeHooks(); });
}

UnitMovement* ensureMovementImpl(MapUnit& unit) {
    if (UnitMovement* impl = unit.movement.getImpl()) {
        return impl;
    }
    auto created = std::make_shared<UnitMovement>(unit);
    UnitMovement* raw = created.get();
    unit.movement.setImpl(std::move(created));
    return raw;
}

UnitMovement* ensureMovementImpl(const MapUnit& unit) {
    if (UnitMovement* impl = unit.movement.getImpl()) {
        return impl;
    }
    auto created = std::make_shared<UnitMovement>(const_cast<MapUnit&>(unit));
    UnitMovement* raw = created.get();
    const_cast<MapUnit&>(unit).movement.setImpl(std::move(created));
    return raw;
}

using TimerCallback = std::function<void(std::string_view, const std::function<void()>&)>;

TimerCallback resolveTimerCallback(const UnitMovement::RuntimeHooks& hooks) {
    if (hooks.timeThis) {
        return hooks.timeThis;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.timeThis) {
        return mapUnitHooks.timeThis;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.timeThis) {
        return tileHooks.timeThis;
    }
    const auto uniqueHooks = Unique::getRuntimeHooks();
    if (uniqueHooks.timeThis) {
        return uniqueHooks.timeThis;
    }
    return {};
}

template <typename Fn>
auto runTimed(const UnitMovement::RuntimeHooks& hooks, std::string_view spanName, Fn&& fn)
    -> decltype(fn()) {
    using ResultT = decltype(fn());
    const TimerCallback timer = resolveTimerCallback(hooks);
    if (timer) {
        if constexpr (std::is_void_v<ResultT>) {
            timer(spanName, [&]() { fn(); });
            return;
        } else {
            std::optional<ResultT> result;
            timer(spanName, [&]() { result.emplace(fn()); });
            return std::move(*result);
        }
    }
    return fn();
}

// ============================================================================
// Cross-layer RuntimeHooks resolvers with graceful fallbacks
// ============================================================================

const models::metadata::GameSettings* resolveGameSettings(const UnitMovement::RuntimeHooks& hooks) {
    if (hooks.getGameSettings) {
        return hooks.getGameSettings();
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getGameSettings) {
        return mapUnitHooks.getGameSettings();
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

bool resolveUseAStarPathfinding(const UnitMovement::RuntimeHooks& hooks) {
    const models::metadata::GameSettings* settings = resolveGameSettings(hooks);
    return settings != nullptr && settings->useAStarPathfinding;
}

bool resolveCivHasExplored(const UnitMovement::RuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const tile::Tile& tile) {
    if (hooks.civHasExplored) {
        return hooks.civHasExplored(civ, tile);
    }
    const auto pathHooks = MapPathing::getRuntimeHooks();
    if (pathHooks.civHasExplored) {
        return pathHooks.civHasExplored(civ, tile);
    }
    return tile.isExplored(civ);
}

bool resolveIsCivHuman(const UnitMovement::RuntimeHooks& hooks,
                       const civilization::Civilization& civ) {
    if (hooks.isCivHuman) {
        return hooks.isCivHuman(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivPlayerType) {
        return tileHooks.getCivPlayerType(civ) == models::metadata::PlayerType::Human;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivAI) {
        return !triggerHooks.isCivAI(&civ);
    }
    return false;
}

bool resolveIsCivCityState(const UnitMovement::RuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.isCivCityState) {
        return mapUnitHooks.isCivCityState(civ);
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

bool resolveIsCivAtWarWith(const UnitMovement::RuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const civilization::Civilization& other) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.isCivAtWarWith) {
        return mapUnitHooks.isCivAtWarWith(civ, other);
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

bool resolveIsCivGodMode(const UnitMovement::RuntimeHooks& hooks,
                         const civilization::Civilization& civ) {
    if (hooks.isCivGodMode) {
        return hooks.isCivGodMode(civ);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.isCivGodMode) {
        return baseUnitHooks.isCivGodMode(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isGameInfoGodMode) {
        GameInfo* gi = nullptr;
        const auto mapUnitHooks = MapUnit::getRuntimeHooks();
        if (mapUnitHooks.getCivGameInfo) {
            gi = mapUnitHooks.getCivGameInfo(civ);
        } else if (tileHooks.getCivGameInfo) {
            gi = tileHooks.getCivGameInfo(civ);
        } else if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
            gi = ctxHooks.getCivGameInfo(&civ);
        }
        if (gi != nullptr) {
            return tileHooks.isGameInfoGodMode(*gi);
        }
    }
    return false;
}

bool resolveCivPassThroughImpassableUnlocked(const UnitMovement::RuntimeHooks& hooks,
                                             const civilization::Civilization& civ) {
    if (hooks.civPassThroughImpassableUnlocked) {
        return hooks.civPassThroughImpassableUnlocked(civ);
    }
    return false;
}

bool resolveCivPassableImpassablesContains(const UnitMovement::RuntimeHooks& hooks,
                                           const civilization::Civilization& civ,
                                           std::string_view terrainName) {
    if (hooks.civPassableImpassablesContains) {
        return hooks.civPassableImpassablesContains(civ, terrainName);
    }
    return false;
}

bool resolveCivTechUnitsCanEmbark(const UnitMovement::RuntimeHooks& hooks,
                                  const civilization::Civilization& civ) {
    if (hooks.civTechUnitsCanEmbark) {
        return hooks.civTechUnitsCanEmbark(civ);
    }
    return false;
}

bool resolveCivTechEmbarkedUnitsCanEnterOcean(const UnitMovement::RuntimeHooks& hooks,
                                              const civilization::Civilization& civ) {
    if (hooks.civTechEmbarkedUnitsCanEnterOcean) {
        return hooks.civTechEmbarkedUnitsCanEnterOcean(civ);
    }
    return false;
}

bool resolveCivTechAllUnitsCanEnterOcean(const UnitMovement::RuntimeHooks& hooks,
                                         const civilization::Civilization& civ) {
    if (hooks.civTechAllUnitsCanEnterOcean) {
        return hooks.civTechAllUnitsCanEnterOcean(civ);
    }
    return false;
}

bool resolveCivTechSpecificUnitsCanEnterOcean(const UnitMovement::RuntimeHooks& hooks,
                                              const civilization::Civilization& civ) {
    if (hooks.civTechSpecificUnitsCanEnterOcean) {
        return hooks.civTechSpecificUnitsCanEnterOcean(civ);
    }
    return false;
}

bool resolveCivViewableTilesContains(const UnitMovement::RuntimeHooks& hooks,
                                     const civilization::Civilization& civ,
                                     const tile::Tile& tile) {
    if (hooks.civViewableTilesContains) {
        return hooks.civViewableTilesContains(civ, tile);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.civViewableTilesContains) {
        return mapUnitHooks.civViewableTilesContains(civ, tile);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.civViewableTilesContains) {
        return tileHooks.civViewableTilesContains(civ, tile);
    }
    return false;
}

void resolveForEachCivMatchingUnique(
    const UnitMovement::RuntimeHooks& hooks,
    const MapUnit& unit,
    UniqueType uniqueType,
    const std::function<void(const Unique&)>& op) {
    if (unit.civ == nullptr) {
        return;
    }
    if (hooks.forEachCivMatchingUnique) {
        const auto mapUnitHooks = MapUnit::getRuntimeHooks();
        const GameContext state =
            mapUnitHooks.getCivState
                ? mapUnitHooks.getCivState(*unit.civ)
                : GameContext(unit.civ);
        hooks.forEachCivMatchingUnique(*unit.civ, uniqueType, state, op);
        return;
    }
    unit.forEachCivMatchingUnique(uniqueType, op);
}

bool resolveCivHasUnique(const UnitMovement::RuntimeHooks& hooks,
                         const MapUnit& unit,
                         UniqueType uniqueType) {
    if (unit.civ == nullptr) {
        return false;
    }
    if (hooks.civHasUnique) {
        return hooks.civHasUnique(*unit.civ, uniqueType);
    }
    bool found = false;
    resolveForEachCivMatchingUnique(hooks, unit, uniqueType, [&](const Unique&) { found = true; });
    return found;
}

void resolveUpdateCivStatsForNextTurn(const UnitMovement::RuntimeHooks& hooks,
                                      civilization::Civilization& civ) {
    if (hooks.updateCivStatsForNextTurn) {
        hooks.updateCivStatsForNextTurn(civ);
        return;
    }
    const auto tileMapHooks = TileMap::getRuntimeHooks();
    if (tileMapHooks.updateCivStatsForNextTurn) {
        tileMapHooks.updateCivStatsForNextTurn(civ);
    }
}

std::vector<city::City*> resolveCivCities(const UnitMovement::RuntimeHooks& hooks,
                                          const civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivCities) {
        return mapUnitHooks.getCivCities(civ);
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

std::vector<tile::Tile*> resolveCityTiles(const UnitMovement::RuntimeHooks& hooks,
                                          const city::City& city) {
    if (hooks.getCityTiles) {
        return hooks.getCityTiles(city);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityCenterTile) {
        if (tile::Tile* center = mapUnitHooks.getCityCenterTile(city)) {
            return {center};
        }
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityCenterTile) {
        if (tile::Tile* center = tileHooks.getCityCenterTile(city)) {
            return {center};
        }
    }
    return {};
}

civilization::Civilization* resolveCityCiv(const UnitMovement::RuntimeHooks& hooks,
                                           const city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityCiv) {
        return mapUnitHooks.getCityCiv(city);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityCiv) {
        return tileHooks.getCityCiv(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    return nullptr;
}

int resolveCityMaxAirUnits(const UnitMovement::RuntimeHooks& hooks,
                           const MapUnit& unit,
                           const city::City& city) {
    if (hooks.getCityMaxAirUnits) {
        return hooks.getCityMaxAirUnits(city);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityMaxAirUnits) {
        return mapUnitHooks.getCityMaxAirUnits(city);
    }
    if (const models::ruleset::Ruleset* rs = unit.getRulesetOrNull()) {
        return rs->modOptions.constants.cityAirUnitCapacity;
    }
    return models::ModConstants::defaults.cityAirUnitCapacity;
}

bool resolveCityHasJustBeenConquered(const UnitMovement::RuntimeHooks& hooks,
                                     const city::City& city) {
    if (hooks.cityHasJustBeenConquered) {
        return hooks.cityHasJustBeenConquered(city);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.cityHasJustBeenConquered) {
        return tileHooks.cityHasJustBeenConquered(city);
    }
    return false;
}

bool resolveIsDiplomacyRelationshipLevelLT(const UnitMovement::RuntimeHooks& hooks,
                                           const civilization::Civilization& tileOwner,
                                           const civilization::Civilization& otherCiv,
                                           civilization::diplomacy::RelationshipLevel level) {
    if (hooks.isDiplomacyRelationshipLevelLT) {
        return hooks.isDiplomacyRelationshipLevelLT(tileOwner, otherCiv, level).value_or(false);
    }
    const auto pathingHooks = pathingmap::PathingMap::getRuntimeHooks();
    if (pathingHooks.getRelationshipIgnoreAfraid) {
        if (const auto rel = pathingHooks.getRelationshipIgnoreAfraid(tileOwner, otherCiv)) {
            return static_cast<int>(*rel) < static_cast<int>(level);
        }
    }
    return false;
}

int resolveTilesAndNeighborUniqueIndex(const tile::Tile& tile, const tile::Tile& neighbor) {
    if (tile.tileMap != nullptr) {
        return HexMath::tilesAndNeighborUniqueIndexDirect(tile, neighbor);
    }
    return HexMath::tilesAndNeighborUniqueIndex(tile, neighbor);
}

struct ScopedBoolOverride {
    bool& target;
    bool previous;

    ScopedBoolOverride(bool& field, bool newValue) noexcept : target(field), previous(field) {
        target = newValue;
    }
    ~ScopedBoolOverride() noexcept { target = previous; }

    ScopedBoolOverride(const ScopedBoolOverride&) = delete;
    ScopedBoolOverride& operator=(const ScopedBoolOverride&) = delete;
};

} // namespace

// ============================================================================
// PathfindingCache
// ============================================================================

bool PathfindingCache::isValid() const {
    return movement_ == unit_.currentMovement && unit_.currentTile == currentTile_;
}

std::vector<tile::Tile*> PathfindingCache::getShortestPathCache(
    const tile::Tile& destination) const {
    const auto hooks = currentUnitMovementHooks();
    if (unit_.civ != nullptr && resolveIsCivHuman(hooks, *unit_.civ)) {
        return {};
    }
    if (isValid() && destination_ == &destination) {
        return shortestPathCache_;
    }
    return {};
}

void PathfindingCache::setShortestPathCache(const tile::Tile& destination,
                                            std::vector<tile::Tile*> newShortestPath) {
    const auto hooks = currentUnitMovementHooks();
    if (unit_.civ != nullptr && resolveIsCivHuman(hooks, *unit_.civ)) {
        return;
    }
    if (isValid()) {
        shortestPathCache_ = std::move(newShortestPath);
        destination_ = &destination;
    }
}

std::optional<PathsToTilesWithinTurn> PathfindingCache::getDistanceToTilesCache() const {
    const auto hooks = currentUnitMovementHooks();
    if ((unit_.civ != nullptr && resolveIsCivHuman(hooks, *unit_.civ)) || !isValid()) {
        return std::nullopt;
    }
    return distanceToTilesCache_;
}

void PathfindingCache::setDistanceToTilesCache(PathsToTilesWithinTurn paths) {
    const auto hooks = currentUnitMovementHooks();
    if ((unit_.civ != nullptr && resolveIsCivHuman(hooks, *unit_.civ)) || !isValid()) {
        return;
    }
    distanceToTilesCache_ = std::move(paths);
}

void PathfindingCache::clear() {
    distanceToTilesCache_.reset();
    movement_ = unit_.currentMovement;
    currentTile_ = unit_.currentTile;
    destination_ = nullptr;
    shortestPathCache_.clear();
}

// ============================================================================
// UnitMovement lifecycle & lazy PathingMap accessors
// ============================================================================

UnitMovement::UnitMovement(MapUnit& unitRef) : unit(unitRef), pathfindingCache_(unitRef) {
    ensureUnitMovementRuntimeHooksOnce();
}

pathingmap::PathingMap& UnitMovement::getAStarPathing() const {
    std::lock_guard<std::mutex> lock(lazyMutex_);
    if (!aStarPathing_) {
        aStarPathing_ = std::make_unique<pathingmap::PathingMap>(
            pathingmap::PathingMap::createUnitPathingMap(unit));
    }
    return *aStarPathing_;
}

pathingmap::PathingMap& UnitMovement::getAStarPathingWithoutZoneControl() const {
    std::lock_guard<std::mutex> lock(lazyMutex_);
    if (!aStarPathingWithoutZoneControl_) {
        aStarPathingWithoutZoneControl_ = std::make_unique<pathingmap::PathingMap>(
            pathingmap::PathingMap::createUnitPathingMap(
                unit, /*considerZoneOfControl=*/false));
    }
    return *aStarPathingWithoutZoneControl_;
}

pathingmap::PathingMap& UnitMovement::getAStarPathingWithoutEscort() const {
    std::lock_guard<std::mutex> lock(lazyMutex_);
    if (!aStarPathingWithoutEscort_) {
        aStarPathingWithoutEscort_ = std::make_unique<pathingmap::PathingMap>(
            pathingmap::PathingMap::createUnitPathingMap(
                unit, /*considerZoneOfControl=*/true, /*includeEscortUnit=*/false));
    }
    return *aStarPathingWithoutEscort_;
}

pathingmap::PathingMap& UnitMovement::getRoadPathing() const {
    std::lock_guard<std::mutex> lock(lazyMutex_);
    if (!roadPathing_) {
        roadPathing_ = std::make_unique<pathingmap::PathingMap>(
            pathingmap::PathingMap::createRoadPathingMap(unit.getCiv(), unit.getTile()));
    }
    return *roadPathing_;
}

UnitMovement& UnitMovement::movementFor(MapUnit& target) const {
    if (&target == &unit) {
        return *const_cast<UnitMovement*>(this);
    }
    return *ensureMovementImpl(target);
}

// ============================================================================
// Exploration & Pathfinding queries
// ============================================================================

bool UnitMovement::isUnknownTileWeShouldAssumeToBePassable(const tile::Tile& tile) const {
    if (unit.civ == nullptr) {
        return false;
    }
    return !resolveCivHasExplored(currentUnitMovementHooks(), *unit.civ, tile);
}

PathsToTilesWithinTurn UnitMovement::getMovementToTilesAtPosition(
    const HexCoord& position,
    float unitMovement,
    bool considerZoneOfControl,
    const utils::BitSet* tilesToIgnoreBitset,
    std::vector<std::optional<bool>>* canPassThroughCache,
    std::unordered_map<int, float>* movementCostCache,
    bool includeOtherEscortUnit) const {
    const RuntimeHooks hooks = currentUnitMovementHooks();
    return runTimed(hooks, "getMovementToTilesAtPosition", [&]() -> PathsToTilesWithinTurn {
        if (resolveUseAStarPathfinding(hooks)) {
            if (!considerZoneOfControl && !includeOtherEscortUnit) {
                throw std::invalid_argument("Failed requirement.");
            }
            pathingmap::PathingMap& pathingMap =
                !considerZoneOfControl
                    ? getAStarPathingWithoutZoneControl()
                    : ((includeOtherEscortUnit || !unit.isEscorting())
                           ? getAStarPathing()
                           : getAStarPathingWithoutEscort());
            return pathingMap.getMovementToTilesAtPosition();
        }

        PathsToTilesWithinTurn distanceToTiles;

        tile::Tile& currentUnitTile = unit.getTile();
        // This is for performance, because this is called all the time
        tile::Tile* unitTile = nullptr;
        if (position == currentUnitTile.position) {
            unitTile = &currentUnitTile;
        } else {
            if (currentUnitTile.tileMap == nullptr) {
                throw std::logic_error(
                    "UnitMovement::getMovementToTilesAtPosition: currentTile.tileMap is null");
            }
            unitTile = &(*currentUnitTile.tileMap)[position];
        }
        distanceToTiles[unitTile] = ParentTileAndTotalMovement(unitTile, unitTile, 0.0f);

        // If I can't move my only option is to stay...
        if (unitMovement == 0.0f || unit.cache.cannotMove) {
            return distanceToTiles;
        }
        // If our escort can't move, ditto
        if (includeOtherEscortUnit && unit.isEscorting()) {
            const MapUnit* otherEscort = unit.getOtherEscortUnit();
            if (otherEscort != nullptr && otherEscort->currentMovement == 0.0f) {
                return distanceToTiles;
            }
        }

        // Loop-invariant across the whole search: escort state and the usable movement cap never
        // change during one call.
        float usableMovement = unitMovement;
        if (includeOtherEscortUnit && unit.isEscorting()) {
            if (const MapUnit* otherEscort = unit.getOtherEscortUnit()) {
                usableMovement = std::min(unitMovement, otherEscort->currentMovement);
            }
        }

        std::vector<std::optional<bool>> localPassThroughCache;
        std::unordered_map<int, float> localMovementCostCache;
        std::vector<std::optional<bool>>& passCache =
            canPassThroughCache != nullptr ? *canPassThroughCache : localPassThroughCache;
        std::unordered_map<int, float>& costCache =
            movementCostCache != nullptr ? *movementCostCache : localMovementCostCache;

        std::vector<tile::Tile*> tilesToCheck{unitTile};

        while (!tilesToCheck.empty()) {
            std::vector<tile::Tile*> updatedTiles;
            for (tile::Tile* tileToCheck : tilesToCheck) {
                // Loop-invariant across this tile's neighbors
                const float tileToCheckMovement = distanceToTiles.at(tileToCheck).totalMovement;
                for (tile::Tile* neighbor : tileToCheck->neighbors()) {
                    if (neighbor == nullptr) {
                        continue;
                    }
                    // Ignore this tile
                    if (tilesToIgnoreBitset != nullptr &&
                        tilesToIgnoreBitset->get(neighbor->zeroBasedIndex)) {
                        continue;
                    }

                    float totalDistanceToTile = 0.0f;
                    if (unit.civ != nullptr && !resolveCivHasExplored(hooks, *unit.civ, *neighbor)) {
                        // If we don't know then we just guess it to be 1.
                        totalDistanceToTile = tileToCheckMovement + 1.0f;
                    } else if (!utils::getOrPut(passCache, neighbor->zeroBasedIndex, [&]() {
                                   return canPassThrough(*neighbor);
                               })) {
                        // Can't go here. We don't skip it because reaching an enemy city/unit
                        // requires assuming its tile is reachable for movement algorithms.
                        totalDistanceToTile = unitMovement;
                    } else {
                        const int key = resolveTilesAndNeighborUniqueIndex(*tileToCheck, *neighbor);
                        float movementCost = 0.0f;
                        const auto it = costCache.find(key);
                        if (it != costCache.end()) {
                            movementCost = it->second;
                        } else {
                            movementCost = MovementCost::getMovementCostBetweenAdjacentTilesEscort(
                                unit,
                                *tileToCheck,
                                *neighbor,
                                considerZoneOfControl,
                                includeOtherEscortUnit);
                            costCache.emplace(key, movementCost);
                        }
                        totalDistanceToTile = tileToCheckMovement + movementCost;
                    }

                    const ParentTileAndTotalMovement* currentBestPath =
                        distanceToTiles.getPtr(neighbor);
                    if (currentBestPath == nullptr ||
                        currentBestPath->totalMovement > totalDistanceToTile) {
                        // This is the new best path
                        if (totalDistanceToTile <
                            usableMovement - MapUnit::MINIMUM_MOVEMENT_EPSILON) {
                            // We can still keep moving from here!
                            updatedTiles.push_back(neighbor);
                        } else {
                            totalDistanceToTile = usableMovement;
                        }
                        // In Civ V, you can always travel between adjacent tiles, even if you don't
                        // technically have enough movement points - it simply depletes what you have

                        distanceToTiles[neighbor] =
                            ParentTileAndTotalMovement(neighbor, tileToCheck, totalDistanceToTile);
                    }
                }
            }

            tilesToCheck = std::move(updatedTiles);
        }

        return distanceToTiles;
    });
}

PathsToTilesWithinTurn UnitMovement::getMovementToTilesAtPosition(
    const HexCoord& position,
    float unitMovement,
    bool considerZoneOfControl,
    const utils::BitSet* tilesToIgnoreBitset,
    std::vector<std::optional<bool>>& canPassThroughCache,
    std::unordered_map<int, float>& movementCostCache,
    bool includeOtherEscortUnit) const {
    return getMovementToTilesAtPosition(
        position,
        unitMovement,
        considerZoneOfControl,
        tilesToIgnoreBitset,
        &canPassThroughCache,
        &movementCostCache,
        includeOtherEscortUnit);
}

std::vector<tile::Tile*> UnitMovement::getShortestPath(tile::Tile& destination,
                                                       bool avoidDamagingTerrain) const {
    const RuntimeHooks hooks = currentUnitMovementHooks();
    return runTimed(hooks, "getShortestPath", [&]() -> std::vector<tile::Tile*> {
        if (unit.cache.cannotMove) {
            return {};
        }
        if (resolveUseAStarPathfinding(hooks)) {
            return getAStarPathing().getShortestPath(destination).value_or(
                std::vector<tile::Tile*>{});
        }

        // First try to find a path without damaging terrain
        if (!avoidDamagingTerrain && unit.civ != nullptr &&
            resolveCivPassThroughImpassableUnlocked(hooks, *unit.civ) &&
            unit.getBaseUnit().isLandUnit()) {
            const std::vector<tile::Tile*> damageFreePath = getShortestPath(destination, true);
            if (!damageFreePath.empty()) {
                return damageFreePath;
            }
        }

        const auto& destinationNeighbors = destination.neighbors();
        const bool anyPassableNeighbor = std::any_of(
            destinationNeighbors.begin(),
            destinationNeighbors.end(),
            [&](const tile::Tile* neighbor) {
                return neighbor != nullptr &&
                       (isUnknownTileWeShouldAssumeToBePassable(*neighbor) ||
                        canPassThrough(*neighbor));
            });
        if (!anyPassableNeighbor) {
            // Edge case where all tiles around the destination are explored and known impassable,
            // so we know a priori that no path exists.
            pathfindingCache_.setShortestPathCache(destination, {});
            return {};
        }

        const std::vector<tile::Tile*> cachedPath =
            pathfindingCache_.getShortestPathCache(destination);
        if (!cachedPath.empty()) {
            return cachedPath;
        }

        tile::Tile& currentTile = unit.getTile();
        if (currentTile.position == destination.position) {
            // Edge case needed so that workers know they can reach their own tile.
            std::vector<tile::Tile*> selfPath{&currentTile};
            pathfindingCache_.setShortestPathCache(destination, selfPath);
            return selfPath;
        }

        std::vector<tile::Tile*> tilesToCheck{&currentTile};
        // Contains a map of "you can get from X to Y in that turn"
        std::unordered_map<tile::Tile*, tile::Tile*> movementTreeParents;
        movementTreeParents.emplace(&currentTile, nullptr);

        int distance = 1;
        const float unitMaxMovement = static_cast<float>(unit.getMaxMovement());
        std::vector<tile::Tile*> newTilesToCheck;
        const std::size_t tileCount =
            currentTile.tileMap != nullptr ? currentTile.tileMap->tileList.size() : 0U;
        utils::BitSet visitedTilesBitset(static_cast<int>(tileCount));
        visitedTilesBitset.set(currentTile.zeroBasedIndex);
        const civilization::Civilization* civilization = unit.civ;

        std::vector<std::optional<bool>> passThroughCacheNew;
        passThroughCacheNew.reserve(tileCount);
        std::unordered_map<int, float> movementCostCache;
        std::unordered_map<tile::Tile*, bool> canMoveToCache;

        const bool isLandUnit = unit.type().isLandUnit();

        auto isUnfriendlyCityState = [&](const tile::Tile& tile) -> bool {
            const civilization::Civilization* owner = tile.getOwner();
            return owner != nullptr && civilization != nullptr &&
                   resolveIsCivCityState(hooks, *owner) &&
                   resolveIsDiplomacyRelationshipLevelLT(
                       hooks, *owner, *civilization, friendRelationship());
        };

        while (true) {
            newTilesToCheck.clear();

            // When comparing booleans, false sorts before true, so negate isLand.
            // By order of preference: 1. Land tiles 2. Aerial distance 3. Not unfriendly city-states
            std::vector<tile::Tile*> tilesByPreference = tilesToCheck;
            if (isLandUnit) {
                std::stable_sort(
                    tilesByPreference.begin(),
                    tilesByPreference.end(),
                    [&](const tile::Tile* a, const tile::Tile* b) {
                        const auto keyA = std::make_tuple(
                            !a->isLand,
                            a->aerialDistanceTo(destination),
                            isUnfriendlyCityState(*a));
                        const auto keyB = std::make_tuple(
                            !b->isLand,
                            b->aerialDistanceTo(destination),
                            isUnfriendlyCityState(*b));
                        return keyA < keyB;
                    });
            } else {
                std::stable_sort(
                    tilesByPreference.begin(),
                    tilesByPreference.end(),
                    [&](const tile::Tile* a, const tile::Tile* b) {
                        const auto keyA = std::make_tuple(
                            a->aerialDistanceTo(destination), isUnfriendlyCityState(*a));
                        const auto keyB = std::make_tuple(
                            b->aerialDistanceTo(destination), isUnfriendlyCityState(*b));
                        return keyA < keyB;
                    });
            }

            for (tile::Tile* tileToCheck : tilesByPreference) {
                const PathsToTilesWithinTurn distanceToTilesThisTurn =
                    (distance == 1)
                        ? getDistanceToTiles(
                              true, &passThroughCacheNew, &movementCostCache) // check cache
                        : getMovementToTilesAtPosition(
                              tileToCheck->position,
                              unitMaxMovement,
                              false,
                              &visitedTilesBitset,
                              &passThroughCacheNew,
                              &movementCostCache);

                for (const auto& [reachableTile, entry] : distanceToTilesThisTurn) {
                    (void)entry;
                    if (reachableTile == nullptr) {
                        continue;
                    }
                    // Avoid damaging terrain on first pass
                    if (avoidDamagingTerrain && unit.getDamageFromTerrain(*reachableTile) > 0) {
                        continue;
                    }
                    // Avoid enemy territory if civilian and automated (multi-turn pathing)
                    if (unit.isCivilian() && unit.isAutomated() && civilization != nullptr &&
                        reachableTile->isEnemyTerritory(*civilization)) {
                        continue;
                    }
                    if (reachableTile == &destination) {
                        std::vector<tile::Tile*> path{&destination};
                        // Traverse the tree upwards to get the list of tiles leading to destination
                        tile::Tile* intermediateTile = tileToCheck;
                        while (intermediateTile != &currentTile) {
                            path.push_back(intermediateTile);
                            intermediateTile = movementTreeParents.at(intermediateTile);
                        }
                        std::reverse(path.begin(), path.end()); // chronological order
                        pathfindingCache_.setShortestPathCache(destination, path);
                        return path;
                    }

                    // We cannot be faster than anything existing...
                    if (movementTreeParents.find(reachableTile) != movementTreeParents.end()) {
                        continue;
                    }
                    if (!isUnknownTileWeShouldAssumeToBePassable(*reachableTile)) {
                        auto moveIt = canMoveToCache.find(reachableTile);
                        bool movable = false;
                        if (moveIt != canMoveToCache.end()) {
                            movable = moveIt->second;
                        } else {
                            movable = canMoveTo(*reachableTile);
                            canMoveToCache.emplace(reachableTile, movable);
                        }
                        if (!movable) {
                            // Tile we can't actually enter - either an intermediary tile containing
                            // our unit, or an enemy unit/city
                            continue;
                        }
                    }
                    movementTreeParents.emplace(reachableTile, tileToCheck);
                    newTilesToCheck.push_back(reachableTile);
                }
            }

            if (newTilesToCheck.empty()) {
                // There is NO PATH (e.g. blocked by enemy units)
                pathfindingCache_.setShortestPathCache(destination, {});
                return {};
            }

            // Add newTilesToCheck to visitedTiles so we do not path over them in a later iteration
            for (const tile::Tile* tilePtr : newTilesToCheck) {
                visitedTilesBitset.set(tilePtr->zeroBasedIndex);
            }
            // Only keep edgemost tiles: anything reachable from surrounded interior tiles can be
            // reached more easily from edgemost tiles.
            std::vector<tile::Tile*> frontier;
            frontier.reserve(newTilesToCheck.size());
            for (tile::Tile* tilePtr : newTilesToCheck) {
                const auto& nbrs = tilePtr->neighbors();
                const bool allVisited = std::all_of(
                    nbrs.begin(), nbrs.end(), [&](const tile::Tile* nbr) {
                        return nbr != nullptr && visitedTilesBitset.get(nbr->zeroBasedIndex);
                    });
                if (!allVisited) {
                    frontier.push_back(tilePtr);
                }
            }
            tilesToCheck = std::move(frontier);

            ++distance;
        }
    });
}

tile::Tile& UnitMovement::getTileToMoveToThisTurn(tile::Tile& finalDestination) const {
    tile::Tile& currentTile = unit.getTile();
    if (&currentTile == &finalDestination) {
        return currentTile;
    }

    // If we can fly, head there directly
    if ((unit.getBaseUnit().isAirUnit() || unit.isPreparingParadrop()) &&
        canMoveTo(finalDestination)) {
        return finalDestination;
    }

    const PathsToTilesWithinTurn distanceToTiles = getDistanceToTiles();

    // If the tile is far away, build a path to get there and take the first step
    if (!distanceToTiles.containsKey(&finalDestination)) {
        const std::vector<tile::Tile*> shortestPath = getShortestPath(finalDestination);
        if (shortestPath.empty() || shortestPath.front() == nullptr) {
            throw UnreachableDestinationException(
                unit.toString() + " " + currentTile.toString() + " cannot reach " +
                finalDestination.toString());
        }
        tile::Tile* shortestDestination = shortestPath.front();
        if (!distanceToTiles.containsKey(shortestDestination)) {
            tile::Tile* closest = nullptr;
            int minDist = std::numeric_limits<int>::max();
            for (const auto& [tilePtr, entry] : distanceToTiles) {
                (void)entry;
                if (tilePtr == nullptr) {
                    continue;
                }
                const int d = tilePtr->aerialDistanceTo(finalDestination);
                if (closest == nullptr || d < minDist) {
                    minDist = d;
                    closest = tilePtr;
                }
            }
            return closest != nullptr ? *closest : currentTile;
        }
        return *shortestDestination;
    }

    // We should be able to get there this turn
    if (canMoveTo(finalDestination)) {
        return finalDestination;
    }

    // Someone is blocking the path to the final tile...
    const auto& destinationNeighbors = finalDestination.neighbors();
    if (std::find(destinationNeighbors.begin(), destinationNeighbors.end(), &currentTile) !=
        destinationNeighbors.end()) {
        return currentTile; // We're right nearby anyway, no need to move
    }

    tile::Tile* bestNeighbor = nullptr;
    float bestMovement = std::numeric_limits<float>::infinity();
    for (tile::Tile* neighbor : destinationNeighbors) {
        if (neighbor == nullptr) {
            continue;
        }
        const ParentTileAndTotalMovement* entry = distanceToTiles.getPtr(neighbor);
        if (entry != nullptr && canMoveTo(*neighbor)) {
            if (bestNeighbor == nullptr || entry->totalMovement < bestMovement) {
                bestMovement = entry->totalMovement;
                bestNeighbor = neighbor;
            }
        }
    }
    return bestNeighbor != nullptr ? *bestNeighbor : currentTile;
}

tile::Tile& UnitMovement::headTowards(tile::Tile& destination) {
    tile::Tile& destinationTileThisTurn = getTileToMoveToThisTurn(destination);
    moveToTile(destinationTileThisTurn);
    return unit.getTile();
}

bool UnitMovement::canReach(const tile::Tile& destination) const {
    return canReachCommon(destination, [&](const tile::Tile& dest) {
        return !getShortestPath(const_cast<tile::Tile&>(dest)).empty();
    });
}

bool UnitMovement::canReachInCurrentTurn(const tile::Tile& destination) const {
    return canReachCommon(destination, [&](const tile::Tile& dest) {
        return getDistanceToTiles().containsKey(&dest);
    });
}

bool UnitMovement::canReachCommon(
    const tile::Tile& destination,
    const std::function<bool(const tile::Tile&)>& specificFunction) const {
    if (unit.cache.cannotMove) {
        return &destination == &unit.getTile();
    }
    if (unit.getBaseUnit().isAirUnit()) {
        return unit.getTile().aerialDistanceTo(destination) <= unit.getAirUnitMovementRange();
    }
    if (unit.isPreparingParadrop()) {
        return canParadropOn(destination, unit.getTile().aerialDistanceTo(destination));
    }
    return specificFunction(destination);
}

std::vector<tile::Tile*> UnitMovement::getReachableTilesInCurrentTurn(
    bool includeOtherEscortUnit) const {
    if (unit.cache.cannotMove) {
        return {&unit.getTile()};
    }
    if (unit.getBaseUnit().isAirUnit()) {
        return unit.getTile().getTilesInDistanceRange(1, unit.getAirUnitMovementRange());
    }
    if (unit.isPreparingParadrop()) {
        if (unit.cache.paradropDestinationTileFilters.empty()) {
            throw std::out_of_range("paradropDestinationTileFilters is empty");
        }
        int maxDistance = std::numeric_limits<int>::min();
        for (const auto& [filter, dist] : unit.cache.paradropDestinationTileFilters) {
            (void)filter;
            if (dist > maxDistance) {
                maxDistance = dist;
            }
        }
        tile::Tile& currentTile = unit.getTile();
        std::vector<tile::Tile*> result;
        for (tile::Tile* candidate : currentTile.getTilesInDistance(maxDistance)) {
            if (candidate != nullptr &&
                canParadropOn(*candidate, candidate->aerialDistanceTo(currentTile))) {
                result.push_back(candidate);
            }
        }
        return result;
    }
    if (includeOtherEscortUnit && unit.isEscorting()) {
        MapUnit* otherEscort = unit.getOtherEscortUnit();
        if (otherEscort != nullptr) {
            const std::vector<tile::Tile*> otherReachable =
                movementFor(*otherEscort).getReachableTilesInCurrentTurn(false);
            const std::unordered_set<tile::Tile*> otherUnitTiles(
                otherReachable.begin(), otherReachable.end());
            const PathsToTilesWithinTurn myDistanceToTiles = getDistanceToTiles();
            std::vector<tile::Tile*> result;
            result.reserve(myDistanceToTiles.size());
            for (const auto& [tilePtr, entry] : myDistanceToTiles) {
                (void)entry;
                if (otherUnitTiles.find(tilePtr) != otherUnitTiles.end()) {
                    result.push_back(tilePtr);
                }
            }
            return result;
        }
    }
    return getDistanceToTiles().keys();
}

// ============================================================================
// Swapping
// ============================================================================

bool UnitMovement::canUnitSwapTo(const tile::Tile& destination) const {
    return canReachInCurrentTurn(destination) && canUnitSwapToReachableTile(destination);
}

std::vector<tile::Tile*> UnitMovement::getUnitSwappableTiles() const {
    const PathsToTilesWithinTurn unitPaths = getDistanceToTiles();
    const std::vector<tile::Tile*> reachable = getReachableTilesInCurrentTurn();
    std::vector<tile::Tile*> result;
    for (tile::Tile* tilePtr : reachable) {
        if (tilePtr != nullptr &&
            canUnitSwapToReachableTile(*tilePtr, /*checkEscorted=*/true, &unitPaths)) {
            result.push_back(tilePtr);
        }
    }
    return result;
}

bool UnitMovement::canUnitSwapToReachableTile(const tile::Tile& reachableTile,
                                              bool checkEscorted,
                                              const PathsToTilesWithinTurn* unitPaths) const {
    // Air units cannot swap
    if (unit.getBaseUnit().isAirUnit()) {
        return false;
    }
    // We can't swap with ourself
    if (&reachableTile == &unit.getTile()) {
        return false;
    }
    if (unit.cache.cannotMove) {
        return false;
    }
    // A* incorrectly reports occupied tiles as reachable when movement == 0
    if (!unit.hasMovement()) {
        return false;
    }

    // Check whether the tile contains a unit of the same type as us that we own and that can also
    // reach our tile in its current turn. When looking for escort formation swaps, however, the
    // 'other' unit should be taken disregarding this unit's type.
    MapUnit* escortedUnit = (checkEscorted && unit.isEscorting()) ? unit.getOtherEscortUnit() : nullptr;
    auto getMatchInReachableTile = [&](const MapUnit& u) -> MapUnit* {
        return u.isCivilian() ? reachableTile.civilianUnit.get()
                              : reachableTile.militaryUnit.get();
    };
    MapUnit* otherUnit = getMatchInReachableTile(unit);
    if (otherUnit == nullptr && escortedUnit != nullptr) {
        otherUnit = getMatchInReachableTile(*escortedUnit);
    }
    if (otherUnit == nullptr) {
        return false;
    }

    const tile::Tile& ourPosition = unit.getTile();
    if (otherUnit->owner != unit.owner ||
        otherUnit->cache.cannotMove || // redundant but faster, line below would cover it too
        !otherUnit->hasMovement()) {   // A* incorrectly reports occupied tiles as reachable when movement == 0
        return false;
    }

    if (!canMoveTo(reachableTile, /*assumeCanPassThrough=*/false, /*allowSwap=*/true)) {
        return false;
    }

    UnitMovement& otherMovement = movementFor(*otherUnit);
    if (!otherMovement.canMoveTo(ourPosition, /*assumeCanPassThrough=*/false, /*allowSwap=*/true)) {
        return false;
    }

    // Reject swaps whose path relies on unexplored tiles (guessed passability/cost)
    // or a stale cached path whose intermediate tiles are no longer passable.
    if (!unit.isPreparingParadrop() && !hasValidExploredPathTo(reachableTile, unitPaths)) {
        return false;
    }

    if (otherUnit->isPreparingParadrop()) {
        if (!otherMovement.canReachInCurrentTurn(ourPosition)) {
            return false;
        }
    } else {
        if (!otherMovement.hasValidExploredPathTo(ourPosition)) {
            return false;
        }
    }

    if (escortedUnit == nullptr) {
        return true; // All clear!
    }

    // Check whether the escorted unit can move OR swap too
    UnitMovement& escortedMovement = movementFor(*escortedUnit);
    if (escortedMovement.canMoveTo(
            reachableTile,
            /*assumeCanPassThrough=*/false,
            /*allowSwap=*/false,
            /*includeOtherEscortUnit=*/false)) {
        return true;
    }
    return escortedMovement.canUnitSwapToReachableTile(reachableTile, /*checkEscorted=*/false);
}

bool UnitMovement::hasValidExploredPathTo(const tile::Tile& destination,
                                          const PathsToTilesWithinTurn* precomputedPaths) const {
    std::optional<PathsToTilesWithinTurn> ownedPaths;
    const PathsToTilesWithinTurn* distanceToTiles = precomputedPaths;
    if (distanceToTiles == nullptr) {
        ownedPaths.emplace(getDistanceToTiles());
        distanceToTiles = &(*ownedPaths);
    }
    if (!distanceToTiles->containsKey(&destination)) {
        return false;
    }
    const RuntimeHooks hooks = currentUnitMovementHooks();
    const std::vector<tile::Tile*> path =
        distanceToTiles->getPathToTile(const_cast<tile::Tile*>(&destination));
    for (const tile::Tile* step : path) {
        if (step == nullptr) {
            return false;
        }
        const bool explored =
            (unit.civ != nullptr) ? resolveCivHasExplored(hooks, *unit.civ, *step) : true;
        if (!explored || !canPassThrough(*step)) {
            return false;
        }
    }
    return true;
}

// ============================================================================
// Teleportation & Displacement
// ============================================================================

void UnitMovement::teleportToClosestMoveableTile() {
    const std::shared_ptr<MapUnit> unitGuard = unit.weak_from_this().lock();
    unit.stopEscorting();
    if (unit.isTransported) {
        return; // handled when carrying unit is teleported
    }
    tile::Tile* allowedTile = nullptr;
    int distance = 0;

    if (canPassThrough(unit.getTile()) && !isCityCenterCannotEnter(unit.getTile())) {
        // This unit can stay here - e.g. it has "May enter foreign tiles without open borders"
        return;
    }

    // Forced displacement is not an attack. [canMoveTo] treats an enemy civilian as enterable so
    // ordinary movement can capture them, but accepting that tile here would capture them as a
    // side effect of borders, trades, or diplomacy. Another civ's unit can only be passed through,
    // so a destination must be empty or already hold a unit of ours.
    auto isDisplacementDestination = [&](const tile::Tile& tile) -> bool {
        if (!canMoveTo(tile)) {
            return false;
        }
        const MapUnit* firstUnit = tile.getFirstUnit();
        const civilization::Civilization* currentCivInTile =
            firstUnit != nullptr ? firstUnit->civ : nullptr;
        return currentCivInTile == nullptr || currentCivInTile == unit.civ;
    };

    const RuntimeHooks hooks = currentUnitMovementHooks();

    // Limit allowed distance so the game does not spend excessive time searching.
    while (allowedTile == nullptr && distance < 5) {
        ++distance;
        for (tile::Tile* candidate : unit.getTile().getTilesAtDistance(distance)) {
            if (candidate == nullptr) {
                continue;
            }
            // Can the unit be placed safely there? Is tile either unowned or not at war with us?
            const civilization::Civilization* tileOwner = candidate->getOwner();
            const bool ownerAtWarWithUs =
                (tileOwner != nullptr && unit.civ != nullptr) &&
                resolveIsCivAtWarWith(hooks, *tileOwner, *unit.civ);
            if (!isDisplacementDestination(*candidate) || ownerAtWarWithUs) {
                continue;
            }
            // Out of those where it can be placed, can it reach them in any meaningful way?
            const auto reached = getPathBetweenTiles(unit.getTile(), *candidate);
            if (reached.find(candidate) != reached.end()) {
                allowedTile = candidate;
                break;
            }
        }
    }

    // No tile within 4 spaces? Move to a city.
    tile::Tile& origin = unit.getTile();
    if (allowedTile == nullptr && unit.civ != nullptr) {
        std::vector<tile::Tile*> cityTiles;
        for (const city::City* city : resolveCivCities(hooks, *unit.civ)) {
            if (city == nullptr) {
                continue;
            }
            for (tile::Tile* cityTile : resolveCityTiles(hooks, *city)) {
                if (cityTile != nullptr) {
                    cityTiles.push_back(cityTile);
                }
            }
        }
        std::stable_sort(
            cityTiles.begin(),
            cityTiles.end(),
            [&](const tile::Tile* a, const tile::Tile* b) {
                return a->aerialDistanceTo(origin) < b->aerialDistanceTo(origin);
            });
        for (tile::Tile* candidate : cityTiles) {
            if (isDisplacementDestination(*candidate)) {
                allowedTile = candidate;
                break;
            }
        }
    }

    if (allowedTile != nullptr) {
        // Hold owning shared_ptr across removeFromTile() -> putInTile() so the unit is not freed.
        const std::shared_ptr<MapUnit> unitGuard = unit.weak_from_this().lock();
        unit.removeFromTile(); // teleport away
        unit.putInTile(*allowedTile);
        // Cancel sleep, fortification, guard, or siege setup if forcibly displaced -
        // leave movement / auto / explore orders intact.
        if (unit.isSleeping() || unit.isFortified() || unit.isGuarding() ||
            unit.isSetUpForSiege()) {
            unit.action.reset();
        }
        unit.mostRecentMoveType = UnitMovementMemoryType::UnitTeleported;

        teleportTransportedUnitsTo(origin, *allowedTile);
    } else {
        // No close tile and all cities are full; nothing we can do.
        unit.destroy();
    }
}

void UnitMovement::teleportTransportedUnitsTo(tile::Tile& origin, tile::Tile& destination) {
    std::vector<std::shared_ptr<MapUnit>> payloadUnits;
    for (const std::shared_ptr<MapUnit>& u : origin.getUnitsShared()) {
        if (u != nullptr && u->isTransported && u->owner == unit.owner &&
            unit.isTransportTypeOf(*u)) {
            payloadUnits.push_back(u);
        }
    }
    for (const std::shared_ptr<MapUnit>& payload : payloadUnits) {
        payload->removeFromTile();
        payload->putInTile(destination);
        payload->isTransported = true; // restore the flag to not leave the payload in the city
        payload->mostRecentMoveType = UnitMovementMemoryType::UnitTeleported;
    }
}

// ============================================================================
// Movement Execution
// ============================================================================

void UnitMovement::moveToTile(tile::Tile& destination, bool considerZoneOfControl) {
    const RuntimeHooks hooks = currentUnitMovementHooks();
    runTimed(hooks, "moveToTile", [&]() {
        const std::shared_ptr<MapUnit> unitGuard = unit.weak_from_this().lock();
        if (unit.isDestroyed || &destination == unit.currentTile) {
            return; // already here (or dead)!
        }

        MapUnit* escortUnit = unit.isEscorting() ? unit.getOtherEscortUnit() : nullptr;
        const std::shared_ptr<MapUnit> escortGuard =
            escortUnit != nullptr ? escortUnit->weak_from_this().lock() : nullptr;

        if (unit.getBaseUnit().isAirUnit()) { // air units move differently from all other units
            if (!unit.action.has_value() || *unit.action != kActionAutomate) {
                unit.action.reset();
            }
            unit.removeFromTile();
            unit.isTransported = false; // it has left the carrier by own means
            unit.putInTile(destination);
            unit.currentMovement = 0.0f;
            unit.mostRecentMoveType = UnitMovementMemoryType::UnitTeleported;
            clearPathfindingCache();
            return;
        }

        if (unit.isPreparingParadrop()) { // paradropping units move differently
            // Reject an over-capacity landing before removeFromTile, or a failed putInTile
            // strands the carrier.
            if (!canMoveTo(destination)) {
                return;
            }
            tile::Tile& origin = unit.getTile();
            unit.action.reset();
            unit.removeFromTile();
            unit.putInTile(destination);
            unit.mostRecentMoveType = UnitMovementMemoryType::UnitTeleported;

            teleportTransportedUnitsTo(origin, destination);

            unit.useMovementPoints(1.0f);
            unit.attacksThisTurn += 1;
            // Check if unit maintenance changed (manually checked because we return early before
            // getPathToTile, which would throw as a paradrop cannot be reached via normal movement)
            if (unit.canGarrison() &&
                (unit.getTile().isCityCenter() || destination.isCityCenter()) &&
                resolveCivHasUnique(hooks, unit, UniqueType::UnitsInCitiesNoMaintenance)) {
                if (unit.civ != nullptr) {
                    resolveUpdateCivStatsForNextTurn(hooks, *unit.civ);
                }
            }
            clearPathfindingCache();
            return;
        }

        // Snapshot before leaving the origin. [MapUnit::canTransport] is destination-dependent and
        // rejects a full carrier's existing passengers, so it must not decide who travels.
        const std::vector<std::shared_ptr<MapUnit>> payloadUnitsShared =
            snapshotTransportedPassengersShared();
        std::vector<MapUnit*> payloadUnits;
        payloadUnits.reserve(payloadUnitsShared.size());
        for (const std::shared_ptr<MapUnit>& p : payloadUnitsShared) {
            payloadUnits.push_back(p.get());
        }

        const PathsToTilesWithinTurn distanceToTiles = getDistanceToTiles(considerZoneOfControl);
        const std::vector<tile::Tile*> pathToDestination =
            distanceToTiles.getPathToTile(&destination);

        std::vector<tile::Tile*> movableTiles;
        movableTiles.reserve(pathToDestination.size());
        for (tile::Tile* step : pathToDestination) {
            if (step == nullptr || !canPassThrough(*step)) {
                break;
            }
            movableTiles.push_back(step);
        }

        tile::Tile* lastReachableTile = nullptr;
        for (auto it = movableTiles.rbegin(); it != movableTiles.rend(); ++it) {
            if (canMoveTo(
                    **it,
                    /*assumeCanPassThrough=*/false,
                    /*allowSwap=*/false,
                    /*includeOtherEscortUnit=*/true,
                    &payloadUnits)) {
                lastReachableTile = *it;
                break;
            }
        }
        if (lastReachableTile == nullptr) {
            return; // no tiles can pass through / can move to
        }

        unit.mostRecentMoveType = UnitMovementMemoryType::UnitMoved;
        const std::vector<tile::Tile*> pathToLastReachableTile =
            distanceToTiles.getPathToTile(lastReachableTile);

        if (unit.isFortified() || unit.isGuarding() || unit.isSetUpForSiege() ||
            unit.isSleeping()) {
            unit.action.reset(); // un-fortify / un-setup / un-sleep after moving
        }

        // If this unit is a carrier, keep record of its air payload whereabouts.
        tile::Tile& origin = unit.getTile();
        bool needToFindNewRoute = false;

        tile::Tile* lastReachedEnterableTile = &unit.getTile();
        tile::Tile* previousTile = &unit.getTile();
        float passingMovementSpent = 0.0f; // Movement points spent since last tile we could end on

        for (tile::Tile* tile : pathToLastReachableTile) {
            if (tile == nullptr || !canPassThrough(*tile)) {
                // Something happened making our previous path invalid (e.g. spawned a unit from
                // ancient ruins or revealed an obstacle in fog of war). Stop this route, leave the
                // game in a valid state, and try again.
                needToFindNewRoute = true;
                break; // If ever removed, also remove assumeCanPassThrough below
            }

            // Fixes bug where tiles in fog of war would always only cost 1 mp
            if (unit.civ == nullptr || !resolveIsCivGodMode(hooks, *unit.civ)) {
                passingMovementSpent +=
                    MovementCost::getMovementCostBetweenAdjacentTiles(unit, *previousTile, *tile);
            }

            // Cache the last tile we were able to end on. We can assume we can pass through this
            // tile because we would have broken above otherwise.
            if (canMoveTo(
                    *tile,
                    /*assumeCanPassThrough=*/true,
                    /*allowSwap=*/false,
                    /*includeOtherEscortUnit=*/true,
                    &payloadUnits)) {
                lastReachedEnterableTile = tile;
                unit.useMovementPoints(passingMovementSpent);
                unit.removeFromTile();
                unit.putInTile(*tile); // Required for ruins

                if (escortUnit != nullptr) {
                    movementFor(*escortUnit).moveToTile(*tile);
                    unit.startEscorting(); // Need to re-apply this
                }

                passingMovementSpent = 0.0f;
            }

            previousTile = tile;

            // We can't continue, stop here.
            if (unit.isDestroyed ||
                unit.currentMovement - passingMovementSpent < MapUnit::MINIMUM_MOVEMENT_EPSILON) {
                break;
            }
        }

        tile::Tile& finalTileReached = *lastReachedEnterableTile;

        // Silly floats which are almost zero
        if (unit.currentMovement < MapUnit::MINIMUM_MOVEMENT_EPSILON) {
            unit.currentMovement = 0.0f;
        }

        // Bring along the payloads snapshotted at the origin.
        for (const std::shared_ptr<MapUnit>& payload : payloadUnitsShared) {
            payload->removeFromTile();
            for (tile::Tile* tile : pathToLastReachableTile) {
                if (tile != nullptr) {
                    payload->moveThroughTile(*tile);
                }
                if (tile == &finalTileReached) {
                    break; // this is the final tile the transport reached
                }
            }
            payload->putInTile(finalTileReached);
            payload->isTransported = true; // restore the flag to not leave the payload in the city
            payload->mostRecentMoveType = UnitMovementMemoryType::UnitMoved;
        }

        // Unit maintenance changed
        if (unit.canGarrison() &&
            (origin.isCityCenter() || finalTileReached.isCityCenter()) &&
            resolveCivHasUnique(hooks, unit, UniqueType::UnitsInCitiesNoMaintenance)) {
            if (unit.civ != nullptr) {
                resolveUpdateCivStatsForNextTurn(hooks, *unit.civ);
            }
        }

        // Under rare cases (see #8044), if the entire path is blocked by other units and the
        // destination tile is unenterable, guard against infinite recursion by checking movement.
        if (needToFindNewRoute && unit.currentTile != &origin) {
            moveToTile(destination, considerZoneOfControl);
        }

        if (unit.currentTile != &origin) {
            clearPathfindingCache();
            if (MapUnit* currentOtherEscort = unit.getOtherEscortUnit()) {
                movementFor(*currentOtherEscort).clearPathfindingCache();
            }
        }
        unit.updateUniques();
    });
}

void UnitMovement::swapMoveToTile(tile::Tile& destination, bool keepEscorting) {
    if (keepEscorting && unit.isEscorting()) {
        swapMoveEscortPair(destination);
        return;
    }

    const std::shared_ptr<MapUnit> unitGuard = unit.weak_from_this().lock();
    unit.stopEscorting();
    const std::shared_ptr<MapUnit> otherUnit =
        unit.isCivilian() ? destination.civilianUnit : destination.militaryUnit;
    if (otherUnit == nullptr) {
        return; // Precondition guarantees an eligible same-type unit at the destination
    }
    otherUnit->stopEscorting();
    tile::Tile& ourOldPosition = unit.getTile();
    tile::Tile& theirOldPosition = otherUnit->getTile();

    std::vector<std::shared_ptr<MapUnit>> ourPayload;
    for (const std::shared_ptr<MapUnit>& u : ourOldPosition.getUnitsShared()) {
        if (u != nullptr && u->isTransported && unit.isTransportTypeOf(*u)) {
            ourPayload.push_back(u);
        }
    }
    std::vector<std::shared_ptr<MapUnit>> theirPayload;
    for (const std::shared_ptr<MapUnit>& u : theirOldPosition.getUnitsShared()) {
        if (u != nullptr && u->isTransported && otherUnit->isTransportTypeOf(*u)) {
            theirPayload.push_back(u);
        }
    }

    // Swap the units
    // Step 1: Release the destination tile
    otherUnit->removeFromTile();
    for (const std::shared_ptr<MapUnit>& payload : theirPayload) {
        payload->removeFromTile();
    }
    // Step 2: Perform the movement
    moveToTile(destination);
    // Step 3: Release the newly taken tile
    unit.removeFromTile();
    for (const std::shared_ptr<MapUnit>& payload : ourPayload) {
        payload->removeFromTile();
    }
    // Step 4: Restore the initial position after step 1
    otherUnit->putInTile(theirOldPosition);
    for (const std::shared_ptr<MapUnit>& payload : theirPayload) {
        payload->putInTile(theirOldPosition);
        payload->isTransported = true; // restore the flag to not leave the payload in the city
    }
    // Step 5: Perform the other movement
    movementFor(*otherUnit).moveToTile(ourOldPosition);
    // Step 6: Restore the position in the new tile after step 3
    unit.putInTile(theirOldPosition);
    for (const std::shared_ptr<MapUnit>& payload : ourPayload) {
        payload->putInTile(theirOldPosition);
        payload->isTransported = true; // restore the flag to not leave the payload in the city
    }
    // Step 7: Update states
    otherUnit->mostRecentMoveType = UnitMovementMemoryType::UnitMoved;
    unit.mostRecentMoveType = UnitMovementMemoryType::UnitMoved;
    clearPathfindingCache();
    if (MapUnit* otherEscort = unit.getOtherEscortUnit()) {
        movementFor(*otherEscort).clearPathfindingCache();
    }
}

void UnitMovement::swapMoveEscortPair(tile::Tile& destination) {
    const std::shared_ptr<MapUnit> unitGuard = unit.weak_from_this().lock();
    MapUnit* escortedUnit = unit.getOtherEscortUnit();
    if (escortedUnit == nullptr) {
        return;
    }
    const std::shared_ptr<MapUnit> escortedGuard = escortedUnit->weak_from_this().lock();
    std::shared_ptr<MapUnit> destinationWasEscortingUnit =
        (destination.militaryUnit != nullptr && destination.militaryUnit->isEscorting())
            ? destination.militaryUnit
            : nullptr;

    // If a moveToTile comes first it would try to keep the escort and fail
    unit.stopEscorting();

    auto needsSwapTo = [&](const MapUnit& u) -> bool {
        return (u.isCivilian() ? destination.civilianUnit : destination.militaryUnit) != nullptr;
    };
    auto swapOrMoveToDestination = [&](MapUnit& u) {
        if (needsSwapTo(u)) {
            movementFor(u).swapMoveToTile(destination);
        } else {
            movementFor(u).moveToTile(destination);
        }
    };

    swapOrMoveToDestination(unit);
    swapOrMoveToDestination(*escortedUnit);
    unit.startEscorting();
    if (destinationWasEscortingUnit != nullptr) {
        destinationWasEscortingUnit->startEscorting();
    }
}

// ============================================================================
// Tile Entry & Pass-Through Checks
// ============================================================================

bool UnitMovement::isCityCenterCannotEnter(const tile::Tile& tile) const {
    if (!tile.isCityCenter() || tile.getOwner() == unit.civ) {
        return false;
    }
    const city::City* city = tile.getCity();
    if (city == nullptr) {
        return true;
    }
    return !resolveCityHasJustBeenConquered(currentUnitMovementHooks(), *city);
}

bool UnitMovement::canMoveTo(const tile::Tile& tile,
                             bool assumeCanPassThrough,
                             bool allowSwap,
                             bool includeOtherEscortUnit,
                             const std::vector<MapUnit*>* carriedPayload) const {
    return !getCannotMoveToReason(
                tile, assumeCanPassThrough, allowSwap, includeOtherEscortUnit, carriedPayload)
                .has_value();
}

std::optional<UnitMovement::CannotMoveToReason> UnitMovement::getCannotMoveToReason(
    const tile::Tile& tile,
    bool assumeCanPassThrough,
    bool allowSwap,
    bool includeOtherEscortUnit,
    const std::vector<MapUnit*>* carriedPayload) const {
    if (unit.getBaseUnit().isAirUnit()) {
        return getAirUnitCannotMoveToReason(tile, unit);
    }

    if (!assumeCanPassThrough) {
        if (const auto passReason = cannotPassThroughReason(tile)) {
            return passReason;
        }
    }

    // Even if they let us pass through, we can't enter their city - unless we just captured it
    if (isCityCenterCannotEnter(tile)) {
        return CannotMoveToReason::CannotEnterCityCenter;
    }

    if (includeOtherEscortUnit && unit.isEscorting()) {
        if (MapUnit* otherEscort = unit.getOtherEscortUnit()) {
            if (!movementFor(*otherEscort)
                     .canMoveTo(
                         tile,
                         assumeCanPassThrough,
                         allowSwap,
                         /*includeOtherEscortUnit=*/false)) {
                return CannotMoveToReason::EscortCannotMove;
            }
        }
    }

    const RuntimeHooks hooks = currentUnitMovementHooks();
    bool tileIsEmpty = false;
    if (unit.isCivilian()) {
        tileIsEmpty =
            (tile.civilianUnit == nullptr ||
             (allowSwap && tile.civilianUnit->owner == unit.owner)) &&
            (tile.militaryUnit == nullptr || tile.militaryUnit->owner == unit.owner);
    } else {
        // Can skip checking for airUnit since not a city
        tileIsEmpty =
            (tile.militaryUnit == nullptr ||
             (allowSwap && tile.militaryUnit->owner == unit.owner)) &&
            (tile.civilianUnit == nullptr ||
             tile.civilianUnit->owner == unit.owner ||
             (unit.civ != nullptr && tile.civilianUnit->civ != nullptr &&
              resolveIsCivAtWarWith(hooks, *unit.civ, *tile.civilianUnit->civ)));
    }

    if (!tileIsEmpty) {
        return CannotMoveToReason::TileIsNotEmpty;
    }

    if (carrierPayloadCannotEnter(tile, allowSwap, carriedPayload)) {
        return CannotMoveToReason::NoAirUnitTransport;
    }

    return std::nullopt;
}

std::vector<MapUnit*> UnitMovement::snapshotTransportedPassengers() const {
    if (!unit.hasTile()) {
        return {};
    }
    std::vector<MapUnit*> result;
    for (MapUnit* u : unit.getTile().getUnits()) {
        if (u != nullptr && u->isTransported && u->owner == unit.owner &&
            unit.isTransportTypeOf(*u)) {
            result.push_back(u);
        }
    }
    return result;
}

std::vector<std::shared_ptr<MapUnit>> UnitMovement::snapshotTransportedPassengersShared() const {
    if (!unit.hasTile()) {
        return {};
    }
    std::vector<std::shared_ptr<MapUnit>> result;
    for (const std::shared_ptr<MapUnit>& u : unit.getTile().getUnitsShared()) {
        if (u != nullptr && u->isTransported && u->owner == unit.owner &&
            unit.isTransportTypeOf(*u)) {
            result.push_back(u);
        }
    }
    return result;
}

bool UnitMovement::carrierPayloadCannotEnter(const tile::Tile& tile,
                                             bool allowSwap,
                                             const std::vector<MapUnit*>* payload) const {
    if (unit.hasTile() && &tile == unit.currentTile) {
        return false;
    }

    if (payload == nullptr) {
        // Non-carriers never carry a payload. Checked before scanning the tile: canMoveTo is hot.
        if (!unit.hasUnique(UniqueType::CarryAirUnits) &&
            !unit.hasUnique(UniqueType::CarryExtraAirUnits)) {
            return false;
        }
        const std::vector<MapUnit*> livePayload = snapshotTransportedPassengers();
        if (livePayload.empty()) {
            return false;
        }
        return !carriedPayloadFits(tile, livePayload, allowSwap);
    }
    if (payload->empty()) {
        return false;
    }
    return !carriedPayloadFits(tile, *payload, allowSwap);
}

const MapUnit* UnitMovement::unitLeavingOnSwap(const tile::Tile& tile) const {
    const MapUnit* departing =
        unit.isCivilian() ? tile.civilianUnit.get() : tile.militaryUnit.get();
    if (departing == nullptr || departing == &unit) {
        return nullptr;
    }
    if (departing->owner != unit.owner) {
        return nullptr;
    }
    return departing;
}

bool UnitMovement::carriedPayloadFits(const tile::Tile& tile,
                                      const std::vector<MapUnit*>& payload,
                                      bool allowSwap) const {
    std::vector<const MapUnit*> projected;
    projected.reserve(payload.size() + tile.airUnits.size());
    const MapUnit* departing = allowSwap ? unitLeavingOnSwap(tile) : nullptr;
    for (const std::shared_ptr<MapUnit>& occupant : tile.airUnits) {
        if (occupant == nullptr || !occupant->isTransported) {
            continue;
        }
        if (std::find(payload.begin(), payload.end(), occupant.get()) != payload.end()) {
            continue;
        }
        if (departing != nullptr && occupant->owner == departing->owner &&
            departing->isTransportTypeOf(*occupant)) {
            continue;
        }
        projected.push_back(occupant.get());
    }
    for (const MapUnit* passenger : payload) {
        if (passenger == nullptr) {
            continue;
        }
        if (unit.checkCarryCapacity(*passenger, projected) <= 0) {
            return false;
        }
        projected.push_back(passenger);
    }
    return true;
}

std::optional<UnitMovement::CannotMoveToReason> UnitMovement::getAirUnitCannotMoveToReason(
    const tile::Tile& tile,
    const MapUnit& targetUnit) const {
    // Landing in the city
    if (tile.isCityCenter()) {
        if (const city::City* city = tile.getCity()) {
            int untransportedAirCount = 0;
            for (const std::shared_ptr<MapUnit>& airUnit : tile.airUnits) {
                if (airUnit != nullptr && !airUnit->isTransported) {
                    ++untransportedAirCount;
                }
            }
            const RuntimeHooks hooks = currentUnitMovementHooks();
            if (untransportedAirCount < resolveCityMaxAirUnits(hooks, targetUnit, *city) &&
                resolveCityCiv(hooks, *city) == targetUnit.civ) {
                return std::nullopt; // if city is free - no problem, get in
            }
        }
    } // let's check whether it enters city on carrier now...

    if (tile.militaryUnit != nullptr) {
        if (tile.militaryUnit->canTransport(targetUnit)) {
            return std::nullopt;
        }
    }
    return CannotMoveToReason::NoAirUnitTransport;
}

bool UnitMovement::canParadropOn(const tile::Tile& destination, int distance) const {
    if (unit.cache.cannotMove) {
        return false;
    }

    // Can only move to tiles within range that are visible and not impassible
    const RuntimeHooks hooks = currentUnitMovementHooks();
    if (destination.isImpassible() || unit.civ == nullptr ||
        !resolveCivViewableTilesContains(hooks, *unit.civ, destination)) {
        return false;
    }

    // The destination is valid if any of the tileFilters match and is within range
    for (const auto& [tileFilter, distanceAllowed] : unit.cache.paradropDestinationTileFilters) {
        if (distance <= distanceAllowed && destination.matchesFilter(tileFilter, unit.civ)) {
            return true;
        }
    }

    return false;
}

bool UnitMovement::canPassThrough(const tile::Tile& tile, bool includeOtherEscortUnit) const {
    return !cannotPassThroughReason(tile, includeOtherEscortUnit).has_value();
}

std::optional<UnitMovement::CannotMoveToReason> UnitMovement::cannotPassThroughReason(
    const tile::Tile& tile,
    bool includeOtherEscortUnit) const {
    const RuntimeHooks hooks = currentUnitMovementHooks();

    if (tile.isImpassible()) {
        // Special exception: ice tiles are technically impassible, but some units can move through
        // them anyway; helicopters can pass through impassable tiles like mountains; Carthage-like
        // uniques sometimes allow passage through impassible tiles.
        const bool canEnterIceHere =
            unit.cache.canEnterIceTiles &&
            std::any_of(
                tile.terrainFeatureObjects.begin(),
                tile.terrainFeatureObjects.end(),
                [](const models::ruleset::tile::Terrain* terrain) {
                    return terrain != nullptr && terrain->isIce();
                });
        const bool civAllowsThisImpassable =
            unit.civ != nullptr && tile.lastTerrain != nullptr &&
            resolveCivPassThroughImpassableUnlocked(hooks, *unit.civ) &&
            resolveCivPassableImpassablesContains(hooks, *unit.civ, tile.lastTerrain->name);
        if (!unit.cache.canPassThroughImpassableTiles && !canEnterIceHere &&
            !civAllowsThisImpassable) {
            return CannotMoveToReason::TerrainImpassable;
        }
    }

    if (tile.isLand && unit.getBaseUnit().isWaterUnit() && !tile.isCityCenter()) {
        return CannotMoveToReason::BoatCannotGoOnLand;
    }

    bool specificOceanAllowed = false;
    if (tile.isWater && unit.getBaseUnit().isLandUnit() && !unit.cache.canMoveOnWater) {
        if (unit.civ == nullptr || !resolveCivTechUnitsCanEmbark(hooks, *unit.civ)) {
            return CannotMoveToReason::CannotEmbark;
        }
        if (unit.cache.cannotEmbark) {
            return CannotMoveToReason::CannotEmbark;
        }
        if (tile.isOcean && !resolveCivTechEmbarkedUnitsCanEnterOcean(hooks, *unit.civ)) {
            if (!unitSpecificAllowOcean()) {
                return CannotMoveToReason::CannotEnterOcean;
            }
            specificOceanAllowed = true;
        }
    }
    if (tile.isOcean &&
        (unit.civ == nullptr || !resolveCivTechAllUnitsCanEnterOcean(hooks, *unit.civ))) {
        // Apparently all Polynesian naval units can enter oceans
        if (unit.cache.cannotEnterOceanTiles && !specificOceanAllowed &&
            !unitSpecificAllowOcean()) {
            return CannotMoveToReason::CannotEnterOcean;
        }
    }

    if (unit.cache.canEnterCityStates) {
        const civilization::Civilization* tileOwner = tile.getOwner();
        if (tileOwner != nullptr && resolveIsCivCityState(hooks, *tileOwner)) {
            return std::nullopt;
        }
    }
    if (!unit.cache.canEnterForeignTerrain &&
        (unit.civ != nullptr && !tile.canCivPassThrough(*unit.civ))) {
        return CannotMoveToReason::CannotEnterForeignLand;
    }

    // The first unit is:
    //   1. Either military unit
    //   2. or unprotected civilian
    //   3. or unprotected air unit while no civilians on tile
    const MapUnit* firstUnit = tile.getFirstUnit();
    // Moving to non-empty tile
    if (firstUnit != nullptr && unit.civ != firstUnit->civ) {
        const bool atWar = (unit.civ != nullptr && firstUnit->civ != nullptr) &&
                           resolveIsCivAtWarWith(hooks, *unit.civ, *firstUnit->civ);
        // Allow movement through unguarded, at-war civilian unit (capture on the way),
        // but not for embarked units capturing on water.
        if (!(unit.getBaseUnit().isLandUnit() && tile.isWater && !unit.cache.canMoveOnWater) &&
            firstUnit->isCivilian() && atWar) {
            return std::nullopt;
        }
        // Cannot enter hostile tile with any unit in there
        if (atWar) {
            return CannotMoveToReason::TileIsNotEmpty;
        }
    }

    if (includeOtherEscortUnit && unit.isEscorting()) {
        if (MapUnit* otherEscort = unit.getOtherEscortUnit()) {
            const auto escortReason =
                movementFor(*otherEscort).cannotPassThroughReason(tile, false);
            if (escortReason.has_value()) {
                return escortReason;
            }
        }
    }
    return std::nullopt;
}

bool UnitMovement::unitSpecificAllowOcean() const {
    const RuntimeHooks hooks = currentUnitMovementHooks();
    if (unit.civ == nullptr || !resolveCivTechSpecificUnitsCanEnterOcean(hooks, *unit.civ)) {
        return false;
    }
    bool allowed = false;
    resolveForEachCivMatchingUnique(hooks, unit, UniqueType::UnitsMayEnterOcean, [&](const Unique& unique) {
        if (!allowed && !unique.params.empty() && unit.matchesFilter(unique.params[0])) {
            allowed = true;
        }
    });
    return allowed;
}

// ============================================================================
// Distance / Road / BFS / Cache Management
// ============================================================================

PathsToTilesWithinTurn UnitMovement::getDistanceToTiles(
    bool considerZoneOfControl,
    std::vector<std::optional<bool>>* passThroughCacheNew,
    std::unordered_map<int, float>* movementCostCache,
    bool includeOtherEscortUnit) const {
    const RuntimeHooks hooks = currentUnitMovementHooks();
    if (resolveUseAStarPathfinding(hooks)) {
        if (!considerZoneOfControl && !includeOtherEscortUnit) {
            throw std::invalid_argument("Failed requirement.");
        }
        pathingmap::PathingMap& pathingMap =
            !considerZoneOfControl
                ? getAStarPathingWithoutZoneControl()
                : ((includeOtherEscortUnit || !unit.isEscorting())
                       ? getAStarPathing()
                       : getAStarPathingWithoutEscort());
        return pathingMap.getMovementToTilesAtPosition();
    }

    // Only the default call is cacheable - callers passing their own caches expect them to be filled
    const bool isDefaultCall = considerZoneOfControl && includeOtherEscortUnit &&
                               passThroughCacheNew == nullptr && movementCostCache == nullptr;
    if (isDefaultCall) {
        if (auto cached = pathfindingCache_.getDistanceToTilesCache()) {
            return std::move(*cached);
        }
    }

    std::vector<std::optional<bool>> localPassThroughCache;
    std::unordered_map<int, float> localMovementCostCache;
    if (passThroughCacheNew == nullptr) {
        const tile::Tile& curTile = unit.getTile();
        if (curTile.tileMap != nullptr) {
            localPassThroughCache.reserve(curTile.tileMap->tileList.size());
        }
    }

    PathsToTilesWithinTurn distanceToTiles = getMovementToTilesAtPosition(
        unit.getTile().position,
        unit.currentMovement,
        considerZoneOfControl,
        nullptr,
        passThroughCacheNew != nullptr ? passThroughCacheNew : &localPassThroughCache,
        movementCostCache != nullptr ? movementCostCache : &localMovementCostCache,
        includeOtherEscortUnit);

    if (isDefaultCall) {
        pathfindingCache_.setDistanceToTilesCache(distanceToTiles);
    }
    return distanceToTiles;
}

PathsToTilesWithinTurn UnitMovement::getDistanceToTiles(
    bool considerZoneOfControl,
    std::vector<std::optional<bool>>& passThroughCacheNew,
    std::unordered_map<int, float>& movementCostCache,
    bool includeOtherEscortUnit) const {
    return getDistanceToTiles(
        considerZoneOfControl,
        &passThroughCacheNew,
        &movementCostCache,
        includeOtherEscortUnit);
}

std::optional<std::vector<tile::Tile*>> UnitMovement::getRoadPath(
    tile::Tile& destinationTile) const {
    const RuntimeHooks hooks = currentUnitMovementHooks();
    if (resolveUseAStarPathfinding(hooks)) {
        auto shortest = getRoadPathing().getShortestPath(destinationTile);
        if (!shortest.has_value()) {
            return std::nullopt;
        }
        std::vector<tile::Tile*> result;
        result.reserve(shortest->size() + 1U);
        result.push_back(&unit.getTile());
        result.insert(result.end(), shortest->begin(), shortest->end());
        return result;
    }
    if (unit.civ == nullptr) {
        return std::nullopt;
    }
    return MapPathing::getRoadPath(*unit.civ, unit.getTile(), destinationTile);
}

std::unordered_set<tile::Tile*> UnitMovement::getPathBetweenTiles(tile::Tile& from,
                                                                  tile::Tile& to) {
    // Temporarily ignore tile owners while running BFS for displacement reachability
    const ScopedBoolOverride foreignTerrainOverride(unit.cache.canEnterForeignTerrain, true);
    BFS bfs(from, [&](tile::Tile& tile) { return canPassThrough(tile); });
    bfs.stepUntilDestination(to);
    return bfs.getReachedTiles();
}

void UnitMovement::clearPathfindingCache() {
    pathfindingCache_.clear();
    std::lock_guard<std::mutex> lock(lazyMutex_);
    if (aStarPathing_) {
        aStarPathing_->clear();
    }
    if (aStarPathingWithoutZoneControl_) {
        aStarPathingWithoutZoneControl_->clear();
    }
    if (aStarPathingWithoutEscort_) {
        aStarPathingWithoutEscort_->clear();
    }
    if (roadPathing_) {
        roadPathing_->clear();
    }
}

// ============================================================================
// CannotMoveToReason enum helpers
// ============================================================================

const std::array<UnitMovement::CannotMoveToReason, UnitMovement::CANNOT_MOVE_TO_REASON_COUNT>&
UnitMovement::cannotMoveToReasonEntries() {
    static const std::array<CannotMoveToReason, CANNOT_MOVE_TO_REASON_COUNT> kEntries = {
        CannotMoveToReason::TerrainImpassable,
        CannotMoveToReason::BoatCannotGoOnLand,
        CannotMoveToReason::CannotEmbark,
        CannotMoveToReason::CannotEnterOcean,
        CannotMoveToReason::CannotEnterForeignLand,
        CannotMoveToReason::CannotEnterCityCenter,
        CannotMoveToReason::EscortCannotMove,
        CannotMoveToReason::TileIsNotEmpty,
        CannotMoveToReason::NoAirUnitTransport
    };
    return kEntries;
}

const std::string& UnitMovement::cannotMoveToReasonName(CannotMoveToReason reason) {
    static const std::array<std::string, CANNOT_MOVE_TO_REASON_COUNT> kNames = {
        "TerrainImpassable",
        "BoatCannotGoOnLand",
        "CannotEmbark",
        "CannotEnterOcean",
        "CannotEnterForeignLand",
        "CannotEnterCityCenter",
        "EscortCannotMove",
        "TileIsNotEmpty",
        "NoAirUnitTransport"
    };
    const int raw = static_cast<int>(reason);
    if (raw < 0 || raw >= static_cast<int>(CANNOT_MOVE_TO_REASON_COUNT)) {
        throw std::invalid_argument("Invalid CannotMoveToReason enum value");
    }
    return kNames[static_cast<std::size_t>(raw)];
}

UnitMovement::CannotMoveToReason UnitMovement::cannotMoveToReasonValueOf(std::string_view name) {
    const auto parsed = cannotMoveToReasonSafeValueOf(name);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::map::mapunit::movement::UnitMovement::CannotMoveToReason." +
            std::string(name));
    }
    return *parsed;
}

std::optional<UnitMovement::CannotMoveToReason> UnitMovement::cannotMoveToReasonSafeValueOf(
    std::string_view name) {
    for (CannotMoveToReason entry : cannotMoveToReasonEntries()) {
        if (cannotMoveToReasonName(entry) == name) {
            return entry;
        }
    }
    return std::nullopt;
}

// ============================================================================
// RuntimeHooks registration & management
// ============================================================================

void UnitMovement::registerRuntimeHooks() {
    MovementCost::registerRuntimeHooks();

    // 1. MapUnit::MovementProxy hooks
    {
        auto hooks = MapUnit::getRuntimeHooks();
        if (!hooks.createUnitMovement) {
            hooks.createUnitMovement = [](MapUnit& u) {
                return std::make_shared<UnitMovement>(u);
            };
        }
        if (!hooks.clearUnitPathfindingCache) {
            hooks.clearUnitPathfindingCache = [](MapUnit& u) {
                if (UnitMovement* impl = u.movement.getImpl()) {
                    impl->clearPathfindingCache();
                }
            };
        }
        if (!hooks.canUnitMoveTo) {
            hooks.canUnitMoveTo = [](const MapUnit& u, const tile::Tile& tile, bool allowSwap) {
                return ensureMovementImpl(u)->canMoveTo(
                    tile, /*assumeCanPassThrough=*/false, allowSwap);
            };
        }
        if (!hooks.getCannotMoveToReason) {
            hooks.getCannotMoveToReason =
                [](const MapUnit& u, const tile::Tile& tile) -> std::string {
                const auto reason = ensureMovementImpl(u)->getCannotMoveToReason(tile);
                return reason.has_value() ? UnitMovement::cannotMoveToReasonName(*reason)
                                          : std::string("null");
            };
        }
        if (!hooks.canUnitPassThrough) {
            hooks.canUnitPassThrough = [](const MapUnit& u, const tile::Tile& tile) {
                return ensureMovementImpl(u)->canPassThrough(tile);
            };
        }
        if (!hooks.canUnitReach) {
            hooks.canUnitReach = [](const MapUnit& u, const tile::Tile& tile) {
                return ensureMovementImpl(u)->canReach(tile);
            };
        }
        if (!hooks.headUnitTowards) {
            hooks.headUnitTowards = [](MapUnit& u, tile::Tile& destination) -> tile::Tile& {
                return ensureMovementImpl(u)->headTowards(destination);
            };
        }
        if (!hooks.moveUnitToTile) {
            hooks.moveUnitToTile =
                [](MapUnit& u, tile::Tile& destination, bool considerZoneOfControl) {
                    ensureMovementImpl(u)->moveToTile(destination, considerZoneOfControl);
                };
        }
        if (!hooks.teleportUnitToClosestMoveableTile) {
            hooks.teleportUnitToClosestMoveableTile = [](MapUnit& u) {
                ensureMovementImpl(u)->teleportToClosestMoveableTile();
            };
        }
        if (!hooks.getUnitDistanceToTilesKeys) {
            hooks.getUnitDistanceToTilesKeys =
                [](const MapUnit& u) -> std::vector<tile::Tile*> {
                return ensureMovementImpl(u)->getDistanceToTiles().keys();
            };
        }
        MapUnit::setRuntimeHooks(std::move(hooks));
    }

    // 2. TileMap movement hooks
    {
        auto hooks = TileMap::getRuntimeHooks();
        if (!hooks.canUnitPassThrough) {
            hooks.canUnitPassThrough = [](const MapUnit& u, const tile::Tile& tile) {
                return ensureMovementImpl(u)->canPassThrough(tile);
            };
        }
        if (!hooks.canUnitMoveTo) {
            hooks.canUnitMoveTo = [](const MapUnit& u, const tile::Tile& tile) {
                return ensureMovementImpl(u)->canMoveTo(tile);
            };
        }
        TileMap::setRuntimeHooks(std::move(hooks));
    }

    // 3. BaseUnit city-center entry hook
    {
        auto hooks = BaseUnit::getRuntimeHooks();
        if (!hooks.canMapUnitMoveToCityCenter) {
            hooks.canMapUnitMoveToCityCenter = [](const MapUnit& fakeUnit, const city::City& city) {
                const tile::Tile* centerTile = nullptr;
                const auto mapUnitHooks = MapUnit::getRuntimeHooks();
                if (mapUnitHooks.getCityCenterTile) {
                    centerTile = mapUnitHooks.getCityCenterTile(city);
                } else if (const auto tileHooks = tile::Tile::getRuntimeHooks();
                           tileHooks.getCityCenterTile) {
                    centerTile = tileHooks.getCityCenterTile(city);
                }
                if (centerTile == nullptr) {
                    return false;
                }
                return ensureMovementImpl(fakeUnit)->canMoveTo(*centerTile);
            };
        }
        BaseUnit::setRuntimeHooks(std::move(hooks));
    }

    // 4. PathingMap unit hooks
    {
        auto hooks = pathingmap::PathingMap::getRuntimeHooks();
        if (!hooks.getUnitMaxMovement) {
            hooks.getUnitMaxMovement = [](const MapUnit& u) -> std::int32_t {
                return static_cast<std::int32_t>(u.getMaxMovement());
            };
        }
        if (!hooks.getUnitOtherEscortUnit) {
            hooks.getUnitOtherEscortUnit = [](const MapUnit& u) -> const MapUnit* {
                return u.getOtherEscortUnit();
            };
        }
        if (!hooks.isUnitEscorting) {
            hooks.isUnitEscorting = [](const MapUnit& u) { return u.isEscorting(); };
        }
        if (!hooks.getUnitCurrentTile) {
            hooks.getUnitCurrentTile = [](const MapUnit& u) -> tile::Tile* {
                return u.currentTile;
            };
        }
        if (!hooks.getUnitCurrentMovement) {
            hooks.getUnitCurrentMovement = [](const MapUnit& u) { return u.currentMovement; };
        }
        if (!hooks.getUnitCannotPassThroughReason) {
            hooks.getUnitCannotPassThroughReason =
                [](const MapUnit& u, const tile::Tile& tile, bool includeEscortUnit)
                    -> std::optional<std::string> {
                const auto reason =
                    ensureMovementImpl(u)->cannotPassThroughReason(tile, includeEscortUnit);
                if (!reason.has_value()) {
                    return std::nullopt;
                }
                return UnitMovement::cannotMoveToReasonName(*reason);
            };
        }
        if (!hooks.canUnitMoveTo) {
            hooks.canUnitMoveTo = [](const MapUnit& u,
                                     const tile::Tile& tile,
                                     bool assumeCanPassThrough,
                                     bool allowSwap,
                                     bool includeOtherEscortUnit) {
                return ensureMovementImpl(u)->canMoveTo(
                    tile, assumeCanPassThrough, allowSwap, includeOtherEscortUnit);
            };
        }
        if (!hooks.getUnitDamageFromTerrain) {
            hooks.getUnitDamageFromTerrain = [](const MapUnit& u,
                                                const tile::Tile& tile) -> std::int32_t {
                return static_cast<std::int32_t>(u.getDamageFromTerrain(tile));
            };
        }
        if (!hooks.getMovementCostBetweenAdjacentTilesEscort) {
            hooks.getMovementCostBetweenAdjacentTilesEscort =
                [](const MapUnit& u,
                   const tile::Tile& from,
                   const tile::Tile& to,
                   bool considerZoneOfControl,
                   bool includeEscortUnit) {
                    return MovementCost::getMovementCostBetweenAdjacentTilesEscort(
                        u, from, to, considerZoneOfControl, includeEscortUnit);
                };
        }
        if (!hooks.getUnitCiv) {
            hooks.getUnitCiv = [](const MapUnit& u) -> civilization::Civilization* {
                return u.civ;
            };
        }
        if (!hooks.unitToString) {
            hooks.unitToString = [](const MapUnit& u) { return u.toString(); };
        }
        pathingmap::PathingMap::setRuntimeHooks(std::move(hooks));
    }
}

void UnitMovement::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(unitMovementHooksMutex());
    unitMovementHooksSlot() = std::move(hooks);
}

UnitMovement::RuntimeHooks UnitMovement::getRuntimeHooks() {
    return currentUnitMovementHooks();
}

void UnitMovement::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitMovementHooksMutex());
    unitMovementHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// Stream & ADL JSON hooks
// ============================================================================

std::ostream& operator<<(std::ostream& os, UnitMovement::CannotMoveToReason reason) {
    return os << UnitMovement::cannotMoveToReasonName(reason);
}

void to_json(nlohmann::json& j, UnitMovement::CannotMoveToReason reason) {
    j = UnitMovement::cannotMoveToReasonName(reason);
}

void from_json(const nlohmann::json& j, UnitMovement::CannotMoveToReason& reason) {
    if (j.is_object() && j.contains("value") &&
        (j.size() == 1 || (j.size() == 2 && j.contains("class")))) {
        from_json(j.at("value"), reason);
        return;
    }
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for CannotMoveToReason");
    }
    reason = UnitMovement::cannotMoveToReasonValueOf(j.get_ref<const std::string&>());
}

} // namespace unciv::logic::map::mapunit::movement
