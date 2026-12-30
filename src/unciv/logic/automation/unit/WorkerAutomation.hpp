#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/automation/unit/RoadBetweenCitiesAutomation.hpp"
#include "unciv/logic/automation/unit/RoadToAutomation.hpp"
#include "unciv/models/Counter.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace unciv::logic::automation::civilization {
class AutomationCache;
} // namespace unciv::logic::automation::civilization

namespace unciv::logic::automation::unit {

/**
 * Contains the logic for worker and work-boat automation.
 *
 * This is instantiated from `Civilization::getWorkerAutomation` (via `WorkerAutomation::getForCiv`
 * and `WorkerAutomation::registerRuntimeHooks`) and cached per turn on the civilization.
 *
 * Mirrors `com.unciv.logic.automation.unit.WorkerAutomation` 1:1, preserving fog-of-war
 * exploration and unit visibility semantics from the upstream view layer.
 */
class WorkerAutomation {
public:
    /**
     * Optional runtime callbacks decoupling `WorkerAutomation` from `WorldScreen` AutoPlay state.
     * Falls back to `RoadBetweenCitiesAutomation::getRuntimeHooks().isAutoPlayingAndFullAutoPlayAI`
     * when unset.
     */
    struct RuntimeHooks {
        /**
         * Mirrors `UncivGame.Current.worldScreen?.autoPlay?.isAutoPlayingAndFullAutoPlayAI()`.
         * Returning `std::nullopt` indicates no active worldScreen (`null == false` -> `false`).
         */
        std::function<std::optional<bool>()> isAutoPlayingAndFullAutoPlayAI;
    };

    /**
     * Two-stage cached tile evaluation record.
     * Stage 1 stores basic tile priority without evaluating improvements (`tilePriority`).
     * Stage 2 populates `improvementPriority`, `bestImprovement`, and `repairImprovment`.
     *
     * Mirrors `WorkerAutomation.TileImprovementRank` 1:1 (including exact field spelling).
     */
    struct TileImprovementRank {
        float tilePriority = 0.0f;
        std::optional<float> improvementPriority = std::nullopt;
        const models::ruleset::tile::TileImprovement* bestImprovement = nullptr;
        /** Upstream spelling preserved 1:1 (`var repairImprovment: Boolean? = null`). */
        std::optional<bool> repairImprovment = std::nullopt;

        TileImprovementRank() = default;
        explicit TileImprovementRank(
            float tilePriorityVal,
            std::optional<float> improvementPriorityVal = std::nullopt,
            const models::ruleset::tile::TileImprovement* bestImprovementPtr = nullptr,
            std::optional<bool> repairImprovmentVal = std::nullopt) noexcept
            : tilePriority(tilePriorityVal),
              improvementPriority(improvementPriorityVal),
              bestImprovement(bestImprovementPtr),
              repairImprovment(repairImprovmentVal) {}

        /** Clean spelling accessor aliasing `repairImprovment`. */
        std::optional<bool>& repairImprovement() noexcept { return repairImprovment; }
        const std::optional<bool>& repairImprovement() const noexcept { return repairImprovment; }

        bool operator==(const TileImprovementRank& other) const noexcept = default;
        bool operator!=(const TileImprovementRank& other) const noexcept = default;
    };

    /** Owning civilization for which worker automation data is cached. */
    unciv::logic::civilization::Civilization& civInfo;

    /** Turn number for which this instance was constructed. */
    int cachedForTurn = 0;

    /** Cached "connect road to" automation helper. */
    RoadToAutomation roadToAutomation;

    /** Cached inter-city road network planning helper. */
    RoadBetweenCitiesAutomation roadBetweenCitiesAutomation;

    /** Empty ignored-improvements list sentinel (`NO_IGNORED_IMPROVEMENTS`). */
    static const std::vector<const models::ruleset::tile::TileImprovement*> NO_IGNORED_IMPROVEMENTS;

    /** SIOF-safe accessor for `NO_IGNORED_IMPROVEMENTS`. */
    static const std::vector<const models::ruleset::tile::TileImprovement*>&
    noIgnoredImprovements() noexcept;

    WorkerAutomation(unciv::logic::civilization::Civilization& civInfoRef,
                     int cachedForTurnVal,
                     const WorkerAutomation* cloningSource = nullptr);

    WorkerAutomation(const WorkerAutomation&) = delete;
    WorkerAutomation& operator=(const WorkerAutomation&) = delete;
    WorkerAutomation(WorkerAutomation&&) = delete;
    WorkerAutomation& operator=(WorkerAutomation&&) = delete;
    ~WorkerAutomation() = default;

    /**
     * Automates one Worker: decides what to do and where, moves, starts, or continues work.
     */
    void automateWorkerAction(map::mapunit::MapUnit& unit,
                              const std::unordered_set<map::tile::Tile*>& dangerousTiles,
                              automation::civilization::AutomationCache& cache);

    /** Convenience overload accepting nullable [cache] pointer. */
    void automateWorkerAction(map::mapunit::MapUnit& unit,
                              const std::unordered_set<map::tile::Tile*>& dangerousTiles,
                              automation::civilization::AutomationCache* cache);

    /**
     * Calculates a priority for [tile] without accounting for the improvement itself.
     * Cheap estimate of how helpful it is for [unit] to work [tile].
     */
    float getBasePriority(const map::tile::Tile& tile, const map::mapunit::MapUnit& unit);

    /** Returns `true` if [improvement] grants a defensive bonus (fort-like). */
    bool isImprovementProbablyAFort(const models::ruleset::tile::TileImprovement& improvement) const;

    /**
     * Tries to improve a water resource with a work boat (or worker with water-improvement ability).
     *
     * @return whether any progress was made (improved a tile or moved toward an opportunity).
     */
    bool automateWorkBoats(map::mapunit::MapUnit& unit);

    // --- Companion / static helpers (also used by AirUnitAutomation and ConstructionAutomation) ---

    /** Fallout or an equivalent terrain feature (`UniqueType::NullifyYields`). */
    static bool hasFalloutEquivalent(const map::tile::Tile& tile);

    /**
     * Checks whether [tile] is water and has a resource [civ] can currently improve.
     * Does not check tile ownership (callers ensure this explicitly).
     */
    static bool hasWorkableSeaResource(const map::tile::Tile& tile,
                                       const unciv::logic::civilization::Civilization& civ);

    /**
     * Tests whether improving the resource on [tile] benefits [civ] (strategic/luxury or within
     * work range of one of [civ]'s cities).
     *
     * @throws std::logic_error on tiles without a resource viewable by [civ].
     */
    static bool isNotBonusResourceOrWorkable(const map::tile::Tile& tile,
                                             const unciv::logic::civilization::Civilization& civ);

    /**
     * Retrieves or creates the turn-cached `WorkerAutomation` instance for [civ],
     * auto-registering `Civilization::RuntimeHooks` if needed.
     */
    static std::shared_ptr<WorkerAutomation> getForCiv(
        unciv::logic::civilization::Civilization& civ);

    /**
     * Wires `WorkerAutomation` callbacks into `Civilization::RuntimeHooks` and
     * `ConstructionAutomation::RuntimeHooks` while preserving any other callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static constexpr int MAX_WORKERS_PER_UNDEVELOPED_CITY = 4;

    static unciv::logic::city::City* closestCity(const map::mapunit::MapUnit& unit);

    void fillWorkersPerCity(const map::mapunit::MapUnit& unit);

    bool tileNeedsWorkerInCity(map::tile::Tile& tile,
                               map::mapunit::MapUnit& unit,
                               const map::tile::Tile& currentTile,
                               const std::unordered_set<map::tile::Tile*>& dangerousTiles);

    bool tryHeadTowardsUndevelopedCity(map::mapunit::MapUnit& unit,
                                       const map::tile::Tile& currentTile,
                                       const std::unordered_set<map::tile::Tile*>& dangerousTiles);

    void startWorkOnCurrentTile(map::mapunit::MapUnit& unit);

    void headTowardsTileToWork(map::mapunit::MapUnit& unit, map::tile::Tile& tileToWork);

    /** Looks for a worthwhile tile to improve; returns `nullptr` if none was found. */
    map::tile::Tile* findTileToWork(map::mapunit::MapUnit& unit,
                                    const std::unordered_set<map::tile::Tile*>& tilesToAvoid);

    /**
     * Uses the road-plan priority when ordering tile groups so strategic planned road tiles
     * outside borders are still considered.
     */
    float getTileSelectionPriority(map::tile::Tile& tile, map::mapunit::MapUnit& unit);

    bool isAutomationWorkableTile(const map::tile::Tile& tile,
                                  const std::unordered_set<map::tile::Tile*>& tilesToAvoid,
                                  const map::tile::Tile& currentTile,
                                  const map::mapunit::MapUnit& unit) const;

    /** Calculates the priority of building or repairing an improvement on [tile]. */
    float getImprovementPriority(map::tile::Tile& tile, map::mapunit::MapUnit& unit);

    /** Calculates the full priority (`getBasePriority + getImprovementPriority`) of [tile]. */
    float getFullPriority(map::tile::Tile& tile, map::mapunit::MapUnit& unit);

    /** Returns `true` if [tile] has positive-priority improvement or repair work for [unit]. */
    bool tileHasWorkToDo(map::tile::Tile& tile, map::mapunit::MapUnit& unit);

    /**
     * Determines the best improvement appropriate for [tile] and [unit],
     * or `nullptr` if none is worth building.
     */
    const models::ruleset::tile::TileImprovement* chooseImprovement(
        map::mapunit::MapUnit& unit,
        map::tile::Tile& tile,
        const std::vector<const models::ruleset::tile::TileImprovement*>& ignoreImprovements =
            noIgnoredImprovements());

    float getImprovementRanking(
        map::tile::Tile& tile,
        map::mapunit::MapUnit& unit,
        const models::ruleset::tile::TileImprovement& improvement,
        const models::stats::Stats* currentTileStats = nullptr,
        const std::vector<const models::ruleset::tile::TileImprovement*>& ignoreImprovements =
            noIgnoredImprovements());

    float getImprovementRanking(map::tile::Tile& tile,
                                map::mapunit::MapUnit& unit,
                                const std::string& improvementName,
                                const models::stats::Stats* currentTileStats = nullptr);

    /**
     * Checks whether any improvement unlocking [resource] is allowed on a terrain feature of [tile]
     * without removing the feature first.
     */
    static bool isResourceImprovementAllowedOnFeature(
        const map::tile::Tile& tile,
        const models::ruleset::tile::TileResource& resource,
        const gdx::OrderedMap<std::string, const models::ruleset::tile::TileImprovement*>&
            potentialTileImprovements);

    const models::ruleset::Ruleset& ruleSet_;
    std::unordered_map<const map::tile::Tile*, TileImprovementRank> tileRankings_;
    models::Counter<unciv::logic::city::City*> workersPerCity_;
    mutable std::recursive_mutex workersPerCityMutex_;
};

} // namespace unciv::logic::automation::unit
