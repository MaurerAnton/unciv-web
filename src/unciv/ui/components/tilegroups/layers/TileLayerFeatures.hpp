#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayer.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>

namespace unciv::ui::components::tilegroups::layers {

/**
 * Tile layer rendering road and railroad connectors between a tile and its neighbors.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayerFeatures` 1:1.
 */
class TileLayerFeatures : public TileLayer {
public:
    TileLayerFeatures(TileGroup& tileGroupRef, float layerSize);
    ~TileLayerFeatures() override = default;

    void dim();

protected:
    std::optional<std::int64_t> getUpdateKey(const view::CivView* viewingCiv) const override;
    void doUpdate(const view::CivView* viewingCiv) override;

private:
    struct RoadImage {
        logic::map::tile::RoadStatus roadStatus = logic::map::tile::RoadStatus::None;
        std::shared_ptr<gdx::Image> image;
    };

    void updateRoadImages(const view::CivView* viewingCiv);

    std::unordered_map<view::TileView*, RoadImage,
                       detail::TileViewPtrHash, detail::TileViewPtrEqual>
        roadImages_;
};

} // namespace unciv::ui::components::tilegroups::layers
