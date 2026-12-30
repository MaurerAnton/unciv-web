#pragma once

#include "unciv/ForwardDecls.hpp"

#include <unordered_set>

namespace unciv::logic::automation::civilization {
class AutomationCache;
} // namespace unciv::logic::automation::civilization

namespace unciv::logic::automation::unit {

/**
 * Automated AI behavior for specialized civilian and great-person units:
 * Great Generals, Citadel placers, Settlers, Great Improvement placers,
 * Great Merchants (trade missions), Great Engineers (wonder hurrying),
 * and spaceship-part / `AddInCapital` units.
 *
 * Mirrors `com.unciv.logic.automation.unit.SpecificUnitAutomation` 1:1, preserving
 * fog-of-war exploration and visibility semantics from the upstream view layer.
 */
class SpecificUnitAutomation {
public:
    SpecificUnitAutomation() = delete;

    /** Positions a Great General near friendly military formations. */
    static bool automateGreatGeneral(map::mapunit::MapUnit& unit);

    /** Attempts to steal territory back with a Citadel from civilizations that stole ours. */
    static bool automateCitadelPlacer(map::mapunit::MapUnit& unit);

    /** Automates a settler unit: evaluates city sites, moves safely, and founds cities. */
    static void automateSettlerActions(map::mapunit::MapUnit& unit,
                                       const std::unordered_set<map::tile::Tile*>& dangerousTiles,
                                       automation::civilization::AutomationCache& cache);

    /** Convenience overload accepting nullable [cache] pointer (allocates a temporary cache if null). */
    static void automateSettlerActions(map::mapunit::MapUnit& unit,
                                       const std::unordered_set<map::tile::Tile*>& dangerousTiles,
                                       automation::civilization::AutomationCache* cache);

    /**
     * Automates a unit with `UniqueType::ConstructImprovementInstantly` (e.g. Great Scientist,
     * Great Artist, Great Engineer, Great Merchant).
     *
     * @return whether there was any progress in placing the improvement. A return value of `false`
     *         means the unit does not know where to place the improvement or is stuck.
     */
    static bool automateImprovementPlacer(map::mapunit::MapUnit& unit);

    /**
     * Automates a Great Merchant conducting a trade mission with a reachable friendly city-state.
     *
     * @return whether there was any progress in conducting the trade mission. A return value of
     *         `false` means the unit does not know where to go or there are no city-states.
     */
    static bool conductTradeMission(map::mapunit::MapUnit& unit);

    /**
     * Walks a Great Engineer toward a nearby city that can build a wonder and hurries it.
     *
     * @return whether there was any progress in speeding up a wonder construction. A return value
     *         of `false` means the unit does not know where to go or is stuck.
     */
    static bool speedupWonderConstruction(map::mapunit::MapUnit& unit);

    /** Moves an `AddInCapital` unit (e.g. spaceship part) to the capital and activates it. */
    static void automateAddInCapital(map::mapunit::MapUnit& unit);

private:
    /**
     * Finds a tile for accompanying a military unit where the total aura bonus for affected
     * friendly units is maximized.
     */
    static map::tile::Tile* getBestAffectedTroopsTile(map::mapunit::MapUnit& general);

    /** Returns the highest remaining-work hurryable World Wonder (>= 5 turns) buildable in [city]. */
    static const models::ruleset::Building* getWonderThatWouldBenefitFromBeingSpedUp(
        const unciv::logic::city::City& city);
};

} // namespace unciv::logic::automation::unit
