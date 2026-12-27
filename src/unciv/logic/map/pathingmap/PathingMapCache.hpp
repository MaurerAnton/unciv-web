#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/pathingmap/FixedPointMovement.hpp"
#include "unciv/logic/map/pathingmap/RouteNode.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::map::pathingmap {

/**
 * Converts a float movement value to FixedPointMovement.
 * Mirrors `@Pure fun Float.toFixedPointMove() = FixedPointMovement.fpmFromMovement(this)`.
 */
inline FixedPointMovement toFixedPointMove(float value) noexcept {
    return FixedPointMovement::fpmFromMovement(value);
}

/**
 * Subtracts a FixedPointMovement from an integer movement count.
 * Mirrors `@Pure operator fun Int.minus(other: FixedPointMovement)`.
 */
constexpr FixedPointMovement operator-(std::int32_t lhs, FixedPointMovement rhs) noexcept {
    return FixedPointMovement::fpmFromMovement(lhs) - rhs;
}

/**
 * Single entry in [PathsToTilesWithinTurn], pairing a reachable tile with its immediate
 * parent tile along the same-turn route and the cumulative movement spent this turn.
 *
 * Mirrors `com.unciv.logic.map.mapunit.movement.UnitMovement.ParentTileAndTotalMovement` 1:1,
 * placed here to keep `pathingmap` and `mapunit::movement` header dependencies acyclic.
 */
struct ParentTileAndTotalMovement {
    tile::Tile* tile = nullptr;
    tile::Tile* parentTile = nullptr;
    float totalMovement = 0.0f;

    constexpr ParentTileAndTotalMovement() noexcept = default;
    constexpr ParentTileAndTotalMovement(tile::Tile* tilePtr,
                                         tile::Tile* parentTilePtr,
                                         float totalMovementVal) noexcept
        : tile(tilePtr), parentTile(parentTilePtr), totalMovement(totalMovementVal) {}

    constexpr bool operator==(const ParentTileAndTotalMovement& other) const noexcept = default;
    constexpr bool operator!=(const ParentTileAndTotalMovement& other) const noexcept = default;

    std::string toString() const;
};

std::ostream& operator<<(std::ostream& os, const ParentTileAndTotalMovement& entry);

/**
 * Ordered map of tiles reachable within the current turn to their parent tile and total movement.
 * Should contain the current unit location even when the unit has no remaining movement.
 *
 * Mirrors `com.unciv.logic.map.mapunit.movement.PathsToTilesWithinTurn` 1:1.
 */
class PathsToTilesWithinTurn
    : public gdx::OrderedMap<tile::Tile*, ParentTileAndTotalMovement> {
public:
    using Base = gdx::OrderedMap<tile::Tile*, ParentTileAndTotalMovement>;
    using Base::Base;

    bool isEmpty() const noexcept { return empty(); }
    bool isNotEmpty() const noexcept { return !empty(); }

    bool containsKey(const tile::Tile* tile) const;
    bool containsKey(const tile::Tile& tile) const { return containsKey(&tile); }

    /**
     * Reconstructs the path of tiles from the starting tile (excluded) to [tile] (included).
     * Throws std::runtime_error if [tile] is not present in this map.
     */
    std::vector<tile::Tile*> getPathToTile(tile::Tile* tile) const;
    std::vector<tile::Tile*> getPathToTile(tile::Tile& tile) const {
        return getPathToTile(&tile);
    }

    std::string toString() const;
};

std::ostream& operator<<(std::ostream& os, const PathsToTilesWithinTurn& paths);

/**
 * Cache invalidation key uniquely identifying the starting coordinate and movement budget
 * of a cached pathfinding search.
 *
 * Mirrors `com.unciv.logic.map.pathingmap.PathingMapCacheKey` 1:1.
 */
struct PathingMapCacheKey {
    HexCoord startingPoint{};
    FixedPointMovement moveRemaining{};
    FixedPointMovement fullMove{};

    constexpr PathingMapCacheKey() noexcept = default;
    constexpr PathingMapCacheKey(HexCoord startingPointVal,
                                 FixedPointMovement moveRemainingVal,
                                 FixedPointMovement fullMoveVal) noexcept
        : startingPoint(startingPointVal),
          moveRemaining(moveRemainingVal),
          fullMove(fullMoveVal) {}

    constexpr bool operator==(const PathingMapCacheKey& other) const noexcept = default;
    constexpr bool operator!=(const PathingMapCacheKey& other) const noexcept = default;

    constexpr std::int32_t hashCode() const noexcept {
        std::uint32_t h = static_cast<std::uint32_t>(startingPoint.hashCode());
        h = h * 31U + static_cast<std::uint32_t>(moveRemaining.hashCode());
        h = h * 31U + static_cast<std::uint32_t>(fullMove.hashCode());
        return static_cast<std::int32_t>(h);
    }

    std::string toString() const;
};

std::ostream& operator<<(std::ostream& os, const PathingMapCacheKey& key);

/**
 * Thread-safe fixed-size array of packed 64-bit RouteNode bit payloads shared across
 * a [PathingMapCache] and its concurrent [PathingMapCache::forkForPathfinding] forks.
 *
 * Uses atomic 64-bit loads/stores so concurrent pathfinding threads reading and writing
 * tile route entries never incur C++ data-race undefined behavior.
 */
class RouteNodeArray {
public:
    class SlotRef {
    public:
        explicit SlotRef(std::atomic<std::int64_t>* slot) noexcept : slot_(slot) {}

        operator std::int64_t() const noexcept {
            return slot_->load(std::memory_order_acquire);
        }

        SlotRef& operator=(std::int64_t value) noexcept {
            slot_->store(value, std::memory_order_release);
            return *this;
        }

    private:
        std::atomic<std::int64_t>* slot_;
    };

    explicit RouteNodeArray(std::size_t count = 0);

    RouteNodeArray(const RouteNodeArray&) = delete;
    RouteNodeArray& operator=(const RouteNodeArray&) = delete;
    RouteNodeArray(RouteNodeArray&&) = delete;
    RouteNodeArray& operator=(RouteNodeArray&&) = delete;
    ~RouteNodeArray() = default;

    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0U; }

    std::int64_t load(std::size_t index) const noexcept {
        return data_[index].load(std::memory_order_acquire);
    }

    void store(std::size_t index, std::int64_t value) noexcept {
        data_[index].store(value, std::memory_order_release);
    }

    SlotRef operator[](std::size_t index) noexcept { return SlotRef(&data_[index]); }
    std::int64_t operator[](std::size_t index) const noexcept { return load(index); }

    void fill(std::int64_t value) noexcept;

private:
    std::unique_ptr<std::atomic<std::int64_t>[]> data_;
    std::size_t size_ = 0U;
};

/**
 * Shared pathfinding cache storing frontier bitsets, packed 64-bit route nodes, and
 * cached single-turn movement results for a fixed [PathingMapCacheKey].
 *
 * Mirrors `com.unciv.logic.map.pathingmap.PathingMapCache` 1:1.
 */
class PathingMapCache {
public:
    /** The key for this cache. If the key no longer matches, then the cache is invalid. */
    PathingMapCacheKey key;

    /**
     * Frontier list of tiles to be checked.
     * In exceptional cases, a node already calculated may be left here and recalculated later.
     * BitSet used to minimize memory allocations.
     */
    utils::BitSet nodesNeedingNeighbors;

    /**
     * BitSet tracking which tiles have already had their neighbors expanded.
     * Helps avoid redundant calculations and ensures each tile is processed only once.
     */
    utils::BitSet addedNeighborNodes;

    /**
     * Array where each tile reached during the search stores its packed RouteNode bits
     * (including parent clock direction used to reconstruct paths).
     * Shared across forks created by [forkForPathfinding].
     */
    std::shared_ptr<RouteNodeArray> routeNodes;

    /** Cached same-turn movement paths populated on demand by PathingMap. */
    PathsToTilesWithinTurn tilesSameTurn;

    /** Mutex synchronizing access to [nodesNeedingNeighbors] and [addedNeighborNodes]. */
    mutable std::mutex bitsetsMutex;

    /** Mutex synchronizing lazy population and reads of [tilesSameTurn]. */
    mutable std::mutex tilesSameTurnMutex;

    /**
     * Creates an empty [PathingMapCache], using [tileMap] only for allocating the bitsets
     * and route node array to the proper size.
     */
    PathingMapCache(PathingMapCacheKey keyVal, const TileMap& tileMap);

    PathingMapCache(const PathingMapCache&) = delete;
    PathingMapCache& operator=(const PathingMapCache&) = delete;
    PathingMapCache(PathingMapCache&& other) noexcept;
    PathingMapCache& operator=(PathingMapCache&& other) = delete;
    ~PathingMapCache() = default;

    bool isCacheValid(const PathingMapCacheKey& latestKey) const noexcept {
        return key == latestKey;
    }

    /** Thread-safe check returning true iff [nodesNeedingNeighbors] has at least one set bit. */
    bool hasNodesNeedingNeighbors() const;

    /** Thread-safe snapshot of both frontier bitsets under [bitsetsMutex]. */
    void snapshotBitsets(utils::BitSet& outNodesNeedingNeighbors,
                         utils::BitSet& outAddedNeighborNodes) const;

    /**
     * Returns a mutable fork for pathfinding.
     *
     * Shares the same [routeNodes] array, but copies the frontier bitsets.
     * Does not copy [tilesSameTurn].
     */
    PathingMapCache forkForPathfinding() const;

    /**
     * Merges a fork created with [forkForPathfinding], modifying [addedNeighborNodes]
     * and [nodesNeedingNeighbors]. Also mutates `update.nodesNeedingNeighbors`, meaning
     * the fork should be discarded afterwards.
     */
    void mergePathfindingFork(PathingMapCache& update);

    void clear();

    std::string toDebugString(const TileMap& tileMap,
                              const tile::Tile* destination = nullptr) const;
    std::string toDebugString(const TileMap& tileMap, const tile::Tile& destination) const {
        return toDebugString(tileMap, &destination);
    }

    std::string toString() const;

private:
    struct MoveLockGuard {
        std::unique_lock<std::mutex> tilesSameTurnLock;
        std::unique_lock<std::mutex> bitsetsLock;
    };

    static MoveLockGuard acquireMoveLocks(const PathingMapCache& other);

    PathingMapCache(PathingMapCacheKey keyVal,
                    utils::BitSet nodesNeedingNeighborsVal,
                    utils::BitSet addedNeighborNodesVal,
                    std::shared_ptr<RouteNodeArray> routeNodesVal);

    PathingMapCache(PathingMapCache&& other, MoveLockGuard locks) noexcept;

    void appendDebugFormattedNode(std::string& out,
                                  const tile::Tile* tile,
                                  const tile::Tile* destination) const;
};

std::ostream& operator<<(std::ostream& os, const PathingMapCache& cache);

} // namespace unciv::logic::map::pathingmap

namespace std {

template <>
struct hash<unciv::logic::map::pathingmap::PathingMapCacheKey> {
    std::size_t operator()(
        const unciv::logic::map::pathingmap::PathingMapCacheKey& key) const noexcept {
        std::size_t h = std::hash<unciv::logic::map::HexCoord>{}(key.startingPoint);
        h ^= std::hash<unciv::logic::map::pathingmap::FixedPointMovement>{}(key.moveRemaining) +
             0x9e3779b9U + (h << 6U) + (h >> 2U);
        h ^= std::hash<unciv::logic::map::pathingmap::FixedPointMovement>{}(key.fullMove) +
             0x9e3779b9U + (h << 6U) + (h >> 2U);
        return h;
    }
};

} // namespace std
