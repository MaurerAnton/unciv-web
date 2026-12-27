#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/pathingmap/FixedPointMovement.hpp"
#include "unciv/logic/map/pathingmap/PathingMapCache.hpp"
#include "unciv/logic/map/pathingmap/RouteNode.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::logic::map::pathingmap {

/**
 * `PathingMap` coordinates pathing caches and A* / BFS calculations over a [TileMap].
 *
 * For the most part, this class manages [PathingMapCache] automatically. When pathing is
 * requested, it builds an [AStarPathfinder] on a forked cache, runs the search, and merges
 * the results back into the shared [PathingMapCache].
 *
 * Calculating with different pass-through predicates, movement costs, or other conditions
 * invalidates cached nodes and therefore requires a separate `PathingMap`.
 *
 * Mirrors `com.unciv.logic.map.pathingmap.PathingMap` 1:1.
 */
class PathingMap {
public:
    static constexpr std::int32_t MAX_VALID_TURNS = RouteNode::MAX_VALID_TURNS;

    // Functional callback types mirroring Kotlin's @FunctionalInterface declarations
    using TilePredicate = std::function<bool(const tile::Tile&)>;
    using EndTurnDamageLookup = std::function<std::int32_t(const tile::Tile&)>;
    using TileMovementCost =
        std::function<FixedPointMovement(const tile::Tile& from, const tile::Tile& to)>;
    using TileRoadCost = std::function<FixedPointMovement(const tile::Tile&)>;
    using RelationshipLevelLookup =
        std::function<civilization::diplomacy::RelationshipLevel(const tile::Tile&)>;
    using EndSearchPredicate = std::function<bool(tile::Tile&, RouteNode)>;
    using CacheKeyProvider = std::function<PathingMapCacheKey()>;

    static constexpr HexCoord ALWAYS_LOG = HexCoord(0xFFFF, 0xFFFE);
    static constexpr HexCoord NEVER_LOG = HexCoord(0xFFFF, 0xFFFF);

    /**
     * Set to a specific tile coordinate or [ALWAYS_LOG] during debugging to enable verbose
     * pathfinding logs. Must remain [NEVER_LOG] in normal builds.
     */
    static constexpr HexCoord VERBOSE_PATHFINDING_LOGS = NEVER_LOG;

    /**
     * Optional runtime callbacks decoupling `PathingMap` factory methods from complete
     * higher-layer logic definitions (`MapUnit`, `UnitMovement`, `MovementCost`, `Civilization`,
     * `DiplomacyManager`, `GameInfo`, `Timers`) so headers remain acyclic.
     *
     * Overlapping callbacks automatically fall back to `Tile::RuntimeHooks` /
     * `TileMap::RuntimeHooks` when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `Timers.timeThis(name, block)`. Falls back to `Tile::RuntimeHooks::timeThis`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;

        // --- MapUnit / UnitMovement / MovementCost ---
        /** Mirrors `unit.getMaxMovement()`. */
        std::function<std::int32_t(const mapunit::MapUnit& unit)> getUnitMaxMovement;

        /** Mirrors `unit.getOtherEscortUnit()`. */
        std::function<const mapunit::MapUnit*(const mapunit::MapUnit& unit)>
            getUnitOtherEscortUnit;

        /** Mirrors `unit.isEscorting()`. */
        std::function<bool(const mapunit::MapUnit& unit)> isUnitEscorting;

        /** Mirrors `&unit.currentTile`. */
        std::function<tile::Tile*(const mapunit::MapUnit& unit)> getUnitCurrentTile;

        /** Mirrors `unit.currentMovement`. */
        std::function<float(const mapunit::MapUnit& unit)> getUnitCurrentMovement;

        /** Mirrors `unit.movement.cannotPassThroughReason(tile, includeEscortUnit)`. */
        std::function<std::optional<std::string>(const mapunit::MapUnit& unit,
                                                 const tile::Tile& tile,
                                                 bool includeEscortUnit)>
            getUnitCannotPassThroughReason;

        /**
         * Mirrors `unit.movement.canMoveTo(tile, assumeCanPassThrough, allowSwap,
         * includeOtherEscortUnit)`.
         */
        std::function<bool(const mapunit::MapUnit& unit,
                           const tile::Tile& tile,
                           bool assumeCanPassThrough,
                           bool allowSwap,
                           bool includeOtherEscortUnit)>
            canUnitMoveTo;

        /** Mirrors `unit.getDamageFromTerrain(tile)`. */
        std::function<std::int32_t(const mapunit::MapUnit& unit, const tile::Tile& tile)>
            getUnitDamageFromTerrain;

        /**
         * Mirrors `MovementCost.getMovementCostBetweenAdjacentTilesEscort(unit, from, to,
         * considerZoneOfControl, includeEscortUnit)`.
         */
        std::function<float(const mapunit::MapUnit& unit,
                            const tile::Tile& from,
                            const tile::Tile& to,
                            bool considerZoneOfControl,
                            bool includeEscortUnit)>
            getMovementCostBetweenAdjacentTilesEscort;

        /** Mirrors `&unit.civ`. Falls back to `Tile::RuntimeHooks::getUnitCiv`. */
        std::function<civilization::Civilization*(const mapunit::MapUnit& unit)> getUnitCiv;

        /** Mirrors `unit.toString()` for debug logging. */
        std::function<std::string(const mapunit::MapUnit& unit)> unitToString;

        // --- Civilization / Diplomacy ---
        /** Mirrors `&civ.gameInfo.tileMap`. Falls back to `startingPoint.tileMap`. */
        std::function<TileMap*(const civilization::Civilization& civ)> getCivTileMap;

        /** Mirrors `civ.toString()` for debug logging. Falls back to `Tile::RuntimeHooks::getCivId`. */
        std::function<std::string(const civilization::Civilization& civ)> civToString;

        /**
         * Mirrors `tileOwner.getDiplomacyManager(otherCiv)?.relationshipIgnoreAfraid()`.
         * Returning `std::nullopt` defaults to `RelationshipLevel::Favorable`.
         */
        std::function<std::optional<civilization::diplomacy::RelationshipLevel>(
            const civilization::Civilization& tileOwner,
            const civilization::Civilization& otherCiv)>
            getRelationshipIgnoreAfraid;

        /**
         * Mirrors `passingCiv.diplomacyFunctions.canPassThroughTiles(tileOwner)`.
         * Falls back to `Tile::RuntimeHooks::canCivPassThroughTiles`.
         */
        std::function<bool(const civilization::Civilization& passingCiv,
                           const civilization::Civilization& tileOwner)>
            canCivPassThroughTiles;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    PathingMap(TileMap& tileMap,
               std::string debugId,
               std::string debugMapType,
               CacheKeyProvider getCurrentCacheKey,
               TilePredicate passThroughPredicate,
               TilePredicate moveToPredicate,
               EndTurnDamageLookup endTurnDamage,
               TileMovementCost cost,
               TileRoadCost tileRoadCost,
               RelationshipLevelLookup relationshipLevel);

    PathingMap(const PathingMap&) = delete;
    PathingMap& operator=(const PathingMap&) = delete;
    PathingMap(PathingMap&& other) noexcept;
    PathingMap& operator=(PathingMap&& other) noexcept;
    ~PathingMap() = default;

    /**
     * Explicitly dumps the cached pathing state.
     * Mirrors `PathingMap.clear()` (not intended for concurrent invalidation with active writers).
     */
    void clear();

    /**
     * Constructs a list representing the turn-boundary waypoints from the starting point to
     * [destination]. Returns `std::nullopt` if [destination] is not reachable within [maxTurns].
     * Returns an empty vector if `moveRemaining <= 0` and [destination] is not the starting tile.
     */
    std::optional<std::vector<tile::Tile*>> getShortestPath(
        tile::Tile& destination,
        std::int32_t maxTurns = MAX_VALID_TURNS) const;
    std::optional<std::vector<tile::Tile*>> getShortestPath(
        tile::Tile* destination,
        std::int32_t maxTurns = MAX_VALID_TURNS) const;

    /**
     * Gets the tiles reachable with remaining movement this turn.
     * Does not consider whether tiles can actually be entered (use canMoveTo for that).
     * If a tile can be reached within the turn but cannot be passed through, its entry is still
     * recorded using the packed no-pathing movement distance.
     */
    PathsToTilesWithinTurn getMovementToTilesAtPosition() const;

    /**
     * Finds the closest tile matching [endSearchPredicate] within [timeLimitTurns] turns.
     * Ties are broken by tile-owner relationship level, followed by zeroBasedIndex.
     */
    tile::Tile* bfsUntilMatchingTile(std::int32_t timeLimitTurns,
                                     EndSearchPredicate endSearchPredicate) const;
    tile::Tile* bfsUntilMatchingTile(EndSearchPredicate endSearchPredicate) const {
        return bfsUntilMatchingTile(MAX_VALID_TURNS, std::move(endSearchPredicate));
    }

    /**
     * Finds all tiles reachable within [timeLimitTurns] turns matching [tilePredicate].
     * Does not consider line-of-sight obstacles.
     */
    std::vector<tile::Tile*> bfsAllMatchingTiles(std::int32_t timeLimitTurns,
                                                 EndSearchPredicate tilePredicate) const;

    /** Convenience helper calling [bfsAllMatchingTiles] with `timeLimitTurns = 1`. */
    std::vector<tile::Tile*> bfsAllMatchingTilesThisTurn(EndSearchPredicate tilePredicate) const {
        return bfsAllMatchingTiles(1, std::move(tilePredicate));
    }

    /** Returns the cached [RouteNode] for [tile], or an uninitialized RouteNode(0) if absent. */
    RouteNode getCachedNode(const tile::Tile& tile) const;

    std::string toString() const;

    std::string toDebugString(const tile::Tile* destination = nullptr) const;
    std::string toDebugString(const tile::Tile& destination) const {
        return toDebugString(&destination);
    }

    // Companion factory methods mirroring PathingMap.Companion 1:1
    static PathingMap createUnitPathingMap(const mapunit::MapUnit& unit,
                                           bool considerZoneOfControl = true,
                                           bool includeEscortUnit = true);

    static PathingMap createLandAttackPathingMap(const civilization::Civilization& civ,
                                                 const tile::Tile& startingPoint,
                                                 const civilization::Civilization& targetCiv);

    static PathingMap createAmphibiousAttackPathingMap(const civilization::Civilization& civ,
                                                       const tile::Tile& startingPoint,
                                                       const civilization::Civilization& targetCiv);

    static PathingMap createRoadPathingMap(const civilization::Civilization& civ,
                                           const tile::Tile& startingPoint);

private:
    PathingMap(PathingMap&& other, std::unique_lock<std::mutex> otherLock) noexcept;

    std::shared_ptr<PathingMapCache> loadCache() const;
    void storeCache(std::shared_ptr<PathingMapCache> newCache) const;
    bool compareAndSetCache(const std::shared_ptr<PathingMapCache>& expected,
                            const std::shared_ptr<PathingMapCache>& desired) const;

    std::shared_ptr<PathingMapCache> fetchCache() const;

    std::vector<tile::Tile*> pathAsListNoDamage(RouteNode targetNode,
                                                const PathingMapCache& cache) const;
    std::vector<tile::Tile*> pathAsListWithDamage(tile::Tile& targetTile,
                                                  const PathingMapCache& cache) const;

    PathsToTilesWithinTurn getTilesSameTurn(PathingMapCache& cache) const;

    void aStarStepUntilDestination(PathingMapCache& cache,
                                   tile::Tile* destination,
                                   std::int32_t timeLimitTurns) const;

    tile::Tile* bfsStepUntilDestination(PathingMapCache& cache,
                                        EndSearchPredicate endSearchPredicate,
                                        std::int32_t timeLimitTurns) const;

    static PathingMapCacheKey civPathExistCacheKey(const HexCoord& startingPoint) noexcept;
    static bool isTileCanAttackThrough(const civilization::Civilization& civInfo,
                                       const tile::Tile& tile,
                                       const civilization::Civilization& targetCiv);
    static bool isLandTileCanAttackThrough(const civilization::Civilization& civInfo,
                                           const tile::Tile& tile,
                                           const civilization::Civilization& targetCiv);

    TileMap* tileMap_ = nullptr;
    std::string debugId_;
    std::string debugMapType_;
    CacheKeyProvider getCurrentCacheKey_;
    TilePredicate passThroughPredicate_;
    TilePredicate moveToPredicate_;
    EndTurnDamageLookup endTurnDamage_;
    TileMovementCost cost_;
    TileRoadCost tileRoadCost_;
    RelationshipLevelLookup relationshipLevel_;
    mutable std::mutex cacheMutex_;
    mutable std::shared_ptr<PathingMapCache> cacheRef_;
};

std::ostream& operator<<(std::ostream& os, const PathingMap& pathingMap);

} // namespace unciv::logic::map::pathingmap
