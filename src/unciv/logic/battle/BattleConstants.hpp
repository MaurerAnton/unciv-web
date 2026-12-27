#pragma once

namespace unciv::logic::battle {

/**
 * Core combat bonus and malus constants used across damage calculations.
 *
 * Mirrors `com.unciv.logic.battle.BattleConstants` 1:1.
 * Reference: https://www.carlsguides.com/strategy/civilization5/war/combatbonuses.php
 */
class BattleConstants {
public:
    BattleConstants() = delete;

    static constexpr int LANDING_MALUS = -50;
    static constexpr int BOARDING_MALUS = -50;
    static constexpr int ATTACKING_ACROSS_RIVER_MALUS = -20;
    static constexpr float BASE_FLANKING_BONUS = 10.0f;
    static constexpr int MISSING_RESOURCES_MALUS = -25;
    static constexpr int EMBARKED_DEFENCE_BONUS = 100;
    static constexpr int FORTIFICATION_BONUS = 20;
    static constexpr float DAMAGE_REDUCTION_WOUNDED_UNIT_RATIO_PERCENTAGE = 300.0f;
    static constexpr int DAMAGE_TO_CIVILIAN_UNIT = 40;
};

} // namespace unciv::logic::battle
