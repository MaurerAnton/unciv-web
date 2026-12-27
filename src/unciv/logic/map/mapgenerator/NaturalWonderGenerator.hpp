#pragma once

#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerationRandomness.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"

#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace unciv::logic::map::mapgenerator {

/**
 * Selects and places Natural Wonders across a [TileMap] respecting weights,
 * minimum spacing from starting locations and other wonders, group sizes,
 * placement uniques, and neighbor terrain conversions.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.NaturalWonderGenerator` 1:1.
 */
class NaturalWonderGenerator {
public:
    const models::ruleset::Ruleset& ruleset;
    MapGenerationRandomness& randomness;

    NaturalWonderGenerator(const models::ruleset::Ruleset& rulesetArg,
                           MapGenerationRandomness& randomnessArg);

    /**
     * Attempts to spawn natural wonders on [tileMap] in ascending order of candidate
     * tile count, with fallback selection from remaining unchosen wonders.
     */
    void spawnNaturalWonders(TileMap& tileMap);

    /**
     * Places [wonder] on [location], clearing incompatible terrain features, resources,
     * and improvements, setting `turnsInto` base terrain if specified, and applying any
     * `NaturalWonderConvertNeighbors` uniques to adjacent tiles.
     */
    static void placeNaturalWonder(const models::ruleset::tile::Terrain& wonder,
                                   tile::Tile& location);

    /**
     * Evaluates all Natural Wonder / terrain feature placement uniques
     * (`NaturalWonderNeighborCount`, `NaturalWonderNeighborsRange`,
     * `NaturalWonderSmallerLandmass`, `NaturalWonderLargerLandmass`,
     * `NaturalWonderLatitude`) on [tile].
     */
    static bool fitsTerrainUniques(
        const models::ruleset::tile::Terrain& naturalWonderOrTerrainFeature,
        const tile::Tile& tile);

    /**
     * Registers `UniqueTriggerActivation::RuntimeHooks::placeNaturalWonderOnTile` if unset.
     */
    static void registerRuntimeHooks();

private:
    std::vector<tile::Tile*> getCandidateTilesForWonder(
        TileMap& tileMap,
        const models::ruleset::tile::Terrain& naturalWonder,
        const std::unordered_set<tile::Tile*>& tilesTooCloseToSpawnLocations) const;

    bool trySpawnOnSuitableLocation(const std::vector<tile::Tile*>& suitableLocations,
                                    const models::ruleset::tile::Terrain& wonder);

    static int getIntParam(const models::ruleset::unique::Unique& unique, int index);
    static void removeLakesNextToFutureCoast(tile::Tile& tile,
                                             const models::ruleset::tile::Terrain& coastTerrain);
    static bool matchesWonderFilter(const tile::Tile& tile, std::string_view filter);
    static void clearTile(tile::Tile& tile, const std::vector<std::string>& exceptFeatures = {});

    std::unordered_set<tile::Tile*> blockedTiles_;
};

} // namespace unciv::logic::map::mapgenerator
