#include "unciv/logic/map/mapgenerator/NaturalWonderGenerator.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::logic::map::mapgenerator {

namespace {

constexpr std::string_view kConstHill = "Hill";

int kotlinRoundToInt(float value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value.");
    }
    constexpr float kMaxInt = static_cast<float>(std::numeric_limits<int>::max());
    constexpr float kMinInt = static_cast<float>(std::numeric_limits<int>::min());
    if (value >= kMaxInt) {
        return std::numeric_limits<int>::max();
    }
    if (value <= kMinInt) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(value + 0.5f));
}

std::string formatTerrainList(const std::vector<const models::ruleset::tile::Terrain*>& terrains) {
    std::ostringstream oss;
    oss << '[';
    for (std::size_t i = 0; i < terrains.size(); ++i) {
        if (i > 0) {
            oss << ", ";
        }
        if (terrains[i] != nullptr) {
            oss << terrains[i]->name;
        }
    }
    oss << ']';
    return oss.str();
}

} // namespace

NaturalWonderGenerator::NaturalWonderGenerator(const models::ruleset::Ruleset& rulesetArg,
                                               MapGenerationRandomness& randomnessArg)
    : ruleset(rulesetArg), randomness(randomnessArg) {
    registerRuntimeHooks();
}

void NaturalWonderGenerator::registerRuntimeHooks() {
    auto triggerHooks = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (!triggerHooks.placeNaturalWonderOnTile) {
        triggerHooks.placeNaturalWonderOnTile = [](const models::ruleset::tile::Terrain* wonder,
                                                   tile::Tile* location) {
            if (wonder != nullptr && location != nullptr) {
                NaturalWonderGenerator::placeNaturalWonder(*wonder, *location);
            }
        };
        models::ruleset::unique::UniqueTriggerActivation::setRuntimeHooks(std::move(triggerHooks));
    }
}

void NaturalWonderGenerator::spawnNaturalWonders(TileMap& tileMap) {
    if (tileMap.mapParameters.noNaturalWonders) {
        return;
    }

    const int mapRadius = tileMap.mapParameters.mapSize.radius;
    // Number of Natural Wonders scales linearly with mapRadius
    const auto& constants = ruleset.modOptions.constants;
    const int numberToSpawn = kotlinRoundToInt(
        static_cast<float>(mapRadius) * constants.naturalWonderCountMultiplier +
        constants.naturalWonderCountAddedConstant);

    std::vector<const models::ruleset::tile::Terrain*> chosenWonders;
    std::unordered_map<const models::ruleset::tile::Terrain*, std::vector<tile::Tile*>>
        wonderCandidateTiles;
    std::vector<const models::ruleset::tile::Terrain*> allNaturalWonders;
    for (const auto& [name, terrain] : ruleset.terrains) {
        (void)name;
        if (terrain.type == models::ruleset::tile::TerrainType::NaturalWonder) {
            allNaturalWonders.push_back(&terrain);
        }
    }
    std::vector<const models::ruleset::tile::Terrain*> spawned;

    while (!allNaturalWonders.empty() && static_cast<int>(chosenWonders.size()) < numberToSpawn) {
        int weightSum = 0;
        for (const models::ruleset::tile::Terrain* wonder : allNaturalWonders) {
            weightSum += wonder->weight;
        }
        const float totalWeight = static_cast<float>(weightSum);
        if (totalWeight <= 0.0f) {
            break;
        }
        const double randomVal = randomness.RNG.nextDouble();
        float sum = 0.0f;
        for (auto it = allNaturalWonders.begin(); it != allNaturalWonders.end(); ++it) {
            const models::ruleset::tile::Terrain* wonder = *it;
            sum += static_cast<float>(wonder->weight) / totalWeight;
            if (randomVal <= static_cast<double>(sum)) {
                chosenWonders.push_back(wonder);
                allNaturalWonders.erase(it);
                break;
            }
        }
    }

    std::unordered_set<tile::Tile*> tilesTooCloseToSpawnLocations;
    for (const auto& [nationName, startTiles] : tileMap.startingLocationsByNation) {
        (void)nationName;
        for (tile::Tile* startTile : startTiles) {
            if (startTile == nullptr) {
                continue;
            }
            for (tile::Tile* nearTile : startTile->getTilesInDistance(5)) {
                if (nearTile != nullptr) {
                    tilesTooCloseToSpawnLocations.insert(nearTile);
                }
            }
        }
    }

    // First attempt to spawn the chosen wonders in order of least candidate tiles
    for (const models::ruleset::tile::Terrain* wonder : chosenWonders) {
        wonderCandidateTiles[wonder] =
            getCandidateTilesForWonder(tileMap, *wonder, tilesTooCloseToSpawnLocations);
    }
    std::stable_sort(
        chosenWonders.begin(),
        chosenWonders.end(),
        [&wonderCandidateTiles](const models::ruleset::tile::Terrain* a,
                                const models::ruleset::tile::Terrain* b) {
            return wonderCandidateTiles.at(a).size() < wonderCandidateTiles.at(b).size();
        });

    for (const models::ruleset::tile::Terrain* wonder : chosenWonders) {
        std::vector<tile::Tile*> unblockedCandidates;
        const auto& candidates = wonderCandidateTiles.at(wonder);
        unblockedCandidates.reserve(candidates.size());
        for (tile::Tile* tile : candidates) {
            if (blockedTiles_.find(tile) == blockedTiles_.end()) {
                unblockedCandidates.push_back(tile);
            }
        }
        if (trySpawnOnSuitableLocation(unblockedCandidates, *wonder)) {
            spawned.push_back(wonder);
        }
    }

    // If some wonders were not able to be spawned, pull wonders from the fallback list
    if (static_cast<int>(spawned.size()) < numberToSpawn) {
        // Now we have to calculate candidate tiles for all remaining wonders
        for (const models::ruleset::tile::Terrain* wonder : allNaturalWonders) {
            wonderCandidateTiles[wonder] =
                getCandidateTilesForWonder(tileMap, *wonder, tilesTooCloseToSpawnLocations);
        }
        std::stable_sort(
            allNaturalWonders.begin(),
            allNaturalWonders.end(),
            [&wonderCandidateTiles](const models::ruleset::tile::Terrain* a,
                                    const models::ruleset::tile::Terrain* b) {
                return wonderCandidateTiles.at(a).size() < wonderCandidateTiles.at(b).size();
            });
        for (const models::ruleset::tile::Terrain* wonder : allNaturalWonders) {
            std::vector<tile::Tile*> unblockedCandidates;
            const auto& candidates = wonderCandidateTiles.at(wonder);
            unblockedCandidates.reserve(candidates.size());
            for (tile::Tile* tile : candidates) {
                if (blockedTiles_.find(tile) == blockedTiles_.end()) {
                    unblockedCandidates.push_back(tile);
                }
            }
            if (trySpawnOnSuitableLocation(unblockedCandidates, *wonder)) {
                spawned.push_back(wonder);
            }
            if (static_cast<int>(spawned.size()) >= numberToSpawn) {
                break;
            }
        }
    }

    unciv::utils::debug("Natural Wonders for this game: %s", formatTerrainList(spawned));
}

std::vector<tile::Tile*> NaturalWonderGenerator::getCandidateTilesForWonder(
    TileMap& tileMap,
    const models::ruleset::tile::Terrain& naturalWonder,
    const std::unordered_set<tile::Tile*>& tilesTooCloseToSpawnLocations) const {
    std::vector<tile::Tile*> suitableLocations;
    for (const auto& tilePtr : tileMap.values()) {
        tile::Tile& tile = *tilePtr;
        if (!tile.resource.has_value() &&
            tilesTooCloseToSpawnLocations.find(&tile) == tilesTooCloseToSpawnLocations.end() &&
            tile.lastTerrain != nullptr &&
            gdx::contains(naturalWonder.occursOn, tile.lastTerrain->name) &&
            fitsTerrainUniques(naturalWonder, tile)) {
            suitableLocations.push_back(&tile);
        }
    }
    return suitableLocations;
}

bool NaturalWonderGenerator::trySpawnOnSuitableLocation(
    const std::vector<tile::Tile*>& suitableLocations,
    const models::ruleset::tile::Terrain& wonder) {
    int minGroupSize = 1;
    int maxGroupSize = 1;
    const auto groupUniques = wonder.getMatchingUniques(
        models::ruleset::unique::UniqueType::NaturalWonderGroups);
    if (!groupUniques.empty() && groupUniques.front() != nullptr) {
        minGroupSize = getIntParam(*groupUniques.front(), 0);
        maxGroupSize = getIntParam(*groupUniques.front(), 1);
    }

    const int targetGroupSize = (minGroupSize == maxGroupSize)
        ? maxGroupSize
        : randomness.RNG.nextInt(minGroupSize, maxGroupSize + 1);

    if (!suitableLocations.empty() &&
        static_cast<int>(suitableLocations.size()) >= minGroupSize) {
        tile::Tile* location = randomness.RNG.random(suitableLocations);
        std::vector<tile::Tile*> list;
        list.reserve(static_cast<std::size_t>(std::max(targetGroupSize, 1)));
        list.push_back(location);

        while (static_cast<int>(list.size()) < targetGroupSize) {
            std::unordered_set<tile::Tile*> allNeighbors;
            for (tile::Tile* tile : list) {
                for (tile::Tile* neighbor : tile->neighbors()) {
                    if (neighbor != nullptr) {
                        allNeighbors.insert(neighbor);
                    }
                }
            }
            for (tile::Tile* existing : list) {
                allNeighbors.erase(existing);
            }

            std::vector<tile::Tile*> candidates;
            for (tile::Tile* tile : suitableLocations) {
                if (allNeighbors.find(tile) != allNeighbors.end()) {
                    candidates.push_back(tile);
                }
            }
            if (candidates.empty()) {
                break;
            }
            list.push_back(randomness.RNG.random(candidates));
        }

        if (static_cast<int>(list.size()) >= minGroupSize) {
            for (tile::Tile* tileToConvert : list) {
                placeNaturalWonder(wonder, *tileToConvert);
                // Add all tiles within a certain distance to a blacklist so natural wonders do not cluster
                if (tileToConvert->tileMap != nullptr) {
                    const int blockDistance =
                        tileToConvert->tileMap->mapParameters.mapSize.height / 5;
                    tileToConvert->forEachTileInDistance(
                        blockDistance,
                        [this](tile::Tile& tile) { blockedTiles_.insert(&tile); });
                }
            }

            unciv::utils::debug("Natural Wonder %s @%s", wonder.name, location->position);

            return true;
        }
    }

    unciv::utils::debug("No suitable location for %s", wonder.name);
    return false;
}

void NaturalWonderGenerator::placeNaturalWonder(const models::ruleset::tile::Terrain& wonder,
                                                tile::Tile& location) {
    location.naturalWonder = wonder.name;
    const models::ruleset::tile::Terrain* turnsIntoObject =
        (location.ruleset != nullptr && wonder.turnsInto.has_value())
            ? location.ruleset->terrains.getPtr(*wonder.turnsInto)
            : nullptr;
    if (turnsIntoObject != nullptr) {
        clearTile(location);
        location.setBaseTerrain(*turnsIntoObject);
    } else {
        clearTile(location, wonder.occursOn);
    }

    const auto conversionUniques = wonder.getMatchingUniques(
        models::ruleset::unique::UniqueType::NaturalWonderConvertNeighbors,
        models::ruleset::unique::GameContext::ignoreConditionalsContext());
    if (conversionUniques.empty()) {
        return;
    }

    for (tile::Tile* tilePtr : location.neighbors()) {
        if (tilePtr == nullptr) {
            continue;
        }
        tile::Tile& tile = *tilePtr;
        models::ruleset::unique::GameContext::Params ctxParams{};
        ctxParams.tile = &tile;
        const models::ruleset::unique::GameContext state(ctxParams);

        for (const models::ruleset::unique::Unique* unique : conversionUniques) {
            if (unique == nullptr || !unique->conditionalsApply(state)) {
                continue;
            }
            if (unique->params.empty()) {
                continue;
            }
            const std::string& convertTo = unique->params[0];
            if (tile.baseTerrain == convertTo || gdx::contains(tile.terrainFeatures, convertTo)) {
                continue;
            }
            const models::ruleset::tile::Terrain* convertToTerrain =
                (location.ruleset != nullptr) ? location.ruleset->terrains.getPtr(convertTo)
                                              : nullptr;
            if (convertToTerrain == nullptr) {
                continue;
            }
            if (convertToTerrain->hasUnique(models::ruleset::unique::UniqueType::FreshWater) &&
                tile.isAdjacentToCoast()) {
                continue;
            }
            if (convertToTerrain->type == models::ruleset::tile::TerrainType::TerrainFeature &&
                !gdx::contains(convertToTerrain->occursOn, tile.baseTerrain)) {
                continue;
            }
            if (convertToTerrain->hasUnique(models::ruleset::unique::UniqueType::CoastalWater)) {
                removeLakesNextToFutureCoast(tile, *convertToTerrain);
            }
            if (models::ruleset::tile::TerrainTypeUtil::isBaseTerrain(convertToTerrain->type)) {
                clearTile(tile);
                tile.setBaseTerrain(*convertToTerrain);
            }
            if (convertToTerrain->type == models::ruleset::tile::TerrainType::TerrainFeature) {
                clearTile(tile, tile.terrainFeatures);
                tile.addTerrainFeature(convertTo);
            }
        }
    }
}

bool NaturalWonderGenerator::fitsTerrainUniques(
    const models::ruleset::tile::Terrain& naturalWonderOrTerrainFeature,
    const tile::Tile& tile) {
    const bool continentsRelevant =
        naturalWonderOrTerrainFeature.hasUnique(
            models::ruleset::unique::UniqueType::NaturalWonderLargerLandmass) ||
        naturalWonderOrTerrainFeature.hasUnique(
            models::ruleset::unique::UniqueType::NaturalWonderSmallerLandmass);

    static const std::vector<int> kEmptyContinents;
    const std::vector<int>& sortedContinents =
        (continentsRelevant && tile.tileMap != nullptr)
            ? tile.tileMap->continentsSortedBySize
            : kEmptyContinents;

    for (const models::ruleset::unique::Unique& unique :
         naturalWonderOrTerrainFeature.uniqueObjects()) {
        if (!unique.type.has_value()) {
            continue;
        }
        switch (*unique.type) {
            case models::ruleset::unique::UniqueType::NaturalWonderNeighborCount: {
                int count = 0;
                for (const tile::Tile* neighbor : tile.neighbors()) {
                    if (neighbor != nullptr && matchesWonderFilter(*neighbor, unique.params.at(1))) {
                        ++count;
                    }
                }
                if (count != getIntParam(unique, 0)) {
                    return false;
                }
                break;
            }
            case models::ruleset::unique::UniqueType::NaturalWonderNeighborsRange: {
                int count = 0;
                for (const tile::Tile* neighbor : tile.neighbors()) {
                    if (neighbor != nullptr && matchesWonderFilter(*neighbor, unique.params.at(2))) {
                        ++count;
                    }
                }
                const int minCount = getIntParam(unique, 0);
                const int maxCount = getIntParam(unique, 1);
                if (count < minCount || count > maxCount) {
                    return false;
                }
                break;
            }
            case models::ruleset::unique::UniqueType::NaturalWonderSmallerLandmass: {
                const int takeCount = getIntParam(unique, 0);
                const std::size_t limit = std::min(
                    static_cast<std::size_t>(std::max(0, takeCount)),
                    sortedContinents.size());
                const int continent = tile.getContinent();
                const bool inLargest = std::find(
                    sortedContinents.begin(),
                    sortedContinents.begin() + static_cast<std::ptrdiff_t>(limit),
                    continent) != (sortedContinents.begin() + static_cast<std::ptrdiff_t>(limit));
                if (inLargest) {
                    return false;
                }
                break;
            }
            case models::ruleset::unique::UniqueType::NaturalWonderLargerLandmass: {
                const int takeCount = getIntParam(unique, 0);
                const std::size_t limit = std::min(
                    static_cast<std::size_t>(std::max(0, takeCount)),
                    sortedContinents.size());
                const int continent = tile.getContinent();
                const bool inLargest = std::find(
                    sortedContinents.begin(),
                    sortedContinents.begin() + static_cast<std::ptrdiff_t>(limit),
                    continent) != (sortedContinents.begin() + static_cast<std::ptrdiff_t>(limit));
                if (!inLargest) {
                    return false;
                }
                break;
            }
            case models::ruleset::unique::UniqueType::NaturalWonderLatitude: {
                const float maxLatitude = static_cast<float>(
                    tile.tileMap != nullptr ? tile.tileMap->maxLatitude() : 0);
                const float lower = maxLatitude * static_cast<float>(getIntParam(unique, 0)) * 0.01f;
                const float upper = maxLatitude * static_cast<float>(getIntParam(unique, 1)) * 0.01f;
                const float absLat = std::abs(static_cast<float>(tile.latitude()));
                if (absLat < lower || absLat > upper) {
                    return false;
                }
                break;
            }
            default:
                break;
        }
    }
    return true;
}

int NaturalWonderGenerator::getIntParam(const models::ruleset::unique::Unique& unique, int index) {
    return std::stoi(unique.params.at(static_cast<std::size_t>(index)));
}

void NaturalWonderGenerator::removeLakesNextToFutureCoast(
    tile::Tile& tile,
    const models::ruleset::tile::Terrain& coastTerrain) {
    std::unordered_set<tile::Tile*> futureCoastTiles;
    std::vector<tile::Tile*> tilesToCheck;
    futureCoastTiles.insert(&tile);
    tilesToCheck.push_back(&tile);

    std::size_t index = 0;
    while (index < tilesToCheck.size()) {
        tile::Tile* current = tilesToCheck[index++];
        for (tile::Tile* neighbor : current->neighbors()) {
            if (neighbor == nullptr) {
                continue;
            }
            if (!neighbor->getBaseTerrain().hasUnique(
                    models::ruleset::unique::UniqueType::FreshWater)) {
                continue;
            }
            if (futureCoastTiles.insert(neighbor).second) {
                tilesToCheck.push_back(neighbor);
            }
        }
    }

    // Convert all adjacent lakes (excluding the original tile itself, which is converted by the caller)
    for (std::size_t i = 1; i < tilesToCheck.size(); ++i) {
        tile::Tile* lake = tilesToCheck[i];
        clearTile(*lake);
        lake->setBaseTerrain(coastTerrain);
    }
    for (tile::Tile* futureCoast : tilesToCheck) {
        for (tile::Tile* neighbor : futureCoast->neighbors()) {
            if (neighbor != nullptr) {
                futureCoast->setConnectedByRiver(*neighbor, false);
            }
        }
    }
}

bool NaturalWonderGenerator::matchesWonderFilter(const tile::Tile& tile, std::string_view filter) {
    if (filter == "Elevated") {
        return tile.getBaseTerrain().isMountain() || tile.isHill();
    }
    if (filter == "Water") {
        return tile.isWater;
    }
    if (filter == "Land") {
        return tile.isLand;
    }
    if (filter == kConstHill) {
        return tile.isHill();
    }
    if (tile.naturalWonder.has_value() && *tile.naturalWonder == filter) {
        return true;
    }
    if (tile.lastTerrain != nullptr && tile.lastTerrain->name == filter) {
        return true;
    }
    return tile.baseTerrain == filter;
}

void NaturalWonderGenerator::clearTile(tile::Tile& tile,
                                       const std::vector<std::string>& exceptFeatures) {
    if (!tile.terrainFeatures.empty() && exceptFeatures != tile.terrainFeatures) {
        std::vector<std::string> retained;
        retained.reserve(tile.terrainFeatures.size());
        for (const std::string& feature : tile.terrainFeatures) {
            if (gdx::contains(exceptFeatures, feature)) {
                retained.push_back(feature);
            }
        }
        tile.setTerrainFeatures(std::move(retained));
    }
    tile.clearTileResource();
    tile.removeImprovement();
    tile.setTerrainTransients();
}

} // namespace unciv::logic::map::mapgenerator
