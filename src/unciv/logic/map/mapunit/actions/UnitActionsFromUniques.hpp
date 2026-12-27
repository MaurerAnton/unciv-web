#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <optional>
#include <string>
#include <vector>

namespace unciv::logic::map::mapunit::actions {

/**
 * Factory functions for unit actions driven by unit/civ uniques (Found City, Set Up,
 * Paradrop, Air Sweep, Guard, Trigger Unique, Add in Capital, Create Improvement,
 * Transform, and Repair).
 *
 * Mirrors `com.unciv.logic.map.mapunit.actions.UnitActionsFromUniques` 1:1.
 */
class UnitActionsFromUniques {
public:
    /**
     * Produces a [UnitActionData] for founding a city (or puppet city).
     * @param unit The unit to do the founding.
     * @param tile The tile to found a city on.
     * @return `std::nullopt` if impossible (unit lacks the ability to found, water/impassable,
     *         or one-city challenge already owned capital), otherwise a [UnitActionData] whose
     *         `action` is empty if founding cannot be performed right now.
     */
    static std::optional<UnitActionData> getFoundCityAction(MapUnit& unit, tile::Tile& tile);

    static std::optional<UnitActionData> getSetupAction(MapUnit& unit, tile::Tile& tile);

    static std::optional<UnitActionData> getParadropAction(MapUnit& unit, tile::Tile& tile);

    static std::optional<UnitActionData> getAirSweepAction(MapUnit& unit, tile::Tile& tile);

    /** Instead of Withdrawing, stand your ground (distinct from Fortify). */
    static std::optional<UnitActionData> getGuardAction(MapUnit& unit, tile::Tile& tile);

    static std::vector<UnitActionData> getTriggerUniqueActions(MapUnit& unit, tile::Tile& tile);

    static std::optional<UnitActionData> getAddInCapitalAction(MapUnit& unit, tile::Tile& tile);

    static std::vector<UnitActionData> getImprovementCreationActions(MapUnit& unit,
                                                                     tile::Tile& tile);

    /** Public - used in SpecificUnitAutomation. */
    static std::vector<UnitActionData> getImprovementConstructionActionsFromGeneralUnique(
        MapUnit& unit, tile::Tile& tile);

    static std::vector<UnitActionData> getTransformActions(MapUnit& unit, tile::Tile& tile);

    /** Overload defaulting `tile` to `unit.getTile()`. */
    static int getRepairTurns(const MapUnit& unit);

    static int getRepairTurns(const MapUnit& unit, const tile::Tile& tile);

    /** Public - used in WorkerAutomation. Overload defaulting `tile` to `unit.getTile()`. */
    static std::optional<UnitActionData> getRepairAction(MapUnit& unit);

    /** Public - used in WorkerAutomation. */
    static std::optional<UnitActionData> getRepairAction(MapUnit& unit, tile::Tile& tile);

private:
    /**
     * Checks whether [civInfo] founding a city on [tile] would break a non-settling promise.
     * @return `std::nullopt` if no promises broken, else a comma-separated list of leader names.
     */
    static std::optional<std::string> getLeadersWePromisedNotToSettleNear(
        const civilization::Civilization& civInfo, const tile::Tile& tile);

    static std::optional<UnitActionData> getWaterImprovementAction(MapUnit& unit, tile::Tile& tile);
};

} // namespace unciv::logic::map::mapunit::actions
