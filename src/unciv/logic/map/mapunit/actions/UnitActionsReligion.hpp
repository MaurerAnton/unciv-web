#pragma once

#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <optional>

namespace unciv::logic::map::mapunit::actions {

/**
 * Factory functions for religion-related unit actions (Found Religion, Enhance Religion,
 * Spread Religion, and Remove Heresy).
 *
 * Mirrors `com.unciv.logic.map.mapunit.actions.UnitActionsReligion` 1:1.
 */
class UnitActionsReligion {
public:
    static std::optional<UnitActionData> getFoundReligionAction(MapUnit& unit, tile::Tile& tile);

    static std::optional<UnitActionData> getEnhanceReligionAction(MapUnit& unit, tile::Tile& tile);

    static std::optional<UnitActionData> getSpreadReligionAction(MapUnit& unit, tile::Tile& tile);

    static std::optional<UnitActionData> getRemoveHeresyAction(MapUnit& unit, tile::Tile& tile);

private:
    static int getPressureAddedFromSpread(const MapUnit& unit);
};

} // namespace unciv::logic::map::mapunit::actions
