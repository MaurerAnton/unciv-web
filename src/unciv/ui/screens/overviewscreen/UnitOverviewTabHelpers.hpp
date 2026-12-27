#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/TileView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::overviewscreen {

class EmpireOverviewScreen;
class UnitOverviewTab;

/**
 * Helper library for `UnitOverviewTabColumn` (and shared runtime hooks for the
 * Unit Overview tab suite).
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.UnitOverviewTabHelpers` 1:1.
 */
class UnitOverviewTabHelpers {
public:
    /**
     * Optional runtime callbacks decoupling the Unit Overview tab suite from not-yet-translated
     * `EmpireOverviewScreen`, `WorldScreen::mapHolder`, `UnitRenamePopup`, and `PromotionPickerScreen`.
     */
    struct RuntimeHooks {
        /** Mirrors `GUI.resetToWorldScreen(); GUI.getMap().setCenterPosition(pos, forceSelectUnit = unit)`. */
        std::function<void(const logic::map::HexCoord& position,
                           const std::optional<view::MapUnitView>& unit)>
            showWorldScreenAt;

        /** Mirrors `UnitRenamePopup(overviewScreen, unit) { onRename() }`. */
        std::function<void(EmpireOverviewScreen& overviewScreen,
                           const view::MapUnitView& unit,
                           std::function<void()> onRename)>
            openUnitRenamePopup;

        /** Mirrors `overviewScreen.game.pushScreen { PromotionPickerScreen(unit) { onPromote() } }`. */
        std::function<void(EmpireOverviewScreen& overviewScreen,
                           const view::MapUnitView& unit,
                           std::function<void()> onPromote)>
            openPromotionPicker;

        /** Mirrors `overviewScreen.stage`. */
        std::function<gdx::Stage*(EmpireOverviewScreen& overviewScreen)> getOverviewScreenStage;

        /** Mirrors `overviewScreen.select(category, selection)`. */
        std::function<void(EmpireOverviewScreen& overviewScreen,
                           models::metadata::OverviewCategory category,
                           const std::string& selection)>
            selectOverviewEntry;

        /** Mirrors `overviewScreen.resizePage(tab)`. */
        std::function<void(EmpireOverviewScreen& overviewScreen, gdx::Table& tab)>
            resizeOverviewPage;

        /** Mirrors `overviewScreen.persistState.last = category`. */
        std::function<void(EmpireOverviewScreen& overviewScreen,
                           models::metadata::OverviewCategory category)>
            setPersistStateLast;
    };

    virtual ~UnitOverviewTabHelpers() = default;

    static void showWorldScreenAt(const view::MapUnitView& unit);
    static void showWorldScreenAt(const view::TileView& tile);

    static std::optional<std::string> getActionText(const view::MapUnitView& unit);

    static std::shared_ptr<gdx::Table> getUpgradeTable(const view::MapUnitView& unitView,
                                                       UnitOverviewTab& actionContext);

    static std::optional<std::string> getUpgradeSortString(const view::MapUnitView& unitView);

    static std::shared_ptr<gdx::Table> getPromotionsTable(const view::MapUnitView& unitView,
                                                          UnitOverviewTab& actionContext);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void showWorldScreenAt(const logic::map::HexCoord& position,
                                  const std::optional<view::MapUnitView>& unit);
    static std::optional<std::string> getWorkerActionText(const view::MapUnitView& unit);
    static void updatePromotionsTable(gdx::Table& table,
                                      const view::MapUnitView& unitView,
                                      bool canEnable);
};

} // namespace unciv::ui::screens::overviewscreen
