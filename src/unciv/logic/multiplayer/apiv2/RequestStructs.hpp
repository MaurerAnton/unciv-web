#pragma once

/**
 * Collection of API request structs in a single file for simplicity.
 *
 * Mirrors `com.unciv.logic.multiplayer.apiv2.RequestStructs` 1:1.
 */

#include "unciv/utils/Randomness.hpp"

#include <optional>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer::apiv2 {

/**
 * The content to register a new account.
 */
struct AccountRegistrationRequest {
    std::string username;
    std::string displayName;
    std::string password;

    AccountRegistrationRequest() = default;
    AccountRegistrationRequest(std::string usernameValue,
                               std::string displayNameValue,
                               std::string passwordValue)
        : username(std::move(usernameValue)),
          displayName(std::move(displayNameValue)),
          password(std::move(passwordValue)) {}

    bool operator==(const AccountRegistrationRequest& other) const = default;
    bool operator!=(const AccountRegistrationRequest& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static AccountRegistrationRequest fromJson(const nlohmann::json& j);
};

/**
 * The request of a new friendship.
 */
struct CreateFriendRequest {
    utils::UUID uuid;

    CreateFriendRequest() = default;
    explicit CreateFriendRequest(utils::UUID uuidValue) : uuid(uuidValue) {}

    bool operator==(const CreateFriendRequest& other) const = default;
    bool operator!=(const CreateFriendRequest& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static CreateFriendRequest fromJson(const nlohmann::json& j);
};

/**
 * The request to invite a friend into a lobby.
 */
struct CreateInviteRequest {
    utils::UUID friendUUID;
    utils::UUID lobbyUUID;

    CreateInviteRequest() = default;
    CreateInviteRequest(utils::UUID friendUuidValue, utils::UUID lobbyUuidValue)
        : friendUUID(friendUuidValue), lobbyUUID(lobbyUuidValue) {}

    bool operator==(const CreateInviteRequest& other) const = default;
    bool operator!=(const CreateInviteRequest& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static CreateInviteRequest fromJson(const nlohmann::json& j);
};

/**
 * The parameters to create a lobby.
 *
 * The parameter [maxPlayers] must be greater or equals 2.
 */
struct CreateLobbyRequest {
    std::string name;
    std::optional<std::string> password = std::nullopt;
    int maxPlayers = 0;

    CreateLobbyRequest() = default;
    CreateLobbyRequest(std::string nameValue,
                       std::optional<std::string> passwordValue,
                       int maxPlayersValue)
        : name(std::move(nameValue)),
          password(std::move(passwordValue)),
          maxPlayers(maxPlayersValue) {}

    bool operator==(const CreateLobbyRequest& other) const = default;
    bool operator!=(const CreateLobbyRequest& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static CreateLobbyRequest fromJson(const nlohmann::json& j);
};

/**
 * The request a user sends to the server to upload a new game state (non-WebSocket API).
 *
 * The game's UUID has to be set via the path argument of the endpoint.
 */
struct GameUploadRequest {
    std::string gameData;

    GameUploadRequest() = default;
    explicit GameUploadRequest(std::string gameDataValue) : gameData(std::move(gameDataValue)) {}

    bool operator==(const GameUploadRequest& other) const = default;
    bool operator!=(const GameUploadRequest& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static GameUploadRequest fromJson(const nlohmann::json& j);
};

/**
 * The request to join a lobby.
 */
struct JoinLobbyRequest {
    std::optional<std::string> password = std::nullopt;

    JoinLobbyRequest() = default;
    explicit JoinLobbyRequest(std::optional<std::string> passwordValue)
        : password(std::move(passwordValue)) {}

    bool operator==(const JoinLobbyRequest& other) const = default;
    bool operator!=(const JoinLobbyRequest& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static JoinLobbyRequest fromJson(const nlohmann::json& j);
};

/**
 * The request data of a login request.
 */
struct LoginRequest {
    std::string username;
    std::string password;

    LoginRequest() = default;
    LoginRequest(std::string usernameValue, std::string passwordValue)
        : username(std::move(usernameValue)), password(std::move(passwordValue)) {}

    bool operator==(const LoginRequest& other) const = default;
    bool operator!=(const LoginRequest& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static LoginRequest fromJson(const nlohmann::json& j);
};

/**
 * The request to lookup an account by its username.
 */
struct LookupAccountUsernameRequest {
    std::string username;

    LookupAccountUsernameRequest() = default;
    explicit LookupAccountUsernameRequest(std::string usernameValue)
        : username(std::move(usernameValue)) {}

    bool operator==(const LookupAccountUsernameRequest& other) const = default;
    bool operator!=(const LookupAccountUsernameRequest& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static LookupAccountUsernameRequest fromJson(const nlohmann::json& j);
};

/**
 * The request for sending a message to a chatroom.
 */
struct SendMessageRequest {
    std::string message;

    SendMessageRequest() = default;
    explicit SendMessageRequest(std::string messageValue) : message(std::move(messageValue)) {}

    bool operator==(const SendMessageRequest& other) const = default;
    bool operator!=(const SendMessageRequest& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static SendMessageRequest fromJson(const nlohmann::json& j);
};

/**
 * The set password request data.
 *
 * The parameter [newPassword] must not be empty.
 */
struct SetPasswordRequest {
    std::string oldPassword;
    std::string newPassword;

    SetPasswordRequest() = default;
    SetPasswordRequest(std::string oldPasswordValue, std::string newPasswordValue)
        : oldPassword(std::move(oldPasswordValue)),
          newPassword(std::move(newPasswordValue)) {}

    bool operator==(const SetPasswordRequest& other) const = default;
    bool operator!=(const SetPasswordRequest& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static SetPasswordRequest fromJson(const nlohmann::json& j);
};

/**
 * Update account request data.
 *
 * All parameters are optional, but at least one of them is required.
 */
struct UpdateAccountRequest {
    std::optional<std::string> username = std::nullopt;
    std::optional<std::string> displayName = std::nullopt;

    UpdateAccountRequest() = default;
    UpdateAccountRequest(std::optional<std::string> usernameValue,
                         std::optional<std::string> displayNameValue)
        : username(std::move(usernameValue)),
          displayName(std::move(displayNameValue)) {}

    bool operator==(const UpdateAccountRequest& other) const = default;
    bool operator!=(const UpdateAccountRequest& other) const = default;

    std::string toString() const;
    nlohmann::json toJson() const;
    static UpdateAccountRequest fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const AccountRegistrationRequest& value);
void from_json(const nlohmann::json& j, AccountRegistrationRequest& value);
void to_json(nlohmann::json& j, const CreateFriendRequest& value);
void from_json(const nlohmann::json& j, CreateFriendRequest& value);
void to_json(nlohmann::json& j, const CreateInviteRequest& value);
void from_json(const nlohmann::json& j, CreateInviteRequest& value);
void to_json(nlohmann::json& j, const CreateLobbyRequest& value);
void from_json(const nlohmann::json& j, CreateLobbyRequest& value);
void to_json(nlohmann::json& j, const GameUploadRequest& value);
void from_json(const nlohmann::json& j, GameUploadRequest& value);
void to_json(nlohmann::json& j, const JoinLobbyRequest& value);
void from_json(const nlohmann::json& j, JoinLobbyRequest& value);
void to_json(nlohmann::json& j, const LoginRequest& value);
void from_json(const nlohmann::json& j, LoginRequest& value);
void to_json(nlohmann::json& j, const LookupAccountUsernameRequest& value);
void from_json(const nlohmann::json& j, LookupAccountUsernameRequest& value);
void to_json(nlohmann::json& j, const SendMessageRequest& value);
void from_json(const nlohmann::json& j, SendMessageRequest& value);
void to_json(nlohmann::json& j, const SetPasswordRequest& value);
void from_json(const nlohmann::json& j, SetPasswordRequest& value);
void to_json(nlohmann::json& j, const UpdateAccountRequest& value);
void from_json(const nlohmann::json& j, UpdateAccountRequest& value);

} // namespace unciv::logic::multiplayer::apiv2
