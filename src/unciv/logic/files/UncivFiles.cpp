#include "unciv/logic/files/UncivFiles.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/BackwardCompatibility.hpp"
#include "unciv/logic/files/FileConversions.hpp"
#include "unciv/logic/files/FileHandleExtensions.hpp"
#include "unciv/models/metadata/GameSettingsMigrations.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/utils/PlatformSpecific.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <new>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace unciv::logic::files {

namespace {

std::string canonicalOrAbsolutePath(const gdx::FileHandle& handle) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path absPath = fs::absolute(handle.resolvedPath(), ec);
    if (ec) {
        return handle.path();
    }
    const fs::path weakCanon = fs::weakly_canonical(absPath, ec);
    return ec ? absPath.generic_string() : weakCanon.generic_string();
}

std::string randomHex64() {
    const std::uint64_t bits = static_cast<std::uint64_t>(gdx::Random::Default().nextLong());
    std::ostringstream oss;
    oss << std::hex << bits;
    return oss.str();
}

std::string joinFilePaths(const std::vector<gdx::FileHandle>& handles) {
    std::vector<std::string> paths;
    paths.reserve(handles.size());
    for (const auto& h : handles) {
        paths.push_back(h.path());
    }
    return gdx::str::join(paths, ", ", "[", "]");
}

} // namespace

// ============================================================================
// IncompatibleGameInfoVersionException
// ============================================================================

IncompatibleGameInfoVersionException::IncompatibleGameInfoVersionException(
    CompatibilityVersion compatVersion,
    std::exception_ptr cause)
    : UncivShowableException(
          "The save was created with an incompatible version of Unciv: [" +
              compatVersion.createdWith.toNiceString() +
              "]. Please update Unciv to this version or later and try again.",
          std::move(cause)),
      version(std::move(compatVersion)) {}

// ============================================================================
// Autosaves
// ============================================================================

Autosaves::Autosaves(const Autosaves& other) : files(other.files) {
    std::lock_guard<std::mutex> lock(other.jobMutex_);
    autoSaveJob_ = other.autoSaveJob_;
}

Autosaves& Autosaves::operator=(const Autosaves& other) {
    if (this == &other) return *this;
    files = other.files;
    utils::Job copied;
    {
        std::lock_guard<std::mutex> lock(other.jobMutex_);
        copied = other.autoSaveJob_;
    }
    std::lock_guard<std::mutex> selfLock(jobMutex_);
    autoSaveJob_ = std::move(copied);
    return *this;
}

Autosaves::Autosaves(Autosaves&& other) noexcept : files(other.files) {
    std::lock_guard<std::mutex> lock(other.jobMutex_);
    autoSaveJob_ = std::move(other.autoSaveJob_);
}

Autosaves& Autosaves::operator=(Autosaves&& other) noexcept {
    if (this == &other) return *this;
    files = other.files;
    utils::Job moved;
    {
        std::lock_guard<std::mutex> lock(other.jobMutex_);
        moved = std::move(other.autoSaveJob_);
    }
    std::lock_guard<std::mutex> selfLock(jobMutex_);
    autoSaveJob_ = std::move(moved);
    return *this;
}

utils::Job Autosaves::getAutoSaveJob() const {
    std::lock_guard<std::mutex> lock(jobMutex_);
    return autoSaveJob_;
}

void Autosaves::setAutoSaveJob(const utils::Job& job) {
    std::lock_guard<std::mutex> lock(jobMutex_);
    autoSaveJob_ = job;
}

utils::Job Autosaves::requestAutoSave(const GameInfo& gameInfo, bool nextTurn) {
    // Saving large games takes a noticeable amount of time while the player continues playing.
    // Cloning the game state avoids concurrent modification while serializing on a background thread.
    return requestAutoSaveUnCloned(gameInfo.cloneShared(), nextTurn);
}

utils::Job Autosaves::requestAutoSaveUnCloned(std::shared_ptr<GameInfo> gameInfo, bool nextTurn) {
    {
        std::lock_guard<std::mutex> lock(jobMutex_);
        if (autoSaveJob_.isValid()) {
            autoSaveJob_.cancel();
        }
    }
    const utils::Job job = utils::Concurrency::run(
        std::optional<std::string_view>("autoSaveUnCloned"),
        [this, gameInfo = std::move(gameInfo), nextTurn](utils::CoroutineScope& scope) {
            if (!gameInfo) return;
            autoSave(*gameInfo, nextTurn, scope.coroutineContext().job());
        });
    setAutoSaveJob(job);
    return job;
}

utils::Job Autosaves::requestAutoSaveUnCloned(GameInfo& gameInfo, bool nextTurn) {
    {
        std::lock_guard<std::mutex> lock(jobMutex_);
        if (autoSaveJob_.isValid()) {
            autoSaveJob_.cancel();
        }
    }
    GameInfo* gamePtr = &gameInfo;
    const utils::Job job = utils::Concurrency::run(
        std::optional<std::string_view>("autoSaveUnCloned"),
        [this, gamePtr, nextTurn](utils::CoroutineScope& scope) {
            if (gamePtr == nullptr) return;
            autoSave(*gamePtr, nextTurn, scope.coroutineContext().job());
        });
    setAutoSaveJob(job);
    return job;
}

void Autosaves::autoSaveForDevConsole(GameInfo& gameInfo) {
    GameInfo* gamePtr = &gameInfo;
    utils::Concurrency::runBlocking([this, gamePtr](utils::CoroutineScope& scope) {
        if (gamePtr == nullptr) return;
        autoSave(*gamePtr, false, scope.coroutineContext().job());
    });
}

void Autosaves::autoSave(GameInfo& gameInfo, bool nextTurn, const utils::Job& job) const {
    if (files == nullptr) {
        throw std::logic_error("Autosaves has no associated UncivFiles instance");
    }

    // Write to a unique temp file first and move it over Autosave when complete,
    // so an interrupted save cannot leave a truncated Autosave behind.
    const gdx::FileHandle autosaveFile = files->getSave(AUTOSAVE_FILE_NAME);
    const gdx::FileHandle tempFile = autosaveFile.sibling(
        std::string(AUTOSAVE_FILE_NAME) + "-" + randomHex64() + "." + TEMP_FILE_EXTENSION);

    struct TempFileCleanupGuard {
        const gdx::FileHandle& handle;
        ~TempFileCleanupGuard() {
            if (handle.exists()) {
                handle.deleteFile();
            }
        }
    } cleanupGuard{tempFile};

    try {
        files->saveGame(gameInfo, tempFile);
        if (job.isValid()) {
            job.ensureActive();
        }
        renameOrMove(tempFile, autosaveFile);
    } catch (const std::bad_alloc& oom) {
        utils::Log::error("Ran out of memory during autosave", oom);
        return;
    }

    if (!nextTurn) {
        return;
    }
    if (job.isValid()) {
        job.ensureActive();
    }

    // Keep numbered auto-saves for the last `settings.maxAutosavesStored` turns.
    const gdx::FileHandle newAutosaveFile =
        files->pathToFileHandle(SAVE_FILES_FOLDER)
            .child(std::string(AUTOSAVE_FILE_NAME) + "-" + gameInfo.currentPlayer + "-" +
                   std::to_string(gameInfo.turns));
    files->getSave(AUTOSAVE_FILE_NAME).copyTo(newAutosaveFile);

    const models::metadata::GameSettings settings = files->getGeneralSettings();
    purgeOldAutosaves(settings.maxAutosavesStored);
}

void Autosaves::purgeOldAutosaves(int maxAutosavesStored) const {
    if (files == nullptr) return;

    const std::string tempPrefix = std::string(AUTOSAVE_FILE_NAME) + "-";
    const std::int64_t nowMs = gdx::currentTimeMillis();

    // Delete stale leftovers of interrupted autosaves (older than 60s so active saves are untouched).
    for (const auto& entry : files->getSave(AUTOSAVE_FILE_NAME).parent().list()) {
        if (entry.extension() == TEMP_FILE_EXTENSION &&
            gdx::str::startsWith(entry.name(), tempPrefix) &&
            (nowMs - entry.lastModified()) > 60000LL) {
            entry.deleteFile();
        }
    }

    // Keep `maxAutosavesStored` numbered files PLUS the un-numbered Autosave file (#12790).
    std::vector<gdx::FileHandle> autoSaves;
    for (const auto& save : files->getSaves(true)) {
        if (gdx::str::startsWith(save.name(), AUTOSAVE_FILE_NAME)) {
            autoSaves.push_back(save);
        }
    }

    std::sort(autoSaves.begin(), autoSaves.end(),
              [](const gdx::FileHandle& a, const gdx::FileHandle& b) {
                  return a.lastModified() > b.lastModified(); // youngest first
              });

    const std::size_t keepCount =
        maxAutosavesStored >= 0 ? static_cast<std::size_t>(maxAutosavesStored) + 1U : 0U;
    if (autoSaves.size() <= keepCount) {
        return;
    }

    std::vector<gdx::FileHandle> oldAutoSaves(
        autoSaves.begin() + static_cast<std::ptrdiff_t>(keepCount), autoSaves.end());
    // Delete oldest first so partial failures still remove the stalest files first.
    std::reverse(oldAutoSaves.begin(), oldAutoSaves.end());
    for (const auto& file : oldAutoSaves) {
        files->deleteSave(file);
    }
}

GameInfo Autosaves::loadLatestAutosave() const {
    if (files == nullptr) {
        throw std::logic_error("Autosaves has no associated UncivFiles instance");
    }
    try {
        return files->loadGameByName(AUTOSAVE_FILE_NAME);
    } catch (...) {
        // Fallback: load the most recently modified numbered autosave.
        const auto allSaves = files->getSaves(true);
        std::optional<gdx::FileHandle> newest;
        std::int64_t newestModified = -1;
        for (const auto& save : allSaves) {
            const std::string fileName = save.name();
            if (fileName != AUTOSAVE_FILE_NAME &&
                gdx::str::startsWith(fileName, AUTOSAVE_FILE_NAME)) {
                const std::int64_t lm = save.lastModified();
                if (!newest.has_value() || lm > newestModified) {
                    newest = save;
                    newestModified = lm;
                }
            }
        }
        if (!newest.has_value()) {
            throw std::out_of_range("No autosave files found");
        }
        return files->loadGameFromFile(*newest);
    }
}

bool Autosaves::autosaveExists() const {
    return files != nullptr && files->getSave(AUTOSAVE_FILE_NAME).exists();
}

// ============================================================================
// UncivFiles static members
// ============================================================================

bool UncivFiles::saveZipped = false;
bool UncivFiles::preferExternalStorage = false;
std::shared_ptr<PlatformSaverLoader> UncivFiles::saverLoader = PlatformSaverLoader::None();

// ============================================================================
// UncivFiles construction & copy/move
// ============================================================================

UncivFiles::UncivFiles(const gdx::Files& files, std::optional<std::string> customDataDir)
    : customDataDirectory(std::move(customDataDir)),
      autosaves(this),
      useGlobalGdxFiles_(&files == &gdx::Gdx::files()),
      filesSnapshot_(files) {
    utils::debug("Creating UncivFiles, localStoragePath: %s, externalStoragePath: %s",
                 activeFiles().getLocalStoragePath(),
                 activeFiles().getExternalStoragePath());
}

UncivFiles::UncivFiles(const UncivFiles& other)
    : customDataDirectory(other.customDataDirectory),
      autosaves(other.autosaves),
      useGlobalGdxFiles_(other.useGlobalGdxFiles_),
      filesSnapshot_(other.filesSnapshot_) {
    autosaves.files = this;
}

UncivFiles& UncivFiles::operator=(const UncivFiles& other) {
    if (this == &other) return *this;
    customDataDirectory = other.customDataDirectory;
    autosaves = other.autosaves;
    autosaves.files = this;
    useGlobalGdxFiles_ = other.useGlobalGdxFiles_;
    filesSnapshot_ = other.filesSnapshot_;
    return *this;
}

UncivFiles::UncivFiles(UncivFiles&& other) noexcept
    : customDataDirectory(std::move(other.customDataDirectory)),
      autosaves(std::move(other.autosaves)),
      useGlobalGdxFiles_(other.useGlobalGdxFiles_),
      filesSnapshot_(std::move(other.filesSnapshot_)) {
    autosaves.files = this;
}

UncivFiles& UncivFiles::operator=(UncivFiles&& other) noexcept {
    if (this == &other) return *this;
    customDataDirectory = std::move(other.customDataDirectory);
    autosaves = std::move(other.autosaves);
    autosaves.files = this;
    useGlobalGdxFiles_ = other.useGlobalGdxFiles_;
    filesSnapshot_ = std::move(other.filesSnapshot_);
    return *this;
}

const gdx::Files& UncivFiles::activeFiles() const noexcept {
    return useGlobalGdxFiles_ ? gdx::Gdx::files() : filesSnapshot_;
}

bool UncivFiles::isExternalStorageAvailable() const noexcept {
    return !activeFiles().getExternalStoragePath().empty();
}

// ============================================================================
// Helpers
// ============================================================================

gdx::FileHandle UncivFiles::getLocalFile(const std::string& fileName) const {
    if (!customDataDirectory.has_value()) {
        return activeFiles().local(fileName);
    }
    const gdx::FileHandle base = activeFiles().absolute(*customDataDirectory);
    return fileName.empty() ? base : base.child(fileName);
}

gdx::FileHandle UncivFiles::getSave(const std::string& gameName) const {
    return getSave(SAVE_FILES_FOLDER, gameName);
}

gdx::FileHandle UncivFiles::getMultiplayerSave(const std::string& gameName) const {
    return getSave(MULTIPLAYER_FILES_FOLDER, gameName);
}

gdx::FileHandle UncivFiles::getSave(const std::string& saveFolder,
                                    const std::string& gameName) const {
    utils::debug("Getting save %s from folder %s, preferExternal: %s",
                 gameName,
                 saveFolder,
                 preferExternalStorage,
                 activeFiles().getExternalStoragePath());

    const std::string location = saveFolder + "/" + gameName;
    const gdx::FileHandle localFile = getLocalFile(location);
    const std::optional<gdx::FileHandle> externalFile =
        isExternalStorageAvailable()
            ? std::optional<gdx::FileHandle>(activeFiles().external(location))
            : std::nullopt;

    gdx::FileHandle toReturn;
    if (externalFile.has_value() &&
        ((externalFile->exists() && !localFile.exists()) ||
         (preferExternalStorage && (externalFile->exists() || !localFile.exists())))) {
        if (externalFile->isDirectory()) {
            externalFile->deleteDirectory(); // fix for #13113
        }
        toReturn = *externalFile;
    } else {
        toReturn = localFile;
    }

    toReturn.parent().mkdirs();
    utils::debug("Save found: %s", toReturn.path());
    return toReturn;
}

std::ofstream UncivFiles::fileWriter(const std::string& path, bool append) const {
    const gdx::FileHandle file = pathToFileHandle(path);
    if (file.isDirectory()) {
        throw std::runtime_error("Cannot open file writer on directory: " + file.path());
    }
    file.parent().mkdirs();
    std::ofstream stream(file.resolvedPath(),
                         std::ios::binary | (append ? std::ios::app : std::ios::trunc));
    if (!stream) {
        throw std::runtime_error("Failed to open file for writing: " + file.path());
    }
    return stream;
}

gdx::FileHandle UncivFiles::pathToFileHandle(const std::string& path) const {
    if (preferExternalStorage && isExternalStorageAvailable()) {
        return activeFiles().external(path);
    }
    return getLocalFile(path);
}

std::vector<gdx::FileHandle> UncivFiles::getMultiplayerSaves() const {
    return getSaves(std::string(MULTIPLAYER_FILES_FOLDER));
}

std::vector<gdx::FileHandle> UncivFiles::getSaves(bool autoSaves) const {
    std::vector<gdx::FileHandle> saves = getSaves(std::string(SAVE_FILES_FOLDER));
    if (autoSaves) {
        return saves;
    }
    std::vector<gdx::FileHandle> filtered;
    filtered.reserve(saves.size());
    for (auto& save : saves) {
        if (!gdx::str::startsWith(save.name(), AUTOSAVE_FILE_NAME)) {
            filtered.push_back(std::move(save));
        }
    }
    return filtered;
}

std::vector<gdx::FileHandle> UncivFiles::getSaves(const std::string& saveFolder) const {
    utils::debug("Getting saves from folder %s, externalStoragePath: %s",
                 saveFolder,
                 activeFiles().getExternalStoragePath());

    const std::vector<gdx::FileHandle> localFiles = getLocalFile(saveFolder).list();

    std::vector<gdx::FileHandle> externalFiles;
    if (isExternalStorageAvailable() &&
        utils::PlatformSpecific::current().hasJavaFileAccess() &&
        canonicalOrAbsolutePath(getDataFolder()) !=
            canonicalOrAbsolutePath(activeFiles().external(""))) {
        externalFiles = activeFiles().external(saveFolder).list();
    }

    utils::debug("Local files: %s, external files: %s",
                 [&localFiles]() { return joinFilePaths(localFiles); },
                 [&externalFiles]() { return joinFilePaths(externalFiles); });

    std::vector<gdx::FileHandle> combined;
    combined.reserve(localFiles.size() + externalFiles.size());
    for (const auto& f : localFiles) {
        if (f.extension() != TEMP_FILE_EXTENSION) {
            combined.push_back(f);
        }
    }
    for (const auto& f : externalFiles) {
        if (f.extension() != TEMP_FILE_EXTENSION) {
            combined.push_back(f);
        }
    }
    return combined;
}

bool UncivFiles::deleteSave(const std::string& gameName) const {
    return deleteSave(getSave(gameName));
}

bool UncivFiles::deleteSave(const gdx::FileHandle& file) const {
    utils::debug("Deleting save %s", file.path());
    return file.deleteFile();
}

// ============================================================================
// Saving
// ============================================================================

void UncivFiles::rethrowIfNotNull(std::exception_ptr ex) {
    if (ex) {
        std::rethrow_exception(ex);
    }
}

gdx::FileHandle UncivFiles::saveGame(GameInfo& game,
                                     const std::string& gameName,
                                     SaveCompletionCallback saveCompletionCallback) const {
    const gdx::FileHandle file = getSave(gameName);
    saveGame(game, file, std::move(saveCompletionCallback));
    return file;
}

void UncivFiles::saveGame(GameInfo& game,
                          const gdx::FileHandle& file,
                          SaveCompletionCallback saveCompletionCallback) const {
    try {
        utils::debug("Saving GameInfo %s to %s", game.gameId, file.path());
        game.version = CompatibilityVersion::currentCompatibilityVersion();
        FileConversions::writeJson(file, game, saveZipped);
        if (saveCompletionCallback) {
            saveCompletionCallback(nullptr);
        }
    } catch (...) {
        if (saveCompletionCallback) {
            saveCompletionCallback(std::current_exception());
        }
    }
}

gdx::FileHandle UncivFiles::saveMultiplayerGamePreview(
    const GameInfoPreview& game,
    const std::string& gameName,
    SaveCompletionCallback saveCompletionCallback) const {
    const gdx::FileHandle file = getMultiplayerSave(gameName);
    saveMultiplayerGamePreview(game, file, std::move(saveCompletionCallback));
    return file;
}

void UncivFiles::saveMultiplayerGamePreview(const GameInfoPreview& game,
                                            const gdx::FileHandle& file,
                                            SaveCompletionCallback saveCompletionCallback) const {
    try {
        utils::debug("Saving GameInfoPreview %s to %s", game.gameId, file.path());
        file.writeString(unciv::json::json().toJson(game), false, "UTF-8");
        if (saveCompletionCallback) {
            saveCompletionCallback(nullptr);
        }
    } catch (...) {
        if (saveCompletionCallback) {
            saveCompletionCallback(std::current_exception());
        }
    }
}

void UncivFiles::saveGameToCustomLocation(GameInfo& game,
                                          const std::string& gameName,
                                          std::function<void()> onSaved,
                                          std::function<void(std::exception_ptr)> onError) const {
    const std::string saveLocation =
        game.customSaveLocation.has_value()
            ? *game.customSaveLocation
            : ((UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr)
                   ? UncivGame::current().files->getLocalFile(gameName).path()
                   : getLocalFile(gameName).path());

    try {
        const std::string data = gameInfoToString(game);
        utils::debug("Initiating UI to save GameInfo %s to custom location %s",
                     game.gameId,
                     saveLocation);
        GameInfo* gamePtr = &game;
        std::shared_ptr<PlatformSaverLoader> loader =
            saverLoader ? saverLoader : PlatformSaverLoader::None();
        loader->saveGame(
            data,
            saveZipped,
            saveLocation,
            [gamePtr, onSaved = std::move(onSaved)](const std::string& location) {
                gamePtr->customSaveLocation = location;
                utils::Concurrency::runOnGLThread([onSaved]() {
                    if (onSaved) onSaved();
                });
            },
            [onError](std::exception_ptr ex) {
                utils::Concurrency::runOnGLThread([onError, ex]() {
                    if (onError) onError(ex);
                });
            });
    } catch (...) {
        const std::exception_ptr ex = std::current_exception();
        utils::Concurrency::runOnGLThread([onError = std::move(onError), ex]() {
            if (onError) onError(ex);
        });
    }
}

// ============================================================================
// Loading
// ============================================================================

GameInfo UncivFiles::loadGameByName(const std::string& gameName) const {
    return loadGameFromFile(getSave(gameName));
}

GameInfo UncivFiles::loadGameFromFile(const gdx::FileHandle& gameFile) const {
    if (gameFile.length() == 0) {
        throw emptyFile(gameFile);
    }

    std::optional<GameInfo> gameInfoOpt;
    try {
        gameInfoOpt = FileConversions::readJson<GameInfo>(gameFile);
    } catch (const std::bad_alloc&) {
        throw UncivShowableException("Not enough memory on phone to load game!",
                                     std::current_exception());
    } catch (const std::exception& ex) {
        const std::exception_ptr originalEx = std::current_exception();
        utils::Log::error("Exception while deserializing GameInfo JSON", ex);
        auto onlyVersion = FileConversions::readJson<GameInfoSerializationVersion>(gameFile);
        if (!onlyVersion.has_value()) {
            throw UncivShowableException("The file data seems to be corrupted.", originalEx);
        }
        throw IncompatibleGameInfoVersionException(onlyVersion->version, originalEx);
    }

    if (!gameInfoOpt.has_value()) {
        throw UncivShowableException("The file data seems to be corrupted.");
    }

    GameInfo gameInfo = std::move(*gameInfoOpt);
    if (gameInfo.version > CompatibilityVersion::currentCompatibilityVersion()) {
        throw IncompatibleGameInfoVersionException(gameInfo.version);
    }
    gameInfo.setTransients();
    return gameInfo;
}

GameInfoPreview UncivFiles::loadGamePreviewFromFile(const gdx::FileHandle& gameFile) const {
    auto previewOpt = FileConversions::readJson<GameInfoPreview>(gameFile);
    if (!previewOpt.has_value()) {
        throw emptyFile(gameFile);
    }
    GameInfoPreview preview = std::move(*previewOpt);
    BackwardCompatibility::migrateCivID(preview);
    return preview;
}

unciv::json::SerializationException UncivFiles::emptyFile(const gdx::FileHandle& gameFile) {
    return unciv::json::SerializationException("The file for the game " + gameFile.name() +
                                               " is empty");
}

void UncivFiles::loadGameFromCustomLocation(
    std::function<void(GameInfo)> onLoaded,
    std::function<void(std::exception_ptr)> onError) const {
    std::shared_ptr<PlatformSaverLoader> loader =
        saverLoader ? saverLoader : PlatformSaverLoader::None();
    loader->loadGame(
        [onLoaded = std::move(onLoaded), onError](const std::string& data,
                                                  const std::string& location) {
            try {
                auto game = std::make_shared<GameInfo>(gameInfoFromString(data));
                game->customSaveLocation = location;
                utils::Concurrency::runOnGLThread([onLoaded, game]() {
                    if (onLoaded) onLoaded(std::move(*game));
                });
            } catch (...) {
                const std::exception_ptr ex = std::current_exception();
                utils::Concurrency::runOnGLThread([onError, ex]() {
                    if (onError) onError(ex);
                });
            }
        },
        [onError](std::exception_ptr ex) {
            utils::Concurrency::runOnGLThread([onError, ex]() {
                if (onError) onError(ex);
            });
        });
}

// ============================================================================
// Settings
// ============================================================================

gdx::FileHandle UncivFiles::getGeneralSettingsFile() const {
    if (UncivGame::isCurrentInitialized() && UncivGame::current().isConsoleMode) {
        return gdx::FileHandle(SETTINGS_FILE_NAME);
    }
    return getLocalFile(SETTINGS_FILE_NAME);
}

models::metadata::GameSettings UncivFiles::getGeneralSettings() const {
    const gdx::FileHandle settingsFile = getGeneralSettingsFile();
    std::optional<models::metadata::GameSettings> settings;
    if (settingsFile.exists()) {
        try {
            const nlohmann::json rawJson = unciv::json::json().parseFile(settingsFile);
            models::metadata::GameSettings loaded =
                unciv::json::json().fromJson<models::metadata::GameSettings>(rawJson);
            if (models::metadata::isMigrationNecessary(loaded)) {
                models::metadata::doMigrations(loaded, rawJson);
            }
            settings = std::move(loaded);
        } catch (const std::exception& ex) {
            utils::Log::error("Error reading settings file", ex);
        }
    }

    if (settings.has_value()) {
        return std::move(*settings);
    }
    models::metadata::GameSettings fresh;
    fresh.isFreshlyCreated = true;
    return fresh;
}

void UncivFiles::setGeneralSettings(const models::metadata::GameSettings& gameSettings) const {
    getGeneralSettingsFile().writeString(
        unciv::json::json().toJson(gameSettings), false, "UTF-8");
}

// ============================================================================
// Scenarios
// ============================================================================

std::vector<std::pair<gdx::FileHandle, const models::ruleset::Ruleset*>>
UncivFiles::getScenarioFiles() const {
    std::vector<std::pair<gdx::FileHandle, const models::ruleset::Ruleset*>> result;
    for (const auto& [modName, mod] : models::ruleset::RulesetCache::instance()) {
        (void)modName;
        if (!mod.folderLocation.has_value()) {
            continue;
        }
        const gdx::FileHandle scenarioDir = mod.folderLocation->child(kScenarioFolder);
        if (scenarioDir.exists()) {
            for (const auto& file : scenarioDir.list()) {
                result.emplace_back(file, &mod);
            }
        }
    }
    return result;
}

// ============================================================================
// Mod caching & excluded authors
// ============================================================================

void UncivFiles::saveModCacheRaw(const nlohmann::json& modDataList) const {
    const gdx::FileHandle file = getLocalFile(MOD_LIST_CACHE_FILE_NAME);
    try {
        file.writeString(unciv::json::json().toJson(modDataList), false, "UTF-8");
    } catch (const std::exception& ex) {
        utils::Log::error("Error saving mod cache", ex);
    }
}

nlohmann::json UncivFiles::loadModCacheRaw() const {
    const gdx::FileHandle file = getLocalFile(MOD_LIST_CACHE_FILE_NAME);
    if (!file.exists()) {
        return nlohmann::json::array();
    }
    try {
        return unciv::json::json().fromJsonFile(file);
    } catch (const std::exception& ex) {
        utils::Log::error("Error loading mod cache", ex);
        return nlohmann::json::array();
    }
}

std::vector<std::string> UncivFiles::loadExcludedModAuthors() const {
    const gdx::FileHandle internalFile = activeFiles().internal(EXCLUDED_MOD_AUTHORS_FILE_NAME);
    const gdx::FileHandle file =
        internalFile.exists() ? internalFile : getLocalFile(EXCLUDED_MOD_AUTHORS_FILE_NAME);
    if (!file.exists()) {
        return {};
    }
    try {
        return gdx::str::lines(file.readString("UTF-8"));
    } catch (const std::exception& ex) {
        utils::Log::error("Error loading mod author exclusion list", ex);
        return {};
    }
}

// ============================================================================
// Companion static functions
// ============================================================================

models::metadata::GameSettings UncivFiles::getSettingsForPlatformLaunchers(
    const std::string& baseDirectory) {
    const gdx::FileHandle file = gdx::FileHandle(baseDirectory).child(SETTINGS_FILE_NAME);
    if (file.exists()) {
        try {
            return unciv::json::json().fromJson<models::metadata::GameSettings>(file);
        } catch (const std::exception& ex) {
            utils::Log::error("Exception while deserializing GameSettings JSON", ex);
        }
    }
    models::metadata::GameSettings fresh;
    fresh.isFreshlyCreated = true;
    return fresh;
}

GameInfo UncivFiles::gameInfoFromString(const std::string& gameData) {
    std::string fixedData = gdx::str::trim(gameData);
    fixedData = gdx::str::replaceAll(fixedData, "\r", "");
    fixedData = gdx::str::replaceAll(fixedData, "\n", "");

    std::string unzippedJson;
    try {
        unzippedJson = FileConversions::unzip(fixedData);
    } catch (...) {
        unzippedJson = fixedData;
    }

    if (gdx::str::trim(unzippedJson).empty()) {
        throw UncivShowableException("The file data seems to be corrupted.");
    }

    GameInfo gameInfo;
    try {
        gameInfo = unciv::json::json().fromJson<GameInfo>(unzippedJson);
    } catch (const std::exception& ex) {
        const std::exception_ptr originalEx = std::current_exception();
        utils::Log::error("Exception while deserializing GameInfo JSON", ex);
        const auto onlyVersion =
            unciv::json::json().fromJson<GameInfoSerializationVersion>(unzippedJson);
        throw IncompatibleGameInfoVersionException(onlyVersion.version, originalEx);
    }

    if (gameInfo.version > CompatibilityVersion::currentCompatibilityVersion()) {
        throw IncompatibleGameInfoVersionException(gameInfo.version);
    }
    gameInfo.setTransients();
    return gameInfo;
}

GameInfo UncivFiles::gameInfoFromStream(
    const std::function<std::unique_ptr<std::istream>()>& openInput) {
    std::optional<GameInfo> gameInfoOpt;
    try {
        auto stream = openInput();
        if (!stream) {
            throw UncivShowableException("The file data seems to be corrupted.");
        }
        gameInfoOpt = FileConversions::readJson<GameInfo>(*stream);
    } catch (const std::exception& ex) {
        const std::exception_ptr originalEx = std::current_exception();
        utils::Log::error("Exception while deserializing GameInfo JSON", ex);
        auto versionStream = openInput();
        if (!versionStream) {
            throw UncivShowableException("The file data seems to be corrupted.", originalEx);
        }
        const auto onlyVersion =
            FileConversions::readJson<GameInfoSerializationVersion>(*versionStream);
        if (!onlyVersion.has_value()) {
            throw UncivShowableException("The file data seems to be corrupted.", originalEx);
        }
        throw IncompatibleGameInfoVersionException(onlyVersion->version, originalEx);
    }

    if (!gameInfoOpt.has_value()) {
        throw UncivShowableException("The file data seems to be corrupted.");
    }

    GameInfo gameInfo = std::move(*gameInfoOpt);
    if (gameInfo.version > CompatibilityVersion::currentCompatibilityVersion()) {
        throw IncompatibleGameInfoVersionException(gameInfo.version);
    }
    gameInfo.setTransients();
    return gameInfo;
}

std::string UncivFiles::gameInfoToString(GameInfo& game,
                                         std::optional<bool> forceZip,
                                         bool updateChecksum) {
    game.version = CompatibilityVersion::currentCompatibilityVersion();
    if (updateChecksum) {
        game.checksum = game.calculateChecksum();
    }
    const std::string plainJson = unciv::json::json().toJson(game);
    return forceZip.value_or(saveZipped) ? FileConversions::zip(plainJson) : plainJson;
}

std::string UncivFiles::gameInfoToString(const GameInfoPreview& game) {
    return FileConversions::zip(unciv::json::json().toJson(game));
}

UncivFiles::TextFieldFilter UncivFiles::fileNameTextFieldFilter() {
    static const TextFieldFilter kFilter = [](const gdx::TextField&, char ch) -> bool {
        return ch != '\\' && ch != '/' && ch != ':';
    };
    return kFilter;
}

bool UncivFiles::isValidFileName(std::string_view fileName) noexcept {
    return !fileName.empty() && fileName.front() != ' ' && fileName.back() != ' ';
}

void UncivFiles::registerRuntimeHooks() {
    UncivGame::RuntimeHooks hooks = UncivGame::getRuntimeHooks();
    if (!hooks.createFiles) {
        hooks.createFiles = [](const gdx::Files& gdxFiles,
                               const std::optional<std::string>& customDir) {
            return std::make_shared<UncivFiles>(gdxFiles, customDir);
        };
    }
    if (!hooks.getLocalFile) {
        hooks.getLocalFile = [](const std::shared_ptr<UncivFiles>& filesPtr,
                                const std::string& path) -> gdx::FileHandle {
            if (filesPtr) {
                return filesPtr->getLocalFile(path);
            }
            return gdx::Gdx::files().local(path);
        };
    }
    if (!hooks.loadGeneralSettings) {
        hooks.loadGeneralSettings = [](const std::shared_ptr<UncivFiles>& filesPtr) {
            if (filesPtr) {
                return filesPtr->getGeneralSettings();
            }
            UncivFiles fallback(gdx::Gdx::files());
            return fallback.getGeneralSettings();
        };
    }
    if (!hooks.saveGeneralSettings) {
        hooks.saveGeneralSettings = [](const std::shared_ptr<UncivFiles>& filesPtr,
                                       const models::metadata::GameSettings& settings) {
            if (filesPtr) {
                filesPtr->setGeneralSettings(settings);
            } else {
                UncivFiles fallback(gdx::Gdx::files());
                fallback.setGeneralSettings(settings);
            }
        };
    }
    if (!hooks.writeFileText) {
        hooks.writeFileText = [](const std::shared_ptr<UncivFiles>& filesPtr,
                                 const std::string& path,
                                 const std::string& content,
                                 bool append) {
            if (filesPtr) {
                auto writer = filesPtr->fileWriter(path, append);
                writer << content;
            } else {
                UncivFiles fallback(gdx::Gdx::files());
                auto writer = fallback.fileWriter(path, append);
                writer << content;
            }
        };
    }
    if (!hooks.requestAutoSaveUnCloned) {
        hooks.requestAutoSaveUnCloned = [](UncivFiles& filesRef, GameInfo& gameInfo) {
            filesRef.autosaves.requestAutoSaveUnCloned(gameInfo);
        };
    }
    if (!hooks.getAutoSaveJob) {
        hooks.getAutoSaveJob = [](const UncivFiles& filesRef) {
            return filesRef.autosaves.getAutoSaveJob();
        };
    }
    UncivGame::setRuntimeHooks(std::move(hooks));
}

} // namespace unciv::logic::files
