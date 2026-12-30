#pragma once

#include "unciv/ForwardDecls.hpp"

#include <functional>
#include <string_view>
#include <vector>

namespace unciv::logic::automation::unit {

/**
 * Coordinates military unit movement toward priority enemy cities, landing grounds,
 * long-range bombardment positions, and naval attack stations.
 *
 * Mirrors `com.unciv.logic.automation.unit.HeadTowardsEnemyCityAutomation` 1:1.
 */
class HeadTowardsEnemyCityAutomation {
public:
    HeadTowardsEnemyCityAutomation() = delete;

    /**
     * Optional runtime callbacks decoupling `HeadTowardsEnemyCityAutomation` from `Timers`.
     */
    struct RuntimeHooks {
        /** Mirrors `Timers.timeThis(spanName, body)`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;
    };

    /**
     * Moves [unit] toward a priority reachable enemy city (or naval target for water units).
     *
     * @return `true` if the unit has taken this action.
     */
    static bool tryHeadTowardsEnemyCity(map::mapunit::MapUnit& unit);

    /**
     * Returns explored enemy cities prioritized by closeness to the enemy city closest
     * to [unit]'s capital (filtering out 1-HP cities for ranged units).
     */
    static std::vector<unciv::logic::city::City*> getEnemyCitiesByPriority(const map::mapunit::MapUnit& unit);

    /**
     * Advances [unit] toward [closestReachableEnemyCity] along [shortestPath], accounting for
     * long-range siege positioning and landing-ground staging when the city cannot fall soon.
     *
     * @return `true` if the unit has taken this action.
     * @throws std::runtime_error if [closestReachableEnemyCity] does not contain a city.
     */
    static bool headTowardsEnemyCity(map::mapunit::MapUnit& unit,
                                     map::tile::Tile& closestReachableEnemyCity,
                                     const std::vector<map::tile::Tile*>& shortestPath);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static constexpr int MAX_DISTANCE_FROM_CITY_TO_CONSIDER_FOR_LANDING_AREA = 5;
    static constexpr int MIN_DISTANCE_FROM_CITY_TO_CONSIDER_FOR_LANDING_AREA = 3;

    /**
     * Naval AI: steams toward the nearest water tile from which [unit] can attack an enemy
     * city or military unit.
     */
    static bool tryHeadTowardsEnemyNaval(map::mapunit::MapUnit& unit);

    /**
     * Finds a reachable water tile [unit] can stand on to attack [targetTile], preferring max
     * attack range and then closeness to [unit].
     */
    static map::tile::Tile* findReachableNavalAttackStation(map::mapunit::MapUnit& unit,
                                                            map::tile::Tile& targetTile);

    /** Returns `true` if [ourUnitsAroundEnemyCity] cannot capture [city] within 5 turns. */
    static bool cannotTakeCitySoon(
        const std::vector<map::mapunit::MapUnit*>& ourUnitsAroundEnemyCity,
        unciv::logic::city::City& city);

    static bool headToLandingGrounds(map::tile::Tile& closestReachableEnemyCity,
                                     map::mapunit::MapUnit& unit);

    static bool headTowardsEnemyCityLongRange(map::tile::Tile& closestReachableEnemyCity,
                                              int unitRange,
                                              map::mapunit::MapUnit& unit);
};

} // namespace unciv::logic::automation::unit
