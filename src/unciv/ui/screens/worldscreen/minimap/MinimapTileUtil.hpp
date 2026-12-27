#pragma once

#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ui/screens/worldscreen/minimap/MinimapTile.hpp"

#include <vector>

namespace unciv::ui::screens::worldscreen::minimap {

/**
 * Utility placing `MinimapTile` images into a layer group and computing their bounding rectangle.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.minimap.MinimapTileUtil` 1:1.
 */
class MinimapTileUtil {
public:
    MinimapTileUtil() = delete;

    static gdx::Rectangle spreadOutMinimapTiles(gdx::Group& tileLayer,
                                                const std::vector<MinimapTile>& tiles,
                                                float tileSize);
};

} // namespace unciv::ui::screens::worldscreen::minimap
