#pragma once

#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/pathingmap/FixedPointMovement.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/logic/map/pathingmap/PathingMapCache.hpp"
#include "unciv/logic/map/pathingmap/PrioritizedNode.hpp"
#include "unciv/logic/map/pathingmap/RouteNode.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/utils/LongPriorityQueue.hpp"

#include <cstdint>
#include <iosfwd>
#include <memory>
#include <string>
#include <unordered_map>

namespace unciv::logic::map::pathingmap {

/**
 * Single-search A* / priority-BFS pathfinder operating on a forked [PathingMapCache].
 *
 * Each tile is expanded at most once per damage-tier, and the computed packed [RouteNode]
 * entries in [routeNodes] can be reused across subsequent searches toward different targets.
 *
 * Mirrors `com.unciv.logic.map.pathingmap.AStarPathfinder` (in PathingMapAStarPathfinder.kt) 1:1.
 */
class AStarPathfinder {
public:
    /**
     * Fastest possible per-tile road cost (Railroad improved movement = 0.1f).
     * Must match `RoadStatusUtil::movementImproved(RoadStatus::Railroad)` so the heuristic
     * remains admissible and does not bias cached routes away from railroads.
     */
    static constexpr float FASTEST_ROAD_COST = 0.1f;

    AStarPathfinder(std::string debugId,
                    std::string debugMapType,
                    tile::Tile* destination,
                    PathingMap::TilePredicate passThroughPredicate,
                    PathingMap::TilePredicate moveToPredicate,
                    PathingMap::EndTurnDamageLookup endTurnDamage,
                    PathingMap::TileMovementCost cost,
                    PathingMap::TileRoadCost tileRoadCost,
                    PathingMap::RelationshipLevelLookup relationshipLevel,
                    PathingMap::EndSearchPredicate endSearchPredicate,
                    PathingMapCache cacheVal,
                    std::int32_t timeLimitTurns,
                    TileMap& tileMap);

    AStarPathfinder(const AStarPathfinder&) = delete;
    AStarPathfinder& operator=(const AStarPathfinder&) = delete;
    AStarPathfinder(AStarPathfinder&&) = delete;
    AStarPathfinder& operator=(AStarPathfinder&&) = delete;
    ~AStarPathfinder() = default;

    /**
     * Expands frontier tiles until [destination] is reached, [endSearchPredicate] returns true,
     * or the frontier queue [todo] is exhausted within [timeLimitTurns].
     */
    tile::Tile* stepUntilDestination();

    std::string toString() const;

    /** Formats the current cache state for diagnostic/test inspection. */
    std::string cacheToDebugString() const;

    /** Formats all queued [PrioritizedNode] entries currently in [todo]. */
    std::string queueToDebugString() const;

private:
    bool moveFromLessThanTimeLimit(RouteNode node) const;
    FixedPointMovement calculateUnderestimatedMovement(RouteNode node) const;
    bool neighborNeedsQueueing(RouteNode currentNode, const tile::Tile& neighborTile) const;
    bool neighborNeedsCalculating(RouteNode currentNode, const tile::Tile& neighborTile);
    RouteNode findDamageFreeAnchor(RouteNode startNode,
                                   const tile::Tile& neighborTile,
                                   FixedPointMovement firstHopCost);
    RouteNode calculateNeighborNode(RouteNode currentNode, const tile::Tile& neighborTile);
    tile::Tile* considerNeighbor(RouteNode currentNode, tile::Tile& neighborTile);

    static std::int32_t computeInitialBufferSize(const TileMap& tileMap) noexcept;

    std::string debugId_;
    std::string debugMapType_;
    tile::Tile* destination_ = nullptr;
    PathingMap::TilePredicate passThroughPredicate_;
    PathingMap::TilePredicate moveToPredicate_;
    PathingMap::EndTurnDamageLookup endTurnDamage_;
    PathingMap::TileMovementCost cost_;
    PathingMap::TileRoadCost tileRoadCost_;
    PathingMap::RelationshipLevelLookup relationshipLevel_;
    PathingMap::EndSearchPredicate endSearchPredicate_;

public:
    /** Forked cache updated during this search and merged back by [PathingMap]. */
    PathingMapCache cache;

private:
    std::int32_t timeLimitTurns_ = 0;
    TileMap& tileMap_;

public:
    /** Shared route node array aliased from `cache.routeNodes`. */
    std::shared_ptr<RouteNodeArray> routeNodes;

private:
    std::int32_t initialBufferSize_ = 0;

public:
    /** Maps queued tile zeroBasedIndex -> lowest damagingTiles count currently in [todo]. */
    std::unordered_map<std::int32_t, std::int32_t> tilesInTodo;

private:
    FixedPointMovement fpmFullMovement_{};
    FixedPointMovement damageFreeAnchorCost_{};

public:
    /**
     * Frontier priority queue for tiles to expand, ordered by packed [PrioritizedNode] bits
     * (damagingTiles, underestimatedTotal, turns, moveUsedThisTurn, moveSinceStoppable,
     * relationshipLevel, tileIdx).
     */
    utils::LongPriorityQueue todo;
};

std::ostream& operator<<(std::ostream& os, const AStarPathfinder& pathfinder);

} // namespace unciv::logic::map::pathingmap
