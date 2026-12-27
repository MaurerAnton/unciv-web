#pragma once

#include "unciv/logic/map/mapgenerator/mapregions/MapRegions.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"

#include <unordered_map>
#include <vector>

namespace unciv::logic::map::mapgenerator::resourceplacement {

/**
 * Deals with the internals of *how* to place resources in tiles.
 * Does not contain the logic of *when* to do so.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.resourceplacement.MapRegionResources` 1:1.
 */
class MapRegionResources {
public:
    MapRegionResources() = delete;

    /**
     * Given a [tileList] and possible [resourceOptions], places a resource on every [frequency]
     * tiles. Tries to avoid impacts, falling back to lowest impact otherwise.
     * Goes through the list in order, so callers should pre-shuffle [tileList].
     * Assumes all tiles in [tileList] are of the same terrain type when generating weightings
     * (irrelevant if only one option).
     *
     * @return a map of the resources in [resourceOptions] to the number placed.
     */
    static std::unordered_map<const models::ruleset::tile::TileResource*, int>
    placeResourcesInTiles(
        mapregions::TileDataMap& tileData,
        int frequency,
        const std::vector<tile::Tile*>& tileList,
        const std::vector<const models::ruleset::tile::TileResource*>& resourceOptions,
        int baseImpact = 0,
        int randomImpact = 0,
        bool majorDeposit = false);

    /**
     * Attempts to place [amount] copies of [resource] on [tiles], checking tiles in order.
     * A [ratio] below 1 skips some tiles (e.g. ratio = 0.25 puts a resource on every 4th
     * eligible tile). Can optionally respect impact flags, and places impact if
     * `baseImpact + randomImpact >= 0`.
     *
     * @return number of placed resources.
     */
    static int tryAddingResourceToTiles(
        mapregions::TileDataMap& tileData,
        const models::ruleset::tile::TileResource& resource,
        int amount,
        const std::vector<tile::Tile*>& tiles,
        float ratio = 1.0f,
        bool respectImpacts = false,
        int baseImpact = -1,
        int randomImpact = 0,
        bool majorDeposit = false);

    /**
     * Attempts to place major deposits in a [tileList] consisting exclusively of [terrain] tiles.
     * Lifted out of the main function to allow postponing water resources.
     *
     * @return a map of resource types to placed deposit counts.
     */
    static std::unordered_map<const models::ruleset::tile::TileResource*, int> placeMajorDeposits(
        mapregions::TileDataMap& tileData,
        const models::ruleset::Ruleset& ruleset,
        const std::vector<tile::Tile*>& tileList,
        const models::ruleset::tile::Terrain& terrain,
        bool fallbackWeightings,
        int baseImpact,
        int randomImpact);

    /**
     * Registers `MapRegionResources` callbacks on `StartNormalizer::RuntimeHooks`
     * while preserving any hooks already installed.
     */
    static void registerRuntimeHooks();
};

} // namespace unciv::logic::map::mapgenerator::resourceplacement
