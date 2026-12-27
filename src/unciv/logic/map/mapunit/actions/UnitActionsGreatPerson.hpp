#pragma once

#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <optional>

namespace unciv::logic::map::mapunit::actions {

/**
 * Factory functions for Great Person unit actions (Hurry Research, Hurry Policy,
 * Hurry Wonder, Hurry Building, and Conduct Trade Mission).
 *
 * Mirrors `com.unciv.logic.map.mapunit.actions.UnitActionsGreatPerson` 1:1.
 */
class UnitActionsGreatPerson {
public:
    /** The hurried amount does not depend on the unique, so the first matching one is enough. */
    static std::optional<UnitActionData> getHurryResearchAction(MapUnit& unit, tile::Tile& tile);

    static std::optional<UnitActionData> getHurryPolicyAction(MapUnit& unit, tile::Tile& tile);

    static std::optional<UnitActionData> getHurryWonderAction(MapUnit& unit, tile::Tile& tile);

    static std::optional<UnitActionData> getHurryBuildingAction(MapUnit& unit, tile::Tile& tile);

    static std::optional<UnitActionData> getConductTradeMissionAction(MapUnit& unit,
                                                                      tile::Tile& tile);
};

} // namespace unciv::logic::map::mapunit::actions
