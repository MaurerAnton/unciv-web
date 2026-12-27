#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/multiplayer/ServerFeatureSet.hpp"
#include "unciv/logic/multiplayer/storage/FileStorage.hpp"

#include <functional>
#include <istream>
#include <memory>
#include <optional>
#include <string>

namespace unciv::logic::multiplayer::storage {

/**
 * Provides access to multiplayer games stored on a remote server (Dropbox or UncivServer).
 *
 * Defaults to `UncivGame::current().settings.multiplayer.getServer()` when
 * [fileStorageIdentifier] is not specified.
 *
 * Mirrors `com.unciv.logic.multiplayer.storage.MultiplayerServer` 1:1.
 */
class MultiplayerServer {
public:
    using HeaderMap = gdx::OrderedMap<std::string, std::string>;

    /**
     * Runtime hooks decoupling `MultiplayerServer` from not-yet-translated modules
     * (`UncivFiles`, `FileConversions`, `WorldScreen::chatButton`).
     *
     * When unset, complete cross-platform built-in fallbacks (including RFC 1952 GZIP +
     * Base64 serialization and transparent decompression) are used automatically.
     */
    struct RuntimeHooks {
        /** Mirrors `UncivGame.Current.worldScreen?.chatButton?.refreshVisibility()`. */
        std::function<void()> refreshChatButtonVisibility;

        /** Mirrors `UncivFiles.gameInfoToString(gameInfo, forceZip, updateChecksum)`. */
        std::function<std::string(GameInfo& gameInfo,
                                  std::optional<bool> forceZip,
                                  bool updateChecksum)>
            gameInfoToString;

        /** Mirrors `UncivFiles.gameInfoToString(gameInfoPreview)`. */
        std::function<std::string(const GameInfoPreview& preview)> gameInfoPreviewToString;

        /** Mirrors `UncivFiles.gameInfoFromStream(openInput)`. */
        std::function<GameInfo(const std::function<std::unique_ptr<std::istream>()>& openInput)>
            gameInfoFromStream;

        /** Mirrors `FileConversions.readJson(input, GameInfoPreview::class.java)`. */
        std::function<std::optional<GameInfoPreview>(std::unique_ptr<std::istream> input)>
            readGameInfoPreviewFromStream;

        /** Optional custom FileStorage provider overriding the default Dropbox/UncivServer selection. */
        std::function<FileStorage*(const std::string& serverUrl,
                                   const std::optional<HeaderMap>& authHeader)>
            fileStorageOverride;
    };

    std::optional<std::string> fileStorageIdentifier;

    explicit MultiplayerServer(std::optional<std::string> storageIdentifier = std::nullopt,
                               std::optional<HeaderMap> authHeader = std::nullopt);

    const ServerFeatureSet& getFeatureSet() const noexcept { return featureSet_; }
    void setFeatureSet(const ServerFeatureSet& value);

    std::string getServerUrl() const;

    FileStorage& fileStorage();

    /**
     * Checks if the server is alive (`GET <server>/isalive`) and updates [featureSet].
     * Also updates the saved server URL if the server redirected.
     * @return true if the server responded with a 2xx HTTP status, false otherwise.
     */
    bool checkServerStatus();

    /**
     * Authenticates with the server using [password] (or the saved password for the server).
     * @return true if authentication succeeded or the server does not require authentication.
     * @throws FileStorageRateLimitReached if rate-limited
     * @throws MultiplayerAuthException if authentication failed
     */
    bool authenticate(const std::optional<std::string>& password = std::nullopt);

    /**
     * Changes the password on an auth-enabled server and saves it to multiplayer settings.
     * @return true if updating the password succeeded, false otherwise.
     * @throws FileStorageRateLimitReached if rate-limited
     * @throws MultiplayerAuthException if authentication failed
     */
    bool setPassword(const std::string& password);

    /**
     * Uploads [gameInfo] (zipped with updated checksum), followed by its preview if [withPreview].
     * @throws FileStorageRateLimitReached if rate-limited
     * @throws MultiplayerAuthException if authentication failed
     */
    void uploadGame(GameInfo& gameInfo, bool withPreview);

    /**
     * Uploads only the preview of a game (`<gameId>_Preview`).
     * @throws FileStorageRateLimitReached if rate-limited
     * @throws MultiplayerAuthException if authentication failed
     */
    void tryUploadGamePreview(const GameInfoPreview& gameInfo);

    /**
     * Downloads and deserializes the full [GameInfo] for [gameId].
     * @throws FileStorageRateLimitReached if rate-limited
     * @throws MultiplayerFileNotFoundException if the file cannot be found
     */
    GameInfo tryDownloadGame(const std::string& gameId);

    /**
     * Downloads the full [GameInfo] for [gameId] and marks `isUpToDate = true`.
     * @throws FileStorageRateLimitReached if rate-limited
     * @throws MultiplayerFileNotFoundException if the file cannot be found
     */
    GameInfo downloadGame(const std::string& gameId);

    /**
     * Downloads and deserializes the [GameInfoPreview] for [gameId] (`<gameId>_Preview`),
     * applying `BackwardCompatibility::migrateCivID`.
     * @throws FileStorageRateLimitReached if rate-limited
     * @throws MultiplayerFileNotFoundException if the file cannot be found
     * @throws json::SerializationException if the preview payload is empty or invalid
     */
    GameInfoPreview tryDownloadGamePreview(const std::string& gameId);

    // Built-in RFC 1952 GZIP + RFC 4648 Base64 helpers (mirrors FileConversions.zip / unzip).
    static std::string zipString(const std::string& plainUtf8);
    static std::string unzipString(const std::string& base64Gzip);

    /** Decodes plain JSON or Base64-wrapped GZIP JSON text transparently. */
    static std::string decodeTransparently(const std::string& rawText);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    std::optional<HeaderMap> authenticationHeader_;
    ServerFeatureSet featureSet_;
};

} // namespace unciv::logic::multiplayer::storage
