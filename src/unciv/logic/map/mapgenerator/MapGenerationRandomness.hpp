#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/mapgenerator/Perlin.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapgenerator {

/**
 * Randomness, Perlin noise sampling (including seamless cylindrical world-wrap),
 * and spread-out tile location selection used across map generation stages.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.MapGenerationRandomness` 1:1.
 */
class MapGenerationRandomness {
public:
    /**
     * Extracted tile coordinate and map parameter snapshot needed to evaluate
     * noise with or without world-wrap.
     */
    struct TileNoiseContext {
        /** Result of `HexMath.hex2WorldCoords(tile.position)`. */
        gdx::Vector2 worldCoords;
        /** `tile.tileMap.mapParameters.worldWrap`. */
        bool worldWrap = false;
        /** `tile.tileMap.mapParameters.shape == MapShape.rectangular`. */
        bool isRectangular = false;
        /** `tile.tileMap.mapParameters.mapSize.width`. */
        int mapWidth = 0;
        /** `tile.tileMap.mapParameters.mapSize.radius`. */
        int mapRadius = 0;
    };

    /**
     * Runtime callbacks decoupling `MapGenerationRandomness` from forward-declared
     * `logic::map::tile::Tile`, `TileMap`, `MapParameters`, and `HexMath` definitions.
     */
    struct RuntimeHooks {
        /**
         * Extracts world coordinates (`HexMath.hex2WorldCoords(tile.position)`) and
         * `tile.tileMap.mapParameters` wrap/shape/size metadata from a `Tile`.
         */
        std::function<TileNoiseContext(const unciv::logic::map::tile::Tile& tile)>
            getTileNoiseContext;

        /** Mirrors `tile.baseTerrain`. */
        std::function<std::string(const unciv::logic::map::tile::Tile& tile)>
            getTileBaseTerrain;

        /** Mirrors `tile.getTilesInDistance(distance)`. */
        std::function<std::vector<unciv::logic::map::tile::Tile*>(
            const unciv::logic::map::tile::Tile& tile,
            int distance)>
            getTilesInDistance;
    };

    gdx::Random RNG{42};

    MapGenerationRandomness() = default;

    /** Reseeds [RNG] with [seed] (default 42). Mirrors `seedRNG(seed: Long = 42)`. */
    void seedRNG(std::int64_t seed = 42);

    /**
     * Generates a Perlin noise channel combining multiple octaves.
     * Default settings generate mostly within [-0.55, 0.55], clustered around 0.0;
     * about 28% are < -0.1 and 28% are > 0.1.
     *
     * @param tile Source for x / y coordinates.
     * @param seed Misnomer: actually the z value the Perlin cloud is 'cut' on.
     * @param nOctaves Number of octaves.
     * @param persistence Scaling factor of octave amplitudes.
     * @param lacunarity Scaling factor of octave frequencies.
     * @param scale Distance the noise is observed from.
     */
    double getPerlinNoise(const unciv::logic::map::tile::Tile& tile,
                          double seed,
                          int nOctaves = 6,
                          double persistence = 0.5,
                          double lacunarity = 2.0,
                          double scale = 30.0) const;

    /** Standalone overload accepting a pre-extracted [TileNoiseContext]. */
    double getPerlinNoise(const TileNoiseContext& ctx,
                          double seed,
                          int nOctaves = 6,
                          double persistence = 0.5,
                          double lacunarity = 2.0,
                          double scale = 30.0) const;

    /**
     * Generates a noise value using the specified noise function, accounting for world wrap.
     *
     * @param tile Source for coordinates.
     * @param seed Z-axis value (often used as a variation seed).
     * @param noiseFunction Underlying noise function (e.g. `&Perlin::noise3d` or `&Perlin::ridgedNoise3d`).
     */
    template <typename NoiseFn>
    double getNoise(const unciv::logic::map::tile::Tile& tile,
                    double seed,
                    int nOctaves,
                    double persistence,
                    double lacunarity,
                    double scale,
                    NoiseFn&& noiseFunction) const {
        const TileNoiseContext ctx = resolveTileNoiseContext(tile);
        return getNoise(ctx, seed, nOctaves, persistence, lacunarity, scale,
                        std::forward<NoiseFn>(noiseFunction));
    }

    /**
     * Core noise evaluation over a [TileNoiseContext], mapping non-wrapping maps directly
     * to 2D+seed coordinates and world-wrapping maps onto a seamless 3D cylinder with
     * SplitMix64-hashed phase offsets.
     */
    template <typename NoiseFn>
    static double getNoise(const TileNoiseContext& ctx,
                           double seed,
                           int nOctaves,
                           double persistence,
                           double lacunarity,
                           double scale,
                           NoiseFn&& noiseFunction) {
        // Non-wrapping maps use standard 2D noise which naturally has a seam at the edges.
        if (!ctx.worldWrap) {
            return noiseFunction(
                static_cast<double>(ctx.worldCoords.x),
                static_cast<double>(ctx.worldCoords.y),
                seed,
                nOctaves,
                persistence,
                lacunarity,
                scale);
        }

        // We wrap the 2D map plane into a 3D cylinder. By calculating noise on the surface of this
        // cylinder, the left edge (0 deg) and right edge (360 deg) of the map occupy the exact same
        // coordinates in 3D noise space, making the transition mathematically perfect.
        const double radius = ctx.isRectangular
            ? static_cast<double>((ctx.mapWidth % 2 != 0) ? (ctx.mapWidth - 1) : ctx.mapWidth) / 2.0
            : static_cast<double>(ctx.mapRadius);

        // Map horizontal world coordinates to a circle. In Unciv HexMath, a full wrap is 3.0 * radius.
        constexpr double kPi = 3.14159265358979323846;
        const double wrapPeriod = 3.0 * radius;
        const double angle = (static_cast<double>(ctx.worldCoords.x) / wrapPeriod) * 2.0 * kPi;
        const double cylinderRadius = wrapPeriod / (2.0 * kPi);

        // Unciv's Perlin noise algorithm uses a 256-element permutation array, meaning the core
        // noise pattern mathematically repeats every 256 integer units.
        // Because input coordinates are divided by `scale` inside the noise function, the actual
        // spatial period before the terrain pattern repeats is exactly `256.0 * scale`.
        const double maxOffset = 256.0 * scale;

        // Generate three independent, uncorrelated spatial offsets from the single map seed using
        // SplitMix64 multiplicative constants, extracting top 32 bits into [0.0, 1.0) and scaling
        // across the full noise period.
        const std::uint64_t seedU64 = static_cast<std::uint64_t>(doubleToJavaLong(seed));
        const double offsetX =
            (static_cast<double>((seedU64 * 0x9E3779B97F4A7C15ULL) >> 32U) / 4294967296.0) * maxOffset;
        const double offsetY =
            (static_cast<double>((seedU64 * 0xBF58476D1CE4E5B9ULL) >> 32U) / 4294967296.0) * maxOffset;
        const double offsetZ =
            (static_cast<double>((seedU64 * 0x94D049BB133111EBULL) >> 32U) / 4294967296.0) * maxOffset;

        // Map the 2D coordinates onto a 3D cylinder to achieve seamless X-axis world wrapping.
        // The X coordinate becomes an angle wrapped around the circumference (nx, ny),
        // while the Y coordinate runs straight up and down the cylinder's height (nz).
        const double nx = cylinderRadius * std::cos(angle) + offsetX;
        const double ny = cylinderRadius * std::sin(angle) + offsetY;
        const double nz = static_cast<double>(ctx.worldCoords.y) + offsetZ;

        return noiseFunction(nx, ny, nz, nOctaves, persistence, lacunarity, scale);
    }

    /**
     * Chooses up to [number] well-spaced tiles from [suitableTiles], equalizing base terrain
     * representation as much as possible while decreasing minimum separation down to 1 if needed.
     *
     * Mirrors `MapGenerationRandomness.chooseSpreadOutLocations`.
     */
    std::vector<unciv::logic::map::tile::Tile*> chooseSpreadOutLocations(
        int number,
        const std::vector<unciv::logic::map::tile::Tile*>& suitableTiles,
        int mapRadius);

    /**
     * Generic implementation of [chooseSpreadOutLocations] accepting explicit tile property
     * accessors (used internally via [RuntimeHooks] and directly in standalone tests).
     */
    template <typename TilePtr, typename BaseTerrainFn, typename TilesInDistanceFn>
    std::vector<TilePtr> chooseSpreadOutLocationsWith(
        int number,
        const std::vector<TilePtr>& suitableTiles,
        int mapRadius,
        BaseTerrainFn&& getBaseTerrain,
        TilesInDistanceFn&& getTilesInDistance) {
        if (number <= 0) {
            return {};
        }

        // Determine sensible initial distance from number of desired placements and mapRadius.
        // Empiric formula comes very close to eliminating retries for distance.
        // The `if` means if we need to fill 60% or more of the available tiles, no sense starting
        // with minimum distance 2.
        const int suitableSize = static_cast<int>(suitableTiles.size());
        const float sparsityFactor = std::pow(
            getHexagonalRadiusForArea(suitableSize) / static_cast<float>(mapRadius),
            0.333f);
        const int initialDistance =
            (number == 1 ||
             static_cast<std::int64_t>(number) * 5 >= static_cast<std::int64_t>(suitableSize) * 3)
                ? 1
                : std::max(
                      1,
                      kotlinRoundToInt(
                          static_cast<float>(mapRadius) * 0.666f /
                          std::pow(getHexagonalRadiusForArea(number), 0.9f) *
                          sparsityFactor));

        // If possible, we want to equalize the base terrains upon which the resources are found,
        // so we save how many have been found for each base terrain and try to get one from the lowest.
        gdx::OrderedMap<std::string, int> baseTerrainsToChosenTiles;
        // Once we have a preference to choose from a specific base terrain, we want quick lookup
        // of the available candidates (insertion-order-preserving buckets matching Kotlin LinkedHashMap/LinkedHashSet).
        gdx::OrderedMap<std::string, gdx::OrderedSet<TilePtr>> suitableTilesGrouped;

        // Prefill both with all existing base terrains as keys, and group suitableTiles into base terrain buckets.
        for (const TilePtr& tile : suitableTiles) {
            if (!tile) {
                continue;
            }
            const std::string terrain = getBaseTerrain(tile);
            if (!baseTerrainsToChosenTiles.contains(terrain)) {
                baseTerrainsToChosenTiles.insertOrAssign(terrain, 0);
            }
            suitableTilesGrouped[terrain].insert(tile);
        }

        for (int distanceBetweenResources = initialDistance;
             distanceBetweenResources >= 1;
             --distanceBetweenResources) {
            // Deep clone suitableTilesGrouped (OrderedMap copy constructor deep-copies each OrderedSet).
            gdx::OrderedMap<std::string, gdx::OrderedSet<TilePtr>> availableTiles = suitableTilesGrouped;
            std::vector<TilePtr> chosenTiles;
            chosenTiles.reserve(static_cast<std::size_t>(number));

            for (auto& [terrain, count] : baseTerrainsToChosenTiles) {
                (void)terrain;
                count = 0;
            }

            for (int i = 0; i < number; ++i) {
                std::vector<std::pair<std::string, int>> orderedEntries;
                orderedEntries.reserve(baseTerrainsToChosenTiles.size());
                for (const auto& [terrain, count] : baseTerrainsToChosenTiles) {
                    orderedEntries.emplace_back(terrain, count);
                }
                std::stable_sort(
                    orderedEntries.begin(),
                    orderedEntries.end(),
                    [](const std::pair<std::string, int>& a,
                       const std::pair<std::string, int>& b) {
                        return a.second < b.second;
                    });

                std::optional<std::string> firstKeyWithTilesLeft;
                for (const auto& [terrainKey, count] : orderedEntries) {
                    (void)count;
                    const auto* bucket = availableTiles.getPtr(terrainKey);
                    if (bucket != nullptr && !bucket->empty()) {
                        firstKeyWithTilesLeft = terrainKey;
                        break;
                    }
                }
                if (!firstKeyWithTilesLeft.has_value()) {
                    break;
                }

                const auto& bucket = availableTiles.at(*firstKeyWithTilesLeft);
                const std::int32_t randomIdx =
                    RNG.nextInt(static_cast<std::int32_t>(bucket.size()));
                auto bucketIt = bucket.begin();
                std::advance(bucketIt, randomIdx);
                TilePtr chosenTile = *bucketIt;

                const auto closeTilesList = getTilesInDistance(chosenTile, distanceBetweenResources);
                std::unordered_set<TilePtr> closeTiles(closeTilesList.begin(), closeTilesList.end());
                for (auto& [terrainKey, availableSet] : availableTiles) {
                    (void)terrainKey;
                    for (const TilePtr& closeTile : closeTiles) {
                        availableSet.erase(closeTile);
                    }
                }

                chosenTiles.push_back(chosenTile);
                baseTerrainsToChosenTiles[*firstKeyWithTilesLeft] =
                    baseTerrainsToChosenTiles[*firstKeyWithTilesLeft] + 1;
            }

            if (static_cast<int>(chosenTiles.size()) == number || distanceBetweenResources == 1) {
                // Either we got them all, or we're not going to get anything better
                if (distanceBetweenResources < initialDistance) {
                    unciv::utils::debug(
                        "chooseSpreadOutLocations: distance %d < initial %d",
                        distanceBetweenResources,
                        initialDistance);
                }
                return chosenTiles;
            }
        }

        // Unreachable due to last loop iteration always returning and initialDistance >= 1
        throw std::runtime_error("Unreachable code reached!");
    }

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static TileNoiseContext resolveTileNoiseContext(const unciv::logic::map::tile::Tile& tile);

    // Mirrors `HexMath.getHexagonalRadiusForArea(numberOfTiles)` directly to avoid circular includes.
    static float getHexagonalRadiusForArea(int numberOfTiles) noexcept;

    // Mirrors Kotlin `Float.roundToInt()` (throws on NaN, saturates at INT_MIN/INT_MAX).
    static int kotlinRoundToInt(float value);

    // Mirrors JVM `Double.toLong()` without signed-overflow UB.
    static std::int64_t doubleToJavaLong(double value) noexcept {
        if (std::isnan(value)) {
            return 0;
        }
        constexpr double kMaxPlusOne = 9223372036854775808.0;
        constexpr double kMinVal = -9223372036854775808.0;
        if (value >= kMaxPlusOne) {
            return std::numeric_limits<std::int64_t>::max();
        }
        if (value <= kMinVal) {
            return std::numeric_limits<std::int64_t>::min();
        }
        return static_cast<std::int64_t>(value);
    }
};

} // namespace unciv::logic::map::mapgenerator
