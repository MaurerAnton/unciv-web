#pragma once

/**
 * Main class to interact with multiplayer servers implementing APIv2.
 *
 * Mirrors `com.unciv.logic.multiplayer.apiv2.ApiV2` 1:1.
 */

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/event/Event.hpp"
#include "unciv/logic/multiplayer/apiv2/ApiV2Wrapper.hpp"
#include "unciv/logic/multiplayer/apiv2/AuthHelper.hpp"
#include "unciv/logic/multiplayer/apiv2/Conf.hpp"
#include "unciv/logic/multiplayer/apiv2/RawWebSocketSession.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Randomness.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer::apiv2 {

/**
 * Small struct to store the most relevant details about a game, useful for caching.
 *
 * Note that those values may become invalid (especially [dataID]), so use it only for
 * caching for short durations. [chatRoomUUID] may be valid longer (up to the game's lifetime).
 */
struct GameDetails {
    utils::UUID gameUUID;
    utils::UUID chatRoomUUID;
    std::int64_t dataID = 0;
    std::string name;

    GameDetails() = default;
    GameDetails(utils::UUID gameUuidValue,
                utils::UUID chatRoomUuidValue,
                std::int64_t dataIdValue,
                std::string nameValue)
        : gameUUID(gameUuidValue),
          chatRoomUUID(chatRoomUuidValue),
          dataID(dataIdValue),
          name(std::move(nameValue)) {}

    bool operator==(const GameDetails& other) const = default;
    bool operator!=(const GameDetails& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GameDetails fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const GameDetails& value);
void from_json(const nlohmann::json& j, GameDetails& value);

/**
 * Main class to interact with multiplayer servers implementing APIv2.
 */
class ApiV2 : public ApiV2Wrapper {
public:
    /**
     * Runtime hooks decoupling [ApiV2] from sibling multiplayer storage modules
     * (`ApiV2FileStorageWrapper`, `ApiV2FileStorageEmulator`, `MultiplayerFileNotFoundException`,
     * and `MultiplayerServer`).
     */
    struct RuntimeHooks {
        /** Mirrors `ApiV2FileStorageWrapper.storage = ApiV2FileStorageEmulator(api); ApiV2FileStorageWrapper.api = api;`. */
        std::function<void(ApiV2& api)> onInitialized;

        /** Mirrors `throw MultiplayerFileNotFoundException(null)` when a game UUID is not found. */
        std::function<void()> throwFileNotFound;

        /** Mirrors `UncivGame.Current.onlineMultiplayer.multiplayerServer.getServerUrl()`. */
        std::function<std::string()> getMultiplayerServerUrl;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    explicit ApiV2(std::string baseUrl);
    ~ApiV2() override;

    ApiV2(const ApiV2&) = delete;
    ApiV2& operator=(const ApiV2&) = delete;
    ApiV2(ApiV2&&) = delete;
    ApiV2& operator=(ApiV2&&) = delete;

    /**
     * Get a conflated receiver channel for WebSocket [Event]s that is decoupled from [EventBus].
     */
    std::shared_ptr<Channel<std::shared_ptr<unciv::logic::event::Event>>>
    getWebSocketEventChannel();

    /**
     * Initialize this class (performing actual networking connectivity).
     */
    void initialize(std::optional<std::pair<std::string, std::string>> credentials = std::nullopt);

    // ---------------- LIFECYCLE FUNCTIONALITY ----------------

    /** Determine if the user is authenticated by comparing timestamps (best-effort estimate). */
    bool isAuthenticated() const;

    /** Determine if this class has been fully initialized. */
    bool isInitialized() const noexcept { return initialized_.load(); }

    /** Dispose this class and its children, channels, and jobs. */
    virtual void dispose();

    // ---------------- COMPATIBILITY FUNCTIONALITY ----------------

    /**
     * Determine if the remote server is compatible with this API implementation
     * by probing `/api/version` and `/api/v2/ws`.
     */
    bool isCompatible(bool update = false);

    // ---------------- GAME-RELATED FUNCTIONALITY ----------------

    /**
     * Fetch server's details about a game based on its game ID.
     */
    GameDetails getGameDetails(const utils::UUID& gameId);

    // ---------------- WEBSOCKET FUNCTIONALITY ----------------

    /**
     * Send text as a [FrameType::Text] frame to the server via WebSocket (fire & forget).
     */
    bool sendText(const std::string& text, bool suppress = false);

    /**
     * Send a [FrameType::Ping] and await the response of a [FrameType::Pong].
     * Returns the measured round-trip delay in milliseconds, or `std::nullopt` on timeout/failure.
     */
    std::optional<double> awaitPing(int size = 2,
                                    std::optional<gdx::Duration> timeout = std::nullopt);

    /**
     * Ensure that the WebSocket is connected (send a PING and build a new connection on failure).
     */
    std::optional<double> ensureConnectedWebSocket(
        gdx::Duration timeout = DEFAULT_WEBSOCKET_PING_TIMEOUT,
        std::function<void(utils::Job)> jobCallback = nullptr);

    // ---------------- SESSION FUNCTIONALITY ----------------

    /**
     * Refresh the currently used session by logging in with username and password stored in settings.
     */
    bool refreshSession(bool ignoreLastCredentials = false);

    /** Enable auto re-connect attempts for the WebSocket connection. */
    void enableReconnecting() noexcept { reconnectWebSocket_.store(true); }

    /** Disable auto re-connect attempts for the WebSocket connection. */
    void disableReconnecting() noexcept { reconnectWebSocket_.store(false); }

protected:
    void afterLogin() override;
    void afterLogout(bool success) override;

private:
    struct TimedGameDetails {
        gdx::Instant refreshed{};
        utils::UUID gameUUID;
        utils::UUID chatRoomUUID;
        std::int64_t dataID = 0;
        std::string name;

        GameDetails to() const {
            return GameDetails(gameUUID, chatRoomUUID, dataID, name);
        }
    };

    void disposeInternal();
    void refreshGameDetails();

    bool sendPing(int size = 0);
    bool sendPing(const std::vector<std::uint8_t>& content);
    bool sendPong(const std::vector<std::uint8_t>& content);
    void onPong(const std::vector<std::uint8_t>& content);
    void handleWebSocket(std::shared_ptr<ClientWebSocketSession> session);

    std::string baseUrl_;

    /** Cache the result of the last server API compatibility check. */
    mutable std::mutex compatibilityMutex_;
    std::optional<bool> compatibilityCheck_ = std::nullopt;

    /** Channel to send frames via WebSocket to the server. */
    mutable std::mutex sendChannelMutex_;
    std::shared_ptr<Channel<Frame>> sendChannel_;
    std::condition_variable pingStopCv_;

    /** Info whether this class is fully initialized and ready to use. */
    std::atomic<bool> initialized_{false};

    /** Guard to keep dispose idempotent. */
    std::atomic<bool> disposed_{false};

    /** Switch to enable auto-reconnect attempts for the WebSocket connection. */
    std::atomic<bool> reconnectWebSocket_{true};

    /** Timestamp of the last successful login. */
    AtomicReference<std::optional<gdx::Instant>> lastSuccessfulAuthentication_;

    /** Cache for the game details to make certain lookups faster. */
    mutable std::mutex gameDetailsMutex_;
    std::unordered_map<utils::UUID, TimedGameDetails> gameDetails_;

    /** List of channels extending the EventBus system. */
    mutable std::mutex eventChannelsMutex_;
    std::vector<std::shared_ptr<Channel<std::shared_ptr<unciv::logic::event::Event>>>>
        eventChannelList_;

    /** Map of waiting receivers of pongs keyed by hex payload. */
    mutable std::mutex pongMutex_;
    std::unordered_map<std::string, std::shared_ptr<Channel<std::optional<std::exception_ptr>>>>
        pongReceivers_;
};

} // namespace unciv::logic::multiplayer::apiv2
