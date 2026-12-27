#include "unciv/logic/map/BFS.hpp"

#include "unciv/logic/map/tile/Tile.hpp"

#include <iterator>
#include <mutex>
#include <type_traits>
#include <utility>

namespace unciv::logic::map {

namespace {

std::mutex& bfsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BFS::RuntimeHooks& bfsHooksSlot() {
    static BFS::RuntimeHooks hooks;
    return hooks;
}

BFS::RuntimeHooks currentBfsHooks() {
    std::lock_guard<std::mutex> lock(bfsHooksMutex());
    return bfsHooksSlot();
}

template <typename TileT>
std::vector<tile::Tile*> extractNeighbors(const TileT& tile) {
    const BFS::RuntimeHooks hooks = currentBfsHooks();
    if (hooks.getTileNeighbors) {
        return hooks.getTileNeighbors(tile);
    }
    if constexpr (requires { tile.getNeighbors(); }) {
        auto raw = tile.getNeighbors();
        std::vector<tile::Tile*> out;
        if constexpr (requires { raw.size(); }) {
            out.reserve(raw.size());
        }
        for (auto&& n : raw) {
            if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(n)>>) {
                if (n != nullptr) {
                    out.push_back(const_cast<tile::Tile*>(n));
                }
            } else {
                out.push_back(const_cast<tile::Tile*>(&n));
            }
        }
        return out;
    } else if constexpr (requires { std::begin(tile.neighbors); std::end(tile.neighbors); }) {
        std::vector<tile::Tile*> out;
        if constexpr (requires { tile.neighbors.size(); }) {
            out.reserve(tile.neighbors.size());
        }
        for (auto&& n : tile.neighbors) {
            if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(n)>>) {
                if (n != nullptr) {
                    out.push_back(const_cast<tile::Tile*>(n));
                }
            } else {
                out.push_back(const_cast<tile::Tile*>(&n));
            }
        }
        return out;
    } else if constexpr (requires { tile.neighbors(); }) {
        auto raw = tile.neighbors();
        std::vector<tile::Tile*> out;
        for (auto&& n : raw) {
            if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(n)>>) {
                if (n != nullptr) {
                    out.push_back(const_cast<tile::Tile*>(n));
                }
            } else {
                out.push_back(const_cast<tile::Tile*>(&n));
            }
        }
        return out;
    } else {
        return {};
    }
}

} // namespace

void BFS::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(bfsHooksMutex());
    bfsHooksSlot() = std::move(hooks);
}

BFS::RuntimeHooks BFS::getRuntimeHooks() {
    return currentBfsHooks();
}

void BFS::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(bfsHooksMutex());
    bfsHooksSlot() = RuntimeHooks{};
}

BFS::BFS(tile::Tile* start, std::function<bool(tile::Tile*)> predicate)
    : startingPoint(start), predicate_(std::move(predicate)) {
    if (startingPoint != nullptr) {
        tilesToCheck_.push_back(startingPoint);
        tilesReached_[startingPoint] = startingPoint;
    }
}

BFS::BFS(tile::Tile& start, std::function<bool(tile::Tile&)> predicate)
    : BFS(&start,
          predicate
              ? std::function<bool(tile::Tile*)>(
                    [pred = std::move(predicate)](tile::Tile* tile) -> bool {
                        return tile != nullptr && pred(*tile);
                    })
              : std::function<bool(tile::Tile*)>{}) {}

void BFS::stepToEnd() {
    while (!hasEnded()) {
        nextStep();
    }
}

BFS& BFS::stepUntilDestination(tile::Tile* destination) {
    while (tilesReached_.find(destination) == tilesReached_.end() && !hasEnded()) {
        nextStep();
    }
    return *this;
}

BFS& BFS::stepUntilDestination(tile::Tile& destination) {
    return stepUntilDestination(&destination);
}

tile::Tile* BFS::nextStep() {
    if (static_cast<int>(tilesReached_.size()) >= maxSize) {
        tilesToCheck_.clear();
        return nullptr;
    }
    if (tilesToCheck_.empty()) {
        return nullptr;
    }
    tile::Tile* current = tilesToCheck_.front();
    tilesToCheck_.pop_front();
    if (current == nullptr) {
        return nullptr;
    }

    for (tile::Tile* neighbor : extractNeighbors(*current)) {
        if (neighbor != nullptr &&
            tilesReached_.find(neighbor) == tilesReached_.end() &&
            (!predicate_ || predicate_(neighbor))) {
            tilesReached_[neighbor] = current;
            tilesToCheck_.push_back(neighbor);
        }
    }
    return current;
}

std::vector<tile::Tile*> BFS::getPathTo(tile::Tile* destination) const {
    std::vector<tile::Tile*> path;
    tile::Tile* currentNode = destination;
    while (currentNode != nullptr) {
        const auto it = tilesReached_.find(currentNode);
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

std::vector<tile::Tile*> BFS::getPathTo(tile::Tile& destination) const {
    return getPathTo(&destination);
}

bool BFS::hasReachedTile(const tile::Tile* tile) const {
    return tilesReached_.find(const_cast<tile::Tile*>(tile)) != tilesReached_.end();
}

bool BFS::hasReachedTile(const tile::Tile& tile) const {
    return hasReachedTile(&tile);
}

std::unordered_set<tile::Tile*> BFS::getReachedTiles() const {
    std::unordered_set<tile::Tile*> result;
    result.reserve(tilesReached_.size());
    for (const auto& [tile, parent] : tilesReached_) {
        (void)parent;
        result.insert(tile);
    }
    return result;
}

} // namespace unciv::logic::map
