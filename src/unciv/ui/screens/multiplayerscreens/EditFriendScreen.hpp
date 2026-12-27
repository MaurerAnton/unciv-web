#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/multiplayer/FriendList.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::multiplayerscreens {

/**
 * Picker screen for editing or deleting an existing friend in `FriendList`.
 *
 * Mirrors `com.unciv.ui.screens.multiplayerscreens.EditFriendScreen : PickerScreen()` 1:1.
 */
class EditFriendScreen : public gdx::Screen {
public:
    /**
     * Runtime hooks decoupling screen pop/refresh from not-yet-translated `BaseScreen`.
     */
    struct RuntimeHooks {
        /** Pops the screen and returns the newly revealed `gdx::Screen`, if any. */
        std::function<std::shared_ptr<gdx::Screen>()> popScreen;
    };

    explicit EditFriendScreen(logic::multiplayer::FriendList::Friend selectedFriend);
    ~EditFriendScreen() override;

    // PickerScreen / widget accessors
    gdx::Stage& getStage() noexcept { return *stage_; }
    const gdx::Stage& getStage() const noexcept { return *stage_; }
    std::shared_ptr<gdx::Stage> getStagePtr() const noexcept { return stage_; }

    const std::shared_ptr<gdx::Table>& getTopTable() const noexcept { return topTable_; }
    const std::shared_ptr<gdx::Table>& getBottomTable() const noexcept { return bottomTable_; }
    const std::shared_ptr<gdx::TextButton>& getCloseButton() const noexcept { return closeButton_; }
    const std::shared_ptr<gdx::TextButton>& getRightSideButton() const noexcept {
        return rightSideButton_;
    }
    const std::shared_ptr<components::widgets::UncivTextField>& getFriendNameTextField()
        const noexcept {
        return friendNameTextField_;
    }
    const std::shared_ptr<components::widgets::UncivTextField>& getPlayerIDTextField()
        const noexcept {
        return playerIDTextField_;
    }
    const std::shared_ptr<gdx::TextButton>& getPastePlayerIDButton() const noexcept {
        return pastePlayerIDButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getDeleteFriendButton() const noexcept {
        return deleteFriendButton_;
    }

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

    // EditFriendScreen widgets & state
    logic::multiplayer::FriendList::Friend selectedFriend_;
    std::shared_ptr<components::widgets::UncivTextField> friendNameTextField_;
    std::shared_ptr<gdx::TextButton> pastePlayerIDButton_;
    std::shared_ptr<components::widgets::UncivTextField> playerIDTextField_;
    std::shared_ptr<gdx::TextButton> deleteFriendButton_;
};

/**
 * Pops the current screen and refreshes `ViewFriendsListScreen` if that becomes active.
 * Mirrors top-level `fun goBack()` in `EditFriendScreen.kt` 1:1.
 */
void goBack();

} // namespace unciv::ui::screens::multiplayerscreens
