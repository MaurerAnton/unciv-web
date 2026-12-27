#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"
#include "unciv/ui/screens/worldscreen/unit/actions/UiUnitAction.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/TileView.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen::worldmap {
class WorldMapHolder;
} // namespace unciv::ui::screens::worldscreen::worldmap

namespace unciv::ui::screens::worldscreen::unit::actions {

class UnitActionsTable;

/**
 * Actions offered as buttons that do not change the game by themselves, but only open some UI
 * element (pickers) or switch a UI mode. They are not logic `UnitActions`.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.actions.UiOnlyUnitActions` 1:1.
 */
class UiOnlyUnitActions {
public:
    /**
     * Runtime callbacks decoupling `UiOnlyUnitActions` from not-yet-translated screens and
     * WorldScreen widgets (`PromotionPickerScreen`, `ImprovementPickerScreen`, `WorldMapHolder`,
     * `UnitTable`, `WorldScreen`).
     */
    struct RuntimeHooks {
        /** Mirrors `PromotionPickerScreen(unit)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(const view::MapUnitView& unit)>
            createPromotionPickerScreen;

        /** Mirrors `ImprovementPickerScreen(tile, unit, onAccept)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            const view::TileView& tile,
            const view::MapUnitView& unit,
            std::function<void()> onAccept)>
            createImprovementPickerScreen;

        /**
         * Optional override mirroring `ImprovementPickerScreen.canReport(problems)`.
         * Defaults to `all_of(problems, ImprovementBuildingProblemUtil::reportable)`.
         */
        std::function<bool(const gdx::OrderedSet<logic::map::tile::ImprovementBuildingProblem>&)>
            canReportImprovementProblems;

        /** Mirrors `GUI.getMap().setCenterPosition(position, immediately)`. */
        std::function<void(worldmap::WorldMapHolder& mapHolder,
                           logic::map::HexCoord position,
                           bool immediately)>
            setMapCenterPosition;

        /** Mirrors `worldScreen.bottomUnitTable.selectedUnits.size`. */
        std::function<std::size_t(const WorldScreen& worldScreen)> getSelectedUnitsCount;

        /** Mirrors `worldScreen.bottomUnitTable.selectedUnitIsSwapping`. */
        std::function<bool(const WorldScreen& worldScreen)> isSelectedUnitSwapping;

        /** Mirrors `worldScreen.bottomUnitTable.selectedUnitIsSwapping = value`. */
        std::function<void(WorldScreen& worldScreen, bool value)> setSelectedUnitSwapping;

        /** Mirrors `worldScreen.bottomUnitTable.selectedUnitIsConnectingRoad`. */
        std::function<bool(const WorldScreen& worldScreen)> isSelectedUnitConnectingRoad;

        /** Mirrors `worldScreen.bottomUnitTable.selectedUnitIsConnectingRoad = value`. */
        std::function<void(WorldScreen& worldScreen, bool value)> setSelectedUnitConnectingRoad;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(WorldScreen& worldScreen, bool value)> setWorldScreenShouldUpdate;

        /** Mirrors `worldScreen.switchToNextUnit()`. */
        std::function<void(WorldScreen& worldScreen)> switchToNextUnit;
    };

    UiOnlyUnitActions() = delete;

    static std::vector<UiUnitAction> getUnitActions(const view::MapUnitView& unit);

    /**
     * Creates the "paging" actions for:
     * - `first`  - [UiUnitActionType::ShowAdditionalActions] (page forward)
     * - `second` - [UiUnitActionType::HideAdditionalActions] (page back)
     */
    static std::pair<UiUnitAction, UiUnitAction> getPagingActions(
        const view::MapUnitView& unit, UnitActionsTable& actionsTable);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static UiUnitAction getDisbandAction(const view::MapUnitView& unit);
    static std::optional<UiUnitAction> getPromoteAction(const view::MapUnitView& unit);
    static std::optional<UiUnitAction> getShowUnitDestinationAction(const view::MapUnitView& unit);
    static std::optional<UiUnitAction> getSwapAction(const view::MapUnitView& unit);
    static std::optional<UiUnitAction> getConnectRoadAction(const view::MapUnitView& unit);
    static std::optional<UiUnitAction> getConstructImprovementAction(const view::MapUnitView& unit);
};

} // namespace unciv::ui::screens::worldscreen::unit::actions
