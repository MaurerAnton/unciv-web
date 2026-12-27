#include "unciv/logic/multiplayer/apiv2/WebSocketStructs.hpp"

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

std::int64_t requireInt64(const nlohmann::json& j, const char* key, const char* typeName) {
    if (!j.contains(key) || !j.at(key).is_number_integer()) {
        throw std::invalid_argument(std::string("Missing or invalid int64 field '") + key +
                                    "' in " + typeName);
    }
    return j.at(key).get<std::int64_t>();
}

utils::UUID requireUUID(const nlohmann::json& j, const char* key, const char* typeName) {
    return UUIDSerializer::deserialize(requireString(j, key, typeName));
}

template <typename T>
T requireStruct(const nlohmann::json& j, const char* key, const char* typeName) {
    if (!j.contains(key) || !j.at(key).is_object()) {
        throw std::invalid_argument(std::string("Missing or invalid object field '") + key +
                                    "' in " + typeName);
    }
    return T::fromJson(j.at(key));
}

WebSocketMessageType requireMessageType(const nlohmann::json& j, const char* typeName) {
    return WebSocketMessageTypeSerializer::deserialize(requireString(j, "type", typeName));
}

} // namespace

// ============================================================================
// FriendshipEvent
// ============================================================================

const std::string& friendshipEventType(FriendshipEvent event) {
    static const std::string kAccepted = "accepted";
    static const std::string kRejected = "rejected";
    static const std::string kDeleted = "deleted";

    switch (event) {
        case FriendshipEvent::Accepted: return kAccepted;
        case FriendshipEvent::Rejected: return kRejected;
        case FriendshipEvent::Deleted: return kDeleted;
    }
    return kAccepted;
}

const std::array<FriendshipEvent, 3>& allFriendshipEvents() noexcept {
    static constexpr std::array<FriendshipEvent, 3> kValues = {
        FriendshipEvent::Accepted,
        FriendshipEvent::Rejected,
        FriendshipEvent::Deleted
    };
    return kValues;
}

FriendshipEvent friendshipEventByValue(std::string_view type) {
    for (FriendshipEvent ev : allFriendshipEvents()) {
        if (friendshipEventType(ev) == type) {
            return ev;
        }
    }
    throw std::invalid_argument("Unknown FriendshipEvent value: " + std::string(type));
}

void to_json(nlohmann::json& j, FriendshipEvent value) {
    j = FriendshipEventSerializer::serialize(value);
}

void from_json(const nlohmann::json& j, FriendshipEvent& value) {
    if (!j.is_string()) {
        throw std::invalid_argument("FriendshipEvent JSON value must be a string");
    }
    value = FriendshipEventSerializer::deserialize(j.get<std::string>());
}

// ============================================================================
// WebSocketMessageType
// ============================================================================

const std::string& webSocketMessageTypeValue(WebSocketMessageType messageType) {
    static const std::string kInvalidMessage = "invalidMessage";
    static const std::string kGameStarted = "gameStarted";
    static const std::string kUpdateGameData = "updateGameData";
    static const std::string kClientDisconnected = "clientDisconnected";
    static const std::string kClientReconnected = "clientReconnected";
    static const std::string kIncomingChatMessage = "incomingChatMessage";
    static const std::string kIncomingInvite = "incomingInvite";
    static const std::string kIncomingFriendRequest = "incomingFriendRequest";
    static const std::string kFriendshipChanged = "friendshipChanged";
    static const std::string kLobbyJoin = "lobbyJoin";
    static const std::string kLobbyClosed = "lobbyClosed";
    static const std::string kLobbyLeave = "lobbyLeave";
    static const std::string kLobbyKick = "lobbyKick";
    static const std::string kAccountUpdated = "accountUpdated";

    switch (messageType) {
        case WebSocketMessageType::InvalidMessage: return kInvalidMessage;
        case WebSocketMessageType::GameStarted: return kGameStarted;
        case WebSocketMessageType::UpdateGameData: return kUpdateGameData;
        case WebSocketMessageType::ClientDisconnected: return kClientDisconnected;
        case WebSocketMessageType::ClientReconnected: return kClientReconnected;
        case WebSocketMessageType::IncomingChatMessage: return kIncomingChatMessage;
        case WebSocketMessageType::IncomingInvite: return kIncomingInvite;
        case WebSocketMessageType::IncomingFriendRequest: return kIncomingFriendRequest;
        case WebSocketMessageType::FriendshipChanged: return kFriendshipChanged;
        case WebSocketMessageType::LobbyJoin: return kLobbyJoin;
        case WebSocketMessageType::LobbyClosed: return kLobbyClosed;
        case WebSocketMessageType::LobbyLeave: return kLobbyLeave;
        case WebSocketMessageType::LobbyKick: return kLobbyKick;
        case WebSocketMessageType::AccountUpdated: return kAccountUpdated;
    }
    return kInvalidMessage;
}

const std::array<WebSocketMessageType, 14>& allWebSocketMessageTypes() noexcept {
    static constexpr std::array<WebSocketMessageType, 14> kValues = {
        WebSocketMessageType::InvalidMessage,
        WebSocketMessageType::GameStarted,
        WebSocketMessageType::UpdateGameData,
        WebSocketMessageType::ClientDisconnected,
        WebSocketMessageType::ClientReconnected,
        WebSocketMessageType::IncomingChatMessage,
        WebSocketMessageType::IncomingInvite,
        WebSocketMessageType::IncomingFriendRequest,
        WebSocketMessageType::FriendshipChanged,
        WebSocketMessageType::LobbyJoin,
        WebSocketMessageType::LobbyClosed,
        WebSocketMessageType::LobbyLeave,
        WebSocketMessageType::LobbyKick,
        WebSocketMessageType::AccountUpdated
    };
    return kValues;
}

WebSocketMessageType webSocketMessageTypeByValue(std::string_view type) {
    for (WebSocketMessageType value : allWebSocketMessageTypes()) {
        if (webSocketMessageTypeValue(value) == type) {
            return value;
        }
    }
    throw std::invalid_argument("Unknown WebSocketMessageType value: " + std::string(type));
}

void to_json(nlohmann::json& j, WebSocketMessageType value) {
    j = WebSocketMessageTypeSerializer::serialize(value);
}

void from_json(const nlohmann::json& j, WebSocketMessageType& value) {
    if (!j.is_string()) {
        throw std::invalid_argument("WebSocketMessageType JSON value must be a string");
    }
    value = WebSocketMessageTypeSerializer::deserialize(j.get<std::string>());
}

// ============================================================================
// Event payload serialization
// ============================================================================

std::string GameStarted::toString() const {
    return "GameStarted(gameUUID=" + gameUUID.toString() +
           ", gameChatUUID=" + gameChatUUID.toString() +
           ", lobbyUUID=" + lobbyUUID.toString() +
           ", lobbyChatUUID=" + lobbyChatUUID.toString() + ")";
}

nlohmann::json GameStarted::toJson() const {
    return nlohmann::json{
        {"game_uuid", UUIDSerializer::serialize(gameUUID)},
        {"game_chat_uuid", UUIDSerializer::serialize(gameChatUUID)},
        {"lobby_uuid", UUIDSerializer::serialize(lobbyUUID)},
        {"lobby_chat_uuid", UUIDSerializer::serialize(lobbyChatUUID)}
    };
}

GameStarted GameStarted::fromJson(const nlohmann::json& j) {
    requireObject(j, "GameStarted");
    return GameStarted(
        requireUUID(j, "game_uuid", "GameStarted"),
        requireUUID(j, "game_chat_uuid", "GameStarted"),
        requireUUID(j, "lobby_uuid", "GameStarted"),
        requireUUID(j, "lobby_chat_uuid", "GameStarted"));
}

std::string UpdateGameData::toString() const {
    return "UpdateGameData(gameUUID=" + gameUUID.toString() +
           ", gameData=<" + std::to_string(gameData.size()) + " bytes>" +
           ", gameDataID=" + std::to_string(gameDataID) + ")";
}

nlohmann::json UpdateGameData::toJson() const {
    return nlohmann::json{
        {"game_uuid", UUIDSerializer::serialize(gameUUID)},
        {"game_data", gameData},
        {"game_data_id", gameDataID}
    };
}

UpdateGameData UpdateGameData::fromJson(const nlohmann::json& j) {
    requireObject(j, "UpdateGameData");
    return UpdateGameData(
        requireUUID(j, "game_uuid", "UpdateGameData"),
        requireString(j, "game_data", "UpdateGameData"),
        requireInt64(j, "game_data_id", "UpdateGameData"));
}

std::string ClientDisconnected::toString() const {
    return "ClientDisconnected(gameUUID=" + gameUUID.toString() + ", uuid=" + uuid.toString() + ")";
}

nlohmann::json ClientDisconnected::toJson() const {
    return nlohmann::json{
        {"game_uuid", UUIDSerializer::serialize(gameUUID)},
        {"uuid", UUIDSerializer::serialize(uuid)}
    };
}

ClientDisconnected ClientDisconnected::fromJson(const nlohmann::json& j) {
    requireObject(j, "ClientDisconnected");
    return ClientDisconnected(
        requireUUID(j, "game_uuid", "ClientDisconnected"),
        requireUUID(j, "uuid", "ClientDisconnected"));
}

std::string ClientReconnected::toString() const {
    return "ClientReconnected(gameUUID=" + gameUUID.toString() + ", uuid=" + uuid.toString() + ")";
}

nlohmann::json ClientReconnected::toJson() const {
    return nlohmann::json{
        {"game_uuid", UUIDSerializer::serialize(gameUUID)},
        {"uuid", UUIDSerializer::serialize(uuid)}
    };
}

ClientReconnected ClientReconnected::fromJson(const nlohmann::json& j) {
    requireObject(j, "ClientReconnected");
    return ClientReconnected(
        requireUUID(j, "game_uuid", "ClientReconnected"),
        requireUUID(j, "uuid", "ClientReconnected"));
}

std::string IncomingChatMessage::toString() const {
    return "IncomingChatMessage(chatUUID=" + chatUUID.toString() +
           ", message=" + message.toString() + ")";
}

nlohmann::json IncomingChatMessage::toJson() const {
    return nlohmann::json{
        {"chat_uuid", UUIDSerializer::serialize(chatUUID)},
        {"message", message.toJson()}
    };
}

IncomingChatMessage IncomingChatMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "IncomingChatMessage");
    return IncomingChatMessage(
        requireUUID(j, "chat_uuid", "IncomingChatMessage"),
        requireStruct<ChatMessage>(j, "message", "IncomingChatMessage"));
}

std::string IncomingInvite::toString() const {
    return "IncomingInvite(inviteUUID=" + inviteUUID.toString() +
           ", from=" + from.toString() + ", lobbyUUID=" + lobbyUUID.toString() + ")";
}

nlohmann::json IncomingInvite::toJson() const {
    return nlohmann::json{
        {"invite_uuid", UUIDSerializer::serialize(inviteUUID)},
        {"from", from.toJson()},
        {"lobby_uuid", UUIDSerializer::serialize(lobbyUUID)}
    };
}

IncomingInvite IncomingInvite::fromJson(const nlohmann::json& j) {
    requireObject(j, "IncomingInvite");
    return IncomingInvite(
        requireUUID(j, "invite_uuid", "IncomingInvite"),
        requireStruct<AccountResponse>(j, "from", "IncomingInvite"),
        requireUUID(j, "lobby_uuid", "IncomingInvite"));
}

std::string IncomingFriendRequest::toString() const {
    return "IncomingFriendRequest(from=" + from.toString() + ")";
}

nlohmann::json IncomingFriendRequest::toJson() const {
    return nlohmann::json{
        {"from", from.toJson()}
    };
}

IncomingFriendRequest IncomingFriendRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "IncomingFriendRequest");
    return IncomingFriendRequest(
        requireStruct<AccountResponse>(j, "from", "IncomingFriendRequest"));
}

std::string FriendshipChanged::toString() const {
    return "FriendshipChanged(friend=" + friendAccount.toString() +
           ", event=" + friendshipEventType(event) + ")";
}

nlohmann::json FriendshipChanged::toJson() const {
    return nlohmann::json{
        {"friend", friendAccount.toJson()},
        {"event", FriendshipEventSerializer::serialize(event)}
    };
}

FriendshipChanged FriendshipChanged::fromJson(const nlohmann::json& j) {
    requireObject(j, "FriendshipChanged");
    return FriendshipChanged(
        requireStruct<AccountResponse>(j, "friend", "FriendshipChanged"),
        FriendshipEventSerializer::deserialize(requireString(j, "event", "FriendshipChanged")));
}

std::string LobbyJoin::toString() const {
    return "LobbyJoin(lobbyUUID=" + lobbyUUID.toString() + ", player=" + player.toString() + ")";
}

nlohmann::json LobbyJoin::toJson() const {
    return nlohmann::json{
        {"lobby_uuid", UUIDSerializer::serialize(lobbyUUID)},
        {"player", player.toJson()}
    };
}

LobbyJoin LobbyJoin::fromJson(const nlohmann::json& j) {
    requireObject(j, "LobbyJoin");
    return LobbyJoin(
        requireUUID(j, "lobby_uuid", "LobbyJoin"),
        requireStruct<AccountResponse>(j, "player", "LobbyJoin"));
}

std::string LobbyClosed::toString() const {
    return "LobbyClosed(lobbyUUID=" + lobbyUUID.toString() + ")";
}

nlohmann::json LobbyClosed::toJson() const {
    return nlohmann::json{
        {"lobby_uuid", UUIDSerializer::serialize(lobbyUUID)}
    };
}

LobbyClosed LobbyClosed::fromJson(const nlohmann::json& j) {
    requireObject(j, "LobbyClosed");
    return LobbyClosed(requireUUID(j, "lobby_uuid", "LobbyClosed"));
}

std::string LobbyLeave::toString() const {
    return "LobbyLeave(lobbyUUID=" + lobbyUUID.toString() + ", player=" + player.toString() + ")";
}

nlohmann::json LobbyLeave::toJson() const {
    return nlohmann::json{
        {"lobby_uuid", UUIDSerializer::serialize(lobbyUUID)},
        {"player", player.toJson()}
    };
}

LobbyLeave LobbyLeave::fromJson(const nlohmann::json& j) {
    requireObject(j, "LobbyLeave");
    return LobbyLeave(
        requireUUID(j, "lobby_uuid", "LobbyLeave"),
        requireStruct<AccountResponse>(j, "player", "LobbyLeave"));
}

std::string LobbyKick::toString() const {
    return "LobbyKick(lobbyUUID=" + lobbyUUID.toString() + ", player=" + player.toString() + ")";
}

nlohmann::json LobbyKick::toJson() const {
    return nlohmann::json{
        {"lobby_uuid", UUIDSerializer::serialize(lobbyUUID)},
        {"player", player.toJson()}
    };
}

LobbyKick LobbyKick::fromJson(const nlohmann::json& j) {
    requireObject(j, "LobbyKick");
    return LobbyKick(
        requireUUID(j, "lobby_uuid", "LobbyKick"),
        requireStruct<AccountResponse>(j, "player", "LobbyKick"));
}

std::string AccountUpdated::toString() const {
    return "AccountUpdated(account=" + account.toString() + ")";
}

nlohmann::json AccountUpdated::toJson() const {
    return nlohmann::json{
        {"account", account.toJson()}
    };
}

AccountUpdated AccountUpdated::fromJson(const nlohmann::json& j) {
    requireObject(j, "AccountUpdated");
    return AccountUpdated(requireStruct<AccountResponse>(j, "account", "AccountUpdated"));
}

// ============================================================================
// WebSocket Message envelopes
// ============================================================================

nlohmann::json InvalidMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)}
    };
}

std::string InvalidMessage::toString() const {
    return "InvalidMessage(type=" + webSocketMessageTypeValue(type) + ")";
}

InvalidMessage InvalidMessage::fromJson(const nlohmann::json& j) {
    if (!j.is_object() || !j.contains("type") || !j.at("type").is_string()) {
        return InvalidMessage(WebSocketMessageType::InvalidMessage);
    }
    return InvalidMessage(
        WebSocketMessageTypeSerializer::deserialize(j.at("type").get<std::string>()));
}

nlohmann::json GameStartedMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string GameStartedMessage::toString() const {
    return "GameStartedMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

GameStartedMessage GameStartedMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "GameStartedMessage");
    return GameStartedMessage(
        requireMessageType(j, "GameStartedMessage"),
        requireStruct<GameStarted>(j, "content", "GameStartedMessage"));
}

nlohmann::json UpdateGameDataMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string UpdateGameDataMessage::toString() const {
    return "UpdateGameDataMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

UpdateGameDataMessage UpdateGameDataMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "UpdateGameDataMessage");
    return UpdateGameDataMessage(
        requireMessageType(j, "UpdateGameDataMessage"),
        requireStruct<UpdateGameData>(j, "content", "UpdateGameDataMessage"));
}

nlohmann::json ClientDisconnectedMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string ClientDisconnectedMessage::toString() const {
    return "ClientDisconnectedMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

ClientDisconnectedMessage ClientDisconnectedMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "ClientDisconnectedMessage");
    return ClientDisconnectedMessage(
        requireMessageType(j, "ClientDisconnectedMessage"),
        requireStruct<ClientDisconnected>(j, "content", "ClientDisconnectedMessage"));
}

nlohmann::json ClientReconnectedMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string ClientReconnectedMessage::toString() const {
    return "ClientReconnectedMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

ClientReconnectedMessage ClientReconnectedMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "ClientReconnectedMessage");
    return ClientReconnectedMessage(
        requireMessageType(j, "ClientReconnectedMessage"),
        requireStruct<ClientReconnected>(j, "content", "ClientReconnectedMessage"));
}

nlohmann::json IncomingChatMessageMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string IncomingChatMessageMessage::toString() const {
    return "IncomingChatMessageMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

IncomingChatMessageMessage IncomingChatMessageMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "IncomingChatMessageMessage");
    return IncomingChatMessageMessage(
        requireMessageType(j, "IncomingChatMessageMessage"),
        requireStruct<IncomingChatMessage>(j, "content", "IncomingChatMessageMessage"));
}

nlohmann::json IncomingInviteMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string IncomingInviteMessage::toString() const {
    return "IncomingInviteMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

IncomingInviteMessage IncomingInviteMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "IncomingInviteMessage");
    return IncomingInviteMessage(
        requireMessageType(j, "IncomingInviteMessage"),
        requireStruct<IncomingInvite>(j, "content", "IncomingInviteMessage"));
}

nlohmann::json IncomingFriendRequestMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string IncomingFriendRequestMessage::toString() const {
    return "IncomingFriendRequestMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

IncomingFriendRequestMessage IncomingFriendRequestMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "IncomingFriendRequestMessage");
    return IncomingFriendRequestMessage(
        requireMessageType(j, "IncomingFriendRequestMessage"),
        requireStruct<IncomingFriendRequest>(j, "content", "IncomingFriendRequestMessage"));
}

nlohmann::json FriendshipChangedMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string FriendshipChangedMessage::toString() const {
    return "FriendshipChangedMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

FriendshipChangedMessage FriendshipChangedMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "FriendshipChangedMessage");
    return FriendshipChangedMessage(
        requireMessageType(j, "FriendshipChangedMessage"),
        requireStruct<FriendshipChanged>(j, "content", "FriendshipChangedMessage"));
}

nlohmann::json LobbyJoinMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string LobbyJoinMessage::toString() const {
    return "LobbyJoinMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

LobbyJoinMessage LobbyJoinMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "LobbyJoinMessage");
    return LobbyJoinMessage(
        requireMessageType(j, "LobbyJoinMessage"),
        requireStruct<LobbyJoin>(j, "content", "LobbyJoinMessage"));
}

nlohmann::json LobbyClosedMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string LobbyClosedMessage::toString() const {
    return "LobbyClosedMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

LobbyClosedMessage LobbyClosedMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "LobbyClosedMessage");
    return LobbyClosedMessage(
        requireMessageType(j, "LobbyClosedMessage"),
        requireStruct<LobbyClosed>(j, "content", "LobbyClosedMessage"));
}

nlohmann::json LobbyLeaveMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string LobbyLeaveMessage::toString() const {
    return "LobbyLeaveMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

LobbyLeaveMessage LobbyLeaveMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "LobbyLeaveMessage");
    return LobbyLeaveMessage(
        requireMessageType(j, "LobbyLeaveMessage"),
        requireStruct<LobbyLeave>(j, "content", "LobbyLeaveMessage"));
}

nlohmann::json LobbyKickMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string LobbyKickMessage::toString() const {
    return "LobbyKickMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

LobbyKickMessage LobbyKickMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "LobbyKickMessage");
    return LobbyKickMessage(
        requireMessageType(j, "LobbyKickMessage"),
        requireStruct<LobbyKick>(j, "content", "LobbyKickMessage"));
}

nlohmann::json AccountUpdatedMessage::toJson() const {
    return nlohmann::json{
        {"type", WebSocketMessageTypeSerializer::serialize(type)},
        {"content", content.toJson()}
    };
}

std::string AccountUpdatedMessage::toString() const {
    return "AccountUpdatedMessage(type=" + webSocketMessageTypeValue(type) +
           ", content=" + content.toString() + ")";
}

AccountUpdatedMessage AccountUpdatedMessage::fromJson(const nlohmann::json& j) {
    requireObject(j, "AccountUpdatedMessage");
    return AccountUpdatedMessage(
        requireMessageType(j, "AccountUpdatedMessage"),
        requireStruct<AccountUpdated>(j, "content", "AccountUpdatedMessage"));
}

// ============================================================================
// nlohmann::json ADL hooks
// ============================================================================

void to_json(nlohmann::json& j, const GameStarted& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GameStarted& value) { value = GameStarted::fromJson(j); }

void to_json(nlohmann::json& j, const UpdateGameData& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, UpdateGameData& value) {
    value = UpdateGameData::fromJson(j);
}

void to_json(nlohmann::json& j, const ClientDisconnected& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, ClientDisconnected& value) {
    value = ClientDisconnected::fromJson(j);
}

void to_json(nlohmann::json& j, const ClientReconnected& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, ClientReconnected& value) {
    value = ClientReconnected::fromJson(j);
}

void to_json(nlohmann::json& j, const IncomingChatMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, IncomingChatMessage& value) {
    value = IncomingChatMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const IncomingInvite& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, IncomingInvite& value) {
    value = IncomingInvite::fromJson(j);
}

void to_json(nlohmann::json& j, const IncomingFriendRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, IncomingFriendRequest& value) {
    value = IncomingFriendRequest::fromJson(j);
}

void to_json(nlohmann::json& j, const FriendshipChanged& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, FriendshipChanged& value) {
    value = FriendshipChanged::fromJson(j);
}

void to_json(nlohmann::json& j, const LobbyJoin& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, LobbyJoin& value) { value = LobbyJoin::fromJson(j); }

void to_json(nlohmann::json& j, const LobbyClosed& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, LobbyClosed& value) { value = LobbyClosed::fromJson(j); }

void to_json(nlohmann::json& j, const LobbyLeave& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, LobbyLeave& value) { value = LobbyLeave::fromJson(j); }

void to_json(nlohmann::json& j, const LobbyKick& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, LobbyKick& value) { value = LobbyKick::fromJson(j); }

void to_json(nlohmann::json& j, const AccountUpdated& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, AccountUpdated& value) {
    value = AccountUpdated::fromJson(j);
}

void to_json(nlohmann::json& j, const InvalidMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, InvalidMessage& value) {
    value = InvalidMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const GameStartedMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GameStartedMessage& value) {
    value = GameStartedMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const UpdateGameDataMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, UpdateGameDataMessage& value) {
    value = UpdateGameDataMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const ClientDisconnectedMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, ClientDisconnectedMessage& value) {
    value = ClientDisconnectedMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const ClientReconnectedMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, ClientReconnectedMessage& value) {
    value = ClientReconnectedMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const IncomingChatMessageMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, IncomingChatMessageMessage& value) {
    value = IncomingChatMessageMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const IncomingInviteMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, IncomingInviteMessage& value) {
    value = IncomingInviteMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const IncomingFriendRequestMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, IncomingFriendRequestMessage& value) {
    value = IncomingFriendRequestMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const FriendshipChangedMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, FriendshipChangedMessage& value) {
    value = FriendshipChangedMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const LobbyJoinMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, LobbyJoinMessage& value) {
    value = LobbyJoinMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const LobbyClosedMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, LobbyClosedMessage& value) {
    value = LobbyClosedMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const LobbyLeaveMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, LobbyLeaveMessage& value) {
    value = LobbyLeaveMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const LobbyKickMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, LobbyKickMessage& value) {
    value = LobbyKickMessage::fromJson(j);
}

void to_json(nlohmann::json& j, const AccountUpdatedMessage& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, AccountUpdatedMessage& value) {
    value = AccountUpdatedMessage::fromJson(j);
}

} // namespace unciv::logic::multiplayer::apiv2
