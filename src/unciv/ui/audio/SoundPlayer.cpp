#include "unciv/ui/audio/SoundPlayer.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/utils/Log.hpp"

#include <chrono>
#include <filesystem>
#include <thread>
#include <utility>

namespace unciv::ui::audio {

namespace {

const std::string& pathSeparator() {
    static const std::string kSep(1, static_cast<char>(std::filesystem::path::preferred_separator));
    return kSep;
}

/** Order-independent set hash mirroring Java `AbstractSet.hashCode()` for `Set<String>`. */
std::int32_t hashStringSet(const gdx::OrderedSet<std::string>& items) {
    std::uint32_t total = 0u;
    const std::hash<std::string> hasher;
    for (const std::string& item : items) {
        const std::size_t h = hasher(item);
        const std::uint32_t folded =
            static_cast<std::uint32_t>(h ^ (h >> 16u));
        total += folded;
    }
    return static_cast<std::int32_t>(total);
}

gdx::FileHandle getLocalFileSafe(const std::string& path) {
    if (UncivGame::isCurrentInitialized()) {
        UncivGame& game = UncivGame::current();
        if (game.files != nullptr) {
            return game.files->getLocalFile(path);
        }
        if (game.customDataDirectory.has_value()) {
            return gdx::Gdx::files().absolute(*game.customDataDirectory).child(path);
        }
    }
    return gdx::Gdx::files().local(path);
}

void delayMillis(std::int64_t ms, const utils::CoroutineScope* scope = nullptr) {
    if (ms <= 0) {
        return;
    }
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    // Avoid blocking the single-threaded WebAssembly main loop.
    (void)scope;
    return;
#else
    if (scope == nullptr) {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        return;
    }
    // Wake up promptly if the coroutine job is cancelled during sleep.
    constexpr std::int64_t kSliceMs = 5;
    std::int64_t remaining = ms;
    while (remaining > 0 && scope->isActive()) {
        const std::int64_t step = remaining < kSliceMs ? remaining : kSliceMs;
        std::this_thread::sleep_for(std::chrono::milliseconds(step));
        remaining -= step;
    }
#endif
}

} // namespace

// ============================================================================
// SoundPlayer::Cache
// ============================================================================

SoundPlayer::Cache::Cache() {
    cache_.reserve(20); // Enough for all standard sounds
}

bool SoundPlayer::Cache::contains(const models::UncivSound& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cache_.find(key) != cache_.end();
}

std::shared_ptr<gdx::Sound> SoundPlayer::Cache::get(const models::UncivSound& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = cache_.find(key);
    return it == cache_.end() ? nullptr : it->second;
}

bool SoundPlayer::Cache::tryGet(const models::UncivSound& key,
                                std::shared_ptr<gdx::Sound>& outValue) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = cache_.find(key);
    if (it == cache_.end()) {
        return false;
    }
    outValue = it->second;
    return true;
}

void SoundPlayer::Cache::set(const models::UncivSound& key, std::shared_ptr<gdx::Sound> value) {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_[key] = std::move(value);
}

void SoundPlayer::Cache::clear() {
    std::vector<std::shared_ptr<gdx::Sound>> oldSounds;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        oldSounds.reserve(cache_.size());
        for (const auto& entry : cache_) {
            oldSounds.push_back(entry.second);
        }
        cache_.clear();
    }
    for (const auto& sound : oldSounds) {
        if (sound != nullptr) {
            sound->dispose();
        }
    }
}

// ============================================================================
// SoundPlayer::Preloader
// ============================================================================

std::vector<models::UncivSound> SoundPlayer::Preloader::getPreloadList() {
    return {
        models::UncivSound::Click,
        models::UncivSound::Whoosh,
        models::UncivSound::Construction,
        models::UncivSound::Promote,
        models::UncivSound::Upgrade,
        models::UncivSound::Coin,
        models::UncivSound::Chimes,
        models::UncivSound::Choir
    };
}

SoundPlayer::Preloader::Preloader() {
    job_ = utils::Concurrency::run(
        std::optional<std::string_view>("SoundPreloader"),
        [](utils::CoroutineScope& scope) {
            Preloader::preload(scope);
        });
    const utils::Job launchedJob = job_;
    job_.invokeOnCompletion([launchedJob](std::optional<utils::CancellationException>) {
        std::lock_guard<std::mutex> lock(SoundPlayer::stateMutex());
        auto& active = SoundPlayer::preloader();
        if (active != nullptr && active->job_ == launchedJob) {
            active.reset();
        }
    });
}

void SoundPlayer::Preloader::preload(utils::CoroutineScope& scope) {
    for (const models::UncivSound& sound : getPreloadList()) {
        delayMillis(10, &scope);
        if (!scope.isActive()) {
            break;
        }
        // This way skips minor things as compared to get(sound) - the cache stale check
        // and result instantiation on cache hit.
        if (SoundPlayer::soundMap().contains(sound)) {
            continue;
        }
        utils::debug("Preload " + sound.toString());
        SoundPlayer::createAndCacheResult(sound, SoundPlayer::getFile(sound));
        if (!scope.isActive()) {
            break;
        }
    }
}

void SoundPlayer::Preloader::abort() {
    utils::Job jobToCancel;
    {
        std::lock_guard<std::mutex> lock(SoundPlayer::stateMutex());
        auto& active = SoundPlayer::preloader();
        if (active != nullptr) {
            jobToCancel = active->job_;
            active.reset();
        }
    }
    if (jobToCancel.isValid()) {
        jobToCancel.cancel();
    }
}

void SoundPlayer::Preloader::restart() {
    utils::Job previousJob;
    {
        std::lock_guard<std::mutex> lock(SoundPlayer::stateMutex());
        auto& active = SoundPlayer::preloader();
        if (active != nullptr) {
            previousJob = active->job_;
        }
        active = std::make_shared<Preloader>();
    }
    if (previousJob.isValid()) {
        previousJob.cancel();
    }
}

// ============================================================================
// SoundPlayer static storage accessors
// ============================================================================

SoundPlayer::Cache& SoundPlayer::soundMap() {
    static auto* instance = new Cache();
    return *instance;
}

std::mutex& SoundPlayer::stateMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

std::int32_t& SoundPlayer::modListHash() {
    static std::int32_t hashValue = std::numeric_limits<std::int32_t>::min();
    return hashValue;
}

std::shared_ptr<SoundPlayer::Preloader>& SoundPlayer::preloader() {
    static auto* instance = new std::shared_ptr<Preloader>();
    return *instance;
}

// ============================================================================
// SoundPlayer public and internal methods
// ============================================================================

void SoundPlayer::initializeForMainMenu() {
    checkCache();
}

void SoundPlayer::checkCache() {
    if (!UncivGame::isCurrentInitialized()) {
        return;
    }
    UncivGame& game = UncivGame::current();

    // Get a hash covering all mods - quickly, so don't map, cast or copy the Set types.
    const std::shared_ptr<logic::GameInfo> gameInfo = game.gameInfo;
    const std::int32_t hash1 = (gameInfo != nullptr) ? hashStringSet(gameInfo->ruleset.mods) : 0;
    const std::int32_t newHash = hash1 ^ hashStringSet(game.settings.visualMods);

    {
        std::lock_guard<std::mutex> lock(stateMutex());
        const std::int32_t currentHash = modListHash();
        // If hash is the same, leave the cache as is.
        if (currentHash != std::numeric_limits<std::int32_t>::min() && currentHash == newHash) {
            return;
        }
    }

    // Seems the mod list has changed - clear the cache.
    clearCache();
    {
        std::lock_guard<std::mutex> lock(stateMutex());
        modListHash() = newHash;
    }
    utils::debug("Sound cache cleared");
    Preloader::restart();
}

void SoundPlayer::clearCache() {
    Preloader::abort();
    soundMap().clear();
    std::lock_guard<std::mutex> lock(stateMutex());
    modListHash() = std::numeric_limits<std::int32_t>::min();
}

std::vector<std::string> SoundPlayer::getFolders() {
    if (!UncivGame::isCurrentInitialized()) {
        // Sounds before main menu shouldn't happen, but just in case return a default ""
        // which translates to the built-in assets/sounds folder.
        return {""};
    }
    UncivGame& game = UncivGame::current();

    // Allow mod sounds - preferentially so they can override built-in sounds
    // audiovisual mods after game mods but before built-in sounds
    // (these can already be available when game.gameInfo is not).
    gdx::OrderedSet<std::string> modList;
    const std::shared_ptr<logic::GameInfo> gameInfo = game.gameInfo;
    if (gameInfo != nullptr) {
        for (const std::string& mod : gameInfo->ruleset.mods) {
            modList.add(mod); // Sounds from game mods
        }
    }
    for (const std::string& mod : game.settings.visualMods) {
        modList.add(mod);
    }

    // Translate the basic mod list into relative folder names so only sounds/name.ext needs
    // to be added. Thus the empty string, added last, represents the builtin sounds folder.
    std::vector<std::string> folders;
    folders.reserve(modList.size() + 1);
    const std::string& sep = pathSeparator();
    for (const std::string& mod : modList) {
        folders.push_back("mods" + sep + mod + sep);
    }
    folders.push_back("");
    return folders;
}

std::optional<SoundPlayer::GetSoundResult> SoundPlayer::get(const models::UncivSound& sound) {
    checkCache();

    // Look for cached sound.
    std::shared_ptr<gdx::Sound> cached;
    if (soundMap().tryGet(sound, cached)) {
        if (cached == nullptr) {
            return std::nullopt;
        }
        return GetSoundResult(std::move(cached), false);
    }

    // Not cached - try loading it.
    return createAndCacheResult(sound, getFile(sound));
}

std::optional<gdx::FileHandle> SoundPlayer::getFile(const models::UncivSound& sound) {
    const std::string& fileName = sound.fileName;
    const std::string& sep = pathSeparator();
    for (const std::string& modFolder : getFolders()) {
        for (SupportedExtensions ext : supportedExtensions_) {
            const std::string path =
                modFolder + "sounds" + sep + fileName + "." + extensionName(ext);
            const gdx::FileHandle localFile = getLocalFileSafe(path);
            if (localFile.exists()) {
                return localFile;
            }
            const gdx::FileHandle internalFile = gdx::Gdx::files().internal(path);
            if (internalFile.exists()) {
                return internalFile;
            }
        }
    }
    return std::nullopt;
}

std::optional<SoundPlayer::GetSoundResult> SoundPlayer::createAndCacheResult(
    const models::UncivSound& sound,
    const std::optional<gdx::FileHandle>& file) {
    if (!file.has_value() || !file->exists()) {
        utils::debug("Sound %s not found!", sound.fileName);
        // Remember that the actual file is missing.
        soundMap().set(sound, nullptr);
        return std::nullopt;
    }

    utils::debug("Sound %s loaded from %s", sound.fileName, file->path());
    try {
        std::shared_ptr<gdx::Sound> newSound = gdx::Gdx::audio().newSound(*file);
        // Store Sound for reuse.
        soundMap().set(sound, newSound);
        return GetSoundResult(std::move(newSound), true);
    } catch (const std::exception& e) {
        utils::debug("Failed to create a sound %s from %s: %s",
                     sound.fileName,
                     file->path(),
                     e.what() != nullptr ? e.what() : "");
        // Remember that the actual file is missing.
        soundMap().set(sound, nullptr);
        return std::nullopt;
    } catch (...) {
        utils::debug("Failed to create a sound %s from %s: %s",
                     sound.fileName,
                     file->path(),
                     "unknown error");
        soundMap().set(sound, nullptr);
        return std::nullopt;
    }
}

bool SoundPlayer::play(const models::UncivSound& sound) {
    const float volume =
        UncivGame::isCurrentInitialized() ? UncivGame::current().settings.soundEffectsVolume : 0.5f;
    if (sound == models::UncivSound::Silent || volume < 0.01f) {
        return true;
    }
    const std::optional<GetSoundResult> loaded = get(sound);
    if (!loaded.has_value() || loaded->resource == nullptr) {
        return false;
    }
    if (gdx::Gdx::app().getType() == gdx::ApplicationType::Android) {
        playAndroid(loaded->resource, loaded->isFresh, volume);
    } else {
        playDesktop(loaded->resource, volume);
    }
    return true;
}

void SoundPlayer::playAndroid(const std::shared_ptr<gdx::Sound>& resource,
                              bool isFresh,
                              float volume) {
    // Tested with a 2022 Android "S" and libGdx 1.12.1 - still required.
    // If it's already cached we should be able to play immediately.
    if (!isFresh && resource->play(volume) != -1LL) {
        return;
    }
    utils::Concurrency::run(
        std::optional<std::string_view>("DelayedSound"),
        [resource, volume](utils::CoroutineScope& scope) {
            delayMillis(40, &scope);
            int repeatCount = 0;
            while (scope.isActive() && resource->play(volume) == -1LL && ++repeatCount < 12) {
                // Quarter second tops.
                delayMillis(20, &scope);
            }
        });
}

void SoundPlayer::playDesktop(const std::shared_ptr<gdx::Sound>& resource, float volume) {
    if (resource->play(volume) != -1LL) {
        return;
    }
    utils::Concurrency::runOnGLThread(
        std::optional<std::string_view>("SoundRetry"),
        [resource, volume](utils::CoroutineScope& scope) {
            delayMillis(20, &scope);
            if (scope.isActive()) {
                resource->play(volume);
            }
        });
}

void SoundPlayer::playRepeated(const models::UncivSound& sound, int count, std::int64_t delayMs) {
    utils::Concurrency::runOnGLThread([sound, count, delayMs]() {
        play(sound);
        if (count > 1) {
            utils::Concurrency::run([sound, count, delayMs](utils::CoroutineScope& scope) {
                for (int i = 0; i < count - 1; ++i) {
                    delayMillis(delayMs, &scope);
                    if (!scope.isActive()) {
                        break;
                    }
                    utils::Concurrency::runOnGLThread([sound]() {
                        play(sound);
                    });
                }
            });
        }
    });
}

} // namespace unciv::ui::audio
