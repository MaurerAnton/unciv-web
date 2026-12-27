#include "unciv/logic/multiplayer/apiv2/RawWebSocketSession.hpp"

#include "unciv/logic/multiplayer/apiv2/UncivNetworkException.hpp"

#include <mutex>
#include <utility>

namespace unciv::logic::multiplayer::apiv2 {

namespace {

std::mutex& wsTransportMutex() {
    static std::mutex mtx;
    return mtx;
}

RawWebSocketTransport& wsTransportSlot() {
    static RawWebSocketTransport transport;
    return transport;
}

} // namespace

// ============================================================================
// Frame
// ============================================================================

Frame Frame::Text(std::string_view text) {
    return Frame(
        FrameType::Text,
        std::vector<std::uint8_t>(text.begin(), text.end()));
}

Frame Frame::Binary(std::vector<std::uint8_t> bytes) {
    return Frame(FrameType::Binary, std::move(bytes));
}

Frame Frame::Ping(std::vector<std::uint8_t> bytes) {
    return Frame(FrameType::Ping, std::move(bytes));
}

Frame Frame::Pong(std::vector<std::uint8_t> bytes) {
    return Frame(FrameType::Pong, std::move(bytes));
}

Frame Frame::Close(std::vector<std::uint8_t> bytes) {
    return Frame(FrameType::Close, std::move(bytes));
}

std::string Frame::readText() const {
    return std::string(reinterpret_cast<const char*>(data.data()), data.size());
}

// ============================================================================
// ClientWebSocketSession
// ============================================================================

ClientWebSocketSession::ClientWebSocketSession(
    std::string sessionUrl,
    std::shared_ptr<Channel<Frame>> incomingChannel,
    std::shared_ptr<Channel<Frame>> outgoingChannel)
    : incoming(incomingChannel ? std::move(incomingChannel) : std::make_shared<Channel<Frame>>()),
      outgoing(outgoingChannel ? std::move(outgoingChannel) : std::make_shared<Channel<Frame>>()),
      url(std::move(sessionUrl)) {}

bool ClientWebSocketSession::isActive() const noexcept {
    return active_.load() && incoming && outgoing &&
           !incoming->isClosedForReceive() && !outgoing->isClosedForSend();
}

void ClientWebSocketSession::close(const std::string& reason) {
    const bool wasActive = active_.exchange(false);
    if (outgoing) {
        outgoing->close();
    }
    if (incoming) {
        incoming->close();
    }
    if (wasActive && onClose) {
        onClose(reason);
    }
}

void ClientWebSocketSession::flush() {
    if (onFlush) {
        onFlush();
    }
}

std::pair<std::shared_ptr<ClientWebSocketSession>, std::shared_ptr<ClientWebSocketSession>>
ClientWebSocketSession::createInMemoryPair(std::string sessionUrl) {
    auto aToB = std::make_shared<Channel<Frame>>(ChannelCapacity::Unbounded);
    auto bToA = std::make_shared<Channel<Frame>>(ChannelCapacity::Unbounded);
    auto clientSide = std::make_shared<ClientWebSocketSession>(sessionUrl, bToA, aToB);
    auto serverSide = std::make_shared<ClientWebSocketSession>(std::move(sessionUrl), aToB, bToA);
    return {std::move(clientSide), std::move(serverSide)};
}

// ============================================================================
// RawWebSocketTransport hooks & uncivWebSocketRawSession
// ============================================================================

void setRawWebSocketTransport(RawWebSocketTransport transport) {
    std::lock_guard<std::mutex> lock(wsTransportMutex());
    wsTransportSlot() = std::move(transport);
}

RawWebSocketTransport getRawWebSocketTransport() {
    std::lock_guard<std::mutex> lock(wsTransportMutex());
    return wsTransportSlot();
}

void resetRawWebSocketTransport() {
    std::lock_guard<std::mutex> lock(wsTransportMutex());
    wsTransportSlot() = nullptr;
}

std::shared_ptr<ClientWebSocketSession> uncivWebSocketRawSession(
    const unciv::logic::HttpClient& client,
    const std::function<void(unciv::logic::HttpRequestBuilder&)>& block) {
    unciv::logic::HttpRequestBuilder builder;
    builder.method = "GET";
    for (const auto& defaultBlock : client.configuration().defaultRequestBlocks) {
        if (defaultBlock) {
            defaultBlock(builder);
        }
    }
    if (block) {
        block(builder);
    }

    // Ensure WebSocket protocol scheme when caller supplied an http/https or relative URL.
    if (gdx::str::startsWith(builder.urlString, "https://", true)) {
        builder.urlString.replace(0U, 8U, "wss://");
    } else if (gdx::str::startsWith(builder.urlString, "http://", true)) {
        builder.urlString.replace(0U, 7U, "ws://");
    } else if (!gdx::str::startsWith(builder.urlString, "ws://", true) &&
               !gdx::str::startsWith(builder.urlString, "wss://", true)) {
        if (!builder.urlString.empty()) {
            builder.urlString = "ws://" + builder.urlString;
        }
    }

    RawWebSocketTransport transport = getRawWebSocketTransport();
    if (!transport) {
        throw UncivNetworkException("WebSocket transport is not configured", nullptr);
    }

    std::shared_ptr<ClientWebSocketSession> session = transport(builder);
    if (!session) {
        throw UncivNetworkException("Failed to open raw WebSocket session", nullptr);
    }
    if (session->url.empty()) {
        session->url = builder.resolvedUrl();
    }

    // Mirror RawWebSocketSession.kt's outgoing close lifecycle hook.
    std::weak_ptr<ClientWebSocketSession> weakSession = session;
    if (session->outgoing) {
        session->outgoing->invokeOnClose([weakSession](std::exception_ptr) {
            if (auto locked = weakSession.lock()) {
                if (locked->incoming) {
                    locked->incoming->close();
                }
            }
        });
    }

    return session;
}

} // namespace unciv::logic::multiplayer::apiv2
