#pragma once

#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <functional>

namespace unciv::ui::screens::pickerscreens {

/**
 * Prompt dialog allowing the player to assign or clear a custom instance name on a unit.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.UnitRenamePopup` 1:1.
 */
class UnitRenamePopup {
public:
    basescreen::BaseScreen& screen;
    view::MapUnitView unit;
    std::function<void()> actionOnClose;

    UnitRenamePopup(basescreen::BaseScreen& screenRef,
                    view::MapUnitView unitView,
                    std::function<void()> onCloseAction);

    ~UnitRenamePopup() = default;
};

} // namespace unciv::ui::screens::pickerscreens
