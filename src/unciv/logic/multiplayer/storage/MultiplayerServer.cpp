#include "unciv/logic/multiplayer/storage/MultiplayerServer.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/BackwardCompatibility.hpp"
#include "unciv/logic/UncivKtor.hpp"
#include "unciv/logic/files/FileConversions.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/multiplayer/storage/DropBox.hpp"
#include "unciv/logic/multiplayer/storage/UncivServerFileStorage.hpp"
#include "unciv/utils/Log.hpp"

#include <mutex>
#include <utility>

namespace unciv::logic::multiplayer::storage {

namespace {

std::mutex& serverHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MultiplayerServer::RuntimeHooks& serverHooksSlot() {
    static MultiplayerServer::RuntimeHooks hooks;
    return hooks;
}

} // namespace

// ============================================================================
// GZIP + Base64 codec helpers delegating to FileConversions
// ============================================================================

std::string MultiplayerServer::zipString(const std::string& plainUtf8) {
    return files::FileConversions::zip(plainUtf8);
}

std::string MultiplayerServer::unzipString(const std::string& base64Gzip) {
    return files::FileConversions::unzip(base64Gzip);
}

std::string MultiplayerServer::decodeTransparently(const std::string& rawText) {
    std::string fixed = gdx::str::trim(rawText);
    fixed = gdx::str::replaceAll(fixed, "\r", "");
    fixed = gdx::str::replaceAll(fixed, "\n", "");
    try {
        return files::FileConversions::unzip(fixed);
    } catch (...) {
        return rawText;
    }
}

// ============================================================================
// MultiplayerServer implementation
// ============================================================================

MultiplayerServer::MultiplayerServer(std::optional<std::string> storageIdentifier,
                                     std::optional<HeaderMap> authHeader)
    : fileStorageIdentifier(std::move(storageIdentifier)),
      authenticationHeader_(std::move(authHeader)) {}

void MultiplayerServer::setFeatureSet(const ServerFeatureSet& value) {
    if (featureSet_ != value) {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.refreshChatButtonVisibility) {
            hooks.refreshChatButtonVisibility();
        }
        featureSet_ = value;
    }
}

std::string MultiplayerServer::getServerUrl() const {
    if (fileStorageIdentifier.has_value()) {
        return *fileStorageIdentifier;
    }
    return UncivGame::current().settings.multiplayer.getServer();
}

FileStorage& MultiplayerServer::fileStorage() {
    std::optional<HeaderMap> authHeader = authenticationHeader_;
    if (!authHeader.has_value()) {
        HeaderMap map;
        map.insertOrAssign("Authorization",
                           UncivGame::current().settings.multiplayer.getAuthHeader());
        authHeader = std::move(map);
    }

    const std::string serverUrl = getServerUrl();
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.fileStorageOverride) {
        if (FileStorage* custom = hooks.fileStorageOverride(serverUrl, authHeader)) {
            return *custom;
        }
    }

    if (serverUrl == Constants::dropboxMultiplayerServer) {
        return DropBox::instance();
    }

    auto& storage = UncivServerFileStorage::instance();
    storage.serverUrl = serverUrl;
    storage.authHeader = std::move(authHeader);
    return storage;
}

bool MultiplayerServer::checkServerStatus() {
    const std::string server = getServerUrl();
    const std::string isAliveSuffix = "/isalive";
    const logic::HttpResponse resp = logic::UncivKtor::client().get(server + isAliveSuffix);

    if (resp.status.isSuccess()) {
        ServerFeatureSet parsedFeatures;
        try {
            parsedFeatures = json::json().fromJson<ServerFeatureSet>(resp.bodyAsText());
        } catch (const std::exception&) {
            // The server does not support server feature set - not an error.
            parsedFeatures = ServerFeatureSet();
        }
        setFeatureSet(parsedFeatures);

        // One-time optimization ensuring we do not follow redirects on every subsequent request.
        if (UncivGame::isCurrentInitialized()) {
            auto& multiplayer = UncivGame::current().settings.multiplayer;
            if (server == multiplayer.getServer()) {
                multiplayer.setServer(gdx::str::removeSuffix(resp.requestUrl, isAliveSuffix));
            }
        }

        return true;
    }

    return false;
}

bool MultiplayerServer::authenticate(const std::optional<std::string>& password) {
    if (featureSet_.authVersion == 0) {
        return true;
    }

    auto& settings = UncivGame::current().settings.multiplayer;
    const std::string resolvedPassword =
        password.has_value() ? *password : settings.getCurrentServerPassword().value_or("");

    const bool success = fileStorage().authenticate(settings.getUserId(), resolvedPassword);
    if (password.has_value() && success) {
        settings.setCurrentServerPassword(*password);
    }
    return success;
}

bool MultiplayerServer::setPassword(const std::string& password) {
    if (featureSet_.authVersion > 0 && fileStorage().setPassword(password)) {
        UncivGame::current().settings.multiplayer.setCurrentServerPassword(password);
        return true;
    }
    return false;
}

void MultiplayerServer::uploadGame(GameInfo& gameInfo, bool withPreview) {
    const RuntimeHooks hooks = getRuntimeHooks();
    const std::string zippedGameInfo = hooks.gameInfoToString
        ? hooks.gameInfoToString(gameInfo, true, true)
        : files::UncivFiles::gameInfoToString(gameInfo, true, true);

    fileStorage().saveFileData(gameInfo.gameId, zippedGameInfo);

    // Upload the preview after the full game so other clients never see an updated preview
    // before the corresponding full game state has finished uploading.
    if (withPreview) {
        tryUploadGamePreview(gameInfo.asPreview());
    }
}

void MultiplayerServer::tryUploadGamePreview(const GameInfoPreview& gameInfo) {
    const RuntimeHooks hooks = getRuntimeHooks();
    const std::string zippedGameInfo = hooks.gameInfoPreviewToString
        ? hooks.gameInfoPreviewToString(gameInfo)
        : files::UncivFiles::gameInfoToString(gameInfo);
    fileStorage().saveFileData(gameInfo.gameId + "_Preview", zippedGameInfo);
}

GameInfo MultiplayerServer::tryDownloadGame(const std::string& gameId) {
    const RuntimeHooks hooks = getRuntimeHooks();
    auto openInput = [this, &gameId]() -> std::unique_ptr<std::istream> {
        return fileStorage().loadFileData(gameId);
    };
    GameInfo gameInfo = hooks.gameInfoFromStream
        ? hooks.gameInfoFromStream(openInput)
        : files::UncivFiles::gameInfoFromStream(openInput);
    if (UncivGame::isCurrentInitialized()) {
        gameInfo.gameParameters.multiplayerServerUrl =
            UncivGame::current().settings.multiplayer.getServer();
    } else {
        gameInfo.gameParameters.multiplayerServerUrl = getServerUrl();
    }
    return gameInfo;
}

GameInfo MultiplayerServer::downloadGame(const std::string& gameId) {
    GameInfo latestGame = tryDownloadGame(gameId);
    latestGame.isUpToDate = true;
    return latestGame;
}

GameInfoPreview MultiplayerServer::tryDownloadGamePreview(const std::string& gameId) {
    auto stream = fileStorage().loadFileData(gameId + "_Preview");
    const RuntimeHooks hooks = getRuntimeHooks();

    std::optional<GameInfoPreview> preview;
    if (hooks.readGameInfoPreviewFromStream) {
        preview = hooks.readGameInfoPreviewFromStream(std::move(stream));
    } else if (stream) {
        preview = files::FileConversions::readJson<GameInfoPreview>(*stream);
    }

    if (!preview.has_value()) {
        throw json::SerializationException("Empty game preview for " + gameId);
    }
    BackwardCompatibility::migrateCivID(*preview);
    return *preview;
}

void MultiplayerServer::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(serverHooksMutex());
    serverHooksSlot() = std::move(hooks);
}

MultiplayerServer::RuntimeHooks MultiplayerServer::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(serverHooksMutex());
    return serverHooksSlot();
}

void MultiplayerServer::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(serverHooksMutex());
    serverHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::multiplayer::storage
