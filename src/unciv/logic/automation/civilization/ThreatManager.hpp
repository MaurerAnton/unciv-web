#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/automation/civilization/AutomationCache.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <functional>
#include <unordered_set>
#include <utility>
#include <vector>

// Forward declarations for higher-layer view wrappers in their exact upstream namespace.
namespace unciv::view {
class CivView;
class MapUnitView;
class TileView;
} // namespace unciv::view

namespace unciv::logic::automation::civilization {

/**
 * Handles optimized operations related to finding threats or allies in an area.
 * Cached results live in the [AutomationCache] that is passed in.
 *
 * Mirrors `com.unciv.logic.automation.civilization.ThreatManager` 1:1.
 */
class ThreatManager {
public:
    ThreatManager() = delete;

    /**
     * Optional runtime callbacks allowing higher-layer `unciv::view::*` overloads to unwrap
     * views without creating a circular dependency from `logic::automation` to `view`.
     */
    struct RuntimeHooks {
        /** Mirrors `civView.getCiv()`. */
        std::function<const logic::civilization::Civilization*(const view::CivView&)>
            getCivViewCiv;

        /** Mirrors `tileView.unwrap()`. */
        std::function<map::tile::Tile*(const view::TileView&)> getTileViewTile;

        /** Mirrors `unitView.unwrap()`. */
        std::function<const map::mapunit::MapUnit*(const view::MapUnitView&)> getMapUnitViewUnit;
    };

    /**
     * Gets the distance to the closest visible enemy unit or city.
     * The result value is cached in [cache]; subsequent calls with the same or smaller range
     * reuse the cached search progress.
     *
     * Mirrors `ThreatManager.getDistanceToClosestEnemyUnit`.
     */
    static int getDistanceToClosestEnemyUnit(const logic::civilization::Civilization& civ,
                                             AutomationCache& cache,
                                             map::tile::Tile& tile,
                                             int maxDist,
                                             bool takeLargerValues = true);
    static int getDistanceToClosestEnemyUnit(const view::CivView& civView,
                                             AutomationCache& cache,
                                             const view::TileView& tileView,
                                             int maxDist,
                                             bool takeLargerValues = true);

    /**
     * Returns all tiles with enemy units or enemy city centers on them within [maxDist].
     * Every returned tile is guaranteed to currently have a military enemy.
     * Also populates and updates [cache] for [getDistanceToClosestEnemyUnit].
     *
     * Mirrors `ThreatManager.getTilesWithEnemyUnitsInDistance`.
     */
    static std::vector<map::tile::Tile*> getTilesWithEnemyUnitsInDistance(
        const logic::civilization::Civilization& civ,
        AutomationCache& cache,
        map::tile::Tile& tile,
        int maxDist);
    static std::vector<map::tile::Tile*> getTilesWithEnemyUnitsInDistance(
        const view::CivView& civView,
        AutomationCache& cache,
        const view::TileView& tileView,
        int maxDist);

    /**
     * Returns all visible enemy military units on [tilesWithEnemyUnitsInDistance].
     *
     * Mirrors `ThreatManager.getEnemyUnitsOnTiles`.
     */
    static std::vector<map::mapunit::MapUnit*> getEnemyUnitsOnTiles(
        const logic::civilization::Civilization& civ,
        const std::vector<map::tile::Tile*>& tilesWithEnemyUnitsInDistance);

    /**
     * Returns the set of explored tiles within attack range of nearby enemy military units,
     * bombardment range of nearby enemy cities, or causing end-of-turn terrain damage to [unit].
     *
     * Mirrors `ThreatManager.getDangerousTiles`.
     */
    static std::unordered_set<map::tile::Tile*> getDangerousTiles(
        AutomationCache& cache,
        const map::mapunit::MapUnit& unit,
        int distance = 3);
    static std::unordered_set<map::tile::Tile*> getDangerousTiles(
        AutomationCache& cache,
        const view::MapUnitView& unitView,
        int distance = 3);

    /**
     * Returns `true` if [tile] has a visible enemy military unit or is an explored enemy city center.
     *
     * Mirrors `ThreatManager.doesTileHaveMilitaryEnemy`.
     */
    static bool doesTileHaveMilitaryEnemy(const logic::civilization::Civilization& civ,
                                          const map::tile::Tile& tile);
    static bool doesTileHaveMilitaryEnemy(const view::CivView& civView,
                                          const view::TileView& tileView);

    /**
     * Returns pairs `(ourCity, foreignCity)` of our cities and neighboring cities belonging
     * to other civilizations.
     *
     * Mirrors `ThreatManager.getNeighboringCitiesOfOtherCivs`.
     */
    static std::vector<std::pair<logic::city::City*, logic::city::City*>>
    getNeighboringCitiesOfOtherCivs(const logic::civilization::Civilization& civ);
    static std::vector<std::pair<logic::city::City*, logic::city::City*>>
    getNeighboringCitiesOfOtherCivs(const view::CivView& civView);

    /**
     * Returns all known civilizations owning at least one city neighboring one of [civ]'s cities.
     *
     * Mirrors `ThreatManager.getNeighboringCivilizations`.
     */
    static gdx::OrderedSet<logic::civilization::Civilization*> getNeighboringCivilizations(
        const logic::civilization::Civilization& civ);
    static gdx::OrderedSet<logic::civilization::Civilization*> getNeighboringCivilizations(
        const view::CivView& civView);

    /**
     * Returns the sum of `RankingType::Force` across all civilizations currently at war with [civ].
     *
     * Mirrors `ThreatManager.getCombinedForceOfWarringCivs`.
     */
    static int getCombinedForceOfWarringCivs(const logic::civilization::Civilization& civ);
    static int getCombinedForceOfWarringCivs(const view::CivView& civView);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::logic::automation::civilization
