#include "unciv/ui/screens/multiplayerscreens/ViewFriendsListScreen.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/screens/multiplayerscreens/AddFriendScreen.hpp"
#include "unciv/ui/screens/multiplayerscreens/EditFriendScreen.hpp"
#include "unciv/ui/screens/multiplayerscreens/MultiplayerHelpers.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::screens::multiplayerscreens {

namespace {

std::mutex& viewFriendsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ViewFriendsListScreen::RuntimeHooks& viewFriendsHooksSlot() {
    static ViewFriendsListScreen::RuntimeHooks hooks;
    return hooks;
}

} // namespace

ViewFriendsListScreen::ViewFriendsListScreen()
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
      rightSideTable_(std::make_shared<gdx::Table>()),
      leftSideTable_(std::make_shared<gdx::Table>()),
      friendsTable_(std::make_shared<gdx::Table>()),
      addFriendButton_(components::extensions::toTextButton("Add friend")),
      editFriendButton_(components::extensions::toTextButton("Edit friend")) {
    // Build PickerPane layout mirroring PickerScreen / PickerPane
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

    setDefaultCloseAction();
    rightSideButton_->remove();

    // Help Button Setup
    auto tab = std::make_shared<gdx::Table>();
    auto helpButton = components::extensions::toTextButton("Help");
    components::input::onClick(*helpButton, [this]() {
        auto helpPopup = std::make_shared<MultiplayerHelpers::ModalPopup>(*stage_);
        helpPopup
            ->addGoodSizedLabel(
                "To add a friend, ask him to send you his player ID.\n"
                "Click the 'Add friend' button.\n"
                "Insert his player ID and a name for him.\n"
                "Then click the 'Add friend' button again.\n\n"
                "After that you will see him in your friends list.\n\n"
                "A new button will appear when creating a new\n"
                "multiplayer game, which allows you to select your friend.")
            .row();
        helpPopup->addCloseButton();
        helpPopup->open();
    });
    helpButton->pack();
    tab->add(helpButton);
    tab->pack();
    tab->setX(stage_->getWidth() - helpButton->getWidth());
    tab->setY(stage_->getHeight() - helpButton->getHeight());
    stage_->addActor(std::move(tab));

    auto mainTable = std::make_shared<gdx::Table>();
    auto leftScroll = std::make_shared<components::widgets::AutoScrollPane>(leftSideTable_);
    leftScroll->setScrollingDisabled(true, false);
    mainTable->add(std::move(leftScroll)).height(stage_->getHeight() * 2.0f / 3.0f);
    mainTable->add(rightSideTable_);
    topTable_->add(std::move(mainTable)).row();
    scrollPane_->setScrollingDisabled(false, true);

    rightSideTable_->defaults().fillX();
    rightSideTable_->defaults().pad(20.0f);

    components::input::onClick(*addFriendButton_, [this]() { pushAddFriendScreen(); });
    rightSideTable_->add(addFriendButton_).padBottom(10.0f).row();

    components::input::onClick(*editFriendButton_, [this]() {
        if (selectedFriend_.has_value()) {
            pushEditFriendScreen(*selectedFriend_);
        }
        components::extensions::disable(*editFriendButton_);
    });
    rightSideTable_->add(editFriendButton_).padBottom(30.0f).row();
    components::extensions::disable(*editFriendButton_);

    refreshFriendsList();
}

ViewFriendsListScreen::~ViewFriendsListScreen() {
    if (!disposed_) {
        dispose();
    }
}

void ViewFriendsListScreen::setDefaultCloseAction() {
    components::input::onActivation(*closeButton_, []() {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.popScreen) {
            hooks.popScreen();
            return;
        }
        if (UncivGame::isCurrentInitialized()) {
            UncivGame::current().popScreen();
        }
    });
    components::input::keyShortcuts(*closeButton_).add(components::input::KeyCharAndCode::BACK);
}

void ViewFriendsListScreen::pushAddFriendScreen() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.pushAddFriendScreen) {
        hooks.pushAddFriendScreen();
        return;
    }
    if (UncivGame::isCurrentInitialized()) {
        const auto gameHooks = UncivGame::getRuntimeHooks();
        if (gameHooks.gdxScreenToBaseScreen) {
            UncivGame::current().pushScreen([gdxToBase = gameHooks.gdxScreenToBaseScreen]() {
                return gdxToBase(std::make_shared<AddFriendScreen>());
            });
        } else {
            static_cast<gdx::Game&>(UncivGame::current())
                .setScreen(std::make_shared<AddFriendScreen>());
        }
    }
}

void ViewFriendsListScreen::pushEditFriendScreen(
    const logic::multiplayer::FriendList::Friend& friendEntry) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.pushEditFriendScreen) {
        hooks.pushEditFriendScreen(friendEntry);
        return;
    }
    if (UncivGame::isCurrentInitialized()) {
        const auto gameHooks = UncivGame::getRuntimeHooks();
        if (gameHooks.gdxScreenToBaseScreen) {
            UncivGame::current().pushScreen(
                [gdxToBase = gameHooks.gdxScreenToBaseScreen, friendEntry]() {
                    return gdxToBase(std::make_shared<EditFriendScreen>(friendEntry));
                });
        } else {
            static_cast<gdx::Game&>(UncivGame::current())
                .setScreen(std::make_shared<EditFriendScreen>(friendEntry));
        }
    }
}

void ViewFriendsListScreen::refreshFriendsList() {
    listOfFriendsButtons_.clear();
    friendsTable_->clearChildren();

    if (UncivGame::isCurrentInitialized()) {
        logic::multiplayer::FriendList friendListManager;
        const auto& friendsList = friendListManager.getFriendsList();
        listOfFriendsButtons_.reserve(friendsList.size());

        for (std::size_t index = 0; index < friendsList.size(); ++index) {
            const logic::multiplayer::FriendList::Friend friendEntry = friendsList[index];
            auto button = components::extensions::toTextButton(friendEntry.name);
            components::input::onClick(*button, [this, friendEntry]() {
                selectedFriend_ = friendEntry;
                components::extensions::enable(*editFriendButton_);
            });
            friendsTable_->add(button).padBottom(10.0f).row();
            listOfFriendsButtons_.push_back(std::move(button));
        }
    }

    leftSideTable_->clearChildren();
    leftSideTable_->add(friendsTable_);
}

void ViewFriendsListScreen::show() {
    if (stage_) {
        inputProcessor_ = screenreader::ScreenReaderController::inputFor(*stage_);
        gdx::Gdx::input().setInputProcessor(inputProcessor_.get());
    }
}

void ViewFriendsListScreen::render(float delta) {
    if (!stage_) return;
    stage_->act(delta);
    screenreader::ScreenReaderController::onRender(*stage_);
    stage_->draw();
}

void ViewFriendsListScreen::resize(int width, int height) {
    if (stage_ && stage_->getViewport()) {
        stage_->getViewport()->update(width, height, true);
    }
}

void ViewFriendsListScreen::dispose() {
    if (disposed_) return;
    disposed_ = true;
    if (stage_) {
        stage_->dispose();
    }
}

void ViewFriendsListScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(viewFriendsHooksMutex());
    viewFriendsHooksSlot() = std::move(hooks);
}

ViewFriendsListScreen::RuntimeHooks ViewFriendsListScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(viewFriendsHooksMutex());
    return viewFriendsHooksSlot();
}

void ViewFriendsListScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(viewFriendsHooksMutex());
    viewFriendsHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::multiplayerscreens
