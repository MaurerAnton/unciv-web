#pragma once

#include "gdx/FilesAndNet.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::ui::audio {

/**
 * Generates Gdx [gdx::Sound] objects from [models::UncivSound] ones on demand, only once per key
 * (two UncivSound custom instances with the same filename are considered equal).
 *
 * Gdx asks Sound usage to respect the Disposable contract, but since we're only caching
 * a handful of them in memory we keep them alive for the app lifetime - and dispose them
 * when the app is disposed via [clearCache].
 *
 * Mirrors `com.unciv.ui.audio.SoundPlayer` 1:1.
 */
class SoundPlayer {
public:
    SoundPlayer() = delete;

    /** Holds a `gdx::Sound` and a flag indicating the sound is freshly loaded and not from cache. */
    struct GetSoundResult {
        std::shared_ptr<gdx::Sound> resource;
        bool isFresh = false;

        GetSoundResult() = default;
        GetSoundResult(std::shared_ptr<gdx::Sound> soundResource, bool fresh)
            : resource(std::move(soundResource)), isFresh(fresh) {}

        bool operator==(const GetSoundResult& other) const = default;
        bool operator!=(const GetSoundResult& other) const = default;
    };

    /** Ensure SoundPlayer has its cache initialized and can start preloading. */
    static void initializeForMainMenu();

    /** Release cached Sound resources. Called from `UncivGame::dispose()`. */
    static void clearCache();

    /**
     * Retrieve (if not cached create from resources) a `gdx::Sound` from an `UncivSound`.
     * @param sound The sound to fetch
     * @return `std::nullopt` if file cannot be found, a [GetSoundResult] otherwise
     */
    static std::optional<GetSoundResult> get(const models::UncivSound& sound);

    /**
     * Play a sound once. Will not play if the sound is `UncivSound::Silent` or the volume is too low.
     * Sources are mods from a loaded game, then mods marked as permanent audiovisual,
     * and lastly Unciv's own assets/sounds. Will fail silently if the sound file cannot be found.
     *
     * This will wait for the stream to become ready (Android issue) if necessary, and do so on a
     * separate thread. No new thread is created if the sound can be played immediately.
     *
     * @param sound The sound to play
     * @see playRepeated
     * @return True if the sound was processed correctly.
     */
    static bool play(const models::UncivSound& sound);

    /**
     * Play a sound repeatedly - e.g. to express that an action was applied multiple times
     * or to multiple targets.
     *
     * Runs the actual sound player decoupled on the GL thread unlike [play], which leaves
     * that responsibility to the caller.
     */
    static void playRepeated(const models::UncivSound& sound,
                             int count = 2,
                             std::int64_t delayMs = 200);

private:
    enum class SupportedExtensions { mp3, ogg, wav }; // Per Gdx docs, no aac/m4a

    static constexpr const char* extensionName(SupportedExtensions ext) noexcept {
        switch (ext) {
            case SupportedExtensions::mp3:
                return "mp3";
            case SupportedExtensions::ogg:
                return "ogg";
            case SupportedExtensions::wav:
                return "wav";
        }
        return "";
    }

    static constexpr std::array<SupportedExtensions, 3> supportedExtensions_ = {
        SupportedExtensions::mp3,
        SupportedExtensions::ogg,
        SupportedExtensions::wav
    };

    /** A wrapper for a HashMap<UncivSound, Sound?> with synchronized access. */
    class Cache {
    public:
        Cache();

        bool contains(const models::UncivSound& key) const;
        std::shared_ptr<gdx::Sound> get(const models::UncivSound& key) const;
        bool tryGet(const models::UncivSound& key, std::shared_ptr<gdx::Sound>& outValue) const;
        void set(const models::UncivSound& key, std::shared_ptr<gdx::Sound> value);
        void clear();

    private:
        mutable std::mutex mutex_;
        std::unordered_map<models::UncivSound, std::shared_ptr<gdx::Sound>> cache_;
    };

    /** Manages background loading of sound files into `gdx::Sound` instances. */
    class Preloader {
    public:
        Preloader();

        static void abort();
        static void restart();

    private:
        static std::vector<models::UncivSound> getPreloadList();
        static void preload(utils::CoroutineScope& scope);

        utils::Job job_;
    };

    static Cache& soundMap();
    static std::mutex& stateMutex();
    static std::int32_t& modListHash();
    static std::shared_ptr<Preloader>& preloader();

    /** Ensure cache is not outdated. */
    static void checkCache();

    /** Build list of folders to look for sounds. */
    static std::vector<std::string> getFolders();

    static std::optional<gdx::FileHandle> getFile(const models::UncivSound& sound);

    static std::optional<GetSoundResult> createAndCacheResult(
        const models::UncivSound& sound,
        const std::optional<gdx::FileHandle>& file);

    // Android needs time for a newly created sound to become ready,
    // but in turn AndroidSound.play seems thread-safe.
    static void playAndroid(const std::shared_ptr<gdx::Sound>& resource,
                            bool isFresh,
                            float volume);

    // Let's do just one silent retry on Desktop. In turn, OpenALSound.play is not thread-safe.
    static void playDesktop(const std::shared_ptr<gdx::Sound>& resource, float volume);
};

} // namespace unciv::ui::audio
