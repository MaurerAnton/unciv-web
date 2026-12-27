#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/map/HexMath.hpp"

#include <optional>

namespace unciv::logic::battle {

/**
 * Handles military unit capture (Prize Ships / GainFromDefeatingUnit) and civilian unit
 * capture, liberation prompts, and Settler-to-Worker conversion.
 *
 * Mirrors `com.unciv.logic.battle.BattleUnitCapture` 1:1.
 */
class BattleUnitCapture {
public:
    BattleUnitCapture() = delete;

    /**
     * Attempts to capture a defeated military [defender] on [attackedTile] via
     * `UniqueType::KillUnitCapture` or `UniqueType::GainFromDefeatingUnit`.
     * @return true iff a captured replacement unit was spawned for [attacker].
     */
    static bool tryCaptureMilitaryUnit(const ICombatant& attacker,
                                       const ICombatant& defender,
                                       map::tile::Tile& attackedTile);

    /**
     * Captures (or destroys when uncapturable / city-state capturing settler) a civilian [defender].
     * @throws std::invalid_argument if [attacker] and [defender] belong to the same civilization.
     */
    static void captureCivilianUnit(const ICombatant& attacker,
                                    const MapUnitCombatant& defender,
                                    bool checkDefeat = true);

    /**
     * Capture wrapper that also implements the rule that non-barbarians get a Worker as
     * replacement for a captured Settler.
     *
     * @return Position the captured unit ends up at, or `std::nullopt` if no Worker replacement
     *         exists in the ruleset or `placeUnitNearTile` could not place it.
     */
    static std::optional<map::HexCoord> captureOrConvertToWorker(
        map::mapunit::MapUnit& capturedUnit,
        civilization::Civilization& capturingCiv);

    /**
     * Registers `BattleUnitCapture` callbacks into `MapUnit::RuntimeHooks` and
     * `PopupAlert::RuntimeHooks` while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();

private:
    static bool unitCapturedPrizeShipsUnique(const MapUnitCombatant& attacker,
                                             const MapUnitCombatant& defender);

    static bool unitGainFromDefeatingUnit(const MapUnitCombatant& attacker,
                                          const MapUnitCombatant& defender);

    static bool spawnCapturedUnit(const MapUnitCombatant& defender,
                                  const MapUnitCombatant& attacker);
};

} // namespace unciv::logic::battle
