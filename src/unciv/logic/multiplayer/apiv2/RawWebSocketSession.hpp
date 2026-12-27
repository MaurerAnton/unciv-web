#pragma once

/**
 * Engine-independent raw WebSocket session primitives and Ktor-compatible channel abstractions.
 *
 * Mirrors `com.unciv.logic.multiplayer.apiv2.RawWebSocketSession` 1:1.
 */

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/UncivKtor.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::logic::multiplayer::apiv2 {

/**
 * WebSocket frame types mirroring `io.ktor.websocket.FrameType`.
 */
enum class FrameType {
    Text,
    Binary,
    Close,
    Ping,
    Pong
};

/**
 * WebSocket frame mirroring `io.ktor.websocket.Frame`.
 */
struct Frame {
    FrameType frameType = FrameType::Text;
    std::vector<std::uint8_t> data;

    Frame() = default;
    Frame(FrameType type, std::vector<std::uint8_t> payload)
        : frameType(type), data(std::move(payload)) {}

    static Frame Text(std::string_view text);
    static Frame Binary(std::vector<std::uint8_t> bytes);
    static Frame Ping(std::vector<std::uint8_t> bytes = {});
    static Frame Pong(std::vector<std::uint8_t> bytes = {});
    static Frame Close(std::vector<std::uint8_t> bytes = {});

    std::string readText() const;

    bool operator==(const Frame& other) const = default;
    bool operator!=(const Frame& other) const = default;
};

/**
 * Exception thrown when receiving from a closed [Channel], mirroring
 * `kotlinx.coroutines.channels.ClosedReceiveChannelException`.
 */
class ClosedReceiveChannelException : public std::runtime_error {
public:
    explicit ClosedReceiveChannelException(const std::string& message = "Channel was closed")
        : std::runtime_error(message) {}
};

/**
 * Exception thrown when sending to a closed [Channel], mirroring
 * `kotlinx.coroutines.channels.ClosedSendChannelException`.
 */
class ClosedSendChannelException : public std::runtime_error {
public:
    explicit ClosedSendChannelException(const std::string& message = "Channel was closed for send")
        : std::runtime_error(message) {}
};

/**
 * Special channel capacity presets mirroring `kotlinx.coroutines.channels.Channel` constants.
 */
enum class ChannelCapacity : int {
    Rendezvous = 0,
    Conflated = -1,
    Unbounded = -2
};

/**
 * Thread-safe message channel mirroring `kotlinx.coroutines.channels.Channel<T>`
 * (`SendChannel<T>` and `ReceiveChannel<T>`).
 */
template <typename T>
class Channel {
public:
    explicit Channel(ChannelCapacity capacity = ChannelCapacity::Unbounded)
        : capacity_(static_cast<int>(capacity)) {}

    explicit Channel(int explicitCapacity) : capacity_(explicitCapacity) {}

    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;
    Channel(Channel&&) = delete;
    Channel& operator=(Channel&&) = delete;

    void send(T value) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (closed_) {
            throw ClosedSendChannelException("Channel was closed for send");
        }
        if (capacity_ == static_cast<int>(ChannelCapacity::Conflated)) {
            queue_.clear();
            queue_.push_back(std::move(value));
            cvNotEmpty_.notify_one();
            return;
        }
        if (capacity_ >= 0) {
            const std::size_t maxBuffered = (capacity_ == 0) ? 1U : static_cast<std::size_t>(capacity_);
            cvNotFull_.wait(lock, [&]() { return closed_ || queue_.size() < maxBuffered; });
            if (closed_) {
                throw ClosedSendChannelException("Channel was closed for send");
            }
        }
        queue_.push_back(std::move(value));
        cvNotEmpty_.notify_one();
    }

    bool trySend(T value) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (closed_) return false;
        if (capacity_ == static_cast<int>(ChannelCapacity::Conflated)) {
            queue_.clear();
            queue_.push_back(std::move(value));
            cvNotEmpty_.notify_one();
            return true;
        }
        if (capacity_ >= 0) {
            const std::size_t maxBuffered = (capacity_ == 0) ? 1U : static_cast<std::size_t>(capacity_);
            if (queue_.size() >= maxBuffered) return false;
        }
        queue_.push_back(std::move(value));
        cvNotEmpty_.notify_one();
        return true;
    }

    T receive() {
        std::unique_lock<std::mutex> lock(mutex_);
        cvNotEmpty_.wait(lock, [&]() { return !queue_.empty() || closed_; });
        if (queue_.empty()) {
            throw ClosedReceiveChannelException("Channel was closed");
        }
        T item = std::move(queue_.front());
        queue_.pop_front();
        cvNotFull_.notify_one();
        return item;
    }

    std::optional<T> tryReceive() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.empty()) return std::nullopt;
        T item = std::move(queue_.front());
        queue_.pop_front();
        cvNotFull_.notify_one();
        return item;
    }

    /**
     * Waits up to [timeout] for an item. Throws [ClosedReceiveChannelException] if the channel
     * closes while empty, or returns `std::nullopt` if [timeout] expires first.
     */
    std::optional<T> receiveWithTimeout(gdx::Duration timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        const bool ready = cvNotEmpty_.wait_for(
            lock, timeout, [&]() { return !queue_.empty() || closed_; });
        if (!ready) {
            return std::nullopt;
        }
        if (queue_.empty()) {
            throw ClosedReceiveChannelException("Channel was closed");
        }
        T item = std::move(queue_.front());
        queue_.pop_front();
        cvNotFull_.notify_one();
        return item;
    }

    bool close(std::exception_ptr cause = nullptr) {
        std::vector<std::function<void(std::exception_ptr)>> handlers;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) return false;
            closed_ = true;
            closeCause_ = std::move(cause);
            handlers.swap(onCloseHandlers_);
        }
        cvNotEmpty_.notify_all();
        cvNotFull_.notify_all();
        for (const auto& handler : handlers) {
            if (handler) {
                handler(closeCause_);
            }
        }
        return true;
    }

    bool isClosedForSend() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return closed_;
    }

    bool isClosedForReceive() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return closed_ && queue_.empty();
    }

    void invokeOnClose(std::function<void(std::exception_ptr)> handler) {
        if (!handler) return;
        std::exception_ptr existingCause;
        bool alreadyClosed = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) {
                alreadyClosed = true;
                existingCause = closeCause_;
            } else {
                onCloseHandlers_.push_back(std::move(handler));
                return;
            }
        }
        if (alreadyClosed) {
            handler(existingCause);
        }
    }

private:
    int capacity_ = static_cast<int>(ChannelCapacity::Unbounded);
    mutable std::mutex mutex_;
    std::condition_variable cvNotEmpty_;
    std::condition_variable cvNotFull_;
    std::deque<T> queue_;
    bool closed_ = false;
    std::exception_ptr closeCause_;
    std::vector<std::function<void(std::exception_ptr)>> onCloseHandlers_;
};

/**
 * Raw client WebSocket session mirroring `io.ktor.client.plugins.websocket.ClientWebSocketSession`.
 */
class ClientWebSocketSession {
public:
    std::shared_ptr<Channel<Frame>> incoming;
    std::shared_ptr<Channel<Frame>> outgoing;
    std::string url;

    std::function<void()> onFlush;
    std::function<void(const std::string&)> onClose;

    explicit ClientWebSocketSession(std::string sessionUrl = "",
                                    std::shared_ptr<Channel<Frame>> incomingChannel = nullptr,
                                    std::shared_ptr<Channel<Frame>> outgoingChannel = nullptr);

    bool isActive() const noexcept;
    void close(const std::string& reason = "");
    void flush();

    /**
     * Creates a connected pair of in-memory sessions where `first->outgoing == second->incoming`
     * and `second->outgoing == first->incoming`.
     */
    static std::pair<std::shared_ptr<ClientWebSocketSession>,
                     std::shared_ptr<ClientWebSocketSession>>
    createInMemoryPair(std::string sessionUrl = "ws://localhost/api/v2/ws");

private:
    std::atomic<bool> active_{true};
};

/** Pluggable low-level transport opening a raw WebSocket session. */
using RawWebSocketTransport =
    std::function<std::shared_ptr<ClientWebSocketSession>(const unciv::logic::HttpRequestBuilder&)>;

/** Installs a custom WebSocket transport (platform socket implementation or test double). */
void setRawWebSocketTransport(RawWebSocketTransport transport);
RawWebSocketTransport getRawWebSocketTransport();
void resetRawWebSocketTransport();

/**
 * Opens a raw WebSocket session without installing Ktor's default control-frame processing.
 *
 * Mirrors `HttpClient.uncivWebSocketRawSession` in `RawWebSocketSession.kt` 1:1.
 */
std::shared_ptr<ClientWebSocketSession> uncivWebSocketRawSession(
    const unciv::logic::HttpClient& client,
    const std::function<void(unciv::logic::HttpRequestBuilder&)>& block);

} // namespace unciv::logic::multiplayer::apiv2
