#include "unciv/logic/multiplayer/storage/ApiV2FileStorageEmulator.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/multiplayer/apiv2/ApiV2.hpp"
#include "unciv/utils/Log.hpp"
#include "unciv/utils/Randomness.hpp"

#include <mutex>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace unciv::logic::multiplayer::storage {

namespace {

constexpr std::string_view kPreviewSuffix = "_Preview";

std::mutex& emulatorHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ApiV2FileStorageEmulator::RuntimeHooks& emulatorHooksSlot() {
    static ApiV2FileStorageEmulator::RuntimeHooks hooks;
    return hooks;
}

} // namespace

std::shared_ptr<apiv2::ApiV2> ApiV2FileStorageWrapper::api = nullptr;
std::shared_ptr<ApiV2FileStorageEmulator> ApiV2FileStorageWrapper::storage = nullptr;

ApiV2FileStorageEmulator::ApiV2FileStorageEmulator(std::shared_ptr<apiv2::ApiV2> api)
    : ownedApi_(std::move(api)), rawApi_(ownedApi_.get()) {}

ApiV2FileStorageEmulator::ApiV2FileStorageEmulator(apiv2::ApiV2* api)
    : rawApi_(api) {}

ApiV2FileStorageEmulator::~ApiV2FileStorageEmulator() = default;

std::string ApiV2FileStorageEmulator::parseUuidString(const std::string& raw) {
    return utils::UUID::fromString(gdx::str::toLower(raw)).toString();
}

apiv2::ApiV2& ApiV2FileStorageEmulator::requireApi() const {
    if (rawApi_ == nullptr) {
        throw std::logic_error("ApiV2FileStorageEmulator has no associated ApiV2 instance");
    }
    return *rawApi_;
}

void ApiV2FileStorageEmulator::saveGameData(const std::string& gameId, const std::string& data) {
    const utils::UUID uuid = utils::UUID::fromString(gdx::str::toLower(gameId));
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.uploadGame) {
        hooks.uploadGame(requireApi(), uuid.toString(), data);
        return;
    }
    requireApi().game.upload(uuid, data);
}

void ApiV2FileStorageEmulator::savePreviewData(const std::string&, const std::string&) {
    // Preview uploads are not used by API v2.
    utils::Log::debug("Call to deprecated API 'savePreviewData'");
}

void ApiV2FileStorageEmulator::saveFileData(const std::string& fileName, const std::string& data) {
    if (gdx::str::endsWith(fileName, kPreviewSuffix)) {
        savePreviewData(fileName.substr(0, fileName.size() - kPreviewSuffix.size()), data);
    } else {
        saveGameData(fileName, data);
    }
}

std::string ApiV2FileStorageEmulator::loadGameData(const std::string& gameId) {
    const utils::UUID uuid = utils::UUID::fromString(gdx::str::toLower(gameId));
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getGameData) {
        const std::optional<std::string> data = hooks.getGameData(requireApi(), uuid.toString(), false);
        if (!data.has_value()) {
            throw std::runtime_error("Null game state returned by API v2 for " + uuid.toString());
        }
        return *data;
    }
    const std::optional<apiv2::GameStateResponse> response = requireApi().game.get(uuid, false);
    if (!response.has_value()) {
        throw std::runtime_error("Null game state returned by API v2 for " + uuid.toString());
    }
    return response->gameData;
}

std::string ApiV2FileStorageEmulator::loadPreviewData(const std::string& gameId) {
    // Preview endpoints are not used directly by API v2; synthesize from full game data.
    utils::Log::debug("Call to deprecated API 'loadPreviewData'");
    const std::string gameData = loadGameData(gameId);
    const RuntimeHooks hooks = getRuntimeHooks();
    const GameInfo gameInfo = hooks.gameInfoFromString
        ? hooks.gameInfoFromString(gameData)
        : files::UncivFiles::gameInfoFromString(gameData);
    const GameInfoPreview preview = gameInfo.asPreview();
    if (hooks.gameInfoPreviewToString) {
        return hooks.gameInfoPreviewToString(preview);
    }
    return files::UncivFiles::gameInfoToString(preview);
}

std::unique_ptr<std::istream> ApiV2FileStorageEmulator::loadFileData(const std::string& fileName) {
    const std::string data = gdx::str::endsWith(fileName, kPreviewSuffix)
        ? loadPreviewData(fileName.substr(0, fileName.size() - kPreviewSuffix.size()))
        : loadGameData(fileName);
    return std::make_unique<std::istringstream>(data, std::ios::binary);
}

std::unique_ptr<FileMetaData> ApiV2FileStorageEmulator::getFileMetaData(const std::string&) {
    throw std::logic_error("ApiV2FileStorageEmulator::getFileMetaData is not implemented");
}

void ApiV2FileStorageEmulator::deleteFile(const std::string& fileName) {
    if (gdx::str::endsWith(fileName, kPreviewSuffix)) {
        deletePreviewData(fileName.substr(0, fileName.size() - kPreviewSuffix.size()));
    } else {
        deleteGameData(fileName);
    }
}

void ApiV2FileStorageEmulator::deleteGameData(const std::string&) {
    throw std::logic_error("ApiV2FileStorageEmulator::deleteGameData is not implemented");
}

void ApiV2FileStorageEmulator::deletePreviewData(const std::string& gameId) {
    utils::Log::debug("Call to deprecated API 'deletedPreviewData'");
    deleteGameData(gameId);
}

bool ApiV2FileStorageEmulator::authenticate(const std::string& userId,
                                            const std::string& password) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.loginOnly) {
        return hooks.loginOnly(requireApi(), userId, password);
    }
    return requireApi().auth.loginOnly(userId, password);
}

AuthStatus ApiV2FileStorageEmulator::checkAuthStatus(const std::string&, const std::string&) {
    throw std::logic_error("ApiV2FileStorageEmulator::checkAuthStatus is not implemented");
}

bool ApiV2FileStorageEmulator::setPassword(const std::string& newPassword) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setPassword) {
        return hooks.setPassword(requireApi(), newPassword, true);
    }
    return requireApi().account.setPassword(newPassword, std::nullopt, true);
}

void ApiV2FileStorageEmulator::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(emulatorHooksMutex());
    emulatorHooksSlot() = std::move(hooks);
}

ApiV2FileStorageEmulator::RuntimeHooks ApiV2FileStorageEmulator::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(emulatorHooksMutex());
    return emulatorHooksSlot();
}

void ApiV2FileStorageEmulator::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(emulatorHooksMutex());
    emulatorHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::multiplayer::storage
