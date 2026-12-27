#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/view/CivView.hpp"

#include <functional>
#include <memory>
#include <optional>

namespace unciv::ui::screens::worldscreen {

/**
 * Interstitial screen displayed between turns in local hotseat multiplayer games,
 * prompting the next human player before revealing their `WorldScreen`.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.PlayerReadyScreen` 1:1.
 */
class PlayerReadyScreen : public basescreen::BaseScreen {
public:
    /**
     * Runtime callbacks decoupling `PlayerReadyScreen` from the not-yet-translated
     * `WorldScreen` definition (`selectedGameView.civView` and `BaseScreen` upcast).
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.selectedGameView.civView`. */
        std::function<std::optional<view::CivView>(WorldScreen& worldScreen)>
            getWorldScreenCivView;

        /** Upcasts the referenced `WorldScreen` to a `std::shared_ptr<BaseScreen>`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            WorldScreen& worldScreen, const std::shared_ptr<WorldScreen>& sharedWorldScreen)>
            worldScreenToBaseScreen;
    };

    explicit PlayerReadyScreen(WorldScreen& worldScreen);
    explicit PlayerReadyScreen(std::shared_ptr<WorldScreen> worldScreen);
    ~PlayerReadyScreen() override = default;

    /**
     * Registers `PlayerReadyScreen` creation into `UncivGame::RuntimeHooks::createPlayerReadyScreen`
     * while preserving any callbacks already installed (idempotent).
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void initializeUI(WorldScreen& worldScreen,
                      std::shared_ptr<WorldScreen> worldScreenShared);

    static std::optional<view::CivView> resolveCivView(
        WorldScreen& worldScreen,
        std::shared_ptr<view::GameView>& fallbackGameViewOwner);
    static std::shared_ptr<basescreen::BaseScreen> resolveWorldScreenAsBaseScreen(
        WorldScreen& worldScreen,
        const std::shared_ptr<WorldScreen>& worldScreenShared);

    std::shared_ptr<view::GameView> fallbackGameView_;
};

} // namespace unciv::ui::screens::worldscreen
