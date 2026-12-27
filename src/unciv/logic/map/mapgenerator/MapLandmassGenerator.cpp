#include "unciv/logic/map/mapgenerator/MapLandmassGenerator.hpp"

#include "gdx/Math.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/mapgenerator/Perlin.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <utility>

namespace unciv::logic::map::mapgenerator {

namespace {

constexpr double kEulerE = 2.718281828459045;

} // namespace

MapLandmassGenerator::MapLandmassGenerator(TileMap& tileMap,
                                           const models::ruleset::Ruleset& ruleset,
                                           MapGenerationRandomness& randomness)
    : tileMap_(tileMap),
      randomness_(randomness),
      landTerrainName_(getInitializationTerrain(ruleset, models::ruleset::tile::TerrainType::Land)) {
    registerRuntimeHooks();
    try {
        waterTerrainName_ =
            getInitializationTerrain(ruleset, models::ruleset::tile::TerrainType::Water);
    } catch (const std::exception&) {
        waterTerrainName_ = landTerrainName_;
    }
    landOnlyMod_ = (waterTerrainName_ == landTerrainName_);
    waterThreshold_ = 0.0;
}

std::string MapLandmassGenerator::getInitializationTerrain(
    const models::ruleset::Ruleset& ruleset,
    models::ruleset::tile::TerrainType type) {
    for (const auto& [key, terrain] : ruleset.terrains) {
        (void)key;
        if (terrain.type == type &&
            !terrain.hasUnique(models::ruleset::unique::UniqueType::NoNaturalGeneration)) {
            return terrain.name;
        }
    }
    throw std::runtime_error("Cannot create map - no " +
                             models::ruleset::tile::TerrainTypeUtil::name(type) +
                             " terrains found!");
}

double MapLandmassGenerator::getTileRadius(const tile::Tile& tile, const TileMap& tileMap) {
    // Numbers between 0.0-1.0
    const double latitudeRatio =
        static_cast<double>(std::abs(tile.latitude())) /
        static_cast<double>(tileMap.maxLatitude());
    const double longitudeRatio =
        static_cast<double>(std::abs(tile.longitude())) /
        static_cast<double>(tileMap.maxLongitude());
    return std::sqrt(std::pow(latitudeRatio, 2.0) + std::pow(longitudeRatio, 2.0));
}

void MapLandmassGenerator::registerRuntimeHooks() {
    auto hooks = MapGenerationRandomness::getRuntimeHooks();
    bool changed = false;
    if (!hooks.getTileNoiseContext) {
        hooks.getTileNoiseContext = [](const tile::Tile& tile) {
            MapGenerationRandomness::TileNoiseContext ctx;
            ctx.worldCoords = HexMath::hex2WorldCoords(tile.position);
            if (tile.tileMap != nullptr) {
                const MapParameters& params = tile.tileMap->mapParameters;
                ctx.worldWrap = params.worldWrap;
                ctx.isRectangular = (params.shape == MapShape::rectangular);
                ctx.mapWidth = params.mapSize.width;
                ctx.mapRadius = params.mapSize.radius;
            }
            return ctx;
        };
        changed = true;
    }
    if (!hooks.getTileBaseTerrain) {
        hooks.getTileBaseTerrain = [](const tile::Tile& tile) {
            return tile.baseTerrain;
        };
        changed = true;
    }
    if (!hooks.getTilesInDistance) {
        hooks.getTilesInDistance = [](const tile::Tile& tile, int distance) {
            return tile.getTilesInDistance(distance);
        };
        changed = true;
    }
    if (changed) {
        MapGenerationRandomness::setRuntimeHooks(std::move(hooks));
    }
}

void MapLandmassGenerator::generateLand() {
    // This is to accommodate land-only mods
    if (landOnlyMod_) {
        for (const auto& tilePtr : tileMap_.values()) {
            tilePtr->baseTerrain = landTerrainName_;
        }
        return;
    }

    waterThreshold_ = static_cast<double>(tileMap_.mapParameters.waterThreshold);

    const std::string& mapType = tileMap_.mapParameters.type;
    if (mapType == MapType::pangaea) {
        createPangaea();
    } else if (mapType == MapType::innerSea) {
        createInnerSea();
    } else if (mapType == MapType::continentAndIslands) {
        createContinentAndIslands();
    } else if (mapType == MapType::twoContinents) {
        createTwoContinents();
    } else if (mapType == MapType::threeContinents) {
        createThreeContinents();
    } else if (mapType == MapType::fourCorners) {
        createFourCorners();
    } else if (mapType == MapType::archipelago) {
        createArchipelago();
    } else if (mapType == MapType::perlin) {
        createPerlin();
    } else if (mapType == MapType::fractal) {
        createFractal();
    } else if (mapType == MapType::lakes) {
        createLakes();
    } else if (mapType == MapType::boreal) {
        createBoreal();
    } else if (mapType == MapType::smallContinents) {
        createSmallContinents();
    } else if (mapType == MapType::spiral) {
        createSpiral();
    }

    if (tileMap_.mapParameters.shape == MapShape::flatEarth) {
        generateFlatEarthExtraWater();
    }
}

void MapLandmassGenerator::generateFlatEarthExtraWater() {
    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        const bool isCenterTile = (tile.latitude() == 0 && tile.longitude() == 0);
        const bool isEdgeTile = (tile.neighbors().size() < 6);

        if (!isCenterTile && !isEdgeTile) {
            continue;
        }

        /*
        Flat Earth needs a 3 tile wide water perimeter and a 4 tile radius water center.
        This helps map generators to not place important things there which would be destroyed
        when the ice walls are placed there.
        */
        tile.baseTerrain = waterTerrainName_;
        for (tile::Tile* neighbor : tile.neighbors()) {
            if (neighbor == nullptr) {
                continue;
            }
            neighbor->baseTerrain = waterTerrainName_;
            for (tile::Tile* neighbor2 : neighbor->neighbors()) {
                if (neighbor2 == nullptr) {
                    continue;
                }
                neighbor2->baseTerrain = waterTerrainName_;
                if (!isCenterTile) {
                    continue;
                }
                for (tile::Tile* neighbor3 : neighbor2->neighbors()) {
                    if (neighbor3 == nullptr) {
                        continue;
                    }
                    neighbor3->baseTerrain = waterTerrainName_;
                }
            }
        }
    }
}

void MapLandmassGenerator::spawnLandOrWater(tile::Tile& tile, double elevation) {
    tile.baseTerrain = (elevation < waterThreshold_) ? waterTerrainName_ : landTerrainName_;
}

void MapLandmassGenerator::retryLoweringWaterLevel(const std::function<void()>& function) {
    retryLoweringWaterLevel([](float waterPercent) { return waterPercent <= 0.7f; }, function);
}

void MapLandmassGenerator::retryLoweringWaterLevel(
    const std::function<bool(float)>& predicate,
    const std::function<void()>& function) {
    int retries = 0;
    while (++retries <= 30) { // 28 is enough to go from +1 to -1 with only the retries acceleration below
        function();
        const auto& tiles = tileMap_.values();
        std::size_t waterCount = 0;
        for (const auto& tilePtr : tiles) {
            if (tilePtr->baseTerrain == waterTerrainName_) {
                ++waterCount;
            }
        }
        const float waterPercent = tiles.empty()
            ? 0.0f
            : static_cast<float>(waterCount) / static_cast<float>(tiles.size());
        if (waterThreshold_ < -1.0 || predicate(waterPercent)) {
            break;
        }

        // Lower water table to reduce water percentage, with empiric base step and acceleration
        // (tweaked to acceptable performance on huge maps - but feel free to improve)
        waterThreshold_ -= 0.02 *
            static_cast<double>(std::max(waterPercent / 0.7f, 1.0f)) *
            static_cast<double>(std::pow(static_cast<float>(retries), 0.5f));
    }
}

// --- Type-specific generators ---

void MapLandmassGenerator::createPerlin() {
    const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        const double elevation = randomness_.getPerlinNoise(tile, elevationSeed);
        spawnLandOrWater(tile, elevation);
    }
}

void MapLandmassGenerator::createFractal() {
    retryLoweringWaterLevel([this]() {
        const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
        for (const auto& tilePtr : tileMap_.values()) {
            tile::Tile& tile = *tilePtr;
            const int maxdim = std::max(tileMap_.maxLatitude(), tileMap_.maxLongitude());
            double ratio = static_cast<double>(maxdim) / 32.0; // change scale depending on map size so that average number of continents stays the same
            if (tileMap_.mapParameters.shape == MapShape::hexagonal ||
                tileMap_.mapParameters.shape == MapShape::flatEarth) {
                ratio *= 0.5; // In hexagonal type map it tends to make a single continent like pangaea if we do not diminish the scale
            }

            double elevation = randomness_.getPerlinNoise(
                tile, elevationSeed, 6, 0.8, 1.5, ratio * 30.0);

            elevation += getOceanEdgesTransform(tile);

            spawnLandOrWater(tile, elevation);
        }
    });
}

void MapLandmassGenerator::createBoreal() {
    // There are two layers of noise:
    // The fine noise layer affects lake formation and has no impact on overall elevation.
    // The broad layer impacts the coastline and can cause small oceans to spawn inland.
    const double lakesSeed = static_cast<double>(randomness_.RNG.nextInt());
    const double broadNoiseSeed = static_cast<double>(randomness_.RNG.nextInt()); // wavy coast in the north

    // Lake frequency is not affected by map size, important for rivers
    constexpr double lakesScale = 5.0;
    // The broad noise layer scales sublinearly with map size (relatively less noisy on smaller maps)
    const double broadNoiseScale =
        3.0 * std::sqrt(static_cast<double>(tileMap_.mapParameters.mapSize.radius));

    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        // In range -1.0 to +1.0
        const double latitude =
            (tileMap_.mapParameters.shape == MapShape::flatEarth)
                // North is at the edges instead of at the top
                ? (2.0 * getTileRadius(tile, tileMap_) - 1.0)
                : (static_cast<double>(tile.latitude()) / static_cast<double>(tileMap_.maxLatitude()));
        // Elevation declines faster and faster towards the north
        constexpr double southElevation = 0.15;
        constexpr double northElevation = -0.4;
        constexpr int b = 4;
        double elevation = southElevation +
            (northElevation - southElevation) * std::pow(kEulerE, static_cast<double>(b) * latitude - static_cast<double>(b));

        // The threshold ensures small lakes and rivers spawn irrespective of water level (map parameter)
        constexpr double lakeThreshold = 0.43;
        const bool shouldSpawnLake =
            getRidgedPerlinNoise(tile, lakesSeed, 10, 0.5, 2.0, lakesScale) > lakeThreshold;
        if (shouldSpawnLake) {
            elevation -= 0.5;
        }

        constexpr double broadLayerImpact = 0.55;
        elevation += broadLayerImpact *
            randomness_.getPerlinNoise(tile, broadNoiseSeed, 6, 0.5, 2.0, broadNoiseScale);
        spawnLandOrWater(tile, elevation);
    }
}

void MapLandmassGenerator::createSpiral() {
    const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
    const double radius = static_cast<double>(tileMap_.mapParameters.mapSize.radius);
    const int flipX = randomness_.RNG.nextBoolean() ? -1 : 1;
    const int flipY = randomness_.RNG.nextBoolean() ? -1 : 1;
    const int coordinateDivisor = tileMap_.width; // prevent stretching of spiral

    // config
    const double spinFactor = 4.5 * std::sqrt(radius); // how quickly the spiral spins
    const double noiseScale = 0.5 * std::sqrt(radius); // lower means more grainy noise

    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        const gdx::Vector2 coordinate = HexMath::hex2WorldCoords(tile.position);
        const float x = coordinate.x / static_cast<float>(coordinateDivisor) * static_cast<float>(flipX);
        const float y = coordinate.y / static_cast<float>(coordinateDivisor) * static_cast<float>(flipY);

        // spiral function with output range -1 to +1
        double elevation = std::sin(
            static_cast<double>(std::atan2(y, x)) -
            spinFactor * static_cast<double>(std::hypot(x, y)));

        // config
        elevation *= 0.25; // adjust range
        elevation += 0.15; // water level
        elevation += 0.18 * randomness_.getPerlinNoise(tile, elevationSeed, 6, 0.5, 2.0, noiseScale);

        spawnLandOrWater(tile, elevation);
    }
}

void MapLandmassGenerator::createLakes() {
    const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        const double elevation =
            0.3 - getRidgedPerlinNoise(tile, elevationSeed, 10, 0.7, 1.5, 10.0);
        spawnLandOrWater(tile, elevation);
    }
}

void MapLandmassGenerator::createSmallContinents() {
    const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
    waterThreshold_ += 0.25;
    retryLoweringWaterLevel([this, elevationSeed]() {
        for (const auto& tilePtr : tileMap_.values()) {
            tile::Tile& tile = *tilePtr;
            double elevation = getRidgedPerlinNoise(tile, elevationSeed, 10, 0.5, 2.0, 22.0);
            elevation += getOceanEdgesTransform(tile);
            spawnLandOrWater(tile, elevation);
        }
    });
}

void MapLandmassGenerator::createArchipelago() {
    const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
    waterThreshold_ += 0.25;
    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        const double elevation = getRidgedPerlinNoise(tile, elevationSeed);
        spawnLandOrWater(tile, elevation);
    }
}

void MapLandmassGenerator::createPangaea() {
    const int tileCount = static_cast<int>(tileMap_.values().size());
    const int largeContinentThreshold = std::max(
        std::min(25, tileCount / 4), // Or really tiny maps will exhaust retries
        static_cast<int>(std::pow(static_cast<float>(tileCount), 0.333f))); // kicks in on really large maps: 130k tiles -> 50

    retryLoweringWaterLevel(
        [this, largeContinentThreshold](float waterPercent) {
            int largeContinents = 0;
            for (const auto& [continentId, size] : tileMap_.continentSizes) {
                (void)continentId;
                if (size > largeContinentThreshold) {
                    ++largeContinents;
                }
            }
            return largeContinents == 1 && waterPercent <= 0.7f;
        },
        [this]() {
            const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
            for (const auto& tilePtr : tileMap_.values()) {
                tile::Tile& tile = *tilePtr;
                double elevation = randomness_.getPerlinNoise(tile, elevationSeed);
                elevation = elevation * static_cast<double>(3.0f / 4.0f) +
                            getEllipticContinent(tile) / 4.0;
                spawnLandOrWater(tile, elevation);
                tile.setTerrainTransients(); // necessary for assignContinents
            }
            tileMap_.assignContinents(TileMap::AssignContinentsMode::Reassign); // to support largeContinents above
        });
    tileMap_.assignContinents(TileMap::AssignContinentsMode::Clear);
}

void MapLandmassGenerator::createInnerSea() {
    const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        double elevation = randomness_.getPerlinNoise(tile, elevationSeed);
        elevation -= getEllipticContinent(tile, 0.6) * 0.3;
        spawnLandOrWater(tile, elevation);
    }
}

void MapLandmassGenerator::createContinentAndIslands() {
    const bool isNorth = randomness_.RNG.nextDouble() < 0.5;
    const MapParameters& params = tileMap_.mapParameters;
    bool isLatitude = false;
    if (params.shape == MapShape::hexagonal || params.shape == MapShape::flatEarth) {
        isLatitude = randomness_.RNG.nextDouble() > 0.5;
    } else if (params.mapSize.height > params.mapSize.width) {
        isLatitude = true;
    } else if (params.mapSize.width > params.mapSize.height) {
        isLatitude = false;
    } else {
        isLatitude = randomness_.RNG.nextDouble() > 0.5;
    }

    const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        double elevation = randomness_.getPerlinNoise(tile, elevationSeed);
        elevation = (elevation + getContinentAndIslandsTransform(tile, isNorth, isLatitude)) / 2.0;
        spawnLandOrWater(tile, elevation);
    }
}

void MapLandmassGenerator::createTwoContinents() {
    const MapParameters& params = tileMap_.mapParameters;
    bool isLatitude = false;
    if (params.shape == MapShape::hexagonal || params.shape == MapShape::flatEarth) {
        isLatitude = randomness_.RNG.nextDouble() > 0.5;
    } else if (params.mapSize.height > params.mapSize.width) {
        isLatitude = true;
    } else if (params.mapSize.width > params.mapSize.height) {
        isLatitude = false;
    } else {
        isLatitude = randomness_.RNG.nextDouble() > 0.5;
    }

    const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        double elevation = randomness_.getPerlinNoise(tile, elevationSeed);
        elevation = (elevation + getTwoContinentsTransform(tile, isLatitude)) / 2.0;
        spawnLandOrWater(tile, elevation);
    }
}

void MapLandmassGenerator::createThreeContinents() {
    const bool isNorth = randomness_.RNG.nextDouble() < 0.5;
    // On flat earth maps we can randomly do East or West instead of North or South
    const bool isEastWest =
        (tileMap_.mapParameters.shape == MapShape::flatEarth) &&
        (randomness_.RNG.nextDouble() > 0.5);

    const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        double elevation = randomness_.getPerlinNoise(tile, elevationSeed);
        elevation = (elevation + getThreeContinentsTransform(tile, isNorth, isEastWest)) / 2.0;
        spawnLandOrWater(tile, elevation);
    }
}

void MapLandmassGenerator::createFourCorners() {
    const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());
    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        double elevation = randomness_.getPerlinNoise(tile, elevationSeed);
        elevation = elevation / 2.0 + getFourCornersTransform(tile) / 2.0;
        spawnLandOrWater(tile, elevation);
    }
}

// --- Shaping helpers ---

double MapLandmassGenerator::getEllipticContinent(const tile::Tile& tile, double percentOfMap) {
    const double randomScale = randomness_.RNG.nextDouble();
    const double ratio = percentOfMap + 0.1 * randomness_.RNG.nextDouble();

    const double a = ratio * static_cast<double>(tileMap_.maxLongitude());
    const double b = ratio * static_cast<double>(tileMap_.maxLatitude());
    const float x = static_cast<float>(tile.longitude());
    const float y = static_cast<float>(tile.latitude());

    const double xSq = static_cast<double>(x * x);
    const double ySq = static_cast<double>(y * y);
    const double xySq = std::pow(static_cast<double>(x + y), 2.0);
    const double distanceFactor =
        xSq / (a * a) + ySq / (b * b) + xySq / std::pow(a + b, 2.0);

    return std::min(0.3, 1.0 - (5.0 * distanceFactor * distanceFactor + randomScale) / 3.0);
}

double MapLandmassGenerator::getContinentAndIslandsTransform(const tile::Tile& tile,
                                                             bool isNorth,
                                                             bool isLatitude) {
    // Create a water area separating the two land areas around latitude/longitude == 0.
    const double randomScale = randomness_.RNG.nextDouble();
    auto [longitudeFactor, latitudeFactor] = getLonLatFactors(tile);

    // Pick one side to become islands instead of a continent
    if (isLatitude) {
        if ((isNorth && tile.latitude() < 0) || (!isNorth && tile.latitude() > 0)) {
            latitudeFactor = 0.2f;
        }
    } else {
        // In longitude mode North represents West
        if ((isNorth && tile.longitude() < 0) || (!isNorth && tile.longitude() > 0)) {
            longitudeFactor = 0.2f;
        }
    }

    float factor = isLatitude ? latitudeFactor : longitudeFactor;

    // For world wrap, separate on both sides (thinner strip in the middle and on the edges)
    if (tileMap_.mapParameters.worldWrap) {
        factor = std::min(factor, getReverseLongitudeFactor(tile.longitude())) * 1.1f;
    }

    return std::min(0.2, -1.0 + (5.0 * static_cast<double>(std::pow(factor, 0.6f)) + randomScale) / 3.0);
}

double MapLandmassGenerator::getTwoContinentsTransform(const tile::Tile& tile, bool isLatitude) {
    // Create a water area separating the two land areas around latitude/longitude == 0.
    const double randomScale = randomness_.RNG.nextDouble();
    const auto [longitudeFactor, latitudeFactor] = getLonLatFactors(tile);

    float factor = isLatitude ? latitudeFactor : longitudeFactor;

    // For world wrap, separate on both sides (matches upstream using longitudeFactor)
    if (tileMap_.mapParameters.worldWrap) {
        factor = std::min(longitudeFactor, getReverseLongitudeFactor(tile.longitude())) * 1.5f;
    }

    return std::min(0.2, -1.0 + (5.0 * static_cast<double>(std::pow(factor, 0.6f)) + randomScale) / 3.0);
}

double MapLandmassGenerator::getThreeContinentsTransform(const tile::Tile& tile,
                                                         bool isNorth,
                                                         bool isEastWest) {
    // Create a water area separating the three land areas around latitude/longitude == 0.
    const double randomScale = randomness_.RNG.nextDouble();
    auto [longitudeFactor, latitudeFactor] = getLonLatFactors(tile);

    // 3rd continent uses half the map width, or if flat earth, a third
    const float sizeReductionFactor =
        (tileMap_.mapParameters.shape == MapShape::flatEarth) ? 3.0f : 2.0f;

    // Pick one side to be merged into one centered continent instead of two cornered
    if (isEastWest) {
        // In EastWest mode North represents West
        if ((isNorth && tile.longitude() < 0) || (!isNorth && tile.longitude() > 0)) {
            const float maxLat = static_cast<float>(tileMap_.maxLatitude());
            latitudeFactor =
                std::max(0.0f, maxLat - std::abs(static_cast<float>(tile.latitude()) * sizeReductionFactor)) /
                maxLat;
        }
    } else {
        if ((isNorth && tile.latitude() < 0) || (!isNorth && tile.latitude() > 0)) {
            const int scaledLon = static_cast<int>(
                std::abs(static_cast<float>(tile.longitude()) * sizeReductionFactor));
            longitudeFactor = std::max(0.0f, getReverseLongitudeFactor(scaledLon));
        }
    }

    float factor = std::min(longitudeFactor, latitudeFactor);

    // For world wrap, separate on both sides
    if (tileMap_.mapParameters.worldWrap) {
        factor = std::min(factor, getReverseLongitudeFactor(tile.longitude())) * 1.5f;
    }

    return std::min(0.2, -1.0 + (5.0 * static_cast<double>(std::pow(factor, 0.5f)) + randomScale) / 3.0);
}

double MapLandmassGenerator::getFourCornersTransform(const tile::Tile& tile) {
    // Create a water area separating the four land areas around latitude/longitude == 0.
    const double randomScale = randomness_.RNG.nextDouble();
    const auto [longitudeFactor, latitudeFactor] = getLonLatFactors(tile);

    float factor = std::sqrt(longitudeFactor * latitudeFactor) / 1.5f;

    // For world wrap, separate on both sides
    if (tileMap_.mapParameters.worldWrap) {
        factor = std::min(factor, getReverseLongitudeFactor(tile.longitude())) * 1.5f;
    }

    const float shouldBeWater = 1.0f - factor;

    return 1.0 - (5.0 * static_cast<double>(shouldBeWater) * static_cast<double>(shouldBeWater) + randomScale) / 3.0;
}

double MapLandmassGenerator::getOceanEdgesTransform(const tile::Tile& tile) const {
    // Reduce elevation at the border of the map so that we have mostly ocean there.
    const int maxX = tileMap_.maxLongitude();
    const int maxY = tileMap_.maxLatitude();
    const int x = tile.longitude();
    const int y = tile.latitude();

    double elevationOffset = 0.0;

    const double xDistanceRatio = static_cast<double>(std::abs(x)) / static_cast<double>(maxX);
    const double yDistanceRatio = static_cast<double>(std::abs(y)) / static_cast<double>(maxY);

    if (tileMap_.mapParameters.shape == MapShape::hexagonal ||
        tileMap_.mapParameters.shape == MapShape::flatEarth) {
        constexpr double startDropoffRatio = 0.8; // distance from center at which we start decreasing elevation linearly

        // On wrapping hexagonal maps, do not reduce elevation at East/West edges so land can span the seam.
        const double distanceFromCenter =
            (tileMap_.mapParameters.worldWrap && tileMap_.mapParameters.shape == MapShape::hexagonal)
                ? yDistanceRatio
                : std::sqrt(xDistanceRatio * xDistanceRatio + yDistanceRatio * yDistanceRatio);

        double distanceOffset = 0.0;
        if (distanceFromCenter > startDropoffRatio) {
            const double dropoffDistance = distanceFromCenter - startDropoffRatio;
            constexpr double normalizationDivisor = 1.0 - startDropoffRatio; // normalize to [0;1]
            distanceOffset = dropoffDistance / normalizationDivisor;
        }
        elevationOffset -= distanceOffset * 0.35;
    } else {
        double xOffset = 0.0;
        constexpr double xStartDropoffRatio = 0.8;
        // Only force oceans on the left/right edges of rectangular maps if the world is NOT wrapping.
        if (!tileMap_.mapParameters.worldWrap && xDistanceRatio > xStartDropoffRatio) {
            const double xDropoffDistance = xDistanceRatio - xStartDropoffRatio;
            constexpr double xNormalizationDivisor = 1.0 - xStartDropoffRatio;
            xOffset = xDropoffDistance / xNormalizationDivisor;
        }

        double yOffset = 0.0;
        constexpr double yStartDropoffRatio = 0.76; // leave enough space at north and south for circumnavigation
        if (yDistanceRatio > yStartDropoffRatio) {
            const double yDropoffDistance = yDistanceRatio - yStartDropoffRatio;
            constexpr double yNormalizationDivisor = 1.0 - yStartDropoffRatio;
            yOffset = yDropoffDistance / yNormalizationDivisor;
        }

        elevationOffset -= xOffset * 0.33;
        elevationOffset -= yOffset * 0.35;
    }

    return std::max(elevationOffset, -0.35);
}

double MapLandmassGenerator::getRidgedPerlinNoise(const tile::Tile& tile,
                                                 double seed,
                                                 int nOctaves,
                                                 double persistence,
                                                 double lacunarity,
                                                 double scale) const {
    return randomness_.getNoise(
        tile, seed, nOctaves, persistence, lacunarity, scale, &Perlin::ridgedNoise3d);
}

std::pair<float, float> MapLandmassGenerator::getLonLatFactors(const tile::Tile& tile) const {
    const float longitudeFactor =
        static_cast<float>(std::abs(tile.longitude())) / static_cast<float>(tileMap_.maxLongitude());
    const float latitudeFactor =
        static_cast<float>(std::abs(tile.latitude())) / static_cast<float>(tileMap_.maxLatitude());
    return {longitudeFactor, latitudeFactor};
}

float MapLandmassGenerator::getReverseLongitudeFactor(int longitude) const {
    return 1.0f - static_cast<float>(std::abs(longitude)) / static_cast<float>(tileMap_.maxLongitude());
}

} // namespace unciv::logic::map::mapgenerator
