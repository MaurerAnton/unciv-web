#include "unciv/logic/map/pathingmap/PathingMapAStarPathfinder.hpp"

#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace unciv::logic::map::pathingmap {

namespace {

void verifyFastestRoadCostInvariant() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() {
        if (AStarPathfinder::FASTEST_ROAD_COST !=
            tile::RoadStatusUtil::movementImproved(tile::RoadStatus::Railroad)) {
            throw std::invalid_argument(
                "FASTEST_ROAD_COST must equal RoadStatus::Railroad movementImproved");
        }
    });
}

} // namespace

std::int32_t AStarPathfinder::computeInitialBufferSize(const TileMap& tileMap) noexcept {
    if (tileMap.tileMatrix.empty()) {
        return 16;
    }
    const std::size_t sum = tileMap.tileMatrix.size() + tileMap.tileMatrix[0].size();
    return sum > 0U ? static_cast<std::int32_t>(sum) : 16;
}

AStarPathfinder::AStarPathfinder(std::string debugId,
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
                                 TileMap& tileMap)
    : debugId_(std::move(debugId)),
      debugMapType_(std::move(debugMapType)),
      destination_(destination),
      passThroughPredicate_(std::move(passThroughPredicate)),
      moveToPredicate_(std::move(moveToPredicate)),
      endTurnDamage_(std::move(endTurnDamage)),
      cost_(std::move(cost)),
      tileRoadCost_(std::move(tileRoadCost)),
      relationshipLevel_(std::move(relationshipLevel)),
      endSearchPredicate_(std::move(endSearchPredicate)),
      cache(std::move(cacheVal)),
      timeLimitTurns_(timeLimitTurns),
      tileMap_(tileMap),
      routeNodes(cache.routeNodes),
      initialBufferSize_(computeInitialBufferSize(tileMap_)),
      tilesInTodo(),
      fpmFullMovement_(cache.key.fullMove),
      damageFreeAnchorCost_(FixedPointMovement::FPM_ZERO),
      todo(initialBufferSize_) {
    verifyFastestRoadCostInvariant();

    if (timeLimitTurns_ <= 0) {
        throw std::invalid_argument("Failed requirement: timeLimitTurns must be > 0");
    }
    if (timeLimitTurns_ >= RouteNode::MAX_TURNS) {
        throw std::invalid_argument(
            "Failed requirement: timeLimitTurns must be < RouteNode::MAX_TURNS");
    }

    tilesInTodo.reserve(static_cast<std::size_t>(initialBufferSize_));

    // Add all initial frontier tiles to the priority queue.
    cache.nodesNeedingNeighbors.forEachSetBit([this](int idx) {
        const RouteNode node(routeNodes->load(static_cast<std::size_t>(idx)));
        if (node.initialized() && moveFromLessThanTimeLimit(node)) {
            todo.add(PrioritizedNode(node, calculateUnderestimatedMovement(node)).bits);
            tilesInTodo[idx] = node.damagingTiles();
        }
    });
}

bool AStarPathfinder::moveFromLessThanTimeLimit(RouteNode node) const {
    return node.turns() < timeLimitTurns_ - 1 ||
           (node.turns() == timeLimitTurns_ - 1 && node.moveUsedThisTurn() < fpmFullMovement_);
}

FixedPointMovement AStarPathfinder::calculateUnderestimatedMovement(RouteNode node) const {
    const tile::Tile& tile = node.tile(tileMap_);
    const FixedPointMovement movementSoFar =
        fpmFullMovement_ * node.turns() + node.moveUsedThisTurn().coerceAtMost(fpmFullMovement_);
    const std::int32_t minRemainingTiles =
        (destination_ != nullptr) ? tile.aerialDistanceTo(*destination_) : 1;
    const FixedPointMovement minRemainingCost =
        tileRoadCost_(tile) + static_cast<float>(minRemainingTiles - 1) * FASTEST_ROAD_COST;
    const FixedPointMovement underestimatedTotal = movementSoFar + minRemainingCost;
    return underestimatedTotal;
}

bool AStarPathfinder::neighborNeedsQueueing(RouteNode currentNode,
                                            const tile::Tile& neighborTile) const {
    const RouteNode alreadyCalculatedNode(
        routeNodes->load(static_cast<std::size_t>(neighborTile.zeroBasedIndex)));
    if (cache.addedNeighborNodes.get(neighborTile.zeroBasedIndex) &&
        alreadyCalculatedNode.damagingTiles() <= currentNode.damagingTiles()) {
        // Note this only checks if THIS thread calculated it.
        return false;
    }
    const auto it = tilesInTodo.find(neighborTile.zeroBasedIndex);
    const std::int32_t todoWithDamage =
        (it != tilesInTodo.end()) ? it->second : std::numeric_limits<std::int32_t>::max();
    if (todoWithDamage <= currentNode.damagingTiles()) {
        // Another tile already queued a route to that neighbor.
        return false;
    }
    return true;
}

bool AStarPathfinder::neighborNeedsCalculating(RouteNode currentNode,
                                               const tile::Tile& neighborTile) {
    const tile::Tile& currentTile = currentNode.tile(tileMap_);
    const HexCoord startingPoint = cache.key.startingPoint;
    const RouteNode alreadyCalculatedNode(
        routeNodes->load(static_cast<std::size_t>(neighborTile.zeroBasedIndex)));

    // If another thread already calculated the best route, queue it and move on.
    if (alreadyCalculatedNode.initialized() &&
        alreadyCalculatedNode.damagingTiles() <= currentNode.damagingTiles()) {
        if (moveFromLessThanTimeLimit(alreadyCalculatedNode)) {
            todo.add(PrioritizedNode(alreadyCalculatedNode,
                                     calculateUnderestimatedMovement(alreadyCalculatedNode))
                         .bits);
        }
        tilesInTodo[neighborTile.zeroBasedIndex] = alreadyCalculatedNode.damagingTiles();
        cache.nodesNeedingNeighbors.set(neighborTile.zeroBasedIndex);
        if (PathingMap::VERBOSE_PATHFINDING_LOGS == startingPoint ||
            PathingMap::VERBOSE_PATHFINDING_LOGS == PathingMap::ALWAYS_LOG) {
            utils::Log::debug("#calculateAndQueue " + currentTile.position.toString() +
                              " queueing " +
                              alreadyCalculatedNode.tile(tileMap_).position.toString() +
                              " because another thread calculated, for " + debugMapType_ + " " +
                              debugId_);
        }
        return false;
    }

    if (!passThroughPredicate_(neighborTile)) { // cannot pass through
        const RouteNode noPathingNode =
            RouteNode::noPathingNode(neighborTile, currentNode.turns());
        routeNodes->store(static_cast<std::size_t>(neighborTile.zeroBasedIndex),
                          noPathingNode.bits);
        cache.addedNeighborNodes.set(neighborTile.zeroBasedIndex);
        cache.nodesNeedingNeighbors.clear(neighborTile.zeroBasedIndex);
        if (PathingMap::VERBOSE_PATHFINDING_LOGS == startingPoint ||
            PathingMap::VERBOSE_PATHFINDING_LOGS == PathingMap::ALWAYS_LOG) {
            utils::Log::debug("#calculateAndQueue " + currentTile.position.toString() + " set " +
                              neighborTile.position.toString() +
                              " as noPathingNode because cannot move there, for " + debugMapType_ +
                              " " + debugId_);
        }
        return false;
    }
    return true;
}

RouteNode AStarPathfinder::findDamageFreeAnchor(RouteNode startNode,
                                                const tile::Tile& neighborTile,
                                                FixedPointMovement firstHopCost) {
    const HexCoord startingPoint = cache.key.startingPoint;
    RouteNode ancestor = startNode;
    FixedPointMovement totalCost = firstHopCost;
    while (true) {
        if (totalCost >= fpmFullMovement_) {
            if (PathingMap::VERBOSE_PATHFINDING_LOGS == startingPoint ||
                PathingMap::VERBOSE_PATHFINDING_LOGS == PathingMap::ALWAYS_LOG) {
                utils::Log::debug("#findDamageFreeAnchor gave up short of " +
                                  neighborTile.position.toString() + ": " +
                                  ancestor.tile(tileMap_).position.toString() + " is already " +
                                  totalCost.toString() + " away, for " + debugMapType_ + " " +
                                  debugId_);
            }
            return RouteNode(); // this ancestor is already too far; anything earlier is even farther
        }
        if (ancestor.canStopOn() && ancestor.endTurnWithoutMoreDamage()) {
            damageFreeAnchorCost_ = totalCost;
            return ancestor;
        }
        const tile::Tile& ancestorTile = ancestor.tile(tileMap_);
        const tile::Tile& parentTile = ancestor.parentTile(tileMap_);
        if (&parentTile == &ancestorTile) {
            if (PathingMap::VERBOSE_PATHFINDING_LOGS == startingPoint ||
                PathingMap::VERBOSE_PATHFINDING_LOGS == PathingMap::ALWAYS_LOG) {
                utils::Log::debug("#findDamageFreeAnchor reached the search's root looking for " +
                                  neighborTile.position.toString() +
                                  " with nothing damage-free usable, for " + debugMapType_ + " " +
                                  debugId_);
            }
            return RouteNode(); // reached the search's root with nothing usable
        }
        ancestor = RouteNode(routeNodes->load(static_cast<std::size_t>(parentTile.zeroBasedIndex)));
        totalCost = (totalCost + cost_(ancestor.tile(tileMap_), ancestorTile))
                        .coerceAtMost(RouteNode::MAX_MOVE_THIS_TURN);
    }
}

// This can use more than the remaining movement, which is intended multi-turn pathfinding behavior.
RouteNode AStarPathfinder::calculateNeighborNode(RouteNode currentNode,
                                                 const tile::Tile& neighborTile) {
    const tile::Tile& currentTile = currentNode.tile(tileMap_);
    const HexCoord startingPoint = cache.key.startingPoint;
    const std::int32_t damagingTiles = currentNode.damagingTiles();
    const FixedPointMovement stepCost =
        cost_(currentTile, neighborTile).coerceAtMost(fpmFullMovement_);
    const bool canMoveTo = currentNode.turns() > 0 || moveToPredicate_(neighborTile);
    const std::int32_t endTurnThereDamage = std::min(endTurnDamage_(neighborTile), 1);
    const bool neighborDamaging = endTurnThereDamage != 0;
    const bool trueSafe = canMoveTo && !neighborDamaging;
    const FixedPointMovement moveSinceStoppable =
        (currentNode.moveSinceStoppable() + stepCost).coerceAtMost(RouteNode::MAX_MOVE_THIS_TURN);
    const FixedPointMovement newMoveSinceStoppable =
        canMoveTo ? FixedPointMovement::FPM_ZERO : moveSinceStoppable;
    const bool midTurn = currentNode.moveUsedThisTurn() < fpmFullMovement_;
    const FixedPointMovement usedSoFar =
        midTurn ? currentNode.moveUsedThisTurn() : FixedPointMovement::FPM_ZERO;
    const FixedPointMovement newUsedMovement =
        (usedSoFar + stepCost).coerceAtMost(fpmFullMovement_);
    const bool thisTurnPassThroughOrSafeEndTurn =
        newUsedMovement < fpmFullMovement_ || trueSafe;
    const civilization::diplomacy::RelationshipLevel relationship =
        relationshipLevel_(neighborTile);

    auto log = [&](const char* verb, const char* context) {
        if (PathingMap::VERBOSE_PATHFINDING_LOGS != startingPoint &&
            PathingMap::VERBOSE_PATHFINDING_LOGS != PathingMap::ALWAYS_LOG) {
            return;
        }
        utils::Log::debug(
            "#calculateAndQueue %s %s %s %s, for %s %s (%s)",
            currentTile.position,
            verb,
            neighborTile.position,
            context,
            debugMapType_,
            debugId_,
            canMoveTo);
    };

    auto newNode = [&](FixedPointMovement nextMoveSinceStoppable,
                       FixedPointMovement nextUsedMovement,
                       std::int32_t turnDelta,
                       std::int32_t nextDamagingTiles) -> RouteNode {
        return RouteNode(
            neighborTile,
            relationship,
            nextMoveSinceStoppable,
            nextUsedMovement,
            currentNode.turns() + turnDelta,
            currentTile,
            nextDamagingTiles,
            neighborDamaging);
    };

    if ((midTurn || currentNode.canStopOn()) && thisTurnPassThroughOrSafeEndTurn) {
        // If we can move to the next tile and either end our turn safely or move away, do so.
        const std::int32_t turnsDelta = midTurn ? 0 : 1;
        log("queuing", "for normal movement");
        return newNode(newMoveSinceStoppable, newUsedMovement, turnsDelta, damagingTiles);
    }

    if (!canMoveTo && moveSinceStoppable < fpmFullMovement_) {
        // If we could have moved here by pausing before entering unstoppable tiles
        // (usually allied units), retroactively pause before entering them.
        const std::int32_t retreatDamagingTiles =
            currentNode.canStopOn()
                ? std::min(damagingTiles + std::min(endTurnDamage_(currentTile), 1),
                           RouteNode::MAX_DAMAGING_TILES)
                : damagingTiles;
        const std::int32_t turnsDelta = currentNode.canStopOn() ? 1 : 0;
        log("queing", "with retroactive pause");
        return newNode(moveSinceStoppable, moveSinceStoppable, turnsDelta, retreatDamagingTiles);
    }

    if (!canMoveTo) {
        // Even pausing as early as possible was not enough: unreachable along this path.
        log("skipping", " as unreachable");
        return RouteNode(); // uninitialized
    }

    // canMoveTo is true, so we can stop here, but it is damaging and we ran out of budget
    // to push past it. Before accepting damage, look backward for a nearer damage-free
    // anchor to retroactively pause at instead, taking no damage at all.
    const RouteNode damageFreeAnchor = findDamageFreeAnchor(currentNode, neighborTile, stepCost);
    if (damageFreeAnchor.initialized()) {
        log("queing", "with retroactive pause before mountains");
        return RouteNode(
            neighborTile,
            relationship,
            FixedPointMovement::FPM_ZERO,
            damageFreeAnchorCost_,
            damageFreeAnchor.turns() + 1,
            currentTile,
            damageFreeAnchor.damagingTiles(),
            neighborDamaging);
    }

    // Ending our turn here takes damage. Add the neighbor tile at lower priority (higher
    // damagingTiles); another route may later replace it with a damage-free path.
    const std::int32_t newDamageTiles =
        std::min(damagingTiles + endTurnThereDamage, RouteNode::MAX_DAMAGING_TILES);
    log("queing", "with taking damage");
    return newNode(FixedPointMovement::FPM_ZERO, stepCost, 1, newDamageTiles);
}

tile::Tile* AStarPathfinder::considerNeighbor(RouteNode currentNode, tile::Tile& neighborTile) {
    const RouteNode alreadyCalculatedNode(
        routeNodes->load(static_cast<std::size_t>(neighborTile.zeroBasedIndex)));
    if (!neighborNeedsQueueing(currentNode, neighborTile)) {
        return nullptr;
    }

    RouteNode neighborNode;
    if (!neighborNeedsCalculating(currentNode, neighborTile)) {
        neighborNode = RouteNode(
            routeNodes->load(static_cast<std::size_t>(neighborTile.zeroBasedIndex)));
    } else {
        const RouteNode newNode = calculateNeighborNode(currentNode, neighborTile);
        if (!newNode.initialized()) {
            return nullptr;
        }
        routeNodes->store(static_cast<std::size_t>(neighborTile.zeroBasedIndex), newNode.bits);
        if (moveFromLessThanTimeLimit(newNode)) {
            todo.add(PrioritizedNode(newNode, calculateUnderestimatedMovement(newNode)).bits);
        }
        tilesInTodo[neighborTile.zeroBasedIndex] = newNode.damagingTiles();
        cache.nodesNeedingNeighbors.set(neighborTile.zeroBasedIndex);
        neighborNode = newNode;
    }

    if (!alreadyCalculatedNode.initialized() && endSearchPredicate_ &&
        endSearchPredicate_(neighborTile, neighborNode)) {
        return &neighborTile;
    }
    return nullptr;
}

tile::Tile* AStarPathfinder::stepUntilDestination() {
    tile::Tile& startTile = tileMap_[cache.key.startingPoint];
    if (endSearchPredicate_ &&
        endSearchPredicate_(
            startTile,
            RouteNode(routeNodes->load(static_cast<std::size_t>(startTile.zeroBasedIndex))))) {
        return &startTile;
    }

    while (todo.isNotEmpty()) {
        const PrioritizedNode currentPrioritizedNode(todo.poll());
        const RouteNode currentNode(
            routeNodes->load(static_cast<std::size_t>(currentPrioritizedNode.tileIdx())));
        tile::Tile& currentTile = currentNode.tile(tileMap_);
        for (tile::Tile* neighborTilePtr : currentTile.neighbors()) {
            if (neighborTilePtr == nullptr) {
                continue;
            }
            tile::Tile* foundTargetTile = considerNeighbor(currentNode, *neighborTilePtr);
            if (foundTargetTile != nullptr) {
                return foundTargetTile;
            }
        }
        // Mark this tile as having had its neighbors added.
        tilesInTodo.erase(currentTile.zeroBasedIndex);
        cache.nodesNeedingNeighbors.clear(currentTile.zeroBasedIndex);
        cache.addedNeighborNodes.set(currentTile.zeroBasedIndex);
        // If we reached the destination (or another thread did), stop.
        if (destination_ != nullptr &&
            RouteNode(routeNodes->load(static_cast<std::size_t>(destination_->zeroBasedIndex)))
                .initialized()) {
            return destination_;
        }
    }
    return nullptr;
}

std::string AStarPathfinder::toString() const {
    return "AStarPathfinder[debugMapType=" + debugMapType_ + " debugId=" + debugId_ + "]";
}

std::string AStarPathfinder::cacheToDebugString() const {
    return cache.toDebugString(tileMap_, destination_);
}

std::string AStarPathfinder::queueToDebugString() const {
    std::string out;
    todo.forEach([&out](std::int64_t bits) {
        out += PrioritizedNode(bits).toString();
        out += '\n';
    });
    return out;
}

std::ostream& operator<<(std::ostream& os, const AStarPathfinder& pathfinder) {
    return os << pathfinder.toString();
}

} // namespace unciv::logic::map::pathingmap
