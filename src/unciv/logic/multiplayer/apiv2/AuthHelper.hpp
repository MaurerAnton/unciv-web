#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/UncivKtor.hpp"
#include "unciv/logic/multiplayer/apiv2/Conf.hpp"

#include <concepts>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::logic::multiplayer::apiv2 {

inline constexpr const char* COOKIE_HEADER = "Cookie";
inline constexpr const char* SET_COOKIE_HEADER = "Set-Cookie";

/**
 * Cookie value encoding modes mirroring `io.ktor.http.CookieEncoding`.
 */
enum class CookieEncoding {
    Raw,
    Dquotes,
    UriEncoding,
    Base64Encoding
};

/**
 * Encodes a cookie value using the specified [CookieEncoding], mirroring
 * `io.ktor.http.encodeCookieValue`.
 */
std::string encodeCookieValue(std::string_view value,
                              CookieEncoding encoding = CookieEncoding::Raw);

/**
 * Parsed HTTP `Set-Cookie` entry mirroring `io.ktor.http.Cookie`.
 */
struct ParsedCookie {
    std::string name;
    std::string value;
    std::optional<int> maxAge = std::nullopt;
    std::optional<std::string> path = std::nullopt;
    std::optional<std::string> domain = std::nullopt;
    bool secure = false;
    bool httpOnly = false;

    std::string toString() const;

    bool operator==(const ParsedCookie& other) const = default;
    bool operator!=(const ParsedCookie& other) const = default;
};

/**
 * Parses one or more comma-joined `Set-Cookie` header values into individual cookies.
 */
std::vector<ParsedCookie> parseSetCookieHeader(std::string_view headerValue);

/**
 * Finds the first `Set-Cookie` entry matching [name] inside [headers].
 */
std::optional<ParsedCookie> findSetCookie(const unciv::logic::HttpHeadersMap& headers,
                                          std::string_view name);

/**
 * Thread-safe value box mirroring `java.util.concurrent.atomic.AtomicReference<T>`
 * for non-trivially-copyable C++ types.
 */
template <typename T>
class AtomicReference {
public:
    AtomicReference() = default;
    explicit AtomicReference(T initialValue) : value_(std::move(initialValue)) {}

    AtomicReference(const AtomicReference&) = delete;
    AtomicReference& operator=(const AtomicReference&) = delete;
    AtomicReference(AtomicReference&&) = delete;
    AtomicReference& operator=(AtomicReference&&) = delete;

    T get() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return value_;
    }

    void set(T newValue) {
        std::lock_guard<std::mutex> lock(mutex_);
        value_ = std::move(newValue);
    }

    bool compareAndSet(const T& expected, T updated)
        requires std::equality_comparable<T>
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (value_ == expected) {
            value_ = std::move(updated);
            return true;
        }
        return false;
    }

private:
    mutable std::mutex mutex_;
    T value_{};
};

/**
 * Authentication helper which doesn't support multiple cookies, but just does the job correctly.
 *
 * It also stores the username and password as well as the timestamp of the last successful login.
 * Do not use HttpCookies since the url-encoded cookie values break the authentication flow.
 *
 * Mirrors `com.unciv.logic.multiplayer.apiv2.AuthHelper` 1:1.
 */
class AuthHelper {
public:
    AuthHelper() = default;

    AuthHelper(const AuthHelper&) = delete;
    AuthHelper& operator=(const AuthHelper&) = delete;
    AuthHelper(AuthHelper&&) = delete;
    AuthHelper& operator=(AuthHelper&&) = delete;

    /** Credentials used during the last successful login. */
    AtomicReference<std::optional<std::pair<std::string, std::string>>> lastSuccessfulCredentials;

    /**
     * Set the session cookie, update the last refresh timestamp and the last successful credentials.
     */
    void setCookie(const std::string& value,
                   std::optional<int> maxAge = std::nullopt,
                   std::optional<std::pair<std::string, std::string>> credentials = std::nullopt);

    /**
     * Drop the session cookie and credentials, so that authenticating won't be possible until re-login.
     */
    void unset();

    /**
     * Add authentication to the request builder by adding the Cookie header.
     */
    void add(unciv::logic::HttpRequestBuilder& request) const;

    /** Returns the currently stored session cookie pair (value, maxAge), if any. */
    std::optional<std::pair<std::string, std::optional<int>>> getCookie() const {
        return cookie_.get();
    }

    /** Returns the timestamp of the last successful authentication, if any. */
    std::optional<gdx::Instant> getLastSuccessfulAuthentication() const {
        return lastSuccessfulAuthentication_.get();
    }

private:
    /** Value of the last received session cookie (pair of cookie value and max age). */
    AtomicReference<std::optional<std::pair<std::string, std::optional<int>>>> cookie_;

    /** Timestamp of the last successful login. */
    AtomicReference<std::optional<gdx::Instant>> lastSuccessfulAuthentication_;
};

} // namespace unciv::logic::multiplayer::apiv2
