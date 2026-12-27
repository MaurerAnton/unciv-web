#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <functional>
#include <unordered_set>

namespace unciv::logic::automation::civilization {

/**
 * Turn-level AI automation for the barbarian civilization: moves ranged units first,
 * then melee units, then remaining units (including captured civilians), and clears
 * accumulated barbarian popup alerts.
 *
 * Mirrors `com.unciv.logic.automation.civilization.BarbarianAutomation` 1:1.
 */
class BarbarianAutomation {
public:
    /**
     * Optional runtime callbacks allowing `UnitAutomation` and `BattleHelper` to supply
     * custom overrides once translated. When unset, complete built-in 1:1 native
     * implementations are used directly.
     */
    struct RuntimeHooks {
        /** Mirrors `UnitAutomation.wander(unit, stayInTerritory, tilesToAvoid)`. */
        std::function<void(map::mapunit::MapUnit&,
                           bool stayInTerritory,
                           const std::unordered_set<const map::tile::Tile*>& tilesToAvoid)>
            wander;

        /** Mirrors `UnitAutomation.tryUpgradeUnit(unit)`. */
        std::function<bool(map::mapunit::MapUnit&)> tryUpgradeUnit;

        /** Mirrors `UnitAutomation.tryPillageImprovement(unit, onlyPillageToHeal)`. */
        std::function<bool(map::mapunit::MapUnit&, bool onlyPillageToHeal)>
            tryPillageImprovement;

        /** Mirrors `BattleHelper.tryAttackNearbyEnemy(unit, stayOnTile)`. */
        std::function<bool(map::mapunit::MapUnit&, bool stayOnTile)> tryAttackNearbyEnemy;

        /** Mirrors `BattleHelper.tryDisembarkUnitToAttackPosition(unit)`. */
        std::function<bool(map::mapunit::MapUnit&)> tryDisembarkUnitToAttackPosition;
    };

    logic::civilization::Civilization& civInfo;

    explicit BarbarianAutomation(logic::civilization::Civilization& civInfoRef) noexcept
        : civInfo(civInfoRef) {}

    /** Executes barbarian automation for all barbarian units and clears `popupAlerts`. */
    void automate();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void automateUnit(map::mapunit::MapUnit& unit);
    void automateCapturedCivilian(map::mapunit::MapUnit& unit);
    void automateUnitOnEncampment(map::mapunit::MapUnit& unit);
    void automateCombatUnit(map::mapunit::MapUnit& unit);

    static void invokeWander(map::mapunit::MapUnit& unit);
    static bool invokeTryUpgradeUnit(map::mapunit::MapUnit& unit);
    static bool invokeTryPillageImprovement(map::mapunit::MapUnit& unit,
                                            bool onlyPillageToHeal = false);
    static bool invokeTryAttackNearbyEnemy(map::mapunit::MapUnit& unit,
                                           bool stayOnTile = false);
    static bool invokeTryDisembarkUnitToAttackPosition(map::mapunit::MapUnit& unit);
};

} // namespace unciv::logic::automation::civilization
