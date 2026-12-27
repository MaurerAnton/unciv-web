#pragma once

#include "unciv/ForwardDecls.hpp"

#include <cstddef>
#include <functional>
#include <limits>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::map {

/**
 * Priority queue entry pairing a [tile] with its estimated total cost [priority].
 *
 * Mirrors `data class TilePriority(val tile: Tile, val priority: Float)` in `AStar.kt` 1:1.
 */
struct TilePriority {
    tile::Tile* tile = nullptr;
    float priority = 0.0f;

    TilePriority() = default;
    TilePriority(tile::Tile* tilePtr, float priorityVal) noexcept
        : tile(tilePtr), priority(priorityVal) {}

    bool operator==(const TilePriority& other) const noexcept = default;
    bool operator!=(const TilePriority& other) const noexcept = default;
};

/**
 * AStar is an implementation of the A* search algorithm, commonly used for finding the shortest
 * path in a weighted graph.
 *
 * The algorithm maintains a priority queue of frontier tiles ordered by estimated total cost
 * (cumulative cost so far plus heuristic estimate to the goal).
 *
 * Mirrors `com.unciv.logic.map.AStar` 1:1.
 */
class AStar {
public:
    /**
     * Optional runtime hook fallback for custom neighbor traversal when testing
     * without full Tile neighbor initialization.
     */
    struct RuntimeHooks {
        std::function<std::vector<tile::Tile*>(const tile::Tile& tile)> getTileNeighbors;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /** The initial tile where the search begins. */
    tile::Tile* startingPoint = nullptr;

    /** Maximum number of tiles to search. */
    int maxSize = std::numeric_limits<int>::max();

    /**
     * Constructs an A* search using pointer-taking callbacks.
     *
     * @param startingPoint Initial tile where the search begins.
     * @param predicate Determines whether a tile should be considered for further exploration.
     * @param cost Returns the movement cost from `fromTile` to `toTile`.
     * @param heuristic Estimates the remaining cost from `(currentTile, neighbor)` to the goal.
     */
    AStar(tile::Tile* startingPoint,
          std::function<bool(tile::Tile*)> predicate,
          std::function<float(tile::Tile*, tile::Tile*)> cost,
          std::function<float(tile::Tile*, tile::Tile*)> heuristic);

    /**
     * Constructs an A* search using reference-taking callbacks.
     */
    AStar(tile::Tile& startingPoint,
          std::function<bool(tile::Tile&)> predicate,
          std::function<float(tile::Tile&, tile::Tile&)> cost,
          std::function<float(tile::Tile&, tile::Tile&)> heuristic);

    AStar(const AStar&) = default;
    AStar& operator=(const AStar&) = default;
    AStar(AStar&&) noexcept = default;
    AStar& operator=(AStar&&) noexcept = default;
    ~AStar() = default;

    /** Continues the search process until there are no more tiles left to check. */
    void stepToEnd();

    /**
     * Continues the search process until either [destination] is reached or there are
     * no more tiles left to check.
     * @return `*this` for method chaining.
     */
    AStar& stepUntilDestination(tile::Tile* destination);
    AStar& stepUntilDestination(tile::Tile& destination);

    /**
     * Processes one step in the A* algorithm, expanding the search from the lowest-priority
     * frontier tile to its neighbors.
     *
     * If `maxSize` is reached or no more tiles are available, this method clears the queue / does nothing.
     */
    void nextStep();

    /**
     * Constructs a path from [destination] back to [startingPoint] (including both).
     * If [destination] has not been reached, the returned vector is empty.
     */
    std::vector<tile::Tile*> getPathTo(tile::Tile* destination) const;
    std::vector<tile::Tile*> getPathTo(tile::Tile& destination) const;

    /** @return `true` if there are no more tiles to be checked in the search. */
    bool hasEnded() const noexcept { return tilesToCheck_.empty(); }

    /** @return `true` if [tile] has been reached during the search. */
    bool hasReachedTile(const tile::Tile* tile) const;
    bool hasReachedTile(const tile::Tile& tile) const;

    /** @return All tiles that have been reached so far in the search. */
    std::unordered_set<tile::Tile*> getReachedTiles() const;

    /** @return Number of tiles that have been reached so far in the search. */
    int size() const noexcept { return static_cast<int>(tilesReached_.size()); }

private:
    struct TilePairHash {
        std::size_t operator()(const std::pair<tile::Tile*, tile::Tile*>& pair) const noexcept {
            const std::size_t h1 = std::hash<tile::Tile*>{}(pair.first);
            const std::size_t h2 = std::hash<tile::Tile*>{}(pair.second);
            return h1 ^ (h2 * 2654435761ULL + 0x9e3779b9ULL + (h1 << 6) + (h1 >> 2));
        }
    };

    /**
     * Min-heap comparator for `std::priority_queue`: tiles with lower priority float
     * receive higher precedence (top of heap).
     */
    struct TilePriorityGreater {
        bool operator()(const TilePriority& lhs, const TilePriority& rhs) const noexcept {
            return lhs.priority > rhs.priority;
        }
    };

    float getCost(tile::Tile* from, tile::Tile* to);

    std::function<bool(tile::Tile*)> predicate_;
    std::function<float(tile::Tile*, tile::Tile*)> cost_;
    std::function<float(tile::Tile*, tile::Tile*)> heuristic_;

    /** Cache for storing computed edge costs. */
    std::unordered_map<std::pair<tile::Tile*, tile::Tile*>, float, TilePairHash> costCache_;

    /** Frontier min-heap priority queue ordered by cumulative cost + heuristic. */
    std::priority_queue<TilePriority, std::vector<TilePriority>, TilePriorityGreater> tilesToCheck_;

    /** Map where each tile reached points to its parent tile. */
    std::unordered_map<tile::Tile*, tile::Tile*> tilesReached_;

    /** Map holding the cumulative cost to reach each tile. */
    std::unordered_map<tile::Tile*, float> cumulativeTileCost_;
};

} // namespace unciv::logic::map
