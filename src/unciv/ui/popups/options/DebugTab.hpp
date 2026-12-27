#pragma once

#include "unciv/logic/GameInfo.hpp"
#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"

namespace unciv::ui::popups::options {

/**
 * The hidden "Debug" tab inside [OptionsPopup] (unlocked via secret key or password),
 * providing simulation controls, debug flags, save compression toggles, Scene2D debug mode,
 * tech/resource cheats, clipboard hotseat loading, mod category updates, and crash testing.
 *
 * Mirrors `com.unciv.ui.popups.options.DebugTab` 1:1.
 */
class DebugTab : public OptionsPopupTab {
public:
    explicit DebugTab(OptionsPopup& optionsPopup);
    ~DebugTab() override = default;

    void lateInitialize() override;

private:
    void addSimulationControls();
    static void unlockAllTechs(logic::GameInfo& gameInfo);
    static void giveResources(logic::GameInfo& gameInfo);
    void loadAsHotseatFromClipboard();
};

} // namespace unciv::ui::popups::options
