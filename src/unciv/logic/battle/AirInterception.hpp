#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"

#include <memory>
#include <vector>

namespace unciv::logic::battle {

/**
 * Resolves Air Sweep actions and enemy air interception attempts against incoming air attacks.
 *
 * Mirrors `com.unciv.logic.battle.AirInterception` 1:1.
 */
class AirInterception {
public:
    AirInterception() = delete;

    /**
     * Executes an Air Sweep by [attacker] targeting [attackedTile], drawing out the highest-chance
     * enemy interceptor (prioritizing air units over ground anti-air units).
     */
    static void airSweep(const MapUnitCombatant& attacker, map::tile::Tile& attackedTile);

    /**
     * Gives [interceptingCiv] a chance to intercept an air attack by [attacker] on [attackedTile]
     * against optional [defender].
     *
     * Mirrors `internal fun tryInterceptAirAttack`.
     * @return Damage dealt during interception (`DamageDealt(0, damage)` or `DamageDealt::None`).
     */
    static Battle::DamageDealt tryInterceptAirAttack(
        const MapUnitCombatant& attacker,
        map::tile::Tile& attackedTile,
        civilization::Civilization& interceptingCiv,
        const ICombatant* defender);

private:
    static void addAirSweepInterceptionNotifications(
        const MapUnitCombatant& attacker,
        map::mapunit::MapUnit& interceptor,
        const Battle::DamageDealt& damageDealt,
        const std::vector<std::shared_ptr<civilization::NotificationAction>>&
            locationsInterceptorUnknown,
        const std::vector<std::shared_ptr<civilization::NotificationAction>>& locations);

    static void addInterceptionNotifications(
        const MapUnitCombatant& attacker,
        map::mapunit::MapUnit& interceptor,
        int damage);
};

} // namespace unciv::logic::battle
