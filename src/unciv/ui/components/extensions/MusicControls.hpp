#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/metadata/GameSettings.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace unciv::ui::audio {
class MusicController;
} // namespace unciv::ui::audio

namespace unciv::ui::components::extensions {

/**
 * Runtime hooks decoupling `MusicControls` from higher-layer UI/audio classes
 * (`MusicController`, `UncivSlider`, `WrappableLabel`, `Popup`) that reside in
 * separate translation batches.
 */
struct MusicControlsHooks {
    /** Mirrors `UncivSlider(minVal, maxVal, step, vertical=false, initial, sound, getTipText, onChange)`. */
    std::function<std::shared_ptr<gdx::Actor>(
        float minVal,
        float maxVal,
        float step,
        float initial,
        const models::UncivSound& sound,
        std::function<std::string(float)> getTipText,
        std::function<void(float)> onChange)>
        createUncivSlider;

    /** Mirrors `WrappableLabel(text, expectedWidth, fontColor, fontSize, hideIcons)`. */
    std::function<std::shared_ptr<gdx::Label>(
        const std::string& text,
        float expectedWidth,
        const gdx::Color& fontColor,
        int fontSize,
        bool hideIcons)>
        createWrappableLabel;

    /** Mirrors `WrappableLabel.optimizePrefWidth()`. */
    std::function<void(gdx::Label& label)> optimizeWrappableLabelPrefWidth;

    /** Mirrors `music.setOverlayVolume(volume)`. */
    std::function<void(audio::MusicController& music, float volume)> setOverlayVolume;

    /** Mirrors `music.setVolume(volume)`. */
    std::function<void(audio::MusicController& music, float volume)> setMusicVolume;

    /** Mirrors `music.isPlaying()`. */
    std::function<bool(const audio::MusicController& music)> isMusicPlaying;

    /**
     * Mirrors `music.chooseTrack(flags = flags)` where `playDefault` corresponds to
     * `MusicTrackChooserFlags.setPlayDefault` (`true`) or `MusicTrackChooserFlags.none` (`false`).
     */
    std::function<void(audio::MusicController& music, bool playDefault)> chooseTrack;

    /** Mirrors `music.silenceLength` getter. */
    std::function<float(const audio::MusicController& music)> getSilenceLength;

    /** Mirrors `music.silenceLength = value` setter. */
    std::function<void(audio::MusicController& music, float silenceLength)> setSilenceLength;

    /** Mirrors `music.onChange(callback)` (passing an empty `std::function` clears the callback). */
    std::function<void(audio::MusicController& music,
                       std::function<void(const std::string&)> callback)>
        setMusicOnChange;

    /** Mirrors `music.pause(fadeTime)`. */
    std::function<void(audio::MusicController& music, float fadeTime)> pauseMusic;

    /** Mirrors `music.resume(fadeTime)`. */
    std::function<void(audio::MusicController& music, float fadeTime)> resumeMusic;

    /**
     * Mirrors `table.firstAscendant(Popup::class.java)?.closeListeners?.add(onClose)`.
     */
    std::function<void(const gdx::Table& table, std::function<void()> onClose)>
        addPopupCloseListener;
};

void setMusicControlsHooks(MusicControlsHooks hooks);
MusicControlsHooks getMusicControlsHooks();
void resetMusicControlsHooks();

/**
 * Library of extensions adding sound controls to a `gdx::Table`.
 *
 * Used in `OptionsPopup::SoundTab` and `WorldScreenMusicPopup`.
 * Mirrors `com.unciv.ui.components.extensions.MusicControls` 1:1.
 */
class MusicControls {
public:
    virtual ~MusicControls() = default;

    /** RGBA color `0xffd0afff` used for the "Currently playing" label. */
    static constexpr std::uint32_t kCurrentlyPlayingColorRgba = 0xffd0afffu;

    /** Mirrors `UncivSlider.formatPercent(value)` fallback formatter. */
    static std::string formatPercent(float value);

    /**
     * Piecewise mapping from pause slider position (0..30) to pause length in seconds:
     * `0-1-2..10-12-14..30-35-40..60-75-90-105-120`.
     */
    static float pausePosToLength(float pos);

    /** Inverse piecewise mapping from pause length in seconds to slider position (floored). */
    static float pauseLengthToPos(float length);

    void addVolumeSlider(gdx::Table& table,
                         std::string_view text,
                         float initial,
                         bool silent = false,
                         std::function<void(float)> onChange = nullptr) const;

    void addSoundEffectsVolumeSlider(gdx::Table& table,
                                     models::metadata::GameSettings& settings) const;

    void addCitySoundsVolumeSlider(gdx::Table& table,
                                   models::metadata::GameSettings& settings) const;

    void addVoicesVolumeSlider(gdx::Table& table,
                               models::metadata::GameSettings& settings,
                               audio::MusicController& music) const;

    void addMusicVolumeSlider(gdx::Table& table,
                              models::metadata::GameSettings& settings,
                              audio::MusicController& music) const;

    void addMusicPauseSlider(gdx::Table& table,
                             models::metadata::GameSettings& settings,
                             audio::MusicController& music) const;

    void addMusicCurrentlyPlaying(gdx::Table& table,
                                  audio::MusicController& music) const;

    void addSimplePlayerControls(gdx::Table& table,
                                 audio::MusicController& music) const;

    /** Adds music volume/pause sliders, currently playing label and player controls to [table]. */
    void addMusicControls(gdx::Table& table,
                          models::metadata::GameSettings& settings,
                          audio::MusicController& music) const;
};

} // namespace unciv::ui::components::extensions
