#pragma once

#include "unciv/ui/components/tilegroups/TileGroup.hpp"

#include <functional>

namespace unciv::ui::components::tilegroups {

/**
 * Runtime hooks supplying `TileView` worked-tile queries to `WorldTileGroup`.
 */
struct WorldTileGroupHooks {
    /** Mirrors `tileView.owningCity()?.isOwnedByViewer() == true`. */
    std::function<bool(const view::TileView&)> tileOwningCityOwnedByViewer;

    /** Mirrors `tileView.isWorked()`. */
    std::function<bool(const view::TileView&)> tileIsWorked;

    /** Mirrors `tileView.isLocked()`. */
    std::function<bool(const view::TileView&)> tileIsLocked;

    /** Mirrors `tileView.providesYield()`. */
    std::function<bool(const view::TileView&)> tileProvidesYield;
};

/**
 * TileGroup specialization used on the world map, adding worked/locked tile overlay icons.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.WorldTileGroup : TileGroup` 1:1.
 */
class WorldTileGroup : public TileGroup {
public:
    WorldTileGroup(view::TileView* tileView, std::shared_ptr<TileSetStrings> tileSetStrings);
    WorldTileGroup(view::TileView* tileView, TileSetStrings& tileSetStrings);
    ~WorldTileGroup() override = default;

    static void setWorldHooks(WorldTileGroupHooks hooks);
    static WorldTileGroupHooks getWorldHooks();
    static void resetWorldHooks();

    void update(view::CivView* viewingCiv = nullptr) override;

private:
    void updateWorkedIcon(const view::CivView& viewingCiv);
};

} // namespace unciv::ui::components::tilegroups
