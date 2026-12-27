#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"

#include <memory>

namespace unciv::ui::popups::options {

/**
 * The "Automation" tab inside [OptionsPopup], configuring worker/unit/city automation
 * and AutoPlay controls.
 *
 * Mirrors `com.unciv.ui.popups.options.AutomationTab` 1:1.
 */
class AutomationTab : public OptionsPopupTab {
public:
    std::shared_ptr<gdx::Table> autoPlayMaxTurnsSliderTable;
    gdx::Cell* autoPlayMaxTurnsSliderCell = nullptr;

    explicit AutomationTab(OptionsPopup& optionsPopup);
    ~AutomationTab() override = default;

    void lateInitialize() override;

private:
    void allCitiesChooseNextConstruction(bool shouldAutoAssignCityProduction);
};

} // namespace unciv::ui::popups::options
