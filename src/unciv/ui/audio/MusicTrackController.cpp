#include "unciv/ui/audio/MusicTrackController.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/utils/Log.hpp"

#include <stdexcept>
#include <utility>

namespace unciv::ui::audio {

MusicTrackController::MusicTrackController(float volume, float initialFadeVolume)
    : volume_(volume),
      state_(State::None),
      music_(nullptr),
      fadeStep_(MusicController::defaultFadingStep),
      fadeVolume_(initialFadeVolume) {}

//region Functions for MusicController

void MusicTrackController::clear() {
    state_ = State::None;
    if (music_ == nullptr) {
        return;
    }
    music_->dispose();
    music_.reset();
}

void MusicTrackController::load(
    const gdx::FileHandle& file,
    const std::function<void(MusicTrackController&)>& onError,
    const std::function<void(MusicTrackController&)>& onSuccess) {
    if (state_ != State::None || music_ != nullptr) {
        throw std::logic_error("MusicTrackController.load should only be called once");
    }

    state_ = State::Loading;
    try {
        music_ = gdx::Gdx::audio().newMusic(file);
        if (state_ != State::Loading) { // in case clear was called in the meantime
            clear();
        } else {
            state_ = State::Idle;
            utils::debug("Music loaded %s", file.path());
            if (onSuccess) {
                onSuccess(*this);
            }
        }
    } catch (const std::exception& ex) {
        audioExceptionHandler(ex);
        state_ = State::Error;
        if (onError) {
            onError(*this);
        }
    } catch (...) {
        audioExceptionHandler(std::current_exception());
        state_ = State::Error;
        if (onError) {
            onError(*this);
        }
    }
}

MusicTrackController::State MusicTrackController::timerTick() {
    if (state_ == State::FadeIn) {
        fadeInStep();
    }
    if (state_ == State::FadeOut) {
        fadeOutStep();
    }
    return state_;
}

void MusicTrackController::startFade(State fade, float step) {
    if (!canPlay(state_)) {
        return;
    }
    if (step > 0.0f) {
        fadeStep_ = step;
    }
    state_ = fade;
}

bool MusicTrackController::shutdownTick() {
    if (!canPlay(state_)) {
        state_ = State::Idle;
    }
    if (state_ == State::Idle) {
        return true;
    }
    if (state_ != State::FadeOut) {
        state_ = State::FadeOut;
        fadeStep_ = MusicController::defaultFadingStep;
    }
    return timerTick() == State::Idle;
}

bool MusicTrackController::isPlaying() const {
    return canPlay(state_) && music_ != nullptr && music_->isPlaying();
}

bool MusicTrackController::play() {
    if (!canPlay(state_) || music_ == nullptr) {
        clear(); // reset to correct state
        return false;
    }

    // Unexplained observed exception: Gdx.Music.play fails with
    // "Unable to allocate audio buffers. AL Error: 40964" (AL_INVALID_OPERATION)
    // Approach: This track dies, parent controller will enter state Silence thus
    // retry after a while.
    if (tryPlay(*music_)) {
        return true;
    }
    state_ = State::Error;
    return false;
}

void MusicTrackController::setVolume(float newVolume) {
    volume_ = newVolume;
    if (music_ != nullptr) {
        music_->setVolume(volume_ * fadeVolume_);
    }
}

//endregion
//region Helpers

void MusicTrackController::fadeInStep() {
    // fade-in: linearly ramp fadeVolume to 1.0, then continue playing
    fadeVolume_ += fadeStep_;
    if (fadeVolume_ < 1.0f && music_ != nullptr && music_->isPlaying()) {
        music_->setVolume(volume_ * fadeVolume_);
        return;
    }
    if (music_ != nullptr) {
        music_->setVolume(volume_);
    }
    fadeVolume_ = 1.0f;
    state_ = State::Playing;
}

void MusicTrackController::fadeOutStep() {
    // fade-out: linearly ramp fadeVolume to 0.0, then act according to Status
    //   (Playing->Silence/Pause/Shutdown)
    // This needs to guard against the music backend breaking mid-fade away during game shutdown
    fadeVolume_ -= fadeStep_;
    try {
        if (fadeVolume_ >= 0.001f && music_ != nullptr && music_->isPlaying()) {
            music_->setVolume(volume_ * fadeVolume_);
            return;
        }
        fadeVolume_ = 0.0f;
        if (music_ != nullptr) {
            music_->setVolume(0.0f);
            music_->pause();
        }
    } catch (...) {
        // Ignored during fade-out teardown
    }
    state_ = State::Idle;
}

bool MusicTrackController::tryPlay(gdx::Music& trackMusic) {
    try {
        trackMusic.setVolume(volume_ * fadeVolume_);
        // for fade-over this could be called by the end of the previous track:
        if (!trackMusic.isPlaying()) {
            trackMusic.play();
        }
        return true;
    } catch (const std::exception& ex) {
        audioExceptionHandler(ex);
        return false;
    } catch (...) {
        audioExceptionHandler(std::current_exception());
        return false;
    }
}

void MusicTrackController::audioExceptionHandler(const std::exception& ex) {
    clear();
    utils::Log::error("Error playing music", ex);
}

void MusicTrackController::audioExceptionHandler(std::exception_ptr ex) {
    clear();
    utils::Log::error("Error playing music", std::move(ex));
}

//endregion

} // namespace unciv::ui::audio
