#include "unciv/ui/screens/worldscreen/minimap/MinimapTileUtil.hpp"

#include <algorithm>
#include <limits>

namespace unciv::ui::screens::worldscreen::minimap {

gdx::Rectangle MinimapTileUtil::spreadOutMinimapTiles(gdx::Group& tileLayer,
                                                      const std::vector<MinimapTile>& tiles,
                                                      float tileSize) {
    float topX = -std::numeric_limits<float>::max();
    float topY = -std::numeric_limits<float>::max();
    float bottomX = std::numeric_limits<float>::max();
    float bottomY = std::numeric_limits<float>::max();

    for (const auto& tile : tiles) {
        const auto& image = tile.image;
        if (!image) {
            continue;
        }
        tileLayer.addActor(image);

        // Keeps track of the current top/bottom/left/rightmost tiles to size and position the
        // minimap correctly.
        topX = std::max(topX, image->getX() + tileSize);
        topY = std::max(topY, image->getY() + tileSize);
        bottomX = std::min(bottomX, image->getX());
        bottomY = std::min(bottomY, image->getY());
    }

    return gdx::Rectangle(bottomX, bottomY, topX - bottomX, topY - bottomY);
}

} // namespace unciv::ui::screens::worldscreen::minimap
