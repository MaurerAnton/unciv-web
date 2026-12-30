#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/BFS.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::automation::civilization {
class AutomationCache;
} // namespace unciv::logic::automation::civilization

namespace unciv::logic::automation::unit {

/**
 * Shared tuning constants for worker road-connection planning and priority comparison.
 *
 * Mirrors `internal object WorkerAutomationConst` in `RoadBetweenCitiesAutomation.kt` 1:1.
 */
class WorkerAutomationConst {
public:
    WorkerAutomationConst() = delete;

    /** BFS max size is determined by the aerial distance of two cities to connect, padded with this. */
    static constexpr int maxBfsReachPadding = 2;

    /**
     * Subtracted from a [RoadBetweenCitiesAutomation::RoadPlan::priority] when deciding whether
     * an automated worker treats building that road as the highest-value action on a tile.
     */
    static constexpr float connectRoadPriorityOffset = 4.0f;
};

/**
 * Responsible for the "connect cities" road-planning automation as part of worker automation.
 *
 * Mirrors `com.unciv.logic.automation.unit.RoadBetweenCitiesAutomation` 1:1.
 */
class RoadBetweenCitiesAutomation {
public:
    /**
     * Road plan (path) between two cities taking into account best available existing roads
     * and population counts.
     *
     * Mirrors `RoadBetweenCitiesAutomation.RoadPlan` 1:1.
     */
    class RoadPlan {
    public:
        std::vector<map::tile::Tile*> tiles;
        float priority = 0.0f;
        unciv::logic::city::City* fromCity = nullptr;
        unciv::logic::city::City* toCity = nullptr;
        map::tile::RoadStatus bestRoadAvailable = map::tile::RoadStatus::None;

        RoadPlan() = default;
        RoadPlan(std::vector<map::tile::Tile*> tilesVal,
                 float priorityVal,
                 unciv::logic::city::City* fromCityPtr,
                 unciv::logic::city::City* toCityPtr,
                 map::tile::RoadStatus bestRoadVal);

        /** Lazily computes the number of tiles in [tiles] lacking [bestRoadAvailable]. */
        int numberOfRoadsToBuild() const;
        int getNumberOfRoadsToBuild() const { return numberOfRoadsToBuild(); }

    private:
        mutable std::optional<int> numberOfRoadsToBuildCache_;
    };

    /**
     * Optional runtime callbacks decoupling `RoadBetweenCitiesAutomation` from `WorldScreen`
     * autoplay state and `AutomationCache`. All cache callbacks have built-in per-instance
     * fallbacks mirroring upstream 1:1 when unset.
     */
    struct RuntimeHooks {
        /**
         * Mirrors `UncivGame.Current.worldScreen?.autoPlay?.isAutoPlayingAndFullAutoPlayAI()`.
         * Returning `std::nullopt` indicates no active worldScreen (`null == false` -> `false`).
         */
        std::function<std::optional<bool>()> isAutoPlayingAndFullAutoPlayAI;

        /** Mirrors `cache.getNeighboringOwnCities(city, maxDistance)`. */
        std::function<std::vector<unciv::logic::city::City*>(
            automation::civilization::AutomationCache& cache,
            const unciv::logic::city::City& city,
            int maxDistance)>
            getNeighboringOwnCities;

        /** Mirrors `startTile.getRoadPath(destination, cache.roadPathingCache)`. */
        std::function<std::optional<std::vector<map::tile::Tile*>>(
            automation::civilization::AutomationCache& cache,
            const unciv::logic::civilization::Civilization& civ,
            map::tile::Tile& startTile,
            map::tile::Tile& destination)>
            getRoadPath;

        /** Mirrors `startTile.getRoadPathToAny(destinations, maxBfsReachPadding, cache.roadPathingCache)`. */
        std::function<std::optional<std::vector<map::tile::Tile*>>(
            automation::civilization::AutomationCache& cache,
            const unciv::logic::civilization::Civilization& civ,
            map::tile::Tile& startTile,
            const std::unordered_set<map::tile::Tile*>& destinations,
            int maxBfsReachPadding)>
            getRoadPathToAny;
    };

    /** Civilization performing road automation. */
    unciv::logic::civilization::Civilization& civInfo;

    /** Caches road type to build for connecting cities, unless disabled or absent in ruleset. */
    map::tile::RoadStatus bestRoadAvailable = map::tile::RoadStatus::None;

    /** Map of all cached tiles across road plans to their highest-priority [RoadPlan]. */
    std::unordered_map<map::tile::Tile*, RoadPlan> tilesOfRoadsMap;

    RoadBetweenCitiesAutomation(unciv::logic::civilization::Civilization& civInfoRef,
                                int cachedForTurnVal,
                                const RoadBetweenCitiesAutomation* cloningSource = nullptr);

    RoadBetweenCitiesAutomation(const RoadBetweenCitiesAutomation&) = default;
    RoadBetweenCitiesAutomation(RoadBetweenCitiesAutomation&&) = default;
    RoadBetweenCitiesAutomation& operator=(const RoadBetweenCitiesAutomation&) = delete;
    RoadBetweenCitiesAutomation& operator=(RoadBetweenCitiesAutomation&&) = delete;
    ~RoadBetweenCitiesAutomation() = default;

    /**
     * Populates the road-plan cache and returns nearby cities that [unit] may try to connect.
     */
    std::vector<unciv::logic::city::City*> getNearbyCitiesToConnect(
        const map::mapunit::MapUnit& unit,
        automation::civilization::AutomationCache* cache = nullptr);

    /** Convenience overload accepting [cache] by reference. */
    std::vector<unciv::logic::city::City*> getNearbyCitiesToConnect(
        const map::mapunit::MapUnit& unit,
        automation::civilization::AutomationCache& cache);

    /**
     * Looks for work to connect cities (searching for farther road tiles to build).
     *
     * @return `true` if [unit] took an action toward connecting cities.
     */
    bool tryConnectingCities(map::mapunit::MapUnit& unit,
                             const std::vector<unciv::logic::city::City*>& candidateCities,
                             automation::civilization::AutomationCache* cache = nullptr);

    /** Convenience overload accepting [cache] by reference. */
    bool tryConnectingCities(map::mapunit::MapUnit& unit,
                             const std::vector<unciv::logic::city::City*>& candidateCities,
                             automation::civilization::AutomationCache& cache);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    const std::vector<map::tile::Tile*>& getTilesOfConnectedCities();

    const std::vector<RoadPlan>& getRoadsToBuildFromCity(
        unciv::logic::city::City& city,
        automation::civilization::AutomationCache* cache);

    std::optional<RoadPlan> chooseBestPlan(std::vector<RoadPlan>& planList) const;

    map::tile::RoadStatus getWorstRoadTypeInPath(
        const std::vector<map::tile::Tile*>& path) const;

    std::optional<std::pair<unciv::logic::city::City*, std::vector<map::tile::Tile*>>>
    getRoadToConnectCityToCapital(unciv::logic::city::City& city,
                                  automation::civilization::AutomationCache* cache);

    std::vector<unciv::logic::city::City*> resolveNeighboringOwnCities(
        const unciv::logic::city::City& city,
        int maxDistance,
        automation::civilization::AutomationCache* cache);

    std::optional<std::vector<map::tile::Tile*>> resolveRoadPath(
        map::tile::Tile& startTile,
        map::tile::Tile& destination,
        automation::civilization::AutomationCache* cache);

    std::optional<std::vector<map::tile::Tile*>> resolveRoadPathToAny(
        map::tile::Tile& startTile,
        const std::unordered_set<map::tile::Tile*>& destinations,
        int maxBfsReachPadding,
        automation::civilization::AutomationCache* cache);

    map::pathingmap::PathingMap& getOrCreateLocalRoadPathingMap(map::tile::Tile& startTile);

    int cachedForTurn_ = 0;
    std::unordered_map<map::HexCoord, map::BFS> bfsCache_;
    std::optional<std::vector<map::tile::Tile*>> tilesOfConnectedCitiesCache_;
    std::unordered_map<unciv::logic::city::City*, std::vector<RoadPlan>> roadsToBuildByCitiesCache_;
    std::unordered_map<const unciv::logic::city::City*, std::vector<unciv::logic::city::City*>> localNeighboringOwnCitiesCache_;
    std::unordered_map<map::tile::Tile*, std::shared_ptr<map::pathingmap::PathingMap>>
        localRoadPathingMaps_;
};

} // namespace unciv::logic::automation::unit
