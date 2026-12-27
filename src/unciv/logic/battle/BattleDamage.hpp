#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"

#include <string>
#include <utility>

namespace unciv::logic::battle {

/**
 * Combat strength modifier aggregation and Civ V damage formula calculations.
 *
 * Note: `CombatAction` is defined in `ICombatant.hpp` (included above) in the same
 * `unciv::logic::battle` namespace so all battle headers share a single acyclic definition.
 *
 * Mirrors `com.unciv.logic.battle.BattleDamage` 1:1.
 */
class BattleDamage {
public:
    BattleDamage() = delete;

    static models::Counter<std::string> getAttackModifiers(
        const ICombatant& attacker,
        const ICombatant& defender,
        const map::tile::Tile& tileToAttackFrom);

    static models::Counter<std::string> getAirSweepAttackModifiers(
        const ICombatant& attacker);

    static models::Counter<std::string> getDefenceModifiers(
        const ICombatant& attacker,
        const ICombatant& defender,
        const map::tile::Tile& tileToAttackFrom);

    /** Includes attack modifiers. */
    static float getAttackingStrength(
        const ICombatant& attacker,
        const ICombatant& defender,
        const map::tile::Tile& tileToAttackFrom);

    /** Includes defence modifiers. */
    static float getDefendingStrength(
        const ICombatant& attacker,
        const ICombatant& defender,
        const map::tile::Tile& tileToAttackFrom);

    static float getRandomness(const ICombatant& combatant);

    static int calculateDamageToAttacker(
        const ICombatant& attacker,
        const ICombatant& defender);

    static int calculateDamageToAttacker(
        const ICombatant& attacker,
        const ICombatant& defender,
        const map::tile::Tile& tileToAttackFrom);

    static int calculateDamageToAttacker(
        const ICombatant& attacker,
        const ICombatant& defender,
        const map::tile::Tile& tileToAttackFrom,
        float randomnessFactor);

    static int calculateDamageToDefender(
        const ICombatant& attacker,
        const ICombatant& defender);

    static int calculateDamageToDefender(
        const ICombatant& attacker,
        const ICombatant& defender,
        const map::tile::Tile& tileToAttackFrom);

    static int calculateDamageToDefender(
        const ICombatant& attacker,
        const ICombatant& defender,
        const map::tile::Tile& tileToAttackFrom,
        float randomnessFactor);

    /**
     * Returns `(maxExtra, minExtra)` bonus damage dealt to [defender] from additional
     * [models::ruleset::unique::UniqueType::ExtraRangedAttack] uniques, or `(0, 0)` if none apply.
     */
    static std::pair<int, int> getExtraRangedAttackBonusDamage(
        const MapUnitCombatant& attacker,
        const ICombatant& defender,
        const map::tile::Tile& tileToAttackFrom);

private:
    static std::string getModifierStringFromUnique(const models::ruleset::unique::Unique& unique);

    static models::Counter<std::string> getGeneralModifiers(
        const ICombatant& combatant,
        const ICombatant& enemy,
        CombatAction combatAction,
        const map::tile::Tile& tileToAttackFrom);

    static models::ruleset::unique::GameContext getGameContext(
        CombatAction combatAction,
        const ICombatant& combatant,
        const ICombatant& enemy);

    static models::Counter<std::string> getUnitUniqueModifiers(
        const MapUnitCombatant& combatant,
        const ICombatant& enemy,
        const models::ruleset::unique::GameContext& conditionalState,
        const map::tile::Tile& tileToAttackFrom);

    static models::Counter<std::string> getTerrainAttackModifiers(
        const MapUnitCombatant& attacker,
        const ICombatant& defender,
        const map::tile::Tile& tileToAttackFrom);

    static bool isMeleeAttackingAcrossRiverWithNoBridge(
        const MapUnitCombatant& attacker,
        const map::tile::Tile& tileToAttackFrom,
        const ICombatant& defender);

    static float modifiersToFinalBonus(const models::Counter<std::string>& modifiers);

    static float getHealthDependantDamageRatio(const ICombatant& combatant);

    static float damageModifier(
        float attackerToDefenderRatio,
        bool damageToAttacker,
        float randomnessFactor);
};

} // namespace unciv::logic::battle
