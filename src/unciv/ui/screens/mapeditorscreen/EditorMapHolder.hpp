#pragma once

#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/tilegroups/TileGroupMap.hpp"
#include "unciv/ui/components/widgets/ZoomableScrollPane.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/view/TileMapView.hpp"

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace unciv::ui::screens::mapeditorscreen {

class MapEditorScreen;

/**
 * Scrollable, zoomable hex-map viewport used both for the Map Editor and the Main Menu background.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.EditorMapHolder : ZoomableScrollPane(20f, 20f)` 1:1.
 */
class EditorMapHolder : public components::widgets::ZoomableScrollPane {
public:
    /** Non-null only when [parentScreen] is a [MapEditorScreen] (null for e.g. MainMenuScreen). */
    MapEditorScreen* editorScreen = nullptr;

    /** Reference to the backing [logic::map::TileMap] displayed by this map holder. */
    logic::map::TileMap& tileMap;

    /** Lookup map from each [Tile] pointer to its rendered [TileGroup]. */
    std::unordered_map<logic::map::tile::Tile*,
                       std::shared_ptr<components::tilegroups::TileGroup>>
        tileGroups;

    /**
     * @param parentScreen A `MapEditorScreen` or `MainMenuScreen` (or any `BaseScreen`).
     * @param tileMapRef   The map to render.
     * @param onTileClick  Callback invoked when a tile is tapped in editor mode.
     */
    EditorMapHolder(basescreen::BaseScreen& parentScreen,
                    logic::map::TileMap& tileMapRef,
                    std::function<void(logic::map::tile::Tile&)> onTileClick = {});

    ~EditorMapHolder() override = default;

    /** Adds a capture-phase listener invoked prior to normal listeners on `fire()`. */
    void addCaptureListener(std::shared_ptr<gdx::EventListener> listener);
    const std::vector<std::shared_ptr<gdx::EventListener>>& getCaptureListeners() const noexcept {
        return captureListeners_;
    }

    /** Overrides `Actor::fire` to dispatch capture-phase listeners before bubble/target listeners. */
    bool fire(gdx::Event& event) override;

    void updateTileGroups();
    void setTransients();

    /**
     * Smoothly scrolls the map to center on [vector], optionally blinking its highlight overlay.
     * Mirrors `EditorMapHolder.setCenterPosition`.
     */
    void setCenterPosition(const logic::map::HexCoord& vector, bool blink = false);

    /**
     * Temporarily saves and clears all capture and regular listeners so `MapEditorToolsDrawer`
     * handle dragging does not conflict with `ZoomableScrollPane` scrolling/zooming.
     */
    void killListeners();

    /** Restores listeners previously suspended by [killListeners]. */
    void resurrectListeners();

    /** Resolves the closest map tile to [stageCoords] in `tileGroupMap` local space. */
    logic::map::tile::Tile* getClosestTileTo(const gdx::Vector2& stageCoords);

    bool isPanning() const noexcept { return isPanning_; }

    const std::shared_ptr<components::tilegroups::TileGroupMap<components::tilegroups::TileGroup>>&
    getTileGroupMap() const noexcept {
        return tileGroupMap_;
    }

    const std::vector<std::shared_ptr<components::tilegroups::TileGroup>>&
    getAllTileGroups() const noexcept {
        return allTileGroups_;
    }

private:
    void setupZoomPanListeners();
    void addClickListener();
    void addTiles(gdx::Stage& stage);
    logic::map::tile::Tile* getTileOrNull(const gdx::Vector2& pos);
    std::shared_ptr<gdx::InputListener> getDragPaintListener();

    std::function<void(logic::map::tile::Tile&)> onTileClick_;
    std::shared_ptr<view::TileMapView> tileMapView_;
    std::shared_ptr<components::tilegroups::TileGroupMap<components::tilegroups::TileGroup>>
        tileGroupMap_;
    std::vector<std::shared_ptr<components::tilegroups::TileGroup>> allTileGroups_;

    std::shared_ptr<gdx::Action> blinkAction_;

    std::vector<std::shared_ptr<gdx::EventListener>> captureListeners_;
    std::vector<std::shared_ptr<gdx::EventListener>> savedCaptureListeners_;
    std::vector<std::shared_ptr<gdx::EventListener>> savedListeners_;

    bool isPanning_ = false;
};

} // namespace unciv::ui::screens::mapeditorscreen
