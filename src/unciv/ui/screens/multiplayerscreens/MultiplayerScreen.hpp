#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/multiplayer/MultiplayerGamePreview.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/multiplayerscreens/GameList.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens::multiplayerscreens {

/**
 * Main online multiplayer lobby screen displaying tracked multiplayer games,
 * per-game actions (copy game ID, rename, skip turn, resign, force resign, delete),
 * general actions (copy user ID, add game, friends list, refresh), help popup,
 * and join-game with automatic missing-mod download.
 *
 * Mirrors `com.unciv.ui.screens.multiplayerscreens.MultiplayerScreen : PickerScreen()` 1:1.
 */
class MultiplayerScreen : public gdx::Screen {
public:
    /**
     * Runtime hooks decoupling screen navigation from not-yet-translated `BaseScreen`/`PickerScreen`.
     */
    struct RuntimeHooks {
        /** Invoked when pushing `AddMultiplayerGameScreen(multiplayerScreen)`. */
        std::function<void(MultiplayerScreen& multiplayerScreen)> pushAddMultiplayerGameScreen;
        /** Invoked when pushing `ViewFriendsListScreen()`. */
        std::function<void()> pushViewFriendsListScreen;
        /** Invoked when popping this screen (`closeButton` / Back). */
        std::function<void()> popScreen;
    };

    /** Mirrors `LoadGameScreen.downloadMissingMods`. */
    static constexpr const char* kDownloadMissingModsJobName = "Download missing mods";

    std::shared_ptr<GameList> gameList;

    MultiplayerScreen();
    ~MultiplayerScreen() override;

    // PickerScreen / BaseScreen accessors
    gdx::Stage& getStage() noexcept { return *stage_; }
    const gdx::Stage& getStage() const noexcept { return *stage_; }
    std::shared_ptr<gdx::Stage> getStagePtr() const noexcept { return stage_; }

    const std::shared_ptr<gdx::Table>& getTopTable() const noexcept { return topTable_; }
    const std::shared_ptr<gdx::Table>& getBottomTable() const noexcept { return bottomTable_; }
    const std::shared_ptr<components::widgets::AutoScrollPane>& getScrollPane() const noexcept {
        return scrollPane_;
    }
    const std::shared_ptr<gdx::TextButton>& getCloseButton() const noexcept { return closeButton_; }
    const std::shared_ptr<gdx::TextButton>& getRightSideButton() const noexcept {
        return rightSideButton_;
    }
    const std::shared_ptr<gdx::Label>& getDescriptionLabel() const noexcept {
        return descriptionLabel_;
    }

    const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& getSelectedGame()
        const noexcept {
        return selectedGame_;
    }

    // Button accessors for programmatic interaction & testing
    const std::shared_ptr<gdx::TextButton>& getCopyGameIdButton() const noexcept {
        return copyGameIdButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getResignButton() const noexcept {
        return resignButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getForceResignButton() const noexcept {
        return forceResignButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getSkipTurnButton() const noexcept {
        return skipTurnButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getDeleteButton() const noexcept {
        return deleteButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getRenameButton() const noexcept {
        return renameButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getAddGameButton() const noexcept {
        return addGameButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getCopyUserIdButton() const noexcept {
        return copyUserIdButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getFriendsListButton() const noexcept {
        return friendsListButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getRefreshButton() const noexcept {
        return refreshButton_;
    }

    void selectGame(const std::string& name);
    void unselectGame();

    // gdx::Screen overrides
    void show() override;
    void render(float delta) override;
    void resize(int width, int height) override;
    void pause() override {}
    void resume() override {}
    void hide() override {}
    void dispose() override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void setDefaultCloseAction();
    void onGameDeleted(const std::string& gameName);
    void setupRightSideButton();

    std::shared_ptr<gdx::Table> getGeneralActionsTable();
    std::shared_ptr<gdx::Table> getGameSpecificActionsTable();

    std::shared_ptr<gdx::TextButton> createRefreshButton();
    std::shared_ptr<gdx::TextButton> createAddGameButton();
    std::shared_ptr<gdx::TextButton> createResignButton();
    std::string getOurCivNameOrPlayerId() const;
    std::shared_ptr<gdx::TextButton> createForceResignButton();
    std::shared_ptr<gdx::TextButton> createSkipTurnButton();

    /**
     * Permanently turns the current playerCiv into an AI civ and uploads the game afterwards.
     *
     * @param responsibleCivNameOrPlayerId Who caused the player to resign (civ name or player id).
     */
    void resignPlayer(
        const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& multiplayerGamePreview,
        const std::string& playerCiv,
        const std::string& responsibleCivNameOrPlayerId);

    /**
     * Temporarily turns the current playerCiv into an AI civ and uploads the game afterwards.
     *
     * @param responsibleCivNameOrPlayerId Who skipped the player's turn (civ name or player id).
     */
    void skipCurrentPlayerTurn(
        const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& multiplayerGamePreview,
        const std::string& playerToSkip,
        const std::string& responsibleCivNameOrPlayerId);

    std::shared_ptr<gdx::TextButton> createDeleteButton();
    std::shared_ptr<gdx::TextButton> createRenameButton();
    std::shared_ptr<gdx::TextButton> createCopyGameIdButton();
    std::shared_ptr<gdx::TextButton> createFriendsListButton();
    std::shared_ptr<gdx::TextButton> createCopyUserIdButton();
    std::shared_ptr<gdx::Table> createMainContent();
    void setupHelpButton();

    std::shared_ptr<gdx::Stage> stage_;
    std::shared_ptr<gdx::Skin> skin_;
    models::skins::SkinStrings skinStrings_;
    components::input::KeyShortcutDispatcher globalShortcuts_;
    std::shared_ptr<gdx::InputProcessor> inputProcessor_;
    bool disposed_ = false;

    // PickerPane widgets
    std::shared_ptr<gdx::Table> pickerPane_;
    std::shared_ptr<gdx::Table> topTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane_;
    std::shared_ptr<gdx::Table> bottomTable_;
    std::shared_ptr<gdx::TextButton> closeButton_;
    std::shared_ptr<gdx::Label> descriptionLabel_;
    std::shared_ptr<components::widgets::AutoScrollPane> descriptionScroll_;
    std::shared_ptr<gdx::Table> rightSideGroup_;
    std::shared_ptr<gdx::TextButton> rightSideButton_;

    // MultiplayerScreen state & buttons
    std::shared_ptr<logic::multiplayer::MultiplayerGamePreview> selectedGame_;

    std::shared_ptr<gdx::TextButton> copyGameIdButton_;
    std::shared_ptr<gdx::TextButton> resignButton_;
    std::shared_ptr<gdx::TextButton> forceResignButton_;
    std::shared_ptr<gdx::TextButton> skipTurnButton_;
    std::shared_ptr<gdx::TextButton> deleteButton_;
    std::shared_ptr<gdx::TextButton> renameButton_;

    std::vector<std::shared_ptr<gdx::TextButton>> gameSpecificButtons_;

    std::shared_ptr<gdx::TextButton> addGameButton_;
    std::shared_ptr<gdx::TextButton> copyUserIdButton_;
    std::shared_ptr<gdx::TextButton> friendsListButton_;
    std::shared_ptr<gdx::TextButton> refreshButton_;
};

} // namespace unciv::ui::screens::multiplayerscreens
