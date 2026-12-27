#include "unciv/logic/multiplayer/chat/ChatWebSocket.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/multiplayer/apiv2/ApiV2Wrapper.hpp"
#include "unciv/logic/multiplayer/apiv2/UncivNetworkException.hpp"
#include "unciv/logic/multiplayer/chat/ChatStore.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace unciv::logic::multiplayer::chat {

namespace {

void requireObject(const nlohmann::json& j, const char* typeName) {
    if (!j.is_object()) {
        throw std::invalid_argument(std::string("Expected JSON object for ") + typeName);
    }
}

std::string requireString(const nlohmann::json& j, const char* key, const char* typeName) {
    if (!j.contains(key) || !j.at(key).is_string()) {
        throw std::invalid_argument(std::string("Missing or invalid string field '") + key +
                                    "' in " + typeName);
    }
    return j.at(key).get<std::string>();
}

std::vector<std::string> requireStringArray(const nlohmann::json& j,
                                            const char* key,
                                            const char* typeName) {
    if (!j.contains(key) || !j.at(key).is_array()) {
        throw std::invalid_argument(std::string("Missing or invalid string array field '") + key +
                                    "' in " + typeName);
    }
    std::vector<std::string> out;
    const auto& arr = j.at(key);
    out.reserve(arr.size());
    for (const auto& elem : arr) {
        if (!elem.is_string()) {
            throw std::invalid_argument(std::string("Expected string element in '") + key +
                                        "' of " + typeName);
        }
        out.push_back(elem.get<std::string>());
    }
    return out;
}

struct ChatWebSocketState {
    std::mutex mutex;
    std::condition_variable stateCv;
    std::mutex hooksMutex;

    ChatWebSocket::RuntimeHooks hooks;
    bool isStarted = false;
    gdx::Instant lastRetry = std::chrono::system_clock::now();
    int reconnectionAttempts = 0;
    gdx::Duration reconnectTime = ChatWebSocket::INITIAL_RECONNECT_TIME;
    std::uint64_t generation = 0;

    utils::Job job;
    std::shared_ptr<apiv2::ClientWebSocketSession> session;
};

ChatWebSocketState& wsState() {
    static ChatWebSocketState state;
    return state;
}

// Automatically wire GameSettingsMultiplayer's restart callback at startup.
struct GameSettingsChatCallbackRegistrar {
    GameSettingsChatCallbackRegistrar() {
        ChatWebSocket::registerGameSettingsCallback();
    }
};

[[maybe_unused]] const GameSettingsChatCallbackRegistrar kGameSettingsChatRegistrar{};

std::string formatSecondsTwoDecimals(double seconds) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.2fs", seconds);
    return std::string(buf);
}

std::string extractCauseText(const std::exception& ex) {
    if (const auto* showable = dynamic_cast<const unciv::logic::UncivShowableException*>(&ex)) {
        if (showable->cause()) {
            try {
                std::rethrow_exception(showable->cause());
            } catch (const std::exception& nested) {
                return nested.what() ? std::string(nested.what()) : std::string("null");
            } catch (...) {
                return "unknown";
            }
        }
        return "null";
    }
    try {
        std::rethrow_if_nested(ex);
    } catch (const std::exception& nested) {
        return nested.what() ? std::string(nested.what()) : std::string("null");
    } catch (...) {
        return "unknown";
    }
    return "null";
}

} // namespace

// ============================================================================
// Message hierarchy serialization
// ============================================================================

nlohmann::json Message::Chat::toJson() const {
    return nlohmann::json{
        {"type", "chat"},
        {"civName", civName},
        {"message", message},
        {"gameId", gameId}
    };
}

Message::Chat Message::Chat::fromJson(const nlohmann::json& j) {
    requireObject(j, "Message::Chat");
    return Message::Chat(
        requireString(j, "civName", "Message::Chat"),
        requireString(j, "message", "Message::Chat"),
        requireString(j, "gameId", "Message::Chat"));
}

nlohmann::json Message::Join::toJson() const {
    return nlohmann::json{
        {"type", "join"},
        {"gameIds", gameIds}
    };
}

Message::Join Message::Join::fromJson(const nlohmann::json& j) {
    requireObject(j, "Message::Join");
    return Message::Join(requireStringArray(j, "gameIds", "Message::Join"));
}

nlohmann::json Message::Leave::toJson() const {
    return nlohmann::json{
        {"type", "leave"},
        {"gameIds", gameIds}
    };
}

Message::Leave Message::Leave::fromJson(const nlohmann::json& j) {
    requireObject(j, "Message::Leave");
    return Message::Leave(requireStringArray(j, "gameIds", "Message::Leave"));
}

std::shared_ptr<Message> Message::fromJson(const nlohmann::json& j) {
    requireObject(j, "Message");
    const std::string type = requireString(j, "type", "Message");
    if (type == "chat") {
        return std::make_shared<Message::Chat>(Message::Chat::fromJson(j));
    }
    if (type == "join") {
        return std::make_shared<Message::Join>(Message::Join::fromJson(j));
    }
    if (type == "leave") {
        return std::make_shared<Message::Leave>(Message::Leave::fromJson(j));
    }
    throw std::invalid_argument("Unknown chat Message type: " + type);
}

std::shared_ptr<Message> Message::fromJsonString(std::string_view jsonText) {
    nlohmann::json parsed;
    try {
        parsed = nlohmann::json::parse(jsonText.begin(), jsonText.end());
    } catch (const nlohmann::json::exception& e) {
        throw std::invalid_argument(std::string("Invalid chat Message JSON: ") + e.what());
    }
    return fromJson(parsed);
}

void to_json(nlohmann::json& j, const Message::Chat& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, Message::Chat& value) { value = Message::Chat::fromJson(j); }
void to_json(nlohmann::json& j, const Message::Join& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, Message::Join& value) { value = Message::Join::fromJson(j); }
void to_json(nlohmann::json& j, const Message::Leave& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, Message::Leave& value) {
    value = Message::Leave::fromJson(j);
}

// ============================================================================
// Response hierarchy serialization
// ============================================================================

nlohmann::json Response::Chat::toJson() const {
    nlohmann::json j = {
        {"type", "chat"},
        {"civName", civName},
        {"message", message}
    };
    if (gameId.has_value()) {
        j["gameId"] = *gameId;
    } else {
        j["gameId"] = nullptr;
    }
    return j;
}

Response::Chat Response::Chat::fromJson(const nlohmann::json& j) {
    requireObject(j, "Response::Chat");
    std::optional<std::string> parsedGameId = std::nullopt;
    if (j.contains("gameId") && !j.at("gameId").is_null()) {
        if (!j.at("gameId").is_string()) {
            throw std::invalid_argument("Invalid nullable string field 'gameId' in Response::Chat");
        }
        parsedGameId = j.at("gameId").get<std::string>();
    }
    return Response::Chat(
        requireString(j, "civName", "Response::Chat"),
        requireString(j, "message", "Response::Chat"),
        std::move(parsedGameId));
}

nlohmann::json Response::JoinSuccess::toJson() const {
    return nlohmann::json{
        {"type", "joinSuccess"},
        {"gameIds", gameIds}
    };
}

Response::JoinSuccess Response::JoinSuccess::fromJson(const nlohmann::json& j) {
    requireObject(j, "Response::JoinSuccess");
    return Response::JoinSuccess(requireStringArray(j, "gameIds", "Response::JoinSuccess"));
}

nlohmann::json Response::Error::toJson() const {
    return nlohmann::json{
        {"type", "error"},
        {"message", message}
    };
}

Response::Error Response::Error::fromJson(const nlohmann::json& j) {
    requireObject(j, "Response::Error");
    return Response::Error(requireString(j, "message", "Response::Error"));
}

std::shared_ptr<Response> Response::fromJson(const nlohmann::json& j) {
    requireObject(j, "Response");
    const std::string type = requireString(j, "type", "Response");
    if (type == "chat") {
        return std::make_shared<Response::Chat>(Response::Chat::fromJson(j));
    }
    if (type == "joinSuccess") {
        return std::make_shared<Response::JoinSuccess>(Response::JoinSuccess::fromJson(j));
    }
    if (type == "error") {
        return std::make_shared<Response::Error>(Response::Error::fromJson(j));
    }
    throw std::invalid_argument("Unknown chat Response type: " + type);
}

std::shared_ptr<Response> Response::fromJsonString(std::string_view jsonText) {
    nlohmann::json parsed;
    try {
        parsed = nlohmann::json::parse(jsonText.begin(), jsonText.end());
    } catch (const nlohmann::json::exception& e) {
        throw std::invalid_argument(std::string("Invalid chat Response JSON: ") + e.what());
    }
    return fromJson(parsed);
}

void to_json(nlohmann::json& j, const Response::Chat& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, Response::Chat& value) {
    value = Response::Chat::fromJson(j);
}
void to_json(nlohmann::json& j, const Response::JoinSuccess& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, Response::JoinSuccess& value) {
    value = Response::JoinSuccess::fromJson(j);
}
void to_json(nlohmann::json& j, const Response::Error& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, Response::Error& value) {
    value = Response::Error::fromJson(j);
}

// ============================================================================
// ChatWebSocket
// ============================================================================

void ChatWebSocket::setRuntimeHooks(RuntimeHooks hooks) {
    auto& state = wsState();
    std::lock_guard<std::mutex> lock(state.hooksMutex);
    state.hooks = std::move(hooks);
}

ChatWebSocket::RuntimeHooks ChatWebSocket::getRuntimeHooks() {
    auto& state = wsState();
    std::lock_guard<std::mutex> lock(state.hooksMutex);
    return state.hooks;
}

void ChatWebSocket::resetRuntimeHooks() {
    auto& state = wsState();
    std::lock_guard<std::mutex> lock(state.hooksMutex);
    state.hooks = RuntimeHooks{};
}

void ChatWebSocket::registerGameSettingsCallback() {
    models::metadata::GameSettings::GameSettingsMultiplayer::setChatWebSocketRestartCallback(
        [](bool force) { ChatWebSocket::restart(false, force); });
}

void ChatWebSocket::resetExponentialBackoff() {
    auto& state = wsState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.lastRetry = std::chrono::system_clock::now();
    state.reconnectionAttempts = 0;
    state.reconnectTime = INITIAL_RECONNECT_TIME;
}

std::string ChatWebSocket::getChatUrl() {
    const RuntimeHooks hooks = getRuntimeHooks();
    std::string serverUrl;
    if (hooks.getServerUrl) {
        serverUrl = hooks.getServerUrl();
    } else if (UncivGame::isCurrentInitialized()) {
        serverUrl = UncivGame::current().settings.multiplayer.getServer();
    } else {
        serverUrl = models::metadata::GameSettings::kUncivXyzServer;
    }
    return apiv2::buildWebSocketUrl(serverUrl, "chat");
}

void ChatWebSocket::requestMessageSend(const Message& message) {
    start();
    std::shared_ptr<Message> msgCopy = message.clone();
    utils::Concurrency::run(std::string_view("MultiplayerChatSendMessage"), [msgCopy]() {
        auto& state = wsState();
        std::shared_ptr<apiv2::ClientWebSocketSession> activeSession;
        {
            std::unique_lock<std::mutex> lock(state.mutex);
            state.stateCv.wait_for(lock, INITIAL_SESSION_WAIT_FOR_TIME, [&]() {
                return state.session != nullptr || !state.isStarted;
            });
            activeSession = state.session;
        }
        if (activeSession && activeSession->outgoing) {
            try {
                activeSession->outgoing->send(apiv2::Frame::Text(msgCopy->toJson().dump()));
            } catch (...) {
                // Mirrors Kotlin `session?.runCatching { this.sendSerialized(message) }`.
            }
        }
    });
}

void ChatWebSocket::handleWebSocketThrowables(const std::exception& ex,
                                              const std::string& causeText) {
    const std::string errMsg = ex.what() ? std::string(ex.what()) : std::string();
    std::cout << "ChatError: " << errMsg << ". Reconnecting...";

    bool firstAttempt = false;
    double elapsedSeconds = 0.0;
    {
        auto& state = wsState();
        std::lock_guard<std::mutex> lock(state.mutex);
        const gdx::Instant now = std::chrono::system_clock::now();
        if (state.reconnectionAttempts == 0) {
            firstAttempt = true;
            state.lastRetry = now;
        } else {
            elapsedSeconds =
                std::chrono::duration<double>(now - state.lastRetry).count();
            state.lastRetry = now;
        }
    }

    if (firstAttempt) {
        ChatStore::relayGlobalMessage("WebSocket connection closed. Cause: [" + causeText + "]");
        if (errMsg.find("401") != std::string::npos) {
            ChatStore::relayGlobalMessage(
                "Authentication issue detected! You have to set a password to use Chat.");
        }
    } else {
        std::cout << " (Last retry was " << formatSecondsTwoDecimals(elapsedSeconds) << " ago)";
    }

    std::cout << '\n' << std::flush;
    restart(true, false);
}

void ChatWebSocket::startSession() {
    auto& state = wsState();
    std::uint64_t myGeneration = 0;
    std::shared_ptr<apiv2::ClientWebSocketSession> prevSession;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if (!state.isStarted) {
            return;
        }
        myGeneration = state.generation;
        prevSession = std::move(state.session);
    }
    if (prevSession) {
        prevSession->close();
    }

    try {
        unciv::logic::HttpRequestBuilder builder;
        builder.method = "GET";
        builder.url(getChatUrl());
        builder.userAgent(UncivGame::getUserAgent("Chat"));
        if (UncivGame::isCurrentInitialized()) {
            builder.header(
                unciv::logic::HttpHeaders::Authorization,
                UncivGame::current().settings.multiplayer.getAuthHeader());
        }

        const RuntimeHooks hooks = getRuntimeHooks();
        std::shared_ptr<apiv2::ClientWebSocketSession> newSession;
        if (hooks.openWebSocketSession) {
            newSession = hooks.openWebSocketSession(builder);
        } else {
            auto transport = apiv2::getRawWebSocketTransport();
            if (!transport) {
                throw apiv2::UncivNetworkException("WebSocket transport is not configured", nullptr);
            }
            newSession = transport(builder);
        }
        if (!newSession) {
            throw apiv2::UncivNetworkException("Failed to open chat WebSocket session", nullptr);
        }

        {
            std::lock_guard<std::mutex> lock(state.mutex);
            if (!state.isStarted || state.generation != myGeneration) {
                newSession->close();
                return;
            }
            state.session = newSession;
        }
        state.stateCv.notify_all();

        // Background 30-second keepalive ping matching `pingInterval = 30.seconds`.
        auto stopPing = std::make_shared<std::atomic<bool>>(false);
        auto pingMutex = std::make_shared<std::mutex>();
        auto pingCv = std::make_shared<std::condition_variable>();
        utils::Job pingJob = utils::Concurrency::run(
            std::string_view("MultiplayerChatPing"),
            [newSession, stopPing, pingMutex, pingCv]() {
                while (!stopPing->load() && newSession->isActive()) {
                    {
                        std::unique_lock<std::mutex> lock(*pingMutex);
                        pingCv->wait_for(lock, PING_INTERVAL, [&]() {
                            return stopPing->load() || !newSession->isActive();
                        });
                    }
                    if (stopPing->load() || !newSession->isActive()) {
                        break;
                    }
                    try {
                        if (newSession->outgoing) {
                            newSession->outgoing->send(apiv2::Frame::Ping());
                        }
                    } catch (...) {
                        break;
                    }
                }
            });

        struct PingStopGuard {
            std::shared_ptr<std::atomic<bool>> stopFlag;
            std::shared_ptr<std::condition_variable> cv;
            utils::Job job;
            ~PingStopGuard() {
                stopFlag->store(true);
                cv->notify_all();
                if (job.isValid()) {
                    job.cancel();
                }
            }
        } pingGuard{stopPing, pingCv, pingJob};

        bool succeededNormally = false;
        try {
            if (newSession->isActive()) {
                std::cout << "ChatLog: Connected to WebSocket.\n" << std::flush;
                ChatStore::relayGlobalMessage("Successfully connected to WebSocket server!");
                resetExponentialBackoff();
            }

            gdx::OrderedSet<std::string> gameIdSet;
            for (const std::string& id : ChatStore::getGameIds()) {
                gameIdSet.insert(id);
            }
            if (hooks.getOnlineMultiplayerGameIds) {
                for (const std::string& id : hooks.getOnlineMultiplayerGameIds()) {
                    gameIdSet.insert(id);
                }
            }

            const Message::Join joinMsg(gameIdSet.toVector());
            if (newSession->outgoing) {
                newSession->outgoing->send(apiv2::Frame::Text(joinMsg.toJson().dump()));
            }

            while (newSession->isActive()) {
                {
                    std::lock_guard<std::mutex> lock(state.mutex);
                    if (!state.isStarted || state.generation != myGeneration) {
                        throw ChatStopException();
                    }
                }

                const apiv2::Frame frame = newSession->incoming->receive();
                if (frame.frameType == apiv2::FrameType::Ping) {
                    if (newSession->outgoing) {
                        newSession->outgoing->send(apiv2::Frame::Pong(frame.data));
                    }
                    continue;
                }
                if (frame.frameType == apiv2::FrameType::Pong) {
                    continue;
                }
                if (frame.frameType == apiv2::FrameType::Close) {
                    break;
                }
                if (frame.frameType != apiv2::FrameType::Text) {
                    continue;
                }

                const std::shared_ptr<Response> response = Response::fromJsonString(frame.readText());
                if (const auto* chatResp = dynamic_cast<const Response::Chat*>(response.get())) {
                    ChatStore::relayChatMessage(*chatResp);
                } else if (const auto* errResp =
                               dynamic_cast<const Response::Error*>(response.get())) {
                    ChatStore::relayGlobalMessage("Error: [" + errResp->message + "]", "Server");
                } else if (dynamic_cast<const Response::JoinSuccess*>(response.get()) != nullptr) {
                    // Join acknowledgement received; no additional client action required.
                }
            }
            succeededNormally = true;
        } catch (const ChatStopException&) {
            return;
        } catch (const ChatRestartException&) {
            return;
        } catch (const utils::CancellationException&) {
            return;
        } catch (const apiv2::ClosedReceiveChannelException& e) {
            bool stillActive = false;
            {
                std::lock_guard<std::mutex> lock(state.mutex);
                stillActive = state.isStarted && state.generation == myGeneration;
            }
            if (!stillActive) {
                return;
            }
            handleWebSocketThrowables(e, extractCauseText(e));
            return;
        } catch (const std::exception& e) {
            bool stillActive = false;
            {
                std::lock_guard<std::mutex> lock(state.mutex);
                stillActive = state.isStarted && state.generation == myGeneration;
            }
            if (!stillActive) {
                return;
            }
            handleWebSocketThrowables(e, extractCauseText(e));
            return;
        }

        if (succeededNormally) {
            bool stillActive = false;
            {
                std::lock_guard<std::mutex> lock(state.mutex);
                stillActive = state.isStarted && state.generation == myGeneration;
            }
            if (stillActive) {
                restart(false, false);
            }
        }
    } catch (const ChatStopException&) {
        return;
    } catch (const ChatRestartException&) {
        return;
    } catch (const utils::CancellationException&) {
        return;
    } catch (const std::exception& e) {
        bool stillActive = false;
        {
            std::lock_guard<std::mutex> lock(state.mutex);
            stillActive = state.isStarted && state.generation == myGeneration;
        }
        if (stillActive) {
            handleWebSocketThrowables(e, extractCauseText(e));
        }
    }
}

void ChatWebSocket::start() {
    auto& state = wsState();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.isStarted) {
        state.isStarted = true;
        ++state.generation;
        state.job = utils::Concurrency::run(
            std::string_view("MultiplayerChat"), []() { startSession(); });
    }
}

void ChatWebSocket::stop() {
    utils::Job jobToCancel;
    std::shared_ptr<apiv2::ClientWebSocketSession> sessionToClose;
    {
        auto& state = wsState();
        std::lock_guard<std::mutex> lock(state.mutex);
        state.isStarted = false;
        ++state.generation;
        jobToCancel = state.job;
        state.job = utils::Job();
        sessionToClose = std::move(state.session);
    }
    wsState().stateCv.notify_all();

    ChatStore::clear();
    if (sessionToClose) {
        sessionToClose->close("Chat stop requested");
    }
    if (jobToCancel.isValid()) {
        jobToCancel.cancel(ChatStopException());
    }
}

void ChatWebSocket::restart(bool dueToError, bool force) {
    gdx::Duration delayDuration = INITIAL_RECONNECT_TIME;
    std::uint64_t expectedGeneration = 0;
    {
        auto& state = wsState();
        std::lock_guard<std::mutex> lock(state.mutex);
        if (!state.isStarted) {
            return;
        }
        if (dueToError) {
            if (++state.reconnectionAttempts > MAX_RECONNECTION_ATTEMPTS) {
                return;
            }
        } else {
            state.lastRetry = std::chrono::system_clock::now();
            state.reconnectionAttempts = 0;
            state.reconnectTime = INITIAL_RECONNECT_TIME;
        }

        if (!force) {
            const std::int64_t jitterMs = static_cast<std::int64_t>(gdx::Random::Default().nextInt(1000));
            delayDuration = gdx::Duration(jitterMs) + state.reconnectTime;
            const gdx::Duration doubled = state.reconnectTime * 2;
            state.reconnectTime = std::min(doubled, MAX_RECONNECT_TIME);
        }
        expectedGeneration = state.generation;
    }

    if (force) {
        std::cout << "ChatLog: A force restart seems to be requested!\n" << std::flush;
    }

    utils::Concurrency::run(
        std::string_view("MultiplayerChatRestart"),
        [force, delayDuration, expectedGeneration]() {
            auto& state = wsState();
            if (!force) {
                std::unique_lock<std::mutex> lock(state.mutex);
                const bool interrupted = state.stateCv.wait_for(lock, delayDuration, [&]() {
                    return !state.isStarted || state.generation != expectedGeneration;
                });
                if (interrupted || !state.isStarted) {
                    return;
                }
                if (state.job.isValid() && state.job.isActive()) {
                    return;
                }
            }

            utils::Job oldJob;
            std::shared_ptr<apiv2::ClientWebSocketSession> oldSession;
            {
                std::lock_guard<std::mutex> lock(state.mutex);
                if (!state.isStarted) {
                    return;
                }
                ++state.generation;
                oldJob = state.job;
                oldSession = std::move(state.session);
            }
            if (oldSession) {
                oldSession->close("Chat restart requested");
            }
            if (oldJob.isValid()) {
                oldJob.cancel(ChatRestartException());
            }

            {
                std::lock_guard<std::mutex> lock(state.mutex);
                if (!state.isStarted) {
                    return;
                }
                state.job = utils::Concurrency::run(
                    std::string_view("MultiplayerChat"), []() { startSession(); });
            }
        });
}

} // namespace unciv::logic::multiplayer::chat
