#include "unciv/ui/screens/savescreens/LoadGameScreen.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/files/FileConversions.hpp"
#include "unciv/logic/files/PlatformSaverLoader.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/github/GithubAPI.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/utils/Log.hpp"

#include <cstddef>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::savescreens {

LoadGameScreen::LoadGameScreen()
    : LoadOrSaveScreen(std::nullopt, true),
      copySavedGameToClipboardButton_(getCopyExistingSaveToClipboardButton()) {
    errorLabel->setVisible(false);
    errorLabel->setWrap(true);

    setDefaultCloseAction();
    initRightSideTable(*rightSideTable);

    components::input::onActivation(*rightSideButton, [this]() { onLoadGame(selectedSave); });
    components::input::keyShortcuts(*rightSideButton).add(components::input::KeyCharAndCode::RETURN);
    rightSideButton->setVisible(false);

    const models::skins::SkinStrings& skinStrings = resolveSkinStrings();
    bottomTable->setBackground(skinStrings.getUiBackground(
        "LoadGameScreen/BottomTable", std::nullopt, skinStrings.skinConfig.clearColor));
    topTable->setBackground(skinStrings.getUiBackground(
        "LoadGameScreen/TopTable", std::nullopt, skinStrings.skinConfig.clearColor));
}

void LoadGameScreen::resetWindowState() {
    LoadOrSaveScreen::resetWindowState();
    components::extensions::disable(*copySavedGameToClipboardButton_);
    rightSideButton->setText(models::translations::tr(loadGame));
    components::extensions::disable(*rightSideButton);
}

void LoadGameScreen::onExistingSaveSelected(const gdx::FileHandle& saveGameFile) {
    components::extensions::enable(*copySavedGameToClipboardButton_);
    rightSideButton->setVisible(true);
    rightSideButton->setText(models::translations::tr("Load [" + saveGameFile.name() + "]"));
    components::extensions::enable(*rightSideButton);
}

void LoadGameScreen::doubleClickAction(const gdx::FileHandle& saveGameFile) {
    onLoadGame(saveGameFile);
}

void LoadGameScreen::initRightSideTable(gdx::Table& table) {
    table.add(getLoadFromClipboardButton()).row();
    addLoadFromCustomLocationButton(table);
    table.add(errorLabel).width(stage_->getWidth() / 2.0f).center().row();
    table.add(deleteSaveButton).row();
    table.add(copySavedGameToClipboardButton_).row();
    table.add(showAutosavesCheckbox).row();
}

void LoadGameScreen::onLoadGame(const std::optional<gdx::FileHandle>& saveGameFile) {
    if (!saveGameFile.has_value()) {
        return;
    }
    const gdx::FileHandle file = *saveGameFile;
    auto loadingPopup = std::make_shared<PopupHandle>(openLoadingPopup());
    std::shared_ptr<std::atomic<bool>> alive = alive_;

    utils::Concurrency::run(loadGame, [this, alive, file, loadingPopup](utils::CoroutineScope& scope) {
        try {
            // This is what can lead to ANRs - reading the file and setting the transients,
            // that's why this is in another thread.
            if (game == nullptr || !game->files) {
                throw std::runtime_error("UncivFiles is not initialized");
            }
            auto loadedGame = std::make_shared<logic::GameInfo>(game->files->loadGameFromFile(file));
            game->loadGame(std::move(loadedGame), nullptr, true);
        } catch (const logic::UncivShowableException&) {
            std::exception_ptr exPtr = std::current_exception();
            utils::launchOnGLThread(scope, [this, alive, loadingPopup, exPtr]() {
                if (!alive->load()) {
                    return;
                }
                const auto [message, isUserFixable] = getLoadExceptionMessage(exPtr);
                (void)isUserFixable;
                if (loadingPopup->reuseWith) {
                    loadingPopup->reuseWith(message, true);
                }
                handleLoadGameException(exPtr);
            });
        } catch (...) {
            std::exception_ptr exPtr = std::current_exception();
            utils::launchOnGLThread(scope, [this, alive, loadingPopup, exPtr]() {
                if (!alive->load()) {
                    return;
                }
                if (loadingPopup->close) {
                    loadingPopup->close();
                }
                handleLoadGameException(exPtr);
            });
        }
    });
}

std::shared_ptr<gdx::TextButton> LoadGameScreen::getLoadFromClipboardButton() {
    auto pasteButton = components::extensions::toTextButton(loadFromClipboard);
    components::input::onActivation(*pasteButton, [this, pasteButton]() {
        if (!gdx::Gdx::isInitialized() || !gdx::Gdx::app().getClipboard().hasContents()) {
            return;
        }
        pasteButton->setText(models::translations::tr(Constants::working));
        components::extensions::disable(*pasteButton);
        std::shared_ptr<std::atomic<bool>> alive = alive_;

        utils::Concurrency::run(
            loadFromClipboard, [this, alive, pasteButton](utils::CoroutineScope& scope) {
                try {
                    const std::string clipboardContentsString =
                        gdx::str::trim(gdx::Gdx::app().getClipboard().getContents());
                    auto loadedGame = std::make_shared<logic::GameInfo>(
                        logic::files::UncivFiles::gameInfoFromString(clipboardContentsString));
                    if (game == nullptr) {
                        throw std::runtime_error("UncivGame is not initialized");
                    }
                    game->loadGame(std::move(loadedGame), nullptr, true);
                } catch (...) {
                    std::exception_ptr exPtr = std::current_exception();
                    utils::launchOnGLThread(scope, [this, alive, exPtr]() {
                        if (!alive->load()) {
                            return;
                        }
                        handleLoadGameException(exPtr, "Could not load game from clipboard!");
                    });
                }

                utils::launchOnGLThread(scope, [alive, pasteButton]() {
                    if (!alive->load()) {
                        return;
                    }
                    pasteButton->setText(models::translations::tr(loadFromClipboard));
                    components::extensions::enable(*pasteButton);
                });
            });
    });

    const auto ctrlV = components::input::KeyCharAndCode::ctrl('v');
    components::input::keyShortcuts(*pasteButton).add(ctrlV);
    components::addTooltip(*pasteButton, ctrlV);
    return pasteButton;
}

void LoadGameScreen::addLoadFromCustomLocationButton(gdx::Table& table) {
    auto loadFromCustomLocationButton =
        components::extensions::toTextButton(loadFromCustomLocation);

    components::input::onActivation(*loadFromCustomLocationButton, [this, loadFromCustomLocationButton]() {
        errorLabel->setVisible(false);
        loadFromCustomLocationButton->setText(models::translations::tr(Constants::loading));
        components::extensions::disable(*loadFromCustomLocationButton);

        std::shared_ptr<std::atomic<bool>> alive = alive_;
        auto revertButton = [alive, loadFromCustomLocationButton]() {
            if (!alive->load()) {
                return;
            }
            loadFromCustomLocationButton->setText(
                models::translations::tr(loadFromCustomLocation));
            components::extensions::enable(*loadFromCustomLocationButton);
        };

        utils::Concurrency::run(loadFromCustomLocation, [this, alive, revertButton]() {
            if (game == nullptr || !game->files) {
                utils::Concurrency::runOnGLThread(revertButton);
                return;
            }

            game->files->loadGameFromCustomLocation(
                [this, alive, revertButton](logic::GameInfo loadedGame) {
                    auto sharedGame = std::make_shared<logic::GameInfo>(std::move(loadedGame));
                    utils::Concurrency::run(
                        "LoadGameFromCustomLocation",
                        [this, alive, sharedGame = std::move(sharedGame),
                         revertButton](utils::CoroutineScope& scope) mutable {
                            try {
                                if (game == nullptr) {
                                    throw std::runtime_error("UncivGame is not initialized");
                                }
                                game->loadGame(std::move(sharedGame), nullptr, true);
                            } catch (...) {
                                std::exception_ptr exPtr = std::current_exception();
                                utils::launchOnGLThread(scope, [this, alive, exPtr]() {
                                    if (!alive->load()) {
                                        return;
                                    }
                                    handleLoadGameException(
                                        exPtr, "Could not load game from custom location!");
                                });
                            }
                            utils::launchOnGLThread(scope, [revertButton]() { revertButton(); });
                        });
                },
                [this, alive, revertButton](std::exception_ptr ex) {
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
                        [this, alive, ex, isCancelled, revertButton]() {
                            if (!alive->load()) {
                                return;
                            }
                            if (!isCancelled) {
                                handleLoadGameException(
                                    ex, "Could not load game from custom location!");
                            }
                            revertButton();
                        });
                });
        });
    });

    table.add(loadFromCustomLocationButton).row();
}

std::shared_ptr<gdx::TextButton> LoadGameScreen::getCopyExistingSaveToClipboardButton() {
    auto copyButton = components::extensions::toTextButton(copyExistingSaveToClipboard);
    components::input::onActivation(*copyButton, [this]() {
        if (!selectedSave.has_value()) {
            return;
        }
        const gdx::FileHandle file = *selectedSave;
        std::shared_ptr<std::atomic<bool>> alive = alive_;
        utils::Concurrency::run(
            copyExistingSaveToClipboard, [this, alive, file](utils::CoroutineScope& scope) {
                if (!alive->load()) {
                    return;
                }
                copySaveToClipboard(scope, file);
            });
    });

    components::extensions::disable(*copyButton);
    const auto ctrlC = components::input::KeyCharAndCode::ctrl('c');
    components::input::keyShortcuts(*copyButton).add(ctrlC);
    components::addTooltip(*copyButton, ctrlC);
    return copyButton;
}

void LoadGameScreen::copySaveToClipboard(utils::CoroutineScope& scope,
                                         const gdx::FileHandle& file) {
    std::shared_ptr<std::atomic<bool>> alive = alive_;
    std::string gameText;
    try {
        gameText = file.readString();
    } catch (...) {
        std::exception_ptr exPtr = std::current_exception();
        const auto [errorText, isUserFixable] =
            getLoadExceptionMessage(exPtr, saveToClipboardErrorMessage);
        if (!isUserFixable) {
            utils::Log::error(saveToClipboardErrorMessage, exPtr);
        }
        utils::launchOnGLThread(scope, [this, alive, errorText]() {
            if (!alive->load()) {
                return;
            }
            showToast(errorText);
        });
        return;
    }

    try {
        const std::string clipboardText =
            (!gameText.empty() && gameText[0] == '{')
                ? logic::files::FileConversions::zip(gameText)
                : gameText;
        if (!gdx::Gdx::isInitialized()) {
            throw std::runtime_error("Gdx is not initialized");
        }
        gdx::Gdx::app().getClipboard().setContents(clipboardText);
        const std::string fileName = file.name();
        utils::launchOnGLThread(scope, [this, alive, fileName]() {
            if (!alive->load()) {
                return;
            }
            showToast("'[" + fileName + "]' copied to clipboard!");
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
}

void LoadGameScreen::handleLoadGameException(std::exception_ptr ex,
                                             const std::string& primaryText) {
    const bool isUserFixable = handleException(ex, primaryText);
    if (!isUserFixable) {
        PopupHandle cantLoadGamePopup = openCustomPopup();
        if (cantLoadGamePopup.addGoodSizedLabelRow) {
            cantLoadGamePopup.addGoodSizedLabelRow(
                "It looks like your saved game can't be loaded!");
            cantLoadGamePopup.addGoodSizedLabelRow(
                "If you could copy your game data (\"Copy saved game to clipboard\" - ");
            cantLoadGamePopup.addGoodSizedLabelRow(
                "  paste into an email to yairm210@hotmail.com)");
            cantLoadGamePopup.addGoodSizedLabelRow(
                "I could maybe help you figure out what went wrong, since this isn't supposed to happen!");
        }
        if (cantLoadGamePopup.addCloseButton) {
            cantLoadGamePopup.addCloseButton();
        }
    }

    if (!ex) {
        return;
    }
    try {
        std::rethrow_exception(ex);
    } catch (const logic::MissingModsException& missingModsEx) {
        loadMissingModsAsync(missingModsEx.missingMods);
    } catch (const logic::MissingNationException& missingNationEx) {
        redownloadUnupdatedMods(missingNationEx.modNames);
    } catch (...) {
    }
}

void LoadGameScreen::redownloadUnupdatedMods(const gdx::OrderedSet<std::string>& modNames) {
    descriptionLabel->setText("Downloading unupdated mods...");
    std::shared_ptr<std::atomic<bool>> alive = alive_;

    utils::Concurrency::runOnNonDaemonThreadPool("redownloadUnupdatedMods", [this, alive, modNames]() {
        std::vector<const models::ruleset::Ruleset*> modsToCheck;
        auto& cache = models::ruleset::RulesetCache::instance();
        for (const std::string& modName : modNames) {
            const models::ruleset::Ruleset* rs = cache.get(modName);
            if (rs != nullptr && !rs->nations.empty() && !rs->modOptions.modUrl.empty()) {
                modsToCheck.push_back(rs);
            }
        }

        std::vector<logic::github::GithubAPI::Repo> reposToUpdate;
        for (const models::ruleset::Ruleset* rs : modsToCheck) {
            std::optional<logic::github::GithubAPI::Repo> repo =
                logic::github::GithubAPI::Repo::parseUrl(rs->modOptions.modUrl);
            if (!repo.has_value()) {
                continue;
            }
            if (rs->modOptions.lastUpdated == repo->pushed_at) {
                continue;
            }
            reposToUpdate.push_back(std::move(*repo));
        }

        std::vector<std::string> repoNames;
        repoNames.reserve(reposToUpdate.size());
        for (const auto& repo : reposToUpdate) {
            repoNames.push_back(repo.toString());
        }
        const std::string reposFormatted = "[" + gdx::str::join(repoNames, ", ") + "]";
        const std::size_t totalCount = reposToUpdate.size();

        utils::Concurrency::runOnGLThread([this, alive, reposFormatted, totalCount]() {
            if (!alive->load()) {
                return;
            }
            showToast("Updating mods: " + reposFormatted);
            descriptionLabel->setText(
                "Downloading unupdated mods - 0/" + std::to_string(totalCount));
        });

        for (std::size_t index = 0; index < reposToUpdate.size(); ++index) {
            auto& repo = reposToUpdate[index];
            repo.downloadAndExtract();
            const std::string repoName = repo.name;
            const std::size_t completedCount = index + 1;
            utils::Concurrency::runOnGLThread(
                [this, alive, repoName, completedCount, totalCount]() {
                    if (!alive->load()) {
                        return;
                    }
                    showToast("Downloaded " + repoName);
                    descriptionLabel->setText(
                        "Downloading unupdated mods - " + std::to_string(completedCount) + "/" +
                        std::to_string(totalCount));
                });
        }
    });
}

void LoadGameScreen::loadMissingModsAsync(const std::vector<std::string>& missingMods) {
    const std::string initialText = models::translations::tr(Constants::loading);
    descriptionLabel->setText(initialText);
    std::shared_ptr<std::atomic<bool>> alive = alive_;

    utils::Concurrency::runOnNonDaemonThreadPool(
        downloadMissingMods,
        [this, alive, missingMods, initialText](utils::CoroutineScope& scope) {
            std::string accumulatedText = initialText;
            try {
                loadMissingMods(
                    missingMods,
                    [this, alive, &scope, &accumulatedText](const std::string& modName) {
                        accumulatedText.push_back('\n');
                        accumulatedText.append(
                            models::translations::tr("[" + modName + "] Downloaded!"));
                        const std::string updatedText = accumulatedText;
                        utils::launchOnGLThread(scope, [this, alive, updatedText]() {
                            if (!alive->load()) {
                                return;
                            }
                            descriptionLabel->setText(updatedText);
                        });
                    },
                    [this, alive, &scope]() {
                        utils::launchOnGLThread(scope, [this, alive]() {
                            if (!alive->load()) {
                                return;
                            }
                            models::ruleset::RulesetCache::instance().loadRulesets();
                            errorLabel->setVisible(false);
                            rightSideTable->pack();
                            showToast("Missing mods are downloaded successfully.");
                        });
                    });
            } catch (...) {
                std::exception_ptr exPtr = std::current_exception();
                utils::launchOnGLThread(scope, [this, alive, exPtr]() {
                    if (!alive->load()) {
                        return;
                    }
                    handleLoadGameException(exPtr, "Could not load the missing mods!");
                });
            }

            utils::launchOnGLThread(scope, [this, alive]() {
                if (!alive->load()) {
                    return;
                }
                descriptionLabel->setText("");
            });
        });
}

} // namespace unciv::ui::screens::savescreens
