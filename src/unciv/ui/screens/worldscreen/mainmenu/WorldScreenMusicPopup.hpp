#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/components/extensions/MusicControls.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens::worldscreen::mainmenu {

/**
 * In-game music player popup listing all available music tracks grouped by mod,
 * recently played track history, and playback/volume controls.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.mainmenu.WorldScreenMusicPopup` 1:1.
 */
class WorldScreenMusicPopup : public popups::Popup,
                              public components::extensions::MusicControls {
public:
    /**
     * Runtime callbacks decoupling `WorldScreenMusicPopup` from the not-yet-translated
     * `WorldScreen`.
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.stage`. */
        std::function<gdx::Stage*(worldscreen::WorldScreen& worldScreen)> getStage;

        /** Mirrors `&worldScreen.gameInfo`. */
        std::function<logic::GameInfo*(worldscreen::WorldScreen& worldScreen)> getGameInfo;

        /** Mirrors `&worldScreen.game.settings`. */
        std::function<models::metadata::GameSettings*(worldscreen::WorldScreen& worldScreen)>
            getSettings;

        /** Mirrors `worldScreen.game.musicController` / `UncivGame.Current.musicController`. */
        std::function<std::shared_ptr<audio::MusicController>(
            worldscreen::WorldScreen& worldScreen)>
            getMusicController;
    };

    /**
     * Computes `maxSizePercentage` for the popup based on virtual screen height.
     * 3/4 of the screen is just a bit too small on small screen settings.
     *
     * Mirrors `WorldScreenMusicPopup.Companion.calcSize(worldScreen)`.
     */
    static float calcSize(worldscreen::WorldScreen& worldScreen);

    explicit WorldScreenMusicPopup(worldscreen::WorldScreen& worldScreen);
    ~WorldScreenMusicPopup() override;

    WorldScreenMusicPopup(const WorldScreenMusicPopup&) = delete;
    WorldScreenMusicPopup& operator=(const WorldScreenMusicPopup&) = delete;
    WorldScreenMusicPopup(WorldScreenMusicPopup&&) = delete;
    WorldScreenMusicPopup& operator=(WorldScreenMusicPopup&&) = delete;

    const std::shared_ptr<components::widgets::ExpanderTab>& getHistoryExpander() const noexcept {
        return historyExpander_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static gdx::Stage& resolveWorldScreenStage(worldscreen::WorldScreen& worldScreen);
    static logic::GameInfo* resolveWorldScreenGameInfo(worldscreen::WorldScreen& worldScreen);
    static models::metadata::GameSettings* resolveWorldScreenSettings(
        worldscreen::WorldScreen& worldScreen);
    static std::shared_ptr<audio::MusicController> resolveMusicController(
        worldscreen::WorldScreen& worldScreen);

    std::shared_ptr<gdx::TextButton> toSmallUntranslatedButton(const std::string& text,
                                                               bool rightSide = false) const;
    void addMusicMods(models::metadata::GameSettings& settings);
    std::shared_ptr<components::widgets::ExpanderTab> addHistory();
    std::shared_ptr<components::widgets::ExpanderTab> addTrackList(
        const std::string& title,
        const std::vector<audio::MusicController::MusicTrackInfo>& tracks);
    void updateTrackList(gdx::Table& table,
                         const std::vector<audio::MusicController::MusicTrackInfo>& tracks);

    std::shared_ptr<audio::MusicController> musicController_;
    gdx::TextButton::TextButtonStyle trackStyle_;
    std::shared_ptr<components::widgets::ExpanderTab> historyExpander_;
    gdx::OrderedSet<std::string> visualMods_;
    gdx::OrderedSet<std::string> mods_;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace unciv::ui::screens::worldscreen::mainmenu
