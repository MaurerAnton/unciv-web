#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ui/audio/MusicMood.hpp"
#include "unciv/ui/audio/MusicTrackChooserFlags.hpp"
#include "unciv/ui/audio/MusicTrackController.hpp"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::models::metadata {
class GameSettings;
} // namespace unciv::models::metadata

namespace unciv::ui::audio {

/**
 * Play, choose, fade-in/out and generally manage music track playback.
 *
 * Main methods: [chooseTrack], [pause], [resume], [setModList], [isPlaying], [gracefulShutdown].
 *
 * City ambience / Leader voice feature: [playOverlay], [stopOverlay], [playVoice].
 * - This plays entirely independent of all other functionality as linked above.
 * - Can load from internal (jar, apk) - music is always local, nothing is packaged into a release.
 *
 * Mirrors `com.unciv.ui.audio.MusicController` 1:1.
 */
class MusicController {
public:
    //region Companion constants & shared state

    /** All Gdx-supported sound formats (file extensions). */
    static const std::vector<std::string> gdxSupportedFileExtensions;

    /** Initialization-order-safe accessor for `gdxSupportedFileExtensions`. */
    static const std::vector<std::string>& supportedFileExtensions();

    /** Used by `MusicTrackController` too; updated when attached to the Gdx audio loop. */
    static float defaultFadingStep;

    //endregion

    /**
     * Container for track info - used for [onChange] and [getHistory].
     *
     * [toString] returns a prettified label: `"Modname: Track"`.
     * No track playing is reported as a MusicTrackInfo instance with all
     * fields empty, for which `toString()` returns em-dash + `"Paused"` + em-dash.
     */
    struct MusicTrackInfo {
        std::string mod;
        std::string track;
        std::string type;

        MusicTrackInfo() = default;
        MusicTrackInfo(std::string modName, std::string trackName, std::string fileType)
            : mod(std::move(modName)), track(std::move(trackName)), type(std::move(fileType)) {}

        /** Used for display, not only debugging. */
        std::string toString() const;

        bool operator==(const MusicTrackInfo& other) const = default;
        bool operator!=(const MusicTrackInfo& other) const = default;

        /** Parse a path - must be relative to `UncivGame.Current.files.getLocalFile`. */
        static MusicTrackInfo parse(const std::string& fileName);
    };

    MusicController();
    ~MusicController();

    MusicController(const MusicController&) = delete;
    MusicController& operator=(const MusicController&) = delete;
    MusicController(MusicController&&) = delete;
    MusicController& operator=(MusicController&&) = delete;

    //region Properties

    /** Pause in seconds between tracks unless [chooseTrack] is called to force a track change. */
    float getSilenceLength() const;
    void setSilenceLength(float value);

    //endregion
    //region Pure functions

    std::function<void()> getAudioLoopCallback();

    std::function<void(std::exception_ptr, std::shared_ptr<gdx::Music>)>
    getAudioExceptionHandler();

    /**
     * Registers a callback that will be called with the new track every time it changes.
     *
     * The track is given as [MusicTrackInfo], which has a `toString()` that returns it prettified.
     * Several callbacks can be registered, but `onChange(nullptr)` clears them all.
     * Callbacks will be safely called on the GL thread.
     */
    void onChange(std::function<void(const MusicTrackInfo&)> listener);

    /** Convenience overload mirroring `onChange(null)`. */
    void onChange(std::nullptr_t);

    /** Determines whether any music tracks are available for the options menu. */
    bool isMusicAvailable() const;

    /** @return `true` if there's a current music track and if it's actively playing. */
    bool isPlaying() const;

    /** @return Most recently played tracks, oldest first, current last. */
    std::vector<MusicTrackInfo> getHistory() const;

    /** @return All available and enabled music tracks. */
    std::vector<MusicTrackInfo> getAllMusicFileInfo() const;

    //endregion
    //region State changing methods

    /** Tells the music controller about active mods - all are allowed to provide tracks. */
    void setModList(const std::unordered_set<std::string>& newMods);

    /** Overload accepting `gdx::OrderedSet<std::string>` (matching `GameParameters::getModsAndBaseRuleset()`). */
    void setModList(const gdx::OrderedSet<std::string>& newMods);

    /**
     * Chooses and plays a music track using an adaptable approach - for details see the wiki.
     * Called without parameters it will choose a new ambient music track
     * and start playing it with fade-in/out.
     * Will do nothing when no music files exist or the master volume is zero.
     *
     * @param prefix file name prefix, meant to represent Context - in most cases a Civ name
     * @param suffix file name suffix, meant to represent Mood -
     *               e.g. Peace, War, Theme, Defeat, Ambient
     * @param flags a set of optional flags to tune the choice and playback.
     * @return `true` = success, `false` = no match, no playback change
     */
    bool chooseTrack(
        const std::string& prefix = "",
        const std::string& suffix = MusicMood::Ambient,
        MusicTrackChooserFlagSet flags = MusicTrackChooserFlagsUtil::defaultFlags());

    /** Variant of [chooseTrack] that tries several moods ([suffixes]) until a match is chosen. */
    bool chooseTrack(
        const std::string& prefix,
        const std::vector<std::string>& suffixes,
        MusicTrackChooserFlagSet flags = MusicTrackChooserFlagsUtil::none());

    /** Convenience overload mirroring `chooseTrack(suffixes = ..., flags = ...)` with empty prefix. */
    bool chooseTrack(
        const std::vector<std::string>& suffixes,
        MusicTrackChooserFlagSet flags = MusicTrackChooserFlagsUtil::none());

    /** Initiate playback of a specific track by a [MusicTrackInfo] instance. */
    bool startTrack(const MusicTrackInfo& trackInfo);

    /**
     * Pause playback with fade-out.
     *
     * @param speedFactor accelerate (>1) or slow down (<1) the fade-out. Clamped to 1/1000..1000.
     * @param onShutdown marks pause as PauseOnShutdown so [resumeFromShutdown] can resume it.
     */
    void pause(float speedFactor = 1.0f, bool onShutdown = false);

    void resumeFromShutdown();

    /**
     * Resume playback with fade-in - from a pause will resume where playback left off,
     * otherwise it will start a new ambient track choice.
     *
     * @param speedFactor accelerate (>1) or slow down (<1) the fade-in. Clamped to 1/1000..1000.
     */
    void resume(float speedFactor = 1.0f);

    /**
     * Fade out then shutdown with a given [duration] in seconds,
     * defaults to a 'slow' fade (4.5s).
     */
    void fadeoutToSilence(float duration = defaultFadeDuration_ * 5.0f);

    /** Update playback volume, to be called from options popup. */
    void setVolume(float volume);

    /** Soft shutdown of music playback, with fadeout. */
    void gracefulShutdown();

    /** Download Thatched Villagers. */
    void downloadDefaultFile();

    /** @return `true` if Thatched Villagers is present. */
    bool isDefaultFileAvailable() const;

    //endregion
    //region Overlay track

    /**
     * Play [name] from any mod's [folder] or internal assets,
     * fading in to [volume] then looping if [isLooping] is set.
     * Does nothing if no such file is found.
     * Note that [volume] intentionally defaults to soundEffectsVolume, not musicVolume
     * as that fits the "Leader voice" usecase better.
     */
    void playOverlay(const std::string& name,
                     const std::string& folder,
                     float volume,
                     bool isLooping = false,
                     bool fadeIn = false);

    /** Overload defaulting [folder] to `"sounds"` and [volume] to `settings.soundEffectsVolume`. */
    void playOverlay(const std::string& name);

    /** Overload defaulting [volume] to `settings.soundEffectsVolume`. */
    void playOverlay(const std::string& name,
                     const std::string& folder,
                     bool isLooping = false,
                     bool fadeIn = false);

    /** Overload defaulting [folder] to `"sounds"` with an explicit [volume]. */
    void playOverlay(const std::string& name,
                     float volume,
                     bool isLooping = false,
                     bool fadeIn = false);

    /** Called for Leader Voices. */
    void playVoice(const std::string& name);

    /** Determines if any 'voices' folder exists in any currently active mod. */
    bool isVoicesAvailable() const;

    /** Play [file], optionally fading in to [volume] then looping if [isLooping] is set. */
    void playOverlay(const gdx::FileHandle& file, float volume, bool isLooping, bool fadeIn);

    /** Fade out any playing overlay then clean up. */
    void stopOverlay();

    void setOverlayVolume(float volume);

    //endregion

private:
    //region Companion private constants and state

    /** Mods live in Local - but this file prepares for music living in External just in case. */
    static constexpr gdx::FileType musicLocation_ = gdx::FileType::Local;
    static constexpr const char* musicPath_ = "music";
    static constexpr const char* modPath_ = "mods";
    /** Dropbox path of default download offer. */
    static constexpr const char* musicFallbackLocation_ = "/music/thatched-villagers.mp3";
    /** Name we save the default download offer to. */
    static constexpr const char* musicFallbackLocalName_ = "music/Thatched Villagers - Ambient.mp3";
    /** baseVolume has range 0.0-1.0, which is multiplied by this for the API. */
    static constexpr float maxVolume_ = 0.6f;
    /** Observed frequency of Gdx app loop - theoretically this should reach 60fps. */
    static constexpr float ticksPerSecondGdx_ = 58.3f;
    /** Timer frequency when we use our own. */
    static constexpr float ticksPerSecondOwn_ = 20.0f;
    /** Default fade duration in seconds used to calculate the step per tick. */
    static constexpr float defaultFadeDuration_ = 0.9f;
    static constexpr float defaultFadingStepGdx_ =
        1.0f / (defaultFadeDuration_ * ticksPerSecondGdx_);
    static constexpr float defaultFadingStepOwn_ =
        1.0f / (defaultFadeDuration_ * ticksPerSecondOwn_);
    /** Number of names to keep, to avoid playing the same in short succession. */
    static constexpr std::size_t musicHistorySize_ = 8;

    static gdx::FileHandle getFile(const std::string& path);

    // These are replaced when we know we're attached to Gdx.audio.update.
    static bool needOwnTimer_;
    static float ticksPerSecond_;

    //endregion

    enum class ControllerState {
        /** Own timer stopped, if using the HardenedGdxAudio callback just do nothing. */
        Idle,
        /** Loop will release everything and go [Idle] if it encounters this state. */
        Cleanup,
        /** Play a track to its end, then silence for a while, then choose another track. */
        Playing,
        /** Play a track to its end, then [Cleanup]. */
        PlaySingle,
        /** Wait for a while in silence to start next track. */
        Silence,
        /** Music fades to pause or is paused. Continue with chooseTrack or resume. */
        Pause,
        /** Indicates that the music should resume when reopened. */
        PauseOnShutdown,
        /** Fade out then [Cleanup]. */
        Shutdown
    };

    static constexpr bool stateCanPause(ControllerState s) noexcept {
        switch (s) {
            case ControllerState::Playing:
            case ControllerState::PlaySingle:
            case ControllerState::Silence:
                return true;
            case ControllerState::Idle:
            case ControllerState::Cleanup:
            case ControllerState::Pause:
            case ControllerState::PauseOnShutdown:
            case ControllerState::Shutdown:
                return false;
        }
        return false;
    }

    static constexpr bool stateShowTrack(ControllerState s) noexcept {
        switch (s) {
            case ControllerState::Playing:
            case ControllerState::PlaySingle:
            case ControllerState::Pause:
                return true;
            case ControllerState::Idle:
            case ControllerState::Cleanup:
            case ControllerState::Silence:
            case ControllerState::PauseOnShutdown:
            case ControllerState::Shutdown:
                return false;
        }
        return false;
    }

    /** Background daemon timer mirroring `java.util.Timer` / `kotlin.concurrent.timer`. */
    struct TimerState {
        std::mutex mutex;
        std::condition_variable cv;
        bool stop = false;
        std::thread thread;
    };

    //region Internal helpers

    static const models::metadata::GameSettings& settings();

    /** @return the path of the playing track or empty string if none playing. */
    std::string currentlyPlaying() const;

    void clearCurrent();
    void clearNext();
    void startTimer();
    void stopTimer();
    void musicTimerTask();

    /** Forceful shutdown of music playback and timers - see [gracefulShutdown]. */
    void shutdown();

    void audioExceptionHandler(std::exception_ptr ex, const std::shared_ptr<gdx::Music>& music);

    /**
     * Get list of potential existing music locations.
     * @param folder a folder name relative to mod/assets/local root
     * @param getDefault builds the default (not modded) `FileHandle`, allows fallback to internal assets
     */
    std::vector<gdx::FileHandle> getMusicFolders(
        const std::string& folder = musicPath_,
        const std::function<gdx::FileHandle()>& getDefault = nullptr) const;

    /** Get all existing music files. */
    std::vector<gdx::FileHandle> getAllMusicFiles() const;

    /** Choose adequate entry from [getAllMusicFiles]. */
    std::optional<gdx::FileHandle> chooseFile(const std::string& prefix,
                                              const std::string& suffix,
                                              MusicTrackChooserFlagSet flags) const;

    void fireOnChange();
    void fireOnChange(const MusicTrackInfo& trackInfo);

    /** Initiate playback of a specific track by handle - part of [chooseTrack]. */
    bool startTrack(const gdx::FileHandle& musicFile,
                    MusicTrackChooserFlagSet flags = MusicTrackChooserFlagsUtil::defaultFlags());

    /** Scans all mods [folder]s for [name] with a supported sound extension, with fallback to internal assets [folder]. */
    std::vector<gdx::FileHandle> getMatchingFiles(const std::string& folder,
                                                  const std::string& name) const;

    void pauseOverlay();
    void resumeOverlay();
    void overlayTick(MusicTrackController& trackController);
    void clearOverlay();

    //endregion

    //region Fields

    /** Mirrors `GameSettings.musicVolume` - use [setVolume] to update. */
    float baseVolume_ = 0.5f;

    int silenceLengthInTicks_ = 0;

    std::unordered_set<std::string> mods_;

    ControllerState state_ = ControllerState::Idle;

    int ticksOfSilence_ = 0;

    std::shared_ptr<TimerState> musicTimer_;

    /** Simple two-entry only queue, for smooth fade-overs from one track to another. */
    std::shared_ptr<MusicTrackController> current_;
    std::shared_ptr<MusicTrackController> next_;

    /** One entry only for 'overlay' tracks in addition to and independent of normal music. */
    std::shared_ptr<MusicTrackController> overlay_;

    /**
     * `overlay` state needs to be separate - but apart from Idle, which is `overlay == null`,
     * it only needs to know whether a fade-out was meant as stop or as pause.
     */
    bool overlayPausing_ = false;

    /** Keeps paths of recently played track to reduce repetition. */
    std::deque<std::string> musicHistory_;

    /** These listeners get notified when track changes. */
    std::vector<std::function<void(const MusicTrackInfo&)>> onTrackChangeListeners_;

    /** Guards access to controller state across timer, worker, and GL threads. */
    mutable std::recursive_mutex stateMutex_;

    /** Lifetime sentinel so detached callbacks do not touch a destroyed controller. */
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);

    //endregion
};

} // namespace unciv::ui::audio
