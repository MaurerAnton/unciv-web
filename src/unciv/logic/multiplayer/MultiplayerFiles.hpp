#pragma once

#include "gdx/FilesAndNet.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/multiplayer/MultiplayerGamePreview.hpp"

#include <cstddef>
#include <exception>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::logic::multiplayer {

/**
 * Manages locally stored multiplayer game preview files.
 *
 * Mirrors `com.unciv.logic.multiplayer.MultiplayerFiles` 1:1.
 */
class MultiplayerFiles {
public:
    /**
     * Runtime hooks decoupling `MultiplayerFiles` from not-yet-translated `UncivFiles`.
     * Complete cross-platform fallbacks backed by `Gdx::files()` are used when unset.
     */
    struct RuntimeHooks {
        /** Mirrors `files.getMultiplayerSaves()`. */
        std::function<std::vector<gdx::FileHandle>()> getMultiplayerSaves;

        /** Mirrors `files.deleteSave(fileHandle)`. */
        std::function<bool(const gdx::FileHandle& fileHandle)> deleteSave;

        /** Mirrors `files.saveMultiplayerGamePreview(preview, saveFileName, onException)`. */
        std::function<gdx::FileHandle(
            const GameInfoPreview& preview,
            const std::string& saveFileName,
            const std::function<void(std::exception_ptr)>& onException)>
            saveMultiplayerGamePreview;
    };

    MultiplayerFiles() = default;
    MultiplayerFiles(const MultiplayerFiles&) = delete;
    MultiplayerFiles& operator=(const MultiplayerFiles&) = delete;

    /** Synchronizes the in-memory `savedGames` cache with files currently on disk. */
    void updateSavesFromFiles();

    /** Deletes the game from local disk; does not delete it remotely. */
    void deleteGame(const MultiplayerGamePreview& multiplayerGamePreview);
    void deleteGame(const std::shared_ptr<MultiplayerGamePreview>& multiplayerGamePreview);

    /** Adds a new game preview derived from [newGame] under `newGame.gameId`. */
    void addGame(const GameInfo& newGame);

    /** Saves [preview] under [saveFileName] and adds it to the in-memory cache. */
    void addGame(const GameInfoPreview& preview, const std::string& saveFileName);

    std::shared_ptr<MultiplayerGamePreview> getGameByName(const std::string& name) const;
    std::shared_ptr<MultiplayerGamePreview> getGameByGameId(const std::string& gameId) const;

    /**
     * Renames [game] locally to [newName], deletes the old save file, updates `savedGames`,
     * and fires `MultiplayerGameNameChanged` on `EventBus`.
     */
    void changeGameName(MultiplayerGamePreview& game,
                        const std::string& newName,
                        const std::function<void(std::exception_ptr)>& onException = {});
    void changeGameName(const std::shared_ptr<MultiplayerGamePreview>& game,
                        const std::string& newName,
                        const std::function<void(std::exception_ptr)>& onException = {});

    /** Returns an immutable point-in-time snapshot of all tracked `MultiplayerGamePreview` items. */
    std::vector<std::shared_ptr<MultiplayerGamePreview>> snapshotSavedGames() const;

    /** Returns the number of currently tracked multiplayer saves. */
    std::size_t savedGameCount() const;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    using Entry = std::pair<gdx::FileHandle, std::shared_ptr<MultiplayerGamePreview>>;
    using EntryList = std::list<Entry>;
    using EntryMap =
        std::unordered_map<gdx::FileHandle, EntryList::iterator, FileHandleHash, FileHandleEqual>;

    void deleteGame(const gdx::FileHandle& fileHandle);
    void addGame(const gdx::FileHandle& fileHandle,
                 const std::optional<GameInfoPreview>& preview = std::nullopt);

    void putSavedGameLocked(const gdx::FileHandle& key,
                            std::shared_ptr<MultiplayerGamePreview> value);
    bool eraseSavedGameLocked(const gdx::FileHandle& key);

    static gdx::FileHandle defaultMultiplayerFolder();
    static std::vector<gdx::FileHandle> listMultiplayerSavesImpl();
    static bool deleteSaveImpl(const gdx::FileHandle& fileHandle);
    static gdx::FileHandle savePreviewImpl(
        const GameInfoPreview& preview,
        const std::string& saveFileName,
        const std::function<void(std::exception_ptr)>& onException);

    mutable std::recursive_mutex savedGamesMutex_;
    EntryList savedGamesEntries_;
    EntryMap savedGamesIndex_;
};

} // namespace unciv::logic::multiplayer
