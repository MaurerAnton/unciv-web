#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/view/CivView.hpp"

#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::overviewscreen {

class EmpireOverviewScreen;

/**
 * Namespace-level alias matching nested `EmpireOverviewTab.EmpireOverviewTabPersistableData`
 * and bridged to `models::metadata::OverviewTabPersistableData` for `GameSettings.json`
 * serialization via `OverviewPersistableData`.
 */
using EmpireOverviewTabPersistableData = models::metadata::OverviewTabPersistableData;

/**
 * Abstract base class for every tab displayed inside `EmpireOverviewScreen`.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.EmpireOverviewTab` 1:1.
 */
class EmpireOverviewTab : public gdx::Table,
                          public components::widgets::TabbedPager::IPageExtensions {
public:
    /**
     * Abstract container for persistable data:
     * - default class does nothing (`isEmpty() == true`)
     * - If persistence should end when quitting the game, do not override `isEmpty()` or
     *   `EmpireOverviewCategoriesUtil::persistDataCategory`.
     * - For persistence in `GameSettings.json`, override both.
     */
    using EmpireOverviewTabPersistableData =
        ::unciv::ui::screens::overviewscreen::EmpireOverviewTabPersistableData;

    view::CivView viewingPlayer;
    EmpireOverviewScreen& overviewScreen;
    std::shared_ptr<EmpireOverviewTabPersistableData> persistableData;
    logic::GameInfo* gameInfo = nullptr;

    EmpireOverviewTab(view::CivView viewingPlayerArg,
                      EmpireOverviewScreen& overviewScreenRef,
                      std::shared_ptr<EmpireOverviewTabPersistableData> persistedData = nullptr);
    ~EmpireOverviewTab() override = default;

    /**
     * Updates the screen's `persistState.last` category when activated through user tab selection.
     * An empty `caption` marks a `BaseScreen::resume()` refresh and does not overwrite `last`.
     */
    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;

    /**
     * Override if the tab can select a specific entry.
     * @return non-empty scrollY to set that tab's ScrollPane scrollY.
     */
    virtual std::optional<float> select(const std::string& selection);

    /** Non-null accessor matching Kotlin `val gameInfo = viewingPlayer.getCiv().gameInfo`. */
    logic::GameInfo& getGameInfo() const;
};

} // namespace unciv::ui::screens::overviewscreen
