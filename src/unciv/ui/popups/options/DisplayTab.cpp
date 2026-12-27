#include "unciv/ui/popups/options/DisplayTab.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/skins/SkinCache.hpp"
#include "unciv/models/tilesets/TileSetCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/UncivSlider.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"
#include "unciv/utils/Display.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::popups::options {

namespace {

class FpsLabelUpdaterAction : public gdx::Action {
public:
    FpsLabelUpdaterAction(std::weak_ptr<gdx::Label> label, std::string rendererString)
        : label_(std::move(label)), rendererString_(std::move(rendererString)) {}

    bool act(float /*delta*/) override {
        auto locked = label_.lock();
        if (!locked) {
            return true;
        }
        const int fps = gdx::Gdx::isInitialized() ? gdx::Gdx::graphics().getFramesPerSecond() : 0;
        locked->setText("FPS: " + std::to_string(fps) + "\nRenderer: " + rendererString_);
        return false; // Repeat forever, mirroring Actions.forever(Actions.run { ... }).
    }

private:
    std::weak_ptr<gdx::Label> label_;
    std::string rendererString_;
};

utils::ScreenOrientation toUtilsOrientation(models::metadata::ScreenOrientation orientation) {
    switch (orientation) {
        case models::metadata::ScreenOrientation::Landscape:
            return utils::ScreenOrientation::Landscape;
        case models::metadata::ScreenOrientation::Portrait:
            return utils::ScreenOrientation::Portrait;
        case models::metadata::ScreenOrientation::Auto:
            return utils::ScreenOrientation::Auto;
    }
    return utils::ScreenOrientation::Landscape;
}

models::metadata::ScreenOrientation toSettingsOrientation(utils::ScreenOrientation orientation) {
    switch (orientation) {
        case utils::ScreenOrientation::Landscape:
            return models::metadata::ScreenOrientation::Landscape;
        case utils::ScreenOrientation::Portrait:
            return models::metadata::ScreenOrientation::Portrait;
        case utils::ScreenOrientation::Auto:
            return models::metadata::ScreenOrientation::Auto;
    }
    return models::metadata::ScreenOrientation::Landscape;
}

} // namespace

DisplayTab::DisplayTab(OptionsPopup& optionsPopup) : OptionsPopupTab(optionsPopup) {}

void DisplayTab::lateInitialize() {
    defaults().pad(2.5f);

    addHeader("Screen");

    addScreenSizeSelectBox();
    addScreenOrientationSelectBox();
    addScreenModeSelectBox();

    if (gdx::Gdx::isInitialized() &&
        gdx::Gdx::app().getType() == gdx::ApplicationType::Desktop) {
        addCheckbox("Map mouse auto-scroll", settings.mapAutoScroll, /*updateWorld=*/true,
                    [](bool enabled) {
                        if (GUI::isWorldLoaded()) {
                            const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
                            if (hooks.setWorldMapAutoScroll) {
                                hooks.setWorldMapAutoScroll(enabled);
                            }
                        }
                    });
        addScrollSpeedSlider();
    }

    addHeader("Graphics");

    addTileSetSelectBox();
    addUnitSetSelectBox();
    addSkinSelectBox();

    addHeader("UI");

    addNotificationScrollSelect();
    addCheckbox("Show minimap", settings.showMinimap, /*updateWorld=*/true);
    addCheckbox("Show tutorials", static_cast<bool>(settings.showTutorials),
                /*updateWorld=*/true, /*newRow=*/false,
                [this](bool enabled) { settings.showTutorials = enabled; });
    addResetTutorials();
    addCheckbox("Show long-press indicators",
                models::metadata::GameSettings::longPressIndicatorToBoolean(
                    settings.showLongPressIndicators),
                /*updateWorld=*/false,
                /*newRow=*/true,
                [this](bool enabled) {
                    settings.showLongPressIndicators =
                        models::metadata::GameSettings::longPressIndicatorOf(enabled);
                });
    addCheckbox("Show zoom buttons in world screen", settings.showZoomButtons, /*updateWorld=*/true);
    addCheckbox("Never close popups by clicking outside", settings.forbidPopupClickBehindToClose);
    addCheckbox("Use circles to indicate movable tiles",
                settings.useCirclesToIndicateMovableTiles, /*updateWorld=*/true);
    addPediaUnitArtSizeSlider();
    addTileInfoPositionSelect();

    addHeader("Visual Hints");

    addCheckbox("Show unit movement arrows", settings.showUnitMovements, /*updateWorld=*/true);
    addCheckbox("Show suggested city locations for units that can found cities",
                settings.showSettlersSuggestedCityLocations, /*updateWorld=*/true);
    addCheckbox("Show tile yields", settings.showTileYields, /*updateWorld=*/true);
    addCheckbox("Show worked tiles", settings.showWorkedTiles, /*updateWorld=*/true);
    addCheckbox("Show resources and improvements", settings.showResourcesAndImprovements,
                /*updateWorld=*/true);
    addCheckbox("Show pixel improvements", settings.showPixelImprovements, /*updateWorld=*/true);

    addUnitIconAlphaSlider();

    addHeader("Performance");

    addCheckbox("Continuous rendering", settings.continuousRendering, /*updateWorld=*/false,
                [](bool enabled) {
                    if (gdx::Gdx::isInitialized()) {
                        gdx::Gdx::graphics().setContinuousRendering(enabled);
                    }
                });

    const float tabsPrefWidth = optionsPopup.tabs ? optionsPopup.tabs->getPrefWidth() : 400.0f;

    const std::string continuousRenderingDescription =
        "When disabled, saves battery life but certain animations will be suspended";
    auto continuousRenderingLabel = std::make_shared<components::widgets::WrappableLabel>(
        continuousRenderingDescription,
        tabsPrefWidth,
        components::extensions::brighten(gdx::Color::ORANGE, 0.7f),
        14);
    continuousRenderingLabel->setWrap(true);
    add(continuousRenderingLabel).colspan(2).padTop(10.0f).row();

    addCheckbox("Enable alternative rendering", settings.isAlternativeRenderingEnabled(),
                /*updateWorld=*/false,
                /*newRow=*/true,
                [this](bool enabled) {
                    settings.alternativeRendering = enabled;
                    reloadWorldAndOptions();
                });

    const std::string rendererString = OptionsPopupHelpers::resolveGpuRendererString();
    const int initialFps =
        gdx::Gdx::isInitialized() ? gdx::Gdx::graphics().getFramesPerSecond() : 0;
    const std::string initialFpsText =
        "FPS: " + std::to_string(initialFps) + "\nRenderer: " + rendererString;
    auto fpsLabel = components::extensions::toLabel(initialFpsText);
    fpsLabel->addAction(std::make_shared<FpsLabelUpdaterAction>(fpsLabel, rendererString));
    add(fpsLabel).colspan(2).padTop(10.0f).row();

    const std::string disableNewerRenderingDescription =
        "On some devices this rendering method is faster";
    auto disableNewerRenderingLabel = std::make_shared<components::widgets::WrappableLabel>(
        disableNewerRenderingDescription,
        tabsPrefWidth,
        components::extensions::brighten(gdx::Color::ORANGE, 0.7f),
        14);
    disableNewerRenderingLabel->setWrap(true);
    add(disableNewerRenderingLabel).colspan(2).padTop(10.0f).row();

    addHeader("Experimental");

    addCheckbox("Animate Unit movement button", settings.unitMovementButtonAnimation);
    addCheckbox("Animate Unit actions menu", settings.unitActionsTableAnimation);

    OptionsPopupTab::lateInitialize();
}

void DisplayTab::addScrollSpeedSlider() {
    addSlider("Map panning speed", settings.mapPanningSpeed, 0.2f, 25.0f, 0.2f, nullptr,
              [this](float /*value*/) {
                  settings.save();
                  if (GUI::isWorldLoaded()) {
                      const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
                      if (hooks.setWorldMapPanningSpeed) {
                          hooks.setWorldMapPanningSpeed(settings.mapPanningSpeed);
                      }
                  }
              });
}

void DisplayTab::addUnitIconAlphaSlider() {
    auto getTipText = [](float value) -> std::string {
        const long long pct = std::llround(static_cast<double>(value) * 100.0);
        return std::to_string(pct) + "%";
    };
    addSlider("Unit icon opacity", settings.unitIconOpacity, 0.0f, 1.0f, 0.1f, getTipText,
              [](float /*value*/) { GUI::setUpdateWorldOnNextRender(); });
}

void DisplayTab::addPediaUnitArtSizeSlider() {
    gdx::Cell& cell = addSlider("Size of Unitset art in Civilopedia", settings.pediaUnitArtSize,
                                0.0f, 360.0f, 1.0f, nullptr,
                                [](float /*value*/) { GUI::setUpdateWorldOnNextRender(); });
    if (auto slider = std::dynamic_pointer_cast<components::widgets::UncivSlider>(cell.actor)) {
        slider->setSnapToValues(
            60.0f,
            {0.0f, 32.0f, 48.0f, 64.0f, 96.0f, 120.0f, 180.0f, 240.0f, 360.0f},
            std::string("{Size of Unitset art in Civilopedia}:"));
    }
}

void DisplayTab::addTileInfoPositionSelect() {
    using WidgetPosition = models::metadata::GameSettings::WidgetPosition;
    static constexpr std::array<WidgetPosition, 2> kWidgetPositionEntries = {
        WidgetPosition::Right,
        WidgetPosition::Bottom
    };

    addSelectBox("Tile info pane position", settings.tileInfoPosition, kWidgetPositionEntries,
                 [](const WidgetPosition& /*newValue*/, const WidgetPosition& /*oldValue*/) {
                     // Lighter than reloadWorldAndOptions(); repositions the tile info pane in place.
                     const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
                     if (!UncivGame::isCurrentInitialized()) {
                         return;
                     }
                     auto screen = UncivGame::current().getScreen();
                     if (screen && hooks.isWorldScreen && hooks.isWorldScreen(*screen) &&
                         hooks.repositionBottomTileInfoTable) {
                         hooks.repositionBottomTileInfoTable(*screen);
                     }
                 });

    const float tabsPrefWidth = optionsPopup.tabs ? optionsPopup.tabs->getPrefWidth() : 400.0f;
    const std::string description =
        "You can also drag the Tile info pane between its two positions.";
    auto label = std::make_shared<components::widgets::WrappableLabel>(
        description, tabsPrefWidth, gdx::Color::LIME, 14);
    label->setWrap(true);
    add(label).colspan(2).padBottom(10.0f).row();
}

void DisplayTab::addScreenModeSelectBox() {
    const auto modes = utils::Display::getScreenModes();
    if (modes.empty()) {
        return;
    }

    std::vector<ScreenModeItem> items;
    items.reserve(modes.size());
    for (const auto& [id, modePtr] : modes) {
        (void)id;
        if (modePtr) {
            items.push_back(ScreenModeItem{modePtr});
        }
    }
    if (items.empty()) {
        return;
    }

    MutableProperty<ScreenModeItem> property(
        [this, modes, items]() -> ScreenModeItem {
            if (const auto* found = modes.getPtr(settings.screenMode);
                found != nullptr && *found != nullptr) {
                return ScreenModeItem{*found};
            }
            return items.front();
        },
        [this](const ScreenModeItem& value) { settings.screenMode = value.getId(); });

    addSelectBox("Screen Mode", std::move(property), items,
                 [this](const ScreenModeItem& mode, const ScreenModeItem& /*oldMode*/) {
                     settings.refreshWindowSize();
                     utils::Display::setScreenMode(mode.getId(), settings);
                 });
}

void DisplayTab::addScreenSizeSelectBox() {
    addSelectBox("UI Scale",
                 settings.screenSize,
                 models::metadata::GameSettings::allScreenSizes(),
                 [this](const models::metadata::GameSettings::ScreenSize& /*newVal*/,
                        const models::metadata::GameSettings::ScreenSize& /*oldVal*/) {
                     reloadWorldAndOptions();
                 });
}

void DisplayTab::addScreenOrientationSelectBox() {
    if (!utils::Display::hasOrientation()) {
        return;
    }

    MutableProperty<utils::ScreenOrientation> property(
        [this]() { return toUtilsOrientation(settings.displayOrientation); },
        [this](const utils::ScreenOrientation& orientation) {
            settings.displayOrientation = toSettingsOrientation(orientation);
        });

    addSelectBox("Screen orientation",
                 std::move(property),
                 utils::screenOrientationEntries(),
                 [this](const utils::ScreenOrientation& orientation,
                        const utils::ScreenOrientation& /*oldVal*/) {
                     utils::Display::setOrientation(orientation);
                     reloadWorldAndOptions();
                 });
}

void DisplayTab::addTileSetSelectBox() {
    const std::vector<std::string> unitSets = images::ImageGetter::getAvailableUnitsets();
    const std::vector<std::string> tileSets = images::ImageGetter::getAvailableTilesets();

    addSelectBox("Tileset",
                 settings.tileSet,
                 tileSets,
                 [this, unitSets](const std::string& newValue, const std::string& oldValue) {
                     // Switch unitSet together with tileSet when one with the same name exists
                     // and both were previously equal.
                     if (settings.unitSet.has_value() && oldValue == *settings.unitSet &&
                         std::find(unitSets.begin(), unitSets.end(), newValue) != unitSets.end()) {
                         settings.unitSet = newValue;
                     }
                     // ImageGetter ruleset should be correct no matter what screen we are on.
                     models::tilesets::TileSetCache::instance().assembleTileSetConfigs(
                         images::ImageGetter::ruleset().mods);
                     reloadWorldAndOptions();
                 });
}

void DisplayTab::addUnitSetSelectBox() {
    const std::string nullValue = models::translations::tr("None");
    std::vector<std::string> choices;
    const std::vector<std::string> availableUnitSets = images::ImageGetter::getAvailableUnitsets();
    choices.reserve(availableUnitSets.size() + 1);
    choices.push_back(nullValue);
    choices.insert(choices.end(), availableUnitSets.begin(), availableUnitSets.end());

    MutableProperty<std::string> property(
        [this, nullValue]() -> std::string {
            return settings.unitSet.has_value() ? *settings.unitSet : nullValue;
        },
        [this, nullValue](const std::string& value) {
            if (value == nullValue) {
                settings.unitSet = std::nullopt;
            } else {
                settings.unitSet = value;
            }
        });

    addSelectBox("Unitset",
                 std::move(property),
                 choices,
                 [this, nullValue](const std::string& value, const std::string& /*oldValue*/) {
                     if (value == nullValue) {
                         settings.unitSet = std::nullopt;
                     }
                     // ImageGetter ruleset should be correct no matter what screen we are on.
                     models::tilesets::TileSetCache::instance().assembleTileSetConfigs(
                         images::ImageGetter::ruleset().mods);
                     reloadWorldAndOptions();
                 });
}

void DisplayTab::addSkinSelectBox() {
    const std::vector<std::string> skins = images::ImageGetter::getAvailableSkins();
    addSelectBox("UI Skin",
                 settings.skin,
                 skins,
                 [this](const std::string& /*newValue*/, const std::string& /*oldValue*/) {
                     // ImageGetter ruleset should be correct no matter what screen we are on.
                     models::skins::SkinCache::instance().assembleSkinConfigs(
                         images::ImageGetter::ruleset().mods);
                     reloadWorldAndOptions();
                 });
}

void DisplayTab::addResetTutorials() {
    auto resetTutorialsButton = components::extensions::toTextButton("Reset tutorials");
    std::weak_ptr<gdx::TextButton> weakButton = resetTutorialsButton;

    components::input::onClick(*resetTutorialsButton, [this, weakButton]() {
        OptionsPopupHelpers::openConfirmPopup(
            getStage(),
            "Do you want to reset completed tutorials?",
            "Reset",
            [this, weakButton]() {
                settings.tutorialsShown.clear();
                settings.tutorialTasksCompleted.clear();
                if (auto btn = weakButton.lock()) {
                    btn->setText(models::translations::tr("Done!"));
                    btn->clearListeners();
                }
            },
            /*force=*/true);
    });

    add(resetTutorialsButton).center().row();
}

void DisplayTab::addNotificationScrollSelect() {
    addEnumAsStringSelectBox("Notifications on world screen",
                             settings.notificationScroll,
                             notificationScrollSettingEntries(),
                             &notificationScrollSettingName,
                             [](const std::string& /*value*/) {
                                 GUI::setUpdateWorldOnNextRender();
                             });
}

} // namespace unciv::ui::popups::options
