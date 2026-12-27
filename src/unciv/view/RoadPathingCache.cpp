#include "unciv/view/RoadPathingCache.hpp"

namespace unciv::view {

PathingMapView RoadPathingCache::getOrPut(const TileView& start,
                                          const std::function<PathingMapView()>& create) const {
    const auto it = pathingMaps_.find(start);
    if (it != pathingMaps_.end()) {
        return it->second;
    }
    auto [insertedIt, inserted] = pathingMaps_.emplace(start, create());
    (void)inserted;
    return insertedIt->second;
}

} // namespace unciv::view
