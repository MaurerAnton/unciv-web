#pragma once

#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

namespace unciv::ui::screens {

/**
 * Initial splash screen displaying the Unciv banner while the engine boots before the skin
 * is loaded.
 *
 * Mirrors `com.unciv.ui.screens.GameStartScreen : BaseScreen()` 1:1.
 */
class GameStartScreen : public basescreen::BaseScreen {
public:
    GameStartScreen();
    ~GameStartScreen() override = default;

    /**
     * Registers the `GameStartScreen` factory on `UncivGame::RuntimeHooks` while preserving
     * any already-registered hooks (idempotent).
     */
    static void registerRuntimeHooks();
};

} // namespace unciv::ui::screens
