#pragma once

/**
 * WebSocket event payloads and message envelopes for APIv2.
 *
 * Mirrors `com.unciv.logic.multiplayer.apiv2.WebSocketStructs` 1:1.
 */

#include "unciv/logic/event/Event.hpp"
#include "unciv/logic/multiplayer/apiv2/ResponseStructs.hpp"
#include "unciv/utils/Randomness.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer::apiv2 {

/**
 * Enum of all events that can happen in a friendship.
 */
enum class FriendshipEvent {
    Accepted,
    Rejected,
    Deleted
};

const std::string& friendshipEventType(FriendshipEvent event);
FriendshipEvent friendshipEventByValue(std::string_view type);
const std::array<FriendshipEvent, 3>& allFriendshipEvents() noexcept;

void to_json(nlohmann::json& j, FriendshipEvent value);
void from_json(const nlohmann::json& j, FriendshipEvent& value);

/**
 * Type enum of all known WebSocket messages.
 */
enum class WebSocketMessageType {
    InvalidMessage,
    GameStarted,
    UpdateGameData,
    ClientDisconnected,
    ClientReconnected,
    IncomingChatMessage,
    IncomingInvite,
    IncomingFriendRequest,
    FriendshipChanged,
    LobbyJoin,
    LobbyClosed,
    LobbyLeave,
    LobbyKick,
    AccountUpdated
};

const std::string& webSocketMessageTypeValue(WebSocketMessageType messageType);
WebSocketMessageType webSocketMessageTypeByValue(std::string_view type);
const std::array<WebSocketMessageType, 14>& allWebSocketMessageTypes() noexcept;

void to_json(nlohmann::json& j, WebSocketMessageType value);
void from_json(const nlohmann::json& j, WebSocketMessageType& value);

// ============================================================================
// WebSocket Event payloads
// ============================================================================

/** The notification for the clients that a new game has started. */
struct GameStarted : public unciv::logic::event::Event {
    utils::UUID gameUUID;
    utils::UUID gameChatUUID;
    utils::UUID lobbyUUID;
    utils::UUID lobbyChatUUID;

    GameStarted() = default;
    GameStarted(utils::UUID gameUuidValue,
                utils::UUID gameChatUuidValue,
                utils::UUID lobbyUuidValue,
                utils::UUID lobbyChatUuidValue)
        : gameUUID(gameUuidValue),
          gameChatUUID(gameChatUuidValue),
          lobbyUUID(lobbyUuidValue),
          lobbyChatUUID(lobbyChatUuidValue) {}

    bool operator==(const GameStarted& other) const noexcept {
        return gameUUID == other.gameUUID && gameChatUUID == other.gameChatUUID &&
               lobbyUUID == other.lobbyUUID && lobbyChatUUID == other.lobbyChatUUID;
    }
    bool operator!=(const GameStarted& other) const noexcept { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static GameStarted fromJson(const nlohmann::json& j);
};

/**
 * An update of the game data.
 *
 * This variant is sent from the server to all accounts that are in the game.
 */
struct UpdateGameData : public unciv::logic::event::Event {
    utils::UUID gameUUID;
    std::string gameData; // base64-encoded, gzipped game state
    std::int64_t gameDataID = 0;

    UpdateGameData() = default;
    UpdateGameData(utils::UUID gameUuidValue, std::string gameDataValue, std::int64_t gameDataIdValue)
        : gameUUID(gameUuidValue), gameData(std::move(gameDataValue)), gameDataID(gameDataIdValue) {}

    bool operator==(const UpdateGameData& other) const noexcept {
        return gameUUID == other.gameUUID && gameData == other.gameData &&
               gameDataID == other.gameDataID;
    }
    bool operator!=(const UpdateGameData& other) const noexcept { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static UpdateGameData fromJson(const nlohmann::json& j);
};

/** Notification for clients if a client in their game disconnected. */
struct ClientDisconnected : public unciv::logic::event::Event {
    utils::UUID gameUUID;
    utils::UUID uuid; // client identifier

    ClientDisconnected() = default;
    ClientDisconnected(utils::UUID gameUuidValue, utils::UUID clientUuidValue)
        : gameUUID(gameUuidValue), uuid(clientUuidValue) {}

    bool operator==(const ClientDisconnected& other) const noexcept {
        return gameUUID == other.gameUUID && uuid == other.uuid;
    }
    bool operator!=(const ClientDisconnected& other) const noexcept { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static ClientDisconnected fromJson(const nlohmann::json& j);
};

/** Notification for clients if a client in their game reconnected. */
struct ClientReconnected : public unciv::logic::event::Event {
    utils::UUID gameUUID;
    utils::UUID uuid; // client identifier

    ClientReconnected() = default;
    ClientReconnected(utils::UUID gameUuidValue, utils::UUID clientUuidValue)
        : gameUUID(gameUuidValue), uuid(clientUuidValue) {}

    bool operator==(const ClientReconnected& other) const noexcept {
        return gameUUID == other.gameUUID && uuid == other.uuid;
    }
    bool operator!=(const ClientReconnected& other) const noexcept { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static ClientReconnected fromJson(const nlohmann::json& j);
};

/** A new chat message is sent to the client. */
struct IncomingChatMessage : public unciv::logic::event::Event {
    utils::UUID chatUUID;
    ChatMessage message;

    IncomingChatMessage() = default;
    IncomingChatMessage(utils::UUID chatUuidValue, ChatMessage messageValue)
        : chatUUID(chatUuidValue), message(std::move(messageValue)) {}

    bool operator==(const IncomingChatMessage& other) const {
        return chatUUID == other.chatUUID && message == other.message;
    }
    bool operator!=(const IncomingChatMessage& other) const { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static IncomingChatMessage fromJson(const nlohmann::json& j);
};

/** An invite to a lobby is sent to the client. */
struct IncomingInvite : public unciv::logic::event::Event {
    utils::UUID inviteUUID;
    AccountResponse from;
    utils::UUID lobbyUUID;

    IncomingInvite() = default;
    IncomingInvite(utils::UUID inviteUuidValue, AccountResponse fromValue, utils::UUID lobbyUuidValue)
        : inviteUUID(inviteUuidValue), from(std::move(fromValue)), lobbyUUID(lobbyUuidValue) {}

    bool operator==(const IncomingInvite& other) const {
        return inviteUUID == other.inviteUUID && from == other.from && lobbyUUID == other.lobbyUUID;
    }
    bool operator!=(const IncomingInvite& other) const { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static IncomingInvite fromJson(const nlohmann::json& j);
};

/** A friend request is sent to a client. */
struct IncomingFriendRequest : public unciv::logic::event::Event {
    AccountResponse from;

    IncomingFriendRequest() = default;
    explicit IncomingFriendRequest(AccountResponse fromValue) : from(std::move(fromValue)) {}

    bool operator==(const IncomingFriendRequest& other) const { return from == other.from; }
    bool operator!=(const IncomingFriendRequest& other) const { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static IncomingFriendRequest fromJson(const nlohmann::json& j);
};

/**
 * A friendship was modified.
 *
 * Note: the Kotlin property `friend` is named `friendAccount` in C++ because `friend`
 * is a reserved C++ keyword; JSON serialization uses the key `"friend"`.
 */
struct FriendshipChanged : public unciv::logic::event::Event {
    AccountResponse friendAccount;
    FriendshipEvent event = FriendshipEvent::Accepted;

    FriendshipChanged() = default;
    FriendshipChanged(AccountResponse friendAccountValue, FriendshipEvent eventValue)
        : friendAccount(std::move(friendAccountValue)), event(eventValue) {}

    bool operator==(const FriendshipChanged& other) const {
        return friendAccount == other.friendAccount && event == other.event;
    }
    bool operator!=(const FriendshipChanged& other) const { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static FriendshipChanged fromJson(const nlohmann::json& j);
};

/** A new player joined the lobby. */
struct LobbyJoin : public unciv::logic::event::Event {
    utils::UUID lobbyUUID;
    AccountResponse player;

    LobbyJoin() = default;
    LobbyJoin(utils::UUID lobbyUuidValue, AccountResponse playerValue)
        : lobbyUUID(lobbyUuidValue), player(std::move(playerValue)) {}

    bool operator==(const LobbyJoin& other) const {
        return lobbyUUID == other.lobbyUUID && player == other.player;
    }
    bool operator!=(const LobbyJoin& other) const { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static LobbyJoin fromJson(const nlohmann::json& j);
};

/** A lobby closed in which the client was part of. */
struct LobbyClosed : public unciv::logic::event::Event {
    utils::UUID lobbyUUID;

    LobbyClosed() = default;
    explicit LobbyClosed(utils::UUID lobbyUuidValue) : lobbyUUID(lobbyUuidValue) {}

    bool operator==(const LobbyClosed& other) const noexcept { return lobbyUUID == other.lobbyUUID; }
    bool operator!=(const LobbyClosed& other) const noexcept { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static LobbyClosed fromJson(const nlohmann::json& j);
};

/** A player has left the lobby. */
struct LobbyLeave : public unciv::logic::event::Event {
    utils::UUID lobbyUUID;
    AccountResponse player;

    LobbyLeave() = default;
    LobbyLeave(utils::UUID lobbyUuidValue, AccountResponse playerValue)
        : lobbyUUID(lobbyUuidValue), player(std::move(playerValue)) {}

    bool operator==(const LobbyLeave& other) const {
        return lobbyUUID == other.lobbyUUID && player == other.player;
    }
    bool operator!=(const LobbyLeave& other) const { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static LobbyLeave fromJson(const nlohmann::json& j);
};

/** A player was kicked out of the lobby. */
struct LobbyKick : public unciv::logic::event::Event {
    utils::UUID lobbyUUID;
    AccountResponse player;

    LobbyKick() = default;
    LobbyKick(utils::UUID lobbyUuidValue, AccountResponse playerValue)
        : lobbyUUID(lobbyUuidValue), player(std::move(playerValue)) {}

    bool operator==(const LobbyKick& other) const {
        return lobbyUUID == other.lobbyUUID && player == other.player;
    }
    bool operator!=(const LobbyKick& other) const { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static LobbyKick fromJson(const nlohmann::json& j);
};

/** The user account was updated. */
struct AccountUpdated : public unciv::logic::event::Event {
    AccountResponse account;

    AccountUpdated() = default;
    explicit AccountUpdated(AccountResponse accountValue) : account(std::move(accountValue)) {}

    bool operator==(const AccountUpdated& other) const { return account == other.account; }
    bool operator!=(const AccountUpdated& other) const { return !(*this == other); }

    std::string toString() const;
    nlohmann::json toJson() const;
    static AccountUpdated fromJson(const nlohmann::json& j);
};

// ============================================================================
// WebSocket Message envelopes
// ============================================================================

/** The base WebSocket message, encapsulating only the type of the message. */
class WebSocketMessage {
public:
    virtual ~WebSocketMessage() = default;
    virtual WebSocketMessageType getType() const noexcept = 0;
    virtual std::string typeName() const = 0;
    virtual nlohmann::json toJson() const = 0;
    virtual std::string toString() const = 0;
};

/** The base WebSocket message encapsulating both the type and its Event content. */
class WebSocketMessageWithContent : public WebSocketMessage {
public:
    ~WebSocketMessageWithContent() override = default;
    virtual const unciv::logic::event::Event& getContent() const noexcept = 0;
    virtual std::shared_ptr<unciv::logic::event::Event> cloneContent() const = 0;
};

/** Message when a previously sent or received WebSocket frame is invalid. */
struct InvalidMessage : public WebSocketMessage {
    WebSocketMessageType type = WebSocketMessageType::InvalidMessage;

    InvalidMessage() = default;
    explicit InvalidMessage(WebSocketMessageType typeValue) : type(typeValue) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "InvalidMessage"; }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static InvalidMessage fromJson(const nlohmann::json& j);

    bool operator==(const InvalidMessage& other) const noexcept { return type == other.type; }
    bool operator!=(const InvalidMessage& other) const noexcept { return !(*this == other); }
};

/** Message to indicate that a game started. */
struct GameStartedMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::GameStarted;
    GameStarted content;

    GameStartedMessage() = default;
    GameStartedMessage(WebSocketMessageType typeValue, GameStarted contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "GameStartedMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<GameStarted>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static GameStartedMessage fromJson(const nlohmann::json& j);

    bool operator==(const GameStartedMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const GameStartedMessage& other) const { return !(*this == other); }
};

/** Message to publish the new game state from the server to all clients. */
struct UpdateGameDataMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::UpdateGameData;
    UpdateGameData content;

    UpdateGameDataMessage() = default;
    UpdateGameDataMessage(WebSocketMessageType typeValue, UpdateGameData contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "UpdateGameDataMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<UpdateGameData>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static UpdateGameDataMessage fromJson(const nlohmann::json& j);

    bool operator==(const UpdateGameDataMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const UpdateGameDataMessage& other) const { return !(*this == other); }
};

/** Message to indicate that a client disconnected. */
struct ClientDisconnectedMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::ClientDisconnected;
    ClientDisconnected content;

    ClientDisconnectedMessage() = default;
    ClientDisconnectedMessage(WebSocketMessageType typeValue, ClientDisconnected contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "ClientDisconnectedMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<ClientDisconnected>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static ClientDisconnectedMessage fromJson(const nlohmann::json& j);

    bool operator==(const ClientDisconnectedMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const ClientDisconnectedMessage& other) const { return !(*this == other); }
};

/** Message to indicate that a client who previously disconnected reconnected. */
struct ClientReconnectedMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::ClientReconnected;
    ClientReconnected content;

    ClientReconnectedMessage() = default;
    ClientReconnectedMessage(WebSocketMessageType typeValue, ClientReconnected contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "ClientReconnectedMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<ClientReconnected>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static ClientReconnectedMessage fromJson(const nlohmann::json& j);

    bool operator==(const ClientReconnectedMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const ClientReconnectedMessage& other) const { return !(*this == other); }
};

/** Message to indicate that a user received a new text message via chat. */
struct IncomingChatMessageMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::IncomingChatMessage;
    IncomingChatMessage content;

    IncomingChatMessageMessage() = default;
    IncomingChatMessageMessage(WebSocketMessageType typeValue, IncomingChatMessage contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "IncomingChatMessageMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<IncomingChatMessage>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static IncomingChatMessageMessage fromJson(const nlohmann::json& j);

    bool operator==(const IncomingChatMessageMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const IncomingChatMessageMessage& other) const { return !(*this == other); }
};

/** Message to indicate that a client gets invited to a lobby. */
struct IncomingInviteMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::IncomingInvite;
    IncomingInvite content;

    IncomingInviteMessage() = default;
    IncomingInviteMessage(WebSocketMessageType typeValue, IncomingInvite contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "IncomingInviteMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<IncomingInvite>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static IncomingInviteMessage fromJson(const nlohmann::json& j);

    bool operator==(const IncomingInviteMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const IncomingInviteMessage& other) const { return !(*this == other); }
};

/** Message to indicate that a client received a friend request. */
struct IncomingFriendRequestMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::IncomingFriendRequest;
    IncomingFriendRequest content;

    IncomingFriendRequestMessage() = default;
    IncomingFriendRequestMessage(WebSocketMessageType typeValue, IncomingFriendRequest contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "IncomingFriendRequestMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<IncomingFriendRequest>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static IncomingFriendRequestMessage fromJson(const nlohmann::json& j);

    bool operator==(const IncomingFriendRequestMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const IncomingFriendRequestMessage& other) const { return !(*this == other); }
};

/** Message to indicate that a friendship has changed. */
struct FriendshipChangedMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::FriendshipChanged;
    FriendshipChanged content;

    FriendshipChangedMessage() = default;
    FriendshipChangedMessage(WebSocketMessageType typeValue, FriendshipChanged contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "FriendshipChangedMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<FriendshipChanged>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static FriendshipChangedMessage fromJson(const nlohmann::json& j);

    bool operator==(const FriendshipChangedMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const FriendshipChangedMessage& other) const { return !(*this == other); }
};

/** Message to indicate that a client joined the lobby. */
struct LobbyJoinMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::LobbyJoin;
    LobbyJoin content;

    LobbyJoinMessage() = default;
    LobbyJoinMessage(WebSocketMessageType typeValue, LobbyJoin contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "LobbyJoinMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<LobbyJoin>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static LobbyJoinMessage fromJson(const nlohmann::json& j);

    bool operator==(const LobbyJoinMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const LobbyJoinMessage& other) const { return !(*this == other); }
};

/** Message to indicate that the current lobby got closed. */
struct LobbyClosedMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::LobbyClosed;
    LobbyClosed content;

    LobbyClosedMessage() = default;
    LobbyClosedMessage(WebSocketMessageType typeValue, LobbyClosed contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "LobbyClosedMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<LobbyClosed>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static LobbyClosedMessage fromJson(const nlohmann::json& j);

    bool operator==(const LobbyClosedMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const LobbyClosedMessage& other) const { return !(*this == other); }
};

/** Message to indicate that a client left the lobby. */
struct LobbyLeaveMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::LobbyLeave;
    LobbyLeave content;

    LobbyLeaveMessage() = default;
    LobbyLeaveMessage(WebSocketMessageType typeValue, LobbyLeave contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "LobbyLeaveMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<LobbyLeave>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static LobbyLeaveMessage fromJson(const nlohmann::json& j);

    bool operator==(const LobbyLeaveMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const LobbyLeaveMessage& other) const { return !(*this == other); }
};

/** Message to indicate that a client got kicked out of the lobby. */
struct LobbyKickMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::LobbyKick;
    LobbyKick content;

    LobbyKickMessage() = default;
    LobbyKickMessage(WebSocketMessageType typeValue, LobbyKick contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "LobbyKickMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<LobbyKick>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static LobbyKickMessage fromJson(const nlohmann::json& j);

    bool operator==(const LobbyKickMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const LobbyKickMessage& other) const { return !(*this == other); }
};

/** Message to indicate that the current user account's data have been changed. */
struct AccountUpdatedMessage : public WebSocketMessageWithContent {
    WebSocketMessageType type = WebSocketMessageType::AccountUpdated;
    AccountUpdated content;

    AccountUpdatedMessage() = default;
    AccountUpdatedMessage(WebSocketMessageType typeValue, AccountUpdated contentValue)
        : type(typeValue), content(std::move(contentValue)) {}

    WebSocketMessageType getType() const noexcept override { return type; }
    std::string typeName() const override { return "AccountUpdatedMessage"; }
    const unciv::logic::event::Event& getContent() const noexcept override { return content; }
    std::shared_ptr<unciv::logic::event::Event> cloneContent() const override {
        return std::make_shared<AccountUpdated>(content);
    }
    nlohmann::json toJson() const override;
    std::string toString() const override;
    static AccountUpdatedMessage fromJson(const nlohmann::json& j);

    bool operator==(const AccountUpdatedMessage& other) const {
        return type == other.type && content == other.content;
    }
    bool operator!=(const AccountUpdatedMessage& other) const { return !(*this == other); }
};

void to_json(nlohmann::json& j, const GameStarted& value);
void from_json(const nlohmann::json& j, GameStarted& value);
void to_json(nlohmann::json& j, const UpdateGameData& value);
void from_json(const nlohmann::json& j, UpdateGameData& value);
void to_json(nlohmann::json& j, const ClientDisconnected& value);
void from_json(const nlohmann::json& j, ClientDisconnected& value);
void to_json(nlohmann::json& j, const ClientReconnected& value);
void from_json(const nlohmann::json& j, ClientReconnected& value);
void to_json(nlohmann::json& j, const IncomingChatMessage& value);
void from_json(const nlohmann::json& j, IncomingChatMessage& value);
void to_json(nlohmann::json& j, const IncomingInvite& value);
void from_json(const nlohmann::json& j, IncomingInvite& value);
void to_json(nlohmann::json& j, const IncomingFriendRequest& value);
void from_json(const nlohmann::json& j, IncomingFriendRequest& value);
void to_json(nlohmann::json& j, const FriendshipChanged& value);
void from_json(const nlohmann::json& j, FriendshipChanged& value);
void to_json(nlohmann::json& j, const LobbyJoin& value);
void from_json(const nlohmann::json& j, LobbyJoin& value);
void to_json(nlohmann::json& j, const LobbyClosed& value);
void from_json(const nlohmann::json& j, LobbyClosed& value);
void to_json(nlohmann::json& j, const LobbyLeave& value);
void from_json(const nlohmann::json& j, LobbyLeave& value);
void to_json(nlohmann::json& j, const LobbyKick& value);
void from_json(const nlohmann::json& j, LobbyKick& value);
void to_json(nlohmann::json& j, const AccountUpdated& value);
void from_json(const nlohmann::json& j, AccountUpdated& value);

void to_json(nlohmann::json& j, const InvalidMessage& value);
void from_json(const nlohmann::json& j, InvalidMessage& value);
void to_json(nlohmann::json& j, const GameStartedMessage& value);
void from_json(const nlohmann::json& j, GameStartedMessage& value);
void to_json(nlohmann::json& j, const UpdateGameDataMessage& value);
void from_json(const nlohmann::json& j, UpdateGameDataMessage& value);
void to_json(nlohmann::json& j, const ClientDisconnectedMessage& value);
void from_json(const nlohmann::json& j, ClientDisconnectedMessage& value);
void to_json(nlohmann::json& j, const ClientReconnectedMessage& value);
void from_json(const nlohmann::json& j, ClientReconnectedMessage& value);
void to_json(nlohmann::json& j, const IncomingChatMessageMessage& value);
void from_json(const nlohmann::json& j, IncomingChatMessageMessage& value);
void to_json(nlohmann::json& j, const IncomingInviteMessage& value);
void from_json(const nlohmann::json& j, IncomingInviteMessage& value);
void to_json(nlohmann::json& j, const IncomingFriendRequestMessage& value);
void from_json(const nlohmann::json& j, IncomingFriendRequestMessage& value);
void to_json(nlohmann::json& j, const FriendshipChangedMessage& value);
void from_json(const nlohmann::json& j, FriendshipChangedMessage& value);
void to_json(nlohmann::json& j, const LobbyJoinMessage& value);
void from_json(const nlohmann::json& j, LobbyJoinMessage& value);
void to_json(nlohmann::json& j, const LobbyClosedMessage& value);
void from_json(const nlohmann::json& j, LobbyClosedMessage& value);
void to_json(nlohmann::json& j, const LobbyLeaveMessage& value);
void from_json(const nlohmann::json& j, LobbyLeaveMessage& value);
void to_json(nlohmann::json& j, const LobbyKickMessage& value);
void from_json(const nlohmann::json& j, LobbyKickMessage& value);
void to_json(nlohmann::json& j, const AccountUpdatedMessage& value);
void from_json(const nlohmann::json& j, AccountUpdatedMessage& value);

} // namespace unciv::logic::multiplayer::apiv2
