#pragma once

#include "unciv/ForwardDecls.hpp"

#include <functional>
#include <optional>
#include <unordered_set>

namespace unciv::logic::automation::civilization {
class AutomationCache;
} // namespace unciv::logic::automation::civilization

namespace unciv::logic::automation::unit {

/**
 * Top-level tactical AI dispatcher for all non-barbarian map units (military, naval, air,
 * nuclear, and civilian delegation), automated exploration, wandering, pillaging, upgrading,
 * retreating, healing, garrisoning, and city bombardment.
 *
 * Mirrors `com.unciv.logic.automation.unit.UnitAutomation` 1:1, preserving fog-of-war
 * exploration and unit visibility semantics from the upstream view layer.
 */
class UnitAutomation {
public:
    UnitAutomation() = delete;

    /**
     * Optional runtime callbacks decoupling `UnitAutomation` from higher-layer UI AutoPlay
     * (`WorldScreen::autoPlay`) and `NextTurnAutomation::applyPromotions`.
     * When `applyPromotions` is unset, a complete built-in 1:1 fallback implementing
     * `NextTurnAutomation.applyPromotions` is used directly.
     */
    struct RuntimeHooks {
        /** Mirrors `GUI.getWorldScreenIfActive()?.autoPlay?.isAutoPlaying() == true`. */
        std::function<bool()> isAutoPlaying;

        /**
         * Mirrors `UncivGame.Current.worldScreen?.autoPlay?.isAutoPlayingAndFullAutoPlayAI()`.
         * Returning `std::nullopt` indicates no active worldScreen (`null == false` -> `false`).
         */
        std::function<std::optional<bool>()> isAutoPlayingAndFullAutoPlayAI;

        /** Mirrors `NextTurnAutomation.applyPromotions(unitView)`. */
        std::function<void(map::mapunit::MapUnit& unit)> applyPromotions;
    };

    /**
     * Executes one full turn of AI automation for [unit] using [cache].
     *
     * @throws std::logic_error if [unit] belongs to Barbarians.
     */
    static void automateUnitMoves(map::mapunit::MapUnit& unit,
                                  automation::civilization::AutomationCache& cache);

    /** Convenience overload creating a local [AutomationCache] (mirrors default parameter). */
    static void automateUnitMoves(map::mapunit::MapUnit& unit);

    /**
     * Repeatedly explores toward fog-of-war boundaries and ruins while [unit] has movement.
     * Mirrors `internal fun tryExplore(unitView, cache)`.
     */
    static bool tryExplore(map::mapunit::MapUnit& unit,
                           automation::civilization::AutomationCache& cache);

    /** Moves [unit] one step to a random safe adjacent tile so idle units do not obstruct others. */
    static void wander(map::mapunit::MapUnit& unit,
                       bool stayInTerritory = false,
                       const std::unordered_set<map::tile::Tile*>& tilesToAvoid = {});

    /** Const-pointer tile-avoidance overload for callers such as `BarbarianAutomation`. */
    static void wander(map::mapunit::MapUnit& unit,
                       bool stayInTerritory,
                       const std::unordered_set<const map::tile::Tile*>& tilesToAvoid);

    /**
     * Attempts to perform the cheapest available regular upgrade for [unit].
     * Mirrors `internal fun tryUpgradeUnit(unitView)`.
     */
    static bool tryUpgradeUnit(map::mapunit::MapUnit& unit);

    /**
     * Attempts to move to and pillage an enemy improvement (or road if `!onlyPillageToHeal`).
     *
     * @return `true` if [unit] pillaged a tile, `false` otherwise.
     */
    static bool tryPillageImprovement(map::mapunit::MapUnit& unit,
                                      bool onlyPillageToHeal = false);

    /** Moves [unit] toward its civilization's closest reachable city center. */
    static bool tryEnterOwnClosestCity(map::mapunit::MapUnit& unit);

    /** Bombards the highest-damage non-civilian enemy target within [city]'s bombard range. */
    static bool tryBombardEnemy(unciv::logic::city::City& city);

    /**
     * Executes one turn of the unit 'Explore' action (ruins, healing if below 80 HP, exploring,
     * and notifying/clearing action once exploration finishes).
     */
    static void automatedExplore(map::mapunit::MapUnit& unit,
                                 automation::civilization::AutomationCache& cache);

    /** Convenience overload creating a local [AutomationCache] (mirrors default parameter). */
    static void automatedExplore(map::mapunit::MapUnit& unit);

    /**
     * Wires `UnitAutomation`, `WorkerAutomation`, `SpecificUnitAutomation`, `BattleHelper`,
     * and `ThreatManager` callbacks into `Civilization`, `ConstructionAutomation`,
     * `CivilianUnitAutomation`, `MapUnit`, `UnitActions`, `BarbarianAutomation`, and
     * `UseGoldAutomation` while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static constexpr int CLOSE_ENEMY_TILES_AWAY_LIMIT = 5;
    static constexpr float CLOSE_ENEMY_TURNS_AWAY_LIMIT = 3.0f;
    /** Naval units chase farther - ocean engagements are not within 5 tiles. */
    static constexpr int CLOSE_ENEMY_TILES_AWAY_LIMIT_NAVAL = 25;
    static constexpr float CLOSE_ENEMY_TURNS_AWAY_LIMIT_NAVAL = 12.0f;

    static bool canRevealThrough(const map::tile::Tile& fromTile,
                                 const map::tile::Tile& candidate,
                                 bool canSeeOverObstacles,
                                 const unciv::logic::civilization::Civilization& viewer);

    static bool isGoodTileToExplore(map::mapunit::MapUnit& unit,
                                    automation::civilization::AutomationCache& cache,
                                    map::tile::Tile& tile,
                                    int unitVisibilityRange,
                                    bool canSeeOverObstacles);

    static bool tryExploreStep(map::mapunit::MapUnit& unit,
                               automation::civilization::AutomationCache& cache,
                               int unitVisibilityRange,
                               bool canSeeOverObstacles);

    static bool tryGoToRuin(map::mapunit::MapUnit& unit);

    static bool tryFogBust(map::mapunit::MapUnit& unit);

    static bool isGoodTileForFogBusting(map::mapunit::MapUnit& unit, map::tile::Tile& tile);

    /** @return `true` only if the unit has 0 movement left (or retreated after an attack). */
    static bool tryAttacking(map::mapunit::MapUnit& unit,
                             automation::civilization::AutomationCache& cache);

    static bool tryHeadTowardsEncampment(map::mapunit::MapUnit& unit);

    static bool tryRetreat(map::mapunit::MapUnit& unit,
                           automation::civilization::AutomationCache& cache);

    static bool tryHealUnit(map::mapunit::MapUnit& unit,
                            automation::civilization::AutomationCache& cache);

    /** @return `true` if the current tile is safe and [unit] can heal to full within [turns]. */
    static bool canUnitHealInTurnsOnCurrentTile(map::mapunit::MapUnit& unit,
                                                automation::civilization::AutomationCache& cache,
                                                int turns,
                                                int noEnemyDistance = 3);

    static std::unordered_set<map::tile::Tile*> getDangerousTiles(
        const map::mapunit::MapUnit& unit);

    /**
     * Moves toward the closest attackable enemy within turn/tile limits, ignoring targets
     * whose counterattack would destroy [unit] in one hit.
     */
    static bool tryAdvanceTowardsCloseEnemy(map::mapunit::MapUnit& unit);

    /** Tries to move [unit] toward the closest friendly city bordering a hostile/wary civ. */
    static bool tryPrepare(map::mapunit::MapUnit& unit);

    static bool tryAccompanySettlerOrGreatPerson(map::mapunit::MapUnit& unit);

    static bool tryHeadTowardsOurSiegedCity(map::mapunit::MapUnit& unit);

    static bool tryTakeBackCapturedCity(map::mapunit::MapUnit& unit);

    static bool tryGarrisoningLandUnit(map::mapunit::MapUnit& unit);

    static bool isCityThatNeedsDefendingInWartime(
        const unciv::logic::city::City& city,
        const unciv::logic::civilization::Civilization& viewer);
};

} // namespace unciv::logic::automation::unit
