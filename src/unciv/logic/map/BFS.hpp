#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/tile/TileInterface.hpp"

#include <concepts>
#include <cstddef>
#include <deque>
#include <functional>
#include <limits>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::map {

/**
 * Generic breadth-first search over any tile graph implementing `tile::TileInterface<T>`
 * (such as `tile::Tile` or `view::TileView`), mirroring Kotlin's `class BFS<T : TileInterface<T>>`.
 *
 * Note: `ForwardDecls.hpp` declares non-template `class BFS;` for `tile::Tile`, so the generic
 * template is provided as `GenericBFS<T>` while `BFS` provides the concrete `tile::Tile`
 * implementation without conflicting with the forward declaration.
 *
 * @tparam T Tile node type satisfying `tile::IsTileInterface<T>`.
 */
template <typename T>
    requires tile::IsTileInterface<T>
class GenericBFS {
public:
    using NodePtr = typename tile::TileInterface<T>::NeighborPointer;
    using Predicate = std::function<bool(NodePtr)>;

    /** Starting tile from which to start the search. */
    NodePtr startingPoint = nullptr;

    /** Maximum number of tiles to search. */
    int maxSize = std::numeric_limits<int>::max();

    /**
     * Constructs a breadth-first search starting at [startingPoint] using [predicate]
     * to determine whether subsequent neighboring tiles should be considered.
     */
    GenericBFS(NodePtr start, Predicate predicate)
        : startingPoint(start), predicate_(std::move(predicate)) {
        if (startingPoint != nullptr) {
            tilesToCheck_.push_back(startingPoint);
            tilesReached_[startingPoint] = startingPoint;
        }
    }

    /** Process fully until there is nowhere left to check. */
    void stepToEnd() {
        while (!hasEnded()) {
            nextStep();
        }
    }

    /**
     * Process until either [destination] is reached or there is nowhere left to check.
     * @return `*this` for chaining.
     */
    GenericBFS& stepUntilDestination(NodePtr destination) {
        while (tilesReached_.find(destination) == tilesReached_.end() && !hasEnded()) {
            nextStep();
        }
        return *this;
    }

    /**
     * Process one tile-to-search, fetching all neighbors not yet touched
     * and adding those that fulfill the predicate to the reached set
     * and to the yet-to-be-processed queue.
     *
     * Will do nothing when `hasEnded()` returns `true`.
     *
     * @return The tile that was checked, or `nullptr` if there was nothing to do.
     */
    NodePtr nextStep() {
        if (static_cast<int>(tilesReached_.size()) >= maxSize) {
            tilesToCheck_.clear();
            return nullptr;
        }
        if (tilesToCheck_.empty()) {
            return nullptr;
        }
        NodePtr current = tilesToCheck_.front();
        tilesToCheck_.pop_front();
        if (current == nullptr) {
            return nullptr;
        }
        for (NodePtr neighbor : current->getNeighbors()) {
            if (neighbor != nullptr &&
                tilesReached_.find(neighbor) == tilesReached_.end() &&
                (!predicate_ || predicate_(neighbor))) {
                tilesReached_[neighbor] = current;
                tilesToCheck_.push_back(neighbor);
            }
        }
        return current;
    }

    /**
     * @return A path from [destination] back to [startingPoint], including both,
     *         or empty if [destination] has not been reached.
     */
    std::vector<NodePtr> getPathTo(NodePtr destination) const {
        std::vector<NodePtr> path;
        NodePtr currentNode = destination;
        while (currentNode != nullptr) {
            auto it = tilesReached_.find(currentNode);
            if (it == tilesReached_.end()) {
                break; // destination is not in our path
            }
            path.push_back(currentNode);
            if (currentNode == startingPoint) {
                break;
            }
            currentNode = it->second;
        }
        return path;
    }

    /** @return `true` if there are no more tiles to check. */
    bool hasEnded() const noexcept { return tilesToCheck_.empty(); }

    /** @return `true` if [tile] has been reached. */
    bool hasReachedTile(NodePtr tile) const {
        return tilesReached_.find(tile) != tilesReached_.end();
    }

    /** @return All tiles reached so far. */
    std::unordered_set<NodePtr> getReachedTiles() const {
        std::unordered_set<NodePtr> result;
        result.reserve(tilesReached_.size());
        for (const auto& [tile, parent] : tilesReached_) {
            (void)parent;
            result.insert(tile);
        }
        return result;
    }

    /** @return Number of tiles reached so far. */
    int size() const noexcept { return static_cast<int>(tilesReached_.size()); }

private:
    Predicate predicate_;
    /** Remaining tiles to check. */
    std::deque<NodePtr> tilesToCheck_;
    /** Each tile reached points to its parent tile, where we got to it from. */
    std::unordered_map<NodePtr, NodePtr> tilesReached_;
};

/**
 * Defines intermediate steps of a breadth-first search over `tile::Tile` nodes,
 * for use in either shortest-path queries or connected-component discovery.
 *
 * Mirrors `com.unciv.logic.map.BFS` specialized for `tile::Tile` 1:1 (and matches
 * the non-template forward declaration in `ForwardDecls.hpp`).
 */
class BFS {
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

    /** Starting tile from which to start the search. */
    tile::Tile* startingPoint = nullptr;

    /** Maximum number of tiles to search. */
    int maxSize = std::numeric_limits<int>::max();

    /**
     * Constructs a BFS starting at [start] with a pointer-taking [predicate].
     */
    BFS(tile::Tile* start, std::function<bool(tile::Tile*)> predicate);

    /**
     * Constructs a BFS starting at [start] with a reference-taking [predicate].
     */
    BFS(tile::Tile& start, std::function<bool(tile::Tile&)> predicate);

    BFS(const BFS&) = default;
    BFS& operator=(const BFS&) = default;
    BFS(BFS&&) noexcept = default;
    BFS& operator=(BFS&&) noexcept = default;
    ~BFS() = default;

    /** Process fully until there is nowhere left to check. */
    void stepToEnd();

    /**
     * Process until either [destination] is reached or there is nowhere left to check.
     * @return `*this` for chaining.
     */
    BFS& stepUntilDestination(tile::Tile* destination);
    BFS& stepUntilDestination(tile::Tile& destination);

    /**
     * Process one tile-to-search, fetching all neighbors not yet touched
     * and adding those that fulfill the predicate to the reached set
     * and to the yet-to-be-processed queue.
     *
     * Will do nothing when `hasEnded()` returns `true`.
     *
     * @return The tile that was checked, or `nullptr` if there was nothing to do.
     */
    tile::Tile* nextStep();

    /**
     * @return A path from [destination] back to [startingPoint], including both,
     *         or empty if [destination] has not been reached.
     */
    std::vector<tile::Tile*> getPathTo(tile::Tile* destination) const;
    std::vector<tile::Tile*> getPathTo(tile::Tile& destination) const;

    /** @return `true` if there are no more tiles to check. */
    bool hasEnded() const noexcept { return tilesToCheck_.empty(); }

    /** @return `true` if [tile] has been reached. */
    bool hasReachedTile(const tile::Tile* tile) const;
    bool hasReachedTile(const tile::Tile& tile) const;

    /** @return All tiles reached so far. */
    std::unordered_set<tile::Tile*> getReachedTiles() const;

    /** @return Number of tiles reached so far. */
    int size() const noexcept { return static_cast<int>(tilesReached_.size()); }

private:
    std::function<bool(tile::Tile*)> predicate_;

    /** Remaining tiles to check. */
    std::deque<tile::Tile*> tilesToCheck_;

    /** Each tile reached points to its parent tile, where we got to it from. */
    std::unordered_map<tile::Tile*, tile::Tile*> tilesReached_;
};

} // namespace unciv::logic::map
