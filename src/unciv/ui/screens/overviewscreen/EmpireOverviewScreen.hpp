#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewCategories.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewTab.hpp"
#include "unciv/view/CivView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::overviewscreen {

/**
 * Tabbed Empire Overview screen aggregating Cities, Stats, Trades, Units, Politics,
 * Resources, Religion, Wonders, International Projects, and Notifications tabs.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.EmpireOverviewScreen` 1:1.
 */
class EmpireOverviewScreen : public basescreen::BaseScreen,
                             public basescreen::RecreateOnResize {
public:
    /**
     * Runtime callbacks decoupling `EmpireOverviewScreen` from the not-yet-translated
     * `WorldScreen::notificationsScroll` widget.
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.notificationsScroll.oneTimeNotification = notification`. */
        std::function<void(const logic::civilization::Notification& notification)>
            setNotificationsScrollOneTimeNotification;
    };

    /**
     * Available height below the tabbed pager header:
     * 50 normal button height + 2*10 topTable padding + 2 Separator + 2*5 centerTable padding.
     * Since a resize recreates this screen this stays constant for the instance lifetime.
     */
    float centerAreaHeight = 0.0f;

    explicit EmpireOverviewScreen(
        view::CivView viewingPlayerArg,
        std::optional<EmpireOverviewCategories> defaultCategory = std::nullopt,
        const std::string& selection = "");
    ~EmpireOverviewScreen() override = default;

    void dispose() override;
    models::ruleset::Ruleset getCivilopediaRuleset() override;
    std::shared_ptr<basescreen::BaseScreen> recreate() override;
    void resume() override;

    /** Replaces the page actor for [tab] inside the pager so its header/size recalculates. */
    void resizePage(EmpireOverviewTab& tab);

    /** Selects the page for [category] and delegates [selection] to that tab. */
    void select(EmpireOverviewCategories category, const std::string& selection);

    /**
     * Helper to show the world screen with a temporary "one-time" notification.
     * Common to notification history, resource finder, and city WLTK demanded resource.
     */
    void showOneTimeNotification(
        const std::optional<logic::civilization::Notification>& notification);

    /** Convenience overload accepting a non-optional `Notification`. */
    void showOneTimeNotification(const logic::civilization::Notification& notification);

    /** Accessor mirroring Kotlin `internal val persistState by game.settings::overview`. */
    models::metadata::OverviewPersistableData& getPersistState();
    const models::metadata::OverviewPersistableData& getPersistState() const;

    const view::CivView& getViewingPlayer() const noexcept { return viewingPlayer_; }
    const std::shared_ptr<components::widgets::TabbedPager>& getTabbedPager() const noexcept {
        return tabbedPager_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void selectTab(EmpireOverviewTab* tab, const std::string& selection);

    view::CivView viewingPlayer_;
    std::shared_ptr<components::widgets::TabbedPager> tabbedPager_;
    gdx::OrderedMap<EmpireOverviewCategories, std::shared_ptr<EmpireOverviewTab>> pageObjects_;
};

} // namespace unciv::ui::screens::overviewscreen
