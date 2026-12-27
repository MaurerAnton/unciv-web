#include "unciv/ui/screens/multiplayerscreens/AddMultiplayerGameScreen.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/IdChecker.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/screens/multiplayerscreens/GameList.hpp"
#include "unciv/ui/screens/multiplayerscreens/MultiplayerHelpers.hpp"
#include "unciv/ui/screens/multiplayerscreens/MultiplayerScreen.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::multiplayerscreens {

namespace {

std::mutex& addMpGameHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

AddMultiplayerGameScreen::RuntimeHooks& addMpGameHooksSlot() {
    static AddMultiplayerGameScreen::RuntimeHooks hooks;
    return hooks;
}

} // namespace

AddMultiplayerGameScreen::AddMultiplayerGameScreen(MultiplayerScreen& multiplayerScreen)
    : AddMultiplayerGameScreen(&multiplayerScreen) {}

AddMultiplayerGameScreen::AddMultiplayerGameScreen(MultiplayerScreen* multiplayerScreen)
    : multiplayerScreen_(multiplayerScreen),
      stage_(MultiplayerHelpers::createScreenStage()),
      skin_(std::make_shared<gdx::Skin>()),
      pickerPane_(std::make_shared<gdx::Table>()),
      topTable_(std::make_shared<gdx::Table>()),
      scrollPane_(std::make_shared<components::widgets::AutoScrollPane>(topTable_)),
      bottomTable_(std::make_shared<gdx::Table>()),
      closeButton_(components::extensions::toTextButton(Constants::close)),
      descriptionLabel_(std::make_shared<gdx::Label>("")),
      rightSideGroup_(std::make_shared<gdx::Table>()),
      rightSideButton_(components::extensions::toTextButton("")),
      gameNameTextField_(std::make_shared<components::widgets::UncivTextField>("Game name")),
      gameIDTextField_(std::make_shared<components::widgets::UncivTextField>("GameID")),
      pasteGameIDButton_(components::extensions::toTextButton("Paste gameID from clipboard")) {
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

    components::input::onClick(*pasteGameIDButton_, [this]() {
        gameIDTextField_->setText(gdx::Gdx::app().getClipboard().getContents());
    });

    topTable_->add(components::extensions::toLabel("GameID")).row();
    auto gameIDTable = std::make_shared<gdx::Table>();
    pasteGameIDButton_->pack();
    gameIDTable->add(gameIDTextField_)
        .pad(10.0f)
        .width(2.0f * stage_->getWidth() / 3.0f - pasteGameIDButton_->getWidth());
    gameIDTable->add(pasteGameIDButton_);
    topTable_->add(std::move(gameIDTable)).padBottom(30.0f).row();

    topTable_->add(components::extensions::toLabel("Game name")).row();
    topTable_->add(gameNameTextField_)
        .pad(10.0f)
        .padBottom(30.0f)
        .width(stage_->getWidth() / 2.0f)
        .row();

    // CloseButton Setup
    closeButton_->setText(models::translations::tr("Back"));
    setDefaultCloseAction();

    // RightSideButton Setup
    rightSideButton_->setText(models::translations::tr("Save game"));
    components::extensions::enable(*rightSideButton_);
    components::input::keyShortcuts(*rightSideButton_).add(components::input::KeyCharAndCode::RETURN);
    components::input::onActivation(*rightSideButton_, [this]() {
        const auto gameIdOpt =
            logic::IdChecker::checkAndReturnUuiId(gameIDTextField_->getText());
        if (!gameIdOpt.has_value() || !utils::isUUID(*gameIdOpt)) {
            MultiplayerHelpers::showToast(stage_.get(), "Invalid game ID!");
            return;
        }

        const std::string gameId = *gameIdOpt;
        const std::string trimmedName = gdx::str::trim(gameNameTextField_->getText());

        const auto helperHooks = MultiplayerHelpers::getRuntimeHooks();
        std::shared_ptr<void> externalPopup;
        std::shared_ptr<MultiplayerHelpers::ModalPopup> localPopup;
        if (helperHooks.openMessagePopup) {
            externalPopup = helperHooks.openMessagePopup(*stage_, Constants::working);
        } else {
            localPopup = std::make_shared<MultiplayerHelpers::ModalPopup>(*stage_);
            localPopup->addGoodSizedLabel(Constants::working);
            localPopup->open();
        }

        MultiplayerScreen* mpScreen = multiplayerScreen_;
        utils::Concurrency::run(
            std::string_view("AddMultiplayerGame"),
            [gameId, trimmedName, externalPopup, localPopup, helperHooks, mpScreen](
                utils::CoroutineScope& scope) {
                try {
                    if (!UncivGame::isCurrentInitialized() ||
                        !UncivGame::current().isOnlineMultiplayerInitialized()) {
                        throw std::runtime_error("Online multiplayer is not initialized");
                    }
                    UncivGame::current().onlineMultiplayer->addGame(gameId, trimmedName);
                    utils::launchOnGLThread(
                        scope, [externalPopup, localPopup, helperHooks, mpScreen]() {
                            if (externalPopup && helperHooks.closePopup) {
                                helperHooks.closePopup(externalPopup);
                            } else if (localPopup) {
                                localPopup->close();
                            }
                            popScreenImpl();
                            if (mpScreen != nullptr && mpScreen->gameList) {
                                mpScreen->gameList->update();
                            }
                        });
                } catch (...) {
                    const auto [message, isUserFixable] =
                        MultiplayerHelpers::getLoadExceptionMessage(std::current_exception());
                    (void)isUserFixable;
                    utils::launchOnGLThread(
                        scope, [externalPopup, localPopup, helperHooks, message]() {
                            if (externalPopup && helperHooks.reusePopupWith) {
                                helperHooks.reusePopupWith(externalPopup, message, true);
                            } else if (localPopup) {
                                localPopup->reuseWith(message, true);
                            }
                        });
                }
            });
    });
}

AddMultiplayerGameScreen::~AddMultiplayerGameScreen() {
    if (!disposed_) {
        dispose();
    }
}

void AddMultiplayerGameScreen::setDefaultCloseAction() {
    components::input::onActivation(*closeButton_, []() { popScreenImpl(); });
    components::input::keyShortcuts(*closeButton_).add(components::input::KeyCharAndCode::BACK);
}

void AddMultiplayerGameScreen::popScreenImpl() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.popScreen) {
        hooks.popScreen();
        return;
    }
    if (UncivGame::isCurrentInitialized()) {
        UncivGame::current().popScreen();
    }
}

void AddMultiplayerGameScreen::show() {
    if (stage_) {
        inputProcessor_ = screenreader::ScreenReaderController::inputFor(*stage_);
        gdx::Gdx::input().setInputProcessor(inputProcessor_.get());
    }
}

void AddMultiplayerGameScreen::render(float delta) {
    if (!stage_) return;
    stage_->act(delta);
    screenreader::ScreenReaderController::onRender(*stage_);
    stage_->draw();
}

void AddMultiplayerGameScreen::resize(int width, int height) {
    if (stage_ && stage_->getViewport()) {
        stage_->getViewport()->update(width, height, true);
    }
}

void AddMultiplayerGameScreen::dispose() {
    if (disposed_) return;
    disposed_ = true;
    if (stage_) {
        stage_->dispose();
    }
}

void AddMultiplayerGameScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(addMpGameHooksMutex());
    addMpGameHooksSlot() = std::move(hooks);
}

AddMultiplayerGameScreen::RuntimeHooks AddMultiplayerGameScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(addMpGameHooksMutex());
    return addMpGameHooksSlot();
}

void AddMultiplayerGameScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(addMpGameHooksMutex());
    addMpGameHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::multiplayerscreens
