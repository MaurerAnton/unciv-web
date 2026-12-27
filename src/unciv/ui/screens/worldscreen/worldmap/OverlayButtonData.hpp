#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/SpyView.hpp"
#include "unciv/view/TileView.hpp"

#include <memory>
#include <optional>
#include <unordered_map>

namespace unciv::ui::screens::worldscreen::worldmap {

class WorldMapHolder;

/** Default diameter of floating map action overlay buttons. */
inline constexpr float buttonSize = 60.0f;

/** Diameter of secondary badge circles (turn count, unit icon, spy badge). */
inline constexpr float smallerCircleSizes = 25.0f;

/**
 * Interface for creating floating "action" buttons on world map tiles.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.worldmap.OverlayButtonData` 1:1.
 */
class OverlayButtonData {
public:
    virtual ~OverlayButtonData() = default;
    virtual std::shared_ptr<gdx::Actor> createButton(WorldMapHolder& worldMapHolder) = 0;
};

/**
 * Overlay button data for moving or paradropping one or more units to a target tile.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.worldmap.MoveHereOverlayButtonData` 1:1.
 */
class MoveHereOverlayButtonData : public OverlayButtonData {
public:
    std::unordered_map<view::MapUnitView, int> unitToTurnsToDestination;
    view::TileView tileView;

    MoveHereOverlayButtonData(
        std::unordered_map<view::MapUnitView, int> unitToTurnsToDestinationMap,
        view::TileView targetTileView);

    ~MoveHereOverlayButtonData() override = default;

    std::shared_ptr<gdx::Actor> createButton(WorldMapHolder& worldMapHolder) override;

private:
    std::shared_ptr<gdx::Group> getMoveHereButton(WorldMapHolder& worldMapHolder);
};

/**
 * Contains the data required to draw a "swap with" overlay button.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.worldmap.SwapWithOverlayButtonData` 1:1.
 */
class SwapWithOverlayButtonData : public OverlayButtonData {
public:
    view::MapUnitView unitView;
    view::TileView tileView;

    SwapWithOverlayButtonData(view::MapUnitView unit, view::TileView targetTileView);

    ~SwapWithOverlayButtonData() override = default;

    std::shared_ptr<gdx::Actor> createButton(WorldMapHolder& worldMapHolder) override;

    std::shared_ptr<gdx::Group> getSwapWithButton(WorldMapHolder& worldMapHolder);
};

/**
 * Contains the data required to draw a "connect road" overlay button.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.worldmap.ConnectRoadOverlayButtonData` 1:1.
 */
class ConnectRoadOverlayButtonData : public OverlayButtonData {
public:
    view::MapUnitView unitView;
    view::TileView tileView;

    ConnectRoadOverlayButtonData(view::MapUnitView unit, view::TileView targetTileView);

    ~ConnectRoadOverlayButtonData() override = default;

    std::shared_ptr<gdx::Actor> createButton(WorldMapHolder& worldMapHolder) override;

private:
    std::shared_ptr<gdx::Group> getConnectRoadButton(WorldMapHolder& worldMapHolder);
    static void connectRoadToTargetTile(WorldMapHolder& worldMapHolder,
                                        view::MapUnitView unit,
                                        const view::TileView& targetTileView);
};

/**
 * Contains the data required to draw a "move spy" (or cancel-move) overlay button.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.worldmap.MoveSpyOverlayButtonData` 1:1.
 */
class MoveSpyOverlayButtonData : public OverlayButtonData {
public:
    view::SpyView spyView;
    std::optional<view::ForeignCityView> cityView;

    MoveSpyOverlayButtonData(view::SpyView spy, std::optional<view::ForeignCityView> targetCityView);

    ~MoveSpyOverlayButtonData() override = default;

    std::shared_ptr<gdx::Actor> createButton(WorldMapHolder& worldMapHolder) override;

private:
    std::shared_ptr<gdx::Group> getMoveSpyButton(WorldMapHolder& worldMapHolder);
};

} // namespace unciv::ui::screens::worldscreen::worldmap
