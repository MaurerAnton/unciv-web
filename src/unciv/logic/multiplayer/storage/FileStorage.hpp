#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/UncivExceptions.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <exception>
#include <iosfwd>
#include <istream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer::storage {

/**
 * Thrown when a file storage operation encounters a conflict on the remote backend.
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.FileStorageConflictException` 1:1.
 */
class FileStorageConflictException : public std::runtime_error {
public:
    explicit FileStorageConflictException(const std::string& message = "File storage conflict");
    ~FileStorageConflictException() noexcept override;
};

/**
 * Thrown when the file storage backend rate limit is reached and the client must wait.
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.FileStorageRateLimitReached` 1:1.
 */
class FileStorageRateLimitReached : public logic::UncivShowableException {
public:
    int limitRemainingSeconds = 0;

    explicit FileStorageRateLimitReached(int remainingSeconds);
    ~FileStorageRateLimitReached() noexcept override;
};

/**
 * Thrown when a requested file cannot be found on the multiplayer server.
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.MultiplayerFileNotFoundException` 1:1.
 */
class MultiplayerFileNotFoundException : public logic::UncivShowableException {
public:
    explicit MultiplayerFileNotFoundException(std::exception_ptr cause = nullptr);

    template <typename ExceptionT>
        requires std::derived_from<std::decay_t<ExceptionT>, std::exception> &&
                 (!std::same_as<std::decay_t<ExceptionT>, MultiplayerFileNotFoundException>)
    explicit MultiplayerFileNotFoundException(const ExceptionT& cause)
        : MultiplayerFileNotFoundException(std::make_exception_ptr(cause)) {}

    MultiplayerFileNotFoundException(const MultiplayerFileNotFoundException&) = default;
    MultiplayerFileNotFoundException& operator=(const MultiplayerFileNotFoundException&) = default;
    MultiplayerFileNotFoundException(MultiplayerFileNotFoundException&&) noexcept = default;
    MultiplayerFileNotFoundException& operator=(MultiplayerFileNotFoundException&&) noexcept = default;
    ~MultiplayerFileNotFoundException() noexcept override;
};

/**
 * Thrown when multiplayer server authentication fails.
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.MultiplayerAuthException` 1:1.
 */
class MultiplayerAuthException : public logic::UncivShowableException {
public:
    explicit MultiplayerAuthException(std::exception_ptr cause = nullptr);

    template <typename ExceptionT>
        requires std::derived_from<std::decay_t<ExceptionT>, std::exception> &&
                 (!std::same_as<std::decay_t<ExceptionT>, MultiplayerAuthException>)
    explicit MultiplayerAuthException(const ExceptionT& cause)
        : MultiplayerAuthException(std::make_exception_ptr(cause)) {}

    MultiplayerAuthException(const MultiplayerAuthException&) = default;
    MultiplayerAuthException& operator=(const MultiplayerAuthException&) = default;
    MultiplayerAuthException(MultiplayerAuthException&&) noexcept = default;
    MultiplayerAuthException& operator=(MultiplayerAuthException&&) noexcept = default;
    ~MultiplayerAuthException() noexcept override;
};

/**
 * Metadata for a remotely stored multiplayer file.
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.FileMetaData` 1:1.
 */
class FileMetaData {
public:
    virtual ~FileMetaData();
    virtual std::optional<gdx::Instant> getLastModified() const = 0;
};

/**
 * Authentication status returned when probing a multiplayer server.
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.AuthStatus` 1:1.
 */
enum class AuthStatus {
    UNAUTHORIZED,
    UNREGISTERED,
    VERIFIED,
    UNKNOWN
};

inline constexpr std::size_t AUTH_STATUS_COUNT = 4;

class AuthStatusUtil {
public:
    static const std::array<AuthStatus, AUTH_STATUS_COUNT>& entries();
    static const std::array<AuthStatus, AUTH_STATUS_COUNT>& values();
    static const std::string& name(AuthStatus status);
    static int ordinal(AuthStatus status) noexcept;
    static AuthStatus valueOf(std::string_view statusName);
    static std::optional<AuthStatus> safeValueOf(std::string_view statusName);
    static bool isValid(std::string_view statusName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(AuthStatus status);
    static AuthStatus fromJson(const nlohmann::json& j);
};

std::ostream& operator<<(std::ostream& os, AuthStatus status);
void to_json(nlohmann::json& j, AuthStatus status);
void from_json(const nlohmann::json& j, AuthStatus& status);

/**
 * Abstract interface for remote multiplayer file storage backends
 * (Dropbox, UncivServer APIv1, APIv2 emulator).
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.FileStorage` 1:1.
 */
class FileStorage {
public:
    virtual ~FileStorage();

    /**
     * Saves [data] under [fileName].
     * @throws FileStorageRateLimitReached if the backend is rate-limited
     * @throws MultiplayerAuthException if authentication failed
     */
    virtual void saveFileData(const std::string& fileName, const std::string& data) = 0;

    /**
     * Returns the file contents as an input stream so they can be parsed as they arrive.
     * The stream is automatically closed when the returned `std::unique_ptr` is destroyed.
     * @throws FileStorageRateLimitReached if the backend is rate-limited
     * @throws MultiplayerFileNotFoundException if the file cannot be found
     */
    virtual std::unique_ptr<std::istream> loadFileData(const std::string& fileName) = 0;

    /**
     * Retrieves remote metadata for [fileName].
     * @throws FileStorageRateLimitReached if the backend is rate-limited
     * @throws MultiplayerFileNotFoundException if the file cannot be found
     */
    virtual std::unique_ptr<FileMetaData> getFileMetaData(const std::string& fileName) = 0;

    /**
     * Deletes [fileName] from the remote storage backend.
     * @throws FileStorageRateLimitReached if the backend is rate-limited
     * @throws MultiplayerFileNotFoundException if the file cannot be found
     * @throws MultiplayerAuthException if authentication failed
     */
    virtual void deleteFile(const std::string& fileName) = 0;

    /**
     * Authenticates with [userId] and [password].
     * @throws FileStorageRateLimitReached if the backend is rate-limited
     * @throws MultiplayerAuthException if authentication failed
     */
    virtual bool authenticate(const std::string& userId, const std::string& password) = 0;

    /**
     * Updates the password for the authenticated user.
     * @throws FileStorageRateLimitReached if the backend is rate-limited
     * @throws MultiplayerAuthException if authentication failed
     */
    virtual bool setPassword(const std::string& newPassword) = 0;

    /** Checks the authentication status of [userId] and [password] without throwing on 401. */
    virtual AuthStatus checkAuthStatus(const std::string& userId, const std::string& password) = 0;
};

} // namespace unciv::logic::multiplayer::storage
