#pragma once

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/multiplayer/storage/FileStorage.hpp"

#include <functional>
#include <istream>
#include <memory>
#include <optional>
#include <string>

namespace unciv::logic::multiplayer::apiv2 {
class ApiV2;
} // namespace unciv::logic::multiplayer::apiv2

namespace unciv::logic::multiplayer::storage {

/**
 * Transition helper that emulates [FileStorage] behavior using API v2.
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.ApiV2FileStorageEmulator` 1:1.
 */
class ApiV2FileStorageEmulator : public FileStorage {
public:
    /**
     * Runtime hooks decoupling `ApiV2FileStorageEmulator` from `apiv2::ApiV2` and
     * `UncivFiles` without introducing circular header dependencies.
     */
    struct RuntimeHooks {
        /** Mirrors `api.game.upload(uuid, data)`. */
        std::function<void(apiv2::ApiV2& api, const std::string& uuid, const std::string& data)>
            uploadGame;

        /** Mirrors `api.game.get(uuid, cache = cache)?.gameData`. */
        std::function<std::optional<std::string>(apiv2::ApiV2& api,
                                                 const std::string& uuid,
                                                 bool cache)>
            getGameData;

        /** Mirrors `api.auth.loginOnly(userId, password)`. */
        std::function<bool(apiv2::ApiV2& api,
                           const std::string& userId,
                           const std::string& password)>
            loginOnly;

        /** Mirrors `api.account.setPassword(newPassword, suppress = suppress)`. */
        std::function<bool(apiv2::ApiV2& api, const std::string& newPassword, bool suppress)>
            setPassword;

        /** Mirrors `UncivFiles.gameInfoFromString(gameData)`. */
        std::function<GameInfo(const std::string& gameData)> gameInfoFromString;

        /** Mirrors `UncivFiles.gameInfoToString(preview)`. */
        std::function<std::string(const GameInfoPreview& preview)> gameInfoPreviewToString;
    };

    explicit ApiV2FileStorageEmulator(std::shared_ptr<apiv2::ApiV2> api);
    explicit ApiV2FileStorageEmulator(apiv2::ApiV2* api);
    ~ApiV2FileStorageEmulator() override;

    void saveFileData(const std::string& fileName, const std::string& data) override;
    std::unique_ptr<std::istream> loadFileData(const std::string& fileName) override;
    std::unique_ptr<FileMetaData> getFileMetaData(const std::string& fileName) override;
    void deleteFile(const std::string& fileName) override;
    bool authenticate(const std::string& userId, const std::string& password) override;
    AuthStatus checkAuthStatus(const std::string& userId, const std::string& password) override;
    bool setPassword(const std::string& newPassword) override;

    /** Canonicalizes and validates a UUID string matching `java.util.UUID.fromString`. */
    static std::string parseUuidString(const std::string& raw);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    apiv2::ApiV2& requireApi() const;

    void saveGameData(const std::string& gameId, const std::string& data);
    void savePreviewData(const std::string& gameId, const std::string& data);
    std::string loadGameData(const std::string& gameId);
    std::string loadPreviewData(const std::string& gameId);
    void deleteGameData(const std::string& gameId);
    void deletePreviewData(const std::string& gameId);

    std::shared_ptr<apiv2::ApiV2> ownedApi_;
    apiv2::ApiV2* rawApi_ = nullptr;
};

/**
 * Global holder for an active APIv2 client and its [ApiV2FileStorageEmulator] wrapper,
 * populated during program startup at runtime.
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.ApiV2FileStorageWrapper` 1:1.
 */
class ApiV2FileStorageWrapper {
public:
    static std::shared_ptr<apiv2::ApiV2> api;
    static std::shared_ptr<ApiV2FileStorageEmulator> storage;
};

} // namespace unciv::logic::multiplayer::storage
