#pragma once

#include "unciv/view/PathingMapView.hpp"
#include "unciv/view/TileView.hpp"

#include <functional>
#include <unordered_map>

namespace unciv::view {

/**
 * Road pathing maps by the [TileView] they start from, for [TileView::getRoadPath] and
 * [TileView::getRoadPathToAny]. Meant to live no longer than one round of automation,
 * so that it cannot go stale.
 *
 * Mirrors `com.unciv.view.RoadPathingCache` 1:1.
 */
class RoadPathingCache {
public:
    RoadPathingCache() = default;
    RoadPathingCache(const RoadPathingCache&) = default;
    RoadPathingCache& operator=(const RoadPathingCache&) = default;
    RoadPathingCache(RoadPathingCache&&) noexcept = default;
    RoadPathingCache& operator=(RoadPathingCache&&) noexcept = default;
    ~RoadPathingCache() = default;

    PathingMapView getOrPut(const TileView& start,
                            const std::function<PathingMapView()>& create) const;

private:
    mutable std::unordered_map<TileView, PathingMapView> pathingMaps_;
};

} // namespace unciv::view
