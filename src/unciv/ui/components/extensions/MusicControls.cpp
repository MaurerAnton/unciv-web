#include "unciv/ui/components/extensions/MusicControls.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"

#include <cmath>
#include <cstdio>
#include <mutex>
#include <utility>

namespace unciv::ui::components::extensions {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mutex;
    return mutex;
}

MusicControlsHooks& storedHooks() {
    static MusicControlsHooks hooks;
    return hooks;
}

MusicControlsHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return storedHooks();
}

std::shared_ptr<gdx::Actor> makeSlider(float minVal,
                                       float maxVal,
                                       float step,
                                       float initial,
                                       const models::UncivSound& sound,
                                       std::function<std::string(float)> getTipText,
                                       std::function<void(float)> onChange) {
    const auto hooks = currentHooks();
    if (hooks.createUncivSlider) {
        auto slider = hooks.createUncivSlider(
            minVal, maxVal, step, initial, sound, std::move(getTipText), std::move(onChange));
        if (slider) {
            return slider;
        }
    }

    auto fallback = std::make_shared<gdx::Slider>(minVal, maxVal, step, false);
    fallback->setValue(initial);
    if (onChange) {
        gdx::Slider* rawSlider = fallback.get();
        fallback->addListener(std::make_shared<gdx::ChangeListener>(
            [rawSlider, cb = std::move(onChange)]() {
                cb(rawSlider->getValue());
            }));
    }
    return fallback;
}

std::string formatZeroDecimals(float value) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.0f", static_cast<double>(value));
    return std::string(buffer);
}

} // namespace

void setMusicControlsHooks(MusicControlsHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    storedHooks() = std::move(hooks);
}

MusicControlsHooks getMusicControlsHooks() {
    return currentHooks();
}

void resetMusicControlsHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    storedHooks() = MusicControlsHooks{};
}

std::string MusicControls::formatPercent(float value) {
    const int percent = static_cast<int>(value * 100.0f + 0.5f);
    return std::to_string(percent) + "%";
}

float MusicControls::pausePosToLength(float pos) {
    if (pos >= 0.0f && pos <= 10.0f) {
        return pos;
    }
    if (pos >= 11.0f && pos <= 20.0f) {
        return pos * 2.0f - 10.0f;
    }
    if (pos >= 21.0f && pos <= 26.0f) {
        return pos * 5.0f - 70.0f;
    }
    return pos * 15.0f - 330.0f;
}

float MusicControls::pauseLengthToPos(float length) {
    float pos = 0.0f;
    if (length >= 0.0f && length <= 10.0f) {
        pos = length;
    } else if (length >= 11.0f && length <= 30.0f) {
        pos = (length + 10.0f) / 2.0f;
    } else if (length >= 31.0f && length <= 60.0f) {
        pos = (length + 10.0f) / 5.0f;
    } else {
        pos = (length + 330.0f) / 15.0f;
    }
    return std::floor(pos);
}

void MusicControls::addVolumeSlider(gdx::Table& table,
                                    std::string_view text,
                                    float initial,
                                    bool silent,
                                    std::function<void(float)> onChange) const {
    table.add(models::translations::tr(text)).left().fillX();

    const models::UncivSound& sound =
        silent ? models::UncivSound::Silent : models::UncivSound::Slider;
    auto volumeSlider = makeSlider(
        0.0f,
        1.0f,
        0.05f,
        initial,
        sound,
        &MusicControls::formatPercent,
        std::move(onChange));
    table.add(std::move(volumeSlider)).pad(5.0f).row();
}

void MusicControls::addSoundEffectsVolumeSlider(
    gdx::Table& table,
    models::metadata::GameSettings& settings) const {
    addVolumeSlider(
        table,
        "Sound effects volume",
        settings.soundEffectsVolume,
        false,
        [&settings](float value) { settings.soundEffectsVolume = value; });
}

void MusicControls::addCitySoundsVolumeSlider(
    gdx::Table& table,
    models::metadata::GameSettings& settings) const {
    addVolumeSlider(
        table,
        "City ambient sound volume",
        settings.citySoundsVolume,
        false,
        [&settings](float value) { settings.citySoundsVolume = value; });
}

void MusicControls::addVoicesVolumeSlider(
    gdx::Table& table,
    models::metadata::GameSettings& settings,
    audio::MusicController& music) const {
    addVolumeSlider(
        table,
        "Leader voices volume",
        settings.voicesVolume,
        false,
        [&settings, &music](float value) {
            settings.voicesVolume = value;
            const auto hooks = currentHooks();
            if (hooks.setOverlayVolume) {
                hooks.setOverlayVolume(music, value);
            }
        });
}

void MusicControls::addMusicVolumeSlider(
    gdx::Table& table,
    models::metadata::GameSettings& settings,
    audio::MusicController& music) const {
    addVolumeSlider(
        table,
        models::translations::tr("Music volume"),
        settings.musicVolume,
        true,
        [&settings, &music](float value) {
            settings.musicVolume = value;
            const auto hooks = currentHooks();
            if (hooks.setMusicVolume) {
                hooks.setMusicVolume(music, value);
            }
            const bool playing = hooks.isMusicPlaying ? hooks.isMusicPlaying(music) : false;
            if (!playing && hooks.chooseTrack) {
                hooks.chooseTrack(music, true);
            }
        });
}

void MusicControls::addMusicPauseSlider(
    gdx::Table& table,
    models::metadata::GameSettings& settings,
    audio::MusicController& music) const {
    const auto hooks = currentHooks();
    const float currentSilenceLength =
        hooks.getSilenceLength ? hooks.getSilenceLength(music)
                               : static_cast<float>(settings.pauseBetweenTracks);

    table.add(models::translations::tr("Pause between tracks")).left().fillX();

    auto pauseLengthSlider = makeSlider(
        0.0f,
        30.0f,
        1.0f,
        pauseLengthToPos(currentSilenceLength),
        models::UncivSound::Silent,
        [](float pos) { return formatZeroDecimals(pausePosToLength(pos)); },
        [&settings, &music](float pos) {
            const float newSilenceLength = pausePosToLength(pos);
            const auto innerHooks = currentHooks();
            if (innerHooks.setSilenceLength) {
                innerHooks.setSilenceLength(music, newSilenceLength);
            }
            settings.pauseBetweenTracks = static_cast<int>(newSilenceLength);
        });
    table.add(std::move(pauseLengthSlider)).pad(5.0f).row();
}

void MusicControls::addMusicCurrentlyPlaying(
    gdx::Table& table,
    audio::MusicController& music) const {
    const float expectedWidth =
        (table.getWidth() == 0.0f) ? table.getPrefWidth() : table.getWidth();
    const gdx::Color labelColor(kCurrentlyPlayingColorRgba);

    const auto hooks = currentHooks();
    std::shared_ptr<gdx::Label> label;
    if (hooks.createWrappableLabel) {
        label = hooks.createWrappableLabel("", expectedWidth - 10.0f, labelColor, 16, true);
    }
    if (!label) {
        label = toLabel("", labelColor, 16, gdx::Align::left, true);
    }
    label->setWrap(true);
    table.add(label).padTop(20.0f).colspan(2).fillX().row();

    if (hooks.setMusicOnChange) {
        hooks.setMusicOnChange(music, [label](const std::string& trackName) {
            label->setText(models::translations::tr("Currently playing: [" + trackName + "]"));
            const auto innerHooks = currentHooks();
            if (innerHooks.optimizeWrappableLabelPrefWidth) {
                innerHooks.optimizeWrappableLabelPrefWidth(*label);
            }
        });
    }

    if (hooks.addPopupCloseListener) {
        hooks.addPopupCloseListener(table, [&music]() {
            const auto innerHooks = currentHooks();
            if (innerHooks.setMusicOnChange) {
                innerHooks.setMusicOnChange(music, nullptr);
            }
        });
    }
}

void MusicControls::addSimplePlayerControls(
    gdx::Table& table,
    audio::MusicController& music) const {
    auto makeControlButton = [](const std::string& iconPath, const gdx::Color& overColor) {
        return toImageButton(iconPath, 30.0f, 30.0f, gdx::Color::CLEAR, overColor);
    };

    auto controlsTable = std::make_shared<gdx::Table>();
    controlsTable->defaults().space(25.0f);

    auto pauseBtn = makeControlButton("OtherIcons/Pause", gdx::Color::GOLD);
    pauseBtn->addListener(std::make_shared<gdx::ClickListener>([&music]() {
        const auto hooks = currentHooks();
        if (hooks.pauseMusic) {
            hooks.pauseMusic(music, 0.5f);
        }
    }));
    controlsTable->add(std::move(pauseBtn));

    auto resumeBtn = makeControlButton("OtherIcons/ForwardArrow", gdx::Color::LIME);
    resumeBtn->addListener(std::make_shared<gdx::ClickListener>([&music]() {
        const auto hooks = currentHooks();
        if (hooks.resumeMusic) {
            hooks.resumeMusic(music, 0.5f);
        }
    }));
    controlsTable->add(std::move(resumeBtn));

    auto nextTrackBtn = makeControlButton("OtherIcons/Loading", gdx::Color::VIOLET);
    nextTrackBtn->addListener(std::make_shared<gdx::ClickListener>([&music]() {
        const auto hooks = currentHooks();
        if (hooks.chooseTrack) {
            hooks.chooseTrack(music, false);
        }
    }));
    controlsTable->add(std::move(nextTrackBtn));

    table.add(std::move(controlsTable)).colspan(2).center().row();
}

void MusicControls::addMusicControls(gdx::Table& table,
                                     models::metadata::GameSettings& settings,
                                     audio::MusicController& music) const {
    addMusicVolumeSlider(table, settings, music);
    addMusicPauseSlider(table, settings, music);
    addMusicCurrentlyPlaying(table, music);
    addSimplePlayerControls(table, music);
}

} // namespace unciv::ui::components::extensions
