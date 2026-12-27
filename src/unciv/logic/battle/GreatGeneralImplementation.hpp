#pragma once

#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"

#include <string>
#include <utility>

namespace unciv::logic::battle {

/**
 * Computes the Great General combat aura bonus for a unit combatant by scanning
 * friendly units carrying [models::ruleset::unique::UniqueType::StrengthBonusInRadius].
 *
 * Mirrors `com.unciv.logic.battle.GreatGeneralImplementation` 1:1.
 */
class GreatGeneralImplementation {
public:
    GreatGeneralImplementation() = delete;

    /**
     * Determines the "Great General" bonus for [ourUnitCombatant] by searching for units
     * carrying [models::ruleset::unique::UniqueType::StrengthBonusInRadius] in the vicinity.
     *
     * Used by `BattleDamage::getGeneralModifiers`.
     *
     * @return A pair of the general unit's name and bonus percentage as int (typically 15),
     *         or `{"", 0}` if no applicable Great General equivalents are found.
     */
    static std::pair<std::string, int> getGreatGeneralBonus(
        const MapUnitCombatant& ourUnitCombatant,
        const ICombatant& enemy,
        CombatAction combatAction);
};

} // namespace unciv::logic::battle
