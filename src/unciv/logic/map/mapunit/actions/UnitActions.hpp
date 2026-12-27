#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit::actions {

/**
 * Manages creation and invocation of [UnitActionData] instances for a [MapUnit].
 *
 * - API used by UI: `getUnitActions(unit)` without `unitActionType` parameter (via `UiUnitActions`)
 * - API used by Automation: `invokeUnitAction(unit, unitActionType, id)`
 * - API used by unit tests: `getUnitActions(unit, unitActionType)`
 *
 * Mirrors `com.unciv.logic.map.mapunit.actions.UnitActions` 1:1.
 */
class UnitActions {
public:
    using RuntimeHooks = UnitActionRuntimeHooks;

    /**
     * Gets an instance of [UnitActionData] of [unitActionType] for [unit] and executes its
     * `action` if enabled.
     *
     * Includes optimization for direct creation of the needed instance type; falls back to
     * enumerating `getUnitActions` to look for the given type.
     *
     * @param id Selects among several actions of the same type (`std::nullopt` accepts any).
     * @return `true` if an enabled matching action was found and invoked, else `false`.
     */
    static bool invokeUnitAction(MapUnit& unit,
                                 UnitActionType unitActionType,
                                 const std::optional<std::string>& id = std::nullopt);

    /** Gets all currently possible instances of [UnitActionData] for [unit] on its current tile. */
    static std::vector<UnitActionData> getUnitActions(MapUnit& unit);

    /** Gets all currently possible instances of [UnitActionData] for [unit] on [tile]. */
    static std::vector<UnitActionData> getUnitActions(MapUnit& unit, tile::Tile& tile);

    /**
     * Gets all instances of [UnitActionData] of [unitActionType] for [unit] on its current tile.
     */
    static std::vector<UnitActionData> getUnitActions(MapUnit& unit, UnitActionType unitActionType);

    /**
     * Gets all instances of [UnitActionData] of [unitActionType] for [unit] on [tile].
     *
     * Includes optimization for direct creation of the needed instance type; falls back to
     * enumerating unmapped actions when no direct getter is registered.
     * @param tile The tile to check the action for, as if the unit were standing on it -
     *             invoking the action always acts on the unit's actual tile.
     */
    static std::vector<UnitActionData> getUnitActions(MapUnit& unit,
                                                      UnitActionType unitActionType,
                                                      tile::Tile& tile);

    // Runtime hook management forwarding to the shared `UnitActionRuntimeHooks` registry.
    static void setRuntimeHooks(RuntimeHooks hooks) {
        setUnitActionRuntimeHooks(std::move(hooks));
    }
    static RuntimeHooks getRuntimeHooks() { return getUnitActionRuntimeHooks(); }
    static void resetRuntimeHooks() { resetUnitActionRuntimeHooks(); }

private:
    using SingleActionGetter =
        std::function<std::optional<UnitActionData>(MapUnit&, tile::Tile&)>;
    using MultiActionGetter =
        std::function<std::vector<UnitActionData>(MapUnit&, tile::Tile&)>;

    /** Action types that yield at most one action, in exact upstream registration order. */
    static const gdx::OrderedMap<UnitActionType, SingleActionGetter>&
    actionTypeToSingleFunctions();

    /** Action types that can yield several actions, e.g. one per matching unique. */
    static const gdx::OrderedMap<UnitActionType, MultiActionGetter>&
    actionTypeToMultiFunctions();

    static void addUnmappedUnitActions(MapUnit& unit,
                                       tile::Tile& tile,
                                       std::vector<UnitActionData>& out);

    static void addEscortAction(MapUnit& unit, std::vector<UnitActionData>& out);

    static void addExplorationActions(MapUnit& unit, std::vector<UnitActionData>& out);

    static void addFortifyActions(MapUnit& unit,
                                  tile::Tile& tile,
                                  std::vector<UnitActionData>& out);

    static void addSleepActions(MapUnit& unit,
                                tile::Tile& tile,
                                std::vector<UnitActionData>& out);

    static std::optional<UnitActionData> getGiftAction(MapUnit& unit, tile::Tile& tile);

    static void addAutomateActions(MapUnit& unit, std::vector<UnitActionData>& out);

    /** Skip one turn: marks a unit as `due = false` so it does not cycle back in the queue. */
    static void addSkipAction(MapUnit& unit, std::vector<UnitActionData>& out);
};

} // namespace unciv::logic::map::mapunit::actions
