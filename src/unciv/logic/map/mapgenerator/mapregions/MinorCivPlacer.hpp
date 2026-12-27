#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MapRegions.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/Region.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::logic::map::mapgenerator::mapregions {

/**
 * Assigns minor civilizations (city-states) to regions or uninhabited continents
 * and places their starting locations while respecting start biases and impact spacing.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.mapregions.MinorCivPlacer` 1:1.
 */
class MinorCivPlacer {
public:
    /**
     * Optional runtime callbacks decoupling `MinorCivPlacer` from forward-declared `Civilization`.
     * Callbacks overlapping with `MapRegions::RuntimeHooks`, `Tile::RuntimeHooks`,
     * `TileMap::RuntimeHooks`, or `GameContext::RuntimeHooks` automatically fall back to those
     * hooks when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `civ.civID`. */
        std::function<std::string(const civilization::Civilization& civ)> getCivId;

        /** Mirrors `civ.civName`. */
        std::function<std::string(const civilization::Civilization& civ)> getCivName;

        /** Mirrors `&civ.nation`. Falls back to `ruleset.nations.getPtr(getCivName(civ))`. */
        std::function<const models::ruleset::nation::Nation*(const civilization::Civilization& civ)>
            getCivNation;

        /** Mirrors `civ.state`. Falls back to `GameContext(&civ)`. */
        std::function<models::ruleset::unique::GameContext(const civilization::Civilization& civ)>
            getCivState;

        /** Mirrors `civ.getGameContextForStartBias()`. */
        std::function<models::ruleset::unique::GameContext(const civilization::Civilization& civ)>
            getCivGameContextForStartBias;
    };

    /**
     * Assigns [civs] to regions or "uninhabited" land and places them. Depends on
     * assignLuxuries having been called previously.
     * Note: can silently fail to place all city states if there is too little room.
     * Currently our GameStarter fills out with random city states, Civ V behavior is to
     * forget about the discarded city states entirely.
     */
    static void placeMinorCivs(const std::vector<Region*>& regions,
                               TileMap& tileMap,
                               const std::vector<civilization::Civilization*>& civs,
                               TileDataMap& tileData,
                               const models::ruleset::Ruleset& ruleset);

    static void placeMinorCivs(const std::vector<std::shared_ptr<Region>>& regions,
                               TileMap& tileMap,
                               const std::vector<civilization::Civilization*>& civs,
                               TileDataMap& tileData,
                               const models::ruleset::Ruleset& ruleset);

    /** Prefer tiles matching positive start biases; drop tiles matching `Avoid [filter]`. */
    static std::vector<tile::Tile*> filterTilesByStartBias(
        const std::vector<tile::Tile*>& tiles,
        const gdx::OrderedSet<std::string>& startBiases);

    static std::vector<tile::Tile*> filterTilesByStartBias(
        const std::vector<tile::Tile*>& tiles,
        const std::vector<std::string>& startBiases);

    /** True when nation or city-state type start bias includes Coast. */
    static bool prefersCoastalStart(const civilization::Civilization& civ,
                                    const models::ruleset::Ruleset& ruleset);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void spreadCityStatesBetweenHabitedAndUninhabited(
        TileMap& tileMap,
        const std::vector<Region*>& regions,
        const TileDataMap& tileData,
        std::vector<tile::Tile*>& uninhabitedCoastal,
        std::vector<tile::Tile*>& uninhabitedHinterland,
        const std::vector<civilization::Civilization*>& civs,
        std::vector<civilization::Civilization*>& unassignedCivs,
        std::vector<civilization::Civilization*>& civAssignedToUninhabited,
        const models::ruleset::Ruleset& ruleset);

    /**
     * If there are still unassigned minor civs, assign extra ones to regions that share their
     * luxury type with two others, as compensation.
     */
    static void assignCityStatesToRegionsWithCommonLuxuries(
        const std::vector<Region*>& regions,
        std::vector<civilization::Civilization*>& unassignedCivs);

    /** Add one extra to each region as long as there are enough to go around. */
    static void spreadCityStatesEvenlyBetweenRegions(
        std::vector<civilization::Civilization*>& unassignedCivs,
        const std::vector<Region*>& regions);

    /**
     * At this point there are for sure fewer remaining city states than regions.
     * Sort regions by fertility and put extra city states in the worst ones.
     */
    static void assignRemainingCityStatesToWorstFertileRegions(
        const std::vector<Region*>& regions,
        std::vector<civilization::Civilization*>& unassignedCivs);

    /** Actually place the minor civs, after they have been sorted into groups and assigned to regions. */
    static void placeAssignedMinorCivs(
        std::vector<civilization::Civilization*>& civAssignedToUninhabited,
        TileMap& tileMap,
        std::vector<tile::Tile*>& uninhabitedCoastal,
        TileDataMap& tileData,
        const models::ruleset::Ruleset& ruleset,
        std::vector<tile::Tile*>& uninhabitedHinterland,
        const std::vector<Region*>& regions);

    static std::vector<civilization::Civilization*> assignMinorCivsDirectlyToRegions(
        const std::vector<civilization::Civilization*>& civs,
        const std::vector<Region*>& regions);

    /**
     * Attempts to place civs from [civsToPlace] in tiles from [tileList]. Assumes that
     * [tileList] is pre-vetted and only contains habitable land tiles.
     * Respects start biases (nation field + StartBias uniques on nation / CityStateType),
     * including `Avoid [terrainFilter]`, same idea as GameStarter major placement.
     * Will modify both [civsToPlace] and [tileList] as it goes.
     */
    static void tryPlaceMinorCivsInTiles(
        std::vector<civilization::Civilization*>& civsToPlace,
        TileMap& tileMap,
        std::vector<tile::Tile*>& tileList,
        TileDataMap& tileData,
        const models::ruleset::Ruleset& ruleset);

    static bool canPlaceMinorCiv(const tile::Tile& tile, const TileDataMap& tileData);

    static void placeMinorCiv(const civilization::Civilization& civ,
                              TileMap& tileMap,
                              tile::Tile& tile,
                              TileDataMap& tileData,
                              const models::ruleset::Ruleset& ruleset);
};

} // namespace unciv::logic::map::mapgenerator::mapregions
