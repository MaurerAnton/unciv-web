#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/images/IconTextButton.hpp"

namespace unciv::ui::screens::worldscreen::status {

class StatusButtons;

inline constexpr const char* nextLabel = "Cycle";
inline constexpr const char* skipLabel = "Skip";

/**
 * Secondary unit button placed beside [NextTurnButton] to cycle or skip the currently
 * selected due unit (the complement of [GameSettings::checkForDueUnitsCycles]).
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.status.SmallUnitButton : IconTextButton` 1:1.
 */
class SmallUnitButton : public images::IconTextButton {
public:
    SmallUnitButton(WorldScreen& worldScreen, StatusButtons& statusButtons);
    ~SmallUnitButton() override = default;

    void update();

private:
    WorldScreen& worldScreen_;
    StatusButtons& statusButtons_;
    bool isSkip_ = false;
};

} // namespace unciv::ui::screens::worldscreen::status
