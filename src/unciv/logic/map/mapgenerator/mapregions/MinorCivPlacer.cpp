#include "unciv/logic/map/mapgenerator/mapregions/MinorCivPlacer.hpp"

#include "unciv/logic/map/mapgenerator/mapregions/StartNormalizer.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::logic::map::mapgenerator::mapregions {

namespace {

std::mutex& minorCivPlacerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MinorCivPlacer::RuntimeHooks& minorCivPlacerHooksSlot() {
    static MinorCivPlacer::RuntimeHooks hooks;
    return hooks;
}

MinorCivPlacer::RuntimeHooks currentMinorCivPlacerHooks() {
    std::lock_guard<std::mutex> lock(minorCivPlacerHooksMutex());
    return minorCivPlacerHooksSlot();
}

std::string resolveCivId(const civilization::Civilization& civ) {
    const auto hooks = currentMinorCivPlacerHooks();
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    const auto mapRegionHooks = MapRegions::getRuntimeHooks();
    if (mapRegionHooks.getCivId) {
        return mapRegionHooks.getCivId(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    const auto tileMapHooks = TileMap::getRuntimeHooks();
    if (tileMapHooks.getCivId) {
        return tileMapHooks.getCivId(civ);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivId) {
        if (auto id = ctxHooks.getCivId(&civ)) {
            return *id;
        }
    }
    throw std::runtime_error(
        "MinorCivPlacer requires RuntimeHooks::getCivId (or MapRegions/Tile/TileMap/GameContext hook) to be registered");
}

std::string resolveCivName(const civilization::Civilization& civ) {
    const auto hooks = currentMinorCivPlacerHooks();
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    const auto mapRegionHooks = MapRegions::getRuntimeHooks();
    if (mapRegionHooks.getCivName) {
        return mapRegionHooks.getCivName(civ);
    }
    return resolveCivId(civ);
}

const models::ruleset::nation::Nation& resolveCivNation(const civilization::Civilization& civ,
                                                        const models::ruleset::Ruleset& ruleset) {
    const auto hooks = currentMinorCivPlacerHooks();
    if (hooks.getCivNation) {
        if (const models::ruleset::nation::Nation* nation = hooks.getCivNation(civ)) {
            return *nation;
        }
    }
    const std::string civName = resolveCivName(civ);
    const models::ruleset::nation::Nation* nation = ruleset.nations.getPtr(civName);
    if (nation == nullptr) {
        throw std::runtime_error(
            "MinorCivPlacer could not resolve Nation for civilization '" + civName + "'");
    }
    return *nation;
}

models::ruleset::unique::GameContext resolveCivState(const civilization::Civilization& civ) {
    const auto hooks = currentMinorCivPlacerHooks();
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    const auto mapRegionHooks = MapRegions::getRuntimeHooks();
    if (mapRegionHooks.getCivState) {
        return mapRegionHooks.getCivState(civ);
    }
    return models::ruleset::unique::GameContext(const_cast<civilization::Civilization*>(&civ));
}

models::ruleset::unique::GameContext resolveCivGameContextForStartBias(
    const civilization::Civilization& civ) {
    const auto hooks = currentMinorCivPlacerHooks();
    if (hooks.getCivGameContextForStartBias) {
        return hooks.getCivGameContextForStartBias(civ);
    }
    const auto mapRegionHooks = MapRegions::getRuntimeHooks();
    if (mapRegionHooks.getCivGameContextForStartBias) {
        return mapRegionHooks.getCivGameContextForStartBias(civ);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        if (GameInfo* gi = ctxHooks.getCivGameInfo(&civ)) {
            models::ruleset::unique::GameContext::Params params{};
            params.gameInfo = gi;
            return models::ruleset::unique::GameContext(params);
        }
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        if (GameInfo* gi = tileHooks.getCivGameInfo(civ)) {
            models::ruleset::unique::GameContext::Params params{};
            params.gameInfo = gi;
            return models::ruleset::unique::GameContext(params);
        }
    }
    return models::ruleset::unique::GameContext::ignoreConditionalsContext();
}

gdx::OrderedSet<std::string> resolveStartBias(const civilization::Civilization& civ,
                                              const models::ruleset::Ruleset& ruleset) {
    const models::ruleset::nation::Nation& nation = resolveCivNation(civ, ruleset);
    return nation.getStartBias(ruleset, resolveCivGameContextForStartBias(civ));
}

template <typename BiasRange>
std::vector<tile::Tile*> filterTilesByStartBiasImpl(const std::vector<tile::Tile*>& tiles,
                                                    const BiasRange& startBiases) {
    std::vector<tile::Tile*> preferred = tiles;
    for (const std::string& startBias : startBiases) {
        std::vector<tile::Tile*> nextPreferred;
        nextPreferred.reserve(preferred.size());
        if (models::translations::equalsPlaceholderText(startBias, "Avoid []")) {
            const auto params = models::translations::getPlaceholderParameters(startBias);
            const std::string& tileToAvoid = params.at(0);
            for (tile::Tile* tile : preferred) {
                if (tile == nullptr) {
                    continue;
                }
                const auto nearby = tile->getTilesInDistance(1);
                const bool noneMatches = std::none_of(
                    nearby.begin(),
                    nearby.end(),
                    [&tileToAvoid](const tile::Tile* t) {
                        return t != nullptr && t->matchesTerrainFilter(tileToAvoid, nullptr);
                    });
                if (noneMatches) {
                    nextPreferred.push_back(tile);
                }
            }
        } else {
            for (tile::Tile* tile : preferred) {
                if (tile == nullptr) {
                    continue;
                }
                const auto nearby = tile->getTilesInDistance(1);
                const bool anyMatches = std::any_of(
                    nearby.begin(),
                    nearby.end(),
                    [&startBias](const tile::Tile* t) {
                        return t != nullptr && t->matchesTerrainFilter(startBias, nullptr);
                    });
                if (anyMatches) {
                    nextPreferred.push_back(tile);
                }
            }
        }
        preferred = std::move(nextPreferred);
    }
    return preferred;
}

} // namespace

void MinorCivPlacer::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(minorCivPlacerHooksMutex());
    minorCivPlacerHooksSlot() = std::move(hooks);
}

MinorCivPlacer::RuntimeHooks MinorCivPlacer::getRuntimeHooks() {
    return currentMinorCivPlacerHooks();
}

void MinorCivPlacer::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(minorCivPlacerHooksMutex());
    minorCivPlacerHooksSlot() = RuntimeHooks{};
}

void MinorCivPlacer::placeMinorCivs(const std::vector<std::shared_ptr<Region>>& regions,
                                    TileMap& tileMap,
                                    const std::vector<civilization::Civilization*>& civs,
                                    TileDataMap& tileData,
                                    const models::ruleset::Ruleset& ruleset) {
    std::vector<Region*> regionPtrs;
    regionPtrs.reserve(regions.size());
    for (const auto& reg : regions) {
        if (reg != nullptr) {
            regionPtrs.push_back(reg.get());
        }
    }
    placeMinorCivs(regionPtrs, tileMap, civs, tileData, ruleset);
}

void MinorCivPlacer::placeMinorCivs(const std::vector<Region*>& regions,
                                    TileMap& tileMap,
                                    const std::vector<civilization::Civilization*>& civs,
                                    TileDataMap& tileData,
                                    const models::ruleset::Ruleset& ruleset) {
    if (civs.empty()) {
        return;
    }

    // Some but not all city states are assigned to regions directly. Determine the CS density.
    std::vector<civilization::Civilization*> unassignedCivs =
        assignMinorCivsDirectlyToRegions(civs, regions);

    // Some city states are assigned to "uninhabited" continents - unless it's an archipelago type map
    // (Because then every continent will have been assigned to a region anyway)
    std::vector<tile::Tile*> uninhabitedCoastal;
    std::vector<tile::Tile*> uninhabitedHinterland;
    std::vector<civilization::Civilization*> civAssignedToUninhabited;
    if (!tileMap.usingArchipelagoRegions()) {
        spreadCityStatesBetweenHabitedAndUninhabited(
            tileMap,
            regions,
            tileData,
            uninhabitedCoastal,
            uninhabitedHinterland,
            civs,
            unassignedCivs,
            civAssignedToUninhabited,
            ruleset);
    }

    assignCityStatesToRegionsWithCommonLuxuries(regions, unassignedCivs);
    spreadCityStatesEvenlyBetweenRegions(unassignedCivs, regions);
    assignRemainingCityStatesToWorstFertileRegions(regions, unassignedCivs);

    // After we've finished assigning, NOW we actually place them
    placeAssignedMinorCivs(
        civAssignedToUninhabited,
        tileMap,
        uninhabitedCoastal,
        tileData,
        ruleset,
        uninhabitedHinterland,
        regions);
}

void MinorCivPlacer::spreadCityStatesBetweenHabitedAndUninhabited(
    TileMap& tileMap,
    const std::vector<Region*>& regions,
    const TileDataMap& tileData,
    std::vector<tile::Tile*>& uninhabitedCoastal,
    std::vector<tile::Tile*>& uninhabitedHinterland,
    const std::vector<civilization::Civilization*>& civs,
    std::vector<civilization::Civilization*>& unassignedCivs,
    std::vector<civilization::Civilization*>& civAssignedToUninhabited,
    const models::ruleset::Ruleset& ruleset) {
    std::unordered_set<int> uninhabitedContinents;
    for (const auto& [continentId, size] : tileMap.continentSizes) {
        if (size < 4) {
            continue; // Don't bother with tiny islands
        }
        const bool hasRegion = std::any_of(
            regions.begin(),
            regions.end(),
            [continentId](const Region* region) {
                return region != nullptr && region->continentID == continentId;
            });
        if (!hasRegion) {
            uninhabitedContinents.insert(continentId);
        }
    }

    int numInhabitedTiles = 0;
    int numUninhabitedTiles = 0;
    // Go through the entire map to build the data
    for (const std::shared_ptr<tile::Tile>& tilePtr : tileMap.values()) {
        tile::Tile* tile = tilePtr.get();
        if (tile == nullptr || !canPlaceMinorCiv(*tile, tileData)) {
            continue;
        }
        const int continent = tile->getContinent();
        if (uninhabitedContinents.find(continent) != uninhabitedContinents.end()) {
            if (tile->isAdjacentToCoast()) {
                uninhabitedCoastal.push_back(tile);
            } else {
                uninhabitedHinterland.push_back(tile);
            }
            ++numUninhabitedTiles;
        } else {
            ++numInhabitedTiles;
        }
    }

    // Determine how many minor civs to put on uninhabited continents.
    const int totalEligibleTiles = numInhabitedTiles + numUninhabitedTiles;
    const int maxByUninhabited =
        totalEligibleTiles > 0
            ? (3 * static_cast<int>(civs.size()) * numUninhabitedTiles) / totalEligibleTiles
            : 0;
    const int maxByRatio = (static_cast<int>(civs.size()) + 1) / 2;
    const int targetForUninhabited = std::min(maxByRatio, maxByUninhabited);

    // Prefer Coast-bias CS for wilderness slots (often coastal).
    std::vector<civilization::Civilization*> ordered;
    ordered.reserve(unassignedCivs.size());
    for (civilization::Civilization* civ : unassignedCivs) {
        if (civ != nullptr && prefersCoastalStart(*civ, ruleset)) {
            ordered.push_back(civ);
        }
    }
    for (civilization::Civilization* civ : unassignedCivs) {
        if (civ != nullptr && !prefersCoastalStart(*civ, ruleset)) {
            ordered.push_back(civ);
        }
    }

    const std::size_t takeCount =
        targetForUninhabited > 0
            ? std::min(ordered.size(), static_cast<std::size_t>(targetForUninhabited))
            : 0u;
    std::vector<civilization::Civilization*> civsToAssign(
        ordered.begin(), ordered.begin() + static_cast<std::ptrdiff_t>(takeCount));

    std::unordered_set<civilization::Civilization*> toRemove(
        civsToAssign.begin(), civsToAssign.end());
    unassignedCivs.erase(
        std::remove_if(unassignedCivs.begin(),
                       unassignedCivs.end(),
                       [&toRemove](civilization::Civilization* c) {
                           return toRemove.find(c) != toRemove.end();
                       }),
        unassignedCivs.end());

    civAssignedToUninhabited.insert(
        civAssignedToUninhabited.end(), civsToAssign.begin(), civsToAssign.end());
}

void MinorCivPlacer::assignCityStatesToRegionsWithCommonLuxuries(
    const std::vector<Region*>& regions,
    std::vector<civilization::Civilization*>& unassignedCivs) {
    if (unassignedCivs.empty()) {
        return;
    }

    std::vector<Region*> regionsWithCommonLuxuries;
    for (Region* region : regions) {
        if (region == nullptr) {
            continue;
        }
        const auto sameLuxuryCount = std::count_if(
            regions.begin(),
            regions.end(),
            [region](const Region* other) {
                return other != nullptr && other->luxury == region->luxury;
            });
        if (sameLuxuryCount >= 3) {
            regionsWithCommonLuxuries.push_back(region);
        }
    }

    // assign one civ each to regions with common luxuries if there are enough to go around
    if (!regionsWithCommonLuxuries.empty() &&
        regionsWithCommonLuxuries.size() <= unassignedCivs.size()) {
        for (Region* region : regionsWithCommonLuxuries) {
            civilization::Civilization* civToAssign = unassignedCivs.front();
            unassignedCivs.erase(unassignedCivs.begin());
            region->assignedMinorCivs.push_back(civToAssign);
        }
    }
}

void MinorCivPlacer::spreadCityStatesEvenlyBetweenRegions(
    std::vector<civilization::Civilization*>& unassignedCivs,
    const std::vector<Region*>& regions) {
    if (unassignedCivs.empty() || regions.empty()) {
        return;
    }
    while (unassignedCivs.size() >= regions.size()) {
        for (Region* region : regions) {
            civilization::Civilization* civToAssign = unassignedCivs.front();
            unassignedCivs.erase(unassignedCivs.begin());
            region->assignedMinorCivs.push_back(civToAssign);
        }
    }
}

void MinorCivPlacer::assignRemainingCityStatesToWorstFertileRegions(
    const std::vector<Region*>& regions,
    std::vector<civilization::Civilization*>& unassignedCivs) {
    if (unassignedCivs.empty() || regions.empty()) {
        return;
    }
    std::vector<Region*> sortedRegions = regions;
    std::stable_sort(
        sortedRegions.begin(),
        sortedRegions.end(),
        [](const Region* a, const Region* b) {
            return a->totalFertility < b->totalFertility;
        });

    const std::size_t count = std::min(unassignedCivs.size(), sortedRegions.size());
    for (std::size_t i = 0; i < count; ++i) {
        civilization::Civilization* civToAssign = unassignedCivs.front();
        unassignedCivs.erase(unassignedCivs.begin());
        sortedRegions[i]->assignedMinorCivs.push_back(civToAssign);
    }
}

void MinorCivPlacer::placeAssignedMinorCivs(
    std::vector<civilization::Civilization*>& civAssignedToUninhabited,
    TileMap& tileMap,
    std::vector<tile::Tile*>& uninhabitedCoastal,
    TileDataMap& tileData,
    const models::ruleset::Ruleset& ruleset,
    std::vector<tile::Tile*>& uninhabitedHinterland,
    const std::vector<Region*>& regions) {
    // All minor civs are assigned - now place them
    // First place the "uninhabited continent" ones, preferring coastal starts
    tryPlaceMinorCivsInTiles(
        civAssignedToUninhabited, tileMap, uninhabitedCoastal, tileData, ruleset);
    tryPlaceMinorCivsInTiles(
        civAssignedToUninhabited, tileMap, uninhabitedHinterland, tileData, ruleset);

    // Fallback to a random region for civs that couldn't be placed in the wilderness
    if (!regions.empty()) {
        for (civilization::Civilization* unplacedCiv : civAssignedToUninhabited) {
            if (unplacedCiv == nullptr) {
                continue;
            }
            gdx::Random rng =
                resolveCivState(*unplacedCiv).stateBasedRandom("MinorCivPlacer.placeAssignedMinorCivs");
            Region* chosenRegion =
                regions[static_cast<std::size_t>(rng.nextInt(static_cast<std::int32_t>(regions.size())))];
            chosenRegion->assignedMinorCivs.push_back(unplacedCiv);
        }
    }

    // Now place the ones assigned to specific regions.
    for (Region* region : regions) {
        if (region == nullptr) {
            continue;
        }
        std::vector<tile::Tile*> regionTiles = region->tiles.toVector();
        tryPlaceMinorCivsInTiles(
            region->assignedMinorCivs, tileMap, regionTiles, tileData, ruleset);
    }
}

std::vector<civilization::Civilization*> MinorCivPlacer::assignMinorCivsDirectlyToRegions(
    const std::vector<civilization::Civilization*>& civs,
    const std::vector<Region*>& regions) {
    std::vector<civilization::Civilization*> unassignedCivs = civs;
    gdx::Random::Default().shuffle(unassignedCivs);

    if (regions.empty()) {
        return unassignedCivs;
    }

    const float minorCivRatio =
        static_cast<float>(civs.size()) / static_cast<float>(regions.size());
    int minorCivPerRegion = 0;
    if (minorCivRatio > 14.0f) {
        minorCivPerRegion = 10;
    } else if (minorCivRatio > 11.0f) {
        minorCivPerRegion = 8;
    } else if (minorCivRatio > 8.0f) {
        minorCivPerRegion = 6;
    } else if (minorCivRatio > 5.7f) {
        minorCivPerRegion = 4;
    } else if (minorCivRatio > 4.35f) {
        minorCivPerRegion = 3;
    } else if (minorCivRatio > 2.7f) {
        minorCivPerRegion = 2;
    } else if (minorCivRatio > 1.35f) {
        minorCivPerRegion = 1;
    }

    if (minorCivPerRegion > 0) {
        for (Region* region : regions) {
            if (region == nullptr) {
                continue;
            }
            const std::size_t count =
                std::min(unassignedCivs.size(), static_cast<std::size_t>(minorCivPerRegion));
            std::vector<civilization::Civilization*> civsToAssign(
                unassignedCivs.begin(),
                unassignedCivs.begin() + static_cast<std::ptrdiff_t>(count));
            region->assignedMinorCivs.insert(
                region->assignedMinorCivs.end(), civsToAssign.begin(), civsToAssign.end());

            std::unordered_set<civilization::Civilization*> toRemove(
                civsToAssign.begin(), civsToAssign.end());
            unassignedCivs.erase(
                std::remove_if(unassignedCivs.begin(),
                               unassignedCivs.end(),
                               [&toRemove](civilization::Civilization* c) {
                                   return toRemove.find(c) != toRemove.end();
                               }),
                unassignedCivs.end());
        }
    }

    return unassignedCivs;
}

void MinorCivPlacer::tryPlaceMinorCivsInTiles(
    std::vector<civilization::Civilization*>& civsToPlace,
    TileMap& tileMap,
    std::vector<tile::Tile*>& tileList,
    TileDataMap& tileData,
    const models::ruleset::Ruleset& ruleset) {
    // More constrained biases (and coastal) first so they do not lose scarce matching tiles.
    std::stable_sort(
        civsToPlace.begin(),
        civsToPlace.end(),
        [&ruleset](const civilization::Civilization* a, const civilization::Civilization* b) {
            const std::size_t biasCountA = resolveStartBias(*a, ruleset).size();
            const std::size_t biasCountB = resolveStartBias(*b, ruleset).size();
            if (biasCountA != biasCountB) {
                return biasCountA > biasCountB;
            }
            const int coastalA = prefersCoastalStart(*a, ruleset) ? 1 : 0;
            const int coastalB = prefersCoastalStart(*b, ruleset) ? 1 : 0;
            return coastalA > coastalB;
        });

    while (!tileList.empty() && !civsToPlace.empty()) {
        civilization::Civilization* civToAdd = civsToPlace.front();
        const gdx::OrderedSet<std::string> startBiases = resolveStartBias(*civToAdd, ruleset);
        const std::vector<tile::Tile*> preferred = filterTilesByStartBias(tileList, startBiases);
        const std::vector<tile::Tile*>& pool = preferred.empty() ? tileList : preferred;

        models::ruleset::unique::GameContext::Params ctxParams{};
        ctxParams.gameInfo = tileMap.gameInfo;
        // Upstream string spelling preserved 1:1 for deterministic RNG hash compatibility.
        gdx::Random rng = models::ruleset::unique::GameContext(ctxParams)
                              .stateBasedRandom("MinorCivPlcer.tryPlaceMinorCivsInTiles");
        tile::Tile* chosenTile =
            pool[static_cast<std::size_t>(rng.nextInt(static_cast<std::int32_t>(pool.size())))];

        const auto tileIt = std::find(tileList.begin(), tileList.end(), chosenTile);
        if (tileIt != tileList.end()) {
            tileList.erase(tileIt);
        }

        const MapGenTileData* data = tileData[chosenTile];
        if (data == nullptr) {
            throw std::runtime_error(
                "Missing MapGenTileData for tile in MinorCivPlacer::tryPlaceMinorCivsInTiles");
        }
        // If the randomly chosen tile is too close to a player or a city state, discard it
        if (data->impacts.find(MapRegions::ImpactType::MinorCiv) != data->impacts.end()) {
            continue;
        }
        // Otherwise, go ahead and place the minor civ
        const auto civIt = std::find(civsToPlace.begin(), civsToPlace.end(), civToAdd);
        if (civIt != civsToPlace.end()) {
            civsToPlace.erase(civIt);
        }
        placeMinorCiv(*civToAdd, tileMap, *chosenTile, tileData, ruleset);
    }
}

std::vector<tile::Tile*> MinorCivPlacer::filterTilesByStartBias(
    const std::vector<tile::Tile*>& tiles,
    const gdx::OrderedSet<std::string>& startBiases) {
    return filterTilesByStartBiasImpl(tiles, startBiases);
}

std::vector<tile::Tile*> MinorCivPlacer::filterTilesByStartBias(
    const std::vector<tile::Tile*>& tiles,
    const std::vector<std::string>& startBiases) {
    return filterTilesByStartBiasImpl(tiles, startBiases);
}

bool MinorCivPlacer::prefersCoastalStart(const civilization::Civilization& civ,
                                         const models::ruleset::Ruleset& ruleset) {
    return resolveStartBias(civ, ruleset).contains("Coast");
}

bool MinorCivPlacer::canPlaceMinorCiv(const tile::Tile& tile, const TileDataMap& tileData) {
    if (tile.isWater || tile.isImpassible()) {
        return false;
    }
    const MapGenTileData* data = tileData[tile];
    if (data == nullptr) {
        throw std::runtime_error("Missing MapGenTileData for tile in MinorCivPlacer::canPlaceMinorCiv");
    }
    if (data->isJunk()) {
        return false;
    }
    const auto qualityUniques =
        tile.getBaseTerrain().getMatchingUniques(models::ruleset::unique::UniqueType::HasQuality);
    const bool hasUndesirable = std::any_of(
        qualityUniques.begin(),
        qualityUniques.end(),
        [](const models::ruleset::unique::Unique* unique) {
            return unique != nullptr && !unique->params.empty() && unique->params[0] == "Undesirable";
        });
    if (hasUndesirable) {
        return false; // So we don't get snow hills
    }
    return tile.neighbors().size() == 6; // Avoid map edges
}

void MinorCivPlacer::placeMinorCiv(const civilization::Civilization& civ,
                                   TileMap& tileMap,
                                   tile::Tile& tile,
                                   TileDataMap& tileData,
                                   const models::ruleset::Ruleset& ruleset) {
    tileMap.addStartingLocation(resolveCivId(civ), tile);
    tileData.placeImpact(MapRegions::ImpactType::MinorCiv, tile, 4);
    tileData.placeImpact(MapRegions::ImpactType::Luxury, tile, 3);
    tileData.placeImpact(MapRegions::ImpactType::Strategic, tile, 0);
    tileData.placeImpact(MapRegions::ImpactType::Bonus, tile, 3);

    StartNormalizer::normalizeStart(tile, tileMap, tileData, ruleset, true);
}

} // namespace unciv::logic::map::mapgenerator::mapregions
