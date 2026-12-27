#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/NeighborDirection.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayer.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::ui::components::tilegroups::layers {

/**
 * Edge transition image descriptor matching a tileset's `Edges/` directory entries.
 *
 * Mirrors `data class EdgeTileImage(val fileName: String, val originTileFilter: String,
 * val destinationTileFilter: String, val edgeType: NeighborDirection)` 1:1.
 */
struct EdgeTileImage {
    std::string fileName;
    std::string originTileFilter;
    std::string destinationTileFilter;
    logic::map::NeighborDirection edgeType = logic::map::NeighborDirection::Bottom;

    EdgeTileImage() = default;
    EdgeTileImage(std::string fileNameVal,
                  std::string originFilterVal,
                  std::string destinationFilterVal,
                  logic::map::NeighborDirection edgeTypeVal)
        : fileName(std::move(fileNameVal)),
          originTileFilter(std::move(originFilterVal)),
          destinationTileFilter(std::move(destinationFilterVal)),
          edgeType(edgeTypeVal) {}

    bool operator==(const EdgeTileImage& other) const = default;
    bool operator!=(const EdgeTileImage& other) const = default;
};

/**
 * Tile layer managing base terrain, natural wonders, terrain features, tileset edges,
 * pixel resources/improvements, river overlays, pillaged/fog coloring, and dimming.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayerTerrain` 1:1.
 */
class TileLayerTerrain : public TileLayer {
public:
    /** Mirrors `val tileBaseImages: ArrayList<Image> = ArrayList()`. */
    std::vector<std::shared_ptr<gdx::Image>> tileBaseImages;

    TileLayerTerrain(TileGroup& tileGroupRef, float layerSize);
    ~TileLayerTerrain() override = default;

    void dim(float brightness);
    void reset();

protected:
    std::optional<std::int64_t> getUpdateKey(const view::CivView* viewingCiv) const override;
    void doUpdate(const view::CivView* viewingCiv) override;

private:
    /**
     * Caches the filenames of edge images to render given our terrains and the neighbor's terrains.
     * Mirrors `TileLayerTerrain.NeighborEdgeData`.
     */
    struct NeighborEdgeData {
        view::TileView* neighbor = nullptr;
        std::optional<logic::map::NeighborDirection> direction;
        std::unordered_set<std::string> ourTerrains;
        std::unordered_set<std::string> neighborTerrains;
        std::vector<std::string> edgeFileNames;

        NeighborEdgeData() = default;
        NeighborEdgeData(view::TileView* neighborPtr,
                         std::optional<logic::map::NeighborDirection> dir)
            : neighbor(neighborPtr), direction(dir) {}
    };

    std::vector<std::string> getTerrainImageLocations(
        const std::vector<std::string>& terrainSequence) const;
    std::vector<std::string> getImprovementAndResourceImages(
        const std::vector<std::string>& resourceAndImprovementSequence) const;
    bool usePillagedImprovementImage(const view::TileView& tileView) const;
    std::vector<std::string> getTileBaseImageLocations(const view::CivView* viewingCiv);
    std::vector<std::string> getEdgeTileLocations();
    std::vector<std::string> getMatchingEdges(NeighborEdgeData& neighborEdgeData);
    void updateTileImage(const view::CivView* viewingCiv);
    void updateTileColor(const view::CivView* viewingCiv);
    void updateRivers(bool displayBottomRight, bool displayBottom, bool displayBottomLeft);
    std::shared_ptr<gdx::Image> updateRiver(std::shared_ptr<gdx::Image> currentImage,
                                            bool shouldDisplay,
                                            const std::string& imageName);
    std::vector<std::string> getNaturalWonderBackupImage(
        std::vector<std::string> baseHexagon) const;

    std::vector<std::string> tileImageIdentifiers_;
    /** Era and style of the owner the current images were picked for. */
    std::optional<std::string> tileImageOwnerKey_;
    std::shared_ptr<gdx::Image> bottomRightRiverImage_;
    std::shared_ptr<gdx::Image> bottomRiverImage_;
    std::shared_ptr<gdx::Image> bottomLeftRiverImage_;

    // Only explored neighbors can have edge images computed - unexplored neighbors' terrain is
    // unknown. As more neighbors become explored, entries are added here rather than fixed once.
    std::unordered_map<view::TileView*, NeighborEdgeData,
                       detail::TileViewPtrHash, detail::TileViewPtrEqual>
        neighborEdgeDataByNeighbor_;
};

} // namespace unciv::ui::components::tilegroups::layers
