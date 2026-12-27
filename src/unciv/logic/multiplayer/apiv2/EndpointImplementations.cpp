#include "unciv/logic/multiplayer/apiv2/EndpointImplementations.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/multiplayer/apiv2/ApiV2Wrapper.hpp"
#include "unciv/logic/multiplayer/apiv2/UncivNetworkException.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <exception>
#include <ios>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer::apiv2 {

namespace {

constexpr int DEFAULT_RANDOM_PASSWORD_LENGTH = 32;
constexpr auto MAX_CACHE_AGE = std::chrono::seconds(60);

bool isErrorCode(const unciv::logic::HttpStatusCode& status) {
    const auto& codes = apiErrorStatusCodes();
    return std::find(codes.begin(), codes.end(), status) != codes.end();
}

bool isRetryStatusCode(ApiStatusCode code) noexcept {
    return code == ApiStatusCode::Unauthenticated;
}

bool isSecureUrl(std::string_view url) noexcept {
    return gdx::str::startsWith(url, "https://", true) ||
           gdx::str::startsWith(url, "wss://", true);
}

std::string extractEncodedPath(std::string_view url) {
    const std::size_t schemeSep = url.find("://");
    if (schemeSep == std::string_view::npos) {
        return std::string(url);
    }
    const std::size_t pathStart = url.find('/', schemeSep + 3U);
    if (pathStart == std::string_view::npos) {
        return "/";
    }
    const std::size_t queryOrFrag = url.find_first_of("?#", pathStart);
    if (queryOrFrag == std::string_view::npos) {
        return std::string(url.substr(pathStart));
    }
    return std::string(url.substr(pathStart, queryOrFrag - pathStart));
}

using RefineFn = std::function<void(unciv::logic::HttpRequestBuilder&)>;
using RetryFn = std::function<bool()>;

/**
 * Executes a logged HTTP request mirroring Ktor's `HttpSend` interceptor in `ApiV2Wrapper.kt`
 * together with the error/retry handling in `EndpointImplementations.kt`.
 */
std::optional<unciv::logic::HttpResponse> executeRequest(
    HttpMethod method,
    const std::string& endpoint,
    const unciv::logic::HttpClient& client,
    AuthHelper& authHelper,
    const RefineFn& refine = nullptr,
    bool suppress = false,
    const RetryFn& retry = nullptr) {
    const std::string methodStr = httpMethodName(method);
    std::string resolvedUrlForLog = endpoint;

    std::optional<unciv::logic::HttpResponse> responseOpt;
    try {
        const auto startTime = std::chrono::steady_clock::now();
        unciv::logic::HttpResponse resp = client.request([&](unciv::logic::HttpRequestBuilder& builder) {
            builder.method = methodStr;
            if (refine) {
                refine(builder);
            }
            builder.url(endpoint);
            authHelper.add(builder);
            resolvedUrlForLog = builder.resolvedUrl();
        });
        const auto endTime = std::chrono::steady_clock::now();
        const auto elapsedMs =
            std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();

        const std::string logUrl = resp.requestUrl.empty() ? resolvedUrlForLog : resp.requestUrl;
        utils::Log::debug(
            "'%s %s': %s (%d ms%s)",
            methodStr,
            logUrl,
            resp.status.toString(),
            static_cast<std::int64_t>(elapsedMs),
            isSecureUrl(logUrl) ? "" : ", insecure!");
        responseOpt = std::move(resp);
    } catch (const utils::CancellationException&) {
        throw;
    } catch (const ApiException&) {
        throw;
    } catch (const std::exception& e) {
        utils::Log::error(
            "Failed to query API: %s %s\nURL: %s\nError %s",
            methodStr,
            extractEncodedPath(resolvedUrlForLog),
            resolvedUrlForLog,
            e.what());

        const bool isNetworkError =
            dynamic_cast<const UncivNetworkException*>(&e) != nullptr ||
            dynamic_cast<const std::ios_base::failure*>(&e) != nullptr ||
            dynamic_cast<const std::system_error*>(&e) != nullptr ||
            dynamic_cast<const std::runtime_error*>(&e) != nullptr;
        if (!isNetworkError) {
            throw;
        }

        const bool shouldRetry = [&]() {
            if (retry) {
                utils::Log::debug(
                    "Calling retry handler for network error %s in '%s %s'",
                    e.what(),
                    methodStr,
                    endpoint);
                return retry();
            }
            return false;
        }();

        if (shouldRetry) {
            utils::Log::debug("Retrying after network error: %s", e.what());
            return executeRequest(method, endpoint, client, authHelper, refine, suppress, nullptr);
        }
        if (suppress) {
            utils::Log::debug("Suppressed network error: %s", e.what());
            return std::nullopt;
        }
        utils::Log::debug("Throwing network error: %s", e.what());
        throw UncivNetworkException(std::current_exception());
    }

    const unciv::logic::HttpResponse& response = *responseOpt;
    const std::string requestUrl = response.requestUrl.empty() ? resolvedUrlForLog : response.requestUrl;

    if (isErrorCode(response.status)) {
        std::optional<ApiErrorResponse> parsedError;
        std::exception_ptr parseException;
        std::string parseErrorMessage;
        try {
            const nlohmann::json bodyJson = nlohmann::json::parse(response.bodyAsText());
            parsedError = ApiErrorResponse::fromJson(bodyJson);
        } catch (const std::invalid_argument& e) {
            parseException = std::current_exception();
            parseErrorMessage = e.what();
        } catch (const nlohmann::json::exception& e) {
            parseException = std::current_exception();
            parseErrorMessage = e.what();
        } catch (const unciv::json::SerializationException& e) {
            parseException = std::current_exception();
            parseErrorMessage = e.what();
        }

        if (parsedError.has_value()) {
            if (isRetryStatusCode(parsedError->statusCode) && retry) {
                utils::Log::debug(
                    "Calling retry handler for API response error %s in '%s %s'",
                    parsedError->toString(),
                    methodStr,
                    endpoint);
                if (retry()) {
                    return executeRequest(method, endpoint, client, authHelper, refine, suppress, nullptr);
                }
            }
            if (suppress) {
                utils::Log::debug(
                    "Suppressing %s for call to '%s'",
                    parsedError->toString(),
                    requestUrl);
                return std::nullopt;
            }
            throw parsedError->to();
        }

        utils::Log::error(
            "Invalid body for '%s %s' -> %s: %s: '%s'",
            methodStr,
            requestUrl,
            response.status.toString(),
            parseErrorMessage,
            response.bodyAsText());

        const bool shouldRetry = [&]() {
            if (retry) {
                utils::Log::debug(
                    "Calling retry handler for serialization error %s in '%s %s'",
                    parseErrorMessage,
                    methodStr,
                    endpoint);
                return retry();
            }
            return false;
        }();

        if (shouldRetry) {
            return executeRequest(method, endpoint, client, authHelper, refine, suppress, nullptr);
        }
        if (suppress) {
            utils::Log::debug("Suppressed invalid API error response: %s", parseErrorMessage);
            return std::nullopt;
        }
        utils::Log::debug(
            "Throwing network error instead of API error due to serialization failure: %s",
            parseErrorMessage);
        throw UncivNetworkException(parseException);
    }

    if (response.status.isSuccess()) {
        return responseOpt;
    }

    if (suppress) {
        utils::Log::debug(
            "Suppressed unknown HTTP status code %s for '%s %s'",
            response.status.toString(),
            methodStr,
            requestUrl);
        return std::nullopt;
    }

    throw UncivNetworkException(std::invalid_argument(response.status.toString()));
}

RetryFn getDefaultRetry(const unciv::logic::HttpClient& client, AuthHelper& authHelper) {
    const auto lastCredentials = authHelper.lastSuccessfulCredentials.get();
    if (lastCredentials.has_value()) {
        return [&client, &authHelper, creds = *lastCredentials]() -> bool {
            const auto response = executeRequest(
                HttpMethod::Post,
                "api/v2/auth/login",
                client,
                authHelper,
                [&creds](unciv::logic::HttpRequestBuilder& b) {
                    b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
                    b.setBody(LoginRequest(creds.first, creds.second).toJson().dump());
                },
                true,
                nullptr);
            if (response.has_value() && response->status.isSuccess()) {
                const auto authCookie = findSetCookie(response->headers, SESSION_COOKIE_NAME);
                utils::Log::debug(
                    "Received new session cookie in retry handler: %s",
                    authCookie.has_value() ? authCookie->toString() : std::string("null"));
                if (authCookie.has_value()) {
                    authHelper.setCookie(authCookie->value, authCookie->maxAge, creds);
                    return true;
                }
            }
            return false;
        };
    }
    return []() -> bool { return false; };
}

class ResponseCache {
public:
    static ResponseCache& instance() {
        static ResponseCache cache;
        return cache;
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        entries_.clear();
    }

    std::optional<unciv::logic::HttpResponse> get(
        const std::string& endpoint,
        const unciv::logic::HttpClient& client,
        AuthHelper& authHelper,
        const RefineFn& refine = nullptr,
        bool suppress = false,
        bool cache = true,
        const RetryFn& retry = nullptr) {
        if (cache) {
            std::lock_guard<std::mutex> lock(mutex_);
            const auto it = entries_.find(endpoint);
            if (it != entries_.end() && (it->second.first + MAX_CACHE_AGE) > std::chrono::system_clock::now()) {
                return it->second.second;
            }
        }

        const auto response =
            executeRequest(HttpMethod::Get, endpoint, client, authHelper, refine, suppress, retry);
        if (cache && response.has_value()) {
            std::lock_guard<std::mutex> lock(mutex_);
            entries_[endpoint] = std::make_pair(std::chrono::system_clock::now(), *response);
        }
        return response;
    }

private:
    std::mutex mutex_;
    std::unordered_map<std::string, std::pair<gdx::Instant, unciv::logic::HttpResponse>> entries_;
};

template <typename T>
std::optional<T> parseBody(const std::optional<unciv::logic::HttpResponse>& response, bool suppress) {
    if (!response.has_value()) {
        return std::nullopt;
    }
    try {
        const nlohmann::json parsed = nlohmann::json::parse(response->bodyAsText());
        return T::fromJson(parsed);
    } catch (const std::invalid_argument&) {
        if (suppress) return std::nullopt;
        throw UncivNetworkException(std::current_exception());
    } catch (const nlohmann::json::exception&) {
        if (suppress) return std::nullopt;
        throw UncivNetworkException(std::current_exception());
    } catch (const unciv::json::SerializationException&) {
        if (suppress) return std::nullopt;
        throw UncivNetworkException(std::current_exception());
    }
}

} // namespace

std::string httpMethodName(HttpMethod method) {
    switch (method) {
        case HttpMethod::Get: return "GET";
        case HttpMethod::Post: return "POST";
        case HttpMethod::Put: return "PUT";
        case HttpMethod::Delete: return "DELETE";
    }
    return "GET";
}

const std::vector<unciv::logic::HttpStatusCode>& apiErrorStatusCodes() {
    static const std::vector<unciv::logic::HttpStatusCode> kErrorCodes = {
        unciv::logic::HttpStatusCode::fromValue(400),
        unciv::logic::HttpStatusCode::fromValue(500)
    };
    return kErrorCodes;
}

void clearApiV2ResponseCache() {
    ResponseCache::instance().clear();
}

// ============================================================================
// AccountsApi
// ============================================================================

AccountsApi::AccountsApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper)
    : client_(client), authHelper_(authHelper) {}

std::optional<AccountResponse> AccountsApi::get(bool cache, bool suppress) const {
    const auto response = ResponseCache::instance().get(
        "api/v2/accounts/me",
        client_,
        authHelper_,
        nullptr,
        suppress,
        cache,
        getDefaultRetry(client_, authHelper_));
    return parseBody<AccountResponse>(response, suppress);
}

std::optional<AccountResponse> AccountsApi::lookup(const utils::UUID& uuid,
                                                   bool cache,
                                                   bool suppress) const {
    const auto response = ResponseCache::instance().get(
        "api/v2/accounts/" + uuid.toString(),
        client_,
        authHelper_,
        nullptr,
        suppress,
        cache,
        getDefaultRetry(client_, authHelper_));
    return parseBody<AccountResponse>(response, suppress);
}

std::optional<AccountResponse> AccountsApi::lookup(const std::string& username,
                                                   bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/accounts/lookup",
        client_,
        authHelper_,
        [&username](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(LookupAccountUsernameRequest(username).toJson().dump());
        },
        suppress,
        getDefaultRetry(client_, authHelper_));
    return parseBody<AccountResponse>(response, suppress);
}

bool AccountsApi::setUsername(const std::string& username, bool suppress) const {
    return update(UpdateAccountRequest(username, std::nullopt), suppress);
}

bool AccountsApi::setDisplayName(const std::string& displayName, bool suppress) const {
    return update(UpdateAccountRequest(std::nullopt, displayName), suppress);
}

bool AccountsApi::update(const UpdateAccountRequest& req, bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Put,
        "api/v2/accounts/me",
        client_,
        authHelper_,
        [&req](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(req.toJson().dump());
        },
        suppress,
        getDefaultRetry(client_, authHelper_));
    return response.has_value() && response->status.isSuccess();
}

bool AccountsApi::deleteAccount(bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Delete,
        "api/v2/accounts/me",
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    return response.has_value() && response->status.isSuccess();
}

bool AccountsApi::setPassword(const std::string& newPassword,
                              std::optional<std::string> oldPassword,
                              bool suppress) const {
    std::optional<std::string> oldLocalPassword = std::move(oldPassword);
    const auto lastCredentials = authHelper_.lastSuccessfulCredentials.get();
    if (!oldLocalPassword.has_value() && lastCredentials.has_value()) {
        oldLocalPassword = lastCredentials->second;
    }
    if (!oldLocalPassword.has_value()) {
        oldLocalPassword = ""; // Empty passwords will yield InvalidPassword on server.
    }

    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/accounts/setPassword",
        client_,
        authHelper_,
        [&oldLocalPassword, &newPassword](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(SetPasswordRequest(*oldLocalPassword, newPassword).toJson().dump());
        },
        suppress,
        getDefaultRetry(client_, authHelper_));

    if (response.has_value() && response->status.isSuccess()) {
        utils::Log::debug("User's password has been changed successfully");
        return true;
    }
    return false;
}

bool AccountsApi::registerAccount(const std::string& username,
                                  const std::string& displayName,
                                  const std::string& password,
                                  bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/accounts/register",
        client_,
        authHelper_,
        [&username, &displayName, &password](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(AccountRegistrationRequest(username, displayName, password).toJson().dump());
        },
        suppress,
        nullptr);

    if (response.has_value() && response->status.isSuccess()) {
        utils::Log::debug("A new account for username '%s' has been created", username);
        return true;
    }
    return false;
}

// ============================================================================
// AuthApi
// ============================================================================

AuthApi::AuthApi(const unciv::logic::HttpClient& client,
                 AuthHelper& authHelper,
                 std::function<void()> afterLogin,
                 std::function<void(bool)> afterLogout)
    : client_(client),
      authHelper_(authHelper),
      afterLogin_(std::move(afterLogin)),
      afterLogout_(std::move(afterLogout)) {}

bool AuthApi::loginOnly(const std::string& username, const std::string& password) const {
    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/auth/login",
        client_,
        authHelper_,
        [&username, &password](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(LoginRequest(username, password).toJson().dump());
        },
        true,
        nullptr);
    return response.has_value() && response->status.isSuccess();
}

bool AuthApi::login(const std::string& username, const std::string& password, bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/auth/login",
        client_,
        authHelper_,
        [&username, &password](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(LoginRequest(username, password).toJson().dump());
        },
        suppress,
        []() -> bool {
            utils::Log::error("Failed to login. See previous debug logs for details.");
            return false;
        });

    if (response.has_value() && response->status.isSuccess()) {
        const auto authCookie = findSetCookie(response->headers, SESSION_COOKIE_NAME);
        utils::Log::debug(
            "Received new session cookie: %s",
            authCookie.has_value() ? authCookie->toString() : std::string("null"));
        if (authCookie.has_value()) {
            authHelper_.setCookie(
                authCookie->value,
                authCookie->maxAge,
                std::make_pair(username, password));
            if (afterLogin_) {
                afterLogin_();
            }
            return true;
        }
        utils::Log::error("No recognized, valid session cookie found in login response!");
        return false;
    }
    return false;
}

bool AuthApi::logout(bool suppress) const {
    std::optional<unciv::logic::HttpResponse> response;
    try {
        response = executeRequest(
            HttpMethod::Get,
            "api/v2/auth/logout",
            client_,
            authHelper_,
            nullptr,
            suppress,
            getDefaultRetry(client_, authHelper_));
    } catch (const std::exception& e) {
        authHelper_.unset();
        clearApiV2ResponseCache();
        utils::Log::debug("Logout failed due to %s, dropped session anyways", e.what());
        if (afterLogout_) {
            afterLogout_(false);
        }
        return false;
    } catch (...) {
        authHelper_.unset();
        clearApiV2ResponseCache();
        utils::Log::debug("Logout failed due to unknown error, dropped session anyways");
        if (afterLogout_) {
            afterLogout_(false);
        }
        return false;
    }

    clearApiV2ResponseCache();
    if (response.has_value() && response->status.isSuccess()) {
        authHelper_.unset();
        utils::Log::debug("Logged out successfully, dropped session");
        if (afterLogout_) {
            afterLogout_(true);
        }
        return true;
    }

    authHelper_.unset();
    utils::Log::debug("Logout failed for some reason, dropped session anyways");
    if (afterLogout_) {
        afterLogout_(false);
    }
    return false;
}

// ============================================================================
// ChatApi
// ============================================================================

ChatApi::ChatApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper)
    : client_(client), authHelper_(authHelper) {}

std::optional<GetAllChatsResponse> ChatApi::list(bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Get,
        "api/v2/chats",
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    return parseBody<GetAllChatsResponse>(response, suppress);
}

std::optional<GetChatResponse> ChatApi::get(const utils::UUID& roomUUID, bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Get,
        "api/v2/chats/" + roomUUID.toString(),
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    return parseBody<GetChatResponse>(response, suppress);
}

std::optional<ChatMessage> ChatApi::send(const std::string& message,
                                         const utils::UUID& chatRoomUUID,
                                         bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/chats/" + chatRoomUUID.toString(),
        client_,
        authHelper_,
        [&message](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(SendMessageRequest(message).toJson().dump());
        },
        suppress,
        getDefaultRetry(client_, authHelper_));
    return parseBody<ChatMessage>(response, suppress);
}

// ============================================================================
// FriendApi
// ============================================================================

FriendApi::FriendApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper)
    : client_(client), authHelper_(authHelper) {}

std::optional<std::pair<std::vector<FriendResponse>, std::vector<FriendRequestResponse>>>
FriendApi::list(bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Get,
        "api/v2/friends",
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    const auto body = parseBody<GetFriendResponse>(response, suppress);
    if (!body.has_value()) {
        return std::nullopt;
    }
    return std::make_pair(body->friends, body->friendRequests);
}

std::optional<std::vector<FriendResponse>> FriendApi::listFriends(bool suppress) const {
    auto res = list(suppress);
    if (!res.has_value()) return std::nullopt;
    return std::move(res->first);
}

std::optional<std::vector<FriendRequestResponse>> FriendApi::listRequests(bool suppress) const {
    auto res = list(suppress);
    if (!res.has_value()) return std::nullopt;
    return std::move(res->second);
}

bool FriendApi::request(const utils::UUID& other, bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/friends",
        client_,
        authHelper_,
        [&other](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(CreateFriendRequest(other).toJson().dump());
        },
        suppress,
        getDefaultRetry(client_, authHelper_));
    return response.has_value() && response->status.isSuccess();
}

bool FriendApi::accept(const utils::UUID& friendRequestUUID, bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Put,
        "api/v2/friends/" + friendRequestUUID.toString(),
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    return response.has_value() && response->status.isSuccess();
}

bool FriendApi::deleteFriend(const utils::UUID& friendUUID, bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Delete,
        "api/v2/friends/" + friendUUID.toString(),
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    return response.has_value() && response->status.isSuccess();
}

// ============================================================================
// GameApi
// ============================================================================

GameApi::GameApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper)
    : client_(client), authHelper_(authHelper) {}

std::optional<std::vector<GameOverviewResponse>> GameApi::list(bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Get,
        "api/v2/games",
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    auto body = parseBody<GetGameOverviewResponse>(response, suppress);
    if (!body.has_value()) return std::nullopt;
    return std::move(body->games);
}

std::optional<GameStateResponse> GameApi::get(const utils::UUID& gameUUID,
                                              bool cache,
                                              bool suppress) const {
    const auto response = ResponseCache::instance().get(
        "api/v2/games/" + gameUUID.toString(),
        client_,
        authHelper_,
        nullptr,
        suppress,
        cache,
        getDefaultRetry(client_, authHelper_));
    return parseBody<GameStateResponse>(response, suppress);
}

std::optional<GameOverviewResponse> GameApi::head(const utils::UUID& gameUUID,
                                                  bool suppress) const {
    const auto games = list(suppress);
    if (!games.has_value()) return std::nullopt;
    for (const auto& entry : *games) {
        if (entry.gameUUID == gameUUID) {
            return entry;
        }
    }
    return std::nullopt;
}

std::optional<std::int64_t> GameApi::upload(const utils::UUID& gameUUID,
                                            const std::string& gameData,
                                            bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Put,
        "api/v2/games/" + gameUUID.toString(),
        client_,
        authHelper_,
        [&gameData](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(GameUploadRequest(gameData).toJson().dump());
        },
        suppress,
        getDefaultRetry(client_, authHelper_));
    const auto body = parseBody<GameUploadResponse>(response, suppress);
    if (body.has_value()) {
        utils::Log::debug(
            "The game with UUID %s has been uploaded, the new data ID is %d",
            gameUUID.toString(),
            body->gameDataID);
        return body->gameDataID;
    }
    return std::nullopt;
}

// ============================================================================
// InviteApi
// ============================================================================

InviteApi::InviteApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper)
    : client_(client), authHelper_(authHelper) {}

std::optional<std::vector<GetInvite>> InviteApi::list(bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Get,
        "api/v2/invites",
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    auto body = parseBody<GetInvitesResponse>(response, suppress);
    if (!body.has_value()) return std::nullopt;
    return std::move(body->invites);
}

bool InviteApi::newInvite(const utils::UUID& friendUUID,
                          const utils::UUID& lobbyUUID,
                          bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/invites",
        client_,
        authHelper_,
        [&friendUUID, &lobbyUUID](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(CreateInviteRequest(friendUUID, lobbyUUID).toJson().dump());
        },
        suppress,
        getDefaultRetry(client_, authHelper_));
    return response.has_value() && response->status.isSuccess();
}

bool InviteApi::reject(const utils::UUID& inviteUUID, bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Delete,
        "api/v2/invites/" + inviteUUID.toString(),
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    return response.has_value() && response->status.isSuccess();
}

// ============================================================================
// LobbyApi
// ============================================================================

LobbyApi::LobbyApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper)
    : client_(client), authHelper_(authHelper) {}

std::optional<std::vector<LobbyResponse>> LobbyApi::list(bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Get,
        "api/v2/lobbies",
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    auto body = parseBody<GetLobbiesResponse>(response, suppress);
    if (!body.has_value()) return std::nullopt;
    return std::move(body->lobbies);
}

std::optional<GetLobbyResponse> LobbyApi::get(const utils::UUID& lobbyUUID, bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Get,
        "api/v2/lobbies/" + lobbyUUID.toString(),
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    return parseBody<GetLobbyResponse>(response, suppress);
}

std::optional<CreateLobbyResponse> LobbyApi::open(const std::string& name,
                                                  std::optional<std::string> password,
                                                  int maxPlayers,
                                                  bool suppress) const {
    return open(CreateLobbyRequest(name, std::move(password), maxPlayers), suppress);
}

std::optional<CreateLobbyResponse> LobbyApi::openPrivate(const std::string& name,
                                                         int maxPlayers,
                                                         bool suppress) const {
    static constexpr std::string_view kCharset =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    utils::SecureRandom secureRandom;
    gdx::Random rng = secureRandom.asKotlinRandom();

    std::string password;
    password.reserve(static_cast<std::size_t>(DEFAULT_RANDOM_PASSWORD_LENGTH));
    for (int i = 0; i < DEFAULT_RANDOM_PASSWORD_LENGTH; ++i) {
        const int idx = rng.nextInt(static_cast<std::int32_t>(kCharset.size()));
        password.push_back(kCharset[static_cast<std::size_t>(idx)]);
    }
    return open(CreateLobbyRequest(name, std::move(password), maxPlayers), suppress);
}

std::optional<CreateLobbyResponse> LobbyApi::open(const CreateLobbyRequest& req,
                                                  bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/lobbies",
        client_,
        authHelper_,
        [&req](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(req.toJson().dump());
        },
        suppress,
        getDefaultRetry(client_, authHelper_));
    return parseBody<CreateLobbyResponse>(response, suppress);
}

bool LobbyApi::kick(const utils::UUID& lobbyUUID,
                    const utils::UUID& playerUUID,
                    bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Delete,
        "api/v2/lobbies/" + lobbyUUID.toString() + "/" + playerUUID.toString(),
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    return response.has_value() && response->status.isSuccess();
}

bool LobbyApi::close(const utils::UUID& lobbyUUID, bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Delete,
        "api/v2/lobbies/" + lobbyUUID.toString(),
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    return response.has_value() && response->status.isSuccess();
}

bool LobbyApi::join(const utils::UUID& lobbyUUID,
                    std::optional<std::string> password,
                    bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/lobbies/" + lobbyUUID.toString() + "/join",
        client_,
        authHelper_,
        [&password](unciv::logic::HttpRequestBuilder& b) {
            b.header(unciv::logic::HttpHeaders::ContentType, "application/json");
            b.setBody(JoinLobbyRequest(password).toJson().dump());
        },
        suppress,
        getDefaultRetry(client_, authHelper_));
    return response.has_value() && response->status.isSuccess();
}

bool LobbyApi::leave(const utils::UUID& lobbyUUID, bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/lobbies/" + lobbyUUID.toString() + "/leave",
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    return response.has_value() && response->status.isSuccess();
}

std::optional<StartGameResponse> LobbyApi::startGame(const utils::UUID& lobbyUUID,
                                                     bool suppress) const {
    const auto response = executeRequest(
        HttpMethod::Post,
        "api/v2/lobbies/" + lobbyUUID.toString() + "/start",
        client_,
        authHelper_,
        nullptr,
        suppress,
        getDefaultRetry(client_, authHelper_));
    return parseBody<StartGameResponse>(response, suppress);
}

} // namespace unciv::logic::multiplayer::apiv2
