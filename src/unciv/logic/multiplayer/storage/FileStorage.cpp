#include "unciv/logic/multiplayer/storage/FileStorage.hpp"

#include "unciv/json/UncivJson.hpp"

#include <ostream>
#include <stdexcept>
#include <utility>

namespace unciv::logic::multiplayer::storage {

FileStorageConflictException::FileStorageConflictException(const std::string& message)
    : std::runtime_error(message) {}

FileStorageConflictException::~FileStorageConflictException() noexcept = default;

FileStorageRateLimitReached::FileStorageRateLimitReached(int remainingSeconds)
    : logic::UncivShowableException(
          "Server limit reached! Please wait for [" + std::to_string(remainingSeconds) +
          "] seconds"),
      limitRemainingSeconds(remainingSeconds) {}

FileStorageRateLimitReached::~FileStorageRateLimitReached() noexcept = default;

MultiplayerFileNotFoundException::MultiplayerFileNotFoundException(std::exception_ptr cause)
    : logic::UncivShowableException("File could not be found on the multiplayer server",
                                    std::move(cause)) {}

MultiplayerFileNotFoundException::~MultiplayerFileNotFoundException() noexcept = default;

MultiplayerAuthException::MultiplayerAuthException(std::exception_ptr cause)
    : logic::UncivShowableException("Authentication failed", std::move(cause)) {}

MultiplayerAuthException::~MultiplayerAuthException() noexcept = default;

FileMetaData::~FileMetaData() = default;

FileStorage::~FileStorage() = default;

const std::array<AuthStatus, AUTH_STATUS_COUNT>& AuthStatusUtil::entries() {
    static const std::array<AuthStatus, AUTH_STATUS_COUNT> kEntries = {
        AuthStatus::UNAUTHORIZED,
        AuthStatus::UNREGISTERED,
        AuthStatus::VERIFIED,
        AuthStatus::UNKNOWN
    };
    return kEntries;
}

const std::array<AuthStatus, AUTH_STATUS_COUNT>& AuthStatusUtil::values() {
    return entries();
}

const std::string& AuthStatusUtil::name(AuthStatus status) {
    static const std::string kUnauthorized = "UNAUTHORIZED";
    static const std::string kUnregistered = "UNREGISTERED";
    static const std::string kVerified = "VERIFIED";
    static const std::string kUnknown = "UNKNOWN";
    switch (status) {
        case AuthStatus::UNAUTHORIZED: return kUnauthorized;
        case AuthStatus::UNREGISTERED: return kUnregistered;
        case AuthStatus::VERIFIED: return kVerified;
        case AuthStatus::UNKNOWN: return kUnknown;
    }
    return kUnknown;
}

int AuthStatusUtil::ordinal(AuthStatus status) noexcept {
    return static_cast<int>(status);
}

AuthStatus AuthStatusUtil::valueOf(std::string_view statusName) {
    if (const auto parsed = safeValueOf(statusName); parsed.has_value()) {
        return *parsed;
    }
    throw std::invalid_argument("No AuthStatus constant named '" + std::string(statusName) + "'");
}

std::optional<AuthStatus> AuthStatusUtil::safeValueOf(std::string_view statusName) {
    for (const AuthStatus entry : entries()) {
        if (name(entry) == statusName) {
            return entry;
        }
    }
    return std::nullopt;
}

bool AuthStatusUtil::isValid(std::string_view statusName) {
    return safeValueOf(statusName).has_value();
}

const gdx::OrderedSet<std::string>& AuthStatusUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = {
        "UNAUTHORIZED",
        "UNREGISTERED",
        "VERIFIED",
        "UNKNOWN"
    };
    return kNames;
}

nlohmann::json AuthStatusUtil::toJson(AuthStatus status) {
    return nlohmann::json(name(status));
}

AuthStatus AuthStatusUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw json::SerializationException("Expected string while deserializing AuthStatus");
    }
    const auto parsed = safeValueOf(j.get_ref<const std::string&>());
    if (!parsed.has_value()) {
        throw json::SerializationException("Unknown AuthStatus value: " + j.get<std::string>());
    }
    return *parsed;
}

std::ostream& operator<<(std::ostream& os, AuthStatus status) {
    return os << AuthStatusUtil::name(status);
}

void to_json(nlohmann::json& j, AuthStatus status) {
    j = AuthStatusUtil::toJson(status);
}

void from_json(const nlohmann::json& j, AuthStatus& status) {
    status = AuthStatusUtil::fromJson(j);
}

} // namespace unciv::logic::multiplayer::storage
