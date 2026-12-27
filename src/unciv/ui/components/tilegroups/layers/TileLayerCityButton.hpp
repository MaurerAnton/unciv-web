#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayer.hpp"

#include <memory>

namespace unciv::ui::components::tilegroups::layers {

/**
 * Manages the per-city [citybutton::CityButton] and its wrapper [gdx::Group] on a tile,
 * handling city founding/razing lifecycle, button movement, and zoom scaling.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayerCityButton` 1:1.
 */
class TileLayerCityButton : public TileLayer {
public:
    TileLayerCityButton(TileGroup& tileGroup, float size);
    ~TileLayerCityButton() override = default;

    void moveUp();
    void moveDown();

    /** Returns true when a CityButton is currently displayed on this tile. */
    bool hasButton() const noexcept { return cityButton_ != nullptr; }

    /** Enables or disables scene-graph transform on the city button wrapper (for scaling). */
    void setButtonTransform(bool isTransform);

    /** Scales the city button wrapper (use together with [setButtonTransform]). */
    void setButtonScale(float scale);

    std::shared_ptr<citybutton::CityButton> getCityButton() const noexcept { return cityButton_; }

protected:
    void doUpdate(const view::CivView* viewingCiv) override;
    void determineVisibility() override;

private:
    std::shared_ptr<citybutton::CityButton> cityButton_;

    // Per-city-tile wrapper Group so that CityButton::moveButtonDown/Up can call
    // parent->addAction(moveTo(...)) and have the action processed by actable CityButtonMapLayer.
    std::shared_ptr<gdx::Group> cityButtonWrapper_;
};

} // namespace unciv::ui::components::tilegroups::layers
