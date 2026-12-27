#pragma once

#include "gdx/Math.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapParameters.hpp"

#include <functional>
#include <optional>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization {

/**
 * Tracks the explored bounding region for a [Civilization] in hex (longitude, latitude)
 * coordinates and projects it to stage / minimap coordinates, supporting rectangular,
 * hexagonal, and horizontally world-wrapped maps.
 *
 * Mirrors `com.unciv.logic.civilization.ExploredRegion : IsPartOfGameInfoSerialization` 1:1.
 */
class ExploredRegion {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Vertical hex size constant mirroring `TileGroupMap.groupSize` (`50f`). */
    static constexpr float TILE_GROUP_SIZE = 50.0f;

    /**
     * Optional runtime callbacks decoupling `rebuildFor` from complete `Civilization`
     * (falls back directly to `Tile::isExplored(civ)` when unset).
     */
    struct RuntimeHooks {
        /** Mirrors `civ.hasExplored(tile)`. */
        std::function<bool(const Civilization& civ, const map::tile::Tile& tile)> civHasExplored;
    };

    ExploredRegion() = default;
    ExploredRegion(const ExploredRegion&) = default;
    ExploredRegion& operator=(const ExploredRegion&) = default;
    ExploredRegion(ExploredRegion&&) noexcept = default;
    ExploredRegion& operator=(ExploredRegion&&) noexcept = default;
    ~ExploredRegion() = default;

    // --- Getters mirroring ExploredRegion.kt ---

    bool shouldRecalculateCoords() const noexcept { return shouldRecalculateCoords_; }
    bool shouldUpdateMinimap() const noexcept { return shouldUpdateMinimap_; }
    const gdx::Rectangle& getRectangle() const noexcept { return exploredRectangle_; }
    gdx::Rectangle& getRectangle() noexcept { return exploredRectangle_; }
    bool shouldRestrictX() const noexcept { return shouldRestrictX_; }
    float getLeftX() const noexcept { return topLeftStage_.x; }
    float getRightX() const noexcept { return bottomRightStage_.x; }
    float getTopY() const noexcept { return topLeftStage_.y; }
    float getBottomY() const noexcept { return bottomRightStage_.y; }

    const gdx::Vector2& getTopLeft() const noexcept { return topLeft_; }
    const gdx::Vector2& getBottomRight() const noexcept { return bottomRight_; }

    /** Clones only the serializable bounding coordinates (`topLeft`, `bottomRight`). */
    ExploredRegion clone() const;

    /** Configures map geometry flags (`worldWrap`, `evenMapWidth`, `rectangularMap`, `mapRadius`). */
    void setMapParameters(const map::MapParameters& mapParameters);

    /** Returns `true` when no tile has been included yet (`topLeft == Zero && bottomRight == Zero`). */
    bool isEmpty() const noexcept {
        return topLeft_ == gdx::Vector2::Zero && bottomRight_ == gdx::Vector2::Zero;
    }

    /** Checks if [tilePosition] is beyond the explored region and expands the region to include it. */
    void expandToInclude(const map::HexCoord& tilePosition,
                         const std::optional<map::HexCoord>& explorerPosition = std::nullopt);

    /** Projects the hex (longitude, latitude) bounds into stage and minimap viewport coordinates. */
    void calculateStageCoords(float mapMaxX, float mapMaxY);

    /** Returns `true` iff [position] falls within the current explored bounding box (respecting wrap). */
    bool isPositionInRegion(const map::HexCoord& position) const noexcept;

    /** Horizontal span of the explored region in hex longitude columns (+1 inclusive). */
    int getWidth() const noexcept;

    /** Vertical span of the explored region in hex latitude rows (+1 inclusive). */
    int getHeight() const noexcept;

    /** Computes the minimap horizontal left offset for the given [tileSize]. */
    float getMinimapLeft(float tileSize) const noexcept;

    /**
     * Helper to determine `MiniMap` staleness, together with [shouldUpdateMinimap].
     * Call this when the MiniMap has finished updating.
     */
    void markMinimapUpdated() noexcept { shouldUpdateMinimap_ = false; }

    /** Resets and rebuilds for every tile [civ] has explored in [tileMap]. */
    void rebuildFor(const map::TileMap& tileMap, const Civilization& civ);

    /** Resets and rebuilds with [mapParameters] for all [exploredPositions]. */
    void rebuildFrom(const map::MapParameters& mapParameters,
                     const std::vector<map::HexCoord>& exploredPositions);

    /** Iterator-range overload for rebuilding from any sequence of `HexCoord`. */
    template <typename InputIt>
    void rebuildFrom(const map::MapParameters& mapParameters, InputIt first, InputIt last) {
        setMapParameters(mapParameters);
        topLeft_.set(0.0f, 0.0f);
        bottomRight_.set(0.0f, 0.0f); // back to the "empty" sentinel
        for (auto it = first; it != last; ++it) {
            expandToInclude(*it, std::nullopt);
        }
        shouldRecalculateCoords_ = true;
        shouldUpdateMinimap_ = true;
    }

    bool operator==(const ExploredRegion& other) const noexcept {
        return topLeft_ == other.topLeft_ && bottomRight_ == other.bottomRight_;
    }
    bool operator!=(const ExploredRegion& other) const noexcept { return !(*this == other); }

    nlohmann::json toJson() const;
    static ExploredRegion fromJson(const nlohmann::json& j);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    // Transient fields
    bool worldWrap_ = false;
    bool evenMapWidth_ = false;
    bool rectangularMap_ = false;
    float mapRadius_ = 0.0f;
    float tileRadius_ = TILE_GROUP_SIZE * 0.8f;
    bool shouldRecalculateCoords_ = true;
    bool shouldUpdateMinimap_ = true;

    // Rectangle for positioning the camera viewport on the minimap
    gdx::Rectangle exploredRectangle_{};

    bool shouldRestrictX_ = false;

    // Top-left point of the explored region in stage (x;y) starting from the top-left corner
    gdx::Vector2 topLeftStage_{};

    // Bottom-right point of the explored region in stage (x;y) starting from the top-left corner
    gdx::Vector2 bottomRightStage_{};

    // Serialized fields
    // Top-left point of the explored region in hex (long;lat) from the center of the map
    gdx::Vector2 topLeft_{};

    // Bottom-right point of the explored region in hex (long;lat) from the center of the map
    gdx::Vector2 bottomRight_{};
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const ExploredRegion& region);
void from_json(const nlohmann::json& j, ExploredRegion& region);

} // namespace unciv::logic::civilization
