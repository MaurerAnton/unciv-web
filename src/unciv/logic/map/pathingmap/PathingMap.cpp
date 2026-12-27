#include "unciv/logic/map/pathingmap/PathingMap.hpp"

#include "unciv/logic/map/MapPathing.hpp"
#include "unciv/logic/map/pathingmap/PathingMapAStarPathfinder.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace unciv::logic::map::pathingmap {

namespace {

// Canonical ordinal for RelationshipLevel::Favorable (0=Unforgivable..5=Favorable..7=Ally).
constexpr std::int32_t kRelationshipFavorableOrdinal = 5;

constexpr civilization::diplomacy::RelationshipLevel favorableRelationship() noexcept {
    return static_cast<civilization::diplomacy::RelationshipLevel>(kRelationshipFavorableOrdinal);
}

std::mutex& pathingMapHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

PathingMap::RuntimeHooks& pathingMapHooksSlot() {
    static PathingMap::RuntimeHooks hooks;
    return hooks;
}

PathingMap::RuntimeHooks currentPathingMapHooks() {
    std::lock_guard<std::mutex> lock(pathingMapHooksMutex());
    return pathingMapHooksSlot();
}

std::string formatPointerAddress(const void* ptr) {
    std::ostringstream oss;
    oss << ptr;
    return oss.str();
}

std::string resolveUnitDebugId(const mapunit::MapUnit& unit,
                               const PathingMap::RuntimeHooks& hooks,
                               const tile::Tile::RuntimeHooks& tileHooks) {
    if (hooks.unitToString) {
        return hooks.unitToString(unit);
    }
    if (tileHooks.getUnitName) {
        return tileHooks.getUnitName(unit);
    }
    return "MapUnit@" + formatPointerAddress(&unit);
}

std::string resolveCivDebugId(const civilization::Civilization& civ,
                              const PathingMap::RuntimeHooks& hooks,
                              const tile::Tile::RuntimeHooks& tileHooks) {
    if (hooks.civToString) {
        return hooks.civToString(civ);
    }
    if (tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    return "Civilization@" + formatPointerAddress(&civ);
}

TileMap& resolveCivTileMap(const civilization::Civilization& civ,
                           const tile::Tile& startingPoint,
                           const PathingMap::RuntimeHooks& hooks) {
    if (hooks.getCivTileMap) {
        if (TileMap* mapPtr = hooks.getCivTileMap(civ)) {
            return *mapPtr;
        }
    }
    if (startingPoint.tileMap != nullptr) {
        return *startingPoint.tileMap;
    }
    throw std::logic_error(
        "PathingMap: unable to resolve TileMap (neither RuntimeHooks::getCivTileMap nor "
        "startingPoint.tileMap is set)");
}

civilization::diplomacy::RelationshipLevel lookupRelationshipForTile(
    const tile::Tile& tile,
    const civilization::Civilization* civ,
    const std::function<std::optional<civilization::diplomacy::RelationshipLevel>(
        const civilization::Civilization&,
        const civilization::Civilization&)>& getRelationshipIgnoreAfraid) {
    if (civ == nullptr || !getRelationshipIgnoreAfraid) {
        return favorableRelationship();
    }
    const civilization::Civilization* owner = tile.getOwner();
    if (owner == nullptr) {
        return favorableRelationship();
    }
    const auto rel = getRelationshipIgnoreAfraid(*owner, *civ);
    return rel.has_value() ? *rel : favorableRelationship();
}

bool checkCanCivPassThroughTiles(
    const civilization::Civilization& passingCiv,
    const civilization::Civilization& tileOwner,
    const std::function<bool(const civilization::Civilization&,
                             const civilization::Civilization&)>& canPassFn) {
    if (canPassFn) {
        return canPassFn(passingCiv, tileOwner);
    }
    return false;
}

bool isTileCanAttackThroughWithCallback(
    const civilization::Civilization& civInfo,
    const tile::Tile& tile,
    const civilization::Civilization& targetCiv,
    const std::function<bool(const civilization::Civilization&,
                             const civilization::Civilization&)>& canPassFn) {
    if (tile.isImpassible()) {
        return false;
    }
    const civilization::Civilization* owner = tile.getOwner();
    return owner == &targetCiv || owner == nullptr ||
           checkCanCivPassThroughTiles(civInfo, *owner, canPassFn);
}

template <typename Fn>
auto runTimed(std::string_view spanName, Fn&& fn) {
    const auto hooks = currentPathingMapHooks();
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
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.timeThis) {
        using ResultT = decltype(fn());
        if constexpr (std::is_void_v<ResultT>) {
            tileHooks.timeThis(spanName, [&]() { fn(); });
            return;
        } else {
            std::optional<ResultT> result;
            tileHooks.timeThis(spanName, [&]() { result.emplace(fn()); });
            return std::move(*result);
        }
    }
    return fn();
}

} // namespace

// --- RuntimeHooks lifecycle ---

void PathingMap::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(pathingMapHooksMutex());
    pathingMapHooksSlot() = std::move(hooks);
}

PathingMap::RuntimeHooks PathingMap::getRuntimeHooks() {
    return currentPathingMapHooks();
}

void PathingMap::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(pathingMapHooksMutex());
    pathingMapHooksSlot() = RuntimeHooks{};
}

// --- Constructors & move operations ---

PathingMap::PathingMap(TileMap& tileMap,
                       std::string debugId,
                       std::string debugMapType,
                       CacheKeyProvider getCurrentCacheKey,
                       TilePredicate passThroughPredicate,
                       TilePredicate moveToPredicate,
                       EndTurnDamageLookup endTurnDamage,
                       TileMovementCost cost,
                       TileRoadCost tileRoadCost,
                       RelationshipLevelLookup relationshipLevel)
    : tileMap_(&tileMap),
      debugId_(std::move(debugId)),
      debugMapType_(std::move(debugMapType)),
      getCurrentCacheKey_(std::move(getCurrentCacheKey)),
      passThroughPredicate_(std::move(passThroughPredicate)),
      moveToPredicate_(std::move(moveToPredicate)),
      endTurnDamage_(std::move(endTurnDamage)),
      cost_(std::move(cost)),
      tileRoadCost_(std::move(tileRoadCost)),
      relationshipLevel_(std::move(relationshipLevel)),
      cacheRef_(nullptr) {}

PathingMap::PathingMap(PathingMap&& other, std::unique_lock<std::mutex> /*otherLock*/) noexcept
    : tileMap_(other.tileMap_),
      debugId_(std::move(other.debugId_)),
      debugMapType_(std::move(other.debugMapType_)),
      getCurrentCacheKey_(std::move(other.getCurrentCacheKey_)),
      passThroughPredicate_(std::move(other.passThroughPredicate_)),
      moveToPredicate_(std::move(other.moveToPredicate_)),
      endTurnDamage_(std::move(other.endTurnDamage_)),
      cost_(std::move(other.cost_)),
      tileRoadCost_(std::move(other.tileRoadCost_)),
      relationshipLevel_(std::move(other.relationshipLevel_)),
      cacheRef_(std::move(other.cacheRef_)) {}

PathingMap::PathingMap(PathingMap&& other) noexcept
    : PathingMap(std::move(other), std::unique_lock<std::mutex>(other.cacheMutex_)) {}

PathingMap& PathingMap::operator=(PathingMap&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    std::scoped_lock lock(cacheMutex_, other.cacheMutex_);
    tileMap_ = other.tileMap_;
    debugId_ = std::move(other.debugId_);
    debugMapType_ = std::move(other.debugMapType_);
    getCurrentCacheKey_ = std::move(other.getCurrentCacheKey_);
    passThroughPredicate_ = std::move(other.passThroughPredicate_);
    moveToPredicate_ = std::move(other.moveToPredicate_);
    endTurnDamage_ = std::move(other.endTurnDamage_);
    cost_ = std::move(other.cost_);
    tileRoadCost_ = std::move(other.tileRoadCost_);
    relationshipLevel_ = std::move(other.relationshipLevel_);
    cacheRef_ = std::move(other.cacheRef_);
    return *this;
}

// --- Atomic cache reference helpers ---

std::shared_ptr<PathingMapCache> PathingMap::loadCache() const {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    return cacheRef_;
}

void PathingMap::storeCache(std::shared_ptr<PathingMapCache> newCache) const {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    cacheRef_ = std::move(newCache);
}

bool PathingMap::compareAndSetCache(const std::shared_ptr<PathingMapCache>& expected,
                                    const std::shared_ptr<PathingMapCache>& desired) const {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    if (cacheRef_.get() != expected.get()) {
        return false;
    }
    cacheRef_ = desired;
    return true;
}

// --- Core PathingMap operations ---

void PathingMap::clear() {
    const std::shared_ptr<PathingMapCache> cache = loadCache();
    if ((cache != nullptr && VERBOSE_PATHFINDING_LOGS == cache->key.startingPoint) ||
        VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
        utils::Log::debug("#clear explicitly dumping caches for " + debugMapType_ + " " +
                          debugId_);
    }
    storeCache(nullptr);
}

std::shared_ptr<PathingMapCache> PathingMap::fetchCache() const {
    const PathingMapCacheKey latestKey = getCurrentCacheKey_();
    const std::shared_ptr<PathingMapCache> oldCache = loadCache();
    if (oldCache != nullptr && oldCache->isCacheValid(latestKey)) {
        if (VERBOSE_PATHFINDING_LOGS == oldCache->key.startingPoint ||
            VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
            utils::Log::debug("#fetchCache() reusing existing " + debugMapType_ + " " + debugId_ +
                              " cache " + oldCache->toString() + " because keys are unchanged");
        }
        return oldCache; // if the cache is still valid, keep using it
    }
    if (oldCache != nullptr) {
        if (VERBOSE_PATHFINDING_LOGS == oldCache->key.startingPoint ||
            VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
            utils::Log::debug("#fetchCache() dumping cache " + debugMapType_ + " " + debugId_ +
                              " " + oldCache->toString() + " because " + latestKey.toString() +
                              " does not match");
        }
        storeCache(nullptr); // if the cache is invalid, dump it
    }

    auto newCache = std::make_shared<PathingMapCache>(latestKey, *tileMap_);
    const FixedPointMovement movementUsedThisTurn =
        (latestKey.fullMove - latestKey.moveRemaining)
            .coerceIn(FixedPointMovement::FPM_ZERO, RouteNode::MAX_MOVE_THIS_TURN);
    const tile::Tile& tile = (*tileMap_)[latestKey.startingPoint];
    const RouteNode root = RouteNode::rootNode(tile, movementUsedThisTurn);
    newCache->routeNodes->store(static_cast<std::size_t>(tile.zeroBasedIndex), root.bits);
    newCache->nodesNeedingNeighbors.set(tile.zeroBasedIndex, true);

    // compareAndSet, in case another thread tried to initialize in parallel.
    if (compareAndSetCache(nullptr, newCache)) {
        if (VERBOSE_PATHFINDING_LOGS == latestKey.startingPoint ||
            VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
            utils::Log::debug("#fetchCache() initialized new cache " + debugMapType_ + " " +
                              debugId_ + " " + newCache->toString());
        }
        return newCache;
    }
    if (VERBOSE_PATHFINDING_LOGS == latestKey.startingPoint ||
        VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
        utils::Log::debug("#fetchCache() retrying cache fetch due to data race initializing cache " +
                          newCache->toString());
    }
    return fetchCache();
}

std::optional<std::vector<tile::Tile*>> PathingMap::getShortestPath(tile::Tile& destination,
                                                                    std::int32_t maxTurns) const {
    return runTimed("PathingMap.getShortestPath", [&]() -> std::optional<std::vector<tile::Tile*>> {
        const std::shared_ptr<PathingMapCache> cache = fetchCache();
        if (destination.position == cache->key.startingPoint) {
            if (VERBOSE_PATHFINDING_LOGS == cache->key.startingPoint ||
                VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
                utils::Log::debug(
                    "#getShortestPath returning startingPoint cache.key.startingPoint for " +
                    debugMapType_ + " " + debugId_);
            }
            return std::vector<tile::Tile*>{&destination};
        }
        if (cache->key.moveRemaining <= 0) {
            if (VERBOSE_PATHFINDING_LOGS == cache->key.startingPoint ||
                VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
                utils::Log::debug("#getShortestPath emulating no-movement-pathing bug to " +
                                  destination.toString() + " for " + debugMapType_ + " " +
                                  debugId_);
            }
            return std::vector<tile::Tile*>{};
        }

        // If we don't already know the shortest path and might yet find it, search.
        const RouteNode targetNode(
            cache->routeNodes->load(static_cast<std::size_t>(destination.zeroBasedIndex)));
        if (!targetNode.initialized() && cache->hasNodesNeedingNeighbors()) {
            if (VERBOSE_PATHFINDING_LOGS == cache->key.startingPoint ||
                VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
                utils::Log::debug("#getShortestPath(" + destination.position.toString() +
                                  ") calculating for " + debugMapType_ + " " + debugId_);
            }
            aStarStepUntilDestination(*cache, &destination, maxTurns);
        }

        const RouteNode bestTarget(
            cache->routeNodes->load(static_cast<std::size_t>(destination.zeroBasedIndex)));
        // If the target is not reachable within maxTurns, return nothing.
        if (!bestTarget.initialized() || bestTarget.isNoPathingNode()) {
            if (VERBOSE_PATHFINDING_LOGS == cache->key.startingPoint ||
                VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
                utils::Log::debug("#getShortestPath returning no path to " +
                                  destination.toString() + " for " + debugMapType_ + " " +
                                  debugId_);
            }
            return std::nullopt;
        }

        std::vector<tile::Tile*> result =
            (bestTarget.damagingTiles() == 0)
                ? pathAsListNoDamage(bestTarget, *cache)
                : pathAsListWithDamage(destination, *cache);

        if (VERBOSE_PATHFINDING_LOGS == cache->key.startingPoint ||
            VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
            std::string positions = "[";
            for (std::size_t i = 0; i < result.size(); ++i) {
                if (i > 0U) {
                    positions += ", ";
                }
                positions += result[i] != nullptr ? result[i]->position.toString() : "null";
            }
            positions += ']';
            utils::Log::debug("#getShortestPath returning " + positions + " to " +
                              destination.toString() + " for " + debugMapType_ + " " + debugId_);
        }
        return result;
    });
}

std::optional<std::vector<tile::Tile*>> PathingMap::getShortestPath(tile::Tile* destination,
                                                                    std::int32_t maxTurns) const {
    if (destination == nullptr) {
        return std::nullopt;
    }
    return getShortestPath(*destination, maxTurns);
}

std::vector<tile::Tile*> PathingMap::pathAsListNoDamage(RouteNode targetNode,
                                                        const PathingMapCache& cache) const {
    // routeNodes now holds the shortest route, so extract turn-boundary waypoints.
    RouteNode currentNode = targetNode;
    std::vector<tile::Tile*> result;
    result.push_back(&currentNode.tile(*tileMap_));
    std::int32_t turns = currentNode.turns();
    while (true) {
        tile::Tile& parentTile = currentNode.parentTile(*tileMap_);
        const RouteNode parentNode(
            cache.routeNodes->load(static_cast<std::size_t>(parentTile.zeroBasedIndex)));
        if (parentTile.position == cache.key.startingPoint) {
            break;
        }
        if (parentNode.turns() < turns && parentNode.endTurnWithoutMoreDamage()) {
            result.push_back(&parentTile);
            turns = parentNode.turns();
        }
        currentNode = parentNode;
    }
    std::reverse(result.begin(), result.end());
    return result;
}

std::vector<tile::Tile*> PathingMap::pathAsListWithDamage(tile::Tile& targetTile,
                                                          const PathingMapCache& cache) const {
    // Get the whole list of tile indices along the selected path, then reverse it.
    std::vector<std::int32_t> pathTileIndices;
    pathTileIndices.reserve(16);
    tile::Tile* walkTile = &targetTile;
    while (walkTile->position != cache.key.startingPoint) {
        pathTileIndices.push_back(walkTile->zeroBasedIndex);
        const RouteNode node(
            cache.routeNodes->load(static_cast<std::size_t>(walkTile->zeroBasedIndex)));
        walkTile = &node.parentTile(*tileMap_);
    }
    std::reverse(pathTileIndices.begin(), pathTileIndices.end());

    // Recalculate optimal turn-boundary stop positions along the physical tile chain.
    tile::Tile& startTile = (*tileMap_)[cache.key.startingPoint];
    const FixedPointMovement fpmFullMovement = cache.key.fullMove;
    std::vector<tile::Tile*> result;
    auto addWaypoint = [&](tile::Tile* tile) {
        if (tile != &startTile && (result.empty() || result.back() != tile)) {
            result.push_back(tile);
        }
    };

    FixedPointMovement moveThisTurn = FixedPointMovement::FPM_ZERO;
    tile::Tile* previousTile = &startTile;
    RouteNode previousNode(
        cache.routeNodes->load(static_cast<std::size_t>(startTile.zeroBasedIndex)));
    tile::Tile* lastFullSafeTile = &startTile;
    FixedPointMovement moveSinceFullSafe = FixedPointMovement::FPM_ZERO;
    tile::Tile* lastStoppableTile = &startTile;
    FixedPointMovement moveSinceStoppable = FixedPointMovement::FPM_ZERO;

    for (std::size_t i = 0; i < pathTileIndices.size(); ++i) {
        tile::Tile* nextTile = tileMap_->tileList[static_cast<std::size_t>(pathTileIndices[i])].get();
        const RouteNode nextNode(
            cache.routeNodes->load(static_cast<std::size_t>(nextTile->zeroBasedIndex)));
        FixedPointMovement moveCost;
        if (!nextNode.endTurnWithoutMoreDamage()) {
            moveCost = cost_(*previousTile, *nextTile);
        } else if (nextNode.turns() == previousNode.turns()) {
            moveCost = nextNode.moveUsedThisTurn() - previousNode.moveUsedThisTurn();
        } else {
            moveCost = nextNode.moveUsedThisTurn();
        }

        if (previousNode.endTurnWithoutMoreDamage() && !nextNode.endTurnWithoutMoreDamage()) {
            lastFullSafeTile = previousTile;
            moveSinceFullSafe = FixedPointMovement::FPM_ZERO;
        }
        if (previousNode.canStopOn() && !nextNode.canStopOn()) {
            lastStoppableTile = previousTile;
            moveSinceStoppable = FixedPointMovement::FPM_ZERO;
        }
        moveSinceFullSafe += moveCost;
        moveSinceStoppable += moveCost;

        moveThisTurn += moveCost;
        if (moveThisTurn > fpmFullMovement) { // choose best place to end the turn
            tile::Tile* endTurnTile = nullptr;
            if (moveSinceFullSafe < moveThisTurn) { // end turn on last tile that was non-damaging
                endTurnTile = lastFullSafeTile;
                moveThisTurn = moveSinceFullSafe;
            } else if (moveSinceStoppable < moveThisTurn) { // end turn on last stoppable tile
                endTurnTile = lastStoppableTile;
                moveThisTurn = moveSinceStoppable;
            } else { // end turn on previous tile
                endTurnTile = previousTile;
                moveThisTurn = moveCost;
            }
            addWaypoint(endTurnTile);
            lastFullSafeTile = endTurnTile;
            lastStoppableTile = endTurnTile;
            moveSinceFullSafe = moveThisTurn;
            moveSinceStoppable = moveThisTurn;
        }
        previousTile = nextTile;
        previousNode = nextNode;
    }

    // The destination is always the final waypoint, whether or not it happened to also be a
    // forced turn-boundary above.
    addWaypoint(&targetTile);
    return result;
}

PathsToTilesWithinTurn PathingMap::getMovementToTilesAtPosition() const {
    const std::shared_ptr<PathingMapCache> cache = fetchCache();
    {
        std::lock_guard<std::mutex> lock(cache->tilesSameTurnMutex);
        if (cache->tilesSameTurn.isNotEmpty()) {
            if (VERBOSE_PATHFINDING_LOGS == cache->key.startingPoint ||
                VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
                utils::Log::debug("#getMovementToTilesAtPosition returning cached tilesSameTurn[len=" +
                                  std::to_string(cache->tilesSameTurn.size()) + "] for " +
                                  debugMapType_ + " " + debugId_);
            }
            return cache->tilesSameTurn;
        }
    }
    // Otherwise, find all tiles reachable this turn, plus 1 extra tile to include enemies
    // reachable for attack this turn.
    if (cache->hasNodesNeedingNeighbors()) {
        if (VERBOSE_PATHFINDING_LOGS == cache->key.startingPoint ||
            VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
            utils::Log::debug("#getMovementToTilesAtPosition calculating for " + debugMapType_ +
                              " " + debugId_);
        }
        aStarStepUntilDestination(*cache, nullptr, 1);
    }
    return getTilesSameTurn(*cache);
}

tile::Tile* PathingMap::bfsUntilMatchingTile(std::int32_t timeLimitTurns,
                                             EndSearchPredicate endSearchPredicate) const {
    const std::shared_ptr<PathingMapCache> cache = fetchCache();
    return bfsStepUntilDestination(*cache, std::move(endSearchPredicate), timeLimitTurns);
}

std::vector<tile::Tile*> PathingMap::bfsAllMatchingTiles(std::int32_t timeLimitTurns,
                                                         EndSearchPredicate tilePredicate) const {
    std::vector<tile::Tile*> results;
    EndSearchPredicate searchPredicate = [&](tile::Tile& tile, RouteNode node) -> bool {
        if (tilePredicate && tilePredicate(tile, node)) {
            results.push_back(&tile);
        }
        return false;
    };
    const std::shared_ptr<PathingMapCache> cache = fetchCache();
    bfsStepUntilDestination(*cache, std::move(searchPredicate), timeLimitTurns);
    return results;
}

PathsToTilesWithinTurn PathingMap::getTilesSameTurn(PathingMapCache& cache) const {
    PathsToTilesWithinTurn snapshot;
    bool calculatedHere = false;
    {
        std::lock_guard<std::mutex> lock(cache.tilesSameTurnMutex);
        if (cache.tilesSameTurn.isNotEmpty()) {
            if (VERBOSE_PATHFINDING_LOGS == cache.key.startingPoint ||
                VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG) {
                utils::Log::debug(
                    "#getMovementToTilesAtPosition returning cached tilesSameTurn[len=" +
                    std::to_string(cache.tilesSameTurn.size()) +
                    "] which was calculated by another thread for " + debugMapType_ + " " +
                    debugId_);
            }
            return cache.tilesSameTurn;
        }

        const FixedPointMovement initialMovement = cache.key.fullMove - cache.key.moveRemaining;
        utils::BitSet needingCopy;
        utils::BitSet addedCopy;
        cache.snapshotBitsets(needingCopy, addedCopy);

        // Add all tiles in turn 0 (or reachable as swap/attack targets in turn 0).
        addedCopy.forEachSetBit([&](int idx) {
            const RouteNode node(cache.routeNodes->load(static_cast<std::size_t>(idx)));
            if (node.initialized() && node.turns() == 0) {
                tile::Tile& tile = node.tile(*tileMap_);
                tile::Tile& parent = node.parentTile(*tileMap_);
                cache.tilesSameTurn[&tile] = ParentTileAndTotalMovement(
                    &tile, &parent, (node.moveUsedThisTurn() - initialMovement).toFloat());
            }
        });
        needingCopy.forEachSetBit([&](int idx) {
            const RouteNode node(cache.routeNodes->load(static_cast<std::size_t>(idx)));
            if (node.initialized() && node.turns() == 0) {
                tile::Tile& tile = node.tile(*tileMap_);
                tile::Tile& parent = node.parentTile(*tileMap_);
                cache.tilesSameTurn[&tile] = ParentTileAndTotalMovement(
                    &tile, &parent, (node.moveUsedThisTurn() - initialMovement).toFloat());
            }
        });
        snapshot = cache.tilesSameTurn;
        calculatedHere = true;
    }

    if (calculatedHere && (VERBOSE_PATHFINDING_LOGS == cache.key.startingPoint ||
                           VERBOSE_PATHFINDING_LOGS == ALWAYS_LOG)) {
        std::string positions = "[";
        bool first = true;
        for (const auto& [tilePtr, _] : snapshot) {
            if (!first) {
                positions += ", ";
            }
            first = false;
            positions += tilePtr != nullptr ? tilePtr->position.toString() : "null";
        }
        positions += ']';
        utils::Log::debug("#getMovementToTilesAtPosition calculcated tilesSameTurn=" + positions +
                          " for " + debugMapType_ + " " + debugId_);
    }
    return snapshot;
}

RouteNode PathingMap::getCachedNode(const tile::Tile& tile) const {
    const std::shared_ptr<PathingMapCache> cache = loadCache();
    if (!cache || !cache->routeNodes) {
        return RouteNode(0);
    }
    const int idx = tile.zeroBasedIndex;
    if (idx < 0 || static_cast<std::size_t>(idx) >= cache->routeNodes->size()) {
        return RouteNode(0);
    }
    return RouteNode(cache->routeNodes->load(static_cast<std::size_t>(idx)));
}

void PathingMap::aStarStepUntilDestination(PathingMapCache& cache,
                                           tile::Tile* destination,
                                           std::int32_t timeLimitTurns) const {
    AStarPathfinder finder(
        debugId_,
        debugMapType_,
        destination,
        passThroughPredicate_,
        moveToPredicate_,
        endTurnDamage_,
        cost_,
        tileRoadCost_,
        relationshipLevel_,
        [](tile::Tile&, RouteNode) { return false; },
        cache.forkForPathfinding(),
        std::min(timeLimitTurns, MAX_VALID_TURNS),
        *tileMap_);
    finder.stepUntilDestination();

    // Merge the pathfinder's tilesChecked and tilesToCheck back into the shared cache atomically.
    cache.mergePathfindingFork(finder.cache);
}

tile::Tile* PathingMap::bfsStepUntilDestination(PathingMapCache& cache,
                                                EndSearchPredicate endSearchPredicate,
                                                std::int32_t timeLimitTurns) const {
    AStarPathfinder finder(
        debugId_,
        debugMapType_,
        nullptr,
        passThroughPredicate_,
        moveToPredicate_,
        endTurnDamage_,
        cost_,
        tileRoadCost_,
        relationshipLevel_,
        std::move(endSearchPredicate),
        cache.forkForPathfinding(),
        std::min(timeLimitTurns, MAX_VALID_TURNS),
        *tileMap_);
    tile::Tile* result = finder.stepUntilDestination();

    // Merge the pathfinder's tilesChecked and tilesToCheck back into the shared cache atomically.
    cache.mergePathfindingFork(finder.cache);

    return result;
}

std::string PathingMap::toString() const {
    const std::shared_ptr<PathingMapCache> cache = loadCache();
    const std::string keyStr = cache ? cache->key.toString() : std::string("null");
    return "PathingMap[debugMapType=" + debugMapType_ + " debugId=" + debugId_ +
           " key=" + keyStr + "]";
}

std::string PathingMap::toDebugString(const tile::Tile* destination) const {
    return fetchCache()->toDebugString(*tileMap_, destination);
}

// --- Companion factory methods ---

PathingMap PathingMap::createUnitPathingMap(const mapunit::MapUnit& unit,
                                            bool considerZoneOfControl,
                                            bool includeEscortUnit) {
    const RuntimeHooks hooks = currentPathingMapHooks();
    const tile::Tile::RuntimeHooks tileHooks = tile::Tile::getRuntimeHooks();
    const TileMap::RuntimeHooks tileMapHooks = TileMap::getRuntimeHooks();

    const std::string name = !considerZoneOfControl
                                 ? "createUnitPathingMapNoZoc"
                                 : (!includeEscortUnit ? "createUnitPathingMapNoEscort"
                                                       : "createUnitPathingMap");

    if (!hooks.getUnitCurrentTile) {
        throw std::logic_error(
            "PathingMap::RuntimeHooks::getUnitCurrentTile must be configured");
    }
    tile::Tile* initialTile = hooks.getUnitCurrentTile(unit);
    if (initialTile == nullptr || initialTile->tileMap == nullptr) {
        throw std::logic_error(
            "PathingMap::createUnitPathingMap: unit.currentTile or its tileMap is null");
    }
    TileMap& tileMap = *initialTile->tileMap;

    // Precalculate max movement values mirroring upstream optimization.
    const std::int32_t selfFullMove =
        hooks.getUnitMaxMovement ? hooks.getUnitMaxMovement(unit) : 1;
    const mapunit::MapUnit* initialEscort =
        (includeEscortUnit && hooks.getUnitOtherEscortUnit)
            ? hooks.getUnitOtherEscortUnit(unit)
            : nullptr;
    const std::int32_t otherUnitFullMove =
        (initialEscort != nullptr && hooks.getUnitMaxMovement)
            ? hooks.getUnitMaxMovement(*initialEscort)
            : MAX_VALID_TURNS;

    const mapunit::MapUnit* unitPtr = &unit;

    auto getUnitCivFn = hooks.getUnitCiv ? hooks.getUnitCiv : tileHooks.getUnitCiv;
    auto getUnitCurrentTileFn = hooks.getUnitCurrentTile;
    auto isUnitEscortingFn = hooks.isUnitEscorting;
    auto getUnitOtherEscortUnitFn = hooks.getUnitOtherEscortUnit;
    auto getUnitCurrentMovementFn = hooks.getUnitCurrentMovement;
    auto getCannotPassThroughReasonFn = hooks.getUnitCannotPassThroughReason;
    auto fallbackCanPassThroughFn = tileMapHooks.canUnitPassThrough;
    auto canUnitMoveToFn = hooks.canUnitMoveTo;
    auto fallbackCanMoveToFn = tileMapHooks.canUnitMoveTo;
    auto getDamageFromTerrainFn = hooks.getUnitDamageFromTerrain;
    auto getMoveCostFn = hooks.getMovementCostBetweenAdjacentTilesEscort;
    auto getRelationshipFn = hooks.getRelationshipIgnoreAfraid;

    CacheKeyProvider getCurrentCacheKey =
        [unitPtr,
         includeEscortUnit,
         selfFullMove,
         otherUnitFullMove,
         getUnitCurrentTileFn,
         isUnitEscortingFn,
         getUnitOtherEscortUnitFn,
         getUnitCurrentMovementFn]() -> PathingMapCacheKey {
        const mapunit::MapUnit* escort =
            (includeEscortUnit && isUnitEscortingFn && isUnitEscortingFn(*unitPtr) &&
             getUnitOtherEscortUnitFn)
                ? getUnitOtherEscortUnitFn(*unitPtr)
                : nullptr;
        const tile::Tile* curTile = getUnitCurrentTileFn(*unitPtr);
        const HexCoord startPos = curTile != nullptr ? curTile->position : HexCoord::Zero;
        const float selfMove = getUnitCurrentMovementFn ? getUnitCurrentMovementFn(*unitPtr) : 0.0f;
        const FixedPointMovement escortMove =
            (escort != nullptr && getUnitCurrentMovementFn)
                ? toFixedPointMove(getUnitCurrentMovementFn(*escort))
                : RouteNode::MAX_MOVE_THIS_TURN;
        const FixedPointMovement moveRemaining =
            FixedPointMovement::fpmFromMovement(selfMove).coerceAtMost(escortMove);
        const std::int32_t effectiveFullMove =
            std::min(selfFullMove, escort != nullptr ? otherUnitFullMove : MAX_VALID_TURNS);
        return PathingMapCacheKey(
            startPos, moveRemaining, FixedPointMovement::fpmFromMovement(effectiveFullMove));
    };

    TilePredicate passThroughPred =
        [unitPtr, includeEscortUnit, getCannotPassThroughReasonFn, fallbackCanPassThroughFn](
            const tile::Tile& tile) -> bool {
        if (getCannotPassThroughReasonFn) {
            return !getCannotPassThroughReasonFn(*unitPtr, tile, includeEscortUnit).has_value();
        }
        if (fallbackCanPassThroughFn) {
            return fallbackCanPassThroughFn(*unitPtr, tile);
        }
        return !tile.isImpassible();
    };

    TilePredicate moveToPred =
        [unitPtr, includeEscortUnit, canUnitMoveToFn, fallbackCanMoveToFn](
            const tile::Tile& tile) -> bool {
        if (canUnitMoveToFn) {
            return canUnitMoveToFn(
                *unitPtr, tile, /*assumeCanPassThrough=*/true, /*allowSwap=*/false,
                includeEscortUnit);
        }
        if (fallbackCanMoveToFn) {
            return fallbackCanMoveToFn(*unitPtr, tile);
        }
        return true;
    };

    EndTurnDamageLookup endTurnDamageFn =
        [unitPtr, getDamageFromTerrainFn](const tile::Tile& tile) -> std::int32_t {
        return getDamageFromTerrainFn ? getDamageFromTerrainFn(*unitPtr, tile) : 0;
    };

    TileMovementCost costFn =
        [unitPtr, considerZoneOfControl, includeEscortUnit, getMoveCostFn](
            const tile::Tile& from, const tile::Tile& to) -> FixedPointMovement {
        if (getMoveCostFn) {
            return FixedPointMovement::fpmFromMovement(
                getMoveCostFn(*unitPtr, from, to, considerZoneOfControl, includeEscortUnit));
        }
        return FixedPointMovement::FPM_ONE;
    };

    TileRoadCost roadCostFn =
        [unitPtr, getUnitCivFn](const tile::Tile& tile) -> FixedPointMovement {
        const civilization::Civilization* civ = getUnitCivFn ? getUnitCivFn(*unitPtr) : nullptr;
        if (civ == nullptr) {
            return FixedPointMovement::FPM_ONE;
        }
        return FixedPointMovement::fpmFromMovement(
            tile::RoadStatusUtil::movement(tile.getConnectionStatus(*civ)));
    };

    RelationshipLevelLookup relationshipFn =
        [unitPtr, getUnitCivFn, getRelationshipFn](
            const tile::Tile& tile) -> civilization::diplomacy::RelationshipLevel {
        const civilization::Civilization* civ = getUnitCivFn ? getUnitCivFn(*unitPtr) : nullptr;
        return lookupRelationshipForTile(tile, civ, getRelationshipFn);
    };

    return PathingMap(
        tileMap,
        resolveUnitDebugId(unit, hooks, tileHooks),
        name,
        std::move(getCurrentCacheKey),
        std::move(passThroughPred),
        std::move(moveToPred),
        std::move(endTurnDamageFn),
        std::move(costFn),
        std::move(roadCostFn),
        std::move(relationshipFn));
}

PathingMap PathingMap::createLandAttackPathingMap(const civilization::Civilization& civ,
                                                  const tile::Tile& startingPoint,
                                                  const civilization::Civilization& targetCiv) {
    const RuntimeHooks hooks = currentPathingMapHooks();
    const tile::Tile::RuntimeHooks tileHooks = tile::Tile::getRuntimeHooks();
    TileMap& tileMap = resolveCivTileMap(civ, startingPoint, hooks);

    const civilization::Civilization* civPtr = &civ;
    const civilization::Civilization* targetCivPtr = &targetCiv;
    const HexCoord startPos = startingPoint.position;
    auto canPassFn = hooks.canCivPassThroughTiles ? hooks.canCivPassThroughTiles
                                                  : tileHooks.canCivPassThroughTiles;
    auto getRelationshipFn = hooks.getRelationshipIgnoreAfraid;

    return PathingMap(
        tileMap,
        resolveCivDebugId(civ, hooks, tileHooks),
        "createLandAttackPathingMap",
        [startPos]() -> PathingMapCacheKey { return civPathExistCacheKey(startPos); },
        [civPtr, targetCivPtr, canPassFn](const tile::Tile& tile) -> bool {
            return tile.isLand &&
                   isTileCanAttackThroughWithCallback(*civPtr, tile, *targetCivPtr, canPassFn);
        },
        [](const tile::Tile&) -> bool { return true; },
        [](const tile::Tile&) -> std::int32_t { return 0; },
        [civPtr](const tile::Tile& from, const tile::Tile& to) -> FixedPointMovement {
            return FixedPointMovement::fpmFromMovement(
                MapPathing::roadPreferredMovementCost(*civPtr, from, to));
        },
        [civPtr](const tile::Tile& tile) -> FixedPointMovement {
            return FixedPointMovement::fpmFromMovement(
                tile::RoadStatusUtil::movement(tile.getConnectionStatus(*civPtr)));
        },
        [civPtr, getRelationshipFn](
            const tile::Tile& tile) -> civilization::diplomacy::RelationshipLevel {
            return lookupRelationshipForTile(tile, civPtr, getRelationshipFn);
        });
}

PathingMap PathingMap::createAmphibiousAttackPathingMap(
    const civilization::Civilization& civ,
    const tile::Tile& startingPoint,
    const civilization::Civilization& targetCiv) {
    const RuntimeHooks hooks = currentPathingMapHooks();
    const tile::Tile::RuntimeHooks tileHooks = tile::Tile::getRuntimeHooks();
    TileMap& tileMap = resolveCivTileMap(civ, startingPoint, hooks);

    const civilization::Civilization* civPtr = &civ;
    const civilization::Civilization* targetCivPtr = &targetCiv;
    const HexCoord startPos = startingPoint.position;
    auto canPassFn = hooks.canCivPassThroughTiles ? hooks.canCivPassThroughTiles
                                                  : tileHooks.canCivPassThroughTiles;
    auto getRelationshipFn = hooks.getRelationshipIgnoreAfraid;

    return PathingMap(
        tileMap,
        resolveCivDebugId(civ, hooks, tileHooks),
        "createAmphibiousAttackPathingMap",
        [startPos]() -> PathingMapCacheKey { return civPathExistCacheKey(startPos); },
        [civPtr, targetCivPtr, canPassFn](const tile::Tile& tile) -> bool {
            return isTileCanAttackThroughWithCallback(*civPtr, tile, *targetCivPtr, canPassFn);
        },
        [](const tile::Tile&) -> bool { return true; },
        [](const tile::Tile&) -> std::int32_t { return 0; },
        [civPtr](const tile::Tile& from, const tile::Tile& to) -> FixedPointMovement {
            return FixedPointMovement::fpmFromMovement(
                MapPathing::roadPreferredMovementCost(*civPtr, from, to));
        },
        [civPtr](const tile::Tile& tile) -> FixedPointMovement {
            return FixedPointMovement::fpmFromMovement(
                tile::RoadStatusUtil::movement(tile.getConnectionStatus(*civPtr)));
        },
        [civPtr, getRelationshipFn](
            const tile::Tile& tile) -> civilization::diplomacy::RelationshipLevel {
            return lookupRelationshipForTile(tile, civPtr, getRelationshipFn);
        });
}

PathingMap PathingMap::createRoadPathingMap(const civilization::Civilization& civ,
                                            const tile::Tile& startingPoint) {
    const RuntimeHooks hooks = currentPathingMapHooks();
    const tile::Tile::RuntimeHooks tileHooks = tile::Tile::getRuntimeHooks();
    TileMap& tileMap = resolveCivTileMap(civ, startingPoint, hooks);

    const civilization::Civilization* civPtr = &civ;
    const HexCoord startPos = startingPoint.position;
    auto getRelationshipFn = hooks.getRelationshipIgnoreAfraid;

    // Use a max movement speed equal to improved (non-rail) road speed so the path
    // ends its turn on every non-rail tile along the route (full movement = 0.5).
    return PathingMap(
        tileMap,
        resolveCivDebugId(civ, hooks, tileHooks),
        "createRoadPathingMap",
        [startPos]() -> PathingMapCacheKey {
            return PathingMapCacheKey(
                startPos, FixedPointMovement::FPM_POINT_FIVE, FixedPointMovement::FPM_POINT_FIVE);
        },
        [civPtr](const tile::Tile& tile) -> bool {
            return MapPathing::isValidRoadPathTile(*civPtr, tile);
        },
        [](const tile::Tile&) -> bool { return true; },
        [](const tile::Tile&) -> std::int32_t { return 0; },
        [civPtr](const tile::Tile&, const tile::Tile& to) -> FixedPointMovement {
            return (to.hasRoadConnection(*civPtr, false) || to.hasRailroadConnection(false))
                       ? FixedPointMovement::FPM_POINT_FIVE
                       : FixedPointMovement::FPM_ONE;
        },
        [](const tile::Tile&) -> FixedPointMovement { return FixedPointMovement::FPM_ONE; },
        [civPtr, getRelationshipFn](
            const tile::Tile& tile) -> civilization::diplomacy::RelationshipLevel {
            return lookupRelationshipForTile(tile, civPtr, getRelationshipFn);
        });
}

PathingMapCacheKey PathingMap::civPathExistCacheKey(const HexCoord& startingPoint) noexcept {
    return PathingMapCacheKey(
        startingPoint, RouteNode::MAX_MOVE_THIS_TURN, RouteNode::MAX_MOVE_THIS_TURN);
}

bool PathingMap::isTileCanAttackThrough(const civilization::Civilization& civInfo,
                                        const tile::Tile& tile,
                                        const civilization::Civilization& targetCiv) {
    const RuntimeHooks hooks = currentPathingMapHooks();
    const tile::Tile::RuntimeHooks tileHooks = tile::Tile::getRuntimeHooks();
    auto canPassFn = hooks.canCivPassThroughTiles ? hooks.canCivPassThroughTiles
                                                  : tileHooks.canCivPassThroughTiles;
    return isTileCanAttackThroughWithCallback(civInfo, tile, targetCiv, canPassFn);
}

bool PathingMap::isLandTileCanAttackThrough(const civilization::Civilization& civInfo,
                                            const tile::Tile& tile,
                                            const civilization::Civilization& targetCiv) {
    return tile.isLand && isTileCanAttackThrough(civInfo, tile, targetCiv);
}

std::ostream& operator<<(std::ostream& os, const PathingMap& pathingMap) {
    return os << pathingMap.toString();
}

} // namespace unciv::logic::map::pathingmap
