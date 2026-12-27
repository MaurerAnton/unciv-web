#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayer.hpp"

#include <memory>
#include <string>

namespace unciv::ui::components::tilegroups::layers {

/**
 * Container pairing a tile-local sprite group with its cached image-location key.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.UnitSpriteSlot` 1:1.
 */
class UnitSpriteSlot {
public:
    /** Non-transform group positioned at `(tileX, tileY)` with size `(size, size)`. */
    std::shared_ptr<gdx::Group> spriteGroup;
    std::string currentImageLocation;

    UnitSpriteSlot();
    ~UnitSpriteSlot() = default;
};

/**
 * Tile layer managing pixel unit sprite art for civilian and military unit slots.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayerUnitSprite` 1:1.
 */
class TileLayerUnitSprite : public TileLayer {
public:
    TileLayerUnitSprite(TileGroup& tileGroupRef, float layerSize);
    ~TileLayerUnitSprite() override = default;

    std::shared_ptr<UnitSpriteSlot> getSpriteSlot(const view::ForeignMapUnitView& unitView) const;

    void dim();
    void reset();

protected:
    void doUpdate(const view::CivView* viewingCiv) override;
    void determineVisibility() override;

private:
    std::shared_ptr<UnitSpriteSlot> updateSlot(std::shared_ptr<UnitSpriteSlot> currentSlot,
                                               const view::ForeignMapUnitView* unitView,
                                               bool isShown);

    // Slots are only filled if units exist, and images for those units exist.
    std::shared_ptr<UnitSpriteSlot> civilianSlot_;
    std::shared_ptr<UnitSpriteSlot> militarySlot_;
};

} // namespace unciv::ui::components::tilegroups::layers
