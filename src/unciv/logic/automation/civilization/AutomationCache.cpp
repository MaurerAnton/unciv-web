#include "unciv/logic/automation/civilization/AutomationCache.hpp"

#include "unciv/logic/civilization/Civilization.hpp"

namespace unciv::logic::automation::civilization {

std::shared_ptr<map::pathingmap::PathingMap> AutomationCache::RoadPathingCache::getOrPut(
    const map::tile::Tile& start,
    const std::function<std::shared_ptr<map::pathingmap::PathingMap>()>& create) {
    auto it = pathingMaps_.find(&start);
    if (it != pathingMaps_.end()) {
        return it->second;
    }
    auto created = create ? create() : nullptr;
    pathingMaps_.emplace(&start, created);
    return created;
}

std::shared_ptr<map::pathingmap::PathingMap> AutomationCache::RoadPathingCache::getOrCreate(
    const logic::civilization::Civilization& civ,
    const map::tile::Tile& start) {
    return getOrPut(start, [&]() {
        return std::make_shared<map::pathingmap::PathingMap>(
            map::pathingmap::PathingMap::createRoadPathingMap(civ, start));
    });
}

bool AutomationCache::RoadPathingCache::contains(const map::tile::Tile& start) const {
    return pathingMaps_.find(&start) != pathingMaps_.end();
}

void AutomationCache::RoadPathingCache::clear() noexcept {
    pathingMaps_.clear();
}

const std::vector<logic::city::City*>& AutomationCache::getNeighboringOwnCities(
    const logic::city::City& city,
    int maxDistance) {
    auto it = neighboringOwnCities_.find(&city);
    if (it != neighboringOwnCities_.end()) {
        return it->second;
    }

    std::vector<logic::city::City*> ownNeighbors;
    for (logic::city::City* neighbor : city.getNeighboringCities(maxDistance)) {
        if (neighbor != nullptr && neighbor->civ == city.civ) {
            ownNeighbors.push_back(neighbor);
        }
    }
    auto [insertedIt, inserted] = neighboringOwnCities_.emplace(&city, std::move(ownNeighbors));
    (void)inserted;
    return insertedIt->second;
}

const std::vector<logic::city::City*>& AutomationCache::getNeighboringOwnCities(
    const logic::city::City* city,
    int maxDistance) {
    static const std::vector<logic::city::City*> kEmpty;
    if (city == nullptr) {
        return kEmpty;
    }
    return getNeighboringOwnCities(*city, maxDistance);
}

void AutomationCache::clear() noexcept {
    roadPathingCache.clear();
    viewRoadPathingCache.reset();
    neighboringOwnCities_.clear();
    distanceToClosestEnemyTiles.clear();
}

} // namespace unciv::logic::automation::civilization
