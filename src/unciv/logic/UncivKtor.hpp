#pragma once

#include "gdx/KotlinCompat.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::logic {

/**
 * Standard HTTP header field names mirroring `io.ktor.http.HttpHeaders`.
 */
namespace HttpHeaders {
inline constexpr const char* Accept = "Accept";
inline constexpr const char* Authorization = "Authorization";
inline constexpr const char* ContentLength = "Content-Length";
inline constexpr const char* ContentType = "Content-Type";
inline constexpr const char* Location = "Location";
inline constexpr const char* UserAgent = "User-Agent";
} // namespace HttpHeaders

/**
 * HTTP status code mirroring `io.ktor.http.HttpStatusCode`.
 */
struct HttpStatusCode {
    int value = 0;
    std::string description;

    HttpStatusCode() = default;
    HttpStatusCode(int statusValue, std::string statusDescription)
        : value(statusValue), description(std::move(statusDescription)) {}

    /** Returns true for 2xx HTTP status codes (`200 <= value < 300`). */
    bool isSuccess() const noexcept { return value >= 200 && value < 300; }

    /** Returns true for standard HTTP redirect status codes (301, 302, 303, 307, 308). */
    bool isRedirect() const noexcept {
        return value == 301 || value == 302 || value == 303 || value == 307 || value == 308;
    }

    /** Returns true for 5xx server error status codes (`500 <= value < 600`). */
    bool isServerError() const noexcept { return value >= 500 && value < 600; }

    std::string toString() const;

    static HttpStatusCode fromValue(int statusValue);
    static HttpStatusCode OK();
    static HttpStatusCode NotFound();

    bool operator==(const HttpStatusCode& other) const noexcept { return value == other.value; }
    bool operator!=(const HttpStatusCode& other) const noexcept { return value != other.value; }
};

/**
 * Case-insensitive HTTP headers map mirroring `io.ktor.http.Headers`.
 */
class HttpHeadersMap {
public:
    void set(std::string_view name, std::string value);
    void append(std::string_view name, std::string value);
    bool remove(std::string_view name);
    bool contains(std::string_view name) const;
    std::optional<std::string> get(std::string_view name) const;

    /** Convenience lookup returning empty optional if absent (mirrors `headers[key]`). */
    std::optional<std::string> operator[](std::string_view name) const { return get(name); }

    const gdx::OrderedMap<std::string, std::string>& entries() const noexcept { return entries_; }
    bool empty() const noexcept { return entries_.empty(); }
    std::size_t size() const noexcept { return entries_.size(); }
    void clear() { entries_.clear(); }

private:
    gdx::OrderedMap<std::string, std::string> entries_;
};

/** Download/upload progress callback mirroring Ktor `ProgressListener`. */
using HttpProgressListener =
    std::function<void(std::int64_t bytesSentTotal, std::optional<std::int64_t> contentLength)>;

/**
 * Mutable HTTP request builder mirroring `io.ktor.client.request.HttpRequestBuilder`.
 */
class HttpRequestBuilder {
public:
    std::string method = "GET";
    std::string urlString;
    std::optional<std::string> hostOverride;
    HttpHeadersMap headers;
    std::string body;
    std::int64_t requestTimeoutMillis = 10000;
    HttpProgressListener downloadProgressListener;

    /** Sets or resolves the target URL (resolving relative paths against an existing base URL). */
    void url(std::string_view value);

    /** Overrides the host component of the resolved URL (mirrors Ktor `{ host = "..." }`). */
    void setHost(std::string newHost);

    /** Sets an HTTP request header. */
    void header(std::string_view key, std::string value);

    /** Sets the `User-Agent` header. */
    void userAgent(std::string value);

    /** Sets `Authorization: Bearer <token>`. */
    void bearerAuth(std::string_view token);

    /** Sets the request timeout in milliseconds. */
    void timeout(std::int64_t millis) noexcept { requestTimeoutMillis = millis; }

    /** Registers a download body progress callback (requires `bodyProgressEnabled`). */
    void onDownload(HttpProgressListener listener);

    /** Sets the raw request body payload. */
    void setBody(std::string content) { body = std::move(content); }

    /** Computes the final request URL with any [hostOverride] applied. */
    std::string resolvedUrl() const;
};

/**
 * HTTP response mirroring `io.ktor.client.statement.HttpResponse`.
 */
class HttpResponse {
public:
    HttpStatusCode status;
    HttpHeadersMap headers;
    std::vector<std::uint8_t> bodyBytes;
    std::string requestUrl;

    /** Returns the response payload decoded as a UTF-8 string (`bodyAsText()`). */
    std::string bodyAsText() const;

    /** Returns the raw response payload bytes (`bodyAsBytes()`). */
    const std::vector<std::uint8_t>& bodyAsBytes() const noexcept { return bodyBytes; }

    /** Returns parsed `Content-Length` header if present, otherwise `bodyBytes.size()`. */
    std::optional<std::int64_t> contentLength() const;
};

/**
 * Retry plugin configuration mirroring Ktor `HttpRequestRetry`.
 */
struct HttpRequestRetryConfig {
    int maxRetries = 0;
    bool retryOnException = false;
    bool retryOnServerErrors = false;
};

/**
 * Client configuration mirroring Ktor `HttpClientConfig`.
 */
struct HttpClientConfig {
    bool followRedirects = true;
    int maxRedirects = 20;
    HttpRequestRetryConfig retryConfig;
    bool bodyProgressEnabled = false;
    std::vector<std::function<void(HttpRequestBuilder&)>> defaultRequestBlocks;

    void defaultRequest(std::function<void(HttpRequestBuilder&)> block);
    void installRetry(int maxRetriesCount,
                      bool enableRetryOnException = true,
                      bool enableRetryOnServerErrors = false);
    void installBodyProgress() noexcept { bodyProgressEnabled = true; }
};

class HttpClient;

/**
 * Prepared request statement mirroring `io.ktor.client.statement.HttpStatement`.
 */
class HttpStatement {
public:
    HttpStatement(const HttpClient* client, HttpRequestBuilder builder);

    HttpResponse execute() const;

    template <typename Callback>
    auto execute(Callback&& block) const -> decltype(block(std::declval<const HttpResponse&>())) {
        const HttpResponse response = execute();
        return block(response);
    }

private:
    const HttpClient* client_ = nullptr;
    HttpRequestBuilder builder_;
};

/**
 * Configured HTTP client mirroring `io.ktor.client.HttpClient`.
 *
 * Supports default requests, automatic redirect following, exception/5xx retry policy,
 * download progress reporting (`BodyProgress`), and derived client cloning via [config].
 */
class HttpClient {
public:
    explicit HttpClient(HttpClientConfig clientConfig = {});

    const HttpClientConfig& configuration() const noexcept { return config_; }

    /** Creates a derived client copying current settings and applying [configure] (`client.config { ... }`). */
    HttpClient config(const std::function<void(HttpClientConfig&)>& configure) const;

    HttpResponse request(const std::function<void(HttpRequestBuilder&)>& block) const;
    HttpResponse get(std::string_view url,
                     const std::function<void(HttpRequestBuilder&)>& block = {}) const;
    HttpResponse post(std::string_view url,
                      const std::function<void(HttpRequestBuilder&)>& block = {}) const;
    HttpResponse put(std::string_view url,
                     const std::function<void(HttpRequestBuilder&)>& block = {}) const;
    HttpResponse httpDelete(std::string_view url,
                            const std::function<void(HttpRequestBuilder&)>& block = {}) const;

    /** Prepares an executable statement (`client.prepareRequest { ... }.execute { ... }`). */
    HttpStatement prepareRequest(const std::function<void(HttpRequestBuilder&)>& block) const;

    /** Executes an already-populated [HttpRequestBuilder] with retry, redirect, and progress handling. */
    HttpResponse executeBuilder(HttpRequestBuilder builder) const;

private:
    HttpRequestBuilder buildRequest(const std::function<void(HttpRequestBuilder&)>& block) const;
    HttpResponse executeWithRedirects(HttpRequestBuilder builder) const;

    HttpClientConfig config_;
};

/**
 * Shared HTTP client singleton configured with redirect following, 3 exception retries,
 * body progress reporting, and the Unciv default `User-Agent`.
 *
 * Mirrors `com.unciv.logic.UncivKtor` 1:1.
 */
class UncivKtor {
public:
    /** Pluggable low-level transport executing a single HTTP hop. */
    using HttpTransport = std::function<HttpResponse(const HttpRequestBuilder&)>;

    /** Pluggable User-Agent provider (wired by UncivGame::getUserAgent once initialized). */
    using UserAgentProvider = std::function<std::string()>;

    /** Shared Ktor-equivalent HTTP client instance. */
    static HttpClient& client();

    /**
     * Wrapper for `client().get(url, block)` that returns `std::nullopt` on any exception
     * or non-2xx HTTP response status.
     */
    static std::optional<HttpResponse> getOrNull(
        std::string_view url,
        const std::function<void(HttpRequestBuilder&)>& block = {});

    /** Installs a custom HTTP transport (e.g. libcurl, Emscripten fetch, or mock in tests). */
    static void setTransport(HttpTransport transport);
    static HttpTransport getTransport();
    static void resetTransport();

    /** Installs a custom User-Agent provider mirroring `UncivGame.getUserAgent()`. */
    static void setUserAgentProvider(UserAgentProvider provider);
    static std::string getUserAgent();
    static void resetUserAgentProvider();

    /** Executes a single raw HTTP hop through the configured transport or `gdx::Gdx::net()`. */
    static HttpResponse executeSingleHop(const HttpRequestBuilder& builder);
};

} // namespace unciv::logic
