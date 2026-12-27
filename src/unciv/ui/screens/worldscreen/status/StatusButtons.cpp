#include "unciv/ui/screens/worldscreen/status/StatusButtons.hpp"

#include "unciv/ui/screens/worldscreen/status/AutoPlayStatusButton.hpp"
#include "unciv/ui/screens/worldscreen/status/MultiplayerStatusButton.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnButton.hpp"
#include "unciv/ui/screens/worldscreen/status/SmallUnitButton.hpp"

#include <utility>

namespace unciv::ui::screens::worldscreen::status {

StatusButtons::StatusButtons(std::shared_ptr<NextTurnButton> nextTurnButtonArg)
    : nextTurnButton(std::move(nextTurnButtonArg)) {
    if (nextTurnButton) {
        add(nextTurnButton);
    }
}

void StatusButtons::update(bool verticalWrap) {
    clearChildren();
    if (verticalWrap) {
        if (nextTurnButton) {
            add(nextTurnButton);
        }
        if (smallUnitButton) {
            row();
            add(smallUnitButton).padTop(padYSpace).right();
        }
        if (autoPlayStatusButton) {
            row();
            add(autoPlayStatusButton).padTop(padYSpace).right();
        }
        if (multiplayerStatusButton) {
            row();
            add(multiplayerStatusButton).padTop(padYSpace).right();
        }
    } else {
        if (multiplayerStatusButton) {
            add(multiplayerStatusButton).padRight(padXSpace).top();
        }
        if (autoPlayStatusButton) {
            add(autoPlayStatusButton).padRight(padXSpace).top();
        }
        if (smallUnitButton) {
            add(smallUnitButton).padRight(padXSpace).top();
        }
        if (nextTurnButton) {
            add(nextTurnButton);
        }
    }
    pack();
}

void StatusButtons::dispose() {
    if (autoPlayStatusButton) {
        autoPlayStatusButton->dispose();
    }
    if (multiplayerStatusButton) {
        multiplayerStatusButton->dispose();
    }
}

} // namespace unciv::ui::screens::worldscreen::status
