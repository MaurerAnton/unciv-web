#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <string>
#include <vector>

namespace unciv::ui::popups::options {

/**
 * The "Advanced" tab inside [OptionsPopup], managing autosave retention, display cutout /
 * system UI visibility, fonts, gesture timings, zoom limits, user ID import, translation
 * file generation, and developer screenshot generation.
 *
 * Mirrors `com.unciv.ui.popups.options.AdvancedTab` 1:1.
 */
class AdvancedTab : public OptionsPopupTab {
public:
    /** Mirrors `AdvancedTab.ScreenshotConfig`. */
    struct ScreenshotConfig {
        int width = 0;
        int height = 0;
        models::metadata::GameSettings::ScreenSize screenSize =
            models::metadata::GameSettings::ScreenSize::Medium;
        std::string fileLocation;
        logic::map::HexCoord centerTile = logic::map::HexCoord::Zero;
        bool attackCity = true;

        bool operator==(const ScreenshotConfig& other) const = default;
        bool operator!=(const ScreenshotConfig& other) const = default;
    };

    explicit AdvancedTab(OptionsPopup& optionsPopup);
    ~AdvancedTab() override = default;

    void lateInitialize() override;

private:
    void addCutoutCheckbox();
    void addHideSystemUiCheckbox();
    void addAutosaveField();
    void setAutosaveButtonState(gdx::TextButton& button, const std::string& text) const;
    void autosaveFieldEnterClicked(const std::string& text);
    void addFontFamilySelect();
    void addFontSizeMultiplier();
    void addGestureControls();
    void addMaxZoomSlider();
    void addTranslationGeneration();
    void addScreenhotGeneration();
    void generateScreenshots(utils::CoroutineScope& scope,
                             models::metadata::GameSettings& targetSettings,
                             std::vector<ScreenshotConfig> configs);
    void addSetUserId();
};

} // namespace unciv::ui::popups::options
