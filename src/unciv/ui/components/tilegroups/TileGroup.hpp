#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"

#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace unciv::view {
class CivView;
class TileMapView;
class TileView;
} // namespace unciv::view

namespace unciv::ui::components::tilegroups::layers {
class TileLayer;
class TileLayerTerrain;
class TileLayerFeatures;
class TileLayerBorders;
class TileLayerMisc;
class TileLayerResource;
class TileLayerImprovement;
class TileLayerYield;
class TileLayerOverlay;
class TileLayerUnitSprite;
class TileLayerUnitFlag;
class TileLayerCityButton;
} // namespace unciv::ui::components::tilegroups::layers

namespace unciv::ui::components::tilegroups {

/**
 * Container of the 11 visual layers associated with a single hex tile on the map.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.TileGroup : Group` 1:1.
 * Layer types (`layers::TileLayer*`) and view wrappers (`view::TileView`, `view::CivView`)
 * live in separate batches and are bridged through `TileGroup::RuntimeHooks`.
 */
class TileGroup : public gdx::Group {
public:
    /** Mirrors `TileGroupMap.groupSize` (50f) to avoid circular header includes. */
    static constexpr float kBaseGroupSize = 50.0f;

    /**
     * Runtime callbacks bridging `TileGroup` to `view::TileView`, `view::CivView`,
     * and the concrete `layers::TileLayer*` subclasses translated in other batches.
     */
    struct RuntimeHooks {
        // --- TileView / CivView queries ---
        std::function<logic::map::HexCoord(const view::TileView&)> tilePosition;
        std::function<const logic::map::TileMap*(const view::TileView&)> tileMap;
        std::function<std::vector<view::TileView*>(const view::TileView&)> tileNeighbors;
        std::function<bool(const view::TileView&)> tileIsForceVisible;
        std::function<const view::CivView*(const view::TileView&)> tileGetCivView;
        std::function<const view::TileMapView*(const view::TileView&)> tileGetTileMapView;
        std::function<const view::TileMapView*(const view::CivView&)> civGetTileMapView;
        std::function<view::TileView*(const view::CivView&, const view::TileView&)>
            civGameViewGetTile;
        std::function<bool(const view::CivView&, const view::TileView&)> civCanSeeTile;
        std::function<bool(const view::CivView&)> civIsSpectator;
        std::function<bool(const view::CivView&, const view::TileView&)> civHasExplored;

        // --- Layer factories ---
        std::function<std::shared_ptr<layers::TileLayerTerrain>(TileGroup&, float)>
            createLayerTerrain;
        std::function<std::shared_ptr<layers::TileLayerFeatures>(TileGroup&, float)>
            createLayerFeatures;
        std::function<std::shared_ptr<layers::TileLayerBorders>(TileGroup&, float)>
            createLayerBorders;
        std::function<std::shared_ptr<layers::TileLayerMisc>(TileGroup&, float)>
            createLayerMisc;
        std::function<std::shared_ptr<layers::TileLayerResource>(TileGroup&, float)>
            createLayerResource;
        std::function<std::shared_ptr<layers::TileLayerImprovement>(TileGroup&, float)>
            createLayerImprovement;
        std::function<std::shared_ptr<layers::TileLayerYield>(TileGroup&, float)>
            createLayerYield;
        std::function<std::shared_ptr<layers::TileLayerOverlay>(TileGroup&, float)>
            createLayerOverlay;
        std::function<std::shared_ptr<layers::TileLayerUnitSprite>(TileGroup&, float)>
            createLayerUnitArt;
        std::function<std::shared_ptr<layers::TileLayerUnitFlag>(TileGroup&, float)>
            createLayerUnitFlag;
        std::function<std::shared_ptr<layers::TileLayerCityButton>(TileGroup&, float)>
            createLayerCityButton;

        // --- Common TileLayer operations (upcasted or dispatched by type) ---
        std::function<void(layers::TileLayer&, bool)> layerSetVisible;
        std::function<void(layers::TileLayer&)> layerInvalidate;
        std::function<void(layers::TileLayer&, view::CivView*)> layerUpdate;

        // Upcast helpers converting concrete layers to `TileLayer*` when concrete headers
        // are not visible to this translation unit.
        std::function<layers::TileLayer*(layers::TileLayerTerrain*)> asBaseTerrain;
        std::function<layers::TileLayer*(layers::TileLayerFeatures*)> asBaseFeatures;
        std::function<layers::TileLayer*(layers::TileLayerBorders*)> asBaseBorders;
        std::function<layers::TileLayer*(layers::TileLayerMisc*)> asBaseMisc;
        std::function<layers::TileLayer*(layers::TileLayerResource*)> asBaseResource;
        std::function<layers::TileLayer*(layers::TileLayerImprovement*)> asBaseImprovement;
        std::function<layers::TileLayer*(layers::TileLayerYield*)> asBaseYield;
        std::function<layers::TileLayer*(layers::TileLayerOverlay*)> asBaseOverlay;
        std::function<layers::TileLayer*(layers::TileLayerUnitSprite*)> asBaseUnitArt;
        std::function<layers::TileLayer*(layers::TileLayerUnitFlag*)> asBaseUnitFlag;
        std::function<layers::TileLayer*(layers::TileLayerCityButton*)> asBaseCityButton;

        // --- Layer-specific operations called by TileGroup, WorldTileGroup, CityTileGroup ---
        std::function<void(layers::TileLayerTerrain&, view::CivView*)> layerTerrainUpdate;
        std::function<void(layers::TileLayerTerrain&)> layerTerrainReset;
        std::function<void(layers::TileLayerTerrain&, float)> layerTerrainDim;

        std::function<void(layers::TileLayerFeatures&)> layerFeaturesDim;

        std::function<void(layers::TileLayerBorders&)> layerBordersReset;

        std::function<void(layers::TileLayerMisc&)> layerMiscReset;
        std::function<void(layers::TileLayerMisc&)> layerMiscRemoveHexOutline;
        std::function<void(layers::TileLayerMisc&)> layerMiscHideTerrainOverlay;
        std::function<void(layers::TileLayerMisc&)> layerMiscRemoveWorkedIcon;
        std::function<void(layers::TileLayerMisc&, std::shared_ptr<gdx::Actor>)>
            layerMiscAddWorkedIcon;

        std::function<void(layers::TileLayerResource&)> layerResourceReset;

        std::function<void(layers::TileLayerImprovement&)> layerImprovementReset;
        std::function<void(layers::TileLayerImprovement&, bool)> layerImprovementDim;

        std::function<void(layers::TileLayerYield&)> layerYieldReset;
        std::function<void(layers::TileLayerYield&, bool)> layerYieldSetVisible;
        std::function<void(layers::TileLayerYield&, bool)> layerYieldDim;

        std::function<void(layers::TileLayerOverlay&)> layerOverlayReset;
        std::function<void(layers::TileLayerOverlay&)> layerOverlayHideHighlight;
        std::function<void(layers::TileLayerOverlay&)> layerOverlayHideCrosshair;
        std::function<void(layers::TileLayerOverlay&)> layerOverlayHideGoodCityLocationIndicator;
        std::function<void(layers::TileLayerOverlay&, view::CivView*)> layerOverlaySetUnexplored;

        std::function<void(layers::TileLayerUnitSprite&)> layerUnitArtReset;
        std::function<void(layers::TileLayerUnitSprite&)> layerUnitArtDim;
        std::function<void(layers::TileLayerUnitSprite&, bool)> layerUnitArtSetVisible;

        std::function<void(layers::TileLayerUnitFlag&)> layerUnitFlagReset;
        std::function<void(layers::TileLayerUnitFlag&, bool)> layerUnitFlagSetVisible;

        std::function<void(layers::TileLayerCityButton&, bool)> layerCityButtonSetVisible;
    };

    std::shared_ptr<TileSetStrings> tileSetStrings;

    // Cached geometry metrics matching upstream TileGroup exactly.
    const float hexagonImageWidth;
    const float hexagonImageOriginX;
    const float hexagonImageOriginY;
    const std::pair<float, float> hexagonImagePosition;

    bool isForMapEditorIcon = false;

    // The 11 tile layers (owned via shared_ptr so incomplete layer types work cleanly).
    std::shared_ptr<layers::TileLayerTerrain> layerTerrain;
    std::shared_ptr<layers::TileLayerFeatures> layerFeatures;
    std::shared_ptr<layers::TileLayerBorders> layerBorders;
    std::shared_ptr<layers::TileLayerMisc> layerMisc;
    std::shared_ptr<layers::TileLayerResource> layerResource;
    std::shared_ptr<layers::TileLayerImprovement> layerImprovement;
    std::shared_ptr<layers::TileLayerYield> layerYield;
    std::shared_ptr<layers::TileLayerOverlay> layerOverlay;
    std::shared_ptr<layers::TileLayerUnitSprite> layerUnitArt;
    std::shared_ptr<layers::TileLayerUnitFlag> layerUnitFlag;
    std::shared_ptr<layers::TileLayerCityButton> layerCityButton;

    TileGroup(view::TileView* tileView,
              std::shared_ptr<TileSetStrings> tileSetStrings,
              float groupSize = kBaseGroupSize + 4.0f);

    TileGroup(view::TileView* tileView,
              TileSetStrings& tileSetStrings,
              float groupSize = kBaseGroupSize + 4.0f);

    /** Direct engine-Tile overloads for map previews/tests before view wrappers exist. */
    TileGroup(logic::map::tile::Tile& tile,
              std::shared_ptr<TileSetStrings> tileSetStrings,
              float groupSize = kBaseGroupSize + 4.0f);

    TileGroup(logic::map::tile::Tile& tile,
              TileSetStrings& tileSetStrings,
              float groupSize = kBaseGroupSize + 4.0f);

    ~TileGroup() override = default;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    view::TileView* tileView() const noexcept { return tileView_; }
    view::TileView* getTileView() const noexcept { return tileView_; }
    logic::map::tile::Tile* getDirectTile() const noexcept { return directTile_; }
    const std::vector<view::TileView*>& neighbors() const noexcept { return neighbors_; }
    const std::vector<view::TileView*>& getNeighbors() const noexcept { return neighbors_; }

    /** Resolves hex coordinates of the underlying tile (via TileView hook or direct Tile). */
    logic::map::HexCoord getTilePosition() const;

    /** Resolves the owning `TileMap` of the underlying tile, or `nullptr`. */
    const logic::map::TileMap* getTileMap() const;

    /** Mirrors `fun isViewable(viewingCiv: CivView)`. */
    bool isViewable(const view::CivView& viewingCiv) const;

    /** Updates all layers for [viewingCiv] (or civ-agnostic view if `nullptr`). */
    virtual void update(view::CivView* viewingCiv = nullptr);

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
    void act(float delta) override;

protected:
    static RuntimeHooks currentHooks();

    /** Helpers shared with subclasses (`WorldTileGroup`, `CityTileGroup`). */
    void removeWorkedIcon();
    void addWorkedIcon(std::shared_ptr<gdx::Actor> icon);

    view::TileView* tileView_ = nullptr;
    logic::map::tile::Tile* directTile_ = nullptr;
    std::vector<view::TileView*> neighbors_;

private:
    void initCommon(float groupSize);
    void collectAllLayerBases();
    void reset();
    void setAllLayersVisible(bool isVisible);

    // Non-owning pointers to the 11 layers in canonical update order.
    std::vector<layers::TileLayer*> allLayers_;
};

} // namespace unciv::ui::components::tilegroups
