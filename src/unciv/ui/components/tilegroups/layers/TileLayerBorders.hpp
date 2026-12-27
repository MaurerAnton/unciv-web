#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayer.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::ui::components::tilegroups::layers {

/**
 * Tile layer rendering civilization territory borders along edges shared with
 * differently owned or unowned neighboring tiles.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayerBorders` 1:1.
 */
class TileLayerBorders : public TileLayer {
public:
    /** Mirrors `TileLayerBorders.BorderSegment`. */
    struct BorderSegment {
        std::vector<std::shared_ptr<gdx::Image>> images;
        bool isLeftConcave = false;
        bool isRightConcave = false;

        BorderSegment() = default;
        BorderSegment(std::vector<std::shared_ptr<gdx::Image>> segmentImages,
                      bool leftConcave = false,
                      bool rightConcave = false)
            : images(std::move(segmentImages)),
              isLeftConcave(leftConcave),
              isRightConcave(rightConcave) {}

        bool operator==(const BorderSegment& other) const = default;
        bool operator!=(const BorderSegment& other) const = default;
    };

    TileLayerBorders(TileGroup& tileGroupRef, float layerSize);
    ~TileLayerBorders() override = default;

    void reset();

protected:
    std::optional<std::int64_t> getUpdateKey(const view::CivView* viewingCiv) const override;
    void doUpdate(const view::CivView* viewingCiv) override;

private:
    void updateBorders();

    view::ForeignCivView* previousTileOwner_ = nullptr;
    std::unordered_map<view::TileView*, BorderSegment,
                       detail::TileViewPtrHash, detail::TileViewPtrEqual>
        borderSegments_;
};

} // namespace unciv::ui::components::tilegroups::layers
