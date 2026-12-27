#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/view/TileView.hpp"
#include "unciv/view/View.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace unciv::view {

class TileMapView;

/**
 * View of a [logic::map::pathingmap::PathingMap] over [TileView]s - held in a [RoadPathingCache].
 *
 * Mirrors `com.unciv.view.PathingMapView` 1:1.
 */
class PathingMapView : public View<logic::map::pathingmap::PathingMap> {
public:
    PathingMapView(logic::map::pathingmap::PathingMap& pathingMap,
                   TileMapView& tileMapView,
                   logic::civilization::Civilization* viewer);

    PathingMapView(std::shared_ptr<logic::map::pathingmap::PathingMap> pathingMap,
                   TileMapView& tileMapView,
                   logic::civilization::Civilization* viewer);

    PathingMapView(logic::map::pathingmap::PathingMap&& pathingMap,
                   TileMapView& tileMapView,
                   logic::civilization::Civilization* viewer);

    PathingMapView(const PathingMapView&) = default;
    PathingMapView& operator=(const PathingMapView&) = default;
    PathingMapView(PathingMapView&&) noexcept = default;
    PathingMapView& operator=(PathingMapView&&) noexcept = default;
    ~PathingMapView() override = default;

    std::optional<std::vector<TileView>> getShortestPath(
        const TileView& destination,
        std::int32_t maxTurns = logic::map::pathingmap::PathingMap::MAX_VALID_TURNS) const;

    /**
     * @return The first tile in reach (within [maxTurns]) that fulfills [predicate],
     *         or `std::nullopt` if there is none.
     */
    std::optional<TileView> bfsUntilMatchingTile(
        std::int32_t maxTurns,
        const std::function<bool(const TileView&)>& predicate) const;

private:
    logic::map::pathingmap::PathingMap& requirePathingMap() const;
    TileMapView& requireTileMapView() const;

    std::shared_ptr<logic::map::pathingmap::PathingMap> ownedPathingMap_;
    TileMapView* tileMapView_ = nullptr;
};

} // namespace unciv::view
