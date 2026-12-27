#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

namespace unciv::logic::map::mapgenerator::mapregions {

/**
 * Represents a rectangular map partition used during map generation to balance
 * major civilization starting areas, assign region types and regional luxuries,
 * and distribute minor civilizations.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.mapregions.Region` 1:1.
 */
class Region {
public:
    TileMap& tileMap;
    gdx::Rectangle rect;
    int continentID = -1;

    gdx::OrderedSet<tile::Tile*> tiles;
    gdx::OrderedMap<std::string, int> terrainCounts;
    int totalFertility = 0;
    std::string type = "Hybrid"; // being an undefined or indeterminate type
    std::optional<std::string> luxury;
    std::optional<HexCoord> startPosition;
    std::vector<civilization::Civilization*> assignedMinorCivs;

    bool affectedByWorldWrap = false;

    Region(TileMap& tileMapRef, const gdx::Rectangle& rectVal, int continentIdVal = -1);
    Region(const Region&) = default;
    Region& operator=(const Region&) = delete;
    Region(Region&&) noexcept = default;
    Region& operator=(Region&&) = delete;
    ~Region() = default;

    /** Recalculates tiles and fertility. Mirrors `fun updateTiles(trim: Boolean = true)`. */
    void updateTiles(bool trim = true);

    /** Counts the terrains in the Region for type and start determination. */
    void countTerrains();

    /** Returns number of terrains with [name]. Mirrors `fun getTerrainAmount(name: String)`. */
    int getTerrainAmount(const std::string& name) const;

    /** Formats `"Region($type, ${tiles.size} tiles, ...)"`. Mirrors `override fun toString()`. */
    std::string toString() const;

    /**
     * Registers Region and Tile inspection callbacks on lower-layer hook registries
     * (`MapGenTileData`, `GameContext`, `Conditionals`) while preserving any hooks
     * already installed. Invoked automatically once on first `Region` construction.
     */
    static void registerRuntimeHooks();
};

std::ostream& operator<<(std::ostream& os, const Region& region);

} // namespace unciv::logic::map::mapgenerator::mapregions
