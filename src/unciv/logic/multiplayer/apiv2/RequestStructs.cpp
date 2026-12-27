#include "unciv/logic/multiplayer/apiv2/RequestStructs.hpp"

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

std::optional<std::string> optionalString(const nlohmann::json& j,
                                          const char* key,
                                          const char* typeName) {
    if (!j.contains(key) || j.at(key).is_null()) {
        return std::nullopt;
    }
    if (!j.at(key).is_string()) {
        throw std::invalid_argument(std::string("Invalid nullable string field '") + key +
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

utils::UUID requireUUID(const nlohmann::json& j, const char* key, const char* typeName) {
    return utils::UUID::fromString(requireString(j, key, typeName));
}

} // namespace

// AccountRegistrationRequest

std::string AccountRegistrationRequest::toString() const {
    return "AccountRegistrationRequest(username=" + username + ", displayName=" + displayName +
           ", password=***)";
}

nlohmann::json AccountRegistrationRequest::toJson() const {
    return nlohmann::json{
        {"username", username},
        {"display_name", displayName},
        {"password", password}
    };
}

AccountRegistrationRequest AccountRegistrationRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "AccountRegistrationRequest");
    return AccountRegistrationRequest(
        requireString(j, "username", "AccountRegistrationRequest"),
        requireString(j, "display_name", "AccountRegistrationRequest"),
        requireString(j, "password", "AccountRegistrationRequest"));
}

// CreateFriendRequest

std::string CreateFriendRequest::toString() const {
    return "CreateFriendRequest(uuid=" + uuid.toString() + ")";
}

nlohmann::json CreateFriendRequest::toJson() const {
    return nlohmann::json{
        {"uuid", uuid.toString()}
    };
}

CreateFriendRequest CreateFriendRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "CreateFriendRequest");
    return CreateFriendRequest(requireUUID(j, "uuid", "CreateFriendRequest"));
}

// CreateInviteRequest

std::string CreateInviteRequest::toString() const {
    return "CreateInviteRequest(friendUUID=" + friendUUID.toString() +
           ", lobbyUUID=" + lobbyUUID.toString() + ")";
}

nlohmann::json CreateInviteRequest::toJson() const {
    return nlohmann::json{
        {"friend_uuid", friendUUID.toString()},
        {"lobby_uuid", lobbyUUID.toString()}
    };
}

CreateInviteRequest CreateInviteRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "CreateInviteRequest");
    return CreateInviteRequest(
        requireUUID(j, "friend_uuid", "CreateInviteRequest"),
        requireUUID(j, "lobby_uuid", "CreateInviteRequest"));
}

// CreateLobbyRequest

std::string CreateLobbyRequest::toString() const {
    return "CreateLobbyRequest(name=" + name +
           ", password=" + (password.has_value() ? "***" : "null") +
           ", maxPlayers=" + std::to_string(maxPlayers) + ")";
}

nlohmann::json CreateLobbyRequest::toJson() const {
    nlohmann::json j = {
        {"name", name},
        {"max_players", maxPlayers}
    };
    if (password.has_value()) {
        j["password"] = *password;
    } else {
        j["password"] = nullptr;
    }
    return j;
}

CreateLobbyRequest CreateLobbyRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "CreateLobbyRequest");
    return CreateLobbyRequest(
        requireString(j, "name", "CreateLobbyRequest"),
        optionalString(j, "password", "CreateLobbyRequest"),
        requireInt(j, "max_players", "CreateLobbyRequest"));
}

// GameUploadRequest

std::string GameUploadRequest::toString() const {
    return "GameUploadRequest(gameData=<" + std::to_string(gameData.size()) + " bytes>)";
}

nlohmann::json GameUploadRequest::toJson() const {
    return nlohmann::json{
        {"game_data", gameData}
    };
}

GameUploadRequest GameUploadRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "GameUploadRequest");
    return GameUploadRequest(requireString(j, "game_data", "GameUploadRequest"));
}

// JoinLobbyRequest

std::string JoinLobbyRequest::toString() const {
    return std::string("JoinLobbyRequest(password=") + (password.has_value() ? "***" : "null") + ")";
}

nlohmann::json JoinLobbyRequest::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (password.has_value()) {
        j["password"] = *password;
    } else {
        j["password"] = nullptr;
    }
    return j;
}

JoinLobbyRequest JoinLobbyRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "JoinLobbyRequest");
    return JoinLobbyRequest(optionalString(j, "password", "JoinLobbyRequest"));
}

// LoginRequest

std::string LoginRequest::toString() const {
    return "LoginRequest(username=" + username + ", password=***)";
}

nlohmann::json LoginRequest::toJson() const {
    return nlohmann::json{
        {"username", username},
        {"password", password}
    };
}

LoginRequest LoginRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "LoginRequest");
    return LoginRequest(
        requireString(j, "username", "LoginRequest"),
        requireString(j, "password", "LoginRequest"));
}

// LookupAccountUsernameRequest

std::string LookupAccountUsernameRequest::toString() const {
    return "LookupAccountUsernameRequest(username=" + username + ")";
}

nlohmann::json LookupAccountUsernameRequest::toJson() const {
    return nlohmann::json{
        {"username", username}
    };
}

LookupAccountUsernameRequest LookupAccountUsernameRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "LookupAccountUsernameRequest");
    return LookupAccountUsernameRequest(
        requireString(j, "username", "LookupAccountUsernameRequest"));
}

// SendMessageRequest

std::string SendMessageRequest::toString() const {
    return "SendMessageRequest(message=" + message + ")";
}

nlohmann::json SendMessageRequest::toJson() const {
    return nlohmann::json{
        {"message", message}
    };
}

SendMessageRequest SendMessageRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "SendMessageRequest");
    return SendMessageRequest(requireString(j, "message", "SendMessageRequest"));
}

// SetPasswordRequest

std::string SetPasswordRequest::toString() const {
    return "SetPasswordRequest(oldPassword=***, newPassword=***)";
}

nlohmann::json SetPasswordRequest::toJson() const {
    return nlohmann::json{
        {"old_password", oldPassword},
        {"new_password", newPassword}
    };
}

SetPasswordRequest SetPasswordRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "SetPasswordRequest");
    return SetPasswordRequest(
        requireString(j, "old_password", "SetPasswordRequest"),
        requireString(j, "new_password", "SetPasswordRequest"));
}

// UpdateAccountRequest

std::string UpdateAccountRequest::toString() const {
    return "UpdateAccountRequest(username=" + (username.has_value() ? *username : "null") +
           ", displayName=" + (displayName.has_value() ? *displayName : "null") + ")";
}

nlohmann::json UpdateAccountRequest::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (username.has_value()) {
        j["username"] = *username;
    } else {
        j["username"] = nullptr;
    }
    if (displayName.has_value()) {
        j["display_name"] = *displayName;
    } else {
        j["display_name"] = nullptr;
    }
    return j;
}

UpdateAccountRequest UpdateAccountRequest::fromJson(const nlohmann::json& j) {
    requireObject(j, "UpdateAccountRequest");
    return UpdateAccountRequest(
        optionalString(j, "username", "UpdateAccountRequest"),
        optionalString(j, "display_name", "UpdateAccountRequest"));
}

// nlohmann::json ADL hooks

void to_json(nlohmann::json& j, const AccountRegistrationRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, AccountRegistrationRequest& value) {
    value = AccountRegistrationRequest::fromJson(j);
}

void to_json(nlohmann::json& j, const CreateFriendRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, CreateFriendRequest& value) {
    value = CreateFriendRequest::fromJson(j);
}

void to_json(nlohmann::json& j, const CreateInviteRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, CreateInviteRequest& value) {
    value = CreateInviteRequest::fromJson(j);
}

void to_json(nlohmann::json& j, const CreateLobbyRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, CreateLobbyRequest& value) {
    value = CreateLobbyRequest::fromJson(j);
}

void to_json(nlohmann::json& j, const GameUploadRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, GameUploadRequest& value) {
    value = GameUploadRequest::fromJson(j);
}

void to_json(nlohmann::json& j, const JoinLobbyRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, JoinLobbyRequest& value) {
    value = JoinLobbyRequest::fromJson(j);
}

void to_json(nlohmann::json& j, const LoginRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, LoginRequest& value) {
    value = LoginRequest::fromJson(j);
}

void to_json(nlohmann::json& j, const LookupAccountUsernameRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, LookupAccountUsernameRequest& value) {
    value = LookupAccountUsernameRequest::fromJson(j);
}

void to_json(nlohmann::json& j, const SendMessageRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, SendMessageRequest& value) {
    value = SendMessageRequest::fromJson(j);
}

void to_json(nlohmann::json& j, const SetPasswordRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, SetPasswordRequest& value) {
    value = SetPasswordRequest::fromJson(j);
}

void to_json(nlohmann::json& j, const UpdateAccountRequest& value) { j = value.toJson(); }
void from_json(const nlohmann::json& j, UpdateAccountRequest& value) {
    value = UpdateAccountRequest::fromJson(j);
}

} // namespace unciv::logic::multiplayer::apiv2
