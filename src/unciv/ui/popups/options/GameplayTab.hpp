#pragma once

#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"

namespace unciv::ui::popups::options {

/**
 * The "Gameplay" tab inside [OptionsPopup].
 *
 * Mirrors `com.unciv.ui.popups.options.GameplayTab` 1:1.
 */
class GameplayTab : public OptionsPopupTab {
public:
    explicit GameplayTab(OptionsPopup& optionsPopup);
    ~GameplayTab() override = default;

    void lateInitialize() override;
};

} // namespace unciv::ui::popups::options
