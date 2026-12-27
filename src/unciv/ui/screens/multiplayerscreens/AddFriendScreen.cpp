#include "unciv/ui/screens/multiplayerscreens/AddFriendScreen.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/IdChecker.hpp"
#include "unciv/logic/multiplayer/FriendList.hpp"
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

std::mutex& addFriendHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

AddFriendScreen::RuntimeHooks& addFriendHooksSlot() {
    static AddFriendScreen::RuntimeHooks hooks;
    return hooks;
}

} // namespace

AddFriendScreen::AddFriendScreen(const std::string& initialName, const std::string& initialID)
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
      friendNameTextField_(std::make_shared<components::widgets::UncivTextField>(
          "Please input a name for your friend!", initialName)),
      pastePlayerIDButton_(components::extensions::toTextButton("Paste player ID from clipboard")),
      playerIDTextField_(std::make_shared<components::widgets::UncivTextField>(
          "Please input a player ID for your friend!", initialID)) {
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

    // CloseButton Setup
    closeButton_->setText(models::translations::tr("Back"));
    components::input::onClick(*closeButton_, []() { popScreenAndResolve(); });

    // RightSideButton Setup
    rightSideButton_->setText(models::translations::tr("Add friend"));
    components::extensions::enable(*rightSideButton_);
    components::input::onClick(*rightSideButton_, [this]() {
        const auto friendOpt =
            logic::IdChecker::checkAndReturnPlayerUuid(playerIDTextField_->getText());
        if (!friendOpt.has_value() || !utils::isUUID(friendOpt->playerID)) {
            MultiplayerHelpers::showToast(stage_.get(), "Player ID is incorrect");
            return;
        }
        if (friendNameTextField_->getText().empty() && !friendOpt->name.empty()) {
            friendNameTextField_->setText(friendOpt->name);
        }

        logic::multiplayer::FriendList friendlist;
        switch (friendlist.add(friendNameTextField_->getText(), playerIDTextField_->getText())) {
            case logic::multiplayer::FriendList::ErrorType::NAME:
                MultiplayerHelpers::showToast(
                    stage_.get(), "Friend name is already in your friends list!");
                break;

            case logic::multiplayer::FriendList::ErrorType::ID:
                MultiplayerHelpers::showToast(
                    stage_.get(), "Player ID is already in your friends list!");
                break;

            case logic::multiplayer::FriendList::ErrorType::NONAME:
                MultiplayerHelpers::showToast(
                    stage_.get(), "You have to write a name for your friend!");
                break;

            case logic::multiplayer::FriendList::ErrorType::NOID:
                MultiplayerHelpers::showToast(
                    stage_.get(), "You have to write an ID for your friend!");
                break;

            case logic::multiplayer::FriendList::ErrorType::YOURSELF:
                MultiplayerHelpers::showToast(
                    stage_.get(), "You cannot add your own player ID in your friend list!");
                break;

            default: {
                const auto newScreen = popScreenAndResolve();
                if (auto* friendsScreen = dynamic_cast<ViewFriendsListScreen*>(newScreen.get())) {
                    friendsScreen->refreshFriendsList();
                }
                break;
            }
        }
    });
}

AddFriendScreen::~AddFriendScreen() {
    if (!disposed_) {
        dispose();
    }
}

std::shared_ptr<gdx::Screen> AddFriendScreen::popScreenAndResolve() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.popScreen) {
        return hooks.popScreen();
    }
    if (!UncivGame::isCurrentInitialized()) {
        return nullptr;
    }
    const auto poppedBase = UncivGame::current().popScreen();
    if (!poppedBase) {
        return nullptr;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.baseScreenToGdxScreen) {
        return gameHooks.baseScreenToGdxScreen(poppedBase);
    }
    return nullptr;
}

void AddFriendScreen::show() {
    if (stage_) {
        inputProcessor_ = screenreader::ScreenReaderController::inputFor(*stage_);
        gdx::Gdx::input().setInputProcessor(inputProcessor_.get());
    }
}

void AddFriendScreen::render(float delta) {
    if (!stage_) return;
    stage_->act(delta);
    screenreader::ScreenReaderController::onRender(*stage_);
    stage_->draw();
}

void AddFriendScreen::resize(int width, int height) {
    if (stage_ && stage_->getViewport()) {
        stage_->getViewport()->update(width, height, true);
    }
}

void AddFriendScreen::dispose() {
    if (disposed_) return;
    disposed_ = true;
    if (stage_) {
        stage_->dispose();
    }
}

void AddFriendScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(addFriendHooksMutex());
    addFriendHooksSlot() = std::move(hooks);
}

AddFriendScreen::RuntimeHooks AddFriendScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(addFriendHooksMutex());
    return addFriendHooksSlot();
}

void AddFriendScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(addFriendHooksMutex());
    addFriendHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::multiplayerscreens
