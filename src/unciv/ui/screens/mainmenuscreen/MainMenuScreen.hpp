#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcherVeto.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <atomic>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace unciv::ui::screens::mainmenuscreen {

/**
 * Unciv's main menu screen featuring an animated procedurally generated background map
 * (with optional seasonal Easter-egg overlays and floating art), primary navigation buttons,
 * Civilopedia/Discord/GitHub quick buttons, and version/About popup trigger.
 *
 * Mirrors `com.unciv.ui.screens.mainmenuscreen.MainMenuScreen : BaseScreen(), RecreateOnResize` 1:1.
 */
class MainMenuScreen : public basescreen::BaseScreen, public basescreen::RecreateOnResize {
public:
    static constexpr float mapFadeTime = 1.3f;
    static constexpr float mapFirstFadeTime = 0.3f;
    static constexpr float mapReplaceDelay = 20.0f;
    /** Inner size of the Civilopedia+Discord+Github buttons (effective size adds 2f for the thin circle). */
    static constexpr float buttonsSize = 60.0f;
    /** Distance of the Civilopedia and Discord+Github buttons from the stage edges. */
    static constexpr float buttonsPosFromEdge = 30.0f;

    /**
     * Runtime callbacks decoupling `MainMenuScreen` from not-yet-translated screens,
     * popups, and world/editor actors (`BackgroundActor`, `EditorMapHolder`, `NewGameScreen`,
     * `LoadGameScreen`, `MultiplayerScreen`, `MapEditorScreen`, `ModManagementScreen`,
     * `ToastPopup`, `Popup`, `AboutTab`, `QuickSave`, `WorldScreen`, `WorldScreenMenuPopup`).
     */
    struct RuntimeHooks {
        /** Mirrors `BackgroundActor(background, alignment)`. */
        std::function<std::shared_ptr<gdx::Actor>(
            std::shared_ptr<gdx::Drawable> drawable, int alignment)>
            createBackgroundActor;

        /** Mirrors `EditorMapHolder(mainMenuScreen, newMap) {}`. */
        std::function<std::shared_ptr<gdx::Actor>(
            MainMenuScreen& screen,
            std::shared_ptr<logic::map::TileMap> map)>
            createEditorMapHolder;

        /** Mirrors `NewGameScreen()`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>()> createNewGameScreen;

        /** Mirrors `LoadGameScreen()`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>()> createLoadGameScreen;

        /** Mirrors `LoadGameScreen.getLoadExceptionMessage(ex)` returning `(message, isUserError)`. */
        std::function<std::pair<std::string, bool>(std::exception_ptr ex)> getLoadExceptionMessage;

        /** Mirrors `MultiplayerScreen()`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>()> createMultiplayerScreen;

        /** Mirrors `MapEditorScreen()`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>()> createMapEditorScreen;

        /** Mirrors `ModManagementScreen()`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>()> createModManagementScreen;

        /** Mirrors `ToastPopup(message, screen)`. */
        std::function<void(const std::string& message, basescreen::BaseScreen& screen)> showToast;

        /** Mirrors `screen.hasOpenPopups()`. */
        std::function<bool(const basescreen::BaseScreen& screen)> hasOpenPopups;

        /** Mirrors `screen.closeAllPopups()`. */
        std::function<void(basescreen::BaseScreen& screen)> closeAllPopups;

        /**
         * Mirrors:
         * `val popup = Popup(stage); popup.add(AboutTab.asTable()).row(); popup.addCloseButton(); popup.open()`
         */
        std::function<void(basescreen::BaseScreen& screen)> showAboutPopup;

        /** Mirrors `QuickSave.autoLoadGame(screen)`. */
        std::function<void(basescreen::BaseScreen& screen)> quickSaveAutoLoadGame;

        /** Mirrors `GUI.getMap().currentTileSetStrings`. */
        std::function<std::optional<components::tilegroups::TileSetStrings>()>
            getWorldMapTileSetStrings;

        /** Mirrors `game.removeScreensOfType(WorldScreen::class)`. */
        std::function<void(UncivGame& game)> removeWorldScreens;

        /** Mirrors `GUI.getWorldScreen().popups.filterIsInstance<WorldScreenMenuPopup>().forEach(Popup::close)`. */
        std::function<void(worldscreen::WorldScreen& worldScreen)> closeWorldScreenMenuPopups;
    };

    MainMenuScreen();
    ~MainMenuScreen() override;

    /** Registers `MainMenuScreen` and `BaseScreen` factories on `UncivGame::RuntimeHooks`. */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    models::ruleset::Ruleset getCivilopediaRuleset() override;
    void openCivilopedia(const std::string& link = "") override;
    std::shared_ptr<basescreen::BaseScreen> recreate() override;
    void resume() override;
    components::input::DispatcherVetoer getShortcutDispatcherVetoer() override;

private:
    /**
     * Create one Main Menu Button including onClick/key binding.
     * @param text     The text to display on the button
     * @param icon     The path of the icon to display on the button
     * @param binding  Keyboard binding
     * @param function Action to invoke when the button is activated
     */
    std::shared_ptr<gdx::Table> getMenuButton(
        const std::string& text,
        const std::string& icon,
        components::input::KeyboardBinding binding,
        std::function<void()> function);

    void startBackgroundMapGeneration();
    void stopBackgroundMapGeneration();
    void resumeGame();
    void quickstartNewGame();

    void showToast(const std::string& message);
    void showAboutPopup();
    bool hasOpenPopups() const;
    void closeAllPopups();
    void autoLoadGame();
    std::pair<std::string, bool> resolveLoadExceptionMessage(std::exception_ptr ex) const;

    std::shared_ptr<gdx::Stack> backgroundStack_;
    bool singleColumn_ = false;

    models::ruleset::Ruleset backgroundMapRuleset_;
    std::optional<models::ruleset::Ruleset> easterEggRuleset_;

    mutable std::mutex jobMutex_;
    std::optional<utils::Job> backgroundMapGenerationJob_;
    bool backgroundMapExists_ = false;
    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

} // namespace unciv::ui::screens::mainmenuscreen
