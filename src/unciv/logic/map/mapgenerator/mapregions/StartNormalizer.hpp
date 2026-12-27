#pragma once

#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MapRegions.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <functional>
#include <unordered_map>
#include <vector>

namespace unciv::logic::map::mapgenerator::mapregions {

/**
 * Ensures that starting positions of civs have enough yield that they aren't at a disadvantage.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.mapregions.StartNormalizer` 1:1.
 */
class StartNormalizer {
public:
    /**
     * Optional runtime callbacks allowing `MapRegionResources` to plug in directly once linked,
     * while a complete standalone implementation matching `MapRegionResources` is used when unset.
     */
    struct RuntimeHooks {
        /** Mirrors `MapRegionResources.tryAddingResourceToTiles(...)`. */
        std::function<int(TileDataMap& tileData,
                          const models::ruleset::tile::TileResource& resource,
                          int amount,
                          const std::vector<tile::Tile*>& tiles,
                          float ratio,
                          bool respectImpacts,
                          int baseImpact,
                          int randomImpact,
                          bool majorDeposit)>
            tryAddingResourceToTiles;

        /** Mirrors `MapRegionResources.placeResourcesInTiles(...)`. */
        std::function<std::unordered_map<const models::ruleset::tile::TileResource*, int>(
            TileDataMap& tileData,
            int frequency,
            const std::vector<tile::Tile*>& tileList,
            const std::vector<const models::ruleset::tile::TileResource*>& resourceOptions,
            int baseImpact,
            int randomImpact,
            bool majorDeposit)>
            placeResourcesInTiles;
    };

    /**
     * Attempts to improve the start on [startTile] as needed to make it decent.
     * Relies on startPosition having been set previously.
     * Assumes unchanged baseline values i.e. citizens eat 2 food each, similar production costs.
     * If [isMinorCiv] is true, different weightings will be used.
     */
    static void normalizeStart(tile::Tile& startTile,
                               TileMap& tileMap,
                               TileDataMap& tileData,
                               const models::ruleset::Ruleset& ruleset,
                               bool isMinorCiv);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void normalizeProduction(tile::Tile& startTile,
                                    bool isMinorCiv,
                                    const models::ruleset::Ruleset& ruleset,
                                    TileDataMap& tileData);

    static void placeStrategicBalanceResources(tile::Tile& startTile,
                                               const models::ruleset::Ruleset& ruleset,
                                               TileDataMap& tileData);

    /** Check for very food-heavy starts that might still need some stone to help with production. */
    static void addProductionBonuses(tile::Tile& startTile,
                                     const models::ruleset::Ruleset& ruleset);

    static int calculateFoodBonusesNeeded(tile::Tile& startTile,
                                          bool minorCiv,
                                          const models::ruleset::Ruleset& ruleset,
                                          const TileMap& tileMap);

    static void placeFoodBonuses(bool minorCiv,
                                 tile::Tile& startTile,
                                 const models::ruleset::Ruleset& ruleset,
                                 int foodBonusesNeeded);

    static float getPotentialYield(const tile::Tile& tile,
                                   models::stats::Stat stat,
                                   bool unimproved = false);
};

} // namespace unciv::logic::map::mapgenerator::mapregions
