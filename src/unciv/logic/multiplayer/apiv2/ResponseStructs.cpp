#include "unciv/logic/multiplayer/apiv2/ResponseStructs.hpp"

#include "unciv/logic/multiplayer/apiv2/ApiV2Wrapper.hpp"
#include "unciv/logic/multiplayer/apiv2/JsonSerializers.hpp"

#include <stdexcept>
#include <string>

namespace unciv::logic::multiplayer::apiv2 {

namespace {

void requireObject(const nlohmann::json& j, const char* typeName) {
    if (!j.is_object()) {
        throw std::invalid_argument(std::string("Expected JSON object for ") + typeName);
    }
}

std::string requireString(const nlohmann::json& j, const char* key, const char* typeName) {
    if (!j.contains(key) || !j.at(key).is_string()) {
        throw std::invalid_argument(std::string("Missing or invalid string field '") + key +
                                    "' in " + typeName);
    }
    return j.at(key).get<std::string>();
}

int requireInt(const nlohmann::json& j, const char* key, const char* typeName) {
    if (!j.contains(key) || !j.at(key).is_number_integer()) {
        throw std::invalid_argument(std::string("Missing or invalid integer field '") + key +
                                    "' in " + typeName);
    }
    return j.at(key).get<int>();
}

std::int64_t requireInt64(const nlohmann::json& j, const char* key, const char* typeName) {
    if (!j.contains(key) || !j.at(key).is_number_integer()) {
        throw std::invalid_argument(std::string("Missing or invalid int64 field '") + key +
                                    "' in " + typeName);
    }
    return j.at(key).get<std::int64_t>();
}

bool requireBool(const nlohmann::json& j, const char* key, const char* typeName) {
    if (!j.contains(key) || !j.at(key).is_boolean()) {
        throw std::invalid_argument(std::string("Missing or invalid boolean field '") + key +
                                    "' in " + typeName);
    }
    return j.at(key).get<bool>();
}

utils::UUID requireUUID(const nlohmann::json& j, const char* key, const char* typeName) {
    return UUIDSerializer::deserialize(requireString(j, key, typeName));
}

std::optional<utils::UUID> optionalUUID(const nlohmann::json& j,
                                        const char* key,
                                        const char* typeName) {
    if (!j.contains(key) || j.at(key).is_null()) {
        return std::nullopt;
    }
    if (!j.at(key).is_string()) {
        throw std::invalid_argument(std::string("Invalid nullable UUID field '") + key +
                                    "' in " + typeName);
    }
    return UUIDSerializer::deserialize(j.at(key).get<std::string>());
}

gdx::Instant requireInstant(const nlohmann::json& j, const char* key, const char* typeName) {
    return InstantSerializer::deserialize(requireString(j, key, typeName));
}

template <typename T>
std::vector<T> requireArray(const nlohmann::json& j, const char* key, const char* typeName) {
    if (!j.contains(key) || !j.at(key).is_array()) {
        throw std::invalid_argument(std::string("Missing or invalid array field '") + key +
                                    "' in " + typeName);
    }
    std::vector<T> out;
    const auto& arr = j.at(key);
    out.reserve(arr.size());
    for (const auto& elem : arr) {
        out.push_back(T::fromJson(elem));
    }
    return out;
}

template <typename T>
nlohmann::json serializeArray(const std::vector<T>& items) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& item : items) {
        arr.push_back(item.toJson());
    }
    return arr;
}

template <typename T>
T requireStruct(const nlohmann::json& j, const char* key, const char* typeName) {
    if (!j.contains(key) || !j.at(key).is_object()) {
        throw std::invalid_argument(std::string("Missing or invalid object field '") + key +
                                    "' in " + typeName);
    }
    return T::fromJson(j.at(key));
}

} // namespace

// ============================================================================
// ApiStatusCode
// ============================================================================

int apiStatusCodeValue(ApiStatusCode code) noexcept {
    return static_cast<int>(code);
}

const std::string& apiStatusCodeMessage(ApiStatusCode code) {
    static const std::string kUnauthenticated = "You are not logged in. Please login first.";
    static const std::string kNotFound =
        "The operation couldn't be completed, since the resource was not found.";
    static const std::string kInvalidContentType =
        "The media content type was invalid. Please report this as a bug.";
    static const std::string kInvalidJson =
        "The server didn't understand the sent data. Please report this as a bug.";
    static const std::string kPayloadOverflow =
        "The amount of data sent to the server was too large. Please report this as a bug.";
    static const std::string kLoginFailed =
        "The login failed. Is the username and password correct?";
    static const std::string kUsernameAlreadyOccupied =
        "The selected username is already taken. Please choose another name.";
    static const std::string kInvalidPassword =
        "This password is not valid. Please choose another password.";
    static const std::string kEmptyJson =
        "The server encountered an empty JSON problem. Please report this as a bug.";
    static const std::string kInvalidUsername =
        "The username is not valid. Please choose another one.";
    static const std::string kInvalidDisplayName =
        "The display name is not valid. Please choose another one.";
    static const std::string kFriendshipAlreadyRequested =
        "You have already requested friendship with this player. Please wait until the request is accepted.";
    static const std::string kAlreadyFriends =
        "You are already friends, you can't request it again.";
    static const std::string kMissingPrivileges =
        "You don't have the required privileges to perform this operation.";
    static const std::string kInvalidMaxPlayersCount =
        "The maximum number of players for this lobby is out of the supported range for this server. Please adjust the number. Two players should always work.";
    static const std::string kAlreadyInALobby =
        "You are already in another lobby. You need to close or leave the other lobby before.";
    static const std::string kInvalidUuid =
        "The operation could not be completed, since an invalid UUID was given. Please retry later or restart the game. If the problem persists, please report this as a bug.";
    static const std::string kInvalidLobbyUuid =
        "The lobby was not found. Maybe it has already been closed?";
    static const std::string kInvalidFriendUuid =
        "You must be friends with the other player before this action can be completed. Try again later.";
    static const std::string kGameNotFound =
        "The game was not found on the server. Try again later. If the problem persists, the game was probably already removed from the server, sorry.";
    static const std::string kInvalidMessage =
        "This message could not be sent, since it was invalid. Remove any invalid characters and try again.";
    static const std::string kWsNotConnected =
        "The WebSocket is not available. Please restart the game and try again. If the problem persists, please report this as a bug.";
    static const std::string kLobbyFull =
        "The lobby is currently full. You can't join right now.";
    static const std::string kInvalidPlayerUUID =
        "The ID of the player was invalid. Does the player exist? Please try again. If the problem persists, please report this as a bug.";
    static const std::string kInternalServerError =
        "Internal server error. Please report this as a bug.";
    static const std::string kDatabaseError =
        "Internal server database error. Please report this as a bug.";
    static const std::string kSessionError =
        "Internal session error. Please report this as a bug.";

    switch (code) {
        case ApiStatusCode::Unauthenticated: return kUnauthenticated;
        case ApiStatusCode::NotFound: return kNotFound;
        case ApiStatusCode::InvalidContentType: return kInvalidContentType;
        case ApiStatusCode::InvalidJson: return kInvalidJson;
        case ApiStatusCode::PayloadOverflow: return kPayloadOverflow;
        case ApiStatusCode::LoginFailed: return kLoginFailed;
        case ApiStatusCode::UsernameAlreadyOccupied: return kUsernameAlreadyOccupied;
        case ApiStatusCode::InvalidPassword: return kInvalidPassword;
        case ApiStatusCode::EmptyJson: return kEmptyJson;
        case ApiStatusCode::InvalidUsername: return kInvalidUsername;
        case ApiStatusCode::InvalidDisplayName: return kInvalidDisplayName;
        case ApiStatusCode::FriendshipAlreadyRequested: return kFriendshipAlreadyRequested;
        case ApiStatusCode::AlreadyFriends: return kAlreadyFriends;
        case ApiStatusCode::MissingPrivileges: return kMissingPrivileges;
        case ApiStatusCode::InvalidMaxPlayersCount: return kInvalidMaxPlayersCount;
        case ApiStatusCode::AlreadyInALobby: return kAlreadyInALobby;
        case ApiStatusCode::InvalidUuid: return kInvalidUuid;
        case ApiStatusCode::InvalidLobbyUuid: return kInvalidLobbyUuid;
        case ApiStatusCode::InvalidFriendUuid: return kInvalidFriendUuid;
        case ApiStatusCode::GameNotFound: return kGameNotFound;
        case ApiStatusCode::InvalidMessage: return kInvalidMessage;
        case ApiStatusCode::WsNotConnected: return kWsNotConnected;
        case ApiStatusCode::LobbyFull: return kLobbyFull;
        case ApiStatusCode::InvalidPlayerUUID: return kInvalidPlayerUUID;
        case ApiStatusCode::InternalServerError: return kInternalServerError;
        case ApiStatusCode::DatabaseError: return kDatabaseError;
        case ApiStatusCode::SessionError: return kSessionError;
    }
    return kInternalServerError;
}

const std::string& apiStatusCodeName(ApiStatusCode code) {
    static const std::string kUnauthenticated = "Unauthenticated";
    static const std::string kNotFound = "NotFound";
    static const std::string kInvalidContentType = "InvalidContentType";
    static const std::string kInvalidJson = "InvalidJson";
    static const std::string kPayloadOverflow = "PayloadOverflow";
    static const std::string kLoginFailed = "LoginFailed";
    static const std::string kUsernameAlreadyOccupied = "UsernameAlreadyOccupied";
    static const std::string kInvalidPassword = "InvalidPassword";
    static const std::string kEmptyJson = "EmptyJson";
    static const std::string kInvalidUsername = "InvalidUsername";
    static const std::string kInvalidDisplayName = "InvalidDisplayName";
    static const std::string kFriendshipAlreadyRequested = "FriendshipAlreadyRequested";
    static const std::string kAlreadyFriends = "AlreadyFriends";
    static const std::string kMissingPrivileges = "MissingPrivileges";
    static const std::string kInvalidMaxPlayersCount = "InvalidMaxPlayersCount";
    static const std::string kAlreadyInALobby = "AlreadyInALobby";
    static const std::string kInvalidUuid = "InvalidUuid";
    static const std::string kInvalidLobbyUuid = "InvalidLobbyUuid";
    static const std::string kInvalidFriendUuid = "InvalidFriendUuid";
    static const std::string kGameNotFound = "GameNotFound";
    static const std::string kInvalidMessage = "InvalidMessage";
    static const std::string kWsNotConnected = "WsNotConnected";
    static const std::string kLobbyFull = "LobbyFull";
    static const std::string kInvalidPlayerUUID = "InvalidPlayerUUID";
    static const std::string kInternalServerError = "InternalServerError";
    static const std::string kDatabaseError = "DatabaseError";
    static const std::string kSessionError = "SessionError";

    switch (code) {
        case ApiStatusCode::Unauthenticated: return kUnauthenticated;
        case ApiStatusCode::NotFound: return kNotFound;
        case ApiStatusCode::InvalidContentType: return kInvalidContentType;
        case ApiStatusCode::InvalidJson: return kInvalidJson;
        case ApiStatusCode::PayloadOverflow: return kPayloadOverflow;
        case ApiStatusCode::LoginFailed: return kLoginFailed;
        case ApiStatusCode::UsernameAlreadyOccupied: return kUsernameAlreadyOccupied;
        case ApiStatusCode::InvalidPassword: return kInvalidPassword;
        case ApiStatusCode::EmptyJson: return kEmptyJson;
        case ApiStatusCode::InvalidUsername: return kInvalidUsername;
        case ApiStatusCode::InvalidDisplayName: return kInvalidDisplayName;
        case ApiStatusCode::FriendshipAlreadyRequested: return kFriendshipAlreadyRequested;
        case ApiStatusCode::AlreadyFriends: return kAlreadyFriends;
        case ApiStatusCode::MissingPrivileges: return kMissingPrivileges;
        case ApiStatusCode::InvalidMaxPlayersCount: return kInvalidMaxPlayersCount;
        case ApiStatusCode::AlreadyInALobby: return kAlreadyInALobby;
        case ApiStatusCode::InvalidUuid: return kInvalidUuid;
        case ApiStatusCode::InvalidLobbyUuid: return kInvalidLobbyUuid;
        case ApiStatusCode::InvalidFriendUuid: return kInvalidFriendUuid;
        case ApiStatusCode::GameNotFound: return kGameNotFound;
        case ApiStatusCode::InvalidMessage: return kInvalidMessage;
        case ApiStatusCode::WsNotConnected: return kWsNotConnected;
        case ApiStatusCode::LobbyFull: return kLobbyFull;
        case ApiStatusCode::InvalidPlayerUUID: return kInvalidPlayerUUID;
        case ApiStatusCode::InternalServerError: return kInternalServerError;
        case ApiStatusCode::DatabaseError: return kDatabaseError;
        case ApiStatusCode::SessionError: return kSessionError;
    }
    return kInternalServerError;
}

const std::array<ApiStatusCode, 27>& allApiStatusCodes() noexcept {
    static constexpr std::array<ApiStatusCode, 27> kCodes = {
        ApiStatusCode::Unauthenticated,
        ApiStatusCode::NotFound,
        ApiStatusCode::InvalidContentType,
        ApiStatusCode::InvalidJson,
        ApiStatusCode::PayloadOverflow,
        ApiStatusCode::LoginFailed,
        ApiStatusCode::UsernameAlreadyOccupied,
        ApiStatusCode::InvalidPassword,
        ApiStatusCode::EmptyJson,
        ApiStatusCode::InvalidUsername,
        ApiStatusCode::InvalidDisplayName,
        ApiStatusCode::FriendshipAlreadyRequested,
        ApiStatusCode::AlreadyFriends,
        ApiStatusCode::MissingPrivileges,
        ApiStatusCode::InvalidMaxPlayersCount,
        ApiStatusCode::AlreadyInALobby,
        ApiStatusCode::InvalidUuid,
        ApiStatusCode::InvalidLobbyUuid,
        ApiStatusCode::InvalidFriendUuid,
        ApiStatusCode::GameNotFound,
        ApiStatusCode::InvalidMessage,
        ApiStatusCode::WsNotConnected,
        ApiStatusCode::LobbyFull,
        ApiStatusCode::InvalidPlayerUUID,
        ApiStatusCode::InternalServerError,
        ApiStatusCode::DatabaseError,
        ApiStatusCode::SessionError
    };
    return kCodes;
}

ApiStatusCode apiStatusCodeByValue(int value) {
    for (ApiStatusCode code : allApiStatusCodes()) {
        if (static_cast<int>(code) == value) {
            return code;
        }
    }
    throw std::invalid_argument("Unknown ApiStatusCode integer value: " + std::to_string(value));
}

void to_json(nlohmann::json& j, ApiStatusCode code) {
    j = ApiStatusCodeSerializer::serialize(code);
}

void from_json(const nlohmann::json& j, ApiStatusCode& code) {
    if (!j.is_number_integer()) {
        throw std::invalid_argument("ApiStatusCode JSON value must be an integer");
    }
    code = ApiStatusCodeSerializer::deserialize(j.get<int>());
}

// ============================================================================
// AccountResponse
// ============================================================================

std::string AccountResponse::toString() const {
    return "AccountResponse(username=" + username + ", displayName=" + displayName +
           ", uuid=" + uuid.toString() + ")";
}

nlohmann::json AccountResponse::toJson() const {
    return nlohmann::json{
        {"username", username},
        {"display_name", displayName},
        {"uuid", UUIDSerializer::serialize(uuid)}
    };
}

AccountResponse AccountResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "AccountResponse");
    return AccountResponse(
        requireString(j, "username", "AccountResponse"),
        requireString(j, "display_name", "AccountResponse"),
        requireUUID(j, "uuid", "AccountResponse"));
}

// ============================================================================
// ApiErrorResponse
// ============================================================================

ApiException ApiErrorResponse::to() const {
    return ApiException(*this);
}

std::string ApiErrorResponse::toString() const {
    return "ApiErrorResponse(message=" + message + ", statusCode=" +
           apiStatusCodeName(statusCode) + ")";
}

nlohmann::json ApiErrorResponse::toJson() const {
    return nlohmann::json{
        {"message", message},
        {"status_code", ApiStatusCodeSerializer::serialize(statusCode)}
    };
}

ApiErrorResponse ApiErrorResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "ApiErrorResponse");
    return ApiErrorResponse(
        requireString(j, "message", "ApiErrorResponse"),
        ApiStatusCodeSerializer::deserialize(requireInt(j, "status_code", "ApiErrorResponse")));
}

// ============================================================================
// ChatMember
// ============================================================================

std::string ChatMember::toString() const {
    return "ChatMember(uuid=" + uuid.toString() + ", username=" + username +
           ", displayName=" + displayName + ", joinedAt=" + InstantSerializer::serialize(joinedAt) + ")";
}

nlohmann::json ChatMember::toJson() const {
    return nlohmann::json{
        {"uuid", UUIDSerializer::serialize(uuid)},
        {"username", username},
        {"display_name", displayName},
        {"joined_at", InstantSerializer::serialize(joinedAt)}
    };
}

ChatMember ChatMember::fromJson(const nlohmann::json& j) {
    requireObject(j, "ChatMember");
    return ChatMember(
        requireUUID(j, "uuid", "ChatMember"),
        requireString(j, "username", "ChatMember"),
        requireString(j, "display_name", "ChatMember"),
        requireInstant(j, "joined_at", "ChatMember"));
}

// ============================================================================
// ChatMessage
// ============================================================================

std::string ChatMessage::toString() const {
    return "ChatMessage(uuid=" + uuid.toString() + ", sender=" + sender.toString() +
           ", message=" + message + ", createdAt=" + InstantSerializer::serialize(createdAt) + ")";
}

nlohmann::json ChatMessage::toJson() const {
    return nlohmann::json{
        {"uuid", UUIDSerializer::serialize(uuid)},
        {"sender", sender.toJson()},
        {"message", message},
        {"created_at", InstantSerializer::serialize(createdAt)}
    };
}

ChatMessage ChatMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "ChatMessage");
    return ChatMessage(
        requireUUID(j, "uuid", "ChatMessage"),
        requireStruct<AccountResponse>(j, "sender", "ChatMessage"),
        requireString(j, "message", "ChatMessage"),
        requireInstant(j, "created_at", "ChatMessage"));
}

// ============================================================================
// ChatSmall
// ============================================================================

std::string ChatSmall::toString() const {
    return "ChatSmall(uuid=" + uuid.toString() + ", lastMessageUUID=" +
           (lastMessageUUID.has_value() ? lastMessageUUID->toString() : "null") + ")";
}

nlohmann::json ChatSmall::toJson() const {
    nlohmann::json j = {
        {"uuid", UUIDSerializer::serialize(uuid)}
    };
    if (lastMessageUUID.has_value()) {
        j["last_message_uuid"] = UUIDSerializer::serialize(*lastMessageUUID);
    } else {
        j["last_message_uuid"] = nullptr;
    }
    return j;
}

ChatSmall ChatSmall::fromJson(const nlohmann::json& j) {
    requireObject(j, "ChatSmall");
    return ChatSmall(
        requireUUID(j, "uuid", "ChatSmall"),
        optionalUUID(j, "last_message_uuid", "ChatSmall"));
}

// ============================================================================
// CreateLobbyResponse
// ============================================================================

std::string CreateLobbyResponse::toString() const {
    return "CreateLobbyResponse(lobbyUUID=" + lobbyUUID.toString() +
           ", lobbyChatRoomUUID=" + lobbyChatRoomUUID.toString() + ")";
}

nlohmann::json CreateLobbyResponse::toJson() const {
    return nlohmann::json{
        {"lobby_uuid", UUIDSerializer::serialize(lobbyUUID)},
        {"lobby_chat_room_uuid", UUIDSerializer::serialize(lobbyChatRoomUUID)}
    };
}

CreateLobbyResponse CreateLobbyResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "CreateLobbyResponse");
    return CreateLobbyResponse(
        requireUUID(j, "lobby_uuid", "CreateLobbyResponse"),
        requireUUID(j, "lobby_chat_room_uuid", "CreateLobbyResponse"));
}

// ============================================================================
// OnlineAccountResponse
// ============================================================================

std::string OnlineAccountResponse::toString() const {
    return std::string("OnlineAccountResponse(online=") + (online ? "true" : "false") +
           ", uuid=" + uuid.toString() + ", username=" + username +
           ", displayName=" + displayName + ")";
}

nlohmann::json OnlineAccountResponse::toJson() const {
    return nlohmann::json{
        {"online", online},
        {"uuid", UUIDSerializer::serialize(uuid)},
        {"username", username},
        {"display_name", displayName}
    };
}

OnlineAccountResponse OnlineAccountResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "OnlineAccountResponse");
    return OnlineAccountResponse(
        requireBool(j, "online", "OnlineAccountResponse"),
        requireUUID(j, "uuid", "OnlineAccountResponse"),
        requireString(j, "username", "OnlineAccountResponse"),
        requireString(j, "display_name", "OnlineAccountResponse"));
}

// ============================================================================
// FriendResponse
// ============================================================================

std::string FriendResponse::toString() const {
    return "FriendResponse(uuid=" + uuid.toString() + ", chatUUID=" + chatUUID.toString() +
           ", friend=" + friendAccount.toString() + ")";
}

nlohmann::json FriendResponse::toJson() const {
    return nlohmann::json{
        {"uuid", UUIDSerializer::serialize(uuid)},
        {"chat_uuid", UUIDSerializer::serialize(chatUUID)},
        {"friend", friendAccount.toJson()}
    };
}

FriendResponse FriendResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "FriendResponse");
    return FriendResponse(
        requireUUID(j, "uuid", "FriendResponse"),
        requireUUID(j, "chat_uuid", "FriendResponse"),
        requireStruct<OnlineAccountResponse>(j, "friend", "FriendResponse"));
}

// ============================================================================
// FriendRequestResponse
// ============================================================================

std::string FriendRequestResponse::toString() const {
    return "FriendRequestResponse(uuid=" + uuid.toString() + ", from=" + from.toString() +
           ", to=" + to.toString() + ")";
}

nlohmann::json FriendRequestResponse::toJson() const {
    return nlohmann::json{
        {"uuid", UUIDSerializer::serialize(uuid)},
        {"from", from.toJson()},
        {"to", to.toJson()}
    };
}

FriendRequestResponse FriendRequestResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "FriendRequestResponse");
    return FriendRequestResponse(
        requireUUID(j, "uuid", "FriendRequestResponse"),
        requireStruct<AccountResponse>(j, "from", "FriendRequestResponse"),
        requireStruct<AccountResponse>(j, "to", "FriendRequestResponse"));
}

// ============================================================================
// GameOverviewResponse
// ============================================================================

std::string GameOverviewResponse::toString() const {
    return "GameOverviewResponse(chatRoomUUID=" + chatRoomUUID.toString() +
           ", gameDataID=" + std::to_string(gameDataID) +
           ", gameUUID=" + gameUUID.toString() +
           ", lastActivity=" + InstantSerializer::serialize(lastActivity) +
           ", lastPlayer=" + lastPlayer.toString() +
           ", maxPlayers=" + std::to_string(maxPlayers) +
           ", name=" + name + ")";
}

nlohmann::json GameOverviewResponse::toJson() const {
    return nlohmann::json{
        {"chat_room_uuid", UUIDSerializer::serialize(chatRoomUUID)},
        {"game_data_id", gameDataID},
        {"game_uuid", UUIDSerializer::serialize(gameUUID)},
        {"last_activity", InstantSerializer::serialize(lastActivity)},
        {"last_player", lastPlayer.toJson()},
        {"max_players", maxPlayers},
        {"name", name}
    };
}

GameOverviewResponse GameOverviewResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "GameOverviewResponse");
    return GameOverviewResponse(
        requireUUID(j, "chat_room_uuid", "GameOverviewResponse"),
        requireInt64(j, "game_data_id", "GameOverviewResponse"),
        requireUUID(j, "game_uuid", "GameOverviewResponse"),
        requireInstant(j, "last_activity", "GameOverviewResponse"),
        requireStruct<AccountResponse>(j, "last_player", "GameOverviewResponse"),
        requireInt(j, "max_players", "GameOverviewResponse"),
        requireString(j, "name", "GameOverviewResponse"));
}

// ============================================================================
// GameStateResponse
// ============================================================================

std::string GameStateResponse::toString() const {
    return "GameStateResponse(chatRoomUUID=" + chatRoomUUID.toString() +
           ", gameData=<" + std::to_string(gameData.size()) + " bytes>" +
           ", gameDataID=" + std::to_string(gameDataID) +
           ", lastActivity=" + InstantSerializer::serialize(lastActivity) +
           ", lastPlayer=" + lastPlayer.toString() +
           ", maxPlayers=" + std::to_string(maxPlayers) +
           ", name=" + name + ")";
}

nlohmann::json GameStateResponse::toJson() const {
    return nlohmann::json{
        {"chat_room_uuid", UUIDSerializer::serialize(chatRoomUUID)},
        {"game_data", gameData},
        {"game_data_id", gameDataID},
        {"last_activity", InstantSerializer::serialize(lastActivity)},
        {"last_player", lastPlayer.toJson()},
        {"max_players", maxPlayers},
        {"name", name}
    };
}

GameStateResponse GameStateResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "GameStateResponse");
    return GameStateResponse(
        requireUUID(j, "chat_room_uuid", "GameStateResponse"),
        requireString(j, "game_data", "GameStateResponse"),
        requireInt64(j, "game_data_id", "GameStateResponse"),
        requireInstant(j, "last_activity", "GameStateResponse"),
        requireStruct<AccountResponse>(j, "last_player", "GameStateResponse"),
        requireInt(j, "max_players", "GameStateResponse"),
        requireString(j, "name", "GameStateResponse"));
}

// ============================================================================
// GameUploadResponse
// ============================================================================

std::string GameUploadResponse::toString() const {
    return "GameUploadResponse(gameDataID=" + std::to_string(gameDataID) + ")";
}

nlohmann::json GameUploadResponse::toJson() const {
    return nlohmann::json{
        {"game_data_id", gameDataID}
    };
}

GameUploadResponse GameUploadResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "GameUploadResponse");
    return GameUploadResponse(requireInt64(j, "game_data_id", "GameUploadResponse"));
}

// ============================================================================
// GetAllChatsResponse
// ============================================================================

std::string GetAllChatsResponse::toString() const {
    return "GetAllChatsResponse(friendChatRooms=" + std::to_string(friendChatRooms.size()) +
           ", gameChatRooms=" + std::to_string(gameChatRooms.size()) +
           ", lobbyChatRooms=" + std::to_string(lobbyChatRooms.size()) + ")";
}

nlohmann::json GetAllChatsResponse::toJson() const {
    return nlohmann::json{
        {"friend_chat_rooms", serializeArray(friendChatRooms)},
        {"game_chat_rooms", serializeArray(gameChatRooms)},
        {"lobby_chat_rooms", serializeArray(lobbyChatRooms)}
    };
}

GetAllChatsResponse GetAllChatsResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "GetAllChatsResponse");
    return GetAllChatsResponse(
        requireArray<ChatSmall>(j, "friend_chat_rooms", "GetAllChatsResponse"),
        requireArray<ChatSmall>(j, "game_chat_rooms", "GetAllChatsResponse"),
        requireArray<ChatSmall>(j, "lobby_chat_rooms", "GetAllChatsResponse"));
}

// ============================================================================
// GetChatResponse
// ============================================================================

std::string GetChatResponse::toString() const {
    return "GetChatResponse(members=" + std::to_string(members.size()) +
           ", messages=" + std::to_string(messages.size()) + ")";
}

nlohmann::json GetChatResponse::toJson() const {
    return nlohmann::json{
        {"members", serializeArray(members)},
        {"messages", serializeArray(messages)}
    };
}

GetChatResponse GetChatResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "GetChatResponse");
    return GetChatResponse(
        requireArray<ChatMember>(j, "members", "GetChatResponse"),
        requireArray<ChatMessage>(j, "messages", "GetChatResponse"));
}

// ============================================================================
// GetFriendResponse
// ============================================================================

std::string GetFriendResponse::toString() const {
    return "GetFriendResponse(friends=" + std::to_string(friends.size()) +
           ", friendRequests=" + std::to_string(friendRequests.size()) + ")";
}

nlohmann::json GetFriendResponse::toJson() const {
    return nlohmann::json{
        {"friends", serializeArray(friends)},
        {"friend_requests", serializeArray(friendRequests)}
    };
}

GetFriendResponse GetFriendResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "GetFriendResponse");
    return GetFriendResponse(
        requireArray<FriendResponse>(j, "friends", "GetFriendResponse"),
        requireArray<FriendRequestResponse>(j, "friend_requests", "GetFriendResponse"));
}

// ============================================================================
// GetGameOverviewResponse
// ============================================================================

std::string GetGameOverviewResponse::toString() const {
    return "GetGameOverviewResponse(games=" + std::to_string(games.size()) + ")";
}

nlohmann::json GetGameOverviewResponse::toJson() const {
    return nlohmann::json{
        {"games", serializeArray(games)}
    };
}

GetGameOverviewResponse GetGameOverviewResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "GetGameOverviewResponse");
    return GetGameOverviewResponse(
        requireArray<GameOverviewResponse>(j, "games", "GetGameOverviewResponse"));
}

// ============================================================================
// GetInvite
// ============================================================================

std::string GetInvite::toString() const {
    return "GetInvite(createdAt=" + InstantSerializer::serialize(createdAt) +
           ", from=" + from.toString() + ", uuid=" + uuid.toString() +
           ", lobbyUUID=" + lobbyUUID.toString() + ")";
}

nlohmann::json GetInvite::toJson() const {
    return nlohmann::json{
        {"created_at", InstantSerializer::serialize(createdAt)},
        {"from", from.toJson()},
        {"uuid", UUIDSerializer::serialize(uuid)},
        {"lobby_uuid", UUIDSerializer::serialize(lobbyUUID)}
    };
}

GetInvite GetInvite::fromJson(const nlohmann::json& j) {
    requireObject(j, "GetInvite");
    return GetInvite(
        requireInstant(j, "created_at", "GetInvite"),
        requireStruct<AccountResponse>(j, "from", "GetInvite"),
        requireUUID(j, "uuid", "GetInvite"),
        requireUUID(j, "lobby_uuid", "GetInvite"));
}

// ============================================================================
// GetInvitesResponse
// ============================================================================

std::string GetInvitesResponse::toString() const {
    return "GetInvitesResponse(invites=" + std::to_string(invites.size()) + ")";
}

nlohmann::json GetInvitesResponse::toJson() const {
    return nlohmann::json{
        {"invites", serializeArray(invites)}
    };
}

GetInvitesResponse GetInvitesResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "GetInvitesResponse");
    return GetInvitesResponse(requireArray<GetInvite>(j, "invites", "GetInvitesResponse"));
}

// ============================================================================
// LobbyResponse
// ============================================================================

std::string LobbyResponse::toString() const {
    return "LobbyResponse(uuid=" + uuid.toString() + ", name=" + name +
           ", maxPlayers=" + std::to_string(maxPlayers) +
           ", currentPlayers=" + std::to_string(currentPlayers) +
           ", chatRoomUUID=" + chatRoomUUID.toString() +
           ", createdAt=" + InstantSerializer::serialize(createdAt) +
           ", hasPassword=" + (hasPassword ? "true" : "false") +
           ", owner=" + owner.toString() + ")";
}

nlohmann::json LobbyResponse::toJson() const {
    return nlohmann::json{
        {"uuid", UUIDSerializer::serialize(uuid)},
        {"name", name},
        {"max_players", maxPlayers},
        {"current_players", currentPlayers},
        {"chat_room_uuid", UUIDSerializer::serialize(chatRoomUUID)},
        {"created_at", InstantSerializer::serialize(createdAt)},
        {"password", hasPassword},
        {"owner", owner.toJson()}
    };
}

LobbyResponse LobbyResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "LobbyResponse");
    return LobbyResponse(
        requireUUID(j, "uuid", "LobbyResponse"),
        requireString(j, "name", "LobbyResponse"),
        requireInt(j, "max_players", "LobbyResponse"),
        requireInt(j, "current_players", "LobbyResponse"),
        requireUUID(j, "chat_room_uuid", "LobbyResponse"),
        requireInstant(j, "created_at", "LobbyResponse"),
        requireBool(j, "password", "LobbyResponse"),
        requireStruct<AccountResponse>(j, "owner", "LobbyResponse"));
}

// ============================================================================
// GetLobbiesResponse
// ============================================================================

std::string GetLobbiesResponse::toString() const {
    return "GetLobbiesResponse(lobbies=" + std::to_string(lobbies.size()) + ")";
}

nlohmann::json GetLobbiesResponse::toJson() const {
    return nlohmann::json{
        {"lobbies", serializeArray(lobbies)}
    };
}

GetLobbiesResponse GetLobbiesResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "GetLobbiesResponse");
    return GetLobbiesResponse(requireArray<LobbyResponse>(j, "lobbies", "GetLobbiesResponse"));
}

// ============================================================================
// GetLobbyResponse
// ============================================================================

std::string GetLobbyResponse::toString() const {
    return "GetLobbyResponse(uuid=" + uuid.toString() + ", name=" + name +
           ", maxPlayers=" + std::to_string(maxPlayers) +
           ", currentPlayers=" + std::to_string(currentPlayers.size()) +
           ", chatRoomUUID=" + chatRoomUUID.toString() +
           ", createdAt=" + InstantSerializer::serialize(createdAt) +
           ", hasPassword=" + (hasPassword ? "true" : "false") +
           ", owner=" + owner.toString() + ")";
}

nlohmann::json GetLobbyResponse::toJson() const {
    return nlohmann::json{
        {"uuid", UUIDSerializer::serialize(uuid)},
        {"name", name},
        {"max_players", maxPlayers},
        {"current_players", serializeArray(currentPlayers)},
        {"chat_room_uuid", UUIDSerializer::serialize(chatRoomUUID)},
        {"created_at", InstantSerializer::serialize(createdAt)},
        {"password", hasPassword},
        {"owner", owner.toJson()}
    };
}

GetLobbyResponse GetLobbyResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "GetLobbyResponse");
    return GetLobbyResponse(
        requireUUID(j, "uuid", "GetLobbyResponse"),
        requireString(j, "name", "GetLobbyResponse"),
        requireInt(j, "max_players", "GetLobbyResponse"),
        requireArray<AccountResponse>(j, "current_players", "GetLobbyResponse"),
        requireUUID(j, "chat_room_uuid", "GetLobbyResponse"),
        requireInstant(j, "created_at", "GetLobbyResponse"),
        requireBool(j, "password", "GetLobbyResponse"),
        requireStruct<AccountResponse>(j, "owner", "GetLobbyResponse"));
}

// ============================================================================
// StartGameResponse
// ============================================================================

std::string StartGameResponse::toString() const {
    return "StartGameResponse(gameChatUUID=" + gameChatUUID.toString() +
           ", gameUUID=" + gameUUID.toString() + ")";
}

nlohmann::json StartGameResponse::toJson() const {
    return nlohmann::json{
        {"game_chat_uuid", UUIDSerializer::serialize(gameChatUUID)},
        {"game_uuid", UUIDSerializer::serialize(gameUUID)}
    };
}

StartGameResponse StartGameResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "StartGameResponse");
    return StartGameResponse(
        requireUUID(j, "game_chat_uuid", "StartGameResponse"),
        requireUUID(j, "game_uuid", "StartGameResponse"));
}

// ============================================================================
// VersionResponse
// ============================================================================

std::string VersionResponse::toString() const {
    return "VersionResponse(version=" + std::to_string(version) + ")";
}

nlohmann::json VersionResponse::toJson() const {
    return nlohmann::json{
        {"version", version}
    };
}

VersionResponse VersionResponse::fromJson(const nlohmann::json& j) {
    requireObject(j, "VersionResponse");
    return VersionResponse(requireInt(j, "version", "VersionResponse"));
}

// ============================================================================
// nlohmann::json ADL hooks
// ============================================================================

void to_json(nlohmann::json& j, const AccountResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, AccountResponse& value) { value = AccountResponse::fromJson(j); }

void to_json(nlohmann::json& j, const ApiErrorResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, ApiErrorResponse& value) { value = ApiErrorResponse::fromJson(j); }

void to_json(nlohmann::json& j, const ChatMember& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, ChatMember& value) { value = ChatMember::fromJson(j); }

void to_json(nlohmann::json& j, const ChatMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, ChatMessage& value) { value = ChatMessage::fromJson(j); }

void to_json(nlohmann::json& j, const ChatSmall& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, ChatSmall& value) { value = ChatSmall::fromJson(j); }

void to_json(nlohmann::json& j, const CreateLobbyResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, CreateLobbyResponse& value) {
    value = CreateLobbyResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const OnlineAccountResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, OnlineAccountResponse& value) {
    value = OnlineAccountResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const FriendResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, FriendResponse& value) { value = FriendResponse::fromJson(j); }

void to_json(nlohmann::json& j, const FriendRequestResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, FriendRequestResponse& value) {
    value = FriendRequestResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const GameOverviewResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GameOverviewResponse& value) {
    value = GameOverviewResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const GameStateResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GameStateResponse& value) {
    value = GameStateResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const GameUploadResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GameUploadResponse& value) {
    value = GameUploadResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const GetAllChatsResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GetAllChatsResponse& value) {
    value = GetAllChatsResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const GetChatResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GetChatResponse& value) { value = GetChatResponse::fromJson(j); }

void to_json(nlohmann::json& j, const GetFriendResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GetFriendResponse& value) {
    value = GetFriendResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const GetGameOverviewResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GetGameOverviewResponse& value) {
    value = GetGameOverviewResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const GetInvite& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GetInvite& value) { value = GetInvite::fromJson(j); }

void to_json(nlohmann::json& j, const GetInvitesResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GetInvitesResponse& value) {
    value = GetInvitesResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const LobbyResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, LobbyResponse& value) { value = LobbyResponse::fromJson(j); }

void to_json(nlohmann::json& j, const GetLobbiesResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GetLobbiesResponse& value) {
    value = GetLobbiesResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const GetLobbyResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GetLobbyResponse& value) {
    value = GetLobbyResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const StartGameResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, StartGameResponse& value) {
    value = StartGameResponse::fromJson(j);
}

void to_json(nlohmann::json& j, const VersionResponse& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, VersionResponse& value) {
    value = VersionResponse::fromJson(j);
}

} // namespace unciv::logic::multiplayer::apiv2
