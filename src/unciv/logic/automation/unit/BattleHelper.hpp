#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/AttackableTile.hpp"

#include <optional>
#include <vector>

namespace unciv::logic::automation::unit {

/**
 * Combat target selection and tactical attack execution helpers for automated units.
 *
 * Mirrors `com.unciv.logic.automation.unit.BattleHelper` 1:1, preserving fog-of-war
 * exploration and unit visibility semantics from the upstream view layer.
 */
class BattleHelper {
public:
    BattleHelper() = delete;

    /**
     * Attempts to attack a nearby enemy target reachable by [unit].
     *
     * @param unit       Unit evaluating nearby targets.
     * @param stayOnTile If `true`, only evaluates attacks from [unit]'s current tile.
     * @return `true` if the unit cannot further move this turn - NOT whether an attack succeeded.
     */
    static bool tryAttackNearbyEnemy(map::mapunit::MapUnit& unit, bool stayOnTile = false);

    /**
     * Attempts to disembark an embarked land melee [unit] onto a land tile from which it can
     * safely attack an enemy next turn.
     *
     * @return `true` if the unit moved to a disembark attack position.
     */
    static bool tryDisembarkUnitToAttackPosition(map::mapunit::MapUnit& unit);

private:
    /**
     * Chooses the best target in [attackableEnemies] (either a city or a unit),
     * returning `std::nullopt` if no target exceeds the minimum motivation threshold.
     */
    static std::optional<battle::AttackableTile> chooseAttackTarget(
        map::mapunit::MapUnit& unit,
        const std::vector<battle::AttackableTile>& attackableEnemies);

    /**
     * Returns a score representing [attacker]'s motivation to attack [city].
     * Siege units almost always attack cities.
     * Base value is 100 (melee) or 110 (ranged); typical range is around 80 to 130.
     */
    static int getCityAttackValue(map::mapunit::MapUnit& attacker, unciv::logic::city::City& city);

    /**
     * Returns a score representing [attacker]'s motivation to attack the unit on [attackTile].
     * Base value is around 100; typical range is around 80 to 130.
     */
    static int getUnitAttackValue(map::mapunit::MapUnit& attacker,
                                  const battle::AttackableTile& attackTile);
};

} // namespace unciv::logic::automation::unit
