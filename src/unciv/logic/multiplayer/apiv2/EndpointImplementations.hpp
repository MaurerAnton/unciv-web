#pragma once

/**
 * Collection of endpoint implementations for APIv2.
 *
 * Those classes are not meant to be used directly. Take a look at the [ApiV2] class for common usage.
 *
 * Mirrors `com.unciv.logic.multiplayer.apiv2.EndpointImplementations` 1:1.
 */

#include "unciv/logic/UncivKtor.hpp"
#include "unciv/logic/multiplayer/apiv2/AuthHelper.hpp"
#include "unciv/logic/multiplayer/apiv2/Conf.hpp"
#include "unciv/logic/multiplayer/apiv2/RequestStructs.hpp"
#include "unciv/logic/multiplayer/apiv2/ResponseStructs.hpp"
#include "unciv/utils/Randomness.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::multiplayer::apiv2 {

/**
 * HTTP methods used by APIv2 endpoints, mirroring `io.ktor.http.HttpMethod`.
 */
enum class HttpMethod {
    Get,
    Post,
    Put,
    Delete
};

std::string httpMethodName(HttpMethod method);

/**
 * List of HTTP status codes which are considered to be [ApiErrorResponse]s by the specification.
 * Mirrors `internal val ERROR_CODES = listOf(HttpStatusCode.BadRequest, HttpStatusCode.InternalServerError)`.
 */
const std::vector<unciv::logic::HttpStatusCode>& apiErrorStatusCodes();

/**
 * Clears the internal GET response cache used by APIv2 endpoints.
 */
void clearApiV2ResponseCache();

/**
 * API wrapper for account handling (do not use directly; use the [ApiV2] class instead).
 */
class AccountsApi {
public:
    AccountsApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper);

    /** Retrieve information about the currently logged in user. */
    std::optional<AccountResponse> get(bool cache = true, bool suppress = false) const;

    /** Retrieve details for an account by its [uuid] (always preferred to using usernames). */
    std::optional<AccountResponse> lookup(const utils::UUID& uuid,
                                          bool cache = true,
                                          bool suppress = false) const;

    /** Retrieve details for an account by its [username]. */
    std::optional<AccountResponse> lookup(const std::string& username,
                                          bool suppress = false) const;

    /** Set the [username] of the currently logged-in user. */
    bool setUsername(const std::string& username, bool suppress = false) const;

    /** Set the [displayName] of the currently logged-in user. */
    bool setDisplayName(const std::string& displayName, bool suppress = false) const;

    /**
     * Deletes the currently logged-in account (irreversible operation!).
     * Mirrors `AccountsApi.delete` (`delete` is a reserved keyword in C++).
     */
    bool deleteAccount(bool suppress = false) const;

    /** Set [newPassword] for the currently logged-in account, provided [oldPassword] is valid. */
    bool setPassword(const std::string& newPassword,
                     std::optional<std::string> oldPassword = std::nullopt,
                     bool suppress = false) const;

    /**
     * Register a new user account.
     * Mirrors `AccountsApi.register` (`register` is a reserved keyword in C++).
     */
    bool registerAccount(const std::string& username,
                         const std::string& displayName,
                         const std::string& password,
                         bool suppress = false) const;

private:
    bool update(const UpdateAccountRequest& req, bool suppress) const;

    const unciv::logic::HttpClient& client_;
    AuthHelper& authHelper_;
};

/**
 * API wrapper for authentication handling (do not use directly; use the [ApiV2] class instead).
 */
class AuthApi {
public:
    AuthApi(const unciv::logic::HttpClient& client,
            AuthHelper& authHelper,
            std::function<void()> afterLogin,
            std::function<void(bool)> afterLogout);

    /** Try logging in with [username] and [password] for testing purposes without setting a cookie. */
    bool loginOnly(const std::string& username, const std::string& password) const;

    /** Try logging in with [username] and [password] to establish a new session. */
    bool login(const std::string& username,
               const std::string& password,
               bool suppress = false) const;

    /** Logs out the currently logged in user and clears local session state. */
    bool logout(bool suppress = true) const;

private:
    const unciv::logic::HttpClient& client_;
    AuthHelper& authHelper_;
    std::function<void()> afterLogin_;
    std::function<void(bool)> afterLogout_;
};

/**
 * API wrapper for chat room handling (do not use directly; use the [ApiV2] class instead).
 */
class ChatApi {
public:
    ChatApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper);

    /** Retrieve all chats a user has access to. */
    std::optional<GetAllChatsResponse> list(bool suppress = false) const;

    /** Retrieve the messages and members of a chatroom identified by [roomUUID]. */
    std::optional<GetChatResponse> get(const utils::UUID& roomUUID, bool suppress = false) const;

    /** Send a message to a chat room. */
    std::optional<ChatMessage> send(const std::string& message,
                                    const utils::UUID& chatRoomUUID,
                                    bool suppress = false) const;

private:
    const unciv::logic::HttpClient& client_;
    AuthHelper& authHelper_;
};

/**
 * API wrapper for friend handling (do not use directly; use the [ApiV2] class instead).
 */
class FriendApi {
public:
    FriendApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper);

    /** Retrieve a pair of established friendships and open friend requests. */
    std::optional<std::pair<std::vector<FriendResponse>, std::vector<FriendRequestResponse>>>
    list(bool suppress = false) const;

    /** Retrieve a list of established friendships. */
    std::optional<std::vector<FriendResponse>> listFriends(bool suppress = false) const;

    /** Retrieve a list of open friendship requests (incoming and outgoing). */
    std::optional<std::vector<FriendRequestResponse>> listRequests(bool suppress = false) const;

    /** Request friendship with another user. */
    bool request(const utils::UUID& other, bool suppress = false) const;

    /** Accept a friend request identified by [friendRequestUUID]. */
    bool accept(const utils::UUID& friendRequestUUID, bool suppress = false) const;

    /**
     * Delete a friend or friendship request.
     * Mirrors `FriendApi.delete` (`delete` is a reserved keyword in C++).
     */
    bool deleteFriend(const utils::UUID& friendUUID, bool suppress = false) const;

private:
    const unciv::logic::HttpClient& client_;
    AuthHelper& authHelper_;
};

/**
 * API wrapper for game handling (do not use directly; use the [ApiV2] class instead).
 */
class GameApi {
public:
    GameApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper);

    /** Retrieves an overview of all open games of a player. */
    std::optional<std::vector<GameOverviewResponse>> list(bool suppress = false) const;

    /** Retrieves a single open game identified by [gameUUID]. */
    std::optional<GameStateResponse> get(const utils::UUID& gameUUID,
                                         bool cache = true,
                                         bool suppress = false) const;

    /** Retrieves an overview of a single game of a player (or nullopt if unavailable). */
    std::optional<GameOverviewResponse> head(const utils::UUID& gameUUID,
                                             bool suppress = false) const;

    /** Upload a new game state for an existing game identified by [gameUUID]. */
    std::optional<std::int64_t> upload(const utils::UUID& gameUUID,
                                       const std::string& gameData,
                                       bool suppress = false) const;

private:
    const unciv::logic::HttpClient& client_;
    AuthHelper& authHelper_;
};

/**
 * API wrapper for invite handling (do not use directly; use the [ApiV2] class instead).
 */
class InviteApi {
public:
    InviteApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper);

    /** Retrieve all invites for the executing user. */
    std::optional<std::vector<GetInvite>> list(bool suppress = false) const;

    /**
     * Invite a friend to a lobby.
     * Mirrors `InviteApi.new` (`new` is a reserved keyword in C++).
     */
    bool newInvite(const utils::UUID& friendUUID,
                   const utils::UUID& lobbyUUID,
                   bool suppress = false) const;

    /** Reject or retract an invite to a lobby. */
    bool reject(const utils::UUID& inviteUUID, bool suppress = false) const;

private:
    const unciv::logic::HttpClient& client_;
    AuthHelper& authHelper_;
};

/**
 * API wrapper for lobby handling (do not use directly; use the [ApiV2] class instead).
 */
class LobbyApi {
public:
    LobbyApi(const unciv::logic::HttpClient& client, AuthHelper& authHelper);

    /** Retrieves all open lobbies. */
    std::optional<std::vector<LobbyResponse>> list(bool suppress = false) const;

    /** Fetch a single open lobby. */
    std::optional<GetLobbyResponse> get(const utils::UUID& lobbyUUID,
                                        bool suppress = false) const;

    /** Create a new lobby and return [CreateLobbyResponse]. */
    std::optional<CreateLobbyResponse> open(const std::string& name,
                                            std::optional<std::string> password = std::nullopt,
                                            int maxPlayers = DEFAULT_LOBBY_MAX_PLAYERS,
                                            bool suppress = false) const;

    /** Create a new private lobby with a random non-stored password. */
    std::optional<CreateLobbyResponse> openPrivate(const std::string& name,
                                                   int maxPlayers = DEFAULT_LOBBY_MAX_PLAYERS,
                                                   bool suppress = false) const;

    /** Kick a player from an open lobby (as the lobby owner). */
    bool kick(const utils::UUID& lobbyUUID,
              const utils::UUID& playerUUID,
              bool suppress = false) const;

    /** Close an open lobby (as the lobby owner). */
    bool close(const utils::UUID& lobbyUUID, bool suppress = false) const;

    /** Join an existing lobby. */
    bool join(const utils::UUID& lobbyUUID,
              std::optional<std::string> password = std::nullopt,
              bool suppress = false) const;

    /** Leave an open lobby. */
    bool leave(const utils::UUID& lobbyUUID, bool suppress = false) const;

    /** Start a game from an existing lobby. */
    std::optional<StartGameResponse> startGame(const utils::UUID& lobbyUUID,
                                               bool suppress = false) const;

private:
    std::optional<CreateLobbyResponse> open(const CreateLobbyRequest& req, bool suppress) const;

    const unciv::logic::HttpClient& client_;
    AuthHelper& authHelper_;
};

} // namespace unciv::logic::multiplayer::apiv2
