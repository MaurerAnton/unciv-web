#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/popups/ScrollableAnimatedMenuPopup.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaHistory.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::screens::civilopediascreen {

/**
 * Right-click menu on the Civilopedia back button listing the navigation history.
 *
 * Mirrors `com.unciv.ui.screens.civilopediascreen.CivilopediaHistoryMenu` 1:1.
 */
class CivilopediaHistoryMenu : public popups::ScrollableAnimatedMenuPopup {
public:
    /**
     * @param stage  Stage the menu is shown on.
     * @param button Target actor the menu is aligned to (`Align::bottomRight`).
     * @param isValid Predicate marking entries that may be navigated to.
     * @param action Delegate performing the navigation.
     */
    CivilopediaHistoryMenu(gdx::Stage& stage,
                           const gdx::Actor& button,
                           CivilopediaHistory::EntryPredicate isValid,
                           CivilopediaHistory::EntryAction action);

    ~CivilopediaHistoryMenu() override = default;

    CivilopediaHistoryMenu(const CivilopediaHistoryMenu&) = delete;
    CivilopediaHistoryMenu& operator=(const CivilopediaHistoryMenu&) = delete;

    /** `override fun createFixedContent(): Table? = null`. */
    std::shared_ptr<gdx::Table> createFixedContent() override;

    /** `override fun createScrollableContent() = Table().apply { ... }`. */
    std::shared_ptr<gdx::Table> createScrollableContent() override;

    /**
     * Triggers the deferred content creation and opening.
     *
     * The base constructor schedules that work while no `shared_ptr` owns this instance yet, so
     * its weak self-reference would be empty. Callers holding the `shared_ptr` invoke this
     * afterwards.
     */
    void showMenu();

private:
    CivilopediaHistory::EntryPredicate isValid_;
    CivilopediaHistory::EntryAction action_;
};

} // namespace unciv::ui::screens::civilopediascreen
