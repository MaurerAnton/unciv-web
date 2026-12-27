#pragma once

#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerationRandomness.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"

#include <functional>
#include <string>
#include <utility>

namespace unciv::logic::map::mapgenerator {

/**
 * Generates land and water distribution across a [TileMap] according to
 * `MapParameters::type`, `MapParameters::shape`, `MapParameters::worldWrap`,
 * and `MapParameters::waterThreshold`.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.MapLandmassGenerator` 1:1.
 */
class MapLandmassGenerator {
public:
    MapLandmassGenerator(TileMap& tileMap,
                         const models::ruleset::Ruleset& ruleset,
                         MapGenerationRandomness& randomness);

    /**
     * Finds the first terrain in [ruleset] matching [type] without `NoNaturalGeneration`.
     * Throws `std::runtime_error` if no matching terrain exists.
     *
     * Mirrors `MapLandmassGenerator.Companion.getInitializationTerrain`
     * (also used by `TileMap` constructors).
     */
    static std::string getInitializationTerrain(const models::ruleset::Ruleset& ruleset,
                                                models::ruleset::tile::TerrainType type);

    /**
     * Computes normalized radial distance in `[0.0, ~1.0+]` from the map center to [tile].
     *
     * Mirrors `MapGenerator.Companion.getTileRadius(tile, tileMap)`.
     */
    static double getTileRadius(const tile::Tile& tile, const TileMap& tileMap);

    /**
     * Registers `MapGenerationRandomness::RuntimeHooks` backed by `Tile` / `TileMap` / `HexMath`
     * if they are not already installed.
     */
    static void registerRuntimeHooks();

    /** Populates `tile.baseTerrain` for every tile in `tileMap` with land or water. */
    void generateLand();

private:
    void generateFlatEarthExtraWater();
    void spawnLandOrWater(tile::Tile& tile, double elevation);

    /**
     * Repeats [function] until [predicate] returns `true`, lowering `waterThreshold_` on each
     * retry (up to 30 iterations) to prevent an endless loop.
     * The [predicate] receives the proportion of water tiles on the map.
     */
    void retryLoweringWaterLevel(const std::function<bool(float)>& predicate,
                                 const std::function<void()>& function);
    void retryLoweringWaterLevel(const std::function<void()>& function);

    // Type-specific generators
    void createPerlin();
    void createFractal();
    void createBoreal();
    void createSpiral();
    void createLakes();
    void createSmallContinents();
    void createArchipelago();
    void createPangaea();
    void createInnerSea();
    void createContinentAndIslands();
    void createTwoContinents();
    void createThreeContinents();
    void createFourCorners();

    // Shaping helpers
    double getEllipticContinent(const tile::Tile& tile, double percentOfMap = 0.85);
    double getContinentAndIslandsTransform(const tile::Tile& tile, bool isNorth, bool isLatitude);
    double getTwoContinentsTransform(const tile::Tile& tile, bool isLatitude);
    double getThreeContinentsTransform(const tile::Tile& tile, bool isNorth, bool isEastWest);
    double getFourCornersTransform(const tile::Tile& tile);
    double getOceanEdgesTransform(const tile::Tile& tile) const;

    /**
     * Generates ridged Perlin noise. See `MapGenerationRandomness::getPerlinNoise` for parameters.
     */
    double getRidgedPerlinNoise(const tile::Tile& tile,
                                double seed,
                                int nOctaves = 10,
                                double persistence = 0.5,
                                double lacunarity = 2.0,
                                double scale = 10.0) const;

    /** Returns `(longitudeFactor, latitudeFactor)` distance ratios from the map center. */
    std::pair<float, float> getLonLatFactors(const tile::Tile& tile) const;

    /** For world wrap maps, returns the `1 - |longitude| / maxLongitude` factor of a tile. */
    float getReverseLongitudeFactor(int longitude) const;

    TileMap& tileMap_;
    MapGenerationRandomness& randomness_;
    std::string landTerrainName_;
    std::string waterTerrainName_;
    bool landOnlyMod_ = false;
    double waterThreshold_ = 0.0;
};

} // namespace unciv::logic::map::mapgenerator
