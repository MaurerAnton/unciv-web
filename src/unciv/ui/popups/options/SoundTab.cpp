#include "unciv/ui/popups/options/SoundTab.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/audio/MusicMood.hpp"
#include "unciv/ui/audio/MusicTrackChooserFlags.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <exception>
#include <memory>

namespace unciv::ui::popups::options {

SoundTab::SoundTab(OptionsPopup& optionsPopup) : OptionsPopupTab(optionsPopup) {}

void SoundTab::lateInitialize() {
    auto music = game.musicController;

    addSoundEffectsVolumeSlider(*this, settings);
    addCitySoundsVolumeSlider(*this, settings);

    if (music && music->isVoicesAvailable()) {
        addVoicesVolumeSlider(*this, settings, *music);
    }

    if (music && music->isMusicAvailable()) {
        addMusicControls(*this, settings, *music);
    }

    if (music && !music->isDefaultFileAvailable()) {
        addDownloadMusic();
    }

    OptionsPopupTab::lateInitialize();
}

void SoundTab::addDownloadMusic() {
    auto downloadMusicButton = components::extensions::toTextButton("Download music");
    add(downloadMusicButton).colspan(2).padTop(20.0f).row();

    auto errorTable = std::make_shared<gdx::Table>();
    add(errorTable).colspan(2).row();

    std::weak_ptr<gdx::TextButton> weakButton = downloadMusicButton;
    std::weak_ptr<gdx::Table> weakErrorTable = errorTable;

    components::input::onClick(*downloadMusicButton, [this, weakButton, weakErrorTable]() {
        if (auto button = weakButton.lock()) {
            components::extensions::disable(*button);
        }
        if (auto errTable = weakErrorTable.lock()) {
            errTable->clearChildren();
            errTable->add(components::extensions::toLabel("Downloading..."));
        }

        // Run off the GL thread so the game does not freeze while downloading the file.
        utils::Concurrency::run("MusicDownload", [this, weakErrorTable](utils::CoroutineScope& scope) {
            try {
                if (game.musicController) {
                    game.musicController->downloadDefaultFile();
                }
                scope.launchOnGLThread([this]() {
                    replacePage([](OptionsPopup& popup) {
                        return std::make_shared<SoundTab>(popup);
                    });
                    if (game.musicController) {
                        game.musicController->chooseTrack(
                            "",
                            audio::MusicMood::Ambient,
                            audio::MusicTrackChooserFlagsUtil::setPlayDefault());
                    }
                });
            } catch (const std::exception&) {
                scope.launchOnGLThread([weakErrorTable]() {
                    if (auto errTable = weakErrorTable.lock()) {
                        errTable->clearChildren();
                        errTable->add(components::extensions::toLabel(
                            "Could not download music!", gdx::Color::RED));
                    }
                });
            }
        });
    });
}

} // namespace unciv::ui::popups::options
