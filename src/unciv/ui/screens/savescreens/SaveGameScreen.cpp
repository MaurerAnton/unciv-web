#include "unciv/ui/screens/savescreens/SaveGameScreen.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/files/PlatformSaverLoader.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <exception>
#include <optional>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::savescreens {

SaveGameScreen::SaveGameScreen(logic::GameInfo& gameInfo)
    : LoadOrSaveScreen(std::string("Current saves"), false),
      gameInfo_(&gameInfo),
      gameNameTextField_(std::make_shared<components::widgets::UncivTextField>(nameFieldLabelText)) {
    initScreen();
}

SaveGameScreen::SaveGameScreen(std::shared_ptr<logic::GameInfo> gameInfo)
    : LoadOrSaveScreen(std::string("Current saves"), false),
      ownedGameInfo_(std::move(gameInfo)),
      gameInfo_(ownedGameInfo_.get()),
      gameNameTextField_(std::make_shared<components::widgets::UncivTextField>(nameFieldLabelText)) {
    initScreen();
}

void SaveGameScreen::initScreen() {
    errorLabel->setVisible(false);
    errorLabel->setWrap(true);

    setDefaultCloseAction();

    initRightSideTable(*rightSideTable);

    rightSideButton->setText(models::translations::tr(saveButtonText));
    components::input::onActivation(*rightSideButton, [this]() {
        if (game == nullptr || !game->files) {
            return;
        }
        const gdx::FileHandle saveGameFile = game->files->getSave(gameNameTextField_->getText());
        if (saveGameFile.exists()) {
            doubleClickAction(saveGameFile);
        } else {
            saveGame(saveGameFile);
        }
    });
    components::input::keyShortcuts(*rightSideButton).add(components::input::KeyCharAndCode::RETURN);
    components::extensions::enable(*rightSideButton);
}

void SaveGameScreen::initRightSideTable(gdx::Table& table) {
    addGameNameField(table);

    auto copyJsonButton = components::extensions::toTextButton("Copy to clipboard");
    components::input::onActivation(*copyJsonButton, [this]() { copyToClipboardHandler(); });
    const auto ctrlC = components::input::KeyCharAndCode::ctrl('c');
    components::input::keyShortcuts(*copyJsonButton).add(ctrlC);
    components::addTooltip(*copyJsonButton, ctrlC);
    table.add(copyJsonButton).row();

    addSaveToCustomLocation(table);
    table.add(errorLabel).width(stage_->getWidth() / 2.0f).center().row();
    table.row(); // For uniformity with LoadScreen which has a load missing mods button here
    table.add(deleteSaveButton).row();
    table.add(showAutosavesCheckbox).row();
}

void SaveGameScreen::addGameNameField(gdx::Table& table) {
    const auto baseFilter = logic::files::UncivFiles::fileNameTextFieldFilter();
    gameNameTextField_->setTextFieldFilter(
        [baseFilter](const components::widgets::TextFieldWithFixes& field, char ch) {
            return baseFilter(static_cast<const gdx::TextField&>(field), ch);
        });
    gameNameTextField_->setTextFieldListener([this](gdx::TextField& textField, char) {
        enableSaveButton(textField.getText());
    });
    components::input::onChange(*gameNameTextField_, [this](gdx::ChangeEvent*) {
        enableSaveButton(gameNameTextField_->getText());
    });

    std::string currentPlayer;
    int turns = 0;
    if (gameInfo_ != nullptr) {
        currentPlayer = gameInfo_->currentPlayer;
        turns = gameInfo_->turns;
    }
    const std::string rawSaveName =
        "[" + currentPlayer + "] - [" + std::to_string(turns) + "] turns";
    const std::string defaultSaveName =
        models::translations::tr(std::string_view(rawSaveName), true);
    gameNameTextField_->setText(defaultSaveName);
    gameNameTextField_->setSelectionStart(0);
    gameNameTextField_->setCursorPosition(static_cast<int>(defaultSaveName.size()));
    gameNameTextField_->setHasSelection(!defaultSaveName.empty());

    table.add(components::extensions::toLabel(nameFieldLabelText)).row();
    table.add(gameNameTextField_).width(300.0f).row();
}

void SaveGameScreen::enableSaveButton(const std::string& text) {
    components::extensions::setEnabled(*rightSideButton,
                                       logic::files::UncivFiles::isValidFileName(text));
}

void SaveGameScreen::copyToClipboardHandler() {
    std::shared_ptr<std::atomic<bool>> alive = alive_;
    std::shared_ptr<logic::GameInfo> owned = ownedGameInfo_;

    utils::Concurrency::run(
        "Copy game to clipboard", [this, alive, owned](utils::CoroutineScope& scope) {
            // The Gzip rarely leads to ANRs
            try {
                if (gameInfo_ == nullptr) {
                    throw std::runtime_error("GameInfo is null");
                }
                if (!gdx::Gdx::isInitialized()) {
                    throw std::runtime_error("Gdx is not initialized");
                }
                gdx::Gdx::app().getClipboard().setContents(
                    logic::files::UncivFiles::gameInfoToString(*gameInfo_, true));
                utils::launchOnGLThread(scope, [this, alive]() {
                    if (!alive->load()) {
                        return;
                    }
                    showToast("Current game copied to clipboard!");
                });
            } catch (...) {
                std::exception_ptr exPtr = std::current_exception();
                utils::Log::error(saveToClipboardErrorMessage, exPtr);
                utils::launchOnGLThread(scope, [this, alive]() {
                    if (!alive->load()) {
                        return;
                    }
                    showToast(saveToClipboardErrorMessage);
                });
            }
        });
}

void SaveGameScreen::addSaveToCustomLocation(gdx::Table& table) {
    auto saveToCustomLocation = components::extensions::toTextButton(saveToCustomText);
    components::input::onClick(*saveToCustomLocation, [this, saveToCustomLocation]() {
        saveToCustomLocation->setText(models::translations::tr(savingText));
        components::extensions::disable(*saveToCustomLocation);
        errorLabel->setVisible(false);

        const std::string gameName = gameNameTextField_->getText();
        std::shared_ptr<std::atomic<bool>> alive = alive_;
        std::shared_ptr<logic::GameInfo> owned = ownedGameInfo_;

        utils::Concurrency::runOnNonDaemonThreadPool(
            saveToCustomText, [this, alive, owned, gameName, saveToCustomLocation]() {
                if (game == nullptr || !game->files || gameInfo_ == nullptr) {
                    utils::Concurrency::runOnGLThread([alive, saveToCustomLocation]() {
                        if (!alive->load()) {
                            return;
                        }
                        saveToCustomLocation->setText(models::translations::tr(saveToCustomText));
                        components::extensions::enable(*saveToCustomLocation);
                    });
                    return;
                }

                game->files->saveGameToCustomLocation(
                    *gameInfo_,
                    gameName,
                    [this, alive]() {
                        utils::Concurrency::runOnGLThread([this, alive]() {
                            if (!alive->load()) {
                                return;
                            }
                            if (game != nullptr) {
                                game->popScreen();
                            }
                        });
                    },
                    [this, alive, saveToCustomLocation](std::exception_ptr ex) {
                        bool isCancelled = false;
                        if (ex) {
                            try {
                                std::rethrow_exception(ex);
                            } catch (const logic::files::PlatformSaverLoader::Cancelled&) {
                                isCancelled = true;
                            } catch (...) {
                            }
                        }

                        utils::Concurrency::runOnGLThread(
                            [this, alive, ex, isCancelled, saveToCustomLocation]() {
                                if (!alive->load()) {
                                    return;
                                }
                                if (!isCancelled) {
                                    handleException(ex, "Could not save game to custom location!");
                                }
                                saveToCustomLocation->setText(
                                    models::translations::tr(saveToCustomText));
                                components::extensions::enable(*saveToCustomLocation);
                            });
                    });
            });
    });
    table.add(saveToCustomLocation).row();
}

void SaveGameScreen::saveGame(const gdx::FileHandle& saveGameFile) {
    rightSideButton->setText(models::translations::tr(savingText));
    errorLabel->setVisible(false);

    std::shared_ptr<std::atomic<bool>> alive = alive_;
    std::shared_ptr<logic::GameInfo> owned = ownedGameInfo_;

    utils::Concurrency::runOnNonDaemonThreadPool(
        "SaveGame", [this, alive, owned, saveGameFile]() {
            if (game == nullptr || !game->files || gameInfo_ == nullptr) {
                utils::Concurrency::runOnGLThread([this, alive]() {
                    if (!alive->load()) {
                        return;
                    }
                    rightSideButton->setText(models::translations::tr(saveButtonText));
                });
                return;
            }

            game->files->saveGame(
                *gameInfo_,
                saveGameFile,
                [this, alive](std::exception_ptr exception) {
                    utils::Concurrency::runOnGLThread([this, alive, exception]() {
                        if (!alive->load()) {
                            return;
                        }
                        if (exception) {
                            std::optional<gdx::FileHandle> targetFile;
                            if (game != nullptr && game->files) {
                                targetFile = game->files->getSave(gameNameTextField_->getText());
                            }
                            handleException(exception, "Could not save game!", targetFile);
                            rightSideButton->setText(models::translations::tr(saveButtonText));
                        } else if (UncivGame::isCurrentInitialized()) {
                            UncivGame::current().popScreen();
                        } else if (game != nullptr) {
                            game->popScreen();
                        }
                    });
                });
        });
}

void SaveGameScreen::onExistingSaveSelected(const gdx::FileHandle& saveGameFile) {
    gameNameTextField_->setText(saveGameFile.name());
}

void SaveGameScreen::doubleClickAction(const gdx::FileHandle& saveGameFile) {
    openConfirmPopup(
        "Overwrite existing file?",
        "Overwrite",
        [this, saveGameFile]() { saveGame(saveGameFile); });
}

} // namespace unciv::ui::screens::savescreens
