#include "unciv/ui/screens/multiplayerscreens/MultiplayerHelpers.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/github/Github.hpp"
#include "unciv/logic/github/GithubAPI.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/FormattingExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::ui::screens::multiplayerscreens {

namespace {

std::mutex& multiplayerHelpersHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MultiplayerHelpers::RuntimeHooks& multiplayerHelpersHooksSlot() {
    static MultiplayerHelpers::RuntimeHooks hooks;
    return hooks;
}

std::string buildDefaultLoadExceptionMessage(std::exception_ptr ex,
                                             const std::string& primaryText,
                                             bool& isUserFixable) {
    std::string errorText = models::translations::tr(primaryText);
    errorText.push_back('\n');
    isUserFixable = false;

    if (!ex) {
        errorText += models::translations::tr("Unhandled problem, [Unknown]");
        return errorText;
    }

    try {
        std::rethrow_exception(ex);
    } catch (const logic::UncivShowableException& showable) {
        errorText += showable.getLocalizedMessage();
        isUserFixable = true;
    } catch (const json::SerializationException&) {
        errorText += models::translations::tr("The file data seems to be corrupted.");
        isUserFixable = false;
    } catch (const std::exception& stdEx) {
        const std::string whatText = stdEx.what() != nullptr ? stdEx.what() : "";
        const bool permissionDenied =
            gdx::str::contains(whatText, "Permission denied") ||
            gdx::str::contains(whatText, "Access is denied");
        if (permissionDenied) {
            errorText += models::translations::tr(
                "You do not have sufficient permissions to access the file.");
            isUserFixable = true;
        } else {
            const std::string detail = std::string(typeid(stdEx).name()) + " " + whatText;
            errorText += models::translations::tr("Unhandled problem, [" + detail + "]");
            isUserFixable = false;
        }
    } catch (...) {
        errorText += models::translations::tr("Unhandled problem, [Unknown]");
        isUserFixable = false;
    }

    return errorText;
}

} // namespace

// ============================================================================
// ModalPopup
// ============================================================================

MultiplayerHelpers::ModalPopup::ModalPopup(gdx::Stage& stageToShowOn)
    : stageToShowOn_(stageToShowOn) {
    setName("Popup");
    pad(20.0f);
    defaults().pad(5.0f);
    setBackground(std::make_shared<gdx::ColorDrawable>(gdx::Color(0.08f, 0.12f, 0.22f, 0.96f)));
}

gdx::Cell& MultiplayerHelpers::ModalPopup::addGoodSizedLabel(const std::string& text,
                                                             int size,
                                                             bool hideIcons) {
    auto label = components::extensions::toLabel(
        text, gdx::Color::WHITE, size, gdx::Align::center, hideIcons);
    label->setWrap(true);
    label->setAlignment(gdx::Align::center);
    return add(std::move(label)).width(stageToShowOn_.getWidth() * 0.6f);
}

gdx::Cell& MultiplayerHelpers::ModalPopup::addButton(
    const std::string& text,
    std::function<void()> action,
    const std::optional<gdx::TextButton::TextButtonStyle>& style) {
    auto button = components::extensions::toTextButton(text, style);
    if (action) {
        components::input::onActivation(*button, std::move(action));
    }
    return add(std::move(button));
}

gdx::Cell& MultiplayerHelpers::ModalPopup::addCloseButton(
    std::function<void()> action,
    const std::optional<gdx::TextButton::TextButtonStyle>& style) {
    auto button = components::extensions::toTextButton(Constants::close, style);
    components::input::onActivation(*button, [this, fn = std::move(action)]() {
        if (fn) {
            fn();
        }
        close();
    });
    components::input::keyShortcuts(*button).add(components::input::KeyCharAndCode::BACK);
    return add(std::move(button));
}

void MultiplayerHelpers::ModalPopup::open(bool force) {
    (void)force;
    pack();
    setPosition(
        (stageToShowOn_.getWidth() - getWidth()) * 0.5f,
        (stageToShowOn_.getHeight() - getHeight()) * 0.5f);
    if (getParent() == nullptr) {
        stageToShowOn_.addActor(shared_from_this());
    }
    setVisible(true);
    isOpen_ = true;
}

void MultiplayerHelpers::ModalPopup::close() {
    isOpen_ = false;
    setVisible(false);
    remove();
}

void MultiplayerHelpers::ModalPopup::reuseWith(const std::string& newText, bool withCloseButton) {
    clearChildren();
    addGoodSizedLabel(newText).row();
    if (withCloseButton) {
        addCloseButton();
    }
    pack();
    setPosition(
        (stageToShowOn_.getWidth() - getWidth()) * 0.5f,
        (stageToShowOn_.getHeight() - getHeight()) * 0.5f);
}

// ============================================================================
// RuntimeHooks
// ============================================================================

void MultiplayerHelpers::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(multiplayerHelpersHooksMutex());
    multiplayerHelpersHooksSlot() = std::move(hooks);
}

MultiplayerHelpers::RuntimeHooks MultiplayerHelpers::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(multiplayerHelpersHooksMutex());
    return multiplayerHelpersHooksSlot();
}

void MultiplayerHelpers::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(multiplayerHelpersHooksMutex());
    multiplayerHelpersHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// Core MultiplayerHelpers API
// ============================================================================

gdx::Stage* MultiplayerHelpers::resolveStage(screens::basescreen::BaseScreen* screen) {
    if (screen == nullptr) {
        return nullptr;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getBaseScreenStage) {
        return hooks.getBaseScreenStage(*screen);
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getScreenStage) {
        return gameHooks.getScreenStage(*screen);
    }
    return nullptr;
}

std::pair<std::string, bool> MultiplayerHelpers::getLoadExceptionMessage(
    std::exception_ptr ex,
    const std::string& primaryText) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getLoadExceptionMessage) {
        return hooks.getLoadExceptionMessage(std::move(ex), primaryText);
    }
    bool isUserFixable = false;
    std::string msg = buildDefaultLoadExceptionMessage(std::move(ex), primaryText, isUserFixable);
    return {std::move(msg), isUserFixable};
}

void MultiplayerHelpers::loadMissingMods(
    const std::vector<std::string>& missingMods,
    std::function<void(const std::string&)> onModDownloaded,
    std::function<void()> onCompleted) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.loadMissingMods) {
        hooks.loadMissingMods(missingMods, std::move(onModDownloaded), std::move(onCompleted));
        return;
    }

    // Built-in translation of LoadOrSaveScreen.Helpers.loadMissingMods
    std::unordered_map<std::string, logic::github::GithubAPI::Repo> cachedReposByName;
    if (UncivGame::isCurrentInitialized() && UncivGame::current().isFilesInitialized()) {
        try {
            const nlohmann::json rawCache = UncivGame::current().files->loadModCacheRaw();
            if (rawCache.is_array()) {
                for (const auto& entry : rawCache) {
                    if (entry.is_object() && entry.contains("repo") && entry.at("repo").is_object()) {
                        logic::github::GithubAPI::Repo repo =
                            logic::github::GithubAPI::Repo::fromJson(entry.at("repo"));
                        if (!repo.name.empty()) {
                            std::string repoKey = repo.name;
                            cachedReposByName[std::move(repoKey)] = std::move(repo);
                        }
                    }
                }
            }
        } catch (...) {
            // Fall through to live GitHub query if cache cannot be parsed.
        }
    }

    auto getRepo = [&cachedReposByName](const std::string& repoName)
        -> logic::github::GithubAPI::Repo {
        auto it = cachedReposByName.find(repoName);
        if (it != cachedReposByName.end()) {
            return it->second;
        }

        const auto reposFromGithub =
            logic::github::Github::tryGetGithubReposWithTopic(1, 10, repoName);
        if (!reposFromGithub.has_value()) {
            throw logic::UncivShowableException("Could not download mod list.");
        }
        for (const auto& item : reposFromGithub->items) {
            if (gdx::str::toLower(item.name) == repoName) {
                return item;
            }
        }
        throw logic::UncivShowableException("Could not find a mod named \"[" + repoName + "]\".");
    };

    std::vector<std::string> exceptions;
    for (const std::string& rawModName : missingMods) {
        try {
            const std::string repoName =
                gdx::str::toLower(logic::github::Github::folderNameToRepoName(rawModName));
            logic::github::GithubAPI::Repo repo = getRepo(repoName);
            const auto extracted = repo.downloadAndExtract();
            if (!extracted.has_value()) {
                throw std::runtime_error("Unexpected 404 error");
            }
            if (onModDownloaded) {
                onModDownloaded(repo.name);
            }
        } catch (const std::exception& ex) {
            if (ex.what() != nullptr && ex.what()[0] != '\0') {
                exceptions.emplace_back(ex.what());
            }
        }
    }

    if (!exceptions.empty()) {
        throw logic::UncivShowableException(gdx::str::join(exceptions, "\n"));
    }
    if (onCompleted) {
        onCompleted();
    }
}

void MultiplayerHelpers::loadMultiplayerGame(
    screens::basescreen::BaseScreen* screen,
    const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& selectedGame) {
    loadMultiplayerGame(resolveStage(screen), selectedGame);
}

void MultiplayerHelpers::loadMultiplayerGame(
    gdx::Stage& stage,
    const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& selectedGame) {
    loadMultiplayerGame(&stage, selectedGame);
}

void MultiplayerHelpers::loadMultiplayerGame(
    gdx::Stage* stage,
    const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& selectedGame) {
    if (!selectedGame) {
        return;
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    std::shared_ptr<void> externalPopup;
    std::shared_ptr<ModalPopup> localPopup;

    if (stage != nullptr) {
        if (hooks.openMessagePopup) {
            externalPopup = hooks.openMessagePopup(*stage, "Loading latest game state...");
        } else {
            localPopup = std::make_shared<ModalPopup>(*stage);
            localPopup->addGoodSizedLabel("Loading latest game state...");
            localPopup->open();
        }
    }

    utils::Concurrency::run(
        std::string_view("JoinMultiplayerGame"),
        [selectedGame, externalPopup, localPopup, hooks](utils::CoroutineScope& scope) {
            try {
                if (!UncivGame::isCurrentInitialized() ||
                    !UncivGame::current().isOnlineMultiplayerInitialized()) {
                    throw std::runtime_error("Online multiplayer is not initialized");
                }
                UncivGame::current().onlineMultiplayer->downloadGame(selectedGame);
            } catch (...) {
                const auto [message, isUserFixable] =
                    getLoadExceptionMessage(std::current_exception());
                (void)isUserFixable;
                utils::launchOnGLThread(scope, [externalPopup, localPopup, hooks, message]() {
                    if (externalPopup && hooks.reusePopupWith) {
                        hooks.reusePopupWith(externalPopup, message, true);
                    } else if (localPopup) {
                        localPopup->reuseWith(message, true);
                    }
                });
            }
        });
}

std::string MultiplayerHelpers::buildDescriptionText(
    const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& multiplayerGamePreview) {
    if (!multiplayerGamePreview) {
        return "";
    }
    return buildDescriptionText(*multiplayerGamePreview);
}

std::string MultiplayerHelpers::buildDescriptionText(
    const logic::multiplayer::MultiplayerGamePreview& multiplayerGamePreview) {
    std::string descriptionText;

    if (multiplayerGamePreview.error != nullptr) {
        const auto [message, isUserFixable] =
            getLoadExceptionMessage(multiplayerGamePreview.error, "Error while refreshing:");
        (void)isUserFixable;
        descriptionText += message;
        descriptionText.push_back('\n');
    }

    const gdx::Instant lastUpdate = multiplayerGamePreview.getLastUpdate();
    const gdx::Instant now = std::chrono::system_clock::now();
    const gdx::Duration sinceLastUpdate =
        std::chrono::duration_cast<gdx::Duration>(now - lastUpdate);
    descriptionText += models::translations::tr(
        "Last refresh: [" + components::extensions::formatDurationShort(sinceLastUpdate) + "] ago");
    descriptionText.push_back('\n');

    const std::optional<logic::GameInfoPreview>& previewOpt = multiplayerGamePreview.preview;
    if (previewOpt.has_value() && !previewOpt->currentPlayer.empty()) {
        const logic::GameInfoPreview& preview = *previewOpt;
        const gdx::Instant currentTurnStartTime(
            std::chrono::milliseconds(preview.currentTurnStartTime));
        const logic::civilization::CivilizationInfoPreview& currentPlayer =
            preview.getCurrentPlayerCiv();

        const models::metadata::GameSettings::GameSettingsMultiplayer* mpSettingsPtr =
            UncivGame::isCurrentInitialized() ? &UncivGame::current().settings.multiplayer
                                              : nullptr;
        const std::string ourUserId = mpSettingsPtr != nullptr ? mpSettingsPtr->getUserId() : "";

        // "You", name of friend, or std::nullopt
        std::optional<std::string> playerDescriptor;
        if (currentPlayer.playerId == ourUserId && !ourUserId.empty()) {
            playerDescriptor = "You";
        } else if (mpSettingsPtr != nullptr) {
            for (const auto& friendEntry : mpSettingsPtr->friendList) {
                if (friendEntry.playerID == currentPlayer.playerId) {
                    playerDescriptor = friendEntry.name;
                    break;
                }
            }
        }

        std::string playerText = "{" + preview.currentPlayer + "}";
        if (playerDescriptor.has_value()) {
            playerText += "{ }({" + *playerDescriptor + "})";
        }

        const gdx::Duration currentTurnTime =
            std::chrono::duration_cast<gdx::Duration>(std::chrono::system_clock::now() -
                                                      currentTurnStartTime);
        std::string currentPlayerLine =
            "Current Turn: [" + playerText + "] since [" +
            components::extensions::formatDurationShort(currentTurnTime) + "] ago";

        // Don't show average until we are sure all players have updated to compatible version
        if (currentPlayer.turnsPlayedAsHuman > 0) {
            const gdx::Duration updatedTotalTurnTime =
                std::chrono::duration_cast<gdx::Duration>(
                    std::chrono::seconds(static_cast<std::int64_t>(currentPlayer.totalTurnTimeSeconds))) +
                currentTurnTime;
            // +1 to include current turn and avoid div by 0
            const gdx::Duration averageTurnTime(
                updatedTotalTurnTime.count() /
                (static_cast<std::int64_t>(currentPlayer.turnsPlayedAsHuman) + 1LL));
            currentPlayerLine +=
                " (average: [" + components::extensions::formatDurationShort(averageTurnTime) + "])";
        }
        descriptionText += models::translations::tr(currentPlayerLine);
        descriptionText.push_back('\n');

        const gdx::Duration forceResignDuration = std::chrono::duration_cast<gdx::Duration>(
            std::chrono::minutes(
                static_cast<std::int64_t>(currentPlayer.playerMinutesBeforeForceResign)));
        descriptionText += models::translations::tr(
            "Time to play the turn: [" +
            components::extensions::formatDurationShort(forceResignDuration) + "]");
        descriptionText.push_back('\n');

        std::string playerCivName = "Unknown";
        for (const auto& civ : preview.civilizations) {
            if (civ.playerId == ourUserId && !ourUserId.empty()) {
                playerCivName = civ.civName;
                break;
            }
        }

        descriptionText += models::translations::tr(
            "{" + playerCivName + "}, " + models::translations::tr(preview.difficulty) + ", " +
            std::string(components::fonts::Fonts::turnStr) + std::to_string(preview.turns));
        descriptionText.push_back('\n');

        // Use average turn time data to estimate time until our turn
        auto estimateTimeUntilOurTurn = [&]() -> std::optional<std::string> {
            // Ignore AIs, spectators, and defeated players
            std::vector<const logic::civilization::CivilizationInfoPreview*> players;
            for (const auto& civ : preview.civilizations) {
                if (civ.isAlive.has_value() && *civ.isAlive && civ.isPlayerCivilization() &&
                    civ.civID != Constants::spectator) {
                    players.push_back(&civ);
                }
            }

            int fromIndex = -1;
            int untilIndex = -1;
            for (int i = 0; i < static_cast<int>(players.size()); ++i) {
                if (fromIndex == -1 && players[static_cast<std::size_t>(i)]->civID ==
                                           preview.currentPlayer) {
                    fromIndex = i;
                }
                if (untilIndex == -1 &&
                    players[static_cast<std::size_t>(i)]->civID == playerCivName) {
                    untilIndex = i;
                }
            }

            if (players.size() < 4 ||               // no estimate for small games
                playerCivName == preview.currentPlayer || // no estimate if it's our turn
                fromIndex == -1 ||                  // just in case - should not happen
                untilIndex == -1) {                 // ensure we are alive
                return std::nullopt;
            }

            // How many players left until our turn (Java Math.floorMod)
            const int count = static_cast<int>(players.size());
            const int diff = untilIndex - fromIndex;
            const int numRemainingPlayers = ((diff % count) + count) % count;

            // Don't show time estimate if insufficient data
            for (const auto* player : players) {
                if (player->turnsPlayedAsHuman < 5) {
                    return "There are [" + std::to_string(numRemainingPlayers) +
                           "] players until our turn";
                }
            }

            // List player civs between current player and ourselves, wrapping around if needed
            std::vector<const logic::civilization::CivilizationInfoPreview*> combined;
            combined.reserve(players.size());
            for (int i = fromIndex; i < count; ++i) {
                combined.push_back(players[static_cast<std::size_t>(i)]);
            }
            for (int i = 0; i < untilIndex; ++i) {
                combined.push_back(players[static_cast<std::size_t>(i)]);
            }

            const int takeCount = std::min(numRemainingPlayers, static_cast<int>(combined.size()));
            std::int64_t estimatedSecondsRemaining = 0;
            for (int i = 0; i < takeCount; ++i) {
                const auto* p = combined[static_cast<std::size_t>(i)];
                estimatedSecondsRemaining +=
                    static_cast<std::int64_t>(p->totalTurnTimeSeconds / p->turnsPlayedAsHuman);
            }
            const gdx::Duration timeRemaining =
                std::chrono::duration_cast<gdx::Duration>(
                    std::chrono::seconds(estimatedSecondsRemaining));
            return "There are [" + std::to_string(numRemainingPlayers) +
                   "] players and an estimated [" +
                   components::extensions::formatDurationShort(timeRemaining) + "] until our turn";
        };

        const std::optional<std::string> timeUntilOurTurnText = estimateTimeUntilOurTurn();
        if (timeUntilOurTurnText.has_value()) {
            descriptionText += models::translations::tr(*timeUntilOurTurnText);
            descriptionText.push_back('\n');
        }

        descriptionText +=
            models::translations::tr("{Base ruleset:} " + preview.gameParameters.baseRuleset);
        descriptionText.push_back('\n');

        if (!preview.gameParameters.mods.empty()) {
            descriptionText += models::translations::tr(
                "{Mods:} " + gdx::str::join(preview.gameParameters.mods.toVector(), ", "));
            descriptionText.push_back('\n');
        }
    }

    return models::translations::tr(descriptionText);
}

void MultiplayerHelpers::showDropboxWarning(screens::basescreen::BaseScreen* screen) {
    showDropboxWarning(resolveStage(screen));
}

void MultiplayerHelpers::showDropboxWarning(gdx::Stage& stage) {
    showDropboxWarning(&stage);
}

void MultiplayerHelpers::showDropboxWarning(gdx::Stage* stage) {
    if (!logic::multiplayer::Multiplayer::usesDropbox()) {
        return;
    }
    if (UncivGame::isCurrentInitialized() &&
        UncivGame::current().settings.multiplayer.hideDropboxWarning) {
        return;
    }
    if (stage == nullptr) {
        return;
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showDropboxWarning) {
        hooks.showDropboxWarning(*stage);
        return;
    }

    auto dropboxWarning = std::make_shared<ModalPopup>(*stage);
    dropboxWarning
        ->addGoodSizedLabel(
            "You're currently using the default multiplayer server, which is based on a free "
            "Dropbox account. Because a lot of people use this, it is uncertain if you'll "
            "actually be able to access it consistently. Consider using a custom server instead.")
        .colspan(2)
        .row();
    dropboxWarning
        ->addButton("Open Documentation",
                    []() {
                        gdx::Gdx::net().openURI(std::string(Constants::wikiURL) +
                                                "Other/Multiplayer/#hosting-a-multiplayer-server");
                    })
        .colspan(2)
        .row();

    auto checkBox = components::extensions::toCheckBox("Don't show again");
    dropboxWarning->add(checkBox);
    dropboxWarning->addCloseButton([checkBox]() {
        if (UncivGame::isCurrentInitialized()) {
            UncivGame::current().settings.multiplayer.hideDropboxWarning = checkBox->isChecked();
        }
    });
    dropboxWarning->open();
}

// ============================================================================
// Shared multiplayer popup & stage utilities
// ============================================================================

void MultiplayerHelpers::showToast(gdx::Stage* stage,
                                   const std::string& message,
                                   std::int64_t timeMs) {
    if (stage == nullptr) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showToast) {
        hooks.showToast(*stage, message, timeMs);
        return;
    }

    auto toastTable = std::make_shared<gdx::Table>();
    toastTable->setName("ToastPopup");
    toastTable->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.1f, 0.1f, 0.15f, 0.92f)));
    toastTable->pad(12.0f);

    auto toastLabel = components::extensions::toLabel(
        message, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::center, false);
    toastLabel->setWrap(true);
    toastLabel->setAlignment(gdx::Align::center);
    toastTable->add(std::move(toastLabel)).width(stage->getWidth() * 0.5f);
    toastTable->pack();
    toastTable->setPosition(
        (stage->getWidth() - toastTable->getWidth()) * 0.5f,
        stage->getHeight() - (toastTable->getHeight() + 20.0f));

    const float durationSec = static_cast<float>(std::max<std::int64_t>(100, timeMs)) / 1000.0f;
    toastTable->addAction(gdx::Actions::sequence({
        gdx::Actions::delay(durationSec),
        gdx::Actions::removeActor()
    }));
    stage->addActor(std::move(toastTable));
}

void MultiplayerHelpers::showConfirmPopup(gdx::Stage* stage,
                                          const std::string& question,
                                          const std::string& confirmText,
                                          bool isConfirmPositive,
                                          std::function<void()> action) {
    if (stage == nullptr) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showConfirmPopup) {
        hooks.showConfirmPopup(*stage, question, confirmText, isConfirmPositive, std::move(action));
        return;
    }

    auto popup = std::make_shared<ModalPopup>(*stage);
    popup->addGoodSizedLabel(question).colspan(2).row();
    popup->addCloseButton();

    std::optional<gdx::TextButton::TextButtonStyle> confirmStyle;
    if (!isConfirmPositive) {
        confirmStyle = makeNegativeTextButtonStyle();
    }
    popup->addButton(
        confirmText,
        [popup, fn = std::move(action)]() {
            popup->close();
            if (fn) {
                fn();
            }
        },
        confirmStyle);
    popup->open();
}

void MultiplayerHelpers::showAuthPopup(gdx::Stage* stage,
                                       std::function<void(bool)> authSuccessful,
                                       bool force) {
    if (stage == nullptr) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showAuthPopup) {
        hooks.showAuthPopup(*stage, std::move(authSuccessful), force);
        return;
    }

    auto popup = std::make_shared<ModalPopup>(*stage);
    auto passwordField = std::make_shared<components::widgets::UncivTextField>("Password");
    passwordField->setPasswordMode(true);
    auto authButton = components::extensions::toTextButton("Authenticate");
    const auto negativeStyle = makeNegativeTextButtonStyle();

    auto rebuildComponents = std::make_shared<std::function<void(const std::string&)>>();
    *rebuildComponents =
        [popup, passwordField, authButton, negativeStyle, authSuccessful](
            const std::string& headerLabelText) {
            popup->clearChildren();
            popup->addGoodSizedLabel(headerLabelText).colspan(2).row();
            popup->add(passwordField).colspan(2).growX().pad(16.0f, 0.0f, 16.0f, 0.0f).row();
            popup
                ->addCloseButton(
                    [authSuccessful]() {
                        if (authSuccessful) {
                            authSuccessful(false);
                        }
                    },
                    negativeStyle)
                .growX()
                .padRight(8.0f);
            popup->add(authButton).growX().padLeft(8.0f);
            popup->pack();
            popup->setPosition(
                (popup->getStageToShowOn().getWidth() - popup->getWidth()) * 0.5f,
                (popup->getStageToShowOn().getHeight() - popup->getHeight()) * 0.5f);
        };

    components::input::onClick(
        *authButton,
        [popup, passwordField, authSuccessful, rebuildComponents]() {
            const std::string password = passwordField->getText();
            utils::Concurrency::run([popup, password, authSuccessful, rebuildComponents]() {
                try {
                    if (!UncivGame::isCurrentInitialized() ||
                        !UncivGame::current().isOnlineMultiplayerInitialized()) {
                        throw std::runtime_error("Online multiplayer is not initialized");
                    }
                    UncivGame::current().onlineMultiplayer->multiplayerServer.authenticate(password);
                    utils::Concurrency::runOnGLThread([popup, authSuccessful]() {
                        if (authSuccessful) {
                            authSuccessful(true);
                        }
                        popup->close();
                    });
                } catch (...) {
                    utils::Concurrency::runOnGLThread([rebuildComponents]() {
                        (*rebuildComponents)("Authentication failed");
                    });
                }
            });
        });

    (*rebuildComponents)("Please enter your server password");
    popup->open(force);
}

gdx::TextButton::TextButtonStyle MultiplayerHelpers::makeNegativeTextButtonStyle(
    const gdx::Skin* skin) {
    gdx::TextButton::TextButtonStyle style;
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getDefaultTextButtonStyle) {
        style = extHooks.getDefaultTextButtonStyle();
    }
    if (skin != nullptr && skin->defaultFont) {
        style.font = skin->defaultFont;
    }
    style.up = std::make_shared<gdx::ColorDrawable>(gdx::Color(0.55f, 0.14f, 0.14f, 1.0f));
    style.down = std::make_shared<gdx::ColorDrawable>(gdx::Color(0.42f, 0.10f, 0.10f, 1.0f));
    style.over = std::make_shared<gdx::ColorDrawable>(gdx::Color(0.65f, 0.18f, 0.18f, 1.0f));
    style.fontColor = gdx::Color::WHITE;
    return style;
}

std::shared_ptr<gdx::Stage> MultiplayerHelpers::createScreenStage() {
    float virtualHeight = 600.0f;
    if (UncivGame::isCurrentInitialized()) {
        virtualHeight = models::metadata::GameSettings::screenSizeGetHeight(
            UncivGame::current().settings.screenSize);
    }
    if (virtualHeight <= 0.0f) {
        virtualHeight = 600.0f;
    }

    auto viewport = std::make_shared<gdx::ExtendViewport>(virtualHeight, virtualHeight);
    if (gdx::Gdx::isInitialized()) {
        const int screenW = std::max(1, gdx::Gdx::graphics().getWidth());
        const int screenH = std::max(1, gdx::Gdx::graphics().getHeight());
        viewport->update(screenW, screenH, true);
    }
    return std::make_shared<gdx::Stage>(std::move(viewport));
}

} // namespace unciv::ui::screens::multiplayerscreens
