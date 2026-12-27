#pragma once

#include "gdx/FilesAndNet.hpp"

#include <exception>
#include <functional>
#include <memory>
#include <utility>

namespace unciv::ui::audio {

/**
 * Wraps one `gdx::Music` instance and manages loading, playback, fading, and cleanup.
 *
 * Mirrors `com.unciv.ui.audio.MusicTrackController` 1:1.
 */
class MusicTrackController {
public:
    /**
     * Internal state of this music track.
     * Mirrors `MusicTrackController.State(val canPlay: Boolean)`.
     */
    enum class State {
        None,
        Loading,
        Idle,
        FadeIn,
        Playing,
        FadeOut,
        Error
    };

    /** Mirrors `State.canPlay`. */
    static constexpr bool canPlay(State s) noexcept {
        switch (s) {
            case State::Idle:
            case State::FadeIn:
            case State::Playing:
            case State::FadeOut:
                return true;
            case State::None:
            case State::Loading:
            case State::Error:
                return false;
        }
        return false;
    }

    explicit MusicTrackController(float volume, float initialFadeVolume = 1.0f);

    /** Current track state (public read, private write mirroring `var state = State.None; private set`). */
    State state() const noexcept { return state_; }

    /** Wrapped `gdx::Music` instance (public read, private write mirroring `var music: Music? = null; private set`). */
    const std::shared_ptr<gdx::Music>& music() const noexcept { return music_; }

    //region Functions for MusicController

    /** Clean up and dispose resources. */
    void clear();

    /**
     * Loads [file] into this controller's [music] and optionally calls [onSuccess] when done.
     * Failures are silently logged to console, and [onError] is called.
     * Callbacks run on the calling/background thread.
     *
     * @throws std::logic_error if called in the wrong state (fresh or cleared instance only)
     */
    void load(const gdx::FileHandle& file,
              const std::function<void(MusicTrackController&)>& onError = nullptr,
              const std::function<void(MusicTrackController&)>& onSuccess = nullptr);

    /** Called by [MusicController] in its timer "tick" event handler, implements fading. */
    State timerTick();

    /**
     * Starts fadeIn or fadeOut.
     *
     * Note this does _not_ set the current fade "percentage" to allow smoothly
     * changing direction mid-fade.
     * @param step Overrides current fade step only if >0.
     */
    void startFade(State fade, float step = 0.0f);

    /**
     * Graceful shutdown tick event - fade out then report Idle.
     * @return `true` shutdown can proceed, `false` still fading out.
     */
    bool shutdownTick();

    /**
     * @return `music->isPlaying()` (Gdx music stream is playing)
     *         unless [state] says it won't make sense.
     */
    bool isPlaying() const;

    /**
     * Calls `play()` on the wrapped `gdx::Music`, catching exceptions to console.
     * @return success
     */
    bool play();

    /** Adjust master volume without affecting a fade-in/out. */
    void setVolume(float newVolume);

    //endregion

private:
    //region Helpers

    void fadeInStep();
    void fadeOutStep();
    bool tryPlay(gdx::Music& trackMusic);
    void audioExceptionHandler(const std::exception& ex);
    void audioExceptionHandler(std::exception_ptr ex);

    //endregion

    float volume_ = 1.0f;
    State state_ = State::None;
    std::shared_ptr<gdx::Music> music_;
    float fadeStep_ = 0.0f;
    float fadeVolume_ = 1.0f;
};

} // namespace unciv::ui::audio
