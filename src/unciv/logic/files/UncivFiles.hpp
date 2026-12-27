#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Gdx.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/Versioning.hpp"
#include "unciv/logic/files/PlatformSaverLoader.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <exception>
#include <fstream>
#include <functional>
#include <istream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::ui::screens::modmanager {
class ModUIData;
} // namespace unciv::ui::screens::modmanager

namespace unciv::logic::files {

inline constexpr const char* SAVE_FILES_FOLDER = "SaveFiles";
inline constexpr const char* MULTIPLAYER_FILES_FOLDER = "MultiplayerGames";
inline constexpr const char* AUTOSAVE_FILE_NAME = "Autosave";
inline constexpr const char* TEMP_FILE_EXTENSION = "tmp";
inline constexpr const char* SETTINGS_FILE_NAME = "GameSettings.json";
inline constexpr const char* MOD_LIST_CACHE_FILE_NAME = "ModListCache.json";
inline constexpr const char* EXCLUDED_MOD_AUTHORS_FILE_NAME = "ExcludedModAuthors.txt";

class UncivFiles;

/**
 * Exception thrown when attempting to load a GameInfo save created with an incompatible version.
 *
 * Mirrors `com.unciv.logic.files.IncompatibleGameInfoVersionException` 1:1.
 */
class IncompatibleGameInfoVersionException : public UncivShowableException,
                                             public HasGameInfoSerializationVersion {
public:
    CompatibilityVersion version;

    explicit IncompatibleGameInfoVersionException(CompatibilityVersion compatVersion,
                                                  std::exception_ptr cause = nullptr);
    ~IncompatibleGameInfoVersionException() noexcept override = default;

    const CompatibilityVersion& getVersion() const override { return version; }
};

/**
 * Manages asynchronous autosaving, atomic temp-file replacement, numbered autosave rotation,
 * and fallback loading of the most recent autosave.
 *
 * Mirrors `com.unciv.logic.files.Autosaves` 1:1.
 */
class Autosaves {
public:
    UncivFiles* files = nullptr;

    explicit Autosaves(UncivFiles* owner = nullptr) noexcept : files(owner) {}
    Autosaves(const Autosaves& other);
    Autosaves& operator=(const Autosaves& other);
    Autosaves(Autosaves&& other) noexcept;
    Autosaves& operator=(Autosaves&& other) noexcept;
    ~Autosaves() = default;

    /** Thread-safe accessors for the latest autosave Job (`@Volatile var autoSaveJob: Job?`). */
    utils::Job getAutoSaveJob() const;
    void setAutoSaveJob(const utils::Job& job);

    /**
     * Auto-saves a cloned snapshot of [gameInfo] on a background thread.
     */
    utils::Job requestAutoSave(const GameInfo& gameInfo, bool nextTurn = false);

    /**
     * On a background thread, auto-saves [gameInfo] directly without cloning.
     * Only use with GameInfo instances guaranteed not to be mutated while saving.
     */
    utils::Job requestAutoSaveUnCloned(std::shared_ptr<GameInfo> gameInfo, bool nextTurn = false);

    /** Convenience overload for callers holding a raw `GameInfo&` reference. */
    utils::Job requestAutoSaveUnCloned(GameInfo& gameInfo, bool nextTurn = false);

    /** Synchronous, blocking variant of [requestAutoSave] for Dev Console use only. */
    void autoSaveForDevConsole(GameInfo& gameInfo);

    /** Loads the primary `Autosave` file, falling back to the newest timestamped `Autosave-*`. */
    GameInfo loadLatestAutosave() const;

    /** Returns true if the primary `Autosave` file exists. */
    bool autosaveExists() const;

private:
    void autoSave(GameInfo& gameInfo, bool nextTurn, const utils::Job& job) const;
    void purgeOldAutosaves(int maxAutosavesStored) const;

    mutable std::mutex jobMutex_;
    utils::Job autoSaveJob_;
};

/**
 * Central filesystem manager for Unciv save files, multiplayer previews, settings, scenarios,
 * mod caches, and platform custom-location save/load hooks.
 *
 * Mirrors `com.unciv.logic.files.UncivFiles` 1:1.
 */
class UncivFiles {
public:
    using SaveCompletionCallback = std::function<void(std::exception_ptr)>;
    using TextFieldFilter = std::function<bool(const gdx::TextField&, char)>;

    /** If set, directory storing local files (mods, saves, maps, settings, etc.). */
    std::optional<std::string> customDataDirectory;

    Autosaves autosaves;

    explicit UncivFiles(const gdx::Files& files = gdx::Gdx::files(),
                        std::optional<std::string> customDataDir = std::nullopt);
    UncivFiles(const UncivFiles& other);
    UncivFiles& operator=(const UncivFiles& other);
    UncivFiles(UncivFiles&& other) noexcept;
    UncivFiles& operator=(UncivFiles&& other) noexcept;
    ~UncivFiles() = default;

    //region Helpers

    gdx::FileHandle getLocalFile(const std::string& fileName) const;
    gdx::FileHandle getModsFolder() const { return getLocalFile("mods"); }
    gdx::FileHandle getModFolder(const std::string& modName) const {
        return getModsFolder().child(modName);
    }

    /** The folder that holds mutable game data (mods, maps, save files, etc.). */
    gdx::FileHandle getDataFolder() const { return getLocalFile(""); }

    gdx::FileHandle getSave(const std::string& gameName) const;
    gdx::FileHandle getMultiplayerSave(const std::string& gameName) const;

    /**
     * Opens a UTF-8 output stream for [path], throwing `std::runtime_error` if [path] is a directory.
     */
    std::ofstream fileWriter(const std::string& path, bool append = false) const;

    gdx::FileHandle pathToFileHandle(const std::string& path) const;

    std::vector<gdx::FileHandle> getMultiplayerSaves() const;
    std::vector<gdx::FileHandle> getSaves(bool autoSaves = true) const;

    bool deleteSave(const std::string& gameName) const;
    bool deleteSave(const gdx::FileHandle& file) const;

    //endregion

    //region Saving

    static void rethrowIfNotNull(std::exception_ptr ex);

    gdx::FileHandle saveGame(
        GameInfo& game,
        const std::string& gameName,
        SaveCompletionCallback saveCompletionCallback = &UncivFiles::rethrowIfNotNull) const;

    void saveGame(
        GameInfo& game,
        const gdx::FileHandle& file,
        SaveCompletionCallback saveCompletionCallback = &UncivFiles::rethrowIfNotNull) const;

    gdx::FileHandle saveMultiplayerGamePreview(
        const GameInfoPreview& game,
        const std::string& gameName,
        SaveCompletionCallback saveCompletionCallback = &UncivFiles::rethrowIfNotNull) const;

    void saveMultiplayerGamePreview(
        const GameInfoPreview& game,
        const gdx::FileHandle& file,
        SaveCompletionCallback saveCompletionCallback = &UncivFiles::rethrowIfNotNull) const;

    void saveGameToCustomLocation(GameInfo& game,
                                  const std::string& gameName,
                                  std::function<void()> onSaved,
                                  std::function<void(std::exception_ptr)> onError) const;

    //endregion

    //region Loading

    GameInfo loadGameByName(const std::string& gameName) const;
    GameInfo loadGameFromFile(const gdx::FileHandle& gameFile) const;
    GameInfoPreview loadGamePreviewFromFile(const gdx::FileHandle& gameFile) const;

    void loadGameFromCustomLocation(std::function<void(GameInfo)> onLoaded,
                                    std::function<void(std::exception_ptr)> onError) const;

    //endregion

    //region Settings

    models::metadata::GameSettings getGeneralSettings() const;
    void setGeneralSettings(const models::metadata::GameSettings& gameSettings) const;

    //endregion

    //region Scenarios

    std::vector<std::pair<gdx::FileHandle, const models::ruleset::Ruleset*>>
    getScenarioFiles() const;

    //endregion

    //region Mod caching

    template <typename ModUIDataT = ui::screens::modmanager::ModUIData>
    void saveModCache(const std::vector<ModUIDataT>& modDataList) const {
        const gdx::FileHandle file = getLocalFile(MOD_LIST_CACHE_FILE_NAME);
        try {
            file.writeString(unciv::json::json().toJson(modDataList), false, "UTF-8");
        } catch (const std::exception& ex) {
            utils::Log::error("Error saving mod cache", ex);
        }
    }

    template <typename ModUIDataT = ui::screens::modmanager::ModUIData>
    std::vector<ModUIDataT> loadModCache() const {
        const gdx::FileHandle file = getLocalFile(MOD_LIST_CACHE_FILE_NAME);
        if (!file.exists()) {
            return {};
        }
        try {
            return unciv::json::json().fromJsonFile<std::vector<ModUIDataT>>(file);
        } catch (const std::exception& ex) {
            utils::Log::error("Error loading mod cache", ex);
            return {};
        }
    }

    /** Raw JSON mod cache helpers usable without the complete `ModUIData` UI definition. */
    void saveModCacheRaw(const nlohmann::json& modDataList) const;
    nlohmann::json loadModCacheRaw() const;

    std::vector<std::string> loadExcludedModAuthors() const;

    //endregion

    //region Companion statics

    static bool saveZipped;

    /**
     * If `gdx::Files::getExternalStoragePath` should be preferred for this platform,
     * otherwise uses `gdx::Files::getLocalStoragePath`.
     */
    static bool preferExternalStorage;

    /** Platform-dependent saver-loader to custom system locations. */
    static std::shared_ptr<PlatformSaverLoader> saverLoader;

    /** Specialized function to access settings before Gdx is initialized. */
    static models::metadata::GameSettings getSettingsForPlatformLaunchers(
        const std::string& baseDirectory);

    /**
     * Deserializes a [GameInfo] from a plain or gzip+base64 save string.
     * @throws IncompatibleGameInfoVersionException if created by an incompatible version.
     */
    static GameInfo gameInfoFromString(const std::string& gameData);

    /**
     * Streams an input stream into a [GameInfo] via [openInput], calling [openInput] a second
     * time on failure to extract only the compatibility version.
     * @throws IncompatibleGameInfoVersionException if created by an incompatible version.
     */
    static GameInfo gameInfoFromStream(
        const std::function<std::unique_ptr<std::istream>()>& openInput);

    /** Returns serialized [game], optionally gzipped ([forceZip] overrides [saveZipped]). */
    static std::string gameInfoToString(GameInfo& game,
                                        std::optional<bool> forceZip = std::nullopt,
                                        bool updateChecksum = false);

    /** Returns gzipped serialization of preview [game]. */
    static std::string gameInfoToString(const GameInfoPreview& game);

    /**
     * Disallows Unix/Windows path separators and ':' (NTFS alternate streams) in filename input.
     */
    static TextFieldFilter fileNameTextFieldFilter();

    /**
     * Determines whether a base file name (not a path) is acceptable:
     * non-empty and without leading or trailing spaces.
     */
    static bool isValidFileName(std::string_view fileName) noexcept;

    /** Wires `UncivFiles` callbacks into `UncivGame::RuntimeHooks`. */
    static void registerRuntimeHooks();

    //endregion

private:
    const gdx::Files& activeFiles() const noexcept;
    bool isExternalStorageAvailable() const noexcept;
    gdx::FileHandle getSave(const std::string& saveFolder, const std::string& gameName) const;
    std::vector<gdx::FileHandle> getSaves(const std::string& saveFolder) const;
    gdx::FileHandle getGeneralSettingsFile() const;
    static unciv::json::SerializationException emptyFile(const gdx::FileHandle& gameFile);

    static constexpr const char* kScenarioFolder = "scenarios";

    bool useGlobalGdxFiles_ = true;
    gdx::Files filesSnapshot_;
};

} // namespace unciv::logic::files
