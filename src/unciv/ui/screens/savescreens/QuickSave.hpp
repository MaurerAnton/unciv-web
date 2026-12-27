#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/UncivGame.hpp"

#include <functional>
#include <string>

namespace unciv::ui::screens::savescreens {

/**
 * Quick-save, quick-load, and resume-from-latest-autosave orchestration helpers.
 *
 * Mirrors `com.unciv.ui.screens.savescreens.QuickSave` 1:1.
 */
class QuickSave {
public:
    /** Lightweight close handle returned for active toast or loading popups. */
    struct PopupHandle {
        std::function<void()> close;
    };

    /**
     * Runtime hooks decoupling `QuickSave` from not-yet-translated UI screens and popups
     * (`WorldScreen`, `MainMenuScreen`, `ToastPopup`, `LoadingPopup`).
     */
    struct RuntimeHooks {
        /** Mirrors `screen.autoPlay.stopAutoPlay()`. Falls back to `UncivGame::RuntimeHooks::stopWorldScreenAutoPlay`. */
        std::function<void(worldscreen::WorldScreen& screen)> stopAutoPlay;

        /** Mirrors `screen.game`. Falls back to `UncivGame::currentOrNull()`. */
        std::function<UncivGame*(mainmenuscreen::MainMenuScreen& screen)> getMainMenuGame;

        /** Mirrors `ToastPopup(message, screen)`. */
        std::function<PopupHandle(const std::string& message, worldscreen::WorldScreen& screen)>
            showWorldScreenToast;

        /** Mirrors `ToastPopup(message, screen)`. */
        std::function<PopupHandle(const std::string& message,
                                  mainmenuscreen::MainMenuScreen& screen)>
            showMainMenuToast;

        /** Mirrors `LoadingPopup(screen)`. */
        std::function<PopupHandle(mainmenuscreen::MainMenuScreen& screen)>
            showMainMenuLoadingPopup;
    };

    /**
     * Saves [gameInfo] under the `"QuickSave"` slot on the non-daemon thread pool.
     * No-op for online multiplayer games (see upstream issue #10353).
     */
    static void save(logic::GameInfo& gameInfo, worldscreen::WorldScreen& screen);

    /**
     * Stops autoplay on [screen] and asynchronously loads the `"QuickSave"` slot.
     */
    static void load(worldscreen::WorldScreen& screen);

    /**
     * Asynchronously resumes the latest local autosave (or downloads latest state for
     * online multiplayer autosaves) from [screen].
     */
    static void autoLoadGame(mainmenuscreen::MainMenuScreen& screen);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::ui::screens::savescreens
