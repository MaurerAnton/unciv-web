#pragma once

/**
 * Collection of API response structs in a single file for simplicity.
 *
 * Mirrors `com.unciv.logic.multiplayer.apiv2.ResponseStructs` 1:1.
 */

#include "gdx/KotlinCompat.hpp"
#include "unciv/utils/Randomness.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer::apiv2 {

class ApiException;

/**
 * API status code enum for mapping integer codes to names.
 *
 * The status code represents a unique identifier for an error.
 * Error codes in the range of 1000..2000 represent client errors that could be handled
 * by the client. Error codes in the range of 2000..3000 represent server errors.
 */
enum class ApiStatusCode : int {
    Unauthenticated = 1000,
    NotFound = 1001,
    InvalidContentType = 1002,
    InvalidJson = 1003,
    PayloadOverflow = 1004,

    LoginFailed = 1005,
    UsernameAlreadyOccupied = 1006,
    InvalidPassword = 1007,
    EmptyJson = 1008,
    InvalidUsername = 1009,
    InvalidDisplayName = 1010,
    FriendshipAlreadyRequested = 1011,
    AlreadyFriends = 1012,
    MissingPrivileges = 1013,
    InvalidMaxPlayersCount = 1014,
    AlreadyInALobby = 1015,
    InvalidUuid = 1016,
    InvalidLobbyUuid = 1017,
    InvalidFriendUuid = 1018,
    GameNotFound = 1019,
    InvalidMessage = 1020,
    WsNotConnected = 1021,
    LobbyFull = 1022,
    InvalidPlayerUUID = 1023,

    InternalServerError = 2000,
    DatabaseError = 2001,
    SessionError = 2002
};

int apiStatusCodeValue(ApiStatusCode code) noexcept;
const std::string& apiStatusCodeMessage(ApiStatusCode code);
const std::string& apiStatusCodeName(ApiStatusCode code);
ApiStatusCode apiStatusCodeByValue(int value);
const std::array<ApiStatusCode, 27>& allApiStatusCodes() noexcept;

void to_json(nlohmann::json& j, ApiStatusCode code);
void from_json(const nlohmann::json& j, ApiStatusCode& code);

/**
 * The account data.
 */
struct AccountResponse {
    std::string username;
    std::string displayName;
    utils::UUID uuid;

    AccountResponse() = default;
    AccountResponse(std::string usernameValue, std::string displayNameValue, utils::UUID uuidValue)
        : username(std::move(usernameValue)),
          displayName(std::move(displayNameValue)),
          uuid(uuidValue) {}

    bool operator==(const AccountResponse& other) const = default;
    bool operator!=(const AccountResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static AccountResponse fromJson(const nlohmann::json& j);
};

/**
 * The response that is returned in case of an error.
 *
 * For client errors the HTTP status code will be 400, for server errors 500 will be used.
 */
struct ApiErrorResponse {
    std::string message;
    ApiStatusCode statusCode = ApiStatusCode::InternalServerError;

    ApiErrorResponse() = default;
    ApiErrorResponse(std::string messageValue, ApiStatusCode statusCodeValue)
        : message(std::move(messageValue)), statusCode(statusCodeValue) {}

    /** Convert the [ApiErrorResponse] to an [ApiException] for throwing and showing to users. */
    ApiException to() const;

    bool operator==(const ApiErrorResponse& other) const = default;
    bool operator!=(const ApiErrorResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static ApiErrorResponse fromJson(const nlohmann::json& j);
};

/**
 * A member of a chatroom.
 */
struct ChatMember {
    utils::UUID uuid;
    std::string username;
    std::string displayName;
    gdx::Instant joinedAt{};

    ChatMember() = default;
    ChatMember(utils::UUID uuidValue,
               std::string usernameValue,
               std::string displayNameValue,
               gdx::Instant joinedAtValue)
        : uuid(uuidValue),
          username(std::move(usernameValue)),
          displayName(std::move(displayNameValue)),
          joinedAt(joinedAtValue) {}

    bool operator==(const ChatMember& other) const = default;
    bool operator!=(const ChatMember& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static ChatMember fromJson(const nlohmann::json& j);
};

/**
 * The message of a chatroom.
 *
 * The parameter [uuid] should be used to uniquely identify a message.
 */
struct ChatMessage {
    utils::UUID uuid;
    AccountResponse sender;
    std::string message;
    gdx::Instant createdAt{};

    ChatMessage() = default;
    ChatMessage(utils::UUID uuidValue,
                AccountResponse senderValue,
                std::string messageValue,
                gdx::Instant createdAtValue)
        : uuid(uuidValue),
          sender(std::move(senderValue)),
          message(std::move(messageValue)),
          createdAt(createdAtValue) {}

    bool operator==(const ChatMessage& other) const = default;
    bool operator!=(const ChatMessage& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static ChatMessage fromJson(const nlohmann::json& j);
};

/**
 * The small representation of a chatroom.
 */
struct ChatSmall {
    utils::UUID uuid;
    std::optional<utils::UUID> lastMessageUUID = std::nullopt;

    ChatSmall() = default;
    explicit ChatSmall(utils::UUID uuidValue,
                       std::optional<utils::UUID> lastMessageUuidValue = std::nullopt)
        : uuid(uuidValue), lastMessageUUID(lastMessageUuidValue) {}

    bool operator==(const ChatSmall& other) const = default;
    bool operator!=(const ChatSmall& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static ChatSmall fromJson(const nlohmann::json& j);
};

/**
 * The response of a create lobby request, which contains the [lobbyUUID] and [lobbyChatRoomUUID].
 */
struct CreateLobbyResponse {
    utils::UUID lobbyUUID;
    utils::UUID lobbyChatRoomUUID;

    CreateLobbyResponse() = default;
    CreateLobbyResponse(utils::UUID lobbyUuidValue, utils::UUID lobbyChatRoomUuidValue)
        : lobbyUUID(lobbyUuidValue), lobbyChatRoomUUID(lobbyChatRoomUuidValue) {}

    bool operator==(const CreateLobbyResponse& other) const = default;
    bool operator!=(const CreateLobbyResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static CreateLobbyResponse fromJson(const nlohmann::json& j);
};

/**
 * The account data with online presence status.
 *
 * Provides the extra field [online] indicating whether the account has any connected client.
 */
struct OnlineAccountResponse {
    bool online = false;
    utils::UUID uuid;
    std::string username;
    std::string displayName;

    OnlineAccountResponse() = default;
    OnlineAccountResponse(bool onlineValue,
                          utils::UUID uuidValue,
                          std::string usernameValue,
                          std::string displayNameValue)
        : online(onlineValue),
          uuid(uuidValue),
          username(std::move(usernameValue)),
          displayName(std::move(displayNameValue)) {}

    AccountResponse to() const { return AccountResponse(username, displayName, uuid); }

    bool operator==(const OnlineAccountResponse& other) const = default;
    bool operator!=(const OnlineAccountResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static OnlineAccountResponse fromJson(const nlohmann::json& j);
};

/**
 * A single friend (the relationship is identified by the [uuid]).
 *
 * Note: the Kotlin property `friend` is named `friendAccount` in C++ because `friend`
 * is a reserved C++ keyword; JSON serialization uses the key `"friend"`.
 */
struct FriendResponse {
    utils::UUID uuid;
    utils::UUID chatUUID;
    OnlineAccountResponse friendAccount;

    FriendResponse() = default;
    FriendResponse(utils::UUID uuidValue,
                   utils::UUID chatUuidValue,
                   OnlineAccountResponse friendAccountValue)
        : uuid(uuidValue),
          chatUUID(chatUuidValue),
          friendAccount(std::move(friendAccountValue)) {}

    bool operator==(const FriendResponse& other) const = default;
    bool operator!=(const FriendResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static FriendResponse fromJson(const nlohmann::json& j);
};

/**
 * A single friend request.
 *
 * Use [from] and [to] comparing with "myself" to determine if it is incoming or outgoing.
 */
struct FriendRequestResponse {
    utils::UUID uuid;
    AccountResponse from;
    AccountResponse to;

    FriendRequestResponse() = default;
    FriendRequestResponse(utils::UUID uuidValue,
                          AccountResponse fromValue,
                          AccountResponse toValue)
        : uuid(uuidValue), from(std::move(fromValue)), to(std::move(toValue)) {}

    bool operator==(const FriendRequestResponse& other) const = default;
    bool operator!=(const FriendRequestResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static FriendRequestResponse fromJson(const nlohmann::json& j);
};

/**
 * A shortened game state identified by its ID and state identifier.
 */
struct GameOverviewResponse {
    utils::UUID chatRoomUUID;
    std::int64_t gameDataID = 0;
    utils::UUID gameUUID;
    gdx::Instant lastActivity{};
    AccountResponse lastPlayer;
    int maxPlayers = 0;
    std::string name;

    GameOverviewResponse() = default;
    GameOverviewResponse(utils::UUID chatRoomUuidValue,
                         std::int64_t gameDataIdValue,
                         utils::UUID gameUuidValue,
                         gdx::Instant lastActivityValue,
                         AccountResponse lastPlayerValue,
                         int maxPlayersValue,
                         std::string nameValue)
        : chatRoomUUID(chatRoomUuidValue),
          gameDataID(gameDataIdValue),
          gameUUID(gameUuidValue),
          lastActivity(lastActivityValue),
          lastPlayer(std::move(lastPlayerValue)),
          maxPlayers(maxPlayersValue),
          name(std::move(nameValue)) {}

    bool operator==(const GameOverviewResponse& other) const = default;
    bool operator!=(const GameOverviewResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GameOverviewResponse fromJson(const nlohmann::json& j);
};

/**
 * A single game state identified by its ID and state identifier; see [gameData].
 */
struct GameStateResponse {
    utils::UUID chatRoomUUID;
    std::string gameData;
    std::int64_t gameDataID = 0;
    gdx::Instant lastActivity{};
    AccountResponse lastPlayer;
    int maxPlayers = 0;
    std::string name;

    GameStateResponse() = default;
    GameStateResponse(utils::UUID chatRoomUuidValue,
                      std::string gameDataValue,
                      std::int64_t gameDataIdValue,
                      gdx::Instant lastActivityValue,
                      AccountResponse lastPlayerValue,
                      int maxPlayersValue,
                      std::string nameValue)
        : chatRoomUUID(chatRoomUuidValue),
          gameData(std::move(gameDataValue)),
          gameDataID(gameDataIdValue),
          lastActivity(lastActivityValue),
          lastPlayer(std::move(lastPlayerValue)),
          maxPlayers(maxPlayersValue),
          name(std::move(nameValue)) {}

    bool operator==(const GameStateResponse& other) const = default;
    bool operator!=(const GameStateResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GameStateResponse fromJson(const nlohmann::json& j);
};

/**
 * The response a user receives after uploading a new game state successfully.
 */
struct GameUploadResponse {
    std::int64_t gameDataID = 0;

    GameUploadResponse() = default;
    explicit GameUploadResponse(std::int64_t gameDataIdValue) : gameDataID(gameDataIdValue) {}

    bool operator==(const GameUploadResponse& other) const = default;
    bool operator!=(const GameUploadResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GameUploadResponse fromJson(const nlohmann::json& j);
};

/**
 * All chat rooms your user has access to.
 */
struct GetAllChatsResponse {
    std::vector<ChatSmall> friendChatRooms;
    std::vector<ChatSmall> gameChatRooms;
    std::vector<ChatSmall> lobbyChatRooms;

    GetAllChatsResponse() = default;
    GetAllChatsResponse(std::vector<ChatSmall> friendRooms,
                        std::vector<ChatSmall> gameRooms,
                        std::vector<ChatSmall> lobbyRooms)
        : friendChatRooms(std::move(friendRooms)),
          gameChatRooms(std::move(gameRooms)),
          lobbyChatRooms(std::move(lobbyRooms)) {}

    bool operator==(const GetAllChatsResponse& other) const = default;
    bool operator!=(const GetAllChatsResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GetAllChatsResponse fromJson(const nlohmann::json& j);
};

/**
 * The response to a get chat request.
 */
struct GetChatResponse {
    std::vector<ChatMember> members;
    std::vector<ChatMessage> messages;

    GetChatResponse() = default;
    GetChatResponse(std::vector<ChatMember> membersValue, std::vector<ChatMessage> messagesValue)
        : members(std::move(membersValue)), messages(std::move(messagesValue)) {}

    bool operator==(const GetChatResponse& other) const = default;
    bool operator!=(const GetChatResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GetChatResponse fromJson(const nlohmann::json& j);
};

/**
 * A list of your friends and friend requests.
 */
struct GetFriendResponse {
    std::vector<FriendResponse> friends;
    std::vector<FriendRequestResponse> friendRequests;

    GetFriendResponse() = default;
    GetFriendResponse(std::vector<FriendResponse> friendsValue,
                      std::vector<FriendRequestResponse> friendRequestsValue)
        : friends(std::move(friendsValue)), friendRequests(std::move(friendRequestsValue)) {}

    bool operator==(const GetFriendResponse& other) const = default;
    bool operator!=(const GetFriendResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GetFriendResponse fromJson(const nlohmann::json& j);
};

/**
 * An overview of games a player participates in.
 */
struct GetGameOverviewResponse {
    std::vector<GameOverviewResponse> games;

    GetGameOverviewResponse() = default;
    explicit GetGameOverviewResponse(std::vector<GameOverviewResponse> gamesValue)
        : games(std::move(gamesValue)) {}

    bool operator==(const GetGameOverviewResponse& other) const = default;
    bool operator!=(const GetGameOverviewResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GetGameOverviewResponse fromJson(const nlohmann::json& j);
};

/**
 * A single invite.
 */
struct GetInvite {
    gdx::Instant createdAt{};
    AccountResponse from;
    utils::UUID uuid;
    utils::UUID lobbyUUID;

    GetInvite() = default;
    GetInvite(gdx::Instant createdAtValue,
              AccountResponse fromValue,
              utils::UUID uuidValue,
              utils::UUID lobbyUuidValue)
        : createdAt(createdAtValue),
          from(std::move(fromValue)),
          uuid(uuidValue),
          lobbyUUID(lobbyUuidValue) {}

    bool operator==(const GetInvite& other) const = default;
    bool operator!=(const GetInvite& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GetInvite fromJson(const nlohmann::json& j);
};

/**
 * The invites that an account has received.
 */
struct GetInvitesResponse {
    std::vector<GetInvite> invites;

    GetInvitesResponse() = default;
    explicit GetInvitesResponse(std::vector<GetInvite> invitesValue)
        : invites(std::move(invitesValue)) {}

    bool operator==(const GetInvitesResponse& other) const = default;
    bool operator!=(const GetInvitesResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GetInvitesResponse fromJson(const nlohmann::json& j);
};

/**
 * A single lobby summary (returned in lobby lists).
 */
struct LobbyResponse {
    utils::UUID uuid;
    std::string name;
    int maxPlayers = 0;
    int currentPlayers = 0;
    utils::UUID chatRoomUUID;
    gdx::Instant createdAt{};
    bool hasPassword = false;
    AccountResponse owner;

    LobbyResponse() = default;
    LobbyResponse(utils::UUID uuidValue,
                  std::string nameValue,
                  int maxPlayersValue,
                  int currentPlayersValue,
                  utils::UUID chatRoomUuidValue,
                  gdx::Instant createdAtValue,
                  bool hasPasswordValue,
                  AccountResponse ownerValue)
        : uuid(uuidValue),
          name(std::move(nameValue)),
          maxPlayers(maxPlayersValue),
          currentPlayers(currentPlayersValue),
          chatRoomUUID(chatRoomUuidValue),
          createdAt(createdAtValue),
          hasPassword(hasPasswordValue),
          owner(std::move(ownerValue)) {}

    bool operator==(const LobbyResponse& other) const = default;
    bool operator!=(const LobbyResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static LobbyResponse fromJson(const nlohmann::json& j);
};

/**
 * The lobbies that are open.
 */
struct GetLobbiesResponse {
    std::vector<LobbyResponse> lobbies;

    GetLobbiesResponse() = default;
    explicit GetLobbiesResponse(std::vector<LobbyResponse> lobbiesValue)
        : lobbies(std::move(lobbiesValue)) {}

    bool operator==(const GetLobbiesResponse& other) const = default;
    bool operator!=(const GetLobbiesResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GetLobbiesResponse fromJson(const nlohmann::json& j);
};

/**
 * A single lobby fetched by its own UUID (includes full player account list).
 */
struct GetLobbyResponse {
    utils::UUID uuid;
    std::string name;
    int maxPlayers = 0;
    std::vector<AccountResponse> currentPlayers;
    utils::UUID chatRoomUUID;
    gdx::Instant createdAt{};
    bool hasPassword = false;
    AccountResponse owner;

    GetLobbyResponse() = default;
    GetLobbyResponse(utils::UUID uuidValue,
                     std::string nameValue,
                     int maxPlayersValue,
                     std::vector<AccountResponse> currentPlayersValue,
                     utils::UUID chatRoomUuidValue,
                     gdx::Instant createdAtValue,
                     bool hasPasswordValue,
                     AccountResponse ownerValue)
        : uuid(uuidValue),
          name(std::move(nameValue)),
          maxPlayers(maxPlayersValue),
          currentPlayers(std::move(currentPlayersValue)),
          chatRoomUUID(chatRoomUuidValue),
          createdAt(createdAtValue),
          hasPassword(hasPasswordValue),
          owner(std::move(ownerValue)) {}

    bool operator==(const GetLobbyResponse& other) const = default;
    bool operator!=(const GetLobbyResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GetLobbyResponse fromJson(const nlohmann::json& j);
};

/**
 * The response when starting a game.
 */
struct StartGameResponse {
    utils::UUID gameChatUUID;
    utils::UUID gameUUID;

    StartGameResponse() = default;
    StartGameResponse(utils::UUID gameChatUuidValue, utils::UUID gameUuidValue)
        : gameChatUUID(gameChatUuidValue), gameUUID(gameUuidValue) {}

    bool operator==(const StartGameResponse& other) const = default;
    bool operator!=(const StartGameResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static StartGameResponse fromJson(const nlohmann::json& j);
};

/**
 * The version data for clients.
 */
struct VersionResponse {
    int version = 0;

    VersionResponse() = default;
    explicit VersionResponse(int versionValue) : version(versionValue) {}

    bool operator==(const VersionResponse& other) const = default;
    bool operator!=(const VersionResponse& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static VersionResponse fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const AccountResponse& value);
void from_json(const nlohmann::json& j, AccountResponse& value);
void to_json(nlohmann::json& j, const ApiErrorResponse& value);
void from_json(const nlohmann::json& j, ApiErrorResponse& value);
void to_json(nlohmann::json& j, const ChatMember& value);
void from_json(const nlohmann::json& j, ChatMember& value);
void to_json(nlohmann::json& j, const ChatMessage& value);
void from_json(const nlohmann::json& j, ChatMessage& value);
void to_json(nlohmann::json& j, const ChatSmall& value);
void from_json(const nlohmann::json& j, ChatSmall& value);
void to_json(nlohmann::json& j, const CreateLobbyResponse& value);
void from_json(const nlohmann::json& j, CreateLobbyResponse& value);
void to_json(nlohmann::json& j, const OnlineAccountResponse& value);
void from_json(const nlohmann::json& j, OnlineAccountResponse& value);
void to_json(nlohmann::json& j, const FriendResponse& value);
void from_json(const nlohmann::json& j, FriendResponse& value);
void to_json(nlohmann::json& j, const FriendRequestResponse& value);
void from_json(const nlohmann::json& j, FriendRequestResponse& value);
void to_json(nlohmann::json& j, const GameOverviewResponse& value);
void from_json(const nlohmann::json& j, GameOverviewResponse& value);
void to_json(nlohmann::json& j, const GameStateResponse& value);
void from_json(const nlohmann::json& j, GameStateResponse& value);
void to_json(nlohmann::json& j, const GameUploadResponse& value);
void from_json(const nlohmann::json& j, GameUploadResponse& value);
void to_json(nlohmann::json& j, const GetAllChatsResponse& value);
void from_json(const nlohmann::json& j, GetAllChatsResponse& value);
void to_json(nlohmann::json& j, const GetChatResponse& value);
void from_json(const nlohmann::json& j, GetChatResponse& value);
void to_json(nlohmann::json& j, const GetFriendResponse& value);
void from_json(const nlohmann::json& j, GetFriendResponse& value);
void to_json(nlohmann::json& j, const GetGameOverviewResponse& value);
void from_json(const nlohmann::json& j, GetGameOverviewResponse& value);
void to_json(nlohmann::json& j, const GetInvite& value);
void from_json(const nlohmann::json& j, GetInvite& value);
void to_json(nlohmann::json& j, const GetInvitesResponse& value);
void from_json(const nlohmann::json& j, GetInvitesResponse& value);
void to_json(nlohmann::json& j, const LobbyResponse& value);
void from_json(const nlohmann::json& j, LobbyResponse& value);
void to_json(nlohmann::json& j, const GetLobbiesResponse& value);
void from_json(const nlohmann::json& j, GetLobbiesResponse& value);
void to_json(nlohmann::json& j, const GetLobbyResponse& value);
void from_json(const nlohmann::json& j, GetLobbyResponse& value);
void to_json(nlohmann::json& j, const StartGameResponse& value);
void from_json(const nlohmann::json& j, StartGameResponse& value);
void to_json(nlohmann::json& j, const VersionResponse& value);
void from_json(const nlohmann::json& j, VersionResponse& value);

} // namespace unciv::logic::multiplayer::apiv2
