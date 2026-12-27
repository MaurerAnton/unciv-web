#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/multiplayer/FriendList.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace unciv::ui::screens::multiplayerscreens {

/**
 * Screen listing the user's multiplayer friends with controls to add or edit friends
 * and view help instructions.
 *
 * Mirrors `com.unciv.ui.screens.multiplayerscreens.ViewFriendsListScreen : PickerScreen()` 1:1.
 */
class ViewFriendsListScreen : public gdx::Screen {
public:
    /**
     * Runtime hooks decoupling screen navigation from not-yet-translated `BaseScreen`/`PickerScreen`.
     */
    struct RuntimeHooks {
        /** Invoked when pushing `AddFriendScreen`. */
        std::function<void()> pushAddFriendScreen;
        /** Invoked when pushing `EditFriendScreen(selectedFriend)`. */
        std::function<void(const logic::multiplayer::FriendList::Friend& selectedFriend)>
            pushEditFriendScreen;
        /** Invoked when popping this screen (`closeButton` / Back). */
        std::function<void()> popScreen;
    };

    ViewFriendsListScreen();
    ~ViewFriendsListScreen() override;

    void refreshFriendsList();

    // PickerScreen / BaseScreen surface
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
    const std::shared_ptr<gdx::TextButton>& getAddFriendButton() const noexcept {
        return addFriendButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getEditFriendButton() const noexcept {
        return editFriendButton_;
    }
    const std::vector<std::shared_ptr<gdx::TextButton>>& getFriendButtons() const noexcept {
        return listOfFriendsButtons_;
    }
    const std::optional<logic::multiplayer::FriendList::Friend>& getSelectedFriend() const noexcept {
        return selectedFriend_;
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
    void setDefaultCloseAction();
    void pushAddFriendScreen();
    void pushEditFriendScreen(const logic::multiplayer::FriendList::Friend& friendEntry);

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

    // ViewFriendsListScreen widgets & state
    std::shared_ptr<gdx::Table> rightSideTable_;
    std::shared_ptr<gdx::Table> leftSideTable_;
    std::shared_ptr<gdx::Table> friendsTable_;
    std::shared_ptr<gdx::TextButton> addFriendButton_;
    std::shared_ptr<gdx::TextButton> editFriendButton_;

    std::vector<std::shared_ptr<gdx::TextButton>> listOfFriendsButtons_;
    std::optional<logic::multiplayer::FriendList::Friend> selectedFriend_;
};

} // namespace unciv::ui::screens::multiplayerscreens
