#pragma once

#include "gdx/FilesAndNet.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/TileMap.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::logic::map {

/**
 * Reads an Open Doctrines `.odmap` archive into a `TileMap`.
 *
 * An `.odmap` is a ZIP archive containing:
 * - `provinces.png`: each pixel carries a 24-bit province id in RGB `(r << 16) | (g << 8) | b`.
 *   Id 0 is unpainted (open water).
 * - `provinces.json`: optional province table keyed by id. A province may carry an Unciv-compatible
 *   `terrain` token and/or `is_sea` flag; when no terrain token is present, climate is derived
 *   from latitude.
 *
 * Resamples the province raster onto a rectangular world-wrap hex grid sized `[columns] x [rows]`.
 *
 * Mirrors `com.unciv.logic.map.OdMapImport` 1:1.
 */
class OdMapImport {
public:
    /** Large enough that continents survive resampling, small enough to play. */
    static constexpr int defaultColumns = 80;
    static constexpr int defaultRows = 50;

    OdMapImport() = delete;

    /**
     * Reads and resamples an `.odmap` file into a `TileMap` initialized with [ruleset].
     *
     * @throws std::runtime_error (mirroring `UncivShowableException`) if `provinces.png` is
     *         missing, unreadable, or empty.
     */
    static TileMap read(const gdx::FileHandle& file,
                        const models::ruleset::Ruleset& ruleset,
                        int columns = defaultColumns,
                        int rows = defaultRows);

    /**
     * Reads and resamples an in-memory `.odmap` ZIP byte buffer into a `TileMap`.
     */
    static TileMap readFromBytes(const std::vector<std::uint8_t>& zipBytes,
                                 const models::ruleset::Ruleset& ruleset,
                                 int columns = defaultColumns,
                                 int rows = defaultRows);

private:
    struct Province {
        std::optional<std::string> terrain;
        bool isSea = false;
    };

    static TileMap build(const std::vector<int>& raster,
                         int rasterWidth,
                         int rasterHeight,
                         const std::unordered_map<int, Province>& provinces,
                         const models::ruleset::Ruleset& ruleset,
                         int columns,
                         int rows);

    static std::string climateFor(double latitude);
};

} // namespace unciv::logic::map
