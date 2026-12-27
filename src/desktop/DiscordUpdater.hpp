#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace unciv::app::desktop {

/**
 * Snapshot of current game metadata reported to Discord Rich Presence.
 *
 * Mirrors `com.unciv.app.desktop.DiscordGameInfo` 1:1.
 */
class DiscordGameInfo {
public:
    std::string gameNation;
    std::string gameLeader;
    int gameTurn = 0;

    DiscordGameInfo() = default;
    DiscordGameInfo(std::string nation, std::string leader, int turn = 0)
        : gameNation(std::move(nation)),
          gameLeader(std::move(leader)),
          gameTurn(turn) {}

    bool operator==(const DiscordGameInfo& other) const = default;
    bool operator!=(const DiscordGameInfo& other) const = default;
};

/**
 * C-ABI compatible DiscordRichPresence layout matching `discord-rpc`'s `discord_rpc.h`.
 */
struct DiscordRichPresence {
    const char* state = nullptr;
    const char* details = nullptr;
    std::int64_t startTimestamp = 0;
    std::int64_t endTimestamp = 0;
    const char* largeImageKey = nullptr;
    const char* largeImageText = nullptr;
    const char* smallImageKey = nullptr;
    const char* smallImageText = nullptr;
    const char* partyId = nullptr;
    int partySize = 0;
    int partyMax = 0;
    const char* matchSecret = nullptr;
    const char* joinSecret = nullptr;
    const char* spectateSecret = nullptr;
    std::int8_t instance = 0;
};

/**
 * C-ABI compatible DiscordEventHandlers layout matching `discord-rpc`'s `discord_rpc.h`.
 */
struct DiscordEventHandlers {
    void (*ready)(const void* request) = nullptr;
    void (*disconnected)(int errorCode, const char* message) = nullptr;
    void (*errored)(int errorCode, const char* message) = nullptr;
    void (*joinGame)(const char* joinSecret) = nullptr;
    void (*spectateGame)(const char* spectateSecret) = nullptr;
    void (*joinRequest)(const void* request) = nullptr;
};

/** Owning value snapshot of a Discord Rich Presence update payload. */
struct DiscordPresenceSnapshot {
    std::string largeImageKey;
    std::string details;
    std::string state;

    bool operator==(const DiscordPresenceSnapshot& other) const = default;
    bool operator!=(const DiscordPresenceSnapshot& other) const = default;
};

/**
 * Periodically polls active game metadata and updates Discord Rich Presence
 * via dynamically loaded `discord-rpc` (or optional RuntimeHooks).
 *
 * Mirrors `com.unciv.app.desktop.DiscordUpdater` 1:1.
 */
class DiscordUpdater {
public:
    using UpdateCallback = std::function<std::optional<DiscordGameInfo>()>;

    static constexpr const char* DISCORD_APPLICATION_ID = "647066573147996161";
    static constexpr const char* DISCORD_LIBRARY_NAME = "discord-rpc";
    static constexpr const char* LARGE_IMAGE_KEY = "logo";
    static constexpr int UPDATE_PERIOD_MS = 1000;

    /** Optional hooks replacing dynamic `discord-rpc` native library calls. */
    struct RuntimeHooks {
        std::function<bool(const std::string& applicationId, bool autoRegister)> initialize;
        std::function<void(const DiscordPresenceSnapshot& presence)> updatePresence;
        std::function<void()> shutdown;
    };

    DiscordUpdater();
    ~DiscordUpdater();

    DiscordUpdater(const DiscordUpdater&) = delete;
    DiscordUpdater& operator=(const DiscordUpdater&) = delete;
    DiscordUpdater(DiscordUpdater&&) = delete;
    DiscordUpdater& operator=(DiscordUpdater&&) = delete;

    void setOnUpdate(UpdateCallback callback);
    void startUpdates();
    void stopUpdates();

    /** Runs a single Rich Presence update tick immediately (also usable in single-threaded builds). */
    void updateRpcOnce();

    bool isRunning() const noexcept;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct TimerState {
        std::mutex mutex;
        std::condition_variable cv;
        bool stop = false;
        std::thread thread;
    };

    void updateRpc();

    mutable std::mutex callbackMutex_;
    UpdateCallback onUpdate_;

    std::mutex timerMutex_;
    std::shared_ptr<TimerState> updateTimer_;
    std::atomic<bool> running_{false};
    std::atomic<bool> initializedRpc_{false};
};

} // namespace unciv::app::desktop
