#pragma once

/**
 * Low-level HTTP + WebSocket wrapper around the APIv2 REST multiplayer interface.
 *
 * Mirrors `com.unciv.logic.multiplayer.apiv2.ApiV2Wrapper` 1:1.
 */

#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/UncivKtor.hpp"
#include "unciv/logic/multiplayer/apiv2/AuthHelper.hpp"
#include "unciv/logic/multiplayer/apiv2/Conf.hpp"
#include "unciv/logic/multiplayer/apiv2/EndpointImplementations.hpp"
#include "unciv/logic/multiplayer/apiv2/RawWebSocketSession.hpp"
#include "unciv/logic/multiplayer/apiv2/ResponseStructs.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

namespace unciv::logic::multiplayer::apiv2 {

/**
 * APIv2 exception class that is compatible with [UncivShowableException].
 */
class ApiException : public unciv::logic::UncivShowableException {
public:
    ApiErrorResponse error;

    explicit ApiException(ApiErrorResponse errorResponse);
    ~ApiException() noexcept override = default;
};

/**
 * Strips path, query parameters, and fragment from [rawUrl], returning `<scheme>://<authority>`.
 */
std::string extractBaseServerUrl(std::string_view rawUrl);

/**
 * Builds a `ws://` or `wss://` WebSocket URL from [baseUrl] and appends [pathSegment].
 */
std::string buildWebSocketUrl(std::string_view baseUrl, std::string_view pathSegment);

/**
 * API wrapper around the REST API for multiplayer game handling.
 *
 * This class should be considered an implementation detail; use [ApiV2] for public usage.
 */
class ApiV2Wrapper {
private:
    std::string baseUrlImpl_;
    std::string baseServer_;

    /** Helper replacing library cookie storages and caching credentials for session refresh. */
    AuthHelper authHelper_;

    std::atomic<bool> clientCancelled_{false};

protected:
    /** Queue to keep references to all opened WebSocket handler jobs. */
    mutable std::mutex websocketJobsMutex_;
    std::deque<utils::Job> websocketJobs_;

    /**
     * Hook executed directly after every successful login that refreshed the session cookie.
     */
    virtual void afterLogin() {}

    /**
     * Hook executed directly after every attempt to logout from the server.
     */
    virtual void afterLogout(bool success) { (void)success; }

    void markClientCancelled() noexcept { clientCancelled_.store(true); }
    bool isClientCancelled() const noexcept { return clientCancelled_.load(); }

    void addWebSocketJob(utils::Job job);
    std::deque<utils::Job> snapshotWebSocketJobs() const;

public:
    explicit ApiV2Wrapper(std::string baseUrl);
    virtual ~ApiV2Wrapper() = default;

    ApiV2Wrapper(const ApiV2Wrapper&) = delete;
    ApiV2Wrapper& operator=(const ApiV2Wrapper&) = delete;
    ApiV2Wrapper(ApiV2Wrapper&&) = delete;
    ApiV2Wrapper& operator=(ApiV2Wrapper&&) = delete;

    /** HTTP client handling server connections, defaults, timeouts, and User-Agent. */
    unciv::logic::HttpClient client;

    /** API for account management. */
    AccountsApi account;

    /** API for authentication management. */
    AuthApi auth;

    /** API for chat management. */
    ChatApi chat;

    /**
     * API for friendship management.
     * Mirrors `ApiV2Wrapper.friend` (`friend` is a reserved keyword in C++).
     */
    FriendApi friendApi;

    /** API for game management. */
    GameApi game;

    /** API for invite management. */
    InviteApi invite;

    /** API for lobby management. */
    LobbyApi lobby;

    /**
     * Start a new WebSocket connection.
     *
     * Launches [handler] asynchronously on the non-daemon thread pool once the session opens,
     * registers its job in [websocketJobs_], and invokes [jobCallback] if provided.
     */
    bool websocket(std::function<void(std::shared_ptr<ClientWebSocketSession>)> handler,
                   std::function<void(utils::Job)> jobCallback = nullptr);

    /**
     * Retrieve the currently available API version of the connected server without error handling.
     */
    VersionResponse version() const;

    const std::string& baseUrlImpl() const noexcept { return baseUrlImpl_; }
    const std::string& baseServer() const noexcept { return baseServer_; }
    AuthHelper& authHelper() noexcept { return authHelper_; }
    const AuthHelper& authHelper() const noexcept { return authHelper_; }

private:
    static unciv::logic::HttpClient buildHttpClient(const std::string& baseUrlWithSlash);
};

} // namespace unciv::logic::multiplayer::apiv2
