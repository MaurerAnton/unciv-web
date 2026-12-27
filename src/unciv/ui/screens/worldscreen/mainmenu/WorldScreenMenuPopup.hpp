#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::worldscreen::mainmenu {

/**
 * The in-game menu called from the "Hamburger" button top-left.
 *
 * Popup automatically opens as soon as it is initialized.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.mainmenu.WorldScreenMenuPopup` 1:1.
 */
class WorldScreenMenuPopup : public popups::Popup {
public:
    /**
     * Runtime callbacks decoupling `WorldScreenMenuPopup` from the not-yet-translated
     * `WorldScreen` and `LoadGameScreen` BaseScreen adapter.
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.stage`. */
        std::function<gdx::Stage*(worldscreen::WorldScreen& worldScreen)> getStage;

        /** Mirrors `worldScreen.autoPlay.stopAutoPlay()`. */
        std::function<void(worldscreen::WorldScreen& worldScreen)> stopAutoPlay;

        /** Mirrors `&worldScreen.gameInfo`. */
        std::function<logic::GameInfo*(worldscreen::WorldScreen& worldScreen)> getGameInfo;

        /** Mirrors `&worldScreen.game`. */
        std::function<UncivGame*(worldscreen::WorldScreen& worldScreen)> getGame;

        /** Mirrors `worldScreen.isCrampedPortrait()`. */
        std::function<bool(const worldscreen::WorldScreen& worldScreen)> isCrampedPortrait;

        /** Mirrors `worldScreen.openCivilopedia()`. */
        std::function<void(worldscreen::WorldScreen& worldScreen)> openCivilopedia;

        /** Mirrors `worldScreen.openSaveGameScreen()`. */
        std::function<void(worldscreen::WorldScreen& worldScreen)> openSaveGameScreen;

        /** Mirrors `LoadGameScreen()` wrapped as a `BaseScreen` for `game.pushScreen`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>()> createLoadGameScreen;

        /** Mirrors `worldScreen.openNewGameScreen()`. */
        std::function<void(worldscreen::WorldScreen& worldScreen)> openNewGameScreen;

        /** Mirrors `worldScreen.openOptionsPopup(withDebug = withDebug)`. */
        std::function<void(worldscreen::WorldScreen& worldScreen, bool withDebug)> openOptionsPopup;

        /** Mirrors `worldScreen.openDeveloperConsole()`. */
        std::function<void(worldscreen::WorldScreen& worldScreen)> openDeveloperConsole;
    };

    /** Mirrors `val worldScreen: WorldScreen`. */
    worldscreen::WorldScreen& worldScreen;

    explicit WorldScreenMenuPopup(worldscreen::WorldScreen& worldScreenRef,
                                  bool expertMode = false);
    ~WorldScreenMenuPopup() override = default;

    WorldScreenMenuPopup(const WorldScreenMenuPopup&) = delete;
    WorldScreenMenuPopup& operator=(const WorldScreenMenuPopup&) = delete;
    WorldScreenMenuPopup(WorldScreenMenuPopup&&) = delete;
    WorldScreenMenuPopup& operator=(WorldScreenMenuPopup&&) = delete;

    /**
     * Heap factory that ensures the popup's stage entry holds an owning `shared_ptr`
     * after construction (useful when callers do not retain the returned pointer).
     */
    static std::shared_ptr<WorldScreenMenuPopup> create(worldscreen::WorldScreen& worldScreenRef,
                                                        bool expertMode = false);

    /** Returns whether the popup layout resolved to a single column. */
    bool isSingleColumn() const noexcept { return singleColumn_; }

    /**
     * Registers `MainMenuScreen::RuntimeHooks::closeWorldScreenMenuPopups` if unset,
     * allowing `MainMenuScreen` to close open `WorldScreenMenuPopup` instances.
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static gdx::Stage& resolveWorldScreenStage(worldscreen::WorldScreen& worldScreenRef);
    static logic::GameInfo* resolveWorldScreenGameInfo(worldscreen::WorldScreen& worldScreenRef);
    static UncivGame* resolveWorldScreenGame(worldscreen::WorldScreen& worldScreenRef);
    static int cellColumn(const gdx::Table& table, const gdx::Cell& targetCell);

    bool isWorldScreenCrampedPortrait() const;
    void stopWorldScreenAutoPlay();
    void openWorldScreenCivilopedia();
    void openWorldScreenSaveGameScreen();
    void openWorldScreenLoadGameScreen();
    void openWorldScreenNewGameScreen();
    void openWorldScreenVictoryScreen();
    void openWorldScreenOptionsPopup(bool withDebug = false);
    void openWorldScreenDeveloperConsole();

    /** Mirrors `private fun <T: Actor?> Cell<T>.nextColumn()`. */
    void nextColumn(gdx::Cell& cell);

    bool singleColumn_ = false;
};

} // namespace unciv::ui::screens::worldscreen::mainmenu
