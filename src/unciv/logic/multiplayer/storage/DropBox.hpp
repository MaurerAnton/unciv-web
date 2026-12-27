#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/UncivKtor.hpp"
#include "unciv/logic/multiplayer/storage/FileStorage.hpp"

#include <chrono>
#include <istream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer::storage {

/**
 * Dropbox APIv0 file storage backend singleton.
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.DropBox` 1:1.
 */
class DropBox : public FileStorage {
public:
    /** Dropbox metadata JSON payload implementing [FileMetaData]. */
    class MetaData : public FileMetaData {
    public:
        std::string server_modified;

        MetaData() = default;
        explicit MetaData(std::string serverModifiedValue)
            : server_modified(std::move(serverModifiedValue)) {}
        ~MetaData() override;

        std::optional<gdx::Instant> getLastModified() const override;

        nlohmann::json toJson() const;
        static MetaData fromJson(const nlohmann::json& j);
    };

    /** Dropbox JSON error payload used to map rate limits, missing files, and conflicts. */
    struct ErrorResponse {
        struct Details {
            std::string retry_after;

            nlohmann::json toJson() const;
            static Details fromJson(const nlohmann::json& j);
        };

        std::string error_summary;
        std::optional<Details> error = std::nullopt;

        nlohmann::json toJson() const;
        static ErrorResponse fromJson(const nlohmann::json& j);
    };

    /** Returns the singleton Dropbox storage backend instance. */
    static DropBox& instance();

    DropBox(const DropBox&) = delete;
    DropBox& operator=(const DropBox&) = delete;

    // FileStorage overrides
    void deleteFile(const std::string& fileName) override;
    std::unique_ptr<FileMetaData> getFileMetaData(const std::string& fileName) override;
    void saveFileData(const std::string& fileName, const std::string& data) override;
    std::unique_ptr<std::istream> loadFileData(const std::string& fileName) override;
    bool authenticate(const std::string& userId, const std::string& password) override;
    AuthStatus checkAuthStatus(const std::string& userId, const std::string& password) override;
    bool setPassword(const std::string& newPassword) override;

    /** Downloads a file from an explicit Dropbox path (e.g. `"/MultiplayerGames/<name>"`). */
    std::unique_ptr<std::istream> downloadFile(const std::string& fileName);

    /** Returns remaining rate-limit cooldown seconds (0 when not rate-limited). */
    int getRemainingRateLimitSeconds() const;

    /** Clears any active rate-limit window (primarily for testing). */
    void resetRateLimit();

    /** Optional HTTP transport override (defaults to `UncivKtor::executeSingleHop` / `Gdx::net`). */
    static void setTransport(logic::UncivKtor::HttpTransport transport);
    static logic::UncivKtor::HttpTransport getTransport();
    static void resetTransport();

    /** Parses an ISO-8601 UTC date string `"yyyy-MM-dd'T'HH:mm:ss'Z'"` into `gdx::Instant`. */
    static gdx::Instant parseUtcDate(std::string_view isoUtc);

private:
    DropBox() = default;

    std::unique_ptr<std::istream> dropboxApi(const std::string& url,
                                             const std::string& data = "",
                                             const std::string& contentType = "",
                                             const std::string& dropboxApiArg = "");

    static std::string getLocalGameLocation(const std::string& fileName);

    [[noreturn]] void triggerRateLimit(const ErrorResponse& response);

    mutable std::mutex rateLimitMutex_;
    bool rateLimitActive_ = false;
    std::chrono::steady_clock::time_point rateLimitUntil_{};
};

void to_json(nlohmann::json& j, const DropBox::MetaData& metaData);
void from_json(const nlohmann::json& j, DropBox::MetaData& metaData);
void to_json(nlohmann::json& j, const DropBox::ErrorResponse::Details& details);
void from_json(const nlohmann::json& j, DropBox::ErrorResponse::Details& details);
void to_json(nlohmann::json& j, const DropBox::ErrorResponse& errorResponse);
void from_json(const nlohmann::json& j, DropBox::ErrorResponse& errorResponse);

} // namespace unciv::logic::multiplayer::storage
