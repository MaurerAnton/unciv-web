#include "unciv/logic/map/mapgenerator/resourceplacement/MapRegionResources.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/StartNormalizer.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace unciv::logic::map::mapgenerator::resourceplacement {

namespace {

mapregions::ImpactType impactTypeForResource(models::ruleset::tile::ResourceType type) noexcept {
    switch (type) {
        case models::ruleset::tile::ResourceType::Strategic:
            return mapregions::ImpactType::Strategic;
        case models::ruleset::tile::ResourceType::Bonus:
            return mapregions::ImpactType::Bonus;
        case models::ruleset::tile::ResourceType::Luxury:
            return mapregions::ImpactType::Luxury;
    }
    return mapregions::ImpactType::Bonus;
}

float parseFloatParam(std::string_view param) {
    const auto parsed = gdx::str::toFloatOrNull(param);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "Expected float unique parameter in MapRegionResources, got: " + std::string(param));
    }
    return *parsed;
}

int parseIntParam(std::string_view param) {
    const auto parsed = gdx::str::toIntOrNull(param);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "Expected int unique parameter in MapRegionResources, got: " + std::string(param));
    }
    return *parsed;
}

} // namespace

std::unordered_map<const models::ruleset::tile::TileResource*, int>
MapRegionResources::placeResourcesInTiles(
    mapregions::TileDataMap& tileData,
    int frequency,
    const std::vector<tile::Tile*>& tileList,
    const std::vector<const models::ruleset::tile::TileResource*>& resourceOptions,
    int baseImpact,
    int randomImpact,
    bool majorDeposit) {
    if (tileList.empty() || resourceOptions.empty()) {
        return {};
    }
    if (frequency == 0) {
        return {};
    }

    const models::ruleset::tile::TileResource* firstOption = nullptr;
    for (const models::ruleset::tile::TileResource* option : resourceOptions) {
        if (option != nullptr) {
            firstOption = option;
            break;
        }
    }
    if (firstOption == nullptr) {
        return {};
    }

    const mapregions::ImpactType impactType = impactTypeForResource(firstOption->resourceType);

    models::ruleset::unique::GameContext::Params condParams{};
    condParams.attackedTile = tileList.front();
    const models::ruleset::unique::GameContext conditionalTerrain(condParams);

    std::unordered_map<const models::ruleset::tile::TileResource*, float> weightings;
    weightings.reserve(resourceOptions.size());
    for (const models::ruleset::tile::TileResource* res : resourceOptions) {
        if (res == nullptr) {
            continue;
        }
        const auto matching = res->getMatchingUniques(
            models::ruleset::unique::UniqueType::ResourceWeighting, conditionalTerrain);
        const models::ruleset::unique::Unique* unique =
            matching.empty() ? nullptr : matching.front();
        const float weight = (unique != nullptr) ? parseFloatParam(unique->params.at(0)) : 1.0f;
        weightings[res] = weight;
    }

    const int amountToPlace = (static_cast<int>(tileList.size()) / frequency) + 1;
    int amountPlaced = 0;

    std::unordered_map<const models::ruleset::tile::TileResource*, int> detailedPlaced;
    detailedPlaced.reserve(resourceOptions.size());
    for (const models::ruleset::tile::TileResource* res : resourceOptions) {
        if (res != nullptr) {
            detailedPlaced[res] = 0;
        }
    }

    std::vector<tile::Tile*> fallbackTiles;

    // First pass - avoid impacts entirely
    for (tile::Tile* tile : tileList) {
        if (tile == nullptr || tile->resource.has_value()) {
            continue;
        }
        std::vector<const models::ruleset::tile::TileResource*> possibleResourcesForTile;
        for (const models::ruleset::tile::TileResource* res : resourceOptions) {
            if (res != nullptr && res->generatesNaturallyOn(*tile)) {
                possibleResourcesForTile.push_back(res);
            }
        }
        if (possibleResourcesForTile.empty()) {
            continue;
        }

        const mapregions::MapGenTileData* data = tileData[tile];
        if (data == nullptr) {
            throw std::runtime_error(
                "Missing MapGenTileData for tile in MapRegionResources::placeResourcesInTiles");
        }

        if (data->impacts.find(impactType) != data->impacts.end()) {
            fallbackTiles.push_back(tile); // Taken but might be a viable fallback tile
        } else {
            models::ruleset::unique::GameContext::Params tileCtxParams{};
            tileCtxParams.tile = tile;
            gdx::Random rng = models::ruleset::unique::GameContext(tileCtxParams)
                                  .stateBasedRandom("MapRegionResources.placeResourcesInTiles");
            // Add a resource to the tile
            const models::ruleset::tile::TileResource* resourceToPlace = utils::randomWeighted(
                possibleResourcesForTile,
                rng,
                [&weightings](const models::ruleset::tile::TileResource* res) -> float {
                    const auto it = weightings.find(res);
                    return it != weightings.end() ? it->second : 0.0f;
                });
            tile->setTileResource(*resourceToPlace, majorDeposit);
            tileData.placeImpact(impactType, *tile, baseImpact + rng.nextInt(randomImpact + 1));
            ++amountPlaced;
            detailedPlaced[resourceToPlace] = detailedPlaced.at(resourceToPlace) + 1;
            if (amountPlaced >= amountToPlace) {
                return detailedPlaced;
            }
        }
    }

    // Second pass - place on least impacted tiles
    while (amountPlaced < amountToPlace && !fallbackTiles.empty()) {
        // Re-scan every pass since new impacts are made with every placement
        std::size_t bestIndex = 0;
        const mapregions::MapGenTileData* firstData = tileData[fallbackTiles[0]];
        if (firstData == nullptr) {
            throw std::runtime_error(
                "Missing MapGenTileData for fallback tile in MapRegionResources::placeResourcesInTiles");
        }
        int bestImpact = firstData->impacts.at(impactType);
        for (std::size_t i = 1; i < fallbackTiles.size(); ++i) {
            const mapregions::MapGenTileData* candidateData = tileData[fallbackTiles[i]];
            if (candidateData == nullptr) {
                throw std::runtime_error(
                    "Missing MapGenTileData for fallback tile in MapRegionResources::placeResourcesInTiles");
            }
            const int candidateImpact = candidateData->impacts.at(impactType);
            if (candidateImpact < bestImpact) {
                bestImpact = candidateImpact;
                bestIndex = i;
            }
        }

        tile::Tile* bestTile = fallbackTiles[bestIndex];
        fallbackTiles.erase(fallbackTiles.begin() + static_cast<std::ptrdiff_t>(bestIndex));

        models::ruleset::unique::GameContext::Params tileCtxParams{};
        tileCtxParams.tile = bestTile;
        gdx::Random rng = models::ruleset::unique::GameContext(tileCtxParams)
                              .stateBasedRandom("MapRegionResources.placeResourcesInTiles");

        std::vector<const models::ruleset::tile::TileResource*> possibleResourcesForTile;
        for (const models::ruleset::tile::TileResource* res : resourceOptions) {
            if (res != nullptr && res->generatesNaturallyOn(*bestTile)) {
                possibleResourcesForTile.push_back(res);
            }
        }
        if (possibleResourcesForTile.empty()) {
            continue;
        }

        const models::ruleset::tile::TileResource* resourceToPlace = utils::randomWeighted(
            possibleResourcesForTile,
            rng,
            [&weightings](const models::ruleset::tile::TileResource* res) -> float {
                const auto it = weightings.find(res);
                return it != weightings.end() ? it->second : 0.0f;
            });
        bestTile->setTileResource(*resourceToPlace, majorDeposit);
        tileData.placeImpact(impactType, *bestTile, baseImpact + rng.nextInt(randomImpact + 1));
        ++amountPlaced;
        detailedPlaced[resourceToPlace] = detailedPlaced.at(resourceToPlace) + 1;
    }

    return detailedPlaced;
}

int MapRegionResources::tryAddingResourceToTiles(
    mapregions::TileDataMap& tileData,
    const models::ruleset::tile::TileResource& resource,
    int amount,
    const std::vector<tile::Tile*>& tiles,
    float ratio,
    bool respectImpacts,
    int baseImpact,
    int randomImpact,
    bool majorDeposit) {
    if (amount <= 0) {
        return 0;
    }

    int amountAdded = 0;
    float ratioProgress = 1.0f;
    const mapregions::ImpactType impactType = impactTypeForResource(resource.resourceType);

    for (tile::Tile* tile : tiles) {
        if (tile == nullptr) {
            continue;
        }
        if (!tile->resource.has_value() && resource.generatesNaturallyOn(*tile)) {
            bool canPlaceHere = (ratioProgress >= 1.0f);
            if (canPlaceHere && respectImpacts) {
                const mapregions::MapGenTileData* data = tileData[tile];
                if (data == nullptr) {
                    throw std::runtime_error(
                        "Missing MapGenTileData for tile in MapRegionResources::tryAddingResourceToTiles");
                }
                if (data->impacts.find(impactType) != data->impacts.end()) {
                    canPlaceHere = false;
                }
            }

            if (canPlaceHere) {
                tile->setTileResource(resource, majorDeposit);
                ratioProgress -= 1.0f;
                ++amountAdded;
                if (baseImpact + randomImpact >= 0) {
                    models::ruleset::unique::GameContext::Params ctxParams{};
                    ctxParams.tile = tile;
                    gdx::Random rng =
                        models::ruleset::unique::GameContext(ctxParams)
                            .stateBasedRandom("MapRegionResources.tryAddingResourceToTiles");
                    tileData.placeImpact(
                        impactType, *tile, baseImpact + rng.nextInt(randomImpact + 1));
                }
                if (amountAdded >= amount) {
                    break;
                }
            }
            ratioProgress += ratio;
        }
    }

    return amountAdded;
}

std::unordered_map<const models::ruleset::tile::TileResource*, int>
MapRegionResources::placeMajorDeposits(mapregions::TileDataMap& tileData,
                                       const models::ruleset::Ruleset& ruleset,
                                       const std::vector<tile::Tile*>& tileList,
                                       const models::ruleset::tile::Terrain& terrain,
                                       bool fallbackWeightings,
                                       int baseImpact,
                                       int randomImpact) {
    if (tileList.empty()) {
        return {};
    }

    int frequency = 25;
    if (terrain.hasUnique(models::ruleset::unique::UniqueType::MajorStrategicFrequency)) {
        const auto uniques = terrain.getMatchingUniques(
            models::ruleset::unique::UniqueType::MajorStrategicFrequency);
        if (!uniques.empty() && uniques.front() != nullptr) {
            frequency = parseIntParam(uniques.front()->params.at(0));
        }
    }

    const models::ruleset::unique::Unique terrainRule = mapregions::getTerrainRule(terrain, ruleset);
    std::vector<const models::ruleset::tile::TileResource*> resourceOptions;
    for (const auto& [resName, resource] : ruleset.tileResources) {
        (void)resName;
        if (resource.resourceType != models::ruleset::tile::ResourceType::Strategic) {
            continue;
        }
        const bool matchesFallback =
            fallbackWeightings && gdx::contains(resource.terrainsCanBeFoundOn, terrain.name);
        bool matchesRule = false;
        if (!matchesFallback) {
            const auto& uniques = resource.uniqueObjects();
            matchesRule = std::any_of(
                uniques.begin(),
                uniques.end(),
                [&terrainRule](const models::ruleset::unique::Unique& unique) {
                    return mapregions::anonymizeUnique(unique).text == terrainRule.text;
                });
        }
        if (matchesFallback || matchesRule) {
            resourceOptions.push_back(&resource);
        }
    }

    if (!resourceOptions.empty()) {
        return placeResourcesInTiles(
            tileData, frequency, tileList, resourceOptions, baseImpact, randomImpact, true);
    }
    return {};
}

void MapRegionResources::registerRuntimeHooks() {
    auto hooks = mapregions::StartNormalizer::getRuntimeHooks();
    bool changed = false;
    if (!hooks.tryAddingResourceToTiles) {
        hooks.tryAddingResourceToTiles = &MapRegionResources::tryAddingResourceToTiles;
        changed = true;
    }
    if (!hooks.placeResourcesInTiles) {
        hooks.placeResourcesInTiles = &MapRegionResources::placeResourcesInTiles;
        changed = true;
    }
    if (changed) {
        mapregions::StartNormalizer::setRuntimeHooks(std::move(hooks));
    }
}

} // namespace unciv::logic::map::mapgenerator::resourceplacement
