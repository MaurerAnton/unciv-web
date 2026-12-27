#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/AttackableTile.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"

#include <utility>
#include <vector>

namespace unciv::logic::battle {

/**
 * Computes attackable enemy targets for units (taking into account movement paths,
 * siege setup, escort formations, line-of-sight, indirect fire, air sweeps, and nukes)
 * and bombardable tiles for cities.
 *
 * Mirrors `com.unciv.logic.battle.TargetHelper` 1:1.
 */
class TargetHelper {
public:
    TargetHelper() = delete;

    /**
     * Returns all candidate [AttackableTile] entries reachable and attackable by [unit]
     * given precomputed same-turn reachability [unitDistanceToTiles].
     *
     * @param tilesToCheck Optional subset of candidate tiles to restrict visibility checks;
     *                     when null, checks `unit.civ.viewableTiles`.
     * @param stayOnTile   When true, only evaluates attacks from [unit]'s current tile.
     */
    static std::vector<AttackableTile> getAttackableEnemies(
        map::mapunit::MapUnit& unit,
        const map::mapunit::movement::PathsToTilesWithinTurn& unitDistanceToTiles,
        const std::vector<map::tile::Tile*>* tilesToCheck = nullptr,
        bool stayOnTile = false);

    /**
     * Returns true iff [tile] holds a valid enemy combatant that [combatant] is permitted
     * to attack (accounting for embarkation, war status, unique attack filters, and visibility).
     */
    static bool containsAttackableEnemy(const map::tile::Tile& tile,
                                        const ICombatant& combatant);

    /** Returns the list of visible tiles within bombard range of [city] containing an attackable enemy. */
    static std::vector<map::tile::Tile*> getBombardableTiles(city::City& city);

private:
    static std::vector<std::pair<map::tile::Tile*, float>> getTilesToAttackFromWhenUnitMoves(
        const map::mapunit::movement::PathsToTilesWithinTurn& unitDistanceToTiles,
        bool unitMustBeSetUp,
        const map::mapunit::MapUnit& unit);

    static bool tileContainsAttackableEnemy(
        map::mapunit::MapUnit& unit,
        map::tile::Tile& tile,
        const std::vector<map::tile::Tile*>* tilesToCheck);
};

} // namespace unciv::logic::battle
