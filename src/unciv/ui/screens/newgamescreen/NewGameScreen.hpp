#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/newgamescreen/PlayerPickerTable.hpp"
#include "unciv/ui/screens/newgamescreen/ScenarioSelectTable.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::newgamescreen {

class GameOptionsTable;
class MapOptionsTable;
class ModCheckboxTable;
class AcceptModErrorsPopup;

/**
 * Screen for configuring game options, map options, mods, scenarios, and participating
 * civilizations, then starting a new single-player or online multiplayer game.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.NewGameScreen : IPreviousScreen, PickerScreen(), RecreateOnResize` 1:1,
 * inheriting `gdx::Screen` directly until `BaseScreen` / `PickerScreen` are linked and integrating
 * with sibling UI tables (`GameOptionsTable`, `MapOptionsTable`, `AcceptModErrorsPopup`) via `RuntimeHooks`.
 */
class NewGameScreen : public gdx::Screen,
                      public std::enable_shared_from_this<NewGameScreen> {
public:
    /**
     * Adapter handle exposing the operations `NewGameScreen` invokes on `GameOptionsTable`
     * and its `ModCheckboxTable`.
     */
    struct GameOptionsTableHandle {
        std::shared_ptr<gdx::Table> actor;
        std::shared_ptr<gdx::Table> modCheckboxesActor;
        std::function<std::optional<std::string>()> takeSavedModcheckResult;
        std::function<void(const models::ruleset::Ruleset&)> updateRuleset;
        std::function<void(models::metadata::GameParameters&)> changeGameParameters;
        std::function<void()> update;
        std::function<void(bool)> setLocked;
    };

    /**
     * Adapter handle exposing the operations `NewGameScreen` invokes on `MapOptionsTable`
     * and its `MapParametersTable` / `ScenarioSelectTable`.
     */
    struct MapOptionsTableHandle {
        std::shared_ptr<gdx::Table> actor;
        std::function<std::string()> getSelectedMapType;
        std::function<void(int radius, int width, int height)> syncGeneratedMapSizeFields;
        std::function<std::optional<ScenarioSelectTable::ScenarioData>()> getSelectedScenario;
        std::function<void()> cancelBackgroundJobs;
        std::function<void()> refreshExampleMap;
    };

    /**
     * Handle for an open progress/error popup supporting `reuseWith`, adding labels/buttons,
     * and closing.
     */
    struct PopupHandle {
        std::function<void(const std::string& text, bool withCloseButton)> reuseWith;
        std::function<void(const std::string& text)> addGoodSizedLabelRow;
        std::function<void(const std::string& text, std::function<void()> action)> addButton;
        std::function<void()> addCloseButton;
        std::function<void()> close;
    };

    /**
     * Runtime callbacks decoupling `NewGameScreen` from sibling/higher-layer UI modules
     * (`GameOptionsTable`, `MapOptionsTable`, `AcceptModErrorsPopup`, `Popup`, `ConfirmPopup`,
     * `ToastPopup`, `BaseScreen`, `WorldScreen`).
     */
    struct RuntimeHooks {
        /** Mirrors `GameOptionsTable(newGameScreen, isPortrait, updatePlayerPickerTable, updatePlayerPickerRandomLabel)`. */
        std::function<GameOptionsTableHandle(
            NewGameScreen& screen,
            bool isPortrait,
            std::function<void(const std::string&)> updatePlayerPickerTable,
            std::function<void()> updatePlayerPickerRandomLabel)>
            createGameOptionsTable;

        /** Mirrors `MapOptionsTable(newGameScreen)`. */
        std::function<MapOptionsTableHandle(NewGameScreen& screen)> createMapOptionsTable;

        /** Mirrors `AcceptModErrorsPopup(screen, modCheckResult, action)`. */
        std::function<void(NewGameScreen& screen,
                           const std::string& modCheckResult,
                           std::function<void()> action)>
            showAcceptModErrorsPopup;

        /** Mirrors `ConfirmPopup(screen, question, confirmText, action = action).open(force)`. */
        std::function<void(NewGameScreen& screen,
                           const std::string& question,
                           const std::string& confirmText,
                           std::function<void()> action,
                           bool force)>
            showConfirmPopup;

        /** Mirrors `ToastPopup(message, screen, timeMs)`. */
        std::function<void(const std::string& message,
                           NewGameScreen& screen,
                           std::int64_t timeMs)>
            showToast;

        /** Mirrors `ToastPopup(message, worldScreen, timeMs)`. */
        std::function<void(const std::string& message,
                           const std::shared_ptr<worldscreen::WorldScreen>& worldScreen,
                           std::int64_t timeMs)>
            showWorldScreenToast;

        /** Mirrors `Popup(screen)` creation for working/error popups. */
        std::function<PopupHandle(NewGameScreen& screen, const std::string& initialLabel)>
            openWorkingPopup;

        /** Mirrors `worldScreen.autoSave()`. */
        std::function<void(worldscreen::WorldScreen& worldScreen)> worldScreenAutoSave;

        /** Mirrors `BaseScreen.setSkin()`. */
        std::function<void()> setBaseScreenSkin;

        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Mirrors `BaseScreen.skin`. */
        std::function<std::shared_ptr<gdx::Skin>()> getSkin;

        /** Mirrors opening an HTTP connection to verify multiplayer server reachability. */
        std::function<bool(const std::string& url, int timeoutMs)> checkServerConnection;

        /** Converts a newly constructed `NewGameScreen` into a `BaseScreen` for `UncivGame::replaceCurrentScreen`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(std::shared_ptr<NewGameScreen>)>
            asBaseScreen;
    };

    // Public fields mirroring NewGameScreen.kt and BaseScreen/PickerScreen members
    UncivGame* game = nullptr;
    models::metadata::GameSetupInfo gameSetupInfo;
    models::ruleset::Ruleset ruleset;
    std::shared_ptr<PlayerPickerTable> playerPickerTable;

    components::input::KeyShortcutDispatcher globalShortcuts;

    std::shared_ptr<gdx::Table> pickerPane;
    std::shared_ptr<gdx::Table> topTable;
    std::shared_ptr<gdx::Table> bottomTable;
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane;
    std::shared_ptr<gdx::TextButton> closeButton;
    std::shared_ptr<gdx::Label> descriptionLabel;
    std::shared_ptr<gdx::Group> rightSideGroup;
    std::shared_ptr<gdx::TextButton> rightSideButton;
    std::shared_ptr<gdx::TextButton> startGameButton;
    std::shared_ptr<gdx::TextButton> resetToDefaultsButton;

    explicit NewGameScreen(
        std::optional<models::metadata::GameSetupInfo> defaultGameSetupInfo = std::nullopt);
    ~NewGameScreen() override;

    NewGameScreen(const NewGameScreen&) = delete;
    NewGameScreen& operator=(const NewGameScreen&) = delete;
    NewGameScreen(NewGameScreen&&) = delete;
    NewGameScreen& operator=(NewGameScreen&&) = delete;

    gdx::Stage& getStage() noexcept { return *stage_; }
    const gdx::Stage& getStage() const noexcept { return *stage_; }
    std::shared_ptr<gdx::Stage> getStagePtr() const noexcept { return stage_; }

    /** Returns `true` if stage is narrower than 4:3 (mirrors `BaseScreen::isNarrowerThan4to3`). */
    bool isNarrowerThan4to3() const;

    /** Enables or disables `rightSideButton` (mirrors `PickerScreen::setRightSideButtonEnabled`). */
    void setRightSideButtonEnabled(bool enabled);

    /** Builds a `PlayerPickerTable::PreviousScreenContext` bound to this `NewGameScreen`. */
    PlayerPickerTable::PreviousScreenContext asPreviousScreenContext();

    /**
     * Validates game setup parameters, multiplayer connectivity, player IDs, victory conditions,
     * and custom/generated map compatibility.
     * Should be run off the main GL thread.
     *
     * @return `std::nullopt` if valid, otherwise an error message to show the user.
     */
    std::optional<std::string> getErrorMessage();

    /** Subtables may need an upper limit to their width - they can ask this function. */
    float getColumnWidth() const;

    void refreshExampleMap();

    /**
     * Updates local [ruleset] from [gameSetupInfo], guarding against exceptions.
     *
     * @return `true` on success; `false` means `gameSetupInfo` was reset to defaults and
     *         the Ruleset was reverted to G&K.
     */
    bool tryUpdateRuleset(bool updateUI);

    void lockTables();
    void unlockTables();
    void updateTables();

    /** Recreates this screen preserving `gameSetupInfo` (mirrors `RecreateOnResize::recreate`). */
    std::shared_ptr<NewGameScreen> recreateNewGameScreen() const;
    std::shared_ptr<basescreen::BaseScreen> recreate() const;

    /** Displays a transient toast notification on this screen. */
    void showToast(const std::string& message, std::int64_t timeMs = 2000);

    /** Triggers the "Start game!" flow programmatically (for button click and tests). */
    void startGameAvoidANRs();

    // gdx::Screen lifecycle overrides
    void show() override;
    void render(float delta) override;
    void resize(int width, int height) override;
    void pause() override;
    void resume() override;
    void hide() override;
    void dispose() override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void initStageAndPickerPane();
    void initLandscape();
    void initPortrait();
    void startGame();
    void startNewGame(const utils::CoroutineScope& scope);
    void resetIfInitialModsAreBroken();
    bool checkConnectionToMultiplayerServer() const;

    void openErrorPopup(const std::string& errorMessage);
    void openAcceptModErrorsPopup(const std::string& modCheckResult,
                                  std::function<void()> onAccept);
    void openResetConfirmPopup();
    PopupHandle openWorkingPopup(const std::string& initialLabel);

    GameOptionsTableHandle buildDefaultGameOptionsTable();
    MapOptionsTableHandle buildDefaultMapOptionsTable();

    static const models::skins::SkinStrings& resolveSkinStrings();
    static void invokeSetSkin();

    std::shared_ptr<gdx::Stage> stage_;
    std::shared_ptr<gdx::Skin> skin_;
    GameOptionsTableHandle newGameOptionsTable_;
    MapOptionsTableHandle mapOptionsTable_;
    std::shared_ptr<ScenarioSelectTable> fallbackScenarioTable_;
    bool mapOptionsTableInitialized_ = false;
    bool disposed_ = false;
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

} // namespace unciv::ui::screens::newgamescreen
