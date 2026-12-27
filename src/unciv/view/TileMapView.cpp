#include "unciv/view/TileMapView.hpp"

#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/view/TileView.hpp"

#include <cstddef>
#include <stdexcept>

namespace unciv::view {

TileMapView::TileMapView(logic::map::TileMap& tileMap,
                         logic::civilization::Civilization* viewer,
                         bool spectatorModeVal,
                         GameView* gameViewPtr)
    : View<logic::map::TileMap>(tileMap, viewer, spectatorModeVal),
      tileMap_(&tileMap),
      gameView_(gameViewPtr) {}

TileMapView::TileMapView(const TileMapView& other)
    : View<logic::map::TileMap>(other),
      tileMap_(other.tileMap_),
      gameView_(other.gameView_) {
    // Do not copy cached TileViews because each cached TileView holds a pointer to its owning TileMapView.
}

TileMapView& TileMapView::operator=(const TileMapView& other) {
    if (this != &other) {
        View<logic::map::TileMap>::operator=(other);
        tileMap_ = other.tileMap_;
        gameView_ = other.gameView_;
        tileViews_.clear();
    }
    return *this;
}

TileMapView::TileMapView(TileMapView&& other) noexcept
    : View<logic::map::TileMap>(std::move(other)),
      tileMap_(other.tileMap_),
      gameView_(other.gameView_) {
    // Reset cached TileViews so no cached TileView retains a dangling pointer to `other`.
    other.tileViews_.clear();
}

TileMapView& TileMapView::operator=(TileMapView&& other) noexcept {
    if (this != &other) {
        View<logic::map::TileMap>::operator=(std::move(other));
        tileMap_ = other.tileMap_;
        gameView_ = other.gameView_;
        tileViews_.clear();
        other.tileViews_.clear();
    }
    return *this;
}

TileMapView::~TileMapView() = default;

TileView& TileMapView::getTile(logic::map::tile::Tile& tile) const {
    if (tileViews_.size() < tileMap_->tileList.size()) {
        tileViews_.resize(tileMap_->tileList.size());
    }
    const int idx = tile.zeroBasedIndex;
    if (idx < 0) {
        throw std::out_of_range("TileMapView::getTile: negative tile zeroBasedIndex");
    }
    const auto uidx = static_cast<std::size_t>(idx);
    if (uidx >= tileViews_.size()) {
        tileViews_.resize(uidx + 1U);
    }
    if (!tileViews_[uidx]) {
        tileViews_[uidx] = std::make_unique<TileView>(
            tile, const_cast<TileMapView&>(*this), viewerPtr(), spectatorMode);
    }
    return *tileViews_[uidx];
}

TileView* TileMapView::toViewIfExplored(logic::map::tile::Tile& tile) const {
    auto* viewer = viewerPtr();
    if (viewer != nullptr && !tile.isExplored(*viewer)) {
        return nullptr;
    }
    return &getTile(tile);
}

TileView* TileMapView::getTile(const logic::map::HexCoord& position) const {
    return toViewIfExplored(tileMap_->get(position));
}

logic::map::HexCoord TileMapView::getUnwrappedPosition(const logic::map::HexCoord& position) const {
    return tileMap_->getUnwrappedPosition(position);
}

TileView* TileMapView::getLeftSharedNeighbor(const TileView& tile, const TileView& neighbor) const {
    const int clockPos = tileMap_->getNeighborTileClockPosition(unwrapView(tile), unwrapView(neighbor));
    auto* n = tileMap_->getClockPositionNeighborTile(unwrapView(tile), (clockPos - 2) % 12);
    if (n == nullptr) {
        return nullptr;
    }
    return toViewIfExplored(*n);
}

TileView* TileMapView::getRightSharedNeighbor(const TileView& tile, const TileView& neighbor) const {
    const int clockPos = tileMap_->getNeighborTileClockPosition(unwrapView(tile), unwrapView(neighbor));
    auto* n = tileMap_->getClockPositionNeighborTile(unwrapView(tile), (clockPos + 2) % 12);
    if (n == nullptr) {
        return nullptr;
    }
    return toViewIfExplored(*n);
}

gdx::Vector2 TileMapView::getNeighborTilePositionAsWorldCoords(const TileView& tile,
                                                               const TileView& neighbor) const {
    return tileMap_->getNeighborTilePositionAsWorldCoords(unwrapView(tile), unwrapView(neighbor));
}

gdx::Vector2 TileMapView::getRelativeWorldPosition(const TileView& from, const TileView& to) const {
    const auto& fromTile = unwrapView(from);
    gdx::Vector2 targetPos = unwrapView(to).position.toVector2();
    if (tileMap_->mapParameters.worldWrap) {
        targetPos = logic::map::HexMath::getUnwrappedNearestTo(
            logic::map::toHexCoord(targetPos), fromTile.position, tileMap_->maxLongitude());
    }
    const gdx::Vector2 targetWorld =
        logic::map::HexMath::hex2WorldCoords(logic::map::toHexCoord(targetPos));
    const gdx::Vector2 fromWorld = logic::map::HexMath::hex2WorldCoords(fromTile.position);
    return gdx::Vector2(targetWorld.x - fromWorld.x, targetWorld.y - fromWorld.y);
}

std::vector<std::string> TileMapView::getStartingLocationNationNames(const TileView& tile) const {
    auto* rawTile = &unwrapView(tile);
    std::vector<std::string> result;
    for (const auto& [nationName, tiles] : tileMap_->startingLocationsByNation) {
        if (tiles.find(rawTile) != tiles.end()) {
            result.push_back(nationName);
        }
    }
    return result;
}

} // namespace unciv::view
