#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"

#include <vector>

namespace unciv::logic::automation::civilization {
class AutomationCache;
} // namespace unciv::logic::automation::civilization

namespace unciv::logic::automation::unit {

/**
 * Automated AI behavior for air units (fighters, bombers, missiles) and nuclear weapons.
 *
 * Mirrors `com.unciv.logic.automation.unit.AirUnitAutomation` 1:1, preserving fog-of-war
 * exploration and unit visibility semantics from the upstream view layer.
 */
class AirUnitAutomation {
public:
    AirUnitAutomation() = delete;

    /** Automates a fighter-capable air unit (air sweeps, intercepts standby, attacks, rebasing). */
    static void automateFighter(map::mapunit::MapUnit& unit,
                                automation::civilization::AutomationCache& cache);

    /** Automates a bomber air unit (attacks, healing thresholds, rebasing toward enemies). */
    static void automateBomber(map::mapunit::MapUnit& unit);

    /** Automates an air-based or ground/naval nuclear weapon unit. */
    static void automateNukes(map::mapunit::MapUnit& unit);

    /** Automates a self-destructing guided missile unit. */
    static void automateMissile(map::mapunit::MapUnit& unit);

private:
    static bool tryAirSweep(map::mapunit::MapUnit& unit,
                            const std::vector<map::tile::Tile*>& tilesWithEnemyUnitsInRange);

    static void tryMoveToCitiesToAerialAttackFrom(
        const gdx::OrderedMap<map::tile::Tile*, std::vector<map::tile::Tile*>>& pathsToCities,
        map::mapunit::MapUnit& airUnit);

    /**
     * Ranks [tile] as a nuke target based on all explored tiles within the weapon's blast radius.
     * By default the baseline value is -500 to prevent inefficient nuking.
     */
    static int getNukeLocationValue(map::mapunit::MapUnit& nuke, map::tile::Tile& tile);

    static void tryRelocateMissileToNearbyAttackableCities(map::mapunit::MapUnit& unit);

    static bool tryRelocateToCitiesWithEnemyNearBy(map::mapunit::MapUnit& unit);

    /**
     * Aerial equivalent of `UnitMovement::getMovementToTilesAtPosition`: for each tile the air
     * unit can reach by hopping between bases, returns the sequence of tiles forming the path to it.
     */
    static gdx::OrderedMap<map::tile::Tile*, std::vector<map::tile::Tile*>>
    getAerialPathsToCities(map::mapunit::MapUnit& unit);
};

} // namespace unciv::logic::automation::unit
