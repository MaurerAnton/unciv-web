#pragma once

// bd1a191b1: upstream moves working out the damage of a fight into its own
// class, and 5d00adb7f makes it fight for real. Nothing here draws anything -
// the battle table upstream only shows what Battle answers, and the port gives
// the same answers to whoever asks.
//
// This file is header only on purpose: the port may not add new source files to
// the build, only headers.

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <string>

#include "models/Unit.hpp"
#include "models/TileInfo.hpp"
#include "models/CityInfo.hpp"
#include "models/TileResource.hpp"
#include "game/UnCivGame.hpp"

namespace unciv {

class TileMap;

class Battle {
public:
    // 7ff9f1794: everything that makes a fight easier or harder than the plain
    // strengths say, by name so that the battle table can list them. Nothing
    // helps the attacker yet - upstream fills this map in later.
    // A modifier of 0.1 is a tenth again, -0.1 a tenth less.
    using ModifierMap = std::map<std::string, float>;

    // 9978ec526: nothing helps the attacker except numbers - two of our own melee
    // units around whoever he is fighting is a 15% flanking bonus. Needs the tile
    // the defender stands on to count them, so it lives in TileMap.cpp.
    // The defender itself is not needed for any of this - only the tile it stands
    // on - so a city under attack may ask as well (17307f16f).
    static ModifierMap getAttackModifiers(const Unit* attacker, const Unit* defender,
                                          const TileInfo* defenderTile = nullptr,
                                          bool defenderIsCity = false);

    // Wherever upstream asks a fighting man for the civilization he belongs to,
    // the port asks the civilization that is playing - there is only the one.
    static const CivilizationInfo* currentCivilization() {
        const game::UnCivGame* running = game::UnCivGame::Current;
        return running ? running->civInfo : nullptr;
    }

    // Whether what a unit is made of is there for it to be made of. Units.json
    // names a resource the way the player reads it - "Horses" - while the
    // resources themselves are kept as RESOURCE_HORSE, so both are taken, the
    // same way Unit::isBuildable asks after the one its own unit needs.
    static bool civHasResource(const CivilizationInfo* civ, const std::string& required) {
        if (!civ || required.empty()) return false;
        std::string wanted;
        for (char c : required) wanted += (char)std::toupper((unsigned char)c);
        while (!wanted.empty() && wanted.back() == 'S') wanted.pop_back();
        const std::string prefix = "RESOURCE_";
        for (const auto& [resource, amount] : civ->GetCivResources()) {
            if (!resource || amount <= 0) continue; // none of it left to speak of
            if (resource->name == required || resource->type == required) return true;
            std::string type = resource->type;
            if (type.rfind(prefix, 0) == 0) type = type.substr(prefix.size());
            if (type == wanted) return true;
        }
        return false;
    }

    // 2d302ea2d: what a unit carries against the kind of enemy it is facing,
    // which upstream writes as one line per unit - "Bonus vs Mounted 50%",
    // "Penalty vs City 33%", "Bonus vs City 200%" for a catapult. The kind is
    // read off the enemy, and a city on the receiving end counts as its own.
    static ModifierMap getGeneralModifiers(const Unit* combatant, const Unit* enemy,
                                           bool enemyIsCity = false) {
        ModifierMap modifiers;
        if (!combatant) return modifiers;
        for (const std::string& unique : combatant->uniques) {
            bool bonus = false;
            std::string rest;
            if (unique.rfind("Bonus vs ", 0) == 0) { bonus = true; rest = unique.substr(9); }
            else if (unique.rfind("Penalty vs ", 0) == 0) { rest = unique.substr(11); }
            else continue; // not one of the "does better against" abilities
            const std::size_t space = rest.find(' ');
            if (space == std::string::npos) continue;
            const std::string kind = rest.substr(0, space);
            const float amount = (float)std::atoi(rest.c_str() + space + 1) / 100.0f;
            if (amount == 0.0f) continue;
            bool matches = false;
            if (kind == "City") matches = enemyIsCity;
            else if (enemy) matches = enemy->unitType == unitCategoryFromName(kind);
            if (!matches) continue;
            modifiers[(bonus ? "Bonus vs " : "Penalty vs ") + kind] =
                bonus ? amount : -amount;
        }
        // f127c9ac3: and a unit whose iron or horses the nation does not own
        // fights a quarter worse for wanting them - a swordsman with no iron
        // behind him swings a club, and the name says why in the battle table.
        // d5a5c400b: upstream says which resource a unit wants on the screen
        // where a city picks what to build next - "Requires Horses" above its
        // description rather than among the rest. Screens are not ported, so
        // there is nowhere here to say it; the port's own unit description
        // already carries the same line as "Required resource:".
        if (!combatant->requiredResource.empty() &&
            !civHasResource(currentCivilization(), combatant->requiredResource))
            modifiers["Missing resource"] = -0.25f;
        // 8a7719e63: upstream soon stopped asking whether the resource was owned
        // at all and began asking whether it ran short - the swordsmen in the
        // field eat the iron as fast as it is mined, and it is being short of it
        // that is felt. The port's count is of what the nation owns, with nothing
        // taken off for the men already armed with it, so wanting it and having
        // none of it are the same thing.
        // cb537b0f8: and every man fights a third better against barbarians than
        // against a drilled army - a band of raiders is no line of battle.
        // Upstream asks whether the enemy belongs to the civilization that owns
        // nothing; a barbarian here simply carries the second owner.
        if (enemy && enemy->owner == kBarbarianOwner) modifiers["vs Barbarians"] = 0.33f;
        // 3fe6bbeec: a nation whose people are grumbling fights worse - two
        // percent weaker for every point of happiness it is short of content, on
        // the attack as much as on the defence. The beating stops at ninety
        // percent: past forty-five points of unhappiness a soldier swings no
        // worse than that instead of doing no damage at all. Upstream wrote the
        // cap the wrong way round in this very commit - reward rather than
        // punishment - and put it right eight days later in 406fa60f6; the port
        // takes the cap the way both commits mean it.
        if (const CivilizationInfo* unhappyCiv = currentCivilization()) {
            const float happiness = static_cast<float>(unhappyCiv->GetHappinessForNextTurn());
            if (happiness < 0.0f)
                modifiers["Unhappiness"] = std::max(0.02f * happiness, -0.9f);
        }
        return modifiers;
    }

    // 7ff9f1794: the only modifier there is so far is the ground the defender is
    // standing on - a hill or a wood makes him a quarter stronger.
    // 2d302ea2d: whoever defends himself carries the same "does better against"
    // abilities into his own defence, so the enemy is asked about as well.
    static ModifierMap getDefenceModifiers(const Unit* defender, const TileInfo* defenderTile,
                                           const Unit* attacker = nullptr) {
        ModifierMap modifiers = getGeneralModifiers(defender, attacker);
        if (!defender || !defenderTile) return modifiers;
        // 8b748384a: a chariot is no shelter to the man riding it - whatever the
        // ground would give anybody else, it gives him nothing.
        if (defender->hasUnique("No Defensive Terrain Bonus")) return modifiers;
        const float tileDefenceBonus = defenderTile->getDefensiveBonus();
        if (tileDefenceBonus > 0.0f) modifiers["Terrain"] = tileDefenceBonus;
        return modifiers;
    }

    // 9625a12ba: how much of the damage it would deal a side actually manages.
    // Upstream works the numbers out from Civ V: every point of health a unit has
    // lost costs it half a percent of its damage, so a whole man deals all of it
    // and a nearly dead one half. A city is a wall, not a man - it never tires,
    // so whatever its strength says is what it deals.
    static float getHealthDependantDamageRatio(const Unit* combatant) {
        if (!combatant) return 1.0f;
        return 0.5f + static_cast<float>(combatant->health) / 200.0f;
    }
    static float getHealthDependantDamageRatio(const CityInfo*) { return 1.0f; }

    static float modifiersToMultiplicationBonus(const ModifierMap& modifiers) {
        float modifier = 1.0f;
        for (const auto& entry : modifiers) modifier *= (1.0f + entry.second);
        return modifier;
    }

    // A unit shooting from afar hits with its ranged strength, everyone else
    // with the one they carry into a fight at close quarters (5d00adb7f).
    // 9978ec526: the tile is the one under attack, for the flanking bonus.
    // 2d302ea2d: a siege engine shoots too, so whether the strength asked for is
    // the one for fighting at close quarters comes from the unit itself.
    static float getAttackingStrength(const Unit* attacker, const Unit* defender,
                                      const TileInfo* defenderTile = nullptr,
                                      bool defenderIsCity = false) {
        if (!attacker) return 0.0f;
        const float base = attacker->isRanged() ? (float)attacker->rangedStrength
                                                : (float)attacker->strength;
        return base * modifiersToMultiplicationBonus(
                          getAttackModifiers(attacker, defender, defenderTile, defenderIsCity));
    }

    static float getDefendingStrength(const Unit* defender, const TileInfo* defenderTile,
                                      const Unit* attacker = nullptr) {
        if (!defender) return 0.0f;
        const float base = (float)defender->strength;
        return base * modifiersToMultiplicationBonus(
                          getDefenceModifiers(defender, defenderTile, attacker));
    }

    // Damage done by one unit to another, with the two of them swapped for the
    // damage coming back. The tile is the one being defended: standing on good
    // ground means taking less of a beating (7ff9f1794).
    static int calculateDamage(const Unit* attacker, const Unit* defender,
                               const TileInfo* defenderTile = nullptr) {
        if (!attacker || !defender) return 0;
        const float attackingStrength = getAttackingStrength(attacker, defender, defenderTile);
        const float defendingStrength = getDefendingStrength(defender, defenderTile, attacker);
        if (attackingStrength <= 0.0f || defendingStrength <= 0.0f) return 0;
        if (attacker->health <= 0 || defender->health <= 0) return 0;
        // 9978ec526: the flanking bonus counts here too - the tile the receiver
        // stands on is the one that may be surrounded.
        // 9625a12ba: thirty points for two men who are each other's match, more
        // for whoever is the stronger of them and less for whoever is hurt.
        // Upstream's fifty - and the health of the man being hit, which used to
        // soften every blow he took - are both gone with the new rules.
        const float ratio = attackingStrength / defendingStrength;
        return static_cast<int>(ratio * 30.0f * getHealthDependantDamageRatio(attacker));
    }

    // abaf39a15: what the fight costs the one who started it. Shooting somebody
    // from two tiles away costs nothing - only closing in does.
    static int calculateDamageToAttacker(const Unit* attacker, const Unit* defender,
                                         const TileInfo* attackerTile = nullptr) {
        if (attacker && attacker->isRanged()) return 0;
        return calculateDamage(defender, attacker, attackerTile);
    }
    // abaf39a15: and what it costs the one who was set upon.
    static int calculateDamageToDefender(const Unit* attacker, const Unit* defender,
                                         const TileInfo* defenderTile = nullptr) {
        return calculateDamage(attacker, defender, defenderTile);
    }

    // Both halves of a fight in one go, the way the battle table wants them.
    // 5d00adb7f: when both sides are supposed to die the numbers are scaled down
    // until only one of them does - otherwise the table would be showing the
    // health of two corpses, and no idea who was likelier to win.
    static BattlePreview preview(const Unit* attacker, const Unit* defender,
                                 const TileInfo* attackerTile = nullptr,
                                 const TileInfo* defenderTile = nullptr) {
        BattlePreview result;
        if (!attacker || !defender) return result;
        result.valid = true;
        // e5e0c5daa: the table shows both names, and each one has to be read off
        // its own unit - upstream named the attacker in both places.
        result.attackerName = attacker->getName();
        result.defenderName = defender->getName();
        result.attackerHealth = attacker->health;
        result.defenderHealth = defender->health;
        // 7ff9f1794: each side defends itself on its own ground.
        result.damageToAttacker = calculateDamageToAttacker(attacker, defender, attackerTile);
        result.damageToDefender = calculateDamageToDefender(attacker, defender, defenderTile);

        const bool bothDie = result.damageToAttacker > attacker->health &&
                             result.damageToDefender > defender->health;
        if (bothDie) {
            // Whoever has the worse time of it relative to what he has left is
            // the one that dies - the other loses the same share of his health.
            if (static_cast<float>(result.damageToDefender) / defender->health >
                static_cast<float>(result.damageToAttacker) / attacker->health) {
                const float scale = static_cast<float>(defender->health) / result.damageToDefender;
                result.damageToDefender = defender->health;
                result.damageToAttacker = static_cast<int>(result.damageToAttacker * scale);
            } else {
                const float scale = static_cast<float>(attacker->health) / result.damageToAttacker;
                result.damageToAttacker = attacker->health;
                result.damageToDefender = static_cast<int>(result.damageToDefender * scale);
            }
        }
        if (result.damageToAttacker > attacker->health) result.damageToAttacker = attacker->health;
        if (result.damageToDefender > defender->health) result.damageToDefender = defender->health;

        result.attackerHealthAfter = attacker->health - result.damageToAttacker;
        result.defenderHealthAfter = defender->health - result.damageToDefender;
        return result;
    }

    // 17307f16f: a city can be besieged and taken, and everything above is
    // written for units. A city defends itself with the strength of its walls and
    // people (CityInfo::getStrengthForCombat, upstream CityCombatant) and keeps
    // health of its own, hundreds rather than the hundredths a unit is measured
    // in - which is why upstream multiplies its strength by 100 and why the same
    // hundred appears below.
    static float getDefendingStrength(const CityInfo* city, const TileInfo* cityTile);
    static int calculateDamageToCity(const Unit* attacker, const CityInfo* city,
                                     const TileInfo* cityTile);
    static int calculateDamageFromCity(const Unit* attacker, const CityInfo* city,
                                       const TileInfo* cityTile);
    // The same preview as above, with a city on the receiving end.
    static BattlePreview previewAgainstCity(const Unit* attacker, const CityInfo* city,
                                            const TileInfo* attackerTile = nullptr,
                                            const TileInfo* cityTile = nullptr);
    // Besieging: the city is hurt, the attacker is hurt back, and when the city
    // can hold no more a melee attacker walks in and takes it (conquerCity).
    // 3fe6bbeec: upstream moved putting the taken city's people back to work in
    // front of the lines that set its health and empty its culture. Nothing asks
    // about either of those when it hands the workers their tiles back, so it is
    // housekeeping rather than a rule; the port's conquerCity (TileMap.cpp, not
    // owned here) reassigns them where it does already, with no unassign of its
    // own to move.
    static void attackCity(Unit* attacker, CityInfo* city, TileMap* tileMap);

    // 5d00adb7f: carries the fight out. Defined in TileMap.cpp, which is where
    // the map a fight happens on lives.
    static void attack(Unit* attacker, Unit* defender, TileMap* tileMap);
    // 889072c72: everyone belonging to 'owner' who is not us takes his turn -
    // walking towards whatever he can find, and falling on it when he gets
    // there. Defined in TileMap.cpp next to attack.
    static void automateMoves(TileMap* tileMap, int owner);
    // 5d00adb7f: can this unit reach that tile this turn - the battle table only
    // offers the attack when it can, and when movement is left at all.
    static bool canReach(const Unit* attacker, class TileInfo* defenderTile);
    // 7ff9f1794: the ground the defender stands on, for whoever wants to show it.
    static ModifierMap defenceModifiers(const Unit* defender, const TileInfo* defenderTile,
                                        const Unit* attacker = nullptr) {
        return getDefenceModifiers(defender, defenderTile, attacker);
    }
};

} // namespace unciv
