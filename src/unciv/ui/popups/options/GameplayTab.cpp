#include "unciv/ui/popups/options/GameplayTab.hpp"

namespace unciv::ui::popups::options {

GameplayTab::GameplayTab(OptionsPopup& optionsPopup) : OptionsPopupTab(optionsPopup) {}

void GameplayTab::lateInitialize() {
    addCheckbox("Check for idle units", settings.checkForDueUnits, /*updateWorld=*/true);
    addCheckbox("'Next unit' button cycles idle units", settings.checkForDueUnitsCycles,
                /*updateWorld=*/true);
    addCheckbox("Show Small Skip/Cycle Unit Button", settings.smallUnitButton,
                /*updateWorld=*/true);
    addCheckbox("Auto Unit Cycle", settings.autoUnitCycle, /*updateWorld=*/true);
    addCheckbox("Cycle idle units by distance", settings.alternateUnitCycleOrder,
                /*updateWorld=*/true);
    addCheckbox("Move units with a single tap", settings.singleTapMove);
    addCheckbox("Move units with a long tap", settings.longTapMove);
    addCheckbox("Order trade offers by amount", settings.orderTradeOffersByAmount);
    addCheckbox("Ask for confirmation when pressing next turn", settings.confirmNextTurn);

    addSlider<int>("Notifications log max turns", settings.notificationsLogMaxTurns, 3, 15, 1,
                   [this](float value, bool /*isDragging*/) {
                       settings.notificationsLogMaxTurns = static_cast<int>(value);
                   });

    OptionsPopupTab::lateInitialize();
}

} // namespace unciv::ui::popups::options
