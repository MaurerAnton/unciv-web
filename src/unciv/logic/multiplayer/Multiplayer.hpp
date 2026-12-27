#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/multiplayer/MultiplayerFiles.hpp"
#include "unciv/logic/multiplayer/MultiplayerGamePreview.hpp"
#include "unciv/logic/multiplayer/storage/MultiplayerServer.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <chrono>
#include <condition_variable>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace unciv::logic::multiplayer {

/**
 * Provides online multiplayer functionality coordinating local files ([multiplayerFiles])
 * and remote server operations ([multiplayerServer]).
 *
 * Mirrors `com.unciv.logic.multiplayer.Multiplayer` 1:1.
 */
class Multiplayer {
public:
    /**
     * Runtime hooks decoupling `Multiplayer` from not-yet-translated modules
     * (`NextTurnAutomation`) and optional test overrides for `UncivGame::loadGame`.
     */
    struct RuntimeHooks {
        /** Mirrors `NextTurnAutomation.automateCivMoves(civInfo, tradeAndChangeState)`. */
        std::function<void(civilization::Civilization& civInfo, bool tradeAndChangeState)>
            automateCivMoves;

        /** Optional override for `UncivGame::current().loadGame(gameInfo)`. */
        std::function<void(std::shared_ptr<GameInfo> gameInfo)> loadGame;
    };

    /** Handles SERVER DATA only. */
    storage::MultiplayerServer multiplayerServer;
    /** Handles LOCAL FILES only. */
    MultiplayerFiles multiplayerFiles;
    /** Background periodic updater job (cancelled on unsupported platforms or shutdown). */
    utils::Job multiplayerGameUpdater;

    /**
     * Constructs the multiplayer controller and starts [multiplayerGameUpdater] when
     * [startUpdater] is true, `UncivGame::current().supportsOnlineMultiplayer()` is true,
     * and the platform supports background threads.
     */
    explicit Multiplayer(bool startUpdater = true);
    ~Multiplayer();

    Multiplayer(const Multiplayer&) = delete;
    Multiplayer& operator=(const Multiplayer&) = delete;
    Multiplayer(Multiplayer&&) = delete;
    Multiplayer& operator=(Multiplayer&&) = delete;

    /** Returns the set of all tracked local multiplayer game previews. */
    gdx::OrderedSet<std::shared_ptr<MultiplayerGamePreview>> games() const;

    /** Executes one iteration of the periodic background refresh logic. */
    void runUpdaterTick();

    /**
     * Requests an update of all multiplayer game states with automatic throttling
     * unless [forceUpdate] is true.
     *
     * Fires `MultiplayerGameUpdateStarted`, `MultiplayerGameUpdated`,
     * `MultiplayerGameUpdateUnchanged`, and `MultiplayerGameUpdateFailed`.
     */
    void requestUpdate(
        bool forceUpdate = false,
        const std::vector<std::shared_ptr<MultiplayerGamePreview>>& doNotUpdate = {});

    /**
     * Uploads [newGame] with preview and records it locally.
     * @throws storage::FileStorageRateLimitReached if rate-limited
     */
    void createGame(GameInfo& newGame);

    /**
     * Downloads a preview (falling back to full game if preview is absent) and registers
     * the game locally under [gameName] (or [gameId] if [gameName] is null/blank).
     * @throws storage::FileStorageRateLimitReached if rate-limited
     * @throws storage::MultiplayerFileNotFoundException if not found
     */
    void addGame(const std::string& gameId,
                 const std::optional<std::string>& gameName = std::nullopt);

    /**
     * Resigns [playerCivName] from [game], turning them into AI, advancing the turn if it was
     * their turn, notifying all civs, uploading the updated game, and updating the local preview.
     *
     * @return Empty string on success, or an error/sync message if the game was out of sync.
     * @throws storage::FileStorageRateLimitReached
     * @throws storage::MultiplayerFileNotFoundException
     * @throws storage::MultiplayerAuthException
     */
    std::string resignPlayer(MultiplayerGamePreview& game,
                             const std::string& playerCivName,
                             const std::string& responsibleCivNameOrPlayerId);
    std::string resignPlayer(const std::shared_ptr<MultiplayerGamePreview>& game,
                             const std::string& playerCivName,
                             const std::string& responsibleCivNameOrPlayerId);

    /**
     * Skips [playerCivName]'s turn in [game] by automating their moves, advancing the turn,
     * notifying all civs, uploading the updated game, and updating the local preview.
     *
     * @return `std::nullopt` on success, or an error string if the skip failed.
     */
    std::optional<std::string> skipCurrentPlayerTurn(
        MultiplayerGamePreview& game,
        const std::string& playerCivName,
        const std::string& responsibleCivNameOrPlayerId);
    std::optional<std::string> skipCurrentPlayerTurn(
        const std::shared_ptr<MultiplayerGamePreview>& game,
        const std::string& playerCivName,
        const std::string& responsibleCivNameOrPlayerId);

    /**
     * Downloads [game] from the server and loads it into `UncivGame`.
     * @throws storage::FileStorageRateLimitReached
     * @throws storage::MultiplayerFileNotFoundException
     */
    void downloadGame(MultiplayerGamePreview& game);
    void downloadGame(const std::shared_ptr<MultiplayerGamePreview>& game);

    /**
     * Downloads the game with [gameId], updates local preview state, and loads it.
     * @throws storage::FileStorageRateLimitReached
     * @throws storage::MultiplayerFileNotFoundException
     */
    void downloadGame(const std::string& gameId);

    /**
     * Checks whether [gameInfo] already has the latest state on the server and loads it directly,
     * otherwise downloads the latest version from the server.
     */
    void downloadGame(std::shared_ptr<GameInfo> gameInfo);
    void downloadGame(GameInfo& gameInfo);

    /**
     * Uploads [gameInfo] to the server and creates or refreshes the local preview entry.
     * @throws storage::FileStorageRateLimitReached
     * @throws storage::MultiplayerFileNotFoundException
     * @throws storage::MultiplayerAuthException
     */
    void updateGame(GameInfo& gameInfo);

    /** Checks if [gameInfo] and [preview] represent the exact same turn and current player. */
    bool hasLatestGameState(const GameInfo& gameInfo, const GameInfoPreview& preview) const;

    static bool usesCustomServer();
    static bool usesDropbox();

    /** Wires `UncivGame::RuntimeHooks` multiplayer callbacks to `Multiplayer` (idempotent). */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct UpdaterState {
        std::mutex mutex;
        std::condition_variable cv;
        bool stop = false;
    };

    std::shared_ptr<MultiplayerGamePreview> getCurrentGame() const;
    bool hasNewerGameState(const GameInfoPreview& preview1,
                           const GameInfoPreview& preview2) const noexcept;
    void loadGameIntoApp(std::shared_ptr<GameInfo> gameInfo) const;

    AtomicOptionalInstant lastFileUpdate_;
    AtomicOptionalInstant lastAllGamesRefresh_;
    AtomicOptionalInstant lastCurGameRefresh_;
    std::shared_ptr<UpdaterState> updaterState_;
};

/**
 * Attempts to execute [action], updating [lastSuccessfulExecution] via CAS only if no other
 * thread updated it concurrently and [action] did not throw an exception.
 *
 * Mirrors top-level `attemptAction` in `Multiplayer.kt` 1:1.
 */
template <typename OnNoExecution, typename OnFailed, typename Action>
auto attemptAction(AtomicOptionalInstant& lastSuccessfulExecution,
                   OnNoExecution&& onNoExecution,
                   OnFailed&& onFailed,
                   Action&& action) {
    const std::optional<gdx::Instant> lastExecution = lastSuccessfulExecution.get();
    const gdx::Instant now = std::chrono::system_clock::now();
    if (lastSuccessfulExecution.compareAndSet(lastExecution, now)) {
        try {
            return action();
        } catch (...) {
            lastSuccessfulExecution.compareAndSet(now, lastExecution);
            return onFailed(std::current_exception());
        }
    }
    return onNoExecution();
}

/** Overload with default `onFailed` that rethrows the caught exception. */
template <typename OnNoExecution, typename Action>
auto attemptAction(AtomicOptionalInstant& lastSuccessfulExecution,
                   OnNoExecution&& onNoExecution,
                   Action&& action) {
    using Result = std::invoke_result_t<Action&>;
    return attemptAction(
        lastSuccessfulExecution,
        std::forward<OnNoExecution>(onNoExecution),
        [](std::exception_ptr ex) -> Result { std::rethrow_exception(ex); },
        std::forward<Action>(action));
}

/**
 * Invokes [action] when [lastSuccessfulExecution] is older than [throttleInterval]
 * (or unset), updating [lastSuccessfulExecution] to `now` if [action] does not throw.
 *
 * Mirrors top-level `throttle` in `Multiplayer.kt` 1:1.
 */
template <typename OnNoExecution, typename OnFailed, typename Action>
auto throttle(AtomicOptionalInstant& lastSuccessfulExecution,
              gdx::Duration throttleInterval,
              OnNoExecution&& onNoExecution,
              OnFailed&& onFailed,
              Action&& action) {
    const std::optional<gdx::Instant> lastExecution = lastSuccessfulExecution.get();
    const gdx::Instant now = std::chrono::system_clock::now();
    const bool shouldRunAction =
        !lastExecution.has_value() || ((now - *lastExecution) > throttleInterval);
    if (shouldRunAction) {
        return attemptAction(lastSuccessfulExecution,
                             std::forward<OnNoExecution>(onNoExecution),
                             std::forward<OnFailed>(onFailed),
                             std::forward<Action>(action));
    }
    return onNoExecution();
}

/** Mirrors `GameInfoPreview.isUsersTurn()`. */
bool isUsersTurn(const GameInfoPreview& preview);

/** Mirrors `GameInfo.isUsersTurn()`. */
bool isUsersTurn(const GameInfo& gameInfo);

} // namespace unciv::logic::multiplayer
