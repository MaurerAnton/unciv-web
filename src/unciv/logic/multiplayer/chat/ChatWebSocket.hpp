#pragma once

/**
 * Multiplayer chat WebSocket protocol messages, responses, exceptions, and client singleton.
 *
 * Mirrors `com.unciv.logic.multiplayer.chat.ChatWebSocket` 1:1.
 */

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/UncivKtor.hpp"
#include "unciv/logic/multiplayer/apiv2/RawWebSocketSession.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <chrono>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer::chat {

/**
 * Outgoing chat WebSocket message hierarchy (serialized with `"type"` class discriminator).
 */
class Message {
public:
    class Chat;
    class Join;
    class Leave;

    virtual ~Message() = default;
    virtual std::string typeName() const = 0;
    virtual nlohmann::json toJson() const = 0;
    virtual std::shared_ptr<Message> clone() const = 0;

    static std::shared_ptr<Message> fromJson(const nlohmann::json& j);
    static std::shared_ptr<Message> fromJsonString(std::string_view jsonText);
};

class Message::Chat : public Message {
public:
    std::string civName;
    std::string message;
    std::string gameId;

    Chat() = default;
    Chat(std::string civNameValue, std::string messageValue, std::string gameIdValue)
        : civName(std::move(civNameValue)),
          message(std::move(messageValue)),
          gameId(std::move(gameIdValue)) {}

    std::string typeName() const override { return "chat"; }
    nlohmann::json toJson() const override;
    std::shared_ptr<Message> clone() const override { return std::make_shared<Chat>(*this); }
    static Chat fromJson(const nlohmann::json& j);

    bool operator==(const Chat& other) const noexcept {
        return civName == other.civName && message == other.message && gameId == other.gameId;
    }
    bool operator!=(const Chat& other) const noexcept { return !(*this == other); }
};

class Message::Join : public Message {
public:
    std::vector<std::string> gameIds;

    Join() = default;
    explicit Join(std::vector<std::string> gameIdsValue) : gameIds(std::move(gameIdsValue)) {}

    std::string typeName() const override { return "join"; }
    nlohmann::json toJson() const override;
    std::shared_ptr<Message> clone() const override { return std::make_shared<Join>(*this); }
    static Join fromJson(const nlohmann::json& j);

    bool operator==(const Join& other) const noexcept { return gameIds == other.gameIds; }
    bool operator!=(const Join& other) const noexcept { return !(*this == other); }
};

class Message::Leave : public Message {
public:
    std::vector<std::string> gameIds;

    Leave() = default;
    explicit Leave(std::vector<std::string> gameIdsValue) : gameIds(std::move(gameIdsValue)) {}

    std::string typeName() const override { return "leave"; }
    nlohmann::json toJson() const override;
    std::shared_ptr<Message> clone() const override { return std::make_shared<Leave>(*this); }
    static Leave fromJson(const nlohmann::json& j);

    bool operator==(const Leave& other) const noexcept { return gameIds == other.gameIds; }
    bool operator!=(const Leave& other) const noexcept { return !(*this == other); }
};

void to_json(nlohmann::json& j, const Message::Chat& value);
void from_json(const nlohmann::json& j, Message::Chat& value);
void to_json(nlohmann::json& j, const Message::Join& value);
void from_json(const nlohmann::json& j, Message::Join& value);
void to_json(nlohmann::json& j, const Message::Leave& value);
void from_json(const nlohmann::json& j, Message::Leave& value);

/**
 * Incoming chat WebSocket response hierarchy (serialized with `"type"` class discriminator).
 */
class Response {
public:
    class Chat;
    class JoinSuccess;
    class Error;

    virtual ~Response() = default;
    virtual std::string typeName() const = 0;
    virtual nlohmann::json toJson() const = 0;
    virtual std::shared_ptr<Response> clone() const = 0;

    static std::shared_ptr<Response> fromJson(const nlohmann::json& j);
    static std::shared_ptr<Response> fromJsonString(std::string_view jsonText);
};

class Response::Chat : public Response {
public:
    std::string civName;
    std::string message;
    std::optional<std::string> gameId = std::nullopt;

    Chat() = default;
    Chat(std::string civNameValue,
         std::string messageValue,
         std::optional<std::string> gameIdValue = std::nullopt)
        : civName(std::move(civNameValue)),
          message(std::move(messageValue)),
          gameId(std::move(gameIdValue)) {}

    std::string typeName() const override { return "chat"; }
    nlohmann::json toJson() const override;
    std::shared_ptr<Response> clone() const override { return std::make_shared<Chat>(*this); }
    static Chat fromJson(const nlohmann::json& j);

    bool operator==(const Chat& other) const noexcept {
        return civName == other.civName && message == other.message && gameId == other.gameId;
    }
    bool operator!=(const Chat& other) const noexcept { return !(*this == other); }
};

class Response::JoinSuccess : public Response {
public:
    std::vector<std::string> gameIds;

    JoinSuccess() = default;
    explicit JoinSuccess(std::vector<std::string> gameIdsValue)
        : gameIds(std::move(gameIdsValue)) {}

    std::string typeName() const override { return "joinSuccess"; }
    nlohmann::json toJson() const override;
    std::shared_ptr<Response> clone() const override {
        return std::make_shared<JoinSuccess>(*this);
    }
    static JoinSuccess fromJson(const nlohmann::json& j);

    bool operator==(const JoinSuccess& other) const noexcept { return gameIds == other.gameIds; }
    bool operator!=(const JoinSuccess& other) const noexcept { return !(*this == other); }
};

class Response::Error : public Response {
public:
    std::string message;

    Error() = default;
    explicit Error(std::string messageValue) : message(std::move(messageValue)) {}

    std::string typeName() const override { return "error"; }
    nlohmann::json toJson() const override;
    std::shared_ptr<Response> clone() const override { return std::make_shared<Error>(*this); }
    static Error fromJson(const nlohmann::json& j);

    bool operator==(const Error& other) const noexcept { return message == other.message; }
    bool operator!=(const Error& other) const noexcept { return !(*this == other); }
};

void to_json(nlohmann::json& j, const Response::Chat& value);
void from_json(const nlohmann::json& j, Response::Chat& value);
void to_json(nlohmann::json& j, const Response::JoinSuccess& value);
void from_json(const nlohmann::json& j, Response::JoinSuccess& value);
void to_json(nlohmann::json& j, const Response::Error& value);
void from_json(const nlohmann::json& j, Response::Error& value);

/** Cancellation exception raised when a chat WebSocket restart is requested. */
class ChatRestartException : public unciv::utils::CancellationException {
public:
    ChatRestartException() : unciv::utils::CancellationException("Chat restart requested") {}
};

/** Cancellation exception raised when a chat WebSocket stop is requested. */
class ChatStopException : public unciv::utils::CancellationException {
public:
    ChatStopException() : unciv::utils::CancellationException("Chat stop requested") {}
};

/**
 * Singleton managing the persistent multiplayer chat WebSocket connection with exponential backoff.
 *
 * Mirrors `com.unciv.logic.multiplayer.chat.ChatWebSocket` 1:1.
 */
class ChatWebSocket {
public:
    static constexpr int MAX_RECONNECTION_ATTEMPTS = 100;
    static constexpr gdx::Duration INITIAL_RECONNECT_TIME =
        std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(1));
    static constexpr gdx::Duration MAX_RECONNECT_TIME =
        std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(64));
    static constexpr gdx::Duration INITIAL_SESSION_WAIT_FOR_TIME =
        std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(5));
    static constexpr gdx::Duration PING_INTERVAL =
        std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(30));

    /**
     * Runtime hooks decoupling [ChatWebSocket] from sibling multiplayer classes
     * (`Multiplayer`, `MultiplayerServer`) and platform WebSocket transport.
     */
    struct RuntimeHooks {
        /** Mirrors `UncivGame.Current.onlineMultiplayer.multiplayerServer.getServerUrl()`. */
        std::function<std::string()> getServerUrl;

        /** Mirrors `UncivGame.Current.onlineMultiplayer.games.mapNotNull { it.preview?.gameId }`. */
        std::function<std::vector<std::string>()> getOnlineMultiplayerGameIds;

        /** Optional custom WebSocket connector; defaults to `apiv2::getRawWebSocketTransport()`. */
        std::function<std::shared_ptr<apiv2::ClientWebSocketSession>(
            const unciv::logic::HttpRequestBuilder&)>
            openWebSocketSession;
    };

    ChatWebSocket() = delete;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /** Registers `ChatWebSocket::restart(false, force)` on `GameSettingsMultiplayer`. */
    static void registerGameSettingsCallback();

    /** Computes the `ws://` or `wss://` chat endpoint URL from the active multiplayer server URL. */
    static std::string getChatUrl();

    /**
     * Only requests a message to be sent. Does not guarantee delivery; failures are mostly ignored.
     * The server will relay it back if delivery was acknowledged.
     * Also starts the connection if it has not been started beforehand.
     */
    static void requestMessageSend(const Message& message);

    /** Stops the socket and clears all chat state from [ChatStore]. */
    static void stop();

    /**
     * Restarts the chat WebSocket connection with exponential backoff unless [force] is true.
     */
    static void restart(bool dueToError = false, bool force = false);

private:
    static void start();
    static void startSession();
    static void resetExponentialBackoff();
    static void handleWebSocketThrowables(const std::exception& ex, const std::string& causeText);
};

} // namespace unciv::logic::multiplayer::chat
