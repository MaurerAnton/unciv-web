#pragma once

#include "unciv/ForwardDecls.hpp"

#include <functional>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace unciv::logic::automation::civilization {
class AutomationCache;
} // namespace unciv::logic::automation::civilization

namespace unciv::logic::automation::unit {

/**
 * Automates civilian units (settlers, workers, work boats, great people, missionaries,
 * inquisitors, and fleeing from nearby threats).
 *
 * Mirrors `com.unciv.logic.automation.unit.CivilianUnitAutomation` 1:1.
 */
class CivilianUnitAutomation {
public:
    CivilianUnitAutomation() = delete;

    /**
     * Optional runtime callbacks decoupling `CivilianUnitAutomation` from sibling automation
     * subsystems (`Timers`, `ThreatManager`, `SpecificUnitAutomation`, `WorkerAutomation`,
     * `UnitAutomation`) so headers remain acyclic.
     *
     * Threat queries (`doesTileHaveMilitaryEnemy`, `getDangerousTiles`, `getEnemyUnitsOnTiles`)
     * and `automateConnectRoad` provide built-in fallbacks mirroring upstream 1:1 when unset.
     */
    struct RuntimeHooks {
        /** Mirrors `Timers.timeThis(spanName, body)`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;

        /** Mirrors `SpecificUnitAutomation.automateSettlerActions(unit, dangerousTiles, cache)`. */
        std::function<void(map::mapunit::MapUnit& unit,
                           const std::unordered_set<map::tile::Tile*>& dangerousTiles,
                           automation::civilization::AutomationCache* cache)>
            automateSettlerActions;

        /** Mirrors `workerAutomation.roadToAutomation.automateConnectRoad(unit, dangerousTiles)`. */
        std::function<void(map::mapunit::MapUnit& unit,
                           const std::unordered_set<map::tile::Tile*>& dangerousTiles)>
            automateConnectRoad;

        /** Mirrors `workerAutomation.automateWorkerAction(unit, dangerousTiles, cache)`. */
        std::function<void(map::mapunit::MapUnit& unit,
                           const std::unordered_set<map::tile::Tile*>& dangerousTiles,
                           automation::civilization::AutomationCache* cache)>
            automateWorkerAction;

        /** Mirrors `workerAutomation.automateWorkBoats(unit)`. */
        std::function<bool(map::mapunit::MapUnit& unit)> automateWorkBoats;

        /** Mirrors `UnitAutomation.tryExplore(unit, cache)`. */
        std::function<bool(map::mapunit::MapUnit& unit,
                           automation::civilization::AutomationCache* cache)>
            tryExplore;

        /** Mirrors `SpecificUnitAutomation.automateAddInCapital(unit)`. */
        std::function<void(map::mapunit::MapUnit& unit)> automateAddInCapital;

        /** Mirrors `SpecificUnitAutomation.automateGreatGeneral(unit)`. */
        std::function<bool(map::mapunit::MapUnit& unit)> automateGreatGeneral;

        /** Mirrors `SpecificUnitAutomation.automateCitadelPlacer(unit)`. */
        std::function<bool(map::mapunit::MapUnit& unit)> automateCitadelPlacer;

        /** Mirrors `SpecificUnitAutomation.conductTradeMission(unit)`. */
        std::function<bool(map::mapunit::MapUnit& unit)> conductTradeMission;

        /** Mirrors `SpecificUnitAutomation.speedupWonderConstruction(unit)`. */
        std::function<bool(map::mapunit::MapUnit& unit)> speedupWonderConstruction;

        /** Mirrors `SpecificUnitAutomation.automateImprovementPlacer(unit)`. */
        std::function<bool(map::mapunit::MapUnit& unit)> automateImprovementPlacer;

        /** Mirrors `ThreatManager.doesTileHaveMilitaryEnemy(civ, tile)`. */
        std::function<bool(const unciv::logic::civilization::Civilization& civ,
                           const map::tile::Tile& tile)>
            doesTileHaveMilitaryEnemy;

        /** Mirrors `ThreatManager.getDangerousTiles(cache, unit, distance)`. */
        std::function<std::unordered_set<map::tile::Tile*>(
            automation::civilization::AutomationCache* cache,
            map::mapunit::MapUnit& unit,
            int distance)>
            getDangerousTiles;

        /** Mirrors `ThreatManager.getEnemyUnitsOnTiles(civ, tiles)`. */
        std::function<std::vector<map::mapunit::MapUnit*>(
            const unciv::logic::civilization::Civilization& civ,
            const std::vector<map::tile::Tile*>& tiles)>
            getEnemyUnitsOnTiles;
    };

    /**
     * Returns `true` if [unit] is standing on the capital center tile while another unit
     * of the same civilization has `UniqueType::AddInCapital` and [unit] does not.
     */
    static bool shouldClearTileForAddInCapitalUnits(const map::mapunit::MapUnit& unit,
                                                    const map::tile::Tile& tile);

    /** Executes one turn of automated civilian logic for [unit]. */
    static void automateCivilianUnit(
        map::mapunit::MapUnit& unit,
        const std::unordered_set<map::tile::Tile*>& dangerousTiles,
        automation::civilization::AutomationCache* cache = nullptr);

    /** Convenience overload accepting [cache] by reference. */
    static void automateCivilianUnit(
        map::mapunit::MapUnit& unit,
        const std::unordered_set<map::tile::Tile*>& dangerousTiles,
        automation::civilization::AutomationCache& cache);

    /** Returns `true` once [civ] has researched at least 55% of technologies in the ruleset. */
    static bool isLateGame(const unciv::logic::civilization::Civilization& civ);

    /**
     * Returns whether the civilian spends its turn hiding/fleeing from nearby military enemies.
     * Preserves upstream method spelling `tryRunAwayIfNeccessary`.
     */
    static bool tryRunAwayIfNeccessary(
        map::mapunit::MapUnit& unit,
        automation::civilization::AutomationCache* cache = nullptr);

    /** Convenience overload accepting [cache] by reference. */
    static bool tryRunAwayIfNeccessary(
        map::mapunit::MapUnit& unit,
        automation::civilization::AutomationCache& cache);

    /** Clean spelling alias forwarding to [tryRunAwayIfNeccessary]. */
    static bool tryRunAwayIfNecessary(
        map::mapunit::MapUnit& unit,
        automation::civilization::AutomationCache* cache = nullptr) {
        return tryRunAwayIfNeccessary(unit, cache);
    }

    static bool tryRunAwayIfNecessary(
        map::mapunit::MapUnit& unit,
        automation::civilization::AutomationCache& cache) {
        return tryRunAwayIfNeccessary(unit, cache);
    }

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void runAway(map::mapunit::MapUnit& unit,
                        automation::civilization::AutomationCache* cache);
};

} // namespace unciv::logic::automation::unit
