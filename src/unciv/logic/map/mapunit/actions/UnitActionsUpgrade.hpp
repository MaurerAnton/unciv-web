#pragma once

#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <string>
#include <vector>

namespace unciv::logic::map::mapunit::actions {

/**
 * Factory and display-title formatting for unit upgrade actions.
 *
 * Mirrors `com.unciv.logic.map.mapunit.actions.UnitActionsUpgrade` 1:1.
 */
class UnitActionsUpgrade {
public:
    /** Overload defaulting `tile` to `unit.getTile()`. */
    static std::vector<UnitActionData> getUpgradeActions(MapUnit& unit);

    /** Returns all player-visible regular upgrade actions for [unit] on [tile]. */
    static std::vector<UnitActionData> getUpgradeActions(MapUnit& unit, tile::Tile& tile);

    /** Typed variant returning [UpgradeUnitActionData] directly (defaulting `tile` to `unit.getTile()`). */
    static std::vector<UpgradeUnitActionData> getUpgradeUnitActions(MapUnit& unit);

    /** Typed variant returning [UpgradeUnitActionData] directly for [unit] on [tile]. */
    static std::vector<UpgradeUnitActionData> getUpgradeUnitActions(MapUnit& unit,
                                                                    tile::Tile& tile);

    static std::string getUpgradeTitle(const PossibleUpgrade& upgrade);
};

} // namespace unciv::logic::map::mapunit::actions
