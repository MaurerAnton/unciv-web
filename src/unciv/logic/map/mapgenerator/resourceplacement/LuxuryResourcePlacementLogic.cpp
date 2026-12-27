#include "unciv/logic/map/mapgenerator/resourceplacement/LuxuryResourcePlacementLogic.hpp"

#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapgenerator/MapResourceSetting.hpp"
#include "unciv/logic/map/mapgenerator/resourceplacement/MapRegionResources.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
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
#include <string_view>

namespace unciv::logic::map::mapgenerator::resourceplacement {

namespace {

std::mutex& luxuryHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

LuxuryResourcePlacementLogic::RuntimeHooks& luxuryHooksSlot() {
    static LuxuryResourcePlacementLogic::RuntimeHooks hooks;
    return hooks;
}

LuxuryResourcePlacementLogic::RuntimeHooks currentLuxuryHooks() {
    std::lock_guard<std::mutex> lock(luxuryHooksMutex());
    return luxuryHooksSlot();
}

float parseFloatParam(std::string_view param) {
    const auto parsed = gdx::str::toFloatOrNull(param);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "Expected float unique parameter in LuxuryResourcePlacementLogic, got: " +
            std::string(param));
    }
    return *parsed;
}

bool resolveIsCityState(const TileMap& tileMap,
                        const std::string& civName,
                        const models::ruleset::Ruleset& ruleset) {
    if (tileMap.gameInfo != nullptr) {
        const auto hooks = currentLuxuryHooks();
        if (hooks.isCityState) {
            return hooks.isCityState(*tileMap.gameInfo, civName);
        }

        const auto triggerHooks = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
        if (triggerHooks.getCivilizationOrNull && triggerHooks.isCivCityState) {
            if (const civilization::Civilization* civ =
                    triggerHooks.getCivilizationOrNull(tileMap.gameInfo, civName)) {
                return triggerHooks.isCivCityState(civ);
            }
        }

        const auto tileHooks = tile::Tile::getRuntimeHooks();
        if (tileHooks.getGameInfoCivilization && triggerHooks.isCivCityState) {
            if (const civilization::Civilization* civ =
                    tileHooks.getGameInfoCivilization(*tileMap.gameInfo, civName)) {
                return triggerHooks.isCivCityState(civ);
            }
        }
    }

    if (const models::ruleset::nation::Nation* nation = ruleset.nations.getPtr(civName)) {
        return nation->isCityState();
    }
    return false;
}

std::vector<mapregions::Region*> toRegionPointers(
    const std::vector<std::shared_ptr<mapregions::Region>>& regions) {
    std::vector<mapregions::Region*> ptrs;
    ptrs.reserve(regions.size());
    for (const auto& reg : regions) {
        if (reg != nullptr) {
            ptrs.push_back(reg.get());
        }
    }
    return ptrs;
}

std::vector<tile::Tile*> collectTilePointers(TileMap& tileMap) {
    std::vector<tile::Tile*> tiles;
    tiles.reserve(tileMap.values().size());
    for (const auto& tilePtr : tileMap.values()) {
        if (tilePtr != nullptr) {
            tiles.push_back(tilePtr.get());
        }
    }
    return tiles;
}

bool isShoreOfContinent(const tile::Tile& tile, int continent) {
    if (!tile.isWater) {
        return false;
    }
    const auto& nbrs = tile.neighbors();
    return std::any_of(
        nbrs.begin(),
        nbrs.end(),
        [continent](const tile::Tile* neighbor) {
            return neighbor != nullptr && neighbor->getContinent() == continent;
        });
}

} // namespace

void LuxuryResourcePlacementLogic::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(luxuryHooksMutex());
    luxuryHooksSlot() = std::move(hooks);
}

LuxuryResourcePlacementLogic::RuntimeHooks LuxuryResourcePlacementLogic::getRuntimeHooks() {
    return currentLuxuryHooks();
}

void LuxuryResourcePlacementLogic::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(luxuryHooksMutex());
    luxuryHooksSlot() = RuntimeHooks{};
}

void LuxuryResourcePlacementLogic::registerRuntimeHooks() {
    MapRegionResources::registerRuntimeHooks();

    auto hooks = mapregions::MapRegions::getRuntimeHooks();
    bool changed = false;
    if (!hooks.assignLuxuries) {
        hooks.assignLuxuries =
            [](const std::vector<mapregions::Region*>& regions,
               mapregions::TileDataMap& tileData,
               const models::ruleset::Ruleset& ruleset) {
                return LuxuryResourcePlacementLogic::assignLuxuries(regions, tileData, ruleset);
            };
        changed = true;
    }
    if (!hooks.placeLuxuries) {
        hooks.placeLuxuries =
            [](const std::vector<mapregions::Region*>& regions,
               TileMap& tileMap,
               mapregions::TileDataMap& tileData,
               const models::ruleset::Ruleset& ruleset,
               const std::vector<std::string>& cityStateLuxuries,
               const std::vector<std::string>& randomLuxuries) {
                LuxuryResourcePlacementLogic::placeLuxuries(
                    regions, tileMap, tileData, ruleset, cityStateLuxuries, randomLuxuries);
            };
        changed = true;
    }
    if (changed) {
        mapregions::MapRegions::setRuntimeHooks(std::move(hooks));
    }
}

std::pair<std::vector<std::string>, std::vector<std::string>>
LuxuryResourcePlacementLogic::assignLuxuries(
    const std::vector<std::shared_ptr<mapregions::Region>>& regions,
    mapregions::TileDataMap& tileData,
    const models::ruleset::Ruleset& ruleset) {
    return assignLuxuries(toRegionPointers(regions), tileData, ruleset);
}

std::pair<std::vector<std::string>, std::vector<std::string>>
LuxuryResourcePlacementLogic::assignLuxuries(const std::vector<mapregions::Region*>& regions,
                                             mapregions::TileDataMap& tileData,
                                             const models::ruleset::Ruleset& ruleset) {
    models::ruleset::unique::GameContext::Params globalParams{};
    if (!regions.empty() && regions.front() != nullptr) {
        globalParams.gameInfo = regions.front()->tileMap.gameInfo;
    }
    gdx::Random globalRng = models::ruleset::unique::GameContext(globalParams)
                                .stateBasedRandom("LuxuryResourcePlacementLogic.assignLuxuries");

    // If there are any weightings defined in json, assume they are complete.
    // If there are none, use flat weightings instead.
    bool fallbackWeightings = true;
    for (const auto& [resName, resource] : ruleset.tileResources) {
        (void)resName;
        if (resource.resourceType == models::ruleset::tile::ResourceType::Luxury &&
            (resource.hasUnique(models::ruleset::unique::UniqueType::ResourceWeighting) ||
             resource.hasUnique(models::ruleset::unique::UniqueType::LuxuryWeightingForCityStates))) {
            fallbackWeightings = false;
            break;
        }
    }

    const int maxRegionsWithLuxury =
        (regions.size() > 14) ? 3 : ((regions.size() > 10) ? 2 : 1);

    std::vector<const models::ruleset::tile::TileResource*> assignableLuxuries;
    std::unordered_map<std::string, int> amountRegionsWithLuxury;
    for (const auto& [resName, resource] : ruleset.tileResources) {
        (void)resName;
        amountRegionsWithLuxury[resource.name] = 0;
        if (resource.resourceType == models::ruleset::tile::ResourceType::Luxury &&
            !resource.hasUnique(models::ruleset::unique::UniqueType::LuxurySpecialPlacement) &&
            !resource.hasUnique(models::ruleset::unique::UniqueType::CityStateOnlyResource)) {
            assignableLuxuries.push_back(&resource);
        }
    }

    std::vector<mapregions::Region*> sortedRegions;
    sortedRegions.reserve(regions.size());
    for (mapregions::Region* region : regions) {
        if (region != nullptr) {
            sortedRegions.push_back(region);
        }
    }
    std::stable_sort(
        sortedRegions.begin(),
        sortedRegions.end(),
        [&ruleset](const mapregions::Region* a, const mapregions::Region* b) {
            return mapregions::getRegionPriority(ruleset.terrains.getPtr(a->type)) <
                   mapregions::getRegionPriority(ruleset.terrains.getPtr(b->type));
        });

    for (mapregions::Region* region : sortedRegions) {
        models::ruleset::unique::GameContext::Params regRngParams{};
        regRngParams.gameInfo = region->tileMap.gameInfo;
        regRngParams.region = region;
        gdx::Random regionRng =
            models::ruleset::unique::GameContext(regRngParams)
                .stateBasedRandom("LuxuryResourcePlacementLogic.assignLuxuries");

        const std::vector<const models::ruleset::tile::TileResource*> candidateLuxuries =
            getCandidateLuxuries(
                assignableLuxuries,
                amountRegionsWithLuxury,
                maxRegionsWithLuxury,
                fallbackWeightings,
                *region,
                ruleset);
        // If there are no candidates just skip this region
        if (candidateLuxuries.empty()) {
            continue;
        }

        // Pick a luxury at random. Weight is reduced if the luxury has been picked before.
        models::ruleset::unique::GameContext::Params regCondParams{};
        regCondParams.region = region;
        const models::ruleset::unique::GameContext regionConditional(regCondParams);

        const models::ruleset::tile::TileResource* chosen = utils::randomWeighted(
            candidateLuxuries,
            regionRng,
            [&regionConditional,
             &amountRegionsWithLuxury](const models::ruleset::tile::TileResource* res) -> float {
                const auto matching = res->getMatchingUniques(
                    models::ruleset::unique::UniqueType::ResourceWeighting, regionConditional);
                const models::ruleset::unique::Unique* weightingUnique =
                    matching.empty() ? nullptr : matching.front();
                const float relativeWeight = (weightingUnique == nullptr)
                                                 ? 1.0f
                                                 : parseFloatParam(weightingUnique->params.at(0));
                return relativeWeight /
                       (1.0f + static_cast<float>(amountRegionsWithLuxury.at(res->name)));
            });
        region->luxury = chosen->name;
        amountRegionsWithLuxury[*region->luxury] = amountRegionsWithLuxury.at(*region->luxury) + 1;
    }

    std::vector<std::string> cityStateLuxuries = assignCityStateLuxuries(
        4, // was probably intended to be "if (tileData.size > 5000) 4 else 3"
        assignableLuxuries,
        amountRegionsWithLuxury,
        fallbackWeightings,
        globalRng);

    std::vector<std::string> randomLuxuries =
        getLuxuriesForRandomPlacement(assignableLuxuries, amountRegionsWithLuxury, tileData, ruleset);

    return {std::move(cityStateLuxuries), std::move(randomLuxuries)};
}

std::vector<std::string> LuxuryResourcePlacementLogic::getLuxuriesForRandomPlacement(
    const std::vector<const models::ruleset::tile::TileResource*>& assignableLuxuries,
    const std::unordered_map<std::string, int>& amountRegionsWithLuxury,
    const mapregions::TileDataMap& tileData,
    const models::ruleset::Ruleset& ruleset) {
    (void)ruleset;
    std::vector<std::string> remainingLuxuries;
    for (const models::ruleset::tile::TileResource* resource : assignableLuxuries) {
        const auto it = amountRegionsWithLuxury.find(resource->name);
        if (it != amountRegionsWithLuxury.end() && it->second == 0) {
            remainingLuxuries.push_back(resource->name);
        }
    }
    gdx::Random::Default().shuffle(remainingLuxuries);

    const float scaled = std::pow(static_cast<float>(tileData.size()), 0.2f) * 16.0f;
    const int disabledPercent =
        100 - static_cast<int>(std::min(scaled, 100.0f)); // Approximately
    const int targetDisabledLuxuries =
        (static_cast<int>(remainingLuxuries.size()) * disabledPercent) / 100;

    if (targetDisabledLuxuries <= 0) {
        return remainingLuxuries;
    }
    if (static_cast<std::size_t>(targetDisabledLuxuries) >= remainingLuxuries.size()) {
        return {};
    }
    return std::vector<std::string>(
        remainingLuxuries.begin() + static_cast<std::ptrdiff_t>(targetDisabledLuxuries),
        remainingLuxuries.end());
}

std::vector<const models::ruleset::tile::TileResource*>
LuxuryResourcePlacementLogic::getCandidateLuxuries(
    const std::vector<const models::ruleset::tile::TileResource*>& assignableLuxuries,
    const std::unordered_map<std::string, int>& amountRegionsWithLuxury,
    int maxRegionsWithLuxury,
    bool fallbackWeightings,
    mapregions::Region& region,
    const models::ruleset::Ruleset& ruleset) {
    models::ruleset::unique::GameContext::Params regCondParams{};
    regCondParams.region = &region;
    const models::ruleset::unique::GameContext regionConditional(regCondParams);

    const int coastalCount = region.terrainCounts.getOrDefault("Coastal", 0);
    const bool startAdjacentToCoast =
        region.startPosition.has_value() &&
        region.tileMap[*region.startPosition].isAdjacentToCoast();

    std::vector<const models::ruleset::tile::TileResource*> candidateLuxuries;
    for (const models::ruleset::tile::TileResource* resource : assignableLuxuries) {
        if (amountRegionsWithLuxury.at(resource->name) >= maxRegionsWithLuxury) {
            continue;
        }
        // Check that it has a weight for this region type
        if (!fallbackWeightings &&
            !resource->hasUnique(
                models::ruleset::unique::UniqueType::ResourceWeighting, regionConditional)) {
            continue;
        }
        // Check that there is enough coast and that there is coast close enough to starting
        // location if it is a water based resource
        const bool waterEligible = (coastalCount >= 12 && startAdjacentToCoast) ||
                                   !mapregions::isWaterOnlyResource(*resource, ruleset);
        if (waterEligible) {
            candidateLuxuries.push_back(resource);
        }
    }

    // If we couldn't find any options, pick from all luxuries.
    // First try to not pick water luxuries on land regions.
    if (candidateLuxuries.empty()) {
        for (const models::ruleset::tile::TileResource* resource : assignableLuxuries) {
            if (amountRegionsWithLuxury.at(resource->name) >= maxRegionsWithLuxury) {
                continue;
            }
            // Ignore weightings for this pass; check coast if water-based
            const bool hasNonWaterTerrain = std::any_of(
                resource->terrainsCanBeFoundOn.begin(),
                resource->terrainsCanBeFoundOn.end(),
                [&ruleset](const std::string& terrainName) {
                    return ruleset.terrains.at(terrainName).type !=
                           models::ruleset::tile::TerrainType::Water;
                });
            if (coastalCount >= 12 || hasNonWaterTerrain) {
                candidateLuxuries.push_back(resource);
            }
        }
    }

    // If there are still no candidates, ignore water restrictions
    if (candidateLuxuries.empty()) {
        for (const models::ruleset::tile::TileResource* resource : assignableLuxuries) {
            if (amountRegionsWithLuxury.at(resource->name) < maxRegionsWithLuxury) {
                candidateLuxuries.push_back(resource);
            }
        }
    }

    return candidateLuxuries;
}

std::vector<std::string> LuxuryResourcePlacementLogic::assignCityStateLuxuries(
    int targetCityStateLuxuries,
    const std::vector<const models::ruleset::tile::TileResource*>& assignableLuxuries,
    std::unordered_map<std::string, int>& amountRegionsWithLuxury,
    bool fallbackWeightings,
    gdx::Random& rng) {
    std::vector<std::string> cityStateLuxuries;
    for (int i = 0; i < targetCityStateLuxuries; ++i) {
        std::vector<const models::ruleset::tile::TileResource*> candidateLuxuries;
        for (const models::ruleset::tile::TileResource* resource : assignableLuxuries) {
            if (amountRegionsWithLuxury.at(resource->name) == 0 &&
                (fallbackWeightings ||
                 resource->hasUnique(
                     models::ruleset::unique::UniqueType::LuxuryWeightingForCityStates))) {
                candidateLuxuries.push_back(resource);
            }
        }
        if (candidateLuxuries.empty()) {
            continue;
        }

        const models::ruleset::tile::TileResource* chosen = utils::randomWeighted(
            candidateLuxuries,
            rng,
            [](const models::ruleset::tile::TileResource* res) -> float {
                const auto matching = res->getMatchingUniques(
                    models::ruleset::unique::UniqueType::LuxuryWeightingForCityStates);
                const models::ruleset::unique::Unique* weightingUnique =
                    matching.empty() ? nullptr : matching.front();
                return (weightingUnique == nullptr) ? 1.0f
                                                    : parseFloatParam(weightingUnique->params.at(0));
            });
        const std::string& luxury = chosen->name;
        cityStateLuxuries.push_back(luxury);
        amountRegionsWithLuxury[luxury] = 1;
    }
    return cityStateLuxuries;
}

void LuxuryResourcePlacementLogic::placeLuxuries(
    const std::vector<std::shared_ptr<mapregions::Region>>& regions,
    TileMap& tileMap,
    mapregions::TileDataMap& tileData,
    const models::ruleset::Ruleset& ruleset,
    const std::vector<std::string>& cityStateLuxuries,
    const std::vector<std::string>& randomLuxuries) {
    placeLuxuries(
        toRegionPointers(regions), tileMap, tileData, ruleset, cityStateLuxuries, randomLuxuries);
}

void LuxuryResourcePlacementLogic::placeLuxuries(
    const std::vector<mapregions::Region*>& regions,
    TileMap& tileMap,
    mapregions::TileDataMap& tileData,
    const models::ruleset::Ruleset& ruleset,
    const std::vector<std::string>& cityStateLuxuries,
    const std::vector<std::string>& randomLuxuries) {
    placeLuxuriesAtMajorCivStartLocations(regions, tileMap, ruleset, tileData, randomLuxuries);
    placeLuxuriesAtMinorCivStartLocations(
        tileMap, ruleset, regions, randomLuxuries, cityStateLuxuries, tileData);
    addRegionalLuxuries(tileData, regions, tileMap, ruleset);
    addRandomLuxuries(randomLuxuries, tileData, tileMap, regions, ruleset);

    std::vector<const models::ruleset::tile::TileResource*> specialLuxuries;
    std::unordered_map<std::string, int> placedSpecials;
    for (const auto& [resName, resource] : ruleset.tileResources) {
        (void)resName;
        if (resource.resourceType == models::ruleset::tile::ResourceType::Luxury &&
            resource.hasUnique(models::ruleset::unique::UniqueType::LuxurySpecialPlacement)) {
            specialLuxuries.push_back(&resource);
            placedSpecials[resource.name] = 0; // init map
        }
    }

    addExtraLuxuryToStarts(
        tileMap,
        regions,
        randomLuxuries,
        specialLuxuries,
        cityStateLuxuries,
        tileData,
        ruleset,
        placedSpecials);

    fillSpecialLuxuries(specialLuxuries, tileMap, regions, placedSpecials, tileData);
}

void LuxuryResourcePlacementLogic::fillSpecialLuxuries(
    const std::vector<const models::ruleset::tile::TileResource*>& specialLuxuries,
    TileMap& tileMap,
    const std::vector<mapregions::Region*>& regions,
    const std::unordered_map<std::string, int>& placedSpecials,
    mapregions::TileDataMap& tileData) {
    const float specialFactor = MapResourceSettingUtil::specialLuxuriesTargetFactor(
        tileMap.mapParameters.getMapResources());
    for (const models::ruleset::tile::TileResource* special : specialLuxuries) {
        const int targetNumber = static_cast<int>(static_cast<float>(regions.size()) * specialFactor);
        const int numberToPlace = std::max(2, targetNumber - placedSpecials.at(special->name));
        std::vector<tile::Tile*> worldTiles = collectTilePointers(tileMap);
        gdx::Random::Default().shuffle(worldTiles);
        MapRegionResources::tryAddingResourceToTiles(
            tileData, *special, numberToPlace, worldTiles, 1.0f, true, 6, 0);
    }
}

void LuxuryResourcePlacementLogic::addExtraLuxuryToStarts(
    TileMap& tileMap,
    const std::vector<mapregions::Region*>& regions,
    const std::vector<std::string>& randomLuxuries,
    const std::vector<const models::ruleset::tile::TileResource*>& specialLuxuries,
    const std::vector<std::string>& cityStateLuxuries,
    mapregions::TileDataMap& tileData,
    const models::ruleset::Ruleset& ruleset,
    std::unordered_map<std::string, int>& placedSpecials) {
    if (tileMap.mapParameters.mapResources ==
        MapResourceSettingUtil::label(MapResourceSetting::sparse)) {
        return;
    }

    for (mapregions::Region* region : regions) {
        if (region == nullptr || !region->startPosition.has_value()) {
            continue;
        }
        const std::vector<tile::Tile*> tilesToCheck =
            tileMap[*region->startPosition].getTilesInDistanceRange(1, 2);

        std::vector<std::string> candidateLuxuries = randomLuxuries;
        gdx::Random::Default().shuffle(candidateLuxuries);

        if (!tileMap.mapParameters.getStrategicBalance()) {
            std::vector<std::string> shuffledSpecials;
            shuffledSpecials.reserve(specialLuxuries.size());
            for (const models::ruleset::tile::TileResource* special : specialLuxuries) {
                shuffledSpecials.push_back(special->name);
            }
            gdx::Random::Default().shuffle(shuffledSpecials);
            candidateLuxuries.insert(
                candidateLuxuries.end(), shuffledSpecials.begin(), shuffledSpecials.end());
        }

        std::vector<std::string> shuffledCityStateLuxuries = cityStateLuxuries;
        gdx::Random::Default().shuffle(shuffledCityStateLuxuries);
        candidateLuxuries.insert(
            candidateLuxuries.end(),
            shuffledCityStateLuxuries.begin(),
            shuffledCityStateLuxuries.end());

        std::vector<std::string> shuffledRegionLuxuries;
        for (const mapregions::Region* otherRegion : regions) {
            if (otherRegion != nullptr && otherRegion->luxury.has_value()) {
                shuffledRegionLuxuries.push_back(*otherRegion->luxury);
            }
        }
        gdx::Random::Default().shuffle(shuffledRegionLuxuries);
        candidateLuxuries.insert(
            candidateLuxuries.end(),
            shuffledRegionLuxuries.begin(),
            shuffledRegionLuxuries.end());

        for (const std::string& luxury : candidateLuxuries) {
            if (MapRegionResources::tryAddingResourceToTiles(
                    tileData, ruleset.tileResources.at(luxury), 1, tilesToCheck) > 0) {
                // Keep track of marble-type specials as they may be placed now.
                const auto it = placedSpecials.find(luxury);
                if (it != placedSpecials.end()) {
                    it->second = it->second + 1;
                }
                break;
            }
        }
    }
}

void LuxuryResourcePlacementLogic::addRandomLuxuries(
    const std::vector<std::string>& randomLuxuries,
    mapregions::TileDataMap& tileData,
    TileMap& tileMap,
    const std::vector<mapregions::Region*>& regions,
    const models::ruleset::Ruleset& ruleset) {
    if (randomLuxuries.empty()) {
        return;
    }

    models::ruleset::unique::GameContext::Params rngParams{};
    rngParams.gameInfo = tileMap.gameInfo;
    gdx::Random rng = models::ruleset::unique::GameContext(rngParams)
                          .stateBasedRandom("LuxuryResourcePlacementLogic.addRandomLuxuries");

    int targetRandomLuxuries =
        static_cast<int>(std::pow(static_cast<float>(tileData.size()), 0.45f)); // Approximately
    targetRandomLuxuries *= MapResourceSettingUtil::randomLuxuriesPercent(
        tileMap.mapParameters.getMapResources());
    targetRandomLuxuries /= 100;
    if (!regions.empty()) {
        // Add random number based on number of civs
        targetRandomLuxuries += rng.nextInt(static_cast<std::int32_t>(regions.size()));
    }
    const int minimumRandomLuxuries =
        static_cast<int>(std::pow(static_cast<float>(tileData.size()), 0.2f)); // Approximately

    std::vector<tile::Tile*> worldTiles = collectTilePointers(tileMap);
    std::vector<std::string> shuffledLuxuries = randomLuxuries;
    gdx::Random::Default().shuffle(shuffledLuxuries);

    for (std::size_t index = 0; index < shuffledLuxuries.size(); ++index) {
        const std::string& luxury = shuffledLuxuries[index];
        int targetForThisLuxury = 0;
        if (randomLuxuries.size() > 8) {
            targetForThisLuxury = targetRandomLuxuries / 10;
        } else {
            const int minimum = std::max(3, minimumRandomLuxuries - static_cast<int>(index));
            const auto& ratios = mapregions::MapRegions::randomLuxuryRatios().at(
                static_cast<int>(randomLuxuries.size()));
            const int weightedTarget = static_cast<int>(
                static_cast<float>(targetRandomLuxuries) * ratios.at(index) + 0.5f);
            targetForThisLuxury = std::max(minimum, weightedTarget);
        }

        // Mirrors Kotlin `tileMap.values.asSequence().shuffled()` re-shuffling on each traversal
        gdx::Random::Default().shuffle(worldTiles);
        MapRegionResources::tryAddingResourceToTiles(
            tileData,
            ruleset.tileResources.at(luxury),
            targetForThisLuxury,
            worldTiles,
            0.25f,
            true,
            4,
            2);
    }
}

void LuxuryResourcePlacementLogic::addRegionalLuxuries(
    mapregions::TileDataMap& tileData,
    const std::vector<mapregions::Region*>& regions,
    TileMap& tileMap,
    const models::ruleset::Ruleset& ruleset) {
    models::ruleset::unique::GameContext::Params rngParams{};
    rngParams.gameInfo = tileMap.gameInfo;
    gdx::Random rng = models::ruleset::unique::GameContext(rngParams)
                          .stateBasedRandom("LuxuryResourcePlacementLogic.addRegionalLuxuries");

    const int idealCivsForMapSize = std::max(2, tileData.size() / 500);
    const int civCount = static_cast<int>(regions.size());
    int regionTargetNumber =
        (tileData.size() / 600) -
        static_cast<int>(0.3f * static_cast<float>(std::abs(civCount - idealCivsForMapSize)));
    regionTargetNumber += MapResourceSettingUtil::regionalLuxuriesDelta(
        tileMap.mapParameters.getMapResources());
    regionTargetNumber = std::max(1, regionTargetNumber);
    // We place at least 2 regionals close to the civ, and there's no reason to have more copies
    // than one for each other civ.
    regionTargetNumber = std::min(civCount - 3, regionTargetNumber);

    for (mapregions::Region* region : regions) {
        if (region == nullptr || !region->luxury.has_value() || !region->startPosition.has_value()) {
            continue;
        }
        const models::ruleset::tile::TileResource* resource =
            ruleset.tileResources.getPtr(*region->luxury);
        if (resource == nullptr) {
            continue;
        }

        std::vector<tile::Tile*> candidates;
        if (mapregions::isWaterOnlyResource(*resource, ruleset)) {
            const std::vector<tile::Tile*> rectTiles = tileMap.getTilesInRectangle(region->rect);
            for (tile::Tile* tile : rectTiles) {
                if (tile != nullptr && isShoreOfContinent(*tile, region->continentID)) {
                    candidates.push_back(tile);
                }
            }
        } else {
            candidates = region->tiles.toVector();
        }

        std::vector<std::pair<tile::Tile*, float>> scoredCandidates;
        scoredCandidates.reserve(candidates.size());
        for (tile::Tile* tile : candidates) {
            if (tile == nullptr) {
                continue;
            }
            const float score =
                static_cast<float>(HexMath::getDistance(tile->position, *region->startPosition)) +
                rng.nextFloat() * 20.0f;
            scoredCandidates.emplace_back(tile, score);
        }
        std::stable_sort(
            scoredCandidates.begin(),
            scoredCandidates.end(),
            [](const std::pair<tile::Tile*, float>& a, const std::pair<tile::Tile*, float>& b) {
                return a.second < b.second;
            });

        std::vector<tile::Tile*> sortedCandidates;
        sortedCandidates.reserve(scoredCandidates.size());
        for (const auto& [tile, score] : scoredCandidates) {
            (void)score;
            sortedCandidates.push_back(tile);
        }

        MapRegionResources::tryAddingResourceToTiles(
            tileData, *resource, regionTargetNumber, sortedCandidates, 0.4f, true, 4, 2);
    }
}

void LuxuryResourcePlacementLogic::placeLuxuriesAtMinorCivStartLocations(
    TileMap& tileMap,
    const models::ruleset::Ruleset& ruleset,
    const std::vector<mapregions::Region*>& regions,
    const std::vector<std::string>& randomLuxuries,
    const std::vector<std::string>& cityStateLuxuries,
    mapregions::TileDataMap& tileData) {
    models::ruleset::unique::GameContext::Params rngParams{};
    rngParams.gameInfo = tileMap.gameInfo;
    gdx::Random rng =
        models::ruleset::unique::GameContext(rngParams)
            .stateBasedRandom("LuxuryResourcePlacementLogic.placeLuxuriesAtMinorCivStartLocations");

    std::vector<tile::Tile*> minorStartLocations;
    for (const auto& [nationKey, startSet] : tileMap.startingLocationsByNation) {
        if (startSet.empty()) {
            continue;
        }
        if (!resolveIsCityState(tileMap, nationKey, ruleset)) {
            continue;
        }
        if (tile::Tile* firstStart = *startSet.begin(); firstStart != nullptr) {
            minorStartLocations.push_back(firstStart);
        }
    }

    for (tile::Tile* startLocation : minorStartLocations) {
        mapregions::Region* region = nullptr;
        for (mapregions::Region* candidateRegion : regions) {
            if (candidateRegion != nullptr && candidateRegion->tiles.contains(startLocation)) {
                region = candidateRegion;
                break;
            }
        }

        const std::vector<tile::Tile*> tilesToCheck = startLocation->getTilesInDistanceRange(1, 2);

        // 75% probability that we first attempt to place a "city state" luxury, then a random
        // or regional one; 25% probability of going the other way around.
        std::vector<std::string> globalLuxuries = randomLuxuries;
        if (region != nullptr && region->luxury.has_value()) {
            globalLuxuries.push_back(*region->luxury);
        }

        std::vector<std::string> shuffledCityState = cityStateLuxuries;
        gdx::Random::Default().shuffle(shuffledCityState);
        std::vector<std::string> shuffledGlobal = globalLuxuries;
        gdx::Random::Default().shuffle(shuffledGlobal);

        std::vector<std::string> candidateLuxuries;
        candidateLuxuries.reserve(shuffledCityState.size() + shuffledGlobal.size());
        if (rng.nextInt(100) >= 25) {
            candidateLuxuries.insert(
                candidateLuxuries.end(), shuffledCityState.begin(), shuffledCityState.end());
            candidateLuxuries.insert(
                candidateLuxuries.end(), shuffledGlobal.begin(), shuffledGlobal.end());
        } else {
            candidateLuxuries.insert(
                candidateLuxuries.end(), shuffledGlobal.begin(), shuffledGlobal.end());
            candidateLuxuries.insert(
                candidateLuxuries.end(), shuffledCityState.begin(), shuffledCityState.end());
        }

        // Now try adding one until we are successful
        for (const std::string& luxury : candidateLuxuries) {
            if (MapRegionResources::tryAddingResourceToTiles(
                    tileData, ruleset.tileResources.at(luxury), 1, tilesToCheck) > 0) {
                break;
            }
        }
    }
}

void LuxuryResourcePlacementLogic::placeLuxuriesAtMajorCivStartLocations(
    const std::vector<mapregions::Region*>& regions,
    TileMap& tileMap,
    const models::ruleset::Ruleset& ruleset,
    mapregions::TileDataMap& tileData,
    const std::vector<std::string>& randomLuxuries) {
    int totalFertilitySum = 0;
    int totalTilesSum = 0;
    for (const mapregions::Region* region : regions) {
        if (region != nullptr) {
            totalFertilitySum += region->totalFertility;
            totalTilesSum += static_cast<int>(region->tiles.size());
        }
    }
    const float averageFertilityDensity =
        (totalTilesSum > 0)
            ? (static_cast<float>(totalFertilitySum) / static_cast<float>(totalTilesSum))
            : 0.0f;

    for (mapregions::Region* region : regions) {
        if (region == nullptr || !region->startPosition.has_value()) {
            continue;
        }
        int targetLuxuries = 2;
        if (tileMap.mapParameters.getLegendaryStart()) {
            ++targetLuxuries;
        }
        if (!region->tiles.empty() &&
            (static_cast<float>(region->totalFertility) /
             static_cast<float>(region->tiles.size())) < averageFertilityDensity) {
            ++targetLuxuries;
        }

        if (!region->luxury.has_value()) {
            continue;
        }
        const models::ruleset::tile::TileResource* luxuryToPlace =
            ruleset.tileResources.getPtr(*region->luxury);
        if (luxuryToPlace == nullptr) {
            continue;
        }

        // First check 2 inner rings
        std::vector<tile::Tile*> firstPass =
            tileMap[*region->startPosition].getTilesInDistanceRange(1, 2);
        gdx::Random::Default().shuffle(firstPass);
        // Check bad tiles first
        std::stable_sort(
            firstPass.begin(),
            firstPass.end(),
            [](const tile::Tile* a, const tile::Tile* b) {
                return mapregions::getTileFertility(*a, false) <
                       mapregions::getTileFertility(*b, false);
            });
        // Skip every 2nd tile on first pass
        targetLuxuries -= MapRegionResources::tryAddingResourceToTiles(
            tileData, *luxuryToPlace, targetLuxuries, firstPass, 0.5f);

        if (targetLuxuries > 0) {
            std::vector<tile::Tile*> thirdRing =
                tileMap[*region->startPosition].getTilesAtDistance(3);
            gdx::Random::Default().shuffle(thirdRing);
            // Check bad tiles first
            std::stable_sort(
                thirdRing.begin(),
                thirdRing.end(),
                [](const tile::Tile* a, const tile::Tile* b) {
                    return mapregions::getTileFertility(*a, false) <
                           mapregions::getTileFertility(*b, false);
                });

            std::vector<tile::Tile*> secondPass = firstPass;
            secondPass.insert(secondPass.end(), thirdRing.begin(), thirdRing.end());
            targetLuxuries -= MapRegionResources::tryAddingResourceToTiles(
                tileData, *luxuryToPlace, targetLuxuries, secondPass);
        }

        if (targetLuxuries > 0) {
            // Try adding in 1 luxury from the random rotation as compensation
            for (const std::string& luxury : randomLuxuries) {
                if (MapRegionResources::tryAddingResourceToTiles(
                        tileData, ruleset.tileResources.at(luxury), 1, firstPass) > 0) {
                    break;
                }
            }
        }
    }
}

} // namespace unciv::logic::map::mapgenerator::resourceplacement
