#pragma once

#include "gdx/KotlinCompat.hpp"

#include <functional>
#include <istream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace unciv::logic::multiplayer::storage {

/**
 * Lightweight synchronous/streaming HTTP helper used by multiplayer storage backends
 * and background turn checkers.
 *
 * Uses pluggable transport callbacks (falling back to `UncivKtor` / `gdx::Gdx::net()`).
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.SimpleHttp` 1:1.
 */
class SimpleHttp {
public:
    using HeaderMap = gdx::OrderedMap<std::string, std::string>;
    using SendRequestCallback =
        std::function<void(bool success, const std::string& result, std::optional<int> code)>;

    /**
     * A successful HTTP response: destroying `body` closes and releases the underlying stream.
     * Mirrors `SimpleHttp.HttpResponse`.
     */
    struct HttpResponse {
        int code = 0;
        std::unique_ptr<std::istream> body;

        HttpResponse() = default;
        HttpResponse(int statusCode, std::unique_ptr<std::istream> bodyStream)
            : code(statusCode), body(std::move(bodyStream)) {}
    };

    /**
     * Thrown by [openStream] on a bad URL or error HTTP response.
     * [code] is `std::nullopt` when no HTTP status code was received.
     *
     * Mirrors `SimpleHttp.HttpStatusException`.
     */
    class HttpStatusException : public std::runtime_error {
    public:
        std::optional<int> code;

        HttpStatusException(std::optional<int> statusCode, std::string errorMessage);
        ~HttpStatusException() noexcept override;

        const std::string& message() const noexcept { return message_; }
        const char* what() const noexcept override { return message_.c_str(); }

    private:
        std::string message_;
    };

    /**
     * Pluggable streaming transport invoked by [openStream] when registered.
     * Receives (method, resolvedUrl, content, timeoutMs, mergedHeaders).
     */
    using StreamTransport = std::function<HttpResponse(const std::string& method,
                                                       const std::string& url,
                                                       const std::string& content,
                                                       int timeout,
                                                       const HeaderMap& headers)>;

    /** Pluggable local IP address resolver for [getIpAddress]. */
    using IpAddressProvider = std::function<std::optional<std::string>()>;

    static constexpr const char* kMethodGet = "GET";
    static constexpr const char* kMethodPut = "PUT";
    static constexpr const char* kMethodPost = "POST";
    static constexpr const char* kMethodDelete = "DELETE";

    static void sendGetRequest(const std::string& url,
                               int timeout = 5000,
                               const std::optional<HeaderMap>& header = std::nullopt,
                               const SendRequestCallback& action = {});

    static void sendRequest(const std::string& method,
                            const std::string& url,
                            const std::string& content,
                            int timeout = 5000,
                            const std::optional<HeaderMap>& header = std::nullopt,
                            const SendRequestCallback& action = {});

    /** Convenience overloads accepting `std::unordered_map<std::string, std::string>`. */
    static void sendGetRequest(const std::string& url,
                               int timeout,
                               const std::unordered_map<std::string, std::string>& header,
                               const SendRequestCallback& action);

    static void sendRequest(const std::string& method,
                            const std::string& url,
                            const std::string& content,
                            int timeout,
                            const std::unordered_map<std::string, std::string>& header,
                            const SendRequestCallback& action);

    /**
     * Sends an HTTP request and returns an [HttpResponse] containing the status code
     * and readable body stream.
     *
     * @throws HttpStatusException on a bad URL or error response (with error body as message).
     */
    static HttpResponse openStream(const std::string& method,
                                   const std::string& url,
                                   const std::string& content,
                                   int timeout = 5000,
                                   const std::optional<HeaderMap>& header = std::nullopt);

    /** Returns the outbound local IPv4 address via UDP route lookup, or `std::nullopt`. */
    static std::optional<std::string> getIpAddress();

    // Transport and IP provider hooks
    static void setStreamTransport(StreamTransport transport);
    static StreamTransport getStreamTransport();
    static void resetStreamTransport();

    static void setIpAddressProvider(IpAddressProvider provider);
    static IpAddressProvider getIpAddressProvider();
    static void resetIpAddressProvider();
};

} // namespace unciv::logic::multiplayer::storage
