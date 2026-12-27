#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MapRegions.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/Region.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <vector>

namespace unciv::logic::map::mapgenerator::mapregions {

/**
 * Evaluates candidate tiles within a [Region] and selects its starting location,
 * prioritizing central river/coastal/fresh-water positions and applying close-start penalties.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.mapregions.RegionStartFinder` 1:1.
 */
class RegionStartFinder {
public:
    /** Attempts to find a good start close to the center of [region]. Calls setRegionStart with the position. */
    static void findStart(Region& region, TileDataMap& tileData);

private:
    static bool findGoodPosition(const gdx::OrderedSet<tile::Tile*>& centerTiles,
                                 Region& region,
                                 TileDataMap& tileData,
                                 gdx::OrderedSet<tile::Tile*>& fallbackTiles);

    static bool findEdgePosition(const std::vector<tile::Tile*>& outerDonut,
                                 Region& region,
                                 TileDataMap& tileData,
                                 gdx::OrderedSet<tile::Tile*>& fallbackTiles);

    static void findFallbackPosition(const gdx::OrderedSet<tile::Tile*>& fallbackTiles,
                                     TileDataMap& tileData,
                                     Region& region);

    /** @returns a scaled according to [proportion] Rectangle centered over [originalRect]. */
    static gdx::Rectangle getCentralRectangle(const gdx::Rectangle& originalRect, float proportion);

    /**
     * Evaluates a tile for starting position, setting `isGoodStart` and `startScore` in
     * `MapGenTileData`. Assumes that all tiles have corresponding `MapGenTileData`.
     */
    static void evaluateTileForStart(const tile::Tile& tile, TileDataMap& tileData);

    static void setRegionStart(Region& region, const HexCoord& position, TileDataMap& tileData);
};

} // namespace unciv::logic::map::mapgenerator::mapregions
