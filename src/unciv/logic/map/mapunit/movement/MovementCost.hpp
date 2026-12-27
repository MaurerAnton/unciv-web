#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/mapunit/MapUnitCache.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::map::mapunit::movement {

/**
 * Stateless movement-cost calculator between adjacent tiles, accounting for embarkation,
 * Zone of Control, roads/railroads, rivers, terrain costs, double-movement uniques,
 * enemy territory movement penalties, and escort pairs.
 *
 * Mirrors `com.unciv.logic.map.mapunit.movement.MovementCost` 1:1.
 */
class MovementCost {
public:
    /**
     * Optional runtime callbacks decoupling `MovementCost` from complete higher-layer
     * definitions (`Civilization`, `TechManager`, `Timers`) so header dependencies remain acyclic.
     *
     * Overlapping callbacks automatically fall back to `MapUnit::RuntimeHooks`,
     * `Tile::RuntimeHooks`, `Unique::RuntimeHooks`, and `UniqueTriggerActivation::RuntimeHooks`
     * when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `Timers.timeThis(name, block)`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;

        /** Mirrors `civ.isAtWarWith(other)`. */
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& other)>
            isCivAtWarWith;

        /** Mirrors `civ.hasActiveEnemyMovementPenalty`. */
        std::function<bool(const civilization::Civilization& civ)> civHasActiveEnemyMovementPenalty;

        /** Mirrors `civ.enemyMovementPenaltyUniques`. */
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const civilization::Civilization& civ)>
            getCivEnemyMovementPenaltyUniques;

        /** Mirrors `civ.tech.roadsConnectAcrossRivers`. */
        std::function<bool(const civilization::Civilization& civ)> civTechRoadsConnectAcrossRivers;

        /** Mirrors `civ.tech.movementSpeedOnRoads` (defaults to `1.0f`). */
        std::function<float(const civilization::Civilization& civ)> civTechMovementSpeedOnRoads;

        /** Mirrors `civ.nation.ignoreHillMovementCost`. */
        std::function<bool(const civilization::Civilization& civ)> civIgnoreHillMovementCost;
    };

    MovementCost() = delete;

    /**
     * Computes movement cost between adjacent tiles [from] and [to], taking the maximum of
     * [unit] and its escort partner when [includeEscortUnit] is true and [unit] is escorting.
     * Throws `std::runtime_error` if the resulting movement cost is negative.
     */
    static float getMovementCostBetweenAdjacentTilesEscort(
        const MapUnit& unit,
        const tile::Tile& from,
        const tile::Tile& to,
        bool considerZoneOfControl = true,
        bool includeEscortUnit = true);

    /**
     * Does not include escort unit.
     * This function is called ALL THE TIME and should be as time-optimal as possible.
     * @return The cost of movement for [unit] between adjacent tiles [from] and [to].
     */
    static float getMovementCostBetweenAdjacentTiles(
        const MapUnit& unit,
        const tile::Tile& from,
        const tile::Tile& to,
        bool considerZoneOfControl = true);

    /**
     * Registers `MovementCost` callbacks on lower-layer hook registries (`PathingMap`)
     * while preserving any hooks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static bool hasDoubleMovement(
        const MapUnitCache::DoubleMovement& doubleMovement,
        MapUnitCache::DoubleMovementTerrainTarget target,
        const models::ruleset::unique::GameContext& gameContext);

    static bool hasDoubleMovement(
        const MapUnit& unit,
        const std::string& terrainName,
        MapUnitCache::DoubleMovementTerrainTarget target,
        const models::ruleset::unique::GameContext& gameContext);

    static float getEnemyMovementPenalty(const civilization::Civilization& civInfo,
                                         const MapUnit& enemyUnit,
                                         const RuntimeHooks& hooks);

    /** Returns whether the movement between the adjacent tiles [from] and [to] is affected by Zone of Control. */
    static bool isMovementAffectedByZoneOfControl(const MapUnit& unit,
                                                  const tile::Tile& from,
                                                  const tile::Tile& to,
                                                  const RuntimeHooks& hooks);

    static bool anyTilesExertingZoneOfControl(const MapUnit& unit,
                                              const tile::Tile& from,
                                              const tile::Tile& to,
                                              const RuntimeHooks& hooks);
};

} // namespace unciv::logic::map::mapunit::movement
