#include "unciv/logic/multiplayer/Multiplayer.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/multiplayer/apiv2/ApiV2.hpp"
#include "unciv/logic/multiplayer/storage/ApiV2FileStorageEmulator.hpp"
#include "unciv/logic/multiplayer/storage/FileStorage.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <utility>

namespace unciv::logic::multiplayer {

namespace {

/**
 * How often files can be checked for new multiplayer games (in case the user modified
 * the filesystem directly). Checks within this period do nothing.
 */
const gdx::Duration kFileUpdateThrottlePeriod =
    std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(60));

const gdx::Duration kInactiveGameThreshold =
    std::chrono::duration_cast<gdx::Duration>(std::chrono::hours(24 * 14));

std::mutex& multiplayerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Multiplayer::RuntimeHooks& multiplayerHooksSlot() {
    static Multiplayer::RuntimeHooks hooks;
    return hooks;
}

std::string extractExceptionMessage(std::exception_ptr ex) {
    if (!ex) {
        return {};
    }
    try {
        std::rethrow_exception(ex);
    } catch (const std::exception& e) {
        return e.what() ? std::string(e.what()) : std::string();
    } catch (...) {
        return "Unknown error";
    }
}

bool containsGame(const std::vector<std::shared_ptr<MultiplayerGamePreview>>& list,
                  const std::shared_ptr<MultiplayerGamePreview>& target) {
    if (!target) {
        return false;
    }
    return std::any_of(list.begin(), list.end(),
                       [&target](const std::shared_ptr<MultiplayerGamePreview>& item) {
                           return item && (item == target || *item == *target);
                       });
}

} // namespace

// ============================================================================
// Multiplayer lifecycle & background updater
// ============================================================================

Multiplayer::Multiplayer(bool startUpdater)
    : updaterState_(std::make_shared<UpdaterState>()) {
    const bool supportsOnline =
        UncivGame::isCurrentInitialized() && UncivGame::current().supportsOnlineMultiplayer();

    if (startUpdater && supportsOnline && !utils::Concurrency::isSingleThreadedPlatform()) {
        std::shared_ptr<UpdaterState> state = updaterState_;
        multiplayerGameUpdater =
            utils::CoroutineScope(utils::Dispatcher::DAEMON())
                .launchCrashHandling(
                    utils::CoroutineContext(utils::Dispatcher::DAEMON()),
                    std::optional<std::string_view>("MultiplayerGameUpdater"),
                    [this, state](utils::CoroutineScope& scope) {
                        while (true) {
                            {
                                std::unique_lock<std::mutex> lock(state->mutex);
                                state->cv.wait_for(
                                    lock, std::chrono::milliseconds(500), [&state, &scope]() {
                                        return state->stop || !scope.isActive();
                                    });
                                if (state->stop || !scope.isActive()) {
                                    return;
                                }
                            }
                            runUpdaterTick();
                        }
                    });
        multiplayerGameUpdater.invokeOnCompletion(
            [state](std::optional<utils::CancellationException>) {
                {
                    std::lock_guard<std::mutex> lock(state->mutex);
                    state->stop = true;
                }
                state->cv.notify_all();
            });
    } else {
        multiplayerGameUpdater = utils::Job::create();
        multiplayerGameUpdater.cancel();
    }
}

Multiplayer::~Multiplayer() {
    if (updaterState_) {
        {
            std::lock_guard<std::mutex> lock(updaterState_->mutex);
            updaterState_->stop = true;
        }
        updaterState_->cv.notify_all();
    }
    if (multiplayerGameUpdater.isValid()) {
        multiplayerGameUpdater.cancel();
        if (!multiplayerGameUpdater.isCompleted()) {
            multiplayerGameUpdater.join();
        }
    }
}

gdx::OrderedSet<std::shared_ptr<MultiplayerGamePreview>> Multiplayer::games() const {
    gdx::OrderedSet<std::shared_ptr<MultiplayerGamePreview>> result;
    for (const auto& game : multiplayerFiles.snapshotSavedGames()) {
        result.insert(game);
    }
    return result;
}

void Multiplayer::runUpdaterTick() {
    if (!UncivGame::isCurrentInitialized()) {
        return;
    }

    models::metadata::GameSettings::GameSettingsMultiplayer multiplayerSettings;
    try {
        multiplayerSettings = UncivGame::current().settings.multiplayer;
    } catch (const std::exception&) {
        return;
    }

    const std::shared_ptr<MultiplayerGamePreview> currentGame = getCurrentGame();
    const std::optional<GameInfoPreview> preview =
        currentGame ? currentGame->preview : std::nullopt;
    if (currentGame != nullptr &&
        (usesCustomServer() || !preview.has_value() || !isUsersTurn(*preview))) {
        throttle(
            lastCurGameRefresh_,
            multiplayerSettings.currentGameRefreshDelay,
            []() {},
            [](std::exception_ptr) {},
            [currentGame]() { currentGame->requestUpdate(); });
    }

    std::vector<std::shared_ptr<MultiplayerGamePreview>> doNotUpdate;
    if (currentGame != nullptr) {
        doNotUpdate.push_back(currentGame);
    }
    throttle(
        lastAllGamesRefresh_,
        multiplayerSettings.allGameRefreshDelay,
        []() {},
        [](std::exception_ptr) {},
        [this, doNotUpdate]() { requestUpdate(false, doNotUpdate); });
}

std::shared_ptr<MultiplayerGamePreview> Multiplayer::getCurrentGame() const {
    if (!UncivGame::isCurrentInitialized()) {
        return nullptr;
    }
    const std::shared_ptr<GameInfo> gameInfo = UncivGame::current().gameInfo;
    if (gameInfo != nullptr && gameInfo->gameParameters.isOnlineMultiplayer) {
        return multiplayerFiles.getGameByGameId(gameInfo->gameId);
    }
    return nullptr;
}

// ============================================================================
// Core multiplayer operations
// ============================================================================

void Multiplayer::requestUpdate(
    bool forceUpdate,
    const std::vector<std::shared_ptr<MultiplayerGamePreview>>& doNotUpdate) {
    const gdx::Duration fileThrottleInterval =
        forceUpdate ? gdx::Duration(0) : kFileUpdateThrottlePeriod;
    throttle(
        lastFileUpdate_,
        fileThrottleInterval,
        []() {},
        [](std::exception_ptr) {},
        [this]() { multiplayerFiles.updateSavesFromFiles(); });

    const gdx::Instant now = std::chrono::system_clock::now();
    for (const auto& game : multiplayerFiles.snapshotSavedGames()) {
        if (!game || containsGame(doNotUpdate, game)) {
            continue;
        }
        // Any games that have not been updated in 2 weeks are inactive; skip polling them.
        const gdx::Instant lastMod(std::chrono::milliseconds(game->fileHandle.lastModified()));
        if ((now - lastMod) > kInactiveGameThreshold) {
            continue;
        }
        // Do not spawn one thread per game to avoid memory spikes when many games exist.
        game->requestUpdate(forceUpdate);
    }
}

void Multiplayer::createGame(GameInfo& newGame) {
    multiplayerServer.uploadGame(newGame, true);
    multiplayerFiles.addGame(newGame);
}

void Multiplayer::addGame(const std::string& gameId, const std::optional<std::string>& gameName) {
    const std::string saveFileName =
        (!gameName.has_value() || gdx::str::isBlank(*gameName)) ? gameId : *gameName;
    GameInfoPreview gamePreview;
    try {
        gamePreview = multiplayerServer.tryDownloadGamePreview(gameId);
    } catch (const storage::MultiplayerFileNotFoundException&) {
        // Legacy Dropbox game without a separate preview file; fall back to full GameInfo.
        gamePreview = multiplayerServer.tryDownloadGame(gameId).asPreview();
    }
    multiplayerFiles.addGame(gamePreview, saveFileName);
}

std::string Multiplayer::resignPlayer(MultiplayerGamePreview& game,
                                      const std::string& playerCivName,
                                      const std::string& responsibleCivNameOrPlayerId) {
    if (!game.preview.has_value()) {
        if (game.error) {
            std::rethrow_exception(game.error);
        }
        throw std::runtime_error("Multiplayer game preview is missing");
    }
    const GameInfoPreview preview = *game.preview;

    // Download the latest game state before modifying it.
    GameInfo gameInfo = multiplayerServer.tryDownloadGame(preview.gameId);

    if (gameInfo.currentPlayer != preview.currentPlayer) {
        game.updatePreview(gameInfo.asPreview());
        return "Game was out of sync with server - updated";
    }

    civilization::Civilization& playerCiv = gameInfo.getCivilization(playerCivName);

    // Convert civilization to AI control.
    playerCiv.playerType = civilization::PlayerType::AI;
    playerCiv.playerId = "";
    playerCiv.turnsPlayedAsHuman = 0;
    playerCiv.totalTurnTimeSeconds = 0;

    // Advance turn immediately if the resigned player is currently active.
    if (gameInfo.currentPlayer == playerCivName) {
        gameInfo.nextTurn();
    }

    // Add notification to every civ (AI players are skipped internally by addNotification).
    const std::string notificationText =
        (responsibleCivNameOrPlayerId == playerCivName || responsibleCivNameOrPlayerId.empty())
            ? ("[" + playerCivName + "] resigned and is now controlled by AI")
            : ("[" + playerCivName + "] was forcibly resigned by [" +
               responsibleCivNameOrPlayerId + "] and is now controlled by AI");

    for (const auto& civ : gameInfo.civilizations) {
        if (civ) {
            civ->addNotification(notificationText,
                                 civilization::NotificationCategory::General,
                                 {playerCivName});
        }
    }

    multiplayerServer.uploadGame(gameInfo, true);
    game.updatePreview(gameInfo.asPreview());
    return "";
}

std::string Multiplayer::resignPlayer(const std::shared_ptr<MultiplayerGamePreview>& game,
                                      const std::string& playerCivName,
                                      const std::string& responsibleCivNameOrPlayerId) {
    if (!game) {
        throw std::invalid_argument("Multiplayer::resignPlayer called with null game");
    }
    return resignPlayer(*game, playerCivName, responsibleCivNameOrPlayerId);
}

std::optional<std::string> Multiplayer::skipCurrentPlayerTurn(
    MultiplayerGamePreview& game,
    const std::string& playerCivName,
    const std::string& responsibleCivNameOrPlayerId) {
    if (!game.preview.has_value()) {
        return extractExceptionMessage(game.error);
    }
    const GameInfoPreview preview = *game.preview;

    // Download to work with the latest game state.
    GameInfo gameInfo;
    try {
        gameInfo = multiplayerServer.tryDownloadGame(preview.gameId);
    } catch (const std::exception& ex) {
        return ex.what() ? std::string(ex.what()) : std::string();
    }

    if (gameInfo.currentPlayer != preview.currentPlayer) {
        game.updatePreview(gameInfo.asPreview());
        return std::string("The game was out of sync with the server");
    }

    if (gameInfo.currentPlayer != playerCivName) {
        return "Could not skip turn - current player is [" + gameInfo.currentPlayer +
               "], not [" + playerCivName + "]";
    }

    civilization::Civilization& playerCiv = gameInfo.getCurrentPlayerCivilization();
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.automateCivMoves) {
        hooks.automateCivMoves(playerCiv, false);
    }
    gameInfo.nextTurn();

    const std::string notificationText =
        (responsibleCivNameOrPlayerId == playerCivName || responsibleCivNameOrPlayerId.empty())
            ? ("[" + playerCivName + "] skipped their own turn")
            : ("[" + playerCivName + "]'s turn was skipped by [" +
               responsibleCivNameOrPlayerId + "]");

    for (const auto& civ : gameInfo.civilizations) {
        if (civ) {
            civ->addNotification(notificationText,
                                 civilization::NotificationCategory::General,
                                 {playerCiv.civName});
        }
    }

    multiplayerServer.uploadGame(gameInfo, true);
    game.updatePreview(gameInfo.asPreview());
    return std::nullopt;
}

std::optional<std::string> Multiplayer::skipCurrentPlayerTurn(
    const std::shared_ptr<MultiplayerGamePreview>& game,
    const std::string& playerCivName,
    const std::string& responsibleCivNameOrPlayerId) {
    if (!game) {
        return std::string("Multiplayer game preview is null");
    }
    return skipCurrentPlayerTurn(*game, playerCivName, responsibleCivNameOrPlayerId);
}

void Multiplayer::downloadGame(MultiplayerGamePreview& game) {
    if (!game.preview.has_value()) {
        if (game.error) {
            std::rethrow_exception(game.error);
        }
        throw std::runtime_error("Multiplayer game preview is missing");
    }
    downloadGame(game.preview->gameId);
}

void Multiplayer::downloadGame(const std::shared_ptr<MultiplayerGamePreview>& game) {
    if (!game) {
        throw std::invalid_argument("Multiplayer::downloadGame called with null game");
    }
    downloadGame(*game);
}

void Multiplayer::downloadGame(const std::string& gameId) {
    auto gameInfo = std::make_shared<GameInfo>(multiplayerServer.downloadGame(gameId));
    const GameInfoPreview preview = gameInfo->asPreview();
    const std::shared_ptr<MultiplayerGamePreview> onlineGame =
        multiplayerFiles.getGameByGameId(gameId);
    const std::optional<GameInfoPreview> onlinePreview =
        onlineGame ? onlineGame->preview : std::nullopt;
    if (onlineGame == nullptr) {
        createGame(*gameInfo);
    } else if (onlinePreview.has_value() && hasNewerGameState(preview, *onlinePreview)) {
        onlineGame->updatePreview(preview);
    }
    loadGameIntoApp(std::move(gameInfo));
}

void Multiplayer::downloadGame(std::shared_ptr<GameInfo> gameInfo) {
    if (!gameInfo) {
        throw std::invalid_argument("Multiplayer::downloadGame called with null GameInfo");
    }
    const std::string gameId = gameInfo->gameId;
    const GameInfoPreview preview = multiplayerServer.tryDownloadGamePreview(gameId);
    if (hasLatestGameState(*gameInfo, preview)) {
        gameInfo->isUpToDate = true;
        loadGameIntoApp(std::move(gameInfo));
    } else {
        downloadGame(gameId);
    }
}

void Multiplayer::downloadGame(GameInfo& gameInfo) {
    const std::string gameId = gameInfo.gameId;
    const GameInfoPreview preview = multiplayerServer.tryDownloadGamePreview(gameId);
    if (hasLatestGameState(gameInfo, preview)) {
        gameInfo.isUpToDate = true;
        loadGameIntoApp(std::make_shared<GameInfo>(gameInfo));
    } else {
        downloadGame(gameId);
    }
}

void Multiplayer::updateGame(GameInfo& gameInfo) {
    utils::debug("Updating remote game %s", gameInfo.gameId);
    multiplayerServer.uploadGame(gameInfo, true);
    const std::shared_ptr<MultiplayerGamePreview> game =
        multiplayerFiles.getGameByGameId(gameInfo.gameId);
    utils::debug("Existing OnlineMultiplayerGame: %s",
                 game ? game->name : std::string("null"));
    if (game == nullptr) {
        multiplayerFiles.addGame(gameInfo);
    } else {
        game->updatePreview(gameInfo.asPreview());
    }
}

bool Multiplayer::hasLatestGameState(const GameInfo& gameInfo,
                                     const GameInfoPreview& preview) const {
    return gameInfo.currentPlayer == preview.currentPlayer && gameInfo.turns == preview.turns;
}

bool Multiplayer::hasNewerGameState(const GameInfoPreview& preview1,
                                    const GameInfoPreview& preview2) const noexcept {
    return preview1.turns > preview2.turns ||
           (preview1.turns == preview2.turns && preview1.currentPlayer != preview2.currentPlayer);
}

void Multiplayer::loadGameIntoApp(std::shared_ptr<GameInfo> gameInfo) const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.loadGame) {
        hooks.loadGame(std::move(gameInfo));
        return;
    }
    UncivGame::current().loadGame(std::move(gameInfo));
}

bool Multiplayer::usesCustomServer() {
    if (!UncivGame::isCurrentInitialized()) {
        return true;
    }
    return UncivGame::current().settings.multiplayer.getServer() !=
           Constants::dropboxMultiplayerServer;
}

bool Multiplayer::usesDropbox() {
    return !usesCustomServer();
}

void Multiplayer::registerRuntimeHooks() {
    UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (!gameHooks.createMultiplayer) {
        gameHooks.createMultiplayer = []() {
            return std::make_shared<Multiplayer>();
        };
    }
    if (!gameHooks.checkMultiplayerServerStatus) {
        gameHooks.checkMultiplayerServerStatus = [](Multiplayer& mp) {
            mp.multiplayerServer.checkServerStatus();
        };
    }
    if (!gameHooks.downloadMultiplayerGame) {
        gameHooks.downloadMultiplayerGame = [](Multiplayer& mp, const std::string& gameId) {
            mp.downloadGame(gameId);
        };
    }
    if (!gameHooks.cancelMultiplayerGameUpdater) {
        gameHooks.cancelMultiplayerGameUpdater = [](Multiplayer& mp) {
            mp.multiplayerGameUpdater.cancel();
        };
    }
    UncivGame::setRuntimeHooks(std::move(gameHooks));

    apiv2::ApiV2::RuntimeHooks apiV2Hooks = apiv2::ApiV2::getRuntimeHooks();
    if (!apiV2Hooks.onInitialized) {
        apiV2Hooks.onInitialized = [](apiv2::ApiV2& api) {
            storage::ApiV2FileStorageWrapper::storage =
                std::make_shared<storage::ApiV2FileStorageEmulator>(&api);
        };
    }
    if (!apiV2Hooks.throwFileNotFound) {
        apiV2Hooks.throwFileNotFound = []() {
            throw storage::MultiplayerFileNotFoundException(nullptr);
        };
    }
    if (!apiV2Hooks.getMultiplayerServerUrl) {
        apiV2Hooks.getMultiplayerServerUrl = []() -> std::string {
            if (UncivGame::isCurrentInitialized() && UncivGame::current().onlineMultiplayer) {
                return UncivGame::current().onlineMultiplayer->multiplayerServer.getServerUrl();
            }
            return UncivGame::current().settings.multiplayer.getServer();
        };
    }
    apiv2::ApiV2::setRuntimeHooks(std::move(apiV2Hooks));
}

void Multiplayer::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(multiplayerHooksMutex());
    multiplayerHooksSlot() = std::move(hooks);
}

Multiplayer::RuntimeHooks Multiplayer::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(multiplayerHooksMutex());
    return multiplayerHooksSlot();
}

void Multiplayer::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(multiplayerHooksMutex());
    multiplayerHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// Top-level helpers
// ============================================================================

bool isUsersTurn(const GameInfoPreview& preview) {
    return preview.getCivilization(preview.currentPlayer).playerId ==
           UncivGame::current().settings.multiplayer.getUserId();
}

bool isUsersTurn(const GameInfo& gameInfo) {
    return !gameInfo.currentPlayer.empty() &&
           gameInfo.getCivilization(gameInfo.currentPlayer).playerId ==
               UncivGame::current().settings.multiplayer.getUserId();
}

} // namespace unciv::logic::multiplayer
