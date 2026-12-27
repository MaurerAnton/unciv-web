#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/MapArrowType.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayer.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::ui::components::tilegroups::layers {

/**
 * Tile layer managing tile yield icons via a lazily constructed [YieldGroup].
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayerYield` (in `TileLayerMisc.kt`) 1:1.
 */
class TileLayerYield : public TileLayer {
public:
    TileLayerYield(TileGroup& tileGroupRef, float layerSize);
    ~TileLayerYield() override = default;

    void setYieldVisible(bool visible);
    void dimYields(bool dim);
    void reset();

protected:
    void doUpdate(const view::CivView* viewingCiv) override;
    void determineVisibility() override;

private:
    std::shared_ptr<YieldGroup> getOrCreateYields();
    void updateYieldIcon(const view::CivView* viewingCiv, bool show);

    // Lazily created to avoid allocating YieldGroup for tiles that never display yields.
    std::shared_ptr<YieldGroup> yields_;
};

/**
 * Tile layer managing resource portrait icons and the gold-star "resource provided" indicator.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayerResource` (in `TileLayerMisc.kt`) 1:1.
 */
class TileLayerResource : public TileLayer {
public:
    TileLayerResource(TileGroup& tileGroupRef, float layerSize);
    ~TileLayerResource() override = default;

    void reset();
    void dimResource(bool dim);

protected:
    void doUpdate(const view::CivView* viewingCiv) override;
    void determineVisibility() override;

private:
    void updateResourceIcon(const view::CivView* viewingCiv, bool showResourceIcon);

    std::optional<std::string> resourceName_;
    int resourceAmount_ = -1;
    std::shared_ptr<gdx::Actor> resourceIcon_;
    std::shared_ptr<gdx::Actor> resourceProvidedIcon_;
};

/**
 * Tile layer managing improvement portrait icons (including pillaged state).
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayerImprovement` (in `TileLayerMisc.kt`) 1:1.
 */
class TileLayerImprovement : public TileLayer {
public:
    TileLayerImprovement(TileGroup& tileGroupRef, float layerSize);
    ~TileLayerImprovement() override = default;

    /** Public getter for BattleTable to display as City Combatant. */
    std::shared_ptr<gdx::Actor> getImprovementIcon() const noexcept { return improvementIcon_; }
    gdx::Actor* improvementIcon() const noexcept { return improvementIcon_.get(); }

    void dimImprovement(bool dim);
    void reset();

protected:
    void doUpdate(const view::CivView* viewingCiv) override;
    void determineVisibility() override;

private:
    void updateImprovementIcon(bool show);

    std::optional<std::string> improvementPlusPillagedID_;
    std::shared_ptr<gdx::Actor> improvementIcon_;
};

/**
 * Tile layer managing miscellaneous tile decorations: colored terrain overlays,
 * hex outlines, map movement/attack arrows, citizen worked icons, debug tile coordinates
 * and settler scores, and map-editor starting location nation portraits.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayerMisc` 1:1.
 */
class TileLayerMisc : public TileLayer {
public:
    /** Optional click handler attached to the workedIcon when it is added (used by CityScreen). */
    std::function<void()> onWorkedIconClick;

    /** Optional double-click handler attached to the workedIcon when it is added (used by CityScreen). */
    std::function<void()> onWorkedIconDoubleClick;

    TileLayerMisc(TileGroup& tileGroupRef, float layerSize);
    ~TileLayerMisc() override = default;

    void removeWorkedIcon();
    void addWorkedIcon(std::shared_ptr<gdx::Actor> icon);

    void addHexOutline(const gdx::Color& color);
    void removeHexOutline();

    /** Activates a colored semitransparent overlay. [color] is cloned, brightened by 0.3f and an alpha of 0.4f applied. */
    void overlayTerrain(const gdx::Color& color);

    /** Activates a colored semitransparent overlay. [color] is cloned and [alpha] applied. No brightening unlike the overload without explicit alpha. */
    void overlayTerrain(const gdx::Color& color, float alpha);

    void hideTerrainOverlay();

    /** Queues an arrow toward [targetTile] using a resolved [ResolvedMapArrow] descriptor. */
    void addArrow(view::TileView& targetTile, ResolvedMapArrow resolvedArrow);

    /** Queues an arrow toward [targetTile] resolved through `MapArrowType` or `RuntimeHooks::resolveMapArrow`. */
    void addArrow(view::TileView& targetTile, const MapArrowType& type);

    /** Convenience overloads mirroring Kotlin enum/data-class `MapArrowType` subtypes. */
    void addArrow(view::TileView& targetTile, UnitMovementMemoryType type);
    void addArrow(view::TileView& targetTile, MiscArrowTypes type);
    void addArrow(view::TileView& targetTile, const MapArrowVariant& type);

    void resetArrows();

    void dimPopulation(bool dim);

    void reset();

protected:
    void doUpdate(const view::CivView* viewingCiv) override;
    void determineVisibility() override;

private:
    /** Mirrors `private class MapArrow` in `TileLayerMisc.kt`. */
    struct MapArrow {
        view::TileView* targetTile = nullptr;
        ResolvedMapArrow resolvedArrow;
        const TileSetStrings* strings = nullptr;

        std::shared_ptr<gdx::Image> getArrowImage(const std::string& imageName) const;
        std::shared_ptr<gdx::Image> getImage() const;
    };

    void clearArrows();
    void updateArrows();
    void updateStartingLocationIcon(bool show);
    void overlayTerrainInner(const gdx::Color& color);

    // Lazily created - only allocated when an overlay color is applied to this tile.
    std::shared_ptr<gdx::Image> terrainOverlay_;

    /** List of all arrows to draw from this tile on the next update. */
    std::vector<MapArrow> arrowsToDraw_;
    std::unordered_map<view::TileView*, std::vector<std::shared_ptr<gdx::Actor>>,
                       detail::TileViewPtrHash, detail::TileViewPtrEqual>
        arrows_;

    std::shared_ptr<gdx::Actor> hexOutlineIcon_;
    std::shared_ptr<gdx::Actor> workedIcon_;
    std::vector<std::shared_ptr<gdx::Actor>> startingLocationIcons_;
};

} // namespace unciv::ui::components::tilegroups::layers
