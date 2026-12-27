#pragma once

#include "gdx/Math.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/view/View.hpp"

#include <memory>
#include <string>
#include <vector>

namespace unciv::view {

class GameView;
class TileView;

/**
 * Lazy cache of [TileView]s for a [logic::map::TileMap] from the perspective of [viewer].
 *
 * Mirrors `com.unciv.view.TileMapView` 1:1.
 */
class TileMapView : public View<logic::map::TileMap> {
public:
    TileMapView(logic::map::TileMap& tileMap,
                logic::civilization::Civilization* viewer,
                bool spectatorModeVal = false,
                GameView* gameViewPtr = nullptr);

    TileMapView(const TileMapView& other);
    TileMapView& operator=(const TileMapView& other);
    TileMapView(TileMapView&& other) noexcept;
    TileMapView& operator=(TileMapView&& other) noexcept;
    ~TileMapView() override;

    GameView* gameView() const noexcept { return gameView_; }

    /**
     * Returns the cached [TileView] for [tile].
     * Note that since this requires the original Tile, this can return tiles that are not
     * visible to the viewing civ (required by the map renderer and pathfinding).
     */
    TileView& getTile(logic::map::tile::Tile& tile) const;

    /** Returns the [TileView] at [position], or `nullptr` if it is not explored by [viewer]. */
    TileView* getTile(const logic::map::HexCoord& position) const;

    /** Position of [position] normalized to the map's non-wrapped bounds, for world-wrap rendering. */
    logic::map::HexCoord getUnwrappedPosition(const logic::map::HexCoord& position) const;

    TileView* getLeftSharedNeighbor(const TileView& tile, const TileView& neighbor) const;
    TileView* getRightSharedNeighbor(const TileView& tile, const TileView& neighbor) const;

    gdx::Vector2 getNeighborTilePositionAsWorldCoords(const TileView& tile,
                                                      const TileView& neighbor) const;

    /** World-coordinate offset of [to] relative to [from], accounting for map wraparound. */
    gdx::Vector2 getRelativeWorldPosition(const TileView& from, const TileView& to) const;

    /** Names of nations with a starting location on [tile] (map editor only). */
    std::vector<std::string> getStartingLocationNationNames(const TileView& tile) const;

private:
    TileView* toViewIfExplored(logic::map::tile::Tile& tile) const;

    logic::map::TileMap* tileMap_ = nullptr;
    GameView* gameView_ = nullptr;
    mutable std::vector<std::unique_ptr<TileView>> tileViews_;
};

} // namespace unciv::view
