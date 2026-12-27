#pragma once

#include "unciv/ui/components/extensions/MusicControls.hpp"
#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"

namespace unciv::ui::popups::options {

/**
 * The "Sound" tab inside [OptionsPopup], providing volume sliders, music controls,
 * and optional default music track downloading.
 *
 * Mirrors `com.unciv.ui.popups.options.SoundTab` 1:1.
 */
class SoundTab : public OptionsPopupTab, public components::extensions::MusicControls {
public:
    explicit SoundTab(OptionsPopup& optionsPopup);
    ~SoundTab() override = default;

    void lateInitialize() override;

private:
    void addDownloadMusic();
};

} // namespace unciv::ui::popups::options
