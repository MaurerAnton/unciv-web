#include "unciv/logic/multiplayer/apiv2/ApiV2.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/event/EventBus.hpp"
#include "unciv/logic/multiplayer/apiv2/JsonSerializers.hpp"
#include "unciv/logic/multiplayer/apiv2/UncivNetworkException.hpp"
#include "unciv/logic/multiplayer/apiv2/WebSocketStructs.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <stdexcept>
#include <thread>
#include <unordered_set>
#include <utility>

namespace unciv::logic::multiplayer::apiv2 {

namespace {

std::mutex& apiV2HooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ApiV2::RuntimeHooks& apiV2HooksSlot() {
    static ApiV2::RuntimeHooks hooks;
    return hooks;
}

std::string bytesToHex(const std::vector<std::uint8_t>& bytes) {
    static constexpr char kHex[16] = {
        '0', '1', '2', '3', '4', '5', '6', '7',
        '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'
    };
    std::string out;
    out.reserve(bytes.size() * 2U);
    for (std::uint8_t b : bytes) {
        out.push_back(kHex[(b >> 4U) & 0x0FU]);
        out.push_back(kHex[b & 0x0FU]);
    }
    return out;
}

[[noreturn]] void throwDefaultFileNotFound() {
    ApiV2::RuntimeHooks hooks = ApiV2::getRuntimeHooks();
    if (hooks.throwFileNotFound) {
        hooks.throwFileNotFound();
    }
    throw unciv::logic::UncivShowableException(
        "File could not be found on the multiplayer server", nullptr);
}

} // namespace

// ============================================================================
// GameDetails
// ============================================================================

std::string GameDetails::toString() const {
    return "GameDetails(gameUUID=" + gameUUID.toString() +
           ", chatRoomUUID=" + chatRoomUUID.toString() +
           ", dataID=" + std::to_string(dataID) + ", name=" + name + ")";
}

nlohmann::json GameDetails::toJson() const {
    return nlohmann::json{
        {"game_uuid", UUIDSerializer::serialize(gameUUID)},
        {"chat_room_uuid", UUIDSerializer::serialize(chatRoomUUID)},
        {"data_id", dataID},
        {"name", name}
    };
}

GameDetails GameDetails::fromJson(const nlohmann::json& j) {
    if (!j.is_object()) {
        throw std::invalid_argument("Expected JSON object for GameDetails");
    }
    if (!j.contains("game_uuid") || !j.at("game_uuid").is_string() ||
        !j.contains("chat_room_uuid") || !j.at("chat_room_uuid").is_string() ||
        !j.contains("data_id") || !j.at("data_id").is_number_integer() ||
        !j.contains("name") || !j.at("name").is_string()) {
        throw std::invalid_argument("Invalid GameDetails JSON payload");
    }
    return GameDetails(
        UUIDSerializer::deserialize(j.at("game_uuid").get<std::string>()),
        UUIDSerializer::deserialize(j.at("chat_room_uuid").get<std::string>()),
        j.at("data_id").get<std::int64_t>(),
        j.at("name").get<std::string>());
}

void to_json(nlohmann::json& j, const GameDetails& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GameDetails& value) { value = GameDetails::fromJson(j); }

// ============================================================================
// ApiV2 RuntimeHooks
// ============================================================================

void ApiV2::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(apiV2HooksMutex());
    apiV2HooksSlot() = std::move(hooks);
}

ApiV2::RuntimeHooks ApiV2::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(apiV2HooksMutex());
    return apiV2HooksSlot();
}

void ApiV2::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(apiV2HooksMutex());
    apiV2HooksSlot() = RuntimeHooks{};
}

// ============================================================================
// ApiV2 Lifecycle
// ============================================================================

ApiV2::ApiV2(std::string baseUrl)
    : ApiV2Wrapper(baseUrl), baseUrl_(std::move(baseUrl)) {}

ApiV2::~ApiV2() {
    disposeInternal();
}

std::shared_ptr<Channel<std::shared_ptr<unciv::logic::event::Event>>>
ApiV2::getWebSocketEventChannel() {
    // Use CONFLATED channels to avoid accumulating unbounded memory for large payloads.
    auto channel = std::make_shared<Channel<std::shared_ptr<unciv::logic::event::Event>>>(
        ChannelCapacity::Conflated);
    std::lock_guard<std::mutex> lock(eventChannelsMutex_);
    eventChannelList_.push_back(channel);
    return channel;
}

void ApiV2::initialize(std::optional<std::pair<std::string, std::string>> credentials) {
    bool needsCheck = false;
    {
        std::lock_guard<std::mutex> lock(compatibilityMutex_);
        needsCheck = !compatibilityCheck_.has_value();
    }
    if (needsCheck) {
        isCompatible();
    }
    if (!isCompatible()) {
        utils::Log::error(
            "Incompatible API detected at '%s'! Further APIv2 usage will most likely break!",
            baseUrl_);
    }

    if (credentials.has_value()) {
        if (!auth.login(credentials->first, credentials->second, true)) {
            utils::Log::debug(
                "Login failed using provided credentials (username '%s')",
                credentials->first);
        } else {
            lastSuccessfulAuthentication_.set(std::chrono::system_clock::now());
            utils::Concurrency::run([this]() {
                if (!disposed_.load()) {
                    refreshGameDetails();
                }
            });
        }
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.onInitialized) {
        hooks.onInitialized(*this);
    }
    initialized_.store(true);
}

bool ApiV2::isAuthenticated() const {
    const auto lastAuth = lastSuccessfulAuthentication_.get();
    return lastAuth.has_value() &&
           (*lastAuth + DEFAULT_SESSION_TIMEOUT) > std::chrono::system_clock::now();
}

void ApiV2::dispose() {
    disposeInternal();
}

void ApiV2::disposeInternal() {
    if (disposed_.exchange(true)) {
        return;
    }

    disableReconnecting();
    {
        std::lock_guard<std::mutex> lock(sendChannelMutex_);
        if (sendChannel_) {
            sendChannel_->close();
            sendChannel_.reset();
        }
    }
    pingStopCv_.notify_all();

    {
        std::lock_guard<std::mutex> lock(eventChannelsMutex_);
        for (const auto& channel : eventChannelList_) {
            if (channel) {
                channel->close();
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(pongMutex_);
        for (auto& [_, receiver] : pongReceivers_) {
            if (receiver) {
                receiver->close();
            }
        }
        pongReceivers_.clear();
    }

    const auto jobs = snapshotWebSocketJobs();
    for (const auto& job : jobs) {
        if (job.isValid()) {
            job.cancel();
        }
    }
    for (const auto& job : jobs) {
        if (job.isValid()) {
            job.join();
        }
    }

    markClientCancelled();
}

// ============================================================================
// Compatibility
// ============================================================================

bool ApiV2::isCompatible(bool update) {
    if (!update) {
        std::lock_guard<std::mutex> lock(compatibilityMutex_);
        if (compatibilityCheck_.has_value()) {
            return *compatibilityCheck_;
        }
    }

    const bool versionInfo = [&]() -> bool {
        try {
            const unciv::logic::HttpResponse r = client.get("api/version");
            if (!r.status.isSuccess()) {
                return false;
            }
            const VersionResponse b = VersionResponse::fromJson(nlohmann::json::parse(r.bodyAsText()));
            return b.version == 2;
        } catch (const std::invalid_argument&) {
            return false;
        } catch (const nlohmann::json::exception&) {
            return false;
        } catch (const unciv::json::SerializationException&) {
            return false;
        } catch (const std::exception& e) {
            utils::Log::error(
                "Unexpected exception calling version endpoint for '%s': %s",
                baseUrl_,
                e.what());
            return false;
        } catch (...) {
            utils::Log::error("Unexpected exception calling version endpoint for '%s'", baseUrl_);
            return false;
        }
    }();

    if (!versionInfo) {
        std::lock_guard<std::mutex> lock(compatibilityMutex_);
        compatibilityCheck_ = false;
        return false;
    }

    const bool websocketSupport = [&]() -> bool {
        try {
            const unciv::logic::HttpResponse r = client.get("api/v2/ws");
            if (r.status.isSuccess()) {
                utils::Log::error(
                    "Websocket endpoint from '%s' accepted unauthenticated request",
                    baseUrl_);
                return false;
            }
            const ApiErrorResponse b =
                ApiErrorResponse::fromJson(nlohmann::json::parse(r.bodyAsText()));
            return b.statusCode == ApiStatusCode::Unauthenticated;
        } catch (const std::invalid_argument&) {
            return false;
        } catch (const nlohmann::json::exception&) {
            return false;
        } catch (const unciv::json::SerializationException&) {
            return false;
        } catch (const std::exception& e) {
            utils::Log::error(
                "Unexpected exception calling WebSocket endpoint for '%s': %s",
                baseUrl_,
                e.what());
            return false;
        } catch (...) {
            utils::Log::error("Unexpected exception calling WebSocket endpoint for '%s'", baseUrl_);
            return false;
        }
    }();

    {
        std::lock_guard<std::mutex> lock(compatibilityMutex_);
        compatibilityCheck_ = websocketSupport;
    }
    return websocketSupport;
}

// ============================================================================
// Game details caching
// ============================================================================

GameDetails ApiV2::getGameDetails(const utils::UUID& gameId) {
    {
        std::lock_guard<std::mutex> lock(gameDetailsMutex_);
        const auto it = gameDetails_.find(gameId);
        if (it != gameDetails_.end() &&
            (it->second.refreshed + DEFAULT_CACHE_EXPIRY) > std::chrono::system_clock::now()) {
            return it->second.to();
        }
    }

    refreshGameDetails();

    {
        std::lock_guard<std::mutex> lock(gameDetailsMutex_);
        const auto it = gameDetails_.find(gameId);
        if (it != gameDetails_.end()) {
            return it->second.to();
        }
    }

    throwDefaultFileNotFound();
}

void ApiV2::refreshGameDetails() {
    const auto currentGamesOpt = game.list();
    if (!currentGamesOpt.has_value()) {
        throw UncivNetworkException("Failed to retrieve game list from server", nullptr);
    }

    const auto& currentGames = *currentGamesOpt;
    std::unordered_set<utils::UUID> currentIds;
    currentIds.reserve(currentGames.size());
    for (const auto& g : currentGames) {
        currentIds.insert(g.gameUUID);
    }

    const gdx::Instant now = std::chrono::system_clock::now();
    std::lock_guard<std::mutex> lock(gameDetailsMutex_);
    for (auto it = gameDetails_.begin(); it != gameDetails_.end();) {
        if (currentIds.find(it->first) == currentIds.end()) {
            it = gameDetails_.erase(it);
        } else {
            ++it;
        }
    }
    for (const auto& g : currentGames) {
        gameDetails_[g.gameUUID] = TimedGameDetails{
            now, g.gameUUID, g.chatRoomUUID, g.gameDataID, g.name
        };
    }
}

// ============================================================================
// WebSocket functionality
// ============================================================================

bool ApiV2::sendText(const std::string& text, bool suppress) {
    std::shared_ptr<Channel<Frame>> channel;
    {
        std::lock_guard<std::mutex> lock(sendChannelMutex_);
        channel = sendChannel_;
    }

    if (!channel) {
        utils::Log::debug("No WebSocket connection, can't send text frame to server: '%s'", text);
        if (suppress) {
            return false;
        }
        throw UncivNetworkException("WebSocket not connected", nullptr);
    }

    try {
        channel->send(Frame::Text(text));
    } catch (const std::exception& e) {
        utils::Log::debug("Sending text via WebSocket failed: %s", e.what());
        if (!suppress) {
            throw UncivNetworkException(std::current_exception());
        }
        return false;
    } catch (...) {
        utils::Log::debug("Sending text via WebSocket failed with unknown error");
        if (!suppress) {
            throw UncivNetworkException(std::current_exception());
        }
        return false;
    }
    return true;
}

bool ApiV2::sendPing(int size) {
    std::vector<std::uint8_t> body(size > 0 ? static_cast<std::size_t>(size) : 0U);
    if (!body.empty()) {
        utils::SecureRandom rng;
        rng.nextBytes(body);
    }
    return sendPing(body);
}

bool ApiV2::sendPing(const std::vector<std::uint8_t>& content) {
    std::shared_ptr<Channel<Frame>> channel;
    {
        std::lock_guard<std::mutex> lock(sendChannelMutex_);
        channel = sendChannel_;
    }
    if (!channel) {
        return false;
    }
    channel->send(Frame::Ping(content));
    return true;
}

bool ApiV2::sendPong(const std::vector<std::uint8_t>& content) {
    std::shared_ptr<Channel<Frame>> channel;
    {
        std::lock_guard<std::mutex> lock(sendChannelMutex_);
        channel = sendChannel_;
    }
    if (!channel) {
        return false;
    }
    channel->send(Frame::Pong(content));
    return true;
}

std::optional<double> ApiV2::awaitPing(int size, std::optional<gdx::Duration> timeout) {
    if (size < 2) {
        throw std::invalid_argument("Size too small to identify ping responses uniquely");
    }

    std::vector<std::uint8_t> body(static_cast<std::size_t>(size));
    utils::SecureRandom rng;
    rng.nextBytes(body);

    const std::string key = bytesToHex(body);
    auto channel = std::make_shared<Channel<std::optional<std::exception_ptr>>>(
        ChannelCapacity::Rendezvous);
    {
        std::lock_guard<std::mutex> lock(pongMutex_);
        pongReceivers_[key] = channel;
    }

    struct CleanupGuard {
        std::mutex& mutex;
        std::unordered_map<std::string,
                           std::shared_ptr<Channel<std::optional<std::exception_ptr>>>>& map;
        const std::string& key;
        std::shared_ptr<Channel<std::optional<std::exception_ptr>>> channel;
        ~CleanupGuard() {
            if (channel) {
                channel->close();
            }
            std::lock_guard<std::mutex> lock(mutex);
            map.erase(key);
        }
    } cleanup{pongMutex_, pongReceivers_, key, channel};

    try {
        const auto start = std::chrono::steady_clock::now();
        if (!sendPing(body)) {
            return std::nullopt;
        }

        std::optional<std::exception_ptr> receivedException;
        if (timeout.has_value()) {
            auto maybeVal = channel->receiveWithTimeout(*timeout);
            if (!maybeVal.has_value()) {
                return std::nullopt;
            }
            receivedException = std::move(*maybeVal);
        } else {
            receivedException = channel->receive();
        }

        channel->close();
        if (receivedException.has_value() && *receivedException) {
            std::rethrow_exception(*receivedException);
        }
        const auto elapsedNanos =
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - start)
                .count();
        return static_cast<double>(elapsedNanos) / 1e6;
    } catch (const ClosedReceiveChannelException&) {
        return std::nullopt;
    }
}

void ApiV2::onPong(const std::vector<std::uint8_t>& content) {
    std::shared_ptr<Channel<std::optional<std::exception_ptr>>> receiver;
    {
        std::lock_guard<std::mutex> lock(pongMutex_);
        const auto it = pongReceivers_.find(bytesToHex(content));
        if (it != pongReceivers_.end()) {
            receiver = it->second;
        }
    }
    if (receiver) {
        receiver->trySend(std::nullopt);
    }
}

void ApiV2::handleWebSocket(std::shared_ptr<ClientWebSocketSession> session) {
    if (!session || !session->incoming || !session->outgoing) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(sendChannelMutex_);
        if (sendChannel_) {
            sendChannel_->close();
        }
        sendChannel_ = session->outgoing;
    }
    pingStopCv_.notify_all();

    auto currentChannel = session->outgoing;
    utils::Job pingJob = utils::Concurrency::run([this, currentChannel]() {
        while (!disposed_.load()) {
            {
                std::lock_guard<std::mutex> lock(sendChannelMutex_);
                if (!sendChannel_ || sendChannel_ != currentChannel) {
                    break;
                }
            }

            try {
                sendPing();
            } catch (const std::exception& e) {
                utils::Log::debug("Failed to send WebSocket ping: %s", e.what());
                utils::Concurrency::run([this]() {
                    if (reconnectWebSocket_.load() && !disposed_.load()) {
                        websocket([this](std::shared_ptr<ClientWebSocketSession> newSession) {
                            handleWebSocket(std::move(newSession));
                        });
                    }
                });
            }

            std::unique_lock<std::mutex> lock(sendChannelMutex_);
            pingStopCv_.wait_for(lock, DEFAULT_WEBSOCKET_PING_FREQUENCY, [&]() {
                return disposed_.load() || !sendChannel_ || sendChannel_ != currentChannel;
            });
        }
        utils::Log::debug("It looks like the WebSocket channel has been replaced");
    });
    addWebSocketJob(std::move(pingJob));

    auto closeCurrentChannel = [this]() {
        std::lock_guard<std::mutex> lock(sendChannelMutex_);
        if (sendChannel_) {
            sendChannel_->close();
        }
    };

    try {
        while (!disposed_.load()) {
            const Frame incomingFrame = session->incoming->receive();
            switch (incomingFrame.frameType) {
                case FrameType::Ping:
                    sendPong(incomingFrame.data);
                    break;
                case FrameType::Pong:
                    onPong(incomingFrame.data);
                    break;
                case FrameType::Close:
                    throw ClosedReceiveChannelException("Received CLOSE frame via WebSocket");
                case FrameType::Binary:
                    utils::Log::debug(
                        "Received binary packet of size %s which can't be parsed at the moment",
                        incomingFrame.data.size());
                    break;
                case FrameType::Text: {
                    try {
                        const std::string text = incomingFrame.readText();
                        const std::shared_ptr<WebSocketMessage> msg =
                            WebSocketMessageSerializer::deserializeFromString(text);
                        utils::Log::debug(
                            "Incoming WebSocket message %s: %s",
                            msg->typeName(),
                            msg->toString());
                        if (msg->getType() == WebSocketMessageType::InvalidMessage) {
                            utils::Log::debug("Received 'InvalidMessage' from WebSocket connection");
                        } else {
                            const auto* withContent =
                                dynamic_cast<const WebSocketMessageWithContent*>(msg.get());
                            if (withContent != nullptr) {
                                std::shared_ptr<unciv::logic::event::Event> eventPtr =
                                    withContent->cloneContent();
                                utils::Concurrency::runOnGLThread([eventPtr]() {
                                    unciv::logic::event::EventBus::send(*eventPtr);
                                });

                                std::vector<
                                    std::shared_ptr<Channel<std::shared_ptr<unciv::logic::event::Event>>>>
                                    channelsSnapshot;
                                {
                                    std::lock_guard<std::mutex> lock(eventChannelsMutex_);
                                    channelsSnapshot = eventChannelList_;
                                }
                                for (const auto& ch : channelsSnapshot) {
                                    utils::Concurrency::run([this, ch, eventPtr]() {
                                        try {
                                            ch->send(eventPtr);
                                        } catch (const ClosedSendChannelException&) {
                                            std::this_thread::sleep_for(std::chrono::milliseconds(10));
                                            std::lock_guard<std::mutex> lock(eventChannelsMutex_);
                                            eventChannelList_.erase(
                                                std::remove(eventChannelList_.begin(),
                                                            eventChannelList_.end(),
                                                            ch),
                                                eventChannelList_.end());
                                        } catch (const std::exception& t) {
                                            utils::Log::debug(
                                                "Sending event to event channel failed: %s",
                                                t.what());
                                            std::this_thread::sleep_for(std::chrono::milliseconds(10));
                                            std::lock_guard<std::mutex> lock(eventChannelsMutex_);
                                            eventChannelList_.erase(
                                                std::remove(eventChannelList_.begin(),
                                                            eventChannelList_.end(),
                                                            ch),
                                                eventChannelList_.end());
                                        }
                                    });
                                }
                            }
                        }
                    } catch (const std::exception& e) {
                        utils::Log::error("%s", e.what());
                    }
                    break;
                }
            }
        }
    } catch (const ClosedReceiveChannelException& e) {
        utils::Log::debug("The WebSocket channel was closed: %s", e.what());
        closeCurrentChannel();
        session->close();
        session->flush();
        pingStopCv_.notify_all();
        utils::Concurrency::run([this]() {
            if (reconnectWebSocket_.load() && !disposed_.load()) {
                websocket([this](std::shared_ptr<ClientWebSocketSession> newSession) {
                    handleWebSocket(std::move(newSession));
                });
            }
        });
    } catch (const utils::CancellationException& e) {
        utils::Log::debug("WebSocket coroutine was cancelled, closing connection: %s", e.what());
        closeCurrentChannel();
        session->close();
        session->flush();
        pingStopCv_.notify_all();
    } catch (const std::exception& e) {
        utils::Log::error("Error while handling a WebSocket connection: %s", e.what());
        closeCurrentChannel();
        session->close();
        session->flush();
        pingStopCv_.notify_all();
        utils::Concurrency::run([this]() {
            if (reconnectWebSocket_.load() && !disposed_.load()) {
                websocket([this](std::shared_ptr<ClientWebSocketSession> newSession) {
                    handleWebSocket(std::move(newSession));
                });
            }
        });
        throw;
    }
}

std::optional<double> ApiV2::ensureConnectedWebSocket(
    gdx::Duration timeout,
    std::function<void(utils::Job)> jobCallback) {
    std::optional<double> pingMeasurement;
    try {
        pingMeasurement = awaitPing(2, timeout);
    } catch (const std::exception& e) {
        utils::Log::debug("Error while ensuring connected WebSocket: %s", e.what());
        pingMeasurement = std::nullopt;
    }

    if (!pingMeasurement.has_value()) {
        websocket(
            [this](std::shared_ptr<ClientWebSocketSession> session) {
                handleWebSocket(std::move(session));
            },
            std::move(jobCallback));
    }
    return pingMeasurement;
}

// ============================================================================
// Session functionality
// ============================================================================

void ApiV2::afterLogin() {
    enableReconnecting();
    const auto me = account.get(false, true);
    if (me.has_value()) {
        if (UncivGame::isCurrentInitialized()) {
            auto& multiplayerSettings = UncivGame::current().settings.multiplayer;
            utils::Log::error(
                "Updating user ID from %s to %s. This is no error. But you may need the old ID to be able to access your old multiplayer saves.",
                multiplayerSettings.getUserId(),
                me->uuid.toString());
            multiplayerSettings.setUserId(me->uuid.toString());
            UncivGame::current().settings.save();
        }
        ensureConnectedWebSocket();
    }
    ApiV2Wrapper::afterLogin();
}

void ApiV2::afterLogout(bool success) {
    disableReconnecting();
    {
        std::lock_guard<std::mutex> lock(sendChannelMutex_);
        if (sendChannel_) {
            sendChannel_->close();
        }
    }
    pingStopCv_.notify_all();

    if (success) {
        {
            std::lock_guard<std::mutex> lock(eventChannelsMutex_);
            for (const auto& channel : eventChannelList_) {
                if (channel) {
                    channel->close();
                }
            }
        }
        const auto jobs = snapshotWebSocketJobs();
        for (const auto& job : jobs) {
            if (job.isValid()) {
                job.cancel();
            }
        }
    }
    ApiV2Wrapper::afterLogout(success);
}

bool ApiV2::refreshSession(bool ignoreLastCredentials) {
    if (!ignoreLastCredentials) {
        return false;
    }

    std::string username;
    std::string password;
    if (UncivGame::isCurrentInitialized()) {
        const auto& mpSettings = UncivGame::current().settings.multiplayer;
        username = mpSettings.userName;
        const RuntimeHooks hooks = getRuntimeHooks();
        const std::string serverUrl =
            hooks.getMultiplayerServerUrl ? hooks.getMultiplayerServerUrl() : mpSettings.getServer();
        password = mpSettings.getPassword(serverUrl).value_or("");
    }

    const bool success = auth.login(username, password, true);
    if (success) {
        lastSuccessfulAuthentication_.set(std::chrono::system_clock::now());
    }
    return success;
}

} // namespace unciv::logic::multiplayer::apiv2
