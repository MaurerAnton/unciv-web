#include "unciv/view/PathingMapView.hpp"

#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/view/TileMapView.hpp"

#include <stdexcept>
#include <utility>

namespace unciv::view {

PathingMapView::PathingMapView(logic::map::pathingmap::PathingMap& pathingMap,
                               TileMapView& tileMapView,
                               logic::civilization::Civilization* viewer)
    : View<logic::map::pathingmap::PathingMap>(pathingMap, viewer, false),
      tileMapView_(&tileMapView) {}

PathingMapView::PathingMapView(std::shared_ptr<logic::map::pathingmap::PathingMap> pathingMap,
                               TileMapView& tileMapView,
                               logic::civilization::Civilization* viewer)
    : View<logic::map::pathingmap::PathingMap>(pathingMap.get(), viewer, false),
      ownedPathingMap_(std::move(pathingMap)),
      tileMapView_(&tileMapView) {}

PathingMapView::PathingMapView(logic::map::pathingmap::PathingMap&& pathingMap,
                               TileMapView& tileMapView,
                               logic::civilization::Civilization* viewer)
    : PathingMapView(
          std::make_shared<logic::map::pathingmap::PathingMap>(std::move(pathingMap)),
          tileMapView,
          viewer) {}

logic::map::pathingmap::PathingMap& PathingMapView::requirePathingMap() const {
    if (wrapped_ == nullptr) {
        throw std::logic_error("PathingMapView wraps a null PathingMap");
    }
    return *wrapped_;
}

TileMapView& PathingMapView::requireTileMapView() const {
    if (tileMapView_ == nullptr) {
        throw std::logic_error("PathingMapView::tileMapView is null");
    }
    return *tileMapView_;
}

std::optional<std::vector<TileView>> PathingMapView::getShortestPath(
    const TileView& destination,
    std::int32_t maxTurns) const {
    TileMapView& tileMapView = requireTileMapView();
    const auto rawPath = requirePathingMap().getShortestPath(
        View<logic::map::pathingmap::PathingMap>::unwrap(destination), maxTurns);
    if (!rawPath.has_value()) {
        return std::nullopt;
    }
    std::vector<TileView> result;
    result.reserve(rawPath->size());
    for (auto* tile : *rawPath) {
        if (tile != nullptr) {
            result.push_back(tileMapView.getTile(*tile));
        }
    }
    return result;
}

std::optional<TileView> PathingMapView::bfsUntilMatchingTile(
    std::int32_t maxTurns,
    const std::function<bool(const TileView&)>& predicate) const {
    TileMapView& tileMapView = requireTileMapView();
    auto* match = requirePathingMap().bfsUntilMatchingTile(
        maxTurns,
        [&tileMapView, &predicate](logic::map::tile::Tile& tile,
                                   logic::map::pathingmap::RouteNode) -> bool {
            return predicate && predicate(tileMapView.getTile(tile));
        });
    if (match == nullptr) {
        return std::nullopt;
    }
    return tileMapView.getTile(*match);
}

} // namespace unciv::view
