#include "unciv/logic/map/mapgenerator/mapregions/StartNormalizer.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace unciv::logic::map::mapgenerator::mapregions {

namespace {

constexpr std::string_view kConstFreshWater = "Fresh water";

std::mutex& startNormalizerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

StartNormalizer::RuntimeHooks& startNormalizerHooksSlot() {
    static StartNormalizer::RuntimeHooks hooks;
    return hooks;
}

StartNormalizer::RuntimeHooks currentStartNormalizerHooks() {
    std::lock_guard<std::mutex> lock(startNormalizerHooksMutex());
    return startNormalizerHooksSlot();
}

ImpactType impactTypeForResource(models::ruleset::tile::ResourceType resourceType) noexcept {
    switch (resourceType) {
        case models::ruleset::tile::ResourceType::Luxury:
            return ImpactType::Luxury;
        case models::ruleset::tile::ResourceType::Strategic:
            return ImpactType::Strategic;
        case models::ruleset::tile::ResourceType::Bonus:
            return ImpactType::Bonus;
    }
    return ImpactType::Bonus;
}

// Standalone faithful mirror of MapRegionResources.tryAddingResourceToTiles used when
// StartNormalizer::RuntimeHooks::tryAddingResourceToTiles is not registered.
int defaultTryAddingResourceToTiles(TileDataMap& tileData,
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
    const ImpactType impactType = impactTypeForResource(resource.resourceType);

    for (tile::Tile* tile : tiles) {
        if (tile == nullptr) {
            continue;
        }
        if (!tile->resource.has_value() && resource.generatesNaturallyOn(*tile)) {
            const MapGenTileData* data = tileData[tile];
            const bool blockedByImpact =
                respectImpacts && data != nullptr &&
                data->impacts.find(impactType) != data->impacts.end();
            if (ratioProgress >= 1.0f && !blockedByImpact) {
                tile->setTileResource(resource, majorDeposit);
                ratioProgress -= 1.0f;
                ++amountAdded;
                if (baseImpact + randomImpact >= 0) {
                    models::ruleset::unique::GameContext::Params ctxParams{};
                    ctxParams.tile = tile;
                    gdx::Random rng = models::ruleset::unique::GameContext(ctxParams)
                                          .stateBasedRandom("MapRegionResources.tryAddingResourceToTiles");
                    tileData.placeImpact(impactType, *tile, baseImpact + rng.nextInt(randomImpact + 1));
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

// Standalone faithful mirror of MapRegionResources.placeResourcesInTiles used when
// StartNormalizer::RuntimeHooks::placeResourcesInTiles is not registered.
std::unordered_map<const models::ruleset::tile::TileResource*, int> defaultPlaceResourcesInTiles(
    TileDataMap& tileData,
    int frequency,
    const std::vector<tile::Tile*>& tileList,
    const std::vector<const models::ruleset::tile::TileResource*>& resourceOptions,
    int baseImpact,
    int randomImpact,
    bool majorDeposit) {
    if (tileList.empty() || resourceOptions.empty() || frequency == 0) {
        return {};
    }

    const ImpactType impactType = impactTypeForResource(resourceOptions.front()->resourceType);
    models::ruleset::unique::GameContext::Params condParams{};
    condParams.attackedTile = tileList.front();
    const models::ruleset::unique::GameContext conditionalTerrain(condParams);

    std::unordered_map<const models::ruleset::tile::TileResource*, float> weightings;
    weightings.reserve(resourceOptions.size());
    for (const models::ruleset::tile::TileResource* res : resourceOptions) {
        if (res == nullptr) {
            continue;
        }
        const auto uniques = res->getMatchingUniques(
            models::ruleset::unique::UniqueType::ResourceWeighting, conditionalTerrain);
        const float weight =
            (!uniques.empty() && uniques.front() != nullptr && !uniques.front()->params.empty())
                ? gdx::str::toFloatOrNull(uniques.front()->params[0]).value_or(1.0f)
                : 1.0f;
        weightings[res] = weight;
    }

    const int amountToPlace = (static_cast<int>(tileList.size()) / frequency) + 1;
    int amountPlaced = 0;
    std::unordered_map<const models::ruleset::tile::TileResource*, int> detailedPlaced;
    for (const models::ruleset::tile::TileResource* res : resourceOptions) {
        detailedPlaced[res] = 0;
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

        const MapGenTileData* data = tileData[tile];
        if (data != nullptr && data->impacts.find(impactType) != data->impacts.end()) {
            fallbackTiles.push_back(tile); // Taken but might be a viable fallback tile
        } else {
            models::ruleset::unique::GameContext::Params tileCtxParams{};
            tileCtxParams.tile = tile;
            gdx::Random rng = models::ruleset::unique::GameContext(tileCtxParams)
                                  .stateBasedRandom("MapRegionResources.placeResourcesInTiles");
            const models::ruleset::tile::TileResource* resourceToPlace =
                utils::randomWeighted(
                    possibleResourcesForTile,
                    rng,
                    [&weightings](const models::ruleset::tile::TileResource* res) -> float {
                        const auto it = weightings.find(res);
                        return it != weightings.end() ? it->second : 0.0f;
                    });
            tile->setTileResource(*resourceToPlace, majorDeposit);
            tileData.placeImpact(impactType, *tile, baseImpact + rng.nextInt(randomImpact + 1));
            ++amountPlaced;
            detailedPlaced[resourceToPlace] = detailedPlaced[resourceToPlace] + 1;
            if (amountPlaced >= amountToPlace) {
                return detailedPlaced;
            }
        }
    }

    // Second pass - place on least impacted tiles
    while (amountPlaced < amountToPlace && !fallbackTiles.empty()) {
        std::size_t bestIndex = 0;
        int bestImpact = tileData[fallbackTiles[0]]->impacts.at(impactType);
        for (std::size_t i = 1; i < fallbackTiles.size(); ++i) {
            const int imp = tileData[fallbackTiles[i]]->impacts.at(impactType);
            if (imp < bestImpact) {
                bestImpact = imp;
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
        const models::ruleset::tile::TileResource* resourceToPlace =
            utils::randomWeighted(
                possibleResourcesForTile,
                rng,
                [&weightings](const models::ruleset::tile::TileResource* res) -> float {
                    const auto it = weightings.find(res);
                    return it != weightings.end() ? it->second : 0.0f;
                });
        bestTile->setTileResource(*resourceToPlace, majorDeposit);
        tileData.placeImpact(impactType, *bestTile, baseImpact + rng.nextInt(randomImpact + 1));
        ++amountPlaced;
        detailedPlaced[resourceToPlace] = detailedPlaced[resourceToPlace] + 1;
    }

    return detailedPlaced;
}

int invokeTryAddingResourceToTiles(TileDataMap& tileData,
                                   const models::ruleset::tile::TileResource& resource,
                                   int amount,
                                   const std::vector<tile::Tile*>& tiles,
                                   float ratio = 1.0f,
                                   bool respectImpacts = false,
                                   int baseImpact = -1,
                                   int randomImpact = 0,
                                   bool majorDeposit = false) {
    const StartNormalizer::RuntimeHooks hooks = currentStartNormalizerHooks();
    if (hooks.tryAddingResourceToTiles) {
        return hooks.tryAddingResourceToTiles(
            tileData, resource, amount, tiles, ratio, respectImpacts, baseImpact, randomImpact,
            majorDeposit);
    }
    return defaultTryAddingResourceToTiles(
        tileData, resource, amount, tiles, ratio, respectImpacts, baseImpact, randomImpact,
        majorDeposit);
}

std::unordered_map<const models::ruleset::tile::TileResource*, int> invokePlaceResourcesInTiles(
    TileDataMap& tileData,
    int frequency,
    const std::vector<tile::Tile*>& tileList,
    const std::vector<const models::ruleset::tile::TileResource*>& resourceOptions,
    int baseImpact = 0,
    int randomImpact = 0,
    bool majorDeposit = false) {
    const StartNormalizer::RuntimeHooks hooks = currentStartNormalizerHooks();
    if (hooks.placeResourcesInTiles) {
        return hooks.placeResourcesInTiles(
            tileData, frequency, tileList, resourceOptions, baseImpact, randomImpact, majorDeposit);
    }
    return defaultPlaceResourcesInTiles(
        tileData, frequency, tileList, resourceOptions, baseImpact, randomImpact, majorDeposit);
}

} // namespace

void StartNormalizer::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(startNormalizerHooksMutex());
    startNormalizerHooksSlot() = std::move(hooks);
}

StartNormalizer::RuntimeHooks StartNormalizer::getRuntimeHooks() {
    return currentStartNormalizerHooks();
}

void StartNormalizer::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(startNormalizerHooksMutex());
    startNormalizerHooksSlot() = RuntimeHooks{};
}

void StartNormalizer::normalizeStart(tile::Tile& startTile,
                                     TileMap& tileMap,
                                     TileDataMap& tileData,
                                     const models::ruleset::Ruleset& ruleset,
                                     bool isMinorCiv) {
    // Remove ice-like features adjacent to start
    for (tile::Tile* tile : startTile.neighbors()) {
        if (tile == nullptr) {
            continue;
        }
        std::optional<std::string> lastImpassableFeatureName;
        for (auto it = tile->terrainFeatureObjects.rbegin();
             it != tile->terrainFeatureObjects.rend();
             ++it) {
            if (*it != nullptr && (*it)->impassable) {
                lastImpassableFeatureName = (*it)->name;
                break;
            }
        }
        if (lastImpassableFeatureName.has_value()) {
            tile->removeTerrainFeature(*lastImpassableFeatureName);
        }
    }

    if (!isMinorCiv && tileMap.mapParameters.getStrategicBalance()) {
        placeStrategicBalanceResources(startTile, ruleset, tileData);
    }

    normalizeProduction(startTile, isMinorCiv, ruleset, tileData);

    const int foodBonusesNeeded = calculateFoodBonusesNeeded(startTile, isMinorCiv, ruleset, tileMap);
    placeFoodBonuses(isMinorCiv, startTile, ruleset, foodBonusesNeeded);

    // Minor civs are done, go on with grassiness checks for major civs
    if (isMinorCiv) {
        return;
    }

    addProductionBonuses(startTile, ruleset);
}

void StartNormalizer::normalizeProduction(tile::Tile& startTile,
                                          bool isMinorCiv,
                                          const models::ruleset::Ruleset& ruleset,
                                          TileDataMap& tileData) {
    models::ruleset::unique::GameContext::Params ctxParams{};
    ctxParams.civInfo = startTile.getOwner();
    ctxParams.tile = &startTile;
    gdx::Random rng = models::ruleset::unique::GameContext(ctxParams)
                          .stateBasedRandom("StartNormalizer.normalizeProduction");

    // evaluate production potential
    int innerProduction = 0;
    for (tile::Tile* neighbor : startTile.neighbors()) {
        if (neighbor != nullptr) {
            innerProduction += static_cast<int>(getPotentialYield(*neighbor, models::stats::Stat::Production));
        }
    }

    int outerProduction = 0;
    for (tile::Tile* outer : startTile.getTilesAtDistance(2)) {
        if (outer != nullptr) {
            outerProduction += static_cast<int>(getPotentialYield(*outer, models::stats::Stat::Production));
        }
    }

    // for very early production we ideally want tiles that also give food
    int earlyProduction = 0;
    for (tile::Tile* ringTile : startTile.getTilesInDistanceRange(1, 2)) {
        if (ringTile != nullptr &&
            getPotentialYield(*ringTile, models::stats::Stat::Food, true) > 0.0f) {
            earlyProduction += static_cast<int>(
                getPotentialYield(*ringTile, models::stats::Stat::Production, true));
        }
    }

    // If terrible, try adding a hill to a dry flat tile
    if (innerProduction == 0 ||
        (innerProduction < 2 && outerProduction < 8) ||
        (isMinorCiv && innerProduction < 4)) {
        std::vector<tile::Tile*> hillSpots;
        for (tile::Tile* neighbor : startTile.neighbors()) {
            if (neighbor != nullptr &&
                neighbor->isLand &&
                neighbor->terrainFeatures.empty() &&
                !neighbor->isAdjacentTo(kConstFreshWater) &&
                !neighbor->isImpassible()) {
                hillSpots.push_back(neighbor);
            }
        }
        tile::Tile* hillSpot =
            hillSpots.empty()
                ? nullptr
                : hillSpots[static_cast<std::size_t>(rng.nextInt(static_cast<std::int32_t>(hillSpots.size())))];

        std::optional<std::string> hillEquivalent;
        for (const auto& [terrainKey, terrain] : ruleset.terrains) {
            (void)terrainKey;
            if (terrain.type == models::ruleset::tile::TerrainType::TerrainFeature &&
                terrain.production >= 2.0f &&
                !terrain.hasUnique(models::ruleset::unique::UniqueType::RareFeature)) {
                hillEquivalent = terrain.name;
                break;
            }
        }
        if (hillSpot != nullptr && hillEquivalent.has_value()) {
            hillSpot->addTerrainFeature(*hillEquivalent);
        }
    }

    // If bad early production, add a small strategic resource to SECOND ring (not for minors)
    if (!isMinorCiv && innerProduction < 3 && earlyProduction < 6) {
        if (ruleset.eras.empty()) {
            return;
        }
        bool hasEra = false;
        int lastEraNumber = 0;
        for (const auto& [eraKey, era] : ruleset.eras) {
            (void)eraKey;
            if (!hasEra || era.eraNumber > lastEraNumber) {
                lastEraNumber = era.eraNumber;
                hasEra = true;
            }
        }
        std::unordered_set<std::string> earlyEras;
        for (const auto& [eraKey, era] : ruleset.eras) {
            if (era.eraNumber <= lastEraNumber / 3) {
                earlyEras.insert(eraKey);
            }
        }

        std::vector<const models::ruleset::tile::TileResource*> validResources;
        for (const auto& [resKey, resource] : ruleset.tileResources) {
            (void)resKey;
            if (resource.resourceType != models::ruleset::tile::ResourceType::Strategic) {
                continue;
            }
            if (!resource.revealedBy.has_value()) {
                validResources.push_back(&resource);
            } else {
                const auto* techPtr = ruleset.technologies.getPtr(*resource.revealedBy);
                if (techPtr == nullptr || *techPtr == nullptr) {
                    throw std::runtime_error(
                        "Missing technology '" + *resource.revealedBy + "' referenced by resource '" +
                        resource.name + "'");
                }
                if (earlyEras.find((*techPtr)->era()) != earlyEras.end()) {
                    validResources.push_back(&resource);
                }
            }
        }

        gdx::Random::Default().shuffle(validResources);
        std::vector<tile::Tile*> candidateTiles = startTile.getTilesAtDistance(2);
        gdx::Random::Default().shuffle(candidateTiles);

        for (const models::ruleset::tile::TileResource* resource : validResources) {
            const int resourcesAdded = invokeTryAddingResourceToTiles(
                tileData, *resource, 1, candidateTiles, 1.0f, false, -1, 0, false);
            if (resourcesAdded > 0) {
                break;
            }
        }
    }
}

void StartNormalizer::placeStrategicBalanceResources(tile::Tile& startTile,
                                                     const models::ruleset::Ruleset& ruleset,
                                                     TileDataMap& tileData) {
    std::vector<tile::Tile*> innerCandidates = startTile.getTilesInDistanceRange(1, 2);
    gdx::Random::Default().shuffle(innerCandidates);
    std::vector<tile::Tile*> outerCandidates = startTile.getTilesAtDistance(3);
    gdx::Random::Default().shuffle(outerCandidates);

    std::vector<tile::Tile*> candidateTiles;
    candidateTiles.reserve(innerCandidates.size() + outerCandidates.size());
    candidateTiles.insert(candidateTiles.end(), innerCandidates.begin(), innerCandidates.end());
    candidateTiles.insert(candidateTiles.end(), outerCandidates.begin(), outerCandidates.end());

    for (const auto& [resKey, resource] : ruleset.tileResources) {
        (void)resKey;
        if (!resource.hasUnique(models::ruleset::unique::UniqueType::StrategicBalanceResource)) {
            continue;
        }
        if (invokeTryAddingResourceToTiles(
                tileData, resource, 1, candidateTiles, 1.0f, false, -1, 0, true) == 0) {
            // Fallback mode - force placement, even on an otherwise inappropriate terrain.
            // Do still respect water and impassible tiles!
            std::vector<tile::Tile*> resourceTiles;
            const bool waterOnly = isWaterOnlyResource(resource, ruleset);
            for (tile::Tile* candidate : candidateTiles) {
                if (candidate == nullptr || candidate->isImpassible()) {
                    continue;
                }
                if (waterOnly ? candidate->isWater : candidate->isLand) {
                    resourceTiles.push_back(candidate);
                }
            }
            invokePlaceResourcesInTiles(
                tileData,
                999,
                resourceTiles,
                std::vector<const models::ruleset::tile::TileResource*>{&resource},
                0,
                0,
                true);
        }
    }
}

void StartNormalizer::addProductionBonuses(tile::Tile& startTile,
                                           const models::ruleset::Ruleset& ruleset) {
    models::ruleset::unique::GameContext::Params ctxParams{};
    ctxParams.gameInfo = startTile.tileMap != nullptr ? startTile.tileMap->gameInfo : nullptr;
    gdx::Random rng = models::ruleset::unique::GameContext(ctxParams)
                          .stateBasedRandom("StartNormalizer.addProductionBonuses");

    const std::vector<tile::Tile*> ring12 = startTile.getTilesInDistanceRange(1, 2);
    std::vector<tile::Tile*> grassTypePlots;
    std::vector<tile::Tile*> plainsTypePlots;

    for (tile::Tile* plot : ring12) {
        if (plot == nullptr || !plot->isLand) {
            continue;
        }
        if (getPotentialYield(*plot, models::stats::Stat::Food, true) >= 2.0f &&
            getPotentialYield(*plot, models::stats::Stat::Production) == 0.0f) {
            grassTypePlots.push_back(plot);
        }
        if (getPotentialYield(*plot, models::stats::Stat::Food) >= 2.0f &&
            getPotentialYield(*plot, models::stats::Stat::Production, true) >= 1.0f) {
            plainsTypePlots.push_back(plot);
        }
    }

    int productionBonusesNeeded = 0;
    if (grassTypePlots.size() >= 9 && plainsTypePlots.empty()) {
        productionBonusesNeeded = 2;
    } else if (grassTypePlots.size() >= 6 && plainsTypePlots.size() <= 4) {
        productionBonusesNeeded = 1;
    }

    std::vector<const models::ruleset::tile::TileResource*> productionBonuses;
    for (const auto& [resKey, resource] : ruleset.tileResources) {
        (void)resKey;
        if (resource.resourceType == models::ruleset::tile::ResourceType::Bonus &&
            resource.production > 0.0f) {
            productionBonuses.push_back(&resource);
        }
    }

    if (!productionBonuses.empty()) {
        while (productionBonusesNeeded > 0 && !grassTypePlots.empty()) {
            const std::size_t idx =
                static_cast<std::size_t>(rng.nextInt(static_cast<std::int32_t>(grassTypePlots.size())));
            tile::Tile* plot = grassTypePlots[idx];
            grassTypePlots.erase(grassTypePlots.begin() + static_cast<std::ptrdiff_t>(idx));

            if (plot->getTileResource() != nullptr) {
                continue;
            }

            std::vector<const models::ruleset::tile::TileResource*> naturalBonuses;
            for (const models::ruleset::tile::TileResource* res : productionBonuses) {
                if (res->generatesNaturallyOn(*plot)) {
                    naturalBonuses.push_back(res);
                }
            }
            if (!naturalBonuses.empty()) {
                const models::ruleset::tile::TileResource* bonusToPlace =
                    naturalBonuses[static_cast<std::size_t>(
                        rng.nextInt(static_cast<std::int32_t>(naturalBonuses.size())))];
                plot->setTileResourceObject(bonusToPlace);
                --productionBonusesNeeded;
            }
        }
    }
}

int StartNormalizer::calculateFoodBonusesNeeded(tile::Tile& startTile,
                                                bool minorCiv,
                                                const models::ruleset::Ruleset& ruleset,
                                                const TileMap& tileMap) {
    // evaluate food situation
    // Food^2/4 because excess food is really good and lets us work other tiles or run specialists!
    // 2F is worth 1, 3F is worth 2, 4F is worth 4, 5F is worth 6 and so on
    int innerFood = 0;
    int innerNativeTwoFood = 0;
    for (tile::Tile* neighbor : startTile.neighbors()) {
        if (neighbor == nullptr) {
            continue;
        }
        const float potentialFood = getPotentialYield(*neighbor, models::stats::Stat::Food);
        innerFood += static_cast<int>(std::pow(potentialFood, 2.0f) / 4.0f);
        if (getPotentialYield(*neighbor, models::stats::Stat::Food, true) >= 2.0f) {
            ++innerNativeTwoFood;
        }
    }

    int outerFood = 0;
    int outerNativeTwoFood = 0;
    for (tile::Tile* outer : startTile.getTilesAtDistance(2)) {
        if (outer == nullptr) {
            continue;
        }
        const float potentialFood = getPotentialYield(*outer, models::stats::Stat::Food);
        outerFood += static_cast<int>(std::pow(potentialFood, 2.0f) / 4.0f);
        if (getPotentialYield(*outer, models::stats::Stat::Food, true) >= 2.0f) {
            ++outerNativeTwoFood;
        }
    }

    const int totalFood = innerFood + outerFood;
    const int totalNativeTwoFood = innerNativeTwoFood + outerNativeTwoFood;

    // Determine number of needed bonuses. Different weightings for minor and major civs.
    int bonusesNeeded = 0;
    if (minorCiv) {
        // From 2 to 0
        if (totalFood < 12 || innerFood < 4) {
            bonusesNeeded = 2;
        } else if (totalFood < 16 || innerFood < 9) {
            bonusesNeeded = 1;
        } else {
            bonusesNeeded = 0;
        }
    } else {
        // From 5 to 0
        if (innerFood == 0 && totalFood < 4) {
            bonusesNeeded = 5;
        } else if (totalFood < 6) {
            bonusesNeeded = 4;
        } else if (totalFood < 8 || (totalFood < 12 && innerFood < 5)) {
            bonusesNeeded = 3;
        } else if ((totalFood < 17 && innerFood < 9) || totalNativeTwoFood < 2) {
            bonusesNeeded = 2;
        } else if ((totalFood < 24 && innerFood < 11) ||
                   totalNativeTwoFood == 2 ||
                   innerNativeTwoFood == 0 ||
                   totalFood < 20) {
            bonusesNeeded = 1;
        } else {
            bonusesNeeded = 0;
        }
    }

    if (tileMap.mapParameters.getLegendaryStart()) {
        bonusesNeeded += 2;
    }

    // Attempt to place one grassland at a plains-only spot (not for minors)
    if (!minorCiv && bonusesNeeded < 3 && totalNativeTwoFood == 0) {
        std::optional<std::string> twoFoodTerrain;
        for (const auto& [terrainKey, terrain] : ruleset.terrains) {
            (void)terrainKey;
            if (terrain.type == models::ruleset::tile::TerrainType::Land && terrain.food >= 2.0f) {
                twoFoodTerrain = terrain.name;
                break;
            }
        }

        std::vector<tile::Tile*> candidateInnerSpots;
        for (tile::Tile* neighbor : startTile.neighbors()) {
            if (neighbor != nullptr &&
                neighbor->isLand &&
                !neighbor->isImpassible() &&
                neighbor->terrainFeatures.empty() &&
                !neighbor->resource.has_value()) {
                candidateInnerSpots.push_back(neighbor);
            }
        }
        std::vector<tile::Tile*> candidateOuterSpots;
        for (tile::Tile* outer : startTile.getTilesAtDistance(2)) {
            if (outer != nullptr &&
                outer->isLand &&
                !outer->isImpassible() &&
                outer->terrainFeatures.empty() &&
                !outer->resource.has_value()) {
                candidateOuterSpots.push_back(outer);
            }
        }

        gdx::Random::Default().shuffle(candidateInnerSpots);
        tile::Tile* spot = !candidateInnerSpots.empty() ? candidateInnerSpots.front() : nullptr;
        if (spot == nullptr) {
            gdx::Random::Default().shuffle(candidateOuterSpots);
            if (!candidateOuterSpots.empty()) {
                spot = candidateOuterSpots.front();
            }
        }

        if (twoFoodTerrain.has_value() && spot != nullptr) {
            spot->baseTerrain = *twoFoodTerrain;
        } else {
            bonusesNeeded = 3; // Irredeemable plains situation
        }
    }

    return bonusesNeeded;
}

void StartNormalizer::placeFoodBonuses(bool minorCiv,
                                       tile::Tile& startTile,
                                       const models::ruleset::Ruleset& ruleset,
                                       int foodBonusesNeeded) {
    models::ruleset::unique::GameContext::Params rngCtxParams{};
    rngCtxParams.tile = &startTile;
    gdx::Random rng = models::ruleset::unique::GameContext(rngCtxParams)
                          .stateBasedRandom("StartNormalizer.placeFoodBonuses");

    int bonusesStillNeeded = foodBonusesNeeded;
    const models::ruleset::tile::Terrain* oasisEquivalent = nullptr;
    for (const auto& [terrainKey, terrain] : ruleset.terrains) {
        (void)terrainKey;
        if (terrain.type != models::ruleset::tile::TerrainType::TerrainFeature ||
            !terrain.hasUnique(models::ruleset::unique::UniqueType::RareFeature) ||
            terrain.food < 2.0f ||
            (terrain.food + terrain.production + terrain.gold) < 3.0f) {
            continue;
        }
        const bool occursOnLand = std::any_of(
            terrain.occursOn.begin(),
            terrain.occursOn.end(),
            [&ruleset](const std::string& baseName) {
                const models::ruleset::tile::Terrain* base = ruleset.terrains.getPtr(baseName);
                return base != nullptr && base->type == models::ruleset::tile::TerrainType::Land;
            });
        if (occursOnLand) {
            oasisEquivalent = &terrain;
            break;
        }
    }

    // One oasis per start is enough. Don't bother finding a place if there is no good oasis equivalent
    bool canPlaceOasis = (oasisEquivalent != nullptr);
    int placedInFirst = 0; // Attempt to put first 2 in inner ring and next 3 in second ring
    int placedInSecond = 0;
    const int rangeForBonuses = minorCiv ? 2 : 3;

    // Start with list of candidate plots sorted in ring order 1,2,3
    std::vector<tile::Tile*> candidatePlots;
    for (tile::Tile* plot : startTile.getTilesInDistanceRange(1, rangeForBonuses)) {
        if (plot == nullptr || plot->resource.has_value()) {
            continue;
        }
        if (oasisEquivalent != nullptr) {
            const bool hasOasis = std::any_of(
                plot->terrainFeatureObjects.begin(),
                plot->terrainFeatureObjects.end(),
                [oasisEquivalent](const models::ruleset::tile::Terrain* feature) {
                    return feature != nullptr &&
                           (feature == oasisEquivalent || feature->name == oasisEquivalent->name);
                });
            if (hasOasis) {
                continue;
            }
        }
        candidatePlots.push_back(plot);
    }

    gdx::Random::Default().shuffle(candidatePlots);
    std::stable_sort(
        candidatePlots.begin(),
        candidatePlots.end(),
        [&startTile](const tile::Tile* a, const tile::Tile* b) {
            return a->aerialDistanceTo(startTile) < b->aerialDistanceTo(startTile);
        });

    // Place food bonuses (and oases) as able
    while (bonusesStillNeeded > 0 && !candidatePlots.empty()) {
        tile::Tile* plot = candidatePlots.front();
        // remove the plot as it has now been tried, whether successfully or not
        candidatePlots.erase(candidatePlots.begin());

        models::ruleset::unique::GameContext::Params blockParams{};
        blockParams.attackedTile = plot;
        if (plot->getBaseTerrain().hasUnique(
                models::ruleset::unique::UniqueType::BlocksResources,
                models::ruleset::unique::GameContext(blockParams))) {
            continue; // Don't put bonuses on snow hills
        }

        std::vector<const models::ruleset::tile::TileResource*> validBonuses;
        for (const auto& [resKey, resource] : ruleset.tileResources) {
            (void)resKey;
            if (resource.resourceType == models::ruleset::tile::ResourceType::Bonus &&
                resource.food >= 1.0f &&
                resource.generatesNaturallyOn(*plot)) {
                validBonuses.push_back(&resource);
            }
        }

        const bool goodPlotForOasis =
            canPlaceOasis &&
            plot->lastTerrain != nullptr &&
            gdx::contains(oasisEquivalent->occursOn, plot->lastTerrain->name);

        if (!validBonuses.empty() || goodPlotForOasis) {
            if (goodPlotForOasis) {
                plot->addTerrainFeature(oasisEquivalent->name);
                canPlaceOasis = false;
            } else {
                const models::ruleset::tile::TileResource* chosen =
                    validBonuses[static_cast<std::size_t>(
                        rng.nextInt(static_cast<std::int32_t>(validBonuses.size())))];
                plot->setTileResource(*chosen);
            }

            const int dist = plot->aerialDistanceTo(startTile);
            if (dist == 1) {
                ++placedInFirst;
                if (placedInFirst == 2) {
                    // Resort the list in ring order 2,3,1
                    std::stable_sort(
                        candidatePlots.begin(),
                        candidatePlots.end(),
                        [&startTile](const tile::Tile* a, const tile::Tile* b) {
                            return std::abs(a->aerialDistanceTo(startTile) * 10 - 22) <
                                   std::abs(b->aerialDistanceTo(startTile) * 10 - 22);
                        });
                }
            } else if (dist == 2) {
                ++placedInSecond;
                if (placedInSecond == 3) {
                    // Resort the list in ring order 3,1,2
                    std::stable_sort(
                        candidatePlots.begin(),
                        candidatePlots.end(),
                        [&startTile](const tile::Tile* a, const tile::Tile* b) {
                            return std::abs(a->aerialDistanceTo(startTile) * 10 - 17) >
                                   std::abs(b->aerialDistanceTo(startTile) * 10 - 17);
                        });
                }
            }
            --bonusesStillNeeded;
        }
    }
}

float StartNormalizer::getPotentialYield(const tile::Tile& tile,
                                         models::stats::Stat stat,
                                         bool unimproved) {
    const float baseYield = tile.stats.getTileStats(nullptr)[stat];
    if (unimproved) {
        return baseYield;
    }

    const models::ruleset::Ruleset* rulesetPtr =
        (tile.tileMap != nullptr && tile.tileMap->ruleset != nullptr)
            ? tile.tileMap->ruleset
            : tile.ruleset;
    if (rulesetPtr == nullptr) {
        throw std::logic_error("StartNormalizer::getPotentialYield requires TileMap ruleset");
    }

    std::optional<float> bestImprovementYield;
    if (tile.lastTerrain != nullptr) {
        const std::string& lastTerrainName = tile.lastTerrain->name;
        for (const auto& [impKey, improvement] : rulesetPtr->tileImprovements) {
            (void)impKey;
            if (improvement.hasUnique(models::ruleset::unique::UniqueType::GreatImprovement) ||
                improvement.uniqueTo.has_value() ||
                !gdx::contains(improvement.terrainsCanBeBuiltOn, lastTerrainName)) {
                continue;
            }
            const float impYield = improvement[stat];
            if (!bestImprovementYield.has_value() || impYield > *bestImprovementYield) {
                bestImprovementYield = impYield;
            }
        }
    }
    return baseYield + bestImprovementYield.value_or(0.0f);
}

} // namespace unciv::logic::map::mapgenerator::mapregions
