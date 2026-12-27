#pragma once

#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerationRandomness.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::map::mapgenerator {

/**
 * Associates a [Terrain] with a range of temperatures and a range of humidities
 * (both half-open `(from, to]`, with the lower boundary nudged down by 1 float ULP when
 * matching `-1.0f` for temperature or `0.0f` for humidity to make it inclusive).
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.MapGenerator.TerrainOccursRange` 1:1.
 * Defined at namespace scope so `MapElevationGenerator` and `MapGenerator` share the exact type
 * without circular header dependencies (`MapGenerator` aliases
 * `using TerrainOccursRange = mapgenerator::TerrainOccursRange;`).
 */
class TerrainOccursRange {
public:
    const models::ruleset::tile::Terrain* terrain = nullptr;
    float tempFrom = 0.0f;
    float tempTo = 0.0f;
    float humidFrom = 0.0f;
    float humidTo = 0.0f;
    bool isConstrained = false;

    bool occursInChains = false;
    bool occursInGroups = false;
    /** Preserves upstream Kotlin field spelling `hasVegitation`. */
    bool hasVegitation = false;
    bool rareFeature = false;

    TerrainOccursRange() = default;

    TerrainOccursRange(const models::ruleset::tile::Terrain& terrainArg,
                       float tempFromArg,
                       float tempToArg,
                       float humidFromArg,
                       float humidToArg,
                       bool isConstrainedArg);

    /** Builds a `TerrainOccursRange` for [terrainArg] from a `TileGenerationConditions` unique. */
    TerrainOccursRange(const models::ruleset::tile::Terrain& terrainArg,
                       const models::ruleset::unique::Unique& unique);

    /** Builds an unconstrained `TerrainOccursRange` for [terrainArg]. */
    explicit TerrainOccursRange(const models::ruleset::tile::Terrain& terrainArg);

    TerrainOccursRange(const TerrainOccursRange&) = default;
    TerrainOccursRange& operator=(const TerrainOccursRange&) = default;
    TerrainOccursRange(TerrainOccursRange&&) noexcept = default;
    TerrainOccursRange& operator=(TerrainOccursRange&&) noexcept = default;
    ~TerrainOccursRange() = default;

    const std::string& name() const;
    bool isRough() const;
    bool isFreshwater() const;
    bool isCoast() const;
    bool isOcean() const;
    bool hasVegetation() const noexcept { return hasVegitation; }

    /**
     * Checks if both `tile.temperature` and `tile.humidity` satisfy their ranges `(From, To]`.
     */
    bool matchesHumidityAndTemp(const tile::Tile& tile) const;

    /**
     * Checks if [overrideTileTemp] and `tile.humidity` satisfy their ranges `(From, To]`.
     */
    bool matchesHumidity(const tile::Tile& tile, double overrideTileTemp) const;

    bool matchesTempAndTerrain(const tile::Tile& tile) const;
    bool matchesTempAndTerrain(const tile::Tile& tile, double overrideTileTemp) const;

    bool maybeSnow() const;

    std::string toString() const;

    /**
     * Extracts all `TileGenerationConditions` ranges for [terrainArg], or a single
     * unconstrained range if none are defined.
     *
     * Mirrors `MapGenerator.getGenerationConditions`.
     */
    static std::vector<TerrainOccursRange> getGenerationConditions(
        const models::ruleset::tile::Terrain& terrainArg);

    /**
     * Parses [str] as a `float` and nudges the value down by 1 ULP if it equals [limit]
     * to make the lower end of `(from, to]` inclusive.
     */
    static float toFloatMakeInclusive(std::string_view str, float limit);

private:
    bool matchesBaseTerrain(const tile::Tile& tile) const;
};

/**
 * Generates mountains and hills using signed-power Perlin noise followed by
 * cellular-automaton mountain-range and hill-cluster refinement passes.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.MapElevationGenerator` 1:1.
 */
class MapElevationGenerator {
public:
    static constexpr const char* kRising = "~Raising~";
    static constexpr const char* kLowering = "~Lowering~";

    MapElevationGenerator(TileMap& tileMap,
                          const models::ruleset::Ruleset& ruleset,
                          const std::vector<TerrainOccursRange>& terrains,
                          MapGenerationRandomness& randomness);

    /**
     * Registers `MapGenerationRandomness::RuntimeHooks` backed by `Tile` / `TileMap` / `HexMath`
     * if they are not already installed.
     */
    static void registerRuntimeHooks();

    /**
     * Places mountains, hills, and flat terrains according to `MapParameters::elevationExponent`,
     * then runs cellular mountain-range and hill passes.
     */
    void raiseMountainsAndHills();

private:
    void cellularMountainRanges();
    void cellularHills();

    bool isMountainTerrain(const tile::Tile& tile) const;
    bool isHillTerrain(const tile::Tile& tile) const;
    void dropElevatedFeatures(tile::Tile& tile) const;
    bool hasTerrain(const tile::Tile& tile,
                    const std::vector<TerrainOccursRange>& terrains) const;
    void applyTerrain(tile::Tile& tile, const std::vector<TerrainOccursRange>& terrains);

    TileMap& tileMap_;
    const models::ruleset::Ruleset& ruleset_;
    MapGenerationRandomness& randomness_;

    std::vector<TerrainOccursRange> flats_;
    std::vector<TerrainOccursRange> hills_;
    std::vector<TerrainOccursRange> mountains_;
};

} // namespace unciv::logic::map::mapgenerator
