#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <utility>
#include <vector>

namespace unciv::logic::battle {

/**
 * Validates and executes nuclear weapon detonations, including diplomatic war declarations,
 * interception opportunities, city destruction/population loss, unit blast damage,
 * terrain feature destruction, improvement/road pillaging, and fallout placement.
 *
 * Mirrors `com.unciv.logic.battle.Nuke` 1:1.
 */
class Nuke {
public:
    Nuke() = delete;

    /**
     * Checks whether [nuke] is allowed to nuke [targetTile]:
     * - Not if we would need to declare war on someone we cannot attack.
     * - Disallows nuking the tile the nuke is currently standing on (Civ V rule),
     *   while still allowing nuking other own tiles/units.
     * - Requires [targetTile] to be explored and within range.
     */
    static bool mayUseNuke(const MapUnitCombatant& nuke, const map::tile::Tile& targetTile);

    /** Executes nuclear detonation of [attacker] on [targetTile]. */
    static void NUKE(const MapUnitCombatant& attacker, map::tile::Tile& targetTile);

private:
    static void addNukeNotifications(
        const map::tile::Tile& targetTile,
        const MapUnitCombatant& attacker,
        const std::vector<civilization::Civilization*>& notifyDeclaredWarCivs,
        civilization::Civilization& attackingCiv,
        const std::vector<civilization::Civilization*>& hitCivsTerritory);

    static std::pair<std::vector<civilization::Civilization*>,
                     std::vector<civilization::Civilization*>>
    declareWarOnHitCivs(
        civilization::Civilization& attackingCiv,
        const std::vector<map::tile::Tile*>& hitTiles,
        const MapUnitCombatant& attacker,
        map::tile::Tile& targetTile);

    static void doNukeExplosionForTile(
        const MapUnitCombatant& attacker,
        map::tile::Tile& tile,
        int nukeStrength,
        bool isGroundZero);

    static void applyPillageAndFallout(map::tile::Tile& tile);

    static void doNukeExplosionDamageToCity(
        city::City& targetedCity,
        int nukeStrength,
        float damageModifierFromMissingResource,
        const models::ruleset::unique::GameContext& context);

    static float getAggregateModifier(const city::City& city,
                                      models::ruleset::unique::UniqueType uniqueType);
};

} // namespace unciv::logic::battle
