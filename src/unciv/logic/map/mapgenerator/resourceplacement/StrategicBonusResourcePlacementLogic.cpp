#include "unciv/logic/map/mapgenerator/resourceplacement/StrategicBonusResourcePlacementLogic.hpp"

#include "unciv/logic/map/mapgenerator/MapResourceSetting.hpp"
#include "unciv/logic/map/mapgenerator/resourceplacement/LuxuryResourcePlacementLogic.hpp"
#include "unciv/logic/map/mapgenerator/resourceplacement/MapRegionResources.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace unciv::logic::map::mapgenerator::resourceplacement {

namespace {

std::mutex& strategicHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

StrategicBonusResourcePlacementLogic::RuntimeHooks& strategicHooksSlot() {
    static StrategicBonusResourcePlacementLogic::RuntimeHooks hooks;
    return hooks;
}

StrategicBonusResourcePlacementLogic::RuntimeHooks currentStrategicHooks() {
    std::lock_guard<std::mutex> lock(strategicHooksMutex());
    return strategicHooksSlot();
}

float parseFloatParam(std::string_view param) {
    const auto parsed = gdx::str::toFloatOrNull(param);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "Expected float unique parameter in StrategicBonusResourcePlacementLogic, got: " +
            std::string(param));
    }
    return *parsed;
}

int parseIntParam(std::string_view param) {
    const auto parsed = gdx::str::toIntOrNull(param);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "Expected int unique parameter in StrategicBonusResourcePlacementLogic, got: " +
            std::string(param));
    }
    return *parsed;
}

bool resolveIsCityState(const TileMap& tileMap,
                        const std::string& civName,
                        const models::ruleset::Ruleset& ruleset) {
    if (tileMap.gameInfo != nullptr) {
        const auto hooks = currentStrategicHooks();
        if (hooks.isCityState) {
            return hooks.isCityState(*tileMap.gameInfo, civName);
        }

        const auto luxuryHooks = LuxuryResourcePlacementLogic::getRuntimeHooks();
        if (luxuryHooks.isCityState) {
            return luxuryHooks.isCityState(*tileMap.gameInfo, civName);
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

const std::vector<tile::Tile*>* findRuleListByText(
    const StrategicBonusResourcePlacementLogic::RuleListsMap& ruleLists,
    std::string_view ruleText) {
    for (const auto& [rule, list] : ruleLists) {
        if (rule.text == ruleText) {
            return &list;
        }
    }
    return nullptr;
}

bool hasRuleListText(const StrategicBonusResourcePlacementLogic::RuleListsMap& ruleLists,
                     std::string_view ruleText) {
    return findRuleListByText(ruleLists, ruleText) != nullptr;
}

} // namespace

void StrategicBonusResourcePlacementLogic::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(strategicHooksMutex());
    strategicHooksSlot() = std::move(hooks);
}

StrategicBonusResourcePlacementLogic::RuntimeHooks
StrategicBonusResourcePlacementLogic::getRuntimeHooks() {
    return currentStrategicHooks();
}

void StrategicBonusResourcePlacementLogic::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(strategicHooksMutex());
    strategicHooksSlot() = RuntimeHooks{};
}

void StrategicBonusResourcePlacementLogic::registerRuntimeHooks() {
    MapRegionResources::registerRuntimeHooks();

    auto hooks = mapregions::MapRegions::getRuntimeHooks();
    if (!hooks.placeStrategicAndBonuses) {
        hooks.placeStrategicAndBonuses = [](TileMap& tileMap,
                                            const std::vector<mapregions::Region*>& regions,
                                            mapregions::TileDataMap& tileData) {
            StrategicBonusResourcePlacementLogic::placeStrategicAndBonuses(
                tileMap, regions, tileData);
        };
        mapregions::MapRegions::setRuntimeHooks(std::move(hooks));
    }
}

void StrategicBonusResourcePlacementLogic::placeStrategicAndBonuses(
    TileMap& tileMap,
    const std::vector<std::shared_ptr<mapregions::Region>>& regions,
    mapregions::TileDataMap& tileData) {
    placeStrategicAndBonuses(tileMap, toRegionPointers(regions), tileData);
}

void StrategicBonusResourcePlacementLogic::placeStrategicAndBonuses(
    TileMap& tileMap,
    const std::vector<mapregions::Region*>& regions,
    mapregions::TileDataMap& tileData) {
    if (tileMap.ruleset == nullptr) {
        throw std::runtime_error(
            "StrategicBonusResourcePlacementLogic::placeStrategicAndBonuses requires tileMap.ruleset");
    }
    const models::ruleset::Ruleset& ruleset = *tileMap.ruleset;

    std::vector<const models::ruleset::tile::TileResource*> strategicResources;
    // As usual, if there are any relevant json definitions, assume they are complete.
    // Preserves upstream precedence: (Strategic && ResourceWeighting) || MinorDepositWeighting.
    bool fallbackStrategic = true;
    for (const auto& [resName, resource] : ruleset.tileResources) {
        (void)resName;
        if (resource.resourceType == models::ruleset::tile::ResourceType::Strategic) {
            strategicResources.push_back(&resource);
        }
        if ((resource.resourceType == models::ruleset::tile::ResourceType::Strategic &&
             resource.hasUnique(models::ruleset::unique::UniqueType::ResourceWeighting)) ||
            resource.hasUnique(models::ruleset::unique::UniqueType::MinorDepositWeighting)) {
            fallbackStrategic = false;
        }
    }

    // Determines number of tiles per resource
    const float bonusMultiplier = MapResourceSettingUtil::bonusFrequencyMultiplier(
        tileMap.mapParameters.getMapResources());
    std::vector<tile::Tile*> landList; // For minor deposits

    // Maps resource uniques for determining frequency/weighting/size to relevant tiles
    RuleListsMap ruleLists =
        buildRuleLists(ruleset, tileMap, regions, fallbackStrategic, strategicResources);

    // Now go through the entire map to build lists
    std::vector<tile::Tile*> shuffledTiles;
    shuffledTiles.reserve(tileMap.values().size());
    for (const auto& tilePtr : tileMap.values()) {
        if (tilePtr != nullptr) {
            shuffledTiles.push_back(tilePtr.get());
        }
    }
    gdx::Random::Default().shuffle(shuffledTiles);

    for (tile::Tile* tile : shuffledTiles) {
        mapregions::Region* owningRegion = nullptr;
        for (mapregions::Region* candidateRegion : regions) {
            if (candidateRegion != nullptr && candidateRegion->tiles.contains(tile)) {
                owningRegion = candidateRegion;
                break;
            }
        }
        models::ruleset::unique::GameContext::Params condParams{};
        condParams.attackedTile = tile;
        condParams.region = owningRegion;
        const models::ruleset::unique::GameContext terrainCondition(condParams);

        if (tile->getBaseTerrain().hasUnique(
                models::ruleset::unique::UniqueType::BlocksResources, terrainCondition)) {
            continue; // Don't count snow hills
        }
        if (tile->isLand) {
            landList.push_back(tile);
        }
        for (auto& [rule, list] : ruleLists) {
            if (rule.conditionalsApply(terrainCondition)) {
                list.push_back(tile);
            }
        }
    }

    // Keep track of total placed strategic resources in case we need to top them up later
    std::unordered_map<const models::ruleset::tile::TileResource*, int> totalPlaced;
    totalPlaced.reserve(strategicResources.size());
    for (const models::ruleset::tile::TileResource* resource : strategicResources) {
        totalPlaced[resource] = 0;
    }

    placeMajorDepositsOnLand(ruleset, ruleLists, totalPlaced, tileData, fallbackStrategic);
    placeSmallDepositsOfModernStrategicResourcesOnCityStates(
        ruleset, strategicResources, tileMap, totalPlaced, tileData);
    placeMinorDepositsOnLand(
        bonusMultiplier, landList, tileData, strategicResources, fallbackStrategic, totalPlaced);
    placeMajorDepositsOnWater(ruleset, ruleLists, totalPlaced, tileData, fallbackStrategic);
    ensureMinimumResourcesPerCiv(
        strategicResources, regions, totalPlaced, ruleset, landList, tileMap, tileData);
    placeBonusResources(ruleset, ruleLists, tileData, bonusMultiplier, tileMap);
    placeBonusInThirdRingOfStart(regions, ruleset, tileMap, tileData);
}

void StrategicBonusResourcePlacementLogic::placeBonusInThirdRingOfStart(
    const std::vector<mapregions::Region*>& regions,
    const models::ruleset::Ruleset& ruleset,
    TileMap& tileMap,
    mapregions::TileDataMap& tileData) {
    models::ruleset::unique::GameContext::Params rngParams{};
    rngParams.gameInfo = tileMap.gameInfo;
    gdx::Random rng = models::ruleset::unique::GameContext(rngParams).stateBasedRandom(
        "StrategicBonusResourcePlacementLogic.placeBonusInThirdRingOfStart");

    for (mapregions::Region* region : regions) {
        if (region == nullptr || !region->startPosition.has_value()) {
            continue;
        }

        std::string terrain;
        if (region->type == "Hybrid") {
            bool hasBest = false;
            int bestCount = 0;
            for (const auto& [terrainName, count] : region->terrainCounts) {
                if (terrainName == "Coastal") {
                    continue;
                }
                if (!hasBest || count > bestCount) {
                    terrain = terrainName;
                    bestCount = count;
                    hasBest = true;
                }
            }
            if (!hasBest) {
                continue;
            }
        } else {
            terrain = region->type;
        }

        const auto extraUniques = ruleset.terrains.at(terrain).getMatchingUniques(
            models::ruleset::unique::UniqueType::RegionExtraResource);
        const models::ruleset::unique::Unique* resourceUnique =
            extraUniques.empty() ? nullptr : extraUniques.front();

        // If this region has an explicit "this is the bonus" unique go with that, else random appropriate
        const models::ruleset::tile::TileResource* resource = nullptr;
        if (resourceUnique != nullptr) {
            resource = &ruleset.tileResources.at(resourceUnique->params.at(0));
        } else {
            std::vector<const models::ruleset::tile::TileResource*> possibleResources;
            for (const auto& [resName, res] : ruleset.tileResources) {
                (void)resName;
                if (res.resourceType == models::ruleset::tile::ResourceType::Bonus &&
                    gdx::contains(res.terrainsCanBeFoundOn, terrain)) {
                    possibleResources.push_back(&res);
                }
            }
            if (possibleResources.empty()) {
                continue;
            }
            resource = rng.random(possibleResources);
        }

        std::vector<tile::Tile*> candidateTiles =
            tileMap[*region->startPosition].getTilesAtDistance(3);
        gdx::Random::Default().shuffle(candidateTiles);

        // Place an extra if the region type requests it
        const int amount = (resourceUnique != nullptr) ? 2 : 1;
        if (MapRegionResources::tryAddingResourceToTiles(
                tileData, *resource, amount, candidateTiles) == 0) {
            // We couldn't place any, try adding a fish instead
            std::vector<const models::ruleset::tile::TileResource*> waterBonuses;
            for (const auto& [resName, res] : ruleset.tileResources) {
                (void)resName;
                if (res.resourceType != models::ruleset::tile::ResourceType::Bonus) {
                    continue;
                }
                const bool foundOnWater = std::any_of(
                    res.terrainsCanBeFoundOn.begin(),
                    res.terrainsCanBeFoundOn.end(),
                    [&ruleset](const std::string& terrainName) {
                        return ruleset.terrains.at(terrainName).type ==
                               models::ruleset::tile::TerrainType::Water;
                    });
                if (foundOnWater) {
                    waterBonuses.push_back(&res);
                }
            }
            if (!waterBonuses.empty()) {
                const models::ruleset::tile::TileResource* fishyBonus = rng.random(waterBonuses);
                MapRegionResources::tryAddingResourceToTiles(
                    tileData, *fishyBonus, 1, candidateTiles);
            }
        }
    }
}

void StrategicBonusResourcePlacementLogic::placeBonusResources(
    const models::ruleset::Ruleset& ruleset,
    const RuleListsMap& ruleLists,
    mapregions::TileDataMap& tileData,
    float bonusMultiplier,
    TileMap& tileMap) {
    // Figure out if bonus generation rates are defined in json.
    // Assume that if there are any, the definitions are complete.
    bool useFallbackBonuses = true;
    for (const auto& [resName, resource] : ruleset.tileResources) {
        (void)resName;
        if (resource.hasUnique(models::ruleset::unique::UniqueType::ResourceFrequency)) {
            useFallbackBonuses = false;
            break;
        }
    }

    // Water-based bonuses go last and have extra impact, because coasts are very common
    // and we don't want too much clustering.
    std::vector<const models::ruleset::tile::TileResource*> sortedResourceList;
    sortedResourceList.reserve(ruleset.tileResources.size());
    for (const auto& [resName, resource] : ruleset.tileResources) {
        (void)resName;
        sortedResourceList.push_back(&resource);
    }
    std::stable_sort(
        sortedResourceList.begin(),
        sortedResourceList.end(),
        [&ruleset](const models::ruleset::tile::TileResource* a,
                   const models::ruleset::tile::TileResource* b) {
            const int aWater = mapregions::isWaterOnlyResource(*a, ruleset) ? 1 : 0;
            const int bWater = mapregions::isWaterOnlyResource(*b, ruleset) ? 1 : 0;
            return aWater < bWater;
        });

    for (const models::ruleset::tile::TileResource* resource : sortedResourceList) {
        const int extraImpact = mapregions::isWaterOnlyResource(*resource, ruleset) ? 1 : 0;
        for (const models::ruleset::unique::Unique& rule : resource->uniqueObjects()) {
            if (rule.type != models::ruleset::unique::UniqueType::ResourceFrequency) {
                continue;
            }
            // Figure out which list applies, if any
            const models::ruleset::unique::Unique simpleRule = mapregions::anonymizeUnique(rule);
            const std::vector<tile::Tile*>* list = findRuleListByText(ruleLists, simpleRule.text);
            // If there is no matching list, the rule was determined to be impossible
            if (list == nullptr) {
                continue;
            }
            // Place the resources
            MapRegionResources::placeResourcesInTiles(
                tileData,
                static_cast<int>(parseFloatParam(rule.params.at(0)) * bonusMultiplier),
                *list,
                std::vector<const models::ruleset::tile::TileResource*>{resource},
                0 + extraImpact,
                2 + extraImpact,
                false);
        }

        if (useFallbackBonuses &&
            resource->resourceType == models::ruleset::tile::ResourceType::Bonus) {
            // Since we haven't been able to generate any rule-based lists, generate new ones on the fly.
            // Increase impact to avoid clustering since there is no terrain type stratification.
            std::vector<tile::Tile*> fallbackList;
            for (const auto& tilePtr : tileMap.values()) {
                if (tilePtr != nullptr &&
                    tilePtr->lastTerrain != nullptr &&
                    gdx::contains(resource->terrainsCanBeFoundOn, tilePtr->lastTerrain->name)) {
                    fallbackList.push_back(tilePtr.get());
                }
            }
            gdx::Random::Default().shuffle(fallbackList);
            MapRegionResources::placeResourcesInTiles(
                tileData,
                static_cast<int>(20.0f * bonusMultiplier),
                fallbackList,
                std::vector<const models::ruleset::tile::TileResource*>{resource},
                2 + extraImpact,
                2 + extraImpact,
                false);
        }
    }
}

void StrategicBonusResourcePlacementLogic::ensureMinimumResourcesPerCiv(
    const std::vector<const models::ruleset::tile::TileResource*>& strategicResources,
    const std::vector<mapregions::Region*>& regions,
    const std::unordered_map<const models::ruleset::tile::TileResource*, int>& totalPlaced,
    const models::ruleset::Ruleset& ruleset,
    const std::vector<tile::Tile*>& landList,
    TileMap& tileMap,
    mapregions::TileDataMap& tileData) {
    for (const models::ruleset::tile::TileResource* resource : strategicResources) {
        const int extraNeeded =
            std::min(2, static_cast<int>(regions.size()) - totalPlaced.at(resource));
        if (extraNeeded > 0) {
            if (!mapregions::isWaterOnlyResource(*resource, ruleset)) {
                MapRegionResources::tryAddingResourceToTiles(
                    tileData, *resource, extraNeeded, landList, 1.0f, true);
            } else {
                std::vector<tile::Tile*> waterTiles;
                for (const auto& tilePtr : tileMap.values()) {
                    if (tilePtr != nullptr && tilePtr->isWater) {
                        waterTiles.push_back(tilePtr.get());
                    }
                }
                gdx::Random::Default().shuffle(waterTiles);
                MapRegionResources::tryAddingResourceToTiles(
                    tileData, *resource, extraNeeded, waterTiles, 1.0f, true);
            }
        }
    }
}

void StrategicBonusResourcePlacementLogic::placeMajorDepositsOnWater(
    const models::ruleset::Ruleset& ruleset,
    const RuleListsMap& ruleLists,
    std::unordered_map<const models::ruleset::tile::TileResource*, int>& totalPlaced,
    mapregions::TileDataMap& tileData,
    bool fallbackStrategic) {
    for (const auto& [terrainName, terrain] : ruleset.terrains) {
        (void)terrainName;
        if (terrain.type != models::ruleset::tile::TerrainType::Water) {
            continue;
        }
        // Figure out if we generated a list for this terrain
        const models::ruleset::unique::Unique terrainRule =
            mapregions::getTerrainRule(terrain, ruleset);
        const std::vector<tile::Tile*>* list = findRuleListByText(ruleLists, terrainRule.text);
        if (list == nullptr) {
            continue; // If not, the terrain can be safely skipped
        }
        const auto placed = MapRegionResources::placeMajorDeposits(
            tileData, ruleset, *list, terrain, fallbackStrategic, 4, 3);
        // Mirrors Kotlin `totalPlaced += placed` (MutableMap.putAll)
        for (const auto& [res, count] : placed) {
            totalPlaced[res] = count;
        }
    }
}

void StrategicBonusResourcePlacementLogic::placeMinorDepositsOnLand(
    float bonusMultiplier,
    const std::vector<tile::Tile*>& landList,
    mapregions::TileDataMap& tileData,
    const std::vector<const models::ruleset::tile::TileResource*>& strategicResources,
    bool fallbackStrategic,
    std::unordered_map<const models::ruleset::tile::TileResource*, int>& totalPlaced) {
    if (landList.empty()) {
        return;
    }

    models::ruleset::unique::GameContext::Params rngParams{};
    if (landList.front() != nullptr && landList.front()->tileMap != nullptr) {
        rngParams.gameInfo = landList.front()->tileMap->gameInfo;
    }
    gdx::Random rng = models::ruleset::unique::GameContext(rngParams).stateBasedRandom(
        "StrategicBonusResourcePlacementLogic.placeMinorDepositsOnLand");

    const int frequency = static_cast<int>(
        static_cast<float>(mapregions::MapRegions::baseMinorDepositFrequency) * bonusMultiplier);
    if (frequency <= 0) {
        return;
    }
    const int minorDepositsToAdd = (static_cast<int>(landList.size()) / frequency) + 1;
    int minorDepositsAdded = 0;

    for (tile::Tile* tile : landList) {
        if (tile == nullptr || tile->resource.has_value()) {
            continue;
        }
        const mapregions::MapGenTileData* data = tileData[tile];
        if (data == nullptr) {
            throw std::runtime_error(
                "Missing MapGenTileData for tile in StrategicBonusResourcePlacementLogic::placeMinorDepositsOnLand");
        }
        if (data->impacts.find(mapregions::ImpactType::Strategic) != data->impacts.end()) {
            continue;
        }

        models::ruleset::unique::GameContext::Params condParams{};
        condParams.tile = tile;
        const models::ruleset::unique::GameContext conditionalTerrain(condParams);
        if (tile->getBaseTerrain().hasUnique(
                models::ruleset::unique::UniqueType::BlocksResources, conditionalTerrain)) {
            continue;
        }

        std::vector<float> weightings;
        weightings.reserve(strategicResources.size());
        float weightSum = 0.0f;
        for (const models::ruleset::tile::TileResource* res : strategicResources) {
            float weight = 0.0f;
            if (fallbackStrategic) {
                weight = res->generatesNaturallyOn(*tile) ? 1.0f : 0.0f;
            } else {
                const auto uniques = res->getMatchingUniques(
                    models::ruleset::unique::UniqueType::MinorDepositWeighting, conditionalTerrain);
                int sum = 0;
                for (const models::ruleset::unique::Unique* unique : uniques) {
                    if (unique != nullptr) {
                        sum += parseIntParam(unique->params.at(0));
                    }
                }
                weight = static_cast<float>(sum);
            }
            weightings.push_back(weight);
            weightSum += weight;
        }
        if (weightSum <= 0.0f) {
            continue;
        }

        const models::ruleset::tile::TileResource* resourceToPlace =
            utils::randomWeighted(strategicResources, weightings, rng);
        tile->setTileResource(*resourceToPlace, false);
        tileData.placeImpact(
            mapregions::ImpactType::Strategic, *tile, rng.nextInt(2) + rng.nextInt(2));
        totalPlaced[resourceToPlace] = totalPlaced.at(resourceToPlace) + 1;
        ++minorDepositsAdded;
        if (minorDepositsAdded >= minorDepositsToAdd) {
            break;
        }
    }
}

void StrategicBonusResourcePlacementLogic::placeSmallDepositsOfModernStrategicResourcesOnCityStates(
    const models::ruleset::Ruleset& ruleset,
    const std::vector<const models::ruleset::tile::TileResource*>& strategicResources,
    TileMap& tileMap,
    std::unordered_map<const models::ruleset::tile::TileResource*, int>& totalPlaced,
    mapregions::TileDataMap& tileData) {
    models::ruleset::unique::GameContext::Params rngParams{};
    rngParams.gameInfo = tileMap.gameInfo;
    gdx::Random rng = models::ruleset::unique::GameContext(rngParams).stateBasedRandom(
        "StrategicBonusResourcePlacementLogic.placeSmallDepositsOfModernStrategicResourcesOnCityStates");

    if (ruleset.eras.empty()) {
        return;
    }

    bool hasEra = false;
    int lastEra = 0;
    for (const auto& [eraName, era] : ruleset.eras) {
        (void)eraName;
        if (!hasEra || era.eraNumber > lastEra) {
            lastEra = era.eraNumber;
            hasEra = true;
        }
    }

    std::vector<const models::ruleset::tile::TileResource*> modernOptions;
    for (const models::ruleset::tile::TileResource* resource : strategicResources) {
        if (!resource->revealedBy.has_value()) {
            continue;
        }
        const auto& techPtr = ruleset.technologies.at(*resource->revealedBy);
        if (techPtr == nullptr) {
            throw std::runtime_error(
                "Missing technology '" + *resource->revealedBy + "' referenced by resource '" +
                resource->name + "'");
        }
        const models::ruleset::tech::Era& era = ruleset.eras.at(techPtr->era());
        if (era.eraNumber >= lastEra / 2) {
            modernOptions.push_back(resource);
        }
    }

    if (!modernOptions.empty()) {
        for (const auto& [nationKey, startSet] : tileMap.startingLocationsByNation) {
            if (startSet.empty()) {
                continue;
            }
            if (!resolveIsCityState(tileMap, nationKey, ruleset)) {
                continue;
            }
            tile::Tile* cityStateLocation = *startSet.begin();
            if (cityStateLocation == nullptr) {
                continue;
            }
            const models::ruleset::tile::TileResource* resourceToPlace = rng.random(modernOptions);
            totalPlaced[resourceToPlace] =
                totalPlaced.at(resourceToPlace) +
                MapRegionResources::tryAddingResourceToTiles(
                    tileData,
                    *resourceToPlace,
                    1,
                    cityStateLocation->getTilesInDistanceRange(1, 3));
        }
    }
}

void StrategicBonusResourcePlacementLogic::placeMajorDepositsOnLand(
    const models::ruleset::Ruleset& ruleset,
    const RuleListsMap& ruleLists,
    std::unordered_map<const models::ruleset::tile::TileResource*, int>& totalPlaced,
    mapregions::TileDataMap& tileData,
    bool fallbackStrategic) {
    for (const auto& [terrainName, terrain] : ruleset.terrains) {
        (void)terrainName;
        if (terrain.type == models::ruleset::tile::TerrainType::Water) {
            continue;
        }
        // Figure out if we generated a list for this terrain
        const models::ruleset::unique::Unique terrainRule =
            mapregions::getTerrainRule(terrain, ruleset);
        const std::vector<tile::Tile*>* list = findRuleListByText(ruleLists, terrainRule.text);
        if (list == nullptr) {
            continue; // If not, the terrain can be safely skipped
        }
        const auto placed = MapRegionResources::placeMajorDeposits(
            tileData, ruleset, *list, terrain, fallbackStrategic, 2, 2);
        // Mirrors Kotlin `totalPlaced += placed` (MutableMap.putAll)
        for (const auto& [res, count] : placed) {
            totalPlaced[res] = count;
        }
    }
}

StrategicBonusResourcePlacementLogic::RuleListsMap
StrategicBonusResourcePlacementLogic::buildRuleLists(
    const models::ruleset::Ruleset& ruleset,
    const TileMap& tileMap,
    const std::vector<mapregions::Region*>& regions,
    bool fallbackStrategic,
    const std::vector<const models::ruleset::tile::TileResource*>& strategicResources) {
    RuleListsMap ruleLists; // For rule-based generation

    // Figure out which rules (sets of conditionals) need lists built
    for (const auto& [resName, resource] : ruleset.tileResources) {
        (void)resName;
        if (resource.resourceType != models::ruleset::tile::ResourceType::Strategic &&
            resource.resourceType != models::ruleset::tile::ResourceType::Bonus) {
            continue;
        }

        for (const models::ruleset::unique::Unique& rule : resource.uniqueObjects()) {
            if (rule.type != models::ruleset::unique::UniqueType::ResourceFrequency &&
                rule.type != models::ruleset::unique::UniqueType::ResourceWeighting &&
                rule.type != models::ruleset::unique::UniqueType::MinorDepositWeighting) {
                continue;
            }

            // Weed out some clearly impossible rules straight away to save time later
            const bool impossible = std::any_of(
                rule.modifiers.begin(),
                rule.modifiers.end(),
                [&tileMap, &regions](const models::ruleset::unique::Unique& conditional) {
                    if (conditional.type ==
                            models::ruleset::unique::UniqueType::ConditionalOnWaterMaps &&
                        !tileMap.usingArchipelagoRegions()) {
                        return true;
                    }
                    if (conditional.type ==
                            models::ruleset::unique::UniqueType::ConditionalInRegionOfType &&
                        std::none_of(
                            regions.begin(),
                            regions.end(),
                            [&conditional](const mapregions::Region* region) {
                                return region != nullptr && region->type == conditional.params.at(0);
                            })) {
                        return true;
                    }
                    if (conditional.type ==
                            models::ruleset::unique::UniqueType::ConditionalInRegionExceptOfType &&
                        std::all_of(
                            regions.begin(),
                            regions.end(),
                            [&conditional](const mapregions::Region* region) {
                                return region != nullptr && region->type == conditional.params.at(0);
                            })) {
                        return true;
                    }
                    return false;
                });
            if (impossible) {
                continue;
            }

            models::ruleset::unique::Unique simpleRule = mapregions::anonymizeUnique(rule);
            // Need to do text comparison since the uniques will not be equal otherwise
            if (!hasRuleListText(ruleLists, simpleRule.text)) {
                ruleLists.insertOrAssign(std::move(simpleRule), std::vector<tile::Tile*>{});
            }
        }
    }

    // Make up some rules for placing strategics in a fallback situation
    if (fallbackStrategic) {
        gdx::OrderedSet<const models::ruleset::tile::Terrain*> interestingTerrains;
        for (const models::ruleset::tile::TileResource* res : strategicResources) {
            for (const std::string& terrainName : res->terrainsCanBeFoundOn) {
                interestingTerrains.insert(&ruleset.terrains.at(terrainName));
            }
        }
        for (const models::ruleset::tile::Terrain* terrain : interestingTerrains) {
            models::ruleset::unique::Unique fallbackRule =
                (terrain->type == models::ruleset::tile::TerrainType::TerrainFeature)
                    ? models::ruleset::unique::Unique("RULE <in [" + terrain->name + "] tiles>")
                    : models::ruleset::unique::Unique(
                          "RULE <in [{Featureless} {" + terrain->name + "}] tiles>");
            // Need to do text comparison since the uniques will not be equal otherwise
            if (!hasRuleListText(ruleLists, fallbackRule.text)) {
                ruleLists.insertOrAssign(std::move(fallbackRule), std::vector<tile::Tile*>{});
            }
        }
    }

    return ruleLists;
}

} // namespace unciv::logic::map::mapgenerator::resourceplacement
