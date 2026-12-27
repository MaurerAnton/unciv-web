#include "unciv/ui/screens/multiplayerscreens/MultiplayerScreen.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/logic/multiplayer/storage/FileStorage.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/screens/multiplayerscreens/AddMultiplayerGameScreen.hpp"
#include "unciv/ui/screens/multiplayerscreens/MultiplayerHelpers.hpp"
#include "unciv/ui/screens/multiplayerscreens/ViewFriendsListScreen.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <chrono>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::multiplayerscreens {

namespace {

std::mutex& multiplayerScreenHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MultiplayerScreen::RuntimeHooks& multiplayerScreenHooksSlot() {
    static MultiplayerScreen::RuntimeHooks hooks;
    return hooks;
}

} // namespace

MultiplayerScreen::MultiplayerScreen()
    : stage_(MultiplayerHelpers::createScreenStage()),
      skin_(std::make_shared<gdx::Skin>()),
      pickerPane_(std::make_shared<gdx::Table>()),
      topTable_(std::make_shared<gdx::Table>()),
      scrollPane_(std::make_shared<components::widgets::AutoScrollPane>(topTable_)),
      bottomTable_(std::make_shared<gdx::Table>()),
      closeButton_(components::extensions::toTextButton(Constants::close)),
      descriptionLabel_(std::make_shared<gdx::Label>("")),
      rightSideGroup_(std::make_shared<gdx::Table>()),
      rightSideButton_(components::extensions::toTextButton("")) {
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

    // Construct buttons and GameList
    copyGameIdButton_ = createCopyGameIdButton();
    resignButton_ = createResignButton();
    forceResignButton_ = createForceResignButton();
    skipTurnButton_ = createSkipTurnButton();
    deleteButton_ = createDeleteButton();
    renameButton_ = createRenameButton();

    gameSpecificButtons_ = {copyGameIdButton_, resignButton_, deleteButton_, renameButton_};

    addGameButton_ = createAddGameButton();
    copyUserIdButton_ = createCopyUserIdButton();
    friendsListButton_ = createFriendsListButton();
    refreshButton_ = createRefreshButton();

    gameList = std::make_shared<GameList>([this](const std::string& name) { selectGame(name); });

    setDefaultCloseAction();

    scrollPane_->setScrollingDisabled(false, true);

    topTable_->add(createMainContent()).row();

    setupHelpButton();
    setupRightSideButton();

    utils::Concurrency::run(std::string_view("Update all multiplayer games"), []() {
        if (UncivGame::isCurrentInitialized() &&
            UncivGame::current().isOnlineMultiplayerInitialized()) {
            UncivGame::current().onlineMultiplayer->requestUpdate();
        }
    });

    bottomTable_->setBackground(skinStrings_.getUiBackground(
        "MultiplayerScreen/BottomTable", std::nullopt, skinStrings_.skinConfig.clearColor));
    topTable_->setBackground(skinStrings_.getUiBackground(
        "MultiplayerScreen/TopTable", std::nullopt, skinStrings_.skinConfig.clearColor));
}

MultiplayerScreen::~MultiplayerScreen() {
    if (!disposed_) {
        dispose();
    }
}

void MultiplayerScreen::setDefaultCloseAction() {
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

void MultiplayerScreen::onGameDeleted(const std::string& gameName) {
    if (selectedGame_ && selectedGame_->name == gameName) {
        unselectGame();
    }
    if (gameList) {
        gameList->update();
    }
}

void MultiplayerScreen::setupRightSideButton() {
    rightSideButton_->setText(models::translations::tr("Join game"));
    components::input::onClick(*rightSideButton_, [this]() {
        if (!selectedGame_ || !selectedGame_->preview.has_value()) {
            return;
        }

        const auto allMods = selectedGame_->preview->gameParameters.getModsAndBaseRuleset();
        std::vector<std::string> missingMods;
        for (const std::string& modName : allMods) {
            if (!models::ruleset::RulesetCache::instance().containsKey(modName)) {
                missingMods.push_back(modName);
            }
        }
        if (missingMods.empty()) {
            MultiplayerHelpers::loadMultiplayerGame(stage_.get(), selectedGame_);
            return;
        }

        // Download missing mods
        const auto targetGame = selectedGame_;
        utils::Concurrency::runOnNonDaemonThreadPool(
            std::string_view(kDownloadMissingModsJobName),
            [this, missingMods = std::move(missingMods), targetGame](utils::CoroutineScope& scope) {
                try {
                    MultiplayerHelpers::loadMissingMods(
                        missingMods,
                        [this](const std::string& modName) {
                            utils::Concurrency::runOnGLThread([this, modName]() {
                                MultiplayerHelpers::showToast(
                                    stage_.get(), "[" + modName + "] Downloaded!");
                            });
                        },
                        [this, targetGame]() {
                            models::ruleset::RulesetCache::instance().loadRulesets();
                            utils::Concurrency::runOnGLThread([this, targetGame]() {
                                MultiplayerHelpers::loadMultiplayerGame(stage_.get(), targetGame);
                            });
                        });
                } catch (...) {
                    const auto [message, isUserFixable] =
                        MultiplayerHelpers::getLoadExceptionMessage(std::current_exception());
                    (void)isUserFixable;
                    utils::launchOnGLThread(scope, [this, message]() {
                        MultiplayerHelpers::showToast(stage_.get(), message);
                    });
                }
            });
    });
}

std::shared_ptr<gdx::Table> MultiplayerScreen::getGeneralActionsTable() {
    auto generalActions = std::make_shared<gdx::Table>();
    generalActions->defaults().pad(10.0f);
    generalActions->add(copyUserIdButton_).row();
    generalActions->add(addGameButton_).row();
    generalActions->add(friendsListButton_).row();
    generalActions->add(refreshButton_).row();
    return generalActions;
}

std::shared_ptr<gdx::Table> MultiplayerScreen::getGameSpecificActionsTable() {
    auto gameSpecificActions = std::make_shared<gdx::Table>();
    gameSpecificActions->defaults().pad(10.0f);
    gameSpecificActions->add(copyGameIdButton_).row();
    gameSpecificActions->add(renameButton_).row();
    gameSpecificActions->add(skipTurnButton_).row();
    gameSpecificActions->add(resignButton_).row();
    gameSpecificActions->add(forceResignButton_).row();
    gameSpecificActions->add(deleteButton_).row();
    return gameSpecificActions;
}

std::shared_ptr<gdx::TextButton> MultiplayerScreen::createRefreshButton() {
    auto btn = components::extensions::toTextButton("Refresh list");
    components::input::onClick(*btn, []() {
        utils::Concurrency::run(std::string_view("Update all multiplayer games"), []() {
            if (UncivGame::isCurrentInitialized() &&
                UncivGame::current().isOnlineMultiplayerInitialized()) {
                UncivGame::current().onlineMultiplayer->requestUpdate();
            }
        });
    });
    return btn;
}

std::shared_ptr<gdx::TextButton> MultiplayerScreen::createAddGameButton() {
    auto btn = components::extensions::toTextButton("Add multiplayer game");
    components::input::onClick(*btn, [this]() {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.pushAddMultiplayerGameScreen) {
            hooks.pushAddMultiplayerGameScreen(*this);
            return;
        }
        if (UncivGame::isCurrentInitialized()) {
            const auto gameHooks = UncivGame::getRuntimeHooks();
            if (gameHooks.gdxScreenToBaseScreen) {
                UncivGame::current().pushScreen(
                    [this, gdxToBase = gameHooks.gdxScreenToBaseScreen]() {
                        return gdxToBase(std::make_shared<AddMultiplayerGameScreen>(*this));
                    });
            } else {
                static_cast<gdx::Game&>(UncivGame::current())
                    .setScreen(std::make_shared<AddMultiplayerGameScreen>(*this));
            }
        }
    });
    return btn;
}

std::shared_ptr<gdx::TextButton> MultiplayerScreen::createResignButton() {
    const auto negativeStyle = MultiplayerHelpers::makeNegativeTextButtonStyle(skin_.get());
    auto btn = components::extensions::toTextButton("Resign", negativeStyle);
    components::extensions::disable(*btn);
    components::input::onClick(*btn, [this]() {
        if (!selectedGame_ || !selectedGame_->preview.has_value()) {
            return;
        }
        const std::string civName = selectedGame_->preview->currentPlayer;
        const auto gameSnapshot = selectedGame_;
        MultiplayerHelpers::showConfirmPopup(
            stage_.get(),
            "Are you sure you ([" + civName + "]) want to resign?",
            "Resign",
            false,
            [this, gameSnapshot, civName]() { resignPlayer(gameSnapshot, civName, civName); });
    });
    return btn;
}

std::string MultiplayerScreen::getOurCivNameOrPlayerId() const {
    if (!UncivGame::isCurrentInitialized() || !selectedGame_ ||
        !selectedGame_->preview.has_value()) {
        return "";
    }
    const std::string ourId = UncivGame::current().settings.multiplayer.getUserId();
    const auto* ourCiv = selectedGame_->preview->getPlayerCiv(ourId);
    // If we are a non-spectator player, use our civ name, otherwise use player id
    if (ourCiv != nullptr && ourCiv->civName != Constants::spectator) {
        return ourCiv->civName;
    }
    return ourId;
}

std::shared_ptr<gdx::TextButton> MultiplayerScreen::createForceResignButton() {
    const auto negativeStyle = MultiplayerHelpers::makeNegativeTextButtonStyle(skin_.get());
    auto btn =
        components::extensions::toTextButton("Force current player to resign", negativeStyle);
    btn->setVisible(false);
    components::input::onClick(*btn, [this]() {
        if (!selectedGame_ || !selectedGame_->preview.has_value()) {
            return;
        }
        const std::string currentPlayer = selectedGame_->preview->currentPlayer;
        const auto gameSnapshot = selectedGame_;
        MultiplayerHelpers::showConfirmPopup(
            stage_.get(),
            "Are you sure you want to force the current player ([" + currentPlayer +
                "]) to resign?",
            "Yes",
            false,
            [this, gameSnapshot, currentPlayer]() {
                resignPlayer(gameSnapshot, currentPlayer, getOurCivNameOrPlayerId());
            });
    });
    return btn;
}

std::shared_ptr<gdx::TextButton> MultiplayerScreen::createSkipTurnButton() {
    const auto negativeStyle = MultiplayerHelpers::makeNegativeTextButtonStyle(skin_.get());
    auto btn = components::extensions::toTextButton("Skip turn of current player", negativeStyle);
    btn->setVisible(false);
    components::input::onClick(*btn, [this]() {
        if (!selectedGame_ || !selectedGame_->preview.has_value()) {
            return;
        }
        const std::string civName = selectedGame_->preview->currentPlayer;
        const auto gameSnapshot = selectedGame_;
        MultiplayerHelpers::showConfirmPopup(
            stage_.get(),
            "Are you sure you want to skip the turn of [" + civName + "]?",
            "Yes",
            false,
            [this, gameSnapshot, civName]() {
                skipCurrentPlayerTurn(gameSnapshot, civName, getOurCivNameOrPlayerId());
            });
    });
    return btn;
}

void MultiplayerScreen::resignPlayer(
    const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& multiplayerGamePreview,
    const std::string& playerCiv,
    const std::string& responsibleCivNameOrPlayerId) {
    // Create a popup
    const auto helperHooks = MultiplayerHelpers::getRuntimeHooks();
    std::shared_ptr<void> externalPopup;
    std::shared_ptr<MultiplayerHelpers::ModalPopup> localPopup;
    if (helperHooks.openMessagePopup) {
        externalPopup = helperHooks.openMessagePopup(*stage_, Constants::working);
    } else {
        localPopup = std::make_shared<MultiplayerHelpers::ModalPopup>(*stage_);
        localPopup->addGoodSizedLabel(Constants::working).row();
        localPopup->open();
    }

    utils::Concurrency::runOnNonDaemonThreadPool(
        std::string_view("Resign"),
        [this, multiplayerGamePreview, playerCiv, responsibleCivNameOrPlayerId, externalPopup,
         localPopup, helperHooks](utils::CoroutineScope& scope) {
            try {
                if (!UncivGame::isCurrentInitialized() ||
                    !UncivGame::current().isOnlineMultiplayerInitialized()) {
                    throw std::runtime_error("Online multiplayer is not initialized");
                }
                const std::string errorMessage =
                    UncivGame::current().onlineMultiplayer->resignPlayer(
                        multiplayerGamePreview, playerCiv, responsibleCivNameOrPlayerId);

                utils::launchOnGLThread(
                    scope, [externalPopup, localPopup, helperHooks, errorMessage]() {
                        if (errorMessage.empty()) {
                            if (externalPopup && helperHooks.closePopup) {
                                helperHooks.closePopup(externalPopup);
                            } else if (localPopup) {
                                localPopup->close();
                            }
                        } else {
                            if (externalPopup && helperHooks.reusePopupWith) {
                                helperHooks.reusePopupWith(externalPopup, errorMessage, true);
                            } else if (localPopup) {
                                localPopup->reuseWith(errorMessage, true);
                            }
                        }
                    });
            } catch (const logic::multiplayer::storage::MultiplayerAuthException&) {
                utils::launchOnGLThread(
                    scope,
                    [this, multiplayerGamePreview, playerCiv, responsibleCivNameOrPlayerId]() {
                        MultiplayerHelpers::showAuthPopup(
                            stage_.get(),
                            [this, multiplayerGamePreview, playerCiv,
                             responsibleCivNameOrPlayerId](bool success) {
                                if (success) {
                                    resignPlayer(multiplayerGamePreview,
                                                 playerCiv,
                                                 responsibleCivNameOrPlayerId);
                                }
                            },
                            true);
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
}

void MultiplayerScreen::skipCurrentPlayerTurn(
    const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& multiplayerGamePreview,
    const std::string& playerToSkip,
    const std::string& responsibleCivNameOrPlayerId) {
    // Create a popup
    const auto helperHooks = MultiplayerHelpers::getRuntimeHooks();
    std::shared_ptr<void> externalPopup;
    std::shared_ptr<MultiplayerHelpers::ModalPopup> localPopup;
    if (helperHooks.openMessagePopup) {
        externalPopup = helperHooks.openMessagePopup(*stage_, Constants::working);
    } else {
        localPopup = std::make_shared<MultiplayerHelpers::ModalPopup>(*stage_);
        localPopup->addGoodSizedLabel(Constants::working).row();
        localPopup->open();
    }

    utils::Concurrency::runOnNonDaemonThreadPool(
        std::string_view("Skip turn"),
        [this, multiplayerGamePreview, playerToSkip, responsibleCivNameOrPlayerId, externalPopup,
         localPopup, helperHooks](utils::CoroutineScope& scope) {
            try {
                if (!UncivGame::isCurrentInitialized() ||
                    !UncivGame::current().isOnlineMultiplayerInitialized()) {
                    throw std::runtime_error("Online multiplayer is not initialized");
                }
                const std::optional<std::string> skipTurnErrorMessage =
                    UncivGame::current().onlineMultiplayer->skipCurrentPlayerTurn(
                        multiplayerGamePreview, playerToSkip, responsibleCivNameOrPlayerId);

                utils::launchOnGLThread(
                    scope,
                    [this, externalPopup, localPopup, helperHooks, skipTurnErrorMessage]() {
                        if (!skipTurnErrorMessage.has_value()) {
                            if (externalPopup && helperHooks.closePopup) {
                                helperHooks.closePopup(externalPopup);
                            } else if (localPopup) {
                                localPopup->close();
                            }
                        } else {
                            if (externalPopup && helperHooks.reusePopupWith) {
                                helperHooks.reusePopupWith(
                                    externalPopup, *skipTurnErrorMessage, true);
                            } else if (localPopup) {
                                localPopup->reuseWith(*skipTurnErrorMessage, true);
                            }
                        }
                        if (gameList) {
                            gameList->update();
                        }
                    });
            } catch (const logic::multiplayer::storage::MultiplayerAuthException&) {
                utils::launchOnGLThread(
                    scope,
                    [this, multiplayerGamePreview, playerToSkip, responsibleCivNameOrPlayerId]() {
                        MultiplayerHelpers::showAuthPopup(
                            stage_.get(),
                            [this, multiplayerGamePreview, playerToSkip,
                             responsibleCivNameOrPlayerId](bool success) {
                                if (success) {
                                    skipCurrentPlayerTurn(multiplayerGamePreview,
                                                          playerToSkip,
                                                          responsibleCivNameOrPlayerId);
                                }
                            },
                            true);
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
}

std::shared_ptr<gdx::TextButton> MultiplayerScreen::createDeleteButton() {
    const auto negativeStyle = MultiplayerHelpers::makeNegativeTextButtonStyle(skin_.get());
    auto btn = components::extensions::toTextButton("Delete save", negativeStyle);
    components::extensions::disable(*btn);
    components::input::onClick(*btn, [this]() {
        if (!selectedGame_) {
            return;
        }
        const auto targetGame = selectedGame_;
        MultiplayerHelpers::showConfirmPopup(
            stage_.get(),
            "Are you sure you want to delete this save?",
            "Delete save",
            false,
            [this, targetGame]() {
                try {
                    if (!UncivGame::isCurrentInitialized() ||
                        !UncivGame::current().isOnlineMultiplayerInitialized()) {
                        throw std::runtime_error("Online multiplayer is not initialized");
                    }
                    UncivGame::current().onlineMultiplayer->multiplayerFiles.deleteGame(targetGame);
                    onGameDeleted(targetGame->name);
                } catch (const std::exception& ex) {
                    utils::Log::error("Could not delete game!", ex);
                    MultiplayerHelpers::showToast(stage_.get(), "Could not delete game!");
                } catch (...) {
                    utils::Log::error("Could not delete game!", std::current_exception());
                    MultiplayerHelpers::showToast(stage_.get(), "Could not delete game!");
                }
            });
    });
    return btn;
}

std::shared_ptr<gdx::TextButton> MultiplayerScreen::createRenameButton() {
    auto btn = components::extensions::toTextButton("Rename");
    components::extensions::disable(*btn);
    components::input::onClick(*btn, [this]() {
        if (!selectedGame_) {
            return;
        }
        const auto targetGame = selectedGame_;
        auto popup = std::make_shared<MultiplayerHelpers::ModalPopup>(*stage_);
        auto textField = std::make_shared<components::widgets::UncivTextField>(
            "Game name", targetGame->name);
        // Slashes in mp names are interpreted as directory separators, so we don't allow them
        const auto baseFilter = logic::files::UncivFiles::fileNameTextFieldFilter();
        textField->setTextFieldFilter(
            [baseFilter](const components::widgets::TextFieldWithFixes& field, char ch) {
                return baseFilter(field, ch);
            });
        popup->add(textField).width(stage_->getWidth() / 2.0f).row();

        auto saveButton = components::extensions::toTextButton("Save");
        auto saveNewNameFunction = [this, popup, textField, targetGame]() {
            const std::string newName = gdx::str::trim(textField->getText());
            if (UncivGame::isCurrentInitialized() &&
                UncivGame::current().isOnlineMultiplayerInitialized()) {
                UncivGame::current().onlineMultiplayer->multiplayerFiles.changeGameName(
                    targetGame, newName, [popup](std::exception_ptr ex) {
                        if (ex != nullptr) {
                            popup->reuseWith("Could not save game!", true);
                        }
                    });
            }
            if (gameList) {
                gameList->update();
            }
            selectGame(newName);
            popup->close();
        };

        components::input::onActivation(*saveButton, std::move(saveNewNameFunction));
        components::input::keyShortcuts(*saveButton).add(components::input::KeyCharAndCode::RETURN);
        textField->setCursorPosition(static_cast<int>(textField->getText().size()));
        stage_->setKeyboardFocus(textField.get());
        popup->add(std::move(saveButton));
        popup->open();
    });
    return btn;
}

std::shared_ptr<gdx::TextButton> MultiplayerScreen::createCopyGameIdButton() {
    auto btn = components::extensions::toTextButton("Copy game ID");
    components::extensions::disable(*btn);
    components::input::onClick(*btn, [this]() {
        if (selectedGame_ && selectedGame_->preview.has_value()) {
            gdx::Gdx::app().getClipboard().setContents(selectedGame_->preview->gameId);
            MultiplayerHelpers::showToast(stage_.get(), "Game ID copied to clipboard!");
        }
    });
    return btn;
}

std::shared_ptr<gdx::TextButton> MultiplayerScreen::createFriendsListButton() {
    auto btn = components::extensions::toTextButton("Friends list");
    components::input::onClick(*btn, []() {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.pushViewFriendsListScreen) {
            hooks.pushViewFriendsListScreen();
            return;
        }
        if (UncivGame::isCurrentInitialized()) {
            const auto gameHooks = UncivGame::getRuntimeHooks();
            if (gameHooks.gdxScreenToBaseScreen) {
                UncivGame::current().pushScreen([gdxToBase = gameHooks.gdxScreenToBaseScreen]() {
                    return gdxToBase(std::make_shared<ViewFriendsListScreen>());
                });
            } else {
                static_cast<gdx::Game&>(UncivGame::current())
                    .setScreen(std::make_shared<ViewFriendsListScreen>());
            }
        }
    });
    return btn;
}

std::shared_ptr<gdx::TextButton> MultiplayerScreen::createCopyUserIdButton() {
    auto btn = components::extensions::toTextButton("Copy user ID");
    components::input::onClick(*btn, [this]() {
        if (UncivGame::isCurrentInitialized()) {
            gdx::Gdx::app().getClipboard().setContents(
                UncivGame::current().settings.multiplayer.getUserId());
            MultiplayerHelpers::showToast(stage_.get(), "UserID copied to clipboard");
        }
    });
    return btn;
}

std::shared_ptr<gdx::Table> MultiplayerScreen::createMainContent() {
    auto mainTable = std::make_shared<gdx::Table>();
    auto listScroll = std::make_shared<components::widgets::AutoScrollPane>(gameList);
    listScroll->setScrollingDisabled(true, false);
    mainTable->add(std::move(listScroll)).center();
    mainTable->add(getGameSpecificActionsTable());
    mainTable->add(getGeneralActionsTable());
    return mainTable;
}

void MultiplayerScreen::setupHelpButton() {
    auto tab = std::make_shared<gdx::Table>();
    auto helpButton = components::extensions::toTextButton("Help");
    components::input::onClick(*helpButton, [this]() {
        auto helpPopup = std::make_shared<MultiplayerHelpers::ModalPopup>(*stage_);
        helpPopup
            ->addGoodSizedLabel(
                "To create a multiplayer game, check the 'multiplayer' toggle in the New Game "
                "screen, and for each human player insert that player's user ID.")
            .row();
        helpPopup
            ->addGoodSizedLabel(
                "You can assign your own user ID there easily, and other players can copy their "
                "user IDs here and send them to you for you to include them in the game.")
            .row();
        helpPopup->row();

        helpPopup
            ->addGoodSizedLabel(
                "Once you've created your game, the Game ID gets automatically copied to your "
                "clipboard so you can send it to the other players.")
            .row();
        helpPopup
            ->addGoodSizedLabel(
                "Players can enter your game by copying the game ID to the clipboard, and "
                "clicking on the 'Add multiplayer game' button")
            .row();
        helpPopup->row();

        helpPopup
            ->addGoodSizedLabel(
                "The symbol of your nation will appear next to the game when it's your turn")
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
}

void MultiplayerScreen::unselectGame() {
    selectedGame_.reset();
    components::extensions::disable(*rightSideButton_);
    for (const auto& button : gameSpecificButtons_) {
        if (button) {
            components::extensions::disable(*button);
        }
    }
    skipTurnButton_->setVisible(false);
    forceResignButton_->setVisible(false);

    descriptionLabel_->setText("");
}

void MultiplayerScreen::selectGame(const std::string& name) {
    if (!UncivGame::isCurrentInitialized() ||
        !UncivGame::current().isOnlineMultiplayerInitialized()) {
        unselectGame();
        return;
    }

    const auto multiplayerGame =
        UncivGame::current().onlineMultiplayer->multiplayerFiles.getGameByName(name);
    if (!multiplayerGame) {
        // Should never happen
        unselectGame();
        return;
    }

    selectedGame_ = multiplayerGame;

    for (const auto& button : gameSpecificButtons_) {
        if (button) {
            components::extensions::enable(*button);
        }
    }

    const std::optional<logic::GameInfoPreview>& previewOpt = multiplayerGame->preview;

    if (previewOpt.has_value()) {
        components::extensions::enable(*copyGameIdButton_);
        components::extensions::enable(*rightSideButton_);
    } else {
        components::extensions::disable(*copyGameIdButton_);
        components::extensions::disable(*rightSideButton_);
    }

    const std::string ourUserId = UncivGame::current().settings.multiplayer.getUserId();

    // Is it our turn?
    bool isOurTurn = false;
    if (previewOpt.has_value() && !previewOpt->currentPlayer.empty()) {
        try {
            isOurTurn = previewOpt->getCurrentPlayerCiv().playerId == ourUserId;
        } catch (...) {
            isOurTurn = false;
        }
    }
    components::extensions::setEnabled(*resignButton_, isOurTurn);

    if (components::extensions::isEnabled(*resignButton_) || !previewOpt.has_value()) {
        skipTurnButton_->setVisible(false);
        forceResignButton_->setVisible(false);
    } else {
        const logic::GameInfoPreview& preview = *previewOpt;
        const gdx::Instant turnStart(std::chrono::milliseconds(preview.currentTurnStartTime));
        const gdx::Duration durationInactive =
            std::chrono::duration_cast<gdx::Duration>(std::chrono::system_clock::now() - turnStart);
        const gdx::Duration playerDurationBeforeForceResign =
            std::chrono::duration_cast<gdx::Duration>(std::chrono::minutes(
                static_cast<std::int64_t>(
                    preview.getCurrentPlayerCiv().playerMinutesBeforeForceResign)));
        const gdx::Duration skipTurnThreshold =
            std::chrono::duration_cast<gdx::Duration>(std::chrono::minutes(
                static_cast<std::int64_t>(preview.gameParameters.minutesUntilSkipTurn)));

        bool weAreAPlayer = false;
        for (const auto& civ : preview.civilizations) {
            if (civ.playerId == ourUserId) {
                weAreAPlayer = true;
                break;
            }
        }
        skipTurnButton_->setVisible(weAreAPlayer && durationInactive > skipTurnThreshold);
        forceResignButton_->setVisible(
            weAreAPlayer && (durationInactive > playerDurationBeforeForceResign));
    }

    descriptionLabel_->setText(MultiplayerHelpers::buildDescriptionText(*multiplayerGame));
}

void MultiplayerScreen::show() {
    if (stage_) {
        inputProcessor_ = screenreader::ScreenReaderController::inputFor(*stage_);
        gdx::Gdx::input().setInputProcessor(inputProcessor_.get());
    }
}

void MultiplayerScreen::render(float delta) {
    if (!stage_) return;
    stage_->act(delta);
    screenreader::ScreenReaderController::onRender(*stage_);
    stage_->draw();
}

void MultiplayerScreen::resize(int width, int height) {
    if (stage_ && stage_->getViewport()) {
        stage_->getViewport()->update(width, height, true);
    }
}

void MultiplayerScreen::dispose() {
    if (disposed_) return;
    disposed_ = true;
    if (stage_) {
        stage_->dispose();
    }
}

void MultiplayerScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(multiplayerScreenHooksMutex());
    multiplayerScreenHooksSlot() = std::move(hooks);
}

MultiplayerScreen::RuntimeHooks MultiplayerScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(multiplayerScreenHooksMutex());
    return multiplayerScreenHooksSlot();
}

void MultiplayerScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(multiplayerScreenHooksMutex());
    multiplayerScreenHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::multiplayerscreens
