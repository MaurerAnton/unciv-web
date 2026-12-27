#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/multiplayer/storage/FileStorage.hpp"

#include <istream>
#include <memory>
#include <optional>
#include <string>

namespace unciv::logic::multiplayer::storage {

/**
 * FileStorage implementation for UncivServer APIv1 HTTP endpoints (`/files/<name>` and `/auth`).
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.UncivServerFileStorage` 1:1.
 */
class UncivServerFileStorage : public FileStorage {
public:
    using HeaderMap = gdx::OrderedMap<std::string, std::string>;

    std::optional<HeaderMap> authHeader = std::nullopt;
    std::string serverUrl;
    int timeout = 30000;

    /** Returns the singleton UncivServerFileStorage instance. */
    static UncivServerFileStorage& instance();

    UncivServerFileStorage(const UncivServerFileStorage&) = delete;
    UncivServerFileStorage& operator=(const UncivServerFileStorage&) = delete;

    void saveFileData(const std::string& fileName, const std::string& data) override;
    std::unique_ptr<std::istream> loadFileData(const std::string& fileName) override;
    std::unique_ptr<FileMetaData> getFileMetaData(const std::string& fileName) override;
    void deleteFile(const std::string& fileName) override;
    bool authenticate(const std::string& userId, const std::string& password) override;
    AuthStatus checkAuthStatus(const std::string& userId, const std::string& password) override;
    bool setPassword(const std::string& newPassword) override;

private:
    UncivServerFileStorage() = default;

    std::string fileUrl(const std::string& fileName) const;
};

} // namespace unciv::logic::multiplayer::storage
