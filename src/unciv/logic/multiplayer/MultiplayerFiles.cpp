#include "unciv/logic/multiplayer/MultiplayerFiles.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/event/EventBus.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/multiplayer/OnlineMultiplayerEvents.hpp"
#include "unciv/utils/Log.hpp"

#include <chrono>
#include <iterator>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::logic::multiplayer {

namespace {

constexpr const char* kMultiplayerFilesFolder = "MultiplayerGames";
constexpr const char* kTempFileExtension = "tmp";

std::mutex& filesHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MultiplayerFiles::RuntimeHooks& filesHooksSlot() {
    static MultiplayerFiles::RuntimeHooks hooks;
    return hooks;
}

} // namespace

gdx::FileHandle MultiplayerFiles::defaultMultiplayerFolder() {
    if (UncivGame::isCurrentInitialized() && UncivGame::current().customDataDirectory.has_value()) {
        return gdx::Gdx::files()
            .absolute(*UncivGame::current().customDataDirectory)
            .child(kMultiplayerFilesFolder);
    }
    return gdx::Gdx::files().local(kMultiplayerFilesFolder);
}

std::vector<gdx::FileHandle> MultiplayerFiles::listMultiplayerSavesImpl() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getMultiplayerSaves) {
        return hooks.getMultiplayerSaves();
    }
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        return UncivGame::current().files->getMultiplayerSaves();
    }
    std::vector<gdx::FileHandle> saves;
    for (const gdx::FileHandle& file : defaultMultiplayerFolder().list()) {
        if (file.extension() != kTempFileExtension) {
            saves.push_back(file);
        }
    }
    return saves;
}

bool MultiplayerFiles::deleteSaveImpl(const gdx::FileHandle& fileHandle) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.deleteSave) {
        return hooks.deleteSave(fileHandle);
    }
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        return UncivGame::current().files->deleteSave(fileHandle);
    }
    utils::debug("Deleting save %s", fileHandle.path());
    return fileHandle.deleteFile();
}

gdx::FileHandle MultiplayerFiles::savePreviewImpl(
    const GameInfoPreview& preview,
    const std::string& saveFileName,
    const std::function<void(std::exception_ptr)>& onException) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.saveMultiplayerGamePreview) {
        return hooks.saveMultiplayerGamePreview(preview, saveFileName, onException);
    }
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        const files::UncivFiles::SaveCompletionCallback callback =
            onException ? onException
                        : files::UncivFiles::SaveCompletionCallback(
                              &files::UncivFiles::rethrowIfNotNull);
        return UncivGame::current().files->saveMultiplayerGamePreview(preview, saveFileName, callback);
    }

    const gdx::FileHandle file = defaultMultiplayerFolder().child(saveFileName);
    file.parent().mkdirs();
    try {
        utils::debug("Saving GameInfoPreview %s to %s", preview.gameId, file.path());
        file.writeString(json::json().toJson(preview), false, "UTF-8");
        if (onException) {
            onException(nullptr);
        }
    } catch (...) {
        if (onException) {
            onException(std::current_exception());
        } else {
            throw;
        }
    }
    return file;
}

void MultiplayerFiles::putSavedGameLocked(const gdx::FileHandle& key,
                                          std::shared_ptr<MultiplayerGamePreview> value) {
    const auto it = savedGamesIndex_.find(key);
    if (it != savedGamesIndex_.end()) {
        it->second->second = std::move(value);
        return;
    }
    savedGamesEntries_.emplace_back(key, std::move(value));
    savedGamesIndex_[key] = std::prev(savedGamesEntries_.end());
}

bool MultiplayerFiles::eraseSavedGameLocked(const gdx::FileHandle& key) {
    const auto it = savedGamesIndex_.find(key);
    if (it == savedGamesIndex_.end()) {
        return false;
    }
    savedGamesEntries_.erase(it->second);
    savedGamesIndex_.erase(it);
    return true;
}

void MultiplayerFiles::updateSavesFromFiles() {
    const std::vector<gdx::FileHandle> saves = listMultiplayerSavesImpl();
    const std::unordered_set<gdx::FileHandle, FileHandleHash, FileHandleEqual> saveSet(
        saves.begin(), saves.end());

    std::vector<gdx::FileHandle> removedSaves;
    std::vector<gdx::FileHandle> newSaves;
    {
        std::lock_guard<std::recursive_mutex> lock(savedGamesMutex_);
        for (const auto& [handle, _] : savedGamesEntries_) {
            if (saveSet.find(handle) == saveSet.end()) {
                removedSaves.push_back(handle);
            }
        }
        for (const gdx::FileHandle& handle : saves) {
            if (savedGamesIndex_.find(handle) == savedGamesIndex_.end()) {
                newSaves.push_back(handle);
            }
        }
    }

    for (const gdx::FileHandle& saveFile : removedSaves) {
        deleteGame(saveFile);
    }
    for (const gdx::FileHandle& saveFile : newSaves) {
        addGame(saveFile);
    }
}

void MultiplayerFiles::deleteGame(const MultiplayerGamePreview& multiplayerGamePreview) {
    deleteGame(multiplayerGamePreview.fileHandle);
}

void MultiplayerFiles::deleteGame(
    const std::shared_ptr<MultiplayerGamePreview>& multiplayerGamePreview) {
    if (multiplayerGamePreview) {
        deleteGame(multiplayerGamePreview->fileHandle);
    }
}

void MultiplayerFiles::deleteGame(const gdx::FileHandle& fileHandle) {
    deleteSaveImpl(fileHandle);

    std::lock_guard<std::recursive_mutex> lock(savedGamesMutex_);
    const auto it = savedGamesIndex_.find(fileHandle);
    if (it == savedGamesIndex_.end()) {
        return;
    }
    const std::shared_ptr<MultiplayerGamePreview> game = it->second->second;
    utils::debug("Deleting game %s with id %s",
                 fileHandle.name(),
                 (game && game->preview.has_value()) ? game->preview->gameId : std::string("null"));
    eraseSavedGameLocked(fileHandle);
}

void MultiplayerFiles::addGame(const GameInfo& newGame) {
    const GameInfoPreview newGamePreview = newGame.asPreview();
    addGame(newGamePreview, newGamePreview.gameId);
}

void MultiplayerFiles::addGame(const GameInfoPreview& preview, const std::string& saveFileName) {
    const gdx::FileHandle fileHandle = savePreviewImpl(preview, saveFileName, {});
    addGame(fileHandle, preview);
}

void MultiplayerFiles::addGame(const gdx::FileHandle& fileHandle,
                               const std::optional<GameInfoPreview>& preview) {
    utils::debug("Adding game %s", fileHandle.name());
    const std::optional<gdx::Instant> initialUpdate =
        preview.has_value() ? std::optional<gdx::Instant>(std::chrono::system_clock::now())
                            : std::nullopt;
    auto game = std::make_shared<MultiplayerGamePreview>(fileHandle, preview, initialUpdate);
    std::lock_guard<std::recursive_mutex> lock(savedGamesMutex_);
    putSavedGameLocked(fileHandle, std::move(game));
}

std::shared_ptr<MultiplayerGamePreview> MultiplayerFiles::getGameByName(
    const std::string& name) const {
    std::lock_guard<std::recursive_mutex> lock(savedGamesMutex_);
    for (const auto& [_, game] : savedGamesEntries_) {
        if (game && game->name == name) {
            return game;
        }
    }
    return nullptr;
}

std::shared_ptr<MultiplayerGamePreview> MultiplayerFiles::getGameByGameId(
    const std::string& gameId) const {
    std::lock_guard<std::recursive_mutex> lock(savedGamesMutex_);
    for (const auto& [_, game] : savedGamesEntries_) {
        if (game && game->preview.has_value() && game->preview->gameId == gameId) {
            return game;
        }
    }
    return nullptr;
}

void MultiplayerFiles::changeGameName(
    MultiplayerGamePreview& game,
    const std::string& newName,
    const std::function<void(std::exception_ptr)>& onException) {
    utils::debug("Changing name of game %s to %s", game.name, newName);
    if (!game.preview.has_value()) {
        if (game.error) {
            std::rethrow_exception(game.error);
        }
        throw std::runtime_error("Multiplayer game preview is missing");
    }
    const GameInfoPreview oldPreview = *game.preview;
    const gdx::Instant oldLastUpdate = game.getLastUpdate();
    const std::string oldName = game.name;
    const gdx::FileHandle oldFileHandle = game.fileHandle;

    const gdx::FileHandle newFileHandle = savePreviewImpl(oldPreview, newName, onException);
    auto newGame = std::make_shared<MultiplayerGamePreview>(newFileHandle, oldPreview, oldLastUpdate);
    const bool sameFile = FileHandleEqual{}(newFileHandle, oldFileHandle);

    {
        std::lock_guard<std::recursive_mutex> lock(savedGamesMutex_);
        if (!sameFile) {
            eraseSavedGameLocked(oldFileHandle);
        }
        putSavedGameLocked(newFileHandle, std::move(newGame));
    }

    if (!sameFile) {
        deleteSaveImpl(oldFileHandle);
    }
    event::EventBus::send(MultiplayerGameNameChanged(oldName, newName));
}

void MultiplayerFiles::changeGameName(
    const std::shared_ptr<MultiplayerGamePreview>& game,
    const std::string& newName,
    const std::function<void(std::exception_ptr)>& onException) {
    if (!game) {
        throw std::invalid_argument("MultiplayerFiles::changeGameName called with null game");
    }
    changeGameName(*game, newName, onException);
}

std::vector<std::shared_ptr<MultiplayerGamePreview>> MultiplayerFiles::snapshotSavedGames() const {
    std::lock_guard<std::recursive_mutex> lock(savedGamesMutex_);
    std::vector<std::shared_ptr<MultiplayerGamePreview>> result;
    result.reserve(savedGamesEntries_.size());
    for (const auto& [_, game] : savedGamesEntries_) {
        result.push_back(game);
    }
    return result;
}

std::size_t MultiplayerFiles::savedGameCount() const {
    std::lock_guard<std::recursive_mutex> lock(savedGamesMutex_);
    return savedGamesEntries_.size();
}

void MultiplayerFiles::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(filesHooksMutex());
    filesHooksSlot() = std::move(hooks);
}

MultiplayerFiles::RuntimeHooks MultiplayerFiles::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(filesHooksMutex());
    return filesHooksSlot();
}

void MultiplayerFiles::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(filesHooksMutex());
    filesHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::multiplayer
