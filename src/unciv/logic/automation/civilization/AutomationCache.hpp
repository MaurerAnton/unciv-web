#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <functional>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::logic::automation::civilization {

/**
 * Holds data that automation caches while a civ's moves are being automated.
 * Created in `NextTurnAutomation::automateCivMoves` and passed down to wherever it is needed;
 * it is never stored on game state, so it cannot go stale between turns.
 *
 * Mirrors `com.unciv.logic.automation.civilization.AutomationCache` 1:1.
 */
class AutomationCache {
public:
    /**
     * Per-tile enemy search progress and discovered enemy tiles sorted by increasing hex distance.
     * Mirrors `AutomationCache.ClosestEnemyTileData` 1:1.
     */
    class ClosestEnemyTileData {
    public:
        /**
         * The farthest radius in which we have checked tiles for enemies.
         * A value of 2 means all enemies at a radius of 2 are in `tilesWithEnemies`.
         */
        int distanceSearched = 0;

        /**
         * Stores the location of enemy tiles that we saw with the distance at which we saw them.
         * Tiles are sorted by distance in increasing order.
         * This allows us to quickly check if they are still alive and if we should search farther.
         * It is not guaranteed that each tile in this list still has an enemy (since they may have died).
         */
        std::vector<std::pair<map::tile::Tile*, int>> tilesWithEnemies;

        ClosestEnemyTileData() = default;
        ClosestEnemyTileData(int distanceSearchedVal,
                             std::vector<std::pair<map::tile::Tile*, int>> tilesWithEnemiesVal)
            : distanceSearched(distanceSearchedVal),
              tilesWithEnemies(std::move(tilesWithEnemiesVal)) {}

        bool operator==(const ClosestEnemyTileData& other) const = default;
        bool operator!=(const ClosestEnemyTileData& other) const = default;
    };

    /**
     * Cache of road `PathingMap` instances keyed by starting tile, mirroring
     * `com.unciv.view.RoadPathingCache` for core-logic automation callers.
     */
    class RoadPathingCache {
    public:
        RoadPathingCache() = default;

        std::shared_ptr<map::pathingmap::PathingMap> getOrPut(
            const map::tile::Tile& start,
            const std::function<std::shared_ptr<map::pathingmap::PathingMap>()>& create);

        std::shared_ptr<map::pathingmap::PathingMap> getOrCreate(
            const logic::civilization::Civilization& civ,
            const map::tile::Tile& start);

        bool contains(const map::tile::Tile& start) const;
        void clear() noexcept;

    private:
        std::unordered_map<const map::tile::Tile*,
                           std::shared_ptr<map::pathingmap::PathingMap>>
            pathingMaps_;
    };

    /** Cached road pathing maps keyed by starting tile (`val roadPathingCache`). */
    RoadPathingCache roadPathingCache;

    /**
     * Optional opaque attachment slot for a higher-layer `unciv::view::RoadPathingCache`
     * when view wrappers share this `AutomationCache`.
     */
    std::shared_ptr<void> viewRoadPathingCache;

    /**
     * Cached closest-enemy search data keyed by origin tile.
     * Mirrors `val distanceToClosestEnemyTiles = HashMap<TileView, ClosestEnemyTileData>()`.
     */
    std::unordered_map<map::tile::Tile*, ClosestEnemyTileData> distanceToClosestEnemyTiles;

    AutomationCache() = default;

    /**
     * Own cities within [maxDistance] of [city], computed once per city for the whole civ instead
     * of once per unit. The first call's [maxDistance] is used for later calls on the same city.
     *
     * Mirrors `fun getNeighboringOwnCities(cityView: CityView, maxDistance: Int = 12): List<CityView>`.
     */
    const std::vector<logic::city::City*>& getNeighboringOwnCities(
        const logic::city::City& city,
        int maxDistance = 12);

    const std::vector<logic::city::City*>& getNeighboringOwnCities(
        const logic::city::City* city,
        int maxDistance = 12);

    /** Clears all cached entries (road pathing maps, neighboring cities, enemy distances). */
    void clear() noexcept;

private:
    std::unordered_map<const logic::city::City*, std::vector<logic::city::City*>>
        neighboringOwnCities_;
};

} // namespace unciv::logic::automation::civilization
