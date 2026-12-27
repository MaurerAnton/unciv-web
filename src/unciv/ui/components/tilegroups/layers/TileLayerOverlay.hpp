#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayer.hpp"

#include <memory>

namespace unciv::ui::components::tilegroups::layers {

/**
 * Tile layer managing transient and exploration-state overlays: highlight circles,
 * attack crosshairs, good-city-location indicators, fog-of-war crosshatching,
 * and unexplored-tile shrouds.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayerOverlay` 1:1.
 */
class TileLayerOverlay : public TileLayer {
public:
    TileLayerOverlay(TileGroup& tileGroupRef, float layerSize);
    ~TileLayerOverlay() override = default;

    void showCrosshair(float alpha = 1.0f);
    void hideCrosshair();

    void showHighlight(const gdx::Color& color = gdx::Color::WHITE, float alpha = 0.3f);
    void hideHighlight();

    void showGoodCityLocationIndicator();
    void hideGoodCityLocationIndicator();

    void reset();

    void setUnexplored(const view::CivView& viewingCiv);

protected:
    void doUpdate(const view::CivView* viewingCiv) override;
    void determineVisibility() override;

private:
    std::shared_ptr<gdx::Image> getHighlight() const;
    std::shared_ptr<gdx::Image> getCrosshair() const;
    std::shared_ptr<gdx::Image> getGoodCityLocationIndicator() const;
    std::shared_ptr<gdx::Image> getFog() const;
    std::shared_ptr<gdx::Image> getUnexplored() const;

    void setFog(bool isViewable);

    std::shared_ptr<gdx::Image> highlight_; // for blue and red circles/emphasis on the tile
    std::shared_ptr<gdx::Image> crosshair_; // for when a unit is targeted
    std::shared_ptr<gdx::Image> goodCityLocationIndicator_;
    std::shared_ptr<gdx::Image> fog_;
    std::shared_ptr<gdx::Image> unexplored_;
};

} // namespace unciv::ui::components::tilegroups::layers
