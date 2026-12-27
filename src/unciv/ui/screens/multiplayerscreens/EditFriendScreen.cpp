#include "unciv/ui/screens/multiplayerscreens/EditFriendScreen.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/IdChecker.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/screens/multiplayerscreens/MultiplayerHelpers.hpp"
#include "unciv/ui/screens/multiplayerscreens/ViewFriendsListScreen.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::screens::multiplayerscreens {

namespace {

std::mutex& editFriendHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

EditFriendScreen::RuntimeHooks& editFriendHooksSlot() {
    static EditFriendScreen::RuntimeHooks hooks;
    return hooks;
}

} // namespace

void goBack() {
    std::shared_ptr<gdx::Screen> newScreen;
    const EditFriendScreen::RuntimeHooks hooks = EditFriendScreen::getRuntimeHooks();
    if (hooks.popScreen) {
        newScreen = hooks.popScreen();
    } else if (UncivGame::isCurrentInitialized()) {
        const auto poppedBase = UncivGame::current().popScreen();
        if (poppedBase) {
            const auto gameHooks = UncivGame::getRuntimeHooks();
            if (gameHooks.baseScreenToGdxScreen) {
                newScreen = gameHooks.baseScreenToGdxScreen(poppedBase);
            }
        }
    }

    if (auto* friendsScreen = dynamic_cast<ViewFriendsListScreen*>(newScreen.get())) {
        friendsScreen->refreshFriendsList();
    }
}

EditFriendScreen::EditFriendScreen(logic::multiplayer::FriendList::Friend selectedFriend)
    : stage_(MultiplayerHelpers::createScreenStage()),
      skin_(std::make_shared<gdx::Skin>()),
      pickerPane_(std::make_shared<gdx::Table>()),
      topTable_(std::make_shared<gdx::Table>()),
      scrollPane_(std::make_shared<components::widgets::AutoScrollPane>(topTable_)),
      bottomTable_(std::make_shared<gdx::Table>()),
      closeButton_(components::extensions::toTextButton(Constants::close)),
      descriptionLabel_(std::make_shared<gdx::Label>("")),
      rightSideGroup_(std::make_shared<gdx::Table>()),
      rightSideButton_(components::extensions::toTextButton("")),
      selectedFriend_(std::move(selectedFriend)),
      friendNameTextField_(std::make_shared<components::widgets::UncivTextField>(
          "Please input a name for your friend!", selectedFriend_.name)),
      pastePlayerIDButton_(components::extensions::toTextButton("Player ID from clipboard")),
      playerIDTextField_(std::make_shared<components::widgets::UncivTextField>(
          "Please input a player ID for your friend!", selectedFriend_.playerID)),
      deleteFriendButton_(components::extensions::toTextButton("Delete")) {
    // Build PickerPane layout
    descriptionLabel_->setWrap(true);
    auto descriptionWithPad = std::make_shared<gdx::Table>();
    descriptionWithPad->add(descriptionLabel_).pad(10.0f).grow();
    descriptionScroll_ = std::make_shared<components::widgets::AutoScrollPane>(descriptionWithPad);

    components::extensions::disable(*rightSideButton_);
    rightSideGroup_->add(rightSideButton_).row();

    bottomTable_->add(closeButton_).pad(10.0f);
    bottomTable_->add(descriptionScroll_).grow();
    bottomTable_->add(rightSideGroup_).pad(10.0f).right();

    pickerPane_->setFillParent(true);
    pickerPane_->add(scrollPane_).grow().row();
    pickerPane_->add(bottomTable_).growX();
    stage_->addActor(pickerPane_);
    pickerPane_->validate();

    components::input::installShortcutDispatcher(*stage_, &globalShortcuts_);

    topTable_->add(components::extensions::toLabel("Friend name")).row();
    topTable_->add(friendNameTextField_)
        .pad(10.0f)
        .padBottom(30.0f)
        .width(stage_->getWidth() / 2.0f)
        .row();

    components::input::onClick(*pastePlayerIDButton_, [this]() {
        playerIDTextField_->setText(gdx::Gdx::app().getClipboard().getContents());
    });

    topTable_->add(components::extensions::toLabel("Player ID")).row();
    auto gameIDTable = std::make_shared<gdx::Table>();
    pastePlayerIDButton_->pack();
    gameIDTable->add(playerIDTextField_)
        .pad(10.0f)
        .width(2.0f * stage_->getWidth() / 3.0f - pastePlayerIDButton_->getWidth());
    gameIDTable->add(pastePlayerIDButton_);
    topTable_->add(std::move(gameIDTable)).padBottom(30.0f).row();

    deleteFriendButton_->setColor(gdx::Color::RED);
    components::input::onClick(*deleteFriendButton_, [this]() {
        MultiplayerHelpers::showConfirmPopup(
            stage_.get(),
            "Are you sure you want to delete this friend?",
            "Delete",
            false,
            [this]() {
                logic::multiplayer::FriendList friendlist;
                friendlist.deleteFriend(selectedFriend_);
                goBack();
            });
    });
    topTable_->add(deleteFriendButton_);

    // CloseButton Setup
    closeButton_->setText(models::translations::tr("Back"));
    components::input::onClick(*closeButton_, []() { goBack(); });

    // RightSideButton Setup
    rightSideButton_->setText(models::translations::tr("Save"));
    components::extensions::enable(*rightSideButton_);
    components::input::onClick(*rightSideButton_, [this]() {
        // If no edits have been made, go back to friends list
        if (selectedFriend_.name == friendNameTextField_->getText() &&
            selectedFriend_.playerID == playerIDTextField_->getText()) {
            goBack();
            return;
        }

        logic::multiplayer::FriendList friendlist;
        if (friendlist.isFriendNameInFriendList(friendNameTextField_->getText()) ==
                logic::multiplayer::FriendList::ErrorType::ALREADYINLIST &&
            friendlist.isFriendIDInFriendList(playerIDTextField_->getText()) ==
                logic::multiplayer::FriendList::ErrorType::ALREADYINLIST) {
            MultiplayerHelpers::showToast(stage_.get(), "Player name already used!");
            return;
        }
        if (friendlist.isFriendIDInFriendList(playerIDTextField_->getText()) ==
                logic::multiplayer::FriendList::ErrorType::ALREADYINLIST &&
            friendlist.isFriendNameInFriendList(friendNameTextField_->getText()) ==
                logic::multiplayer::FriendList::ErrorType::ALREADYINLIST) {
            MultiplayerHelpers::showToast(stage_.get(), "Player ID already used!");
            return;
        }

        const auto friendOpt =
            logic::IdChecker::checkAndReturnPlayerUuid(playerIDTextField_->getText());
        if (!friendOpt.has_value() || !utils::isUUID(friendOpt->playerID)) {
            MultiplayerHelpers::showToast(stage_.get(), "Player ID is incorrect");
            return;
        }
        if (friendNameTextField_->getText().empty() && !friendOpt->name.empty()) {
            friendNameTextField_->setText(friendOpt->name);
        }

        friendlist.edit(
            selectedFriend_, friendNameTextField_->getText(), playerIDTextField_->getText());
        goBack();
    });
}

EditFriendScreen::~EditFriendScreen() {
    if (!disposed_) {
        dispose();
    }
}

void EditFriendScreen::show() {
    if (stage_) {
        inputProcessor_ = screenreader::ScreenReaderController::inputFor(*stage_);
        gdx::Gdx::input().setInputProcessor(inputProcessor_.get());
    }
}

void EditFriendScreen::render(float delta) {
    if (!stage_) return;
    stage_->act(delta);
    screenreader::ScreenReaderController::onRender(*stage_);
    stage_->draw();
}

void EditFriendScreen::resize(int width, int height) {
    if (stage_ && stage_->getViewport()) {
        stage_->getViewport()->update(width, height, true);
    }
}

void EditFriendScreen::dispose() {
    if (disposed_) return;
    disposed_ = true;
    if (stage_) {
        stage_->dispose();
    }
}

void EditFriendScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(editFriendHooksMutex());
    editFriendHooksSlot() = std::move(hooks);
}

EditFriendScreen::RuntimeHooks EditFriendScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(editFriendHooksMutex());
    return editFriendHooksSlot();
}

void EditFriendScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(editFriendHooksMutex());
    editFriendHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::multiplayerscreens
