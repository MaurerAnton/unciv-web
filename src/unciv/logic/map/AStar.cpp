#include "unciv/logic/map/AStar.hpp"

#include "unciv/logic/map/tile/Tile.hpp"

#include <iterator>
#include <mutex>
#include <type_traits>
#include <utility>

namespace unciv::logic::map {

namespace {

std::mutex& astarHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

AStar::RuntimeHooks& astarHooksSlot() {
    static AStar::RuntimeHooks hooks;
    return hooks;
}

AStar::RuntimeHooks currentAStarHooks() {
    std::lock_guard<std::mutex> lock(astarHooksMutex());
    return astarHooksSlot();
}

template <typename TileT>
std::vector<tile::Tile*> extractNeighbors(const TileT& tile) {
    const AStar::RuntimeHooks hooks = currentAStarHooks();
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

void AStar::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(astarHooksMutex());
    astarHooksSlot() = std::move(hooks);
}

AStar::RuntimeHooks AStar::getRuntimeHooks() {
    return currentAStarHooks();
}

void AStar::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(astarHooksMutex());
    astarHooksSlot() = RuntimeHooks{};
}

AStar::AStar(tile::Tile* start,
             std::function<bool(tile::Tile*)> predicate,
             std::function<float(tile::Tile*, tile::Tile*)> cost,
             std::function<float(tile::Tile*, tile::Tile*)> heuristic)
    : startingPoint(start),
      predicate_(std::move(predicate)),
      cost_(std::move(cost)),
      heuristic_(std::move(heuristic)) {
    if (startingPoint != nullptr) {
        tilesToCheck_.push(TilePriority(startingPoint, 0.0f));
        tilesReached_[startingPoint] = startingPoint;
        cumulativeTileCost_[startingPoint] = 0.0f;
    }
}

AStar::AStar(tile::Tile& start,
             std::function<bool(tile::Tile&)> predicate,
             std::function<float(tile::Tile&, tile::Tile&)> cost,
             std::function<float(tile::Tile&, tile::Tile&)> heuristic)
    : AStar(&start,
            predicate
                ? std::function<bool(tile::Tile*)>(
                      [pred = std::move(predicate)](tile::Tile* tile) -> bool {
                          return tile != nullptr && pred(*tile);
                      })
                : std::function<bool(tile::Tile*)>{},
            cost
                ? std::function<float(tile::Tile*, tile::Tile*)>(
                      [c = std::move(cost)](tile::Tile* from, tile::Tile* to) -> float {
                          return (from != nullptr && to != nullptr) ? c(*from, *to) : 0.0f;
                      })
                : std::function<float(tile::Tile*, tile::Tile*)>{},
            heuristic
                ? std::function<float(tile::Tile*, tile::Tile*)>(
                      [h = std::move(heuristic)](tile::Tile* from, tile::Tile* to) -> float {
                          return (from != nullptr && to != nullptr) ? h(*from, *to) : 0.0f;
                      })
                : std::function<float(tile::Tile*, tile::Tile*)>{}) {}

float AStar::getCost(tile::Tile* from, tile::Tile* to) {
    const std::pair<tile::Tile*, tile::Tile*> key(from, to);
    const auto it = costCache_.find(key);
    if (it != costCache_.end()) {
        return it->second;
    }
    const float computed = cost_ ? cost_(from, to) : 0.0f;
    costCache_.emplace(key, computed);
    return computed;
}

void AStar::stepToEnd() {
    while (!hasEnded()) {
        nextStep();
    }
}

AStar& AStar::stepUntilDestination(tile::Tile* destination) {
    while (tilesReached_.find(destination) == tilesReached_.end() && !hasEnded()) {
        nextStep();
    }
    return *this;
}

AStar& AStar::stepUntilDestination(tile::Tile& destination) {
    return stepUntilDestination(&destination);
}

void AStar::nextStep() {
    if (static_cast<int>(tilesReached_.size()) >= maxSize) {
        tilesToCheck_ = {};
        return;
    }
    if (tilesToCheck_.empty()) {
        return;
    }
    tile::Tile* currentTile = tilesToCheck_.top().tile;
    tilesToCheck_.pop();
    if (currentTile == nullptr) {
        return;
    }

    const float currentCumulativeCost = cumulativeTileCost_.at(currentTile);
    for (tile::Tile* neighbor : extractNeighbors(*currentTile)) {
        if (neighbor == nullptr) {
            continue;
        }
        const float newCost = currentCumulativeCost + getCost(currentTile, neighbor);
        const auto existingCostIt = cumulativeTileCost_.find(neighbor);
        const bool isBetter = (existingCostIt == cumulativeTileCost_.end()) ||
                              (newCost < existingCostIt->second);
        if ((!predicate_ || predicate_(neighbor)) && isBetter) {
            cumulativeTileCost_[neighbor] = newCost;
            const float priority = newCost + (heuristic_ ? heuristic_(currentTile, neighbor) : 0.0f);
            tilesToCheck_.push(TilePriority(neighbor, priority));
            tilesReached_[neighbor] = currentTile;
        }
    }
}

std::vector<tile::Tile*> AStar::getPathTo(tile::Tile* destination) const {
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

std::vector<tile::Tile*> AStar::getPathTo(tile::Tile& destination) const {
    return getPathTo(&destination);
}

bool AStar::hasReachedTile(const tile::Tile* tile) const {
    return tilesReached_.find(const_cast<tile::Tile*>(tile)) != tilesReached_.end();
}

bool AStar::hasReachedTile(const tile::Tile& tile) const {
    return hasReachedTile(&tile);
}

std::unordered_set<tile::Tile*> AStar::getReachedTiles() const {
    std::unordered_set<tile::Tile*> result;
    result.reserve(tilesReached_.size());
    for (const auto& [tile, parent] : tilesReached_) {
        (void)parent;
        result.insert(tile);
    }
    return result;
}

} // namespace unciv::logic::map
