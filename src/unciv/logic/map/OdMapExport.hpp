#pragma once

#include "gdx/FilesAndNet.hpp"
#include "unciv/ForwardDecls.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace unciv::logic::map {

/**
 * Writes a `TileMap` out as an Open Doctrines `.odmap` archive.
 *
 * The archive is a standard PKZIP container holding:
 * - `provinces.png`: one province per land hex, its 24-bit id in RGB (`(r << 16) | (g << 8) | b`),
 *   water hexes at id 0.
 * - `land_sea.png`: greyscale mask, land = 200, sea = 40.
 * - `provinces.json`, `countries.json`, `metadata.json`: province table (with additive `terrain`
 *   token for lossless Unciv round-trips), one country per continent, and map metadata.
 *
 * Mirrors `com.unciv.logic.map.OdMapExport` 1:1.
 */
class OdMapExport {
public:
    /** Raster pixels per hex. Enough that coastlines are not staircases. */
    static constexpr int defaultCellSize = 16;

    OdMapExport() = delete;

    /**
     * Exports [map] to [file] as an Open Doctrines `.odmap` archive.
     *
     * @throws std::invalid_argument if [map] has no tiles.
     * @throws std::runtime_error (mirroring `UncivShowableException`) if the map's declared
     *         dimensions do not match its tiles or if the map is all water.
     */
    static void write(TileMap& map,
                      const gdx::FileHandle& file,
                      const std::string& name = "Unciv map",
                      int cellSize = defaultCellSize);

    /**
     * Builds the complete `.odmap` ZIP archive in memory and returns its raw bytes.
     */
    static std::vector<std::uint8_t> writeToBytes(TileMap& map,
                                                  const std::string& name = "Unciv map",
                                                  int cellSize = defaultCellSize);

private:
    /** Grid cell as one 64-bit key, avoiding nested maps and per-lookup allocations. */
    static std::int64_t cellKey(int column, int row) noexcept;

    /** AAA, AAB, ... placeholder ISO code for continent countries. */
    static std::string isoFor(int country);

    /** Golden-angle HSV hue spread yielding distinct `#RRGGBB` colors per continent. */
    static std::string countryColour(int country);

    /** Escapes backslashes and quotes for JSON string literals. */
    static std::string quote(const std::string& s);
};

} // namespace unciv::logic::map
