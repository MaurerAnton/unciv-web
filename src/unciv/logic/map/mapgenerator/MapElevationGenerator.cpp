#include "unciv/logic/map/mapgenerator/MapElevationGenerator.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::logic::map::mapgenerator {

namespace {

// Mirrors kotlin.math.sign(Double): returns -1.0, 0.0 (preserving sign), +1.0, or NaN.
double kotlinSign(double value) noexcept {
    if (std::isnan(value) || value == 0.0) {
        return value;
    }
    return value > 0.0 ? 1.0 : -1.0;
}

double powSigned(double value, double exponent) noexcept {
    return std::pow(std::abs(value), exponent) * kotlinSign(value);
}

const std::string& emptyTerrainName() {
    static const std::string kEmpty;
    return kEmpty;
}

} // namespace

// --- TerrainOccursRange ---

TerrainOccursRange::TerrainOccursRange(const models::ruleset::tile::Terrain& terrainArg,
                                       float tempFromArg,
                                       float tempToArg,
                                       float humidFromArg,
                                       float humidToArg,
                                       bool isConstrainedArg)
    : terrain(&terrainArg),
      tempFrom(tempFromArg),
      tempTo(tempToArg),
      humidFrom(humidFromArg),
      humidTo(humidToArg),
      isConstrained(isConstrainedArg),
      occursInChains(terrainArg.hasUnique(models::ruleset::unique::UniqueType::OccursInChains)),
      occursInGroups(terrainArg.hasUnique(models::ruleset::unique::UniqueType::OccursInGroups)),
      hasVegitation(terrainArg.hasUnique(models::ruleset::unique::UniqueType::Vegetation)),
      rareFeature(terrainArg.hasUnique(models::ruleset::unique::UniqueType::RareFeature)) {}

TerrainOccursRange::TerrainOccursRange(const models::ruleset::tile::Terrain& terrainArg,
                                       const models::ruleset::unique::Unique& unique)
    : TerrainOccursRange(
          terrainArg,
          toFloatMakeInclusive(unique.params.at(0), -1.0f),
          std::stof(unique.params.at(1)),
          toFloatMakeInclusive(unique.params.at(2), 0.0f),
          std::stof(unique.params.at(3)),
          true) {}

TerrainOccursRange::TerrainOccursRange(const models::ruleset::tile::Terrain& terrainArg)
    : TerrainOccursRange(
          terrainArg,
          -std::numeric_limits<float>::max(),
          std::numeric_limits<float>::max(),
          -std::numeric_limits<float>::max(),
          std::numeric_limits<float>::max(),
          false) {}

const std::string& TerrainOccursRange::name() const {
    return terrain != nullptr ? terrain->name : emptyTerrainName();
}

bool TerrainOccursRange::isRough() const {
    return terrain != nullptr && terrain->isRough();
}

bool TerrainOccursRange::isFreshwater() const {
    return terrain != nullptr && terrain->isFreshwater();
}

bool TerrainOccursRange::isCoast() const {
    return terrain != nullptr && terrain->isCoast();
}

bool TerrainOccursRange::isOcean() const {
    return terrain != nullptr && terrain->isOcean();
}

bool TerrainOccursRange::matchesBaseTerrain(const tile::Tile& tile) const {
    if (terrain == nullptr) {
        return false;
    }
    if (terrain->type == models::ruleset::tile::TerrainType::Water) {
        const models::ruleset::tile::Terrain& base = tile.getBaseTerrain();
        return base.type == models::ruleset::tile::TerrainType::Water &&
               base.isFreshwater() == isFreshwater() &&
               base.isCoast() == isCoast();
    }
    if (terrain->type == models::ruleset::tile::TerrainType::Land) {
        const models::ruleset::tile::Terrain& base = tile.getBaseTerrain();
        return base.type == models::ruleset::tile::TerrainType::Land &&
               base.hasUnique(models::ruleset::unique::UniqueType::OccursInChains) == occursInChains;
    }
    if (tile.lastTerrain == nullptr) {
        return false;
    }
    return gdx::contains(terrain->occursOn, tile.lastTerrain->name);
}

bool TerrainOccursRange::matchesHumidityAndTemp(const tile::Tile& tile) const {
    return matchesHumidity(tile, tile.temperature.value_or(0.0));
}

bool TerrainOccursRange::matchesHumidity(const tile::Tile& tile, double overrideTileTemp) const {
    const double tileHumidity = tile.humidity.value_or(0.0);
    return static_cast<double>(tempFrom) < overrideTileTemp &&
           overrideTileTemp <= static_cast<double>(tempTo) &&
           static_cast<double>(humidFrom) < tileHumidity &&
           tileHumidity <= static_cast<double>(humidTo);
}

bool TerrainOccursRange::matchesTempAndTerrain(const tile::Tile& tile) const {
    return matchesBaseTerrain(tile) && matchesHumidityAndTemp(tile);
}

bool TerrainOccursRange::matchesTempAndTerrain(const tile::Tile& tile,
                                               double overrideTileTemp) const {
    return matchesBaseTerrain(tile) && matchesHumidity(tile, overrideTileTemp);
}

bool TerrainOccursRange::maybeSnow() const {
    return terrain != nullptr &&
           terrain->type == models::ruleset::tile::TerrainType::Land &&
           static_cast<double>(tempFrom) <= -1.0 &&
           static_cast<double>(tempTo) <= -0.5 &&
           static_cast<double>(humidFrom) >= -0.1 &&
           static_cast<double>(humidTo) >= 1.0 &&
           !rareFeature;
}

std::string TerrainOccursRange::toString() const {
    return name();
}

std::vector<TerrainOccursRange> TerrainOccursRange::getGenerationConditions(
    const models::ruleset::tile::Terrain& terrainArg) {
    std::vector<TerrainOccursRange> result;
    const auto uniques = terrainArg.getMatchingUniques(
        models::ruleset::unique::UniqueType::TileGenerationConditions);
    if (uniques.empty()) {
        result.emplace_back(terrainArg);
    } else {
        result.reserve(uniques.size());
        for (const models::ruleset::unique::Unique* unique : uniques) {
            if (unique != nullptr) {
                result.emplace_back(terrainArg, *unique);
            }
        }
        if (result.empty()) {
            result.emplace_back(terrainArg);
        }
    }
    return result;
}

float TerrainOccursRange::toFloatMakeInclusive(std::string_view str, float limit) {
    const float result = std::stof(std::string(str));
    if (result != limit) {
        return result;
    }
    // Mirrors Kotlin/JVM Float.ulp: distance from |result| to next float larger in magnitude.
    const float absVal = std::abs(result);
    const float ulp = std::abs(
        std::nextafter(absVal, std::numeric_limits<float>::infinity()) - absVal);
    return result - ulp;
}

// --- MapElevationGenerator ---

MapElevationGenerator::MapElevationGenerator(TileMap& tileMap,
                                             const models::ruleset::Ruleset& ruleset,
                                             const std::vector<TerrainOccursRange>& terrains,
                                             MapGenerationRandomness& randomness)
    : tileMap_(tileMap), ruleset_(ruleset), randomness_(randomness) {
    registerRuntimeHooks();

    for (const TerrainOccursRange& item : terrains) {
        if (item.terrain == nullptr) {
            continue;
        }
        const auto type = item.terrain->type;
        if (!item.terrain->impassable &&
            type == models::ruleset::tile::TerrainType::Land &&
            !item.rareFeature &&
            !item.isRough()) {
            flats_.push_back(item);
        }
        if ((type == models::ruleset::tile::TerrainType::Land ||
             type == models::ruleset::tile::TerrainType::TerrainFeature) &&
            item.occursInGroups &&
            !item.rareFeature) {
            hills_.push_back(item);
        }
        if ((type == models::ruleset::tile::TerrainType::Land ||
             type == models::ruleset::tile::TerrainType::TerrainFeature) &&
            item.occursInChains &&
            !item.rareFeature) {
            mountains_.push_back(item);
        }
    }
}

void MapElevationGenerator::registerRuntimeHooks() {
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

void MapElevationGenerator::raiseMountainsAndHills() {
    if (flats_.empty()) {
        unciv::utils::Log::debug(
            "Ruleset seems to contain no flat terrain - can't generate heightmap");
        return;
    }

    const double elevationSeed = static_cast<double>(randomness_.RNG.nextInt());

    // Some map types are more mountainous than others
    const double mapSpecificElevationOffset =
        (tileMap_.mapParameters.type == MapType::boreal) ? 0.03 : 0.0;
    const double exponent =
        1.0 - static_cast<double>(tileMap_.mapParameters.elevationExponent) -
        mapSpecificElevationOffset;

    tileMap_.setTransients(ruleset_);

    for (const auto& tilePtr : tileMap_.values()) {
        tile::Tile& tile = *tilePtr;
        if (tile.isWater) {
            continue;
        }
        const double elevation = powSigned(
            randomness_.getPerlinNoise(tile, elevationSeed, 6, 0.5, 2.0, 2.0),
            exponent);
        if (elevation > 0.7 && !mountains_.empty()) {
            applyTerrain(tile, mountains_);
        } else if (elevation > 0.5 && !hills_.empty()) {
            applyTerrain(tile, hills_);
        } else {
            applyTerrain(tile, flats_);
        }
    }

    cellularMountainRanges();
    cellularHills();

    for (const auto& tilePtr : tileMap_.values()) {
        tilePtr->setTerrainTransients();
    }
}

void MapElevationGenerator::cellularMountainRanges() {
    if (mountains_.empty()) {
        return;
    }
    unciv::utils::Log::debug("Mountain-like generation");

    int initialMountainCount = 0;
    for (const auto& tilePtr : tileMap_.values()) {
        if (isMountainTerrain(*tilePtr)) {
            ++initialMountainCount;
        }
    }
    const int targetMountains = initialMountainCount * 2;

    std::unordered_set<std::string> impassableTerrains;
    for (const auto& [name, terrain] : ruleset_.terrains) {
        (void)name;
        if (terrain.impassable) {
            impassableTerrains.insert(terrain.name);
        }
    }

    for (int i = 1; i <= 5; ++i) {
        int currentMountainCount = 0;
        for (const auto& tilePtr : tileMap_.values()) {
            if (isMountainTerrain(*tilePtr)) {
                ++currentMountainCount;
            }
        }
        int totalMountains = currentMountainCount * 2;

        for (const auto& tilePtr : tileMap_.values()) {
            tile::Tile& tile = *tilePtr;
            if (tile.isWater) {
                continue;
            }
            const bool isMountain = isMountainTerrain(tile);
            int adjacentMountains = 0;
            int adjacentImpassible = 0;
            for (const tile::Tile* neighbor : tile.neighbors()) {
                if (neighbor == nullptr) {
                    continue;
                }
                if (isMountainTerrain(*neighbor)) {
                    ++adjacentMountains;
                }
                if (impassableTerrains.find(neighbor->baseTerrain) != impassableTerrains.end()) {
                    ++adjacentImpassible;
                }
            }

            if (adjacentMountains == 0) {
                if (isMountain && randomness_.RNG.nextInt(4) == 0) {
                    tile.addTerrainFeature(kLowering);
                }
            } else if (adjacentMountains == 1) {
                if (!isMountain && randomness_.RNG.nextInt(10) == 0) {
                    tile.addTerrainFeature(kRising);
                }
            } else if (adjacentImpassible == 3) {
                if (isMountain && randomness_.RNG.nextInt(2) == 0) {
                    tile.addTerrainFeature(kLowering);
                }
            } else if (isMountain && adjacentImpassible > 3) {
                tile.addTerrainFeature(kLowering);
            }
        }

        for (const auto& tilePtr : tileMap_.values()) {
            tile::Tile& tile = *tilePtr;
            if (tile.isWater) {
                continue;
            }
            if (gdx::contains(tile.terrainFeatures, std::string(kRising))) {
                tile.removeTerrainFeature(kRising);
                if (totalMountains >= targetMountains) {
                    continue;
                }
                ++totalMountains;
                applyTerrain(tile, mountains_);
            }
            if (gdx::contains(tile.terrainFeatures, std::string(kLowering))) {
                tile.removeTerrainFeature(kLowering);
                if (totalMountains * 2 <= targetMountains) {
                    continue;
                }
                --totalMountains;
                applyTerrain(tile, flats_);
            }
        }
    }
}

void MapElevationGenerator::cellularHills() {
    if (hills_.empty()) {
        return;
    }
    unciv::utils::Log::debug("Hill-like generation");

    int targetHills = 0;
    for (const auto& tilePtr : tileMap_.values()) {
        if (isHillTerrain(*tilePtr)) {
            ++targetHills;
        }
    }

    for (int i = 1; i <= 5; ++i) {
        int totalHills = 0;
        for (const auto& tilePtr : tileMap_.values()) {
            if (isHillTerrain(*tilePtr)) {
                ++totalHills;
            }
        }

        for (const auto& tilePtr : tileMap_.values()) {
            tile::Tile& tile = *tilePtr;
            const bool isMountain = hasTerrain(tile, mountains_);
            if (tile.isWater || isMountain) {
                continue;
            }
            const bool isHill = isHillTerrain(tile);
            int adjacentMountains = 0;
            int adjacentHills = 0;
            for (const tile::Tile* neighbor : tile.neighbors()) {
                if (neighbor == nullptr) {
                    continue;
                }
                if (isMountainTerrain(*neighbor)) {
                    ++adjacentMountains;
                }
                if (isHillTerrain(*neighbor)) {
                    ++adjacentHills;
                }
            }

            const int adjacentElevated = adjacentHills + adjacentMountains;
            if (adjacentHills <= 1 && adjacentMountains == 0 && isHill &&
                randomness_.RNG.nextInt(2) == 0) {
                tile.addTerrainFeature(kLowering);
            } else if (adjacentHills > 3 && adjacentMountains == 0 && isHill &&
                       randomness_.RNG.nextInt(2) == 0) {
                tile.addTerrainFeature(kLowering);
            } else if (adjacentElevated >= 2 && adjacentElevated <= 3 && !isHill &&
                       randomness_.RNG.nextInt(2) == 0) {
                tile.addTerrainFeature(kRising);
            }
        }

        for (const auto& tilePtr : tileMap_.values()) {
            tile::Tile& tile = *tilePtr;
            if (gdx::contains(tile.terrainFeatures, std::string(kRising))) {
                tile.removeTerrainFeature(kRising);
                if (totalHills > targetHills && i != 1) {
                    continue;
                }
                ++totalHills;
                applyTerrain(tile, hills_);
            }
            if (gdx::contains(tile.terrainFeatures, std::string(kLowering))) {
                tile.removeTerrainFeature(kLowering);
                if (static_cast<float>(totalHills) >= static_cast<float>(targetHills) * 0.9f ||
                    i == 1) {
                    --totalHills;
                    applyTerrain(tile, flats_);
                }
            }
        }
    }
}

bool MapElevationGenerator::isMountainTerrain(const tile::Tile& tile) const {
    const models::ruleset::tile::Terrain* terrainObj = ruleset_.terrains.getPtr(tile.baseTerrain);
    if (terrainObj == nullptr) {
        return false;
    }
    if (terrainObj->hasUnique(models::ruleset::unique::UniqueType::OccursInChains)) {
        return true;
    }
    for (const std::string& feature : tile.terrainFeatures) {
        const models::ruleset::tile::Terrain* featureObj = ruleset_.terrains.getPtr(feature);
        if (featureObj == nullptr) {
            continue;
        }
        if (featureObj->hasUnique(models::ruleset::unique::UniqueType::OccursInChains)) {
            return true;
        }
    }
    return false;
}

bool MapElevationGenerator::isHillTerrain(const tile::Tile& tile) const {
    const models::ruleset::tile::Terrain* terrainObj = ruleset_.terrains.getPtr(tile.baseTerrain);
    if (terrainObj == nullptr) {
        return false;
    }
    if (terrainObj->hasUnique(models::ruleset::unique::UniqueType::OccursInGroups)) {
        return true;
    }
    for (const std::string& feature : tile.terrainFeatures) {
        const models::ruleset::tile::Terrain* featureObj = ruleset_.terrains.getPtr(feature);
        if (featureObj == nullptr) {
            continue;
        }
        if (featureObj->hasUnique(models::ruleset::unique::UniqueType::OccursInGroups)) {
            return true;
        }
    }
    return false;
}

void MapElevationGenerator::dropElevatedFeatures(tile::Tile& tile) const {
    for (const std::string& feature : tile.terrainFeatures) {
        const models::ruleset::tile::Terrain* featureObj = ruleset_.terrains.getPtr(feature);
        if (featureObj == nullptr) {
            continue;
        }
        if (featureObj->hasUnique(models::ruleset::unique::UniqueType::OccursInChains) ||
            featureObj->hasUnique(models::ruleset::unique::UniqueType::OccursInGroups)) {
            // Copy before mutating tile.terrainFeatures to avoid invalidating the reference.
            const std::string featureName = feature;
            tile.removeTerrainFeature(featureName);
            return;
        }
    }
}

bool MapElevationGenerator::hasTerrain(const tile::Tile& tile,
                                       const std::vector<TerrainOccursRange>& terrains) const {
    for (const TerrainOccursRange& terrain : terrains) {
        if (terrain.terrain == nullptr) {
            continue;
        }
        if (terrain.terrain->type == models::ruleset::tile::TerrainType::Land) {
            if (tile.baseTerrain == terrain.name()) {
                return true;
            }
        } else { // must be TerrainType::TerrainFeature
            if (gdx::contains(tile.terrainFeatures, terrain.name())) {
                return true;
            }
        }
    }
    return false;
}

void MapElevationGenerator::applyTerrain(tile::Tile& tile,
                                         const std::vector<TerrainOccursRange>& terrains) {
    std::vector<TerrainOccursRange> matching;
    matching.reserve(terrains.size());
    for (const TerrainOccursRange& candidate : terrains) {
        if (candidate.matchesTempAndTerrain(tile)) {
            matching.push_back(candidate);
        }
    }
    const std::vector<TerrainOccursRange>& pool = matching.empty() ? terrains : matching;
    const TerrainOccursRange desiredTerrain = randomness_.RNG.random(pool);

    dropElevatedFeatures(tile);

    if (desiredTerrain.terrain->type == models::ruleset::tile::TerrainType::Land) {
        tile.baseTerrain = desiredTerrain.name();
    } else { // must be TerrainType::TerrainFeature
        std::vector<TerrainOccursRange> baseTerrains;
        for (const TerrainOccursRange& flat : flats_) {
            if (gdx::contains(desiredTerrain.terrain->occursOn, flat.name()) &&
                flat.matchesHumidityAndTemp(tile)) {
                baseTerrains.push_back(flat);
            }
        }
        if (baseTerrains.empty()) {
            for (const TerrainOccursRange& flat : flats_) {
                if (gdx::contains(desiredTerrain.terrain->occursOn, flat.name())) {
                    baseTerrains.push_back(flat);
                }
            }
        }
        if (baseTerrains.empty()) {
            unciv::utils::Log::debug(
                "Ruleset seems to contain no flat terrain that %s can apply to. Failing feature.",
                desiredTerrain.name());
            return;
        }
        const TerrainOccursRange baseTerrain = randomness_.RNG.random(baseTerrains);
        tile.baseTerrain = baseTerrain.name();
        tile.addTerrainFeature(desiredTerrain.name());
    }
}

} // namespace unciv::logic::map::mapgenerator
