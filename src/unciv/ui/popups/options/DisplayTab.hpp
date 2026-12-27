#pragma once

#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"
#include "unciv/utils/Display.hpp"

#include <memory>
#include <string>

namespace unciv::ui::popups::options {

/**
 * The "Display" tab inside [OptionsPopup], configuring screen scale/orientation/mode,
 * graphics themes, UI elements, visual hints, performance, and experimental animations.
 *
 * Mirrors `com.unciv.ui.popups.options.DisplayTab` 1:1.
 */
class DisplayTab : public OptionsPopupTab {
public:
    /** Value wrapper for `std::shared_ptr<utils::ScreenMode>` suitable for `gdx::SelectBox`. */
    struct ScreenModeItem {
        std::shared_ptr<utils::ScreenMode> mode;

        int getId() const { return mode ? mode->getId() : 0; }
        std::string toString() const { return mode ? mode->toString() : std::string{}; }

        bool operator==(const ScreenModeItem& other) const {
            return getId() == other.getId();
        }
        bool operator!=(const ScreenModeItem& other) const { return !(*this == other); }
    };

    explicit DisplayTab(OptionsPopup& optionsPopup);
    ~DisplayTab() override = default;

    void lateInitialize() override;

private:
    void addScrollSpeedSlider();
    void addUnitIconAlphaSlider();
    void addPediaUnitArtSizeSlider();
    void addTileInfoPositionSelect();
    void addScreenModeSelectBox();
    void addScreenSizeSelectBox();
    void addScreenOrientationSelectBox();
    void addTileSetSelectBox();
    void addUnitSetSelectBox();
    void addSkinSelectBox();
    void addResetTutorials();
    void addNotificationScrollSelect();
};

} // namespace unciv::ui::popups::options
