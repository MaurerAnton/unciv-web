#pragma once

#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <optional>

namespace unciv::logic::map::mapunit::actions {

/**
 * Factory and execution logic for pillaging tile improvements and roads, including
 * randomized/fixed looting yields, healing bonuses, and war notifications.
 *
 * Mirrors `com.unciv.logic.map.mapunit.actions.UnitActionsPillage` 1:1.
 */
class UnitActionsPillage {
public:
    static std::optional<UnitActionData> getPillageAction(MapUnit& unit, tile::Tile& tile);

    /** Public - used in UnitAutomation. */
    static bool canPillage(const MapUnit& unit, const tile::Tile& tile);

private:
    static void pillageLooting(tile::Tile& tile, MapUnit& unit);
};

} // namespace unciv::logic::map::mapunit::actions
