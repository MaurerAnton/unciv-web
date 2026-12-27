#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <atomic>
#include <functional>
#include <optional>
#include <string>

namespace unciv::ui::screens::worldscreen::unit {

/**
 * Manages single-turn and multi-turn AutoPlay execution state, background worker job tracking,
 * and profiling timer integration for `WorldScreen`.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.AutoPlay` 1:1.
 */
class AutoPlay {
public:
    /**
     * Runtime callbacks decoupling `AutoPlay` from the not-yet-translated `WorldScreen`
     * (`isPlayersTurn`).
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.isPlayersTurn = value`. */
        std::function<void(WorldScreen& worldScreen, bool isPlayersTurn)>
            setWorldScreenIsPlayersTurn;
    };

    /**
     * How many turns we should multiturn AutoPlay for.
     * In the case that `autoPlaySettings.autoPlayUntilEnd` is true, the value should not be
     * decremented after each turn.
     */
    int turnsToAutoPlay = 0;

    /**
     * Determines whether or not we are currently processing the viewing player's turn.
     * This can be on the main thread or on a different thread.
     */
    std::atomic<bool> autoPlayTurnInProgress{false};

    /** Active background coroutine job running an AutoPlay step, if any. */
    std::optional<utils::Job> autoPlayJob = std::nullopt;

    /**
     * Constructs an `AutoPlay` controller observing live mutations to [autoPlaySettings].
     */
    explicit AutoPlay(models::metadata::GameSettings::GameSettingsAutoPlay& autoPlaySettings);

    /**
     * Constructs an `AutoPlay` controller holding a value copy of [autoPlaySettings]
     * (safe when invoked with a const reference or temporary).
     */
    explicit AutoPlay(const models::metadata::GameSettings::GameSettingsAutoPlay& autoPlaySettings);

    ~AutoPlay() = default;

    AutoPlay(const AutoPlay&) = delete;
    AutoPlay& operator=(const AutoPlay&) = delete;
    AutoPlay(AutoPlay&&) = delete;
    AutoPlay& operator=(AutoPlay&&) = delete;

    void startMultiturnAutoPlay();

    /**
     * Processes the end of the user's turn being AutoPlayed.
     * Only decrements [turnsToAutoPlay] if `autoPlaySettings.autoPlayUntilEnd` is false.
     */
    void endTurnMultiturnAutoPlay();

    /**
     * Stops multiturn AutoPlay and sets [autoPlayTurnInProgress] to false.
     */
    void stopAutoPlay();

    /**
     * Does the provided job on a new thread if there isn't already an AutoPlay thread running.
     * Will set [autoPlayTurnInProgress] to true for the duration of the job.
     *
     * @param setPlayerTurnAfterEnd keep this as the default (true) if it will still be the
     * viewing player's turn after the job is finished. Set it to false if the turn will end.
     * @throws std::logic_error if an AutoPlay job is currently running as this is called.
     */
    void runAutoPlayJobInNewThread(const std::string& jobName,
                                   WorldScreen& worldScreen,
                                   bool setPlayerTurnAfterEnd,
                                   std::function<void()> job);

    /** Convenience overload with default `setPlayerTurnAfterEnd = true`. */
    void runAutoPlayJobInNewThread(const std::string& jobName,
                                   WorldScreen& worldScreen,
                                   std::function<void()> job);

    bool isAutoPlaying() const noexcept;
    bool isAutoPlayingAndFullAutoPlayAI() const noexcept;

    /**
     * @return true if we should play at least 1 more turn and we are not currently processing
     * any AutoPlay.
     */
    bool shouldContinueAutoPlaying() const noexcept;

    /**
     * Registers `AutoPlay`-backed factory hook on `UncivGame::RuntimeHooks::createAutoPlay`
     * while preserving any already-registered hooks (idempotent).
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    const models::metadata::GameSettings::GameSettingsAutoPlay& activeSettings() const noexcept;
    static void setWorldScreenPlayersTurn(WorldScreen& worldScreen, bool isPlayersTurn);

    models::metadata::GameSettings::GameSettingsAutoPlay* autoPlaySettingsRef_ = nullptr;
    models::metadata::GameSettings::GameSettingsAutoPlay ownedAutoPlaySettings_;
};

} // namespace unciv::ui::screens::worldscreen::unit
