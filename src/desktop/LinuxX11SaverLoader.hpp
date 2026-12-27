#pragma once

#include "unciv/logic/files/PlatformSaverLoader.hpp"

#include <string>

namespace unciv::ui::screens::basescreen {
class UncivStage;
} // namespace unciv::ui::screens::basescreen

namespace unciv::app::desktop {

/**
 * Linux X11 implementation of [logic::files::PlatformSaverLoader] using Unciv's in-game
 * Scene2D [logic::files::FileChooser] dialog instead of a native toolkit file chooser.
 *
 * Mirrors `com.unciv.app.desktop.LinuxX11SaverLoader` 1:1.
 */
class LinuxX11SaverLoader : public logic::files::PlatformSaverLoader {
public:
    LinuxX11SaverLoader() = default;
    ~LinuxX11SaverLoader() override = default;

    void requestSaveLocation(const std::string& suggestedLocation,
                             const std::string& mimeType,
                             SaveLocationChosenCallback onLocationChosen,
                             ErrorCallback onError = {}) override;

    void requestLoadLocation(LoadLocationChosenCallback onLocationChosen,
                             ErrorCallback onError = {}) override;

    /** Returns the active screen's `UncivStage` (`UncivGame.Current.screen!!.stage`). */
    ui::screens::basescreen::UncivStage& stage() const;

    /**
     * Returns true on Linux systems running under an X11 graphics session where the
     * in-game GDX FileChooser should be preferred over a toolkit dialog.
     */
    static bool isRequired();

    /** Registers `LinuxX11SaverLoader` callbacks into `DesktopLauncher::RuntimeHooks`. */
    static void registerDesktopLauncherHooks();
};

} // namespace unciv::app::desktop
