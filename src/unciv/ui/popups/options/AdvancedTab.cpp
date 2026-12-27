#include "unciv/ui/popups/options/AdvancedTab.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Input.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/models/translations/TranslationFileWriter.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/FontFamilyData.hpp"
#include "unciv/ui/components/fonts/FontImplementation.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/fonts/ModFonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ActivationTypes.hpp"
#include "unciv/ui/components/input/ActorAttachments.hpp"
#include "unciv/ui/components/widgets/TextFieldWithFixes.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"
#include "unciv/utils/CollectionExtensions.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Display.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace unciv::ui::popups::options {

namespace {

std::optional<int> parseIntOrNull(const std::string& text) {
    if (text.empty()) {
        return std::nullopt;
    }
    int value = 0;
    const char* first = text.data();
    const char* last = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(first, last, value);
    if (ec != std::errc{} || ptr != last) {
        return std::nullopt;
    }
    return value;
}

} // namespace

AdvancedTab::AdvancedTab(OptionsPopup& optionsPopup) : OptionsPopupTab(optionsPopup) {}

void AdvancedTab::lateInitialize() {
    addAutosaveField();

    static constexpr std::array<int, 8> kTurnsBetweenAutosaves = {
        1, 2, 5, 10, 20, 50, 100, 1000
    };
    addSelectBox("Turns between autosaves", settings.turnsBetweenAutosaves,
                 kTurnsBetweenAutosaves);

    components::extensions::addSeparator(*this);

    if (utils::Display::hasCutout()) {
        addCutoutCheckbox();
    }

    if (utils::Display::hasSystemUiVisibility()) {
        addHideSystemUiCheckbox();
    }

    addFontFamilySelect();
    addFontSizeMultiplier();

    components::extensions::addSeparator(*this);

    addGestureControls();

    components::extensions::addSeparator(*this);

    addMaxZoomSlider();
    addCheckbox("Enable Easter Eggs", settings.enableEasterEggs);
    addCheckbox("Enlarge selected notifications", settings.enlargeSelectedNotification);
    addCheckbox("Enable experimental A* pathing", settings.useAStarPathfinding);

    components::extensions::addSeparator(*this);

    addSetUserId();

    addTranslationGeneration();
    addScreenhotGeneration();

    OptionsPopupTab::lateInitialize();
}

void AdvancedTab::addCutoutCheckbox() {
    addCheckbox("Enable using display cutout areas", settings.androidCutout,
                /*updateWorld=*/false,
                [this](bool enabled) {
                    utils::Display::setCutout(enabled);
                    reopenOptions();
                    GUI::setUpdateWorldOnNextRender();
                });
}

void AdvancedTab::addHideSystemUiCheckbox() {
    addCheckbox("Hide system status and navigation bars", settings.androidHideSystemUi,
                /*updateWorld=*/false,
                [this](bool hide) {
                    utils::Display::setSystemUiVisibility(hide);
                    reopenOptions();
                });
}

void AdvancedTab::addAutosaveField() {
    add(components::extensions::toLabel("Number of autosave files stored")).left().fillX();

    auto autoSaveTurnsTextField = std::make_shared<components::widgets::UncivTextField>(
        "", std::to_string(settings.maxAutosavesStored));
    autoSaveTurnsTextField->setMaxLength(8);
    autoSaveTurnsTextField->setTextFieldFilter(
        [](const components::widgets::TextFieldWithFixes&, char c) {
            return c >= '0' && c <= '9';
        });

    auto autoSaveTurnsTextFieldButton = components::extensions::toTextButton("Enter");
    components::extensions::setEnabled(*autoSaveTurnsTextFieldButton, false);

    std::weak_ptr<components::widgets::UncivTextField> weakField = autoSaveTurnsTextField;
    std::weak_ptr<gdx::TextButton> weakButton = autoSaveTurnsTextFieldButton;

    components::input::onClick(*autoSaveTurnsTextFieldButton, [this, weakField, weakButton]() {
        auto field = weakField.lock();
        auto button = weakButton.lock();
        if (!field || !button) {
            return;
        }
        autosaveFieldEnterClicked(field->getText());
        setAutosaveButtonState(*button, field->getText());
    });

    components::input::onChange(
        *autoSaveTurnsTextField,
        [this, weakField, weakButton](gdx::ChangeEvent*) {
            auto field = weakField.lock();
            auto button = weakButton.lock();
            if (!field || !button) {
                return;
            }
            setAutosaveButtonState(*button, field->getText());
        });

    gdx::Cell& cell = addWrapped(/*newRow=*/false, [&](gdx::Table& wrapped) {
        wrapped.add(autoSaveTurnsTextField);
        wrapped.add(autoSaveTurnsTextFieldButton).padLeft(5.0f);
    });
    cell.minWidth(getRightWidgetMinWidth()).right().row();
}

void AdvancedTab::setAutosaveButtonState(gdx::TextButton& button,
                                         const std::string& text) const {
    const auto parsed = parseIntOrNull(text);
    const bool changed = !parsed.has_value() || (*parsed != settings.maxAutosavesStored);
    components::extensions::setEnabled(button, changed);
}

void AdvancedTab::autosaveFieldEnterClicked(const std::string& text) {
    if (text.empty()) {
        return;
    }
    const auto parsed = parseIntOrNull(text);
    if (!parsed.has_value()) {
        return;
    }
    const int numberAutosaveTurns = *parsed;

    if (numberAutosaveTurns <= 0) {
        OptionsPopupHelpers::openMessagePopup(
            getStage(),
            "Autosave turns must be larger than 0!",
            gdx::Color::RED,
            /*withCloseButton=*/true,
            /*force=*/true);
        return;
    }

    settings.maxAutosavesStored = numberAutosaveTurns;
    if (numberAutosaveTurns < 200) {
        return;
    }

    OptionsPopupHelpers::openMessagePopup(
        getStage(),
        "Autosave turns over 200 may take a lot of space on your device.",
        gdx::Color::ORANGE,
        /*withCloseButton=*/true,
        /*force=*/true);
}

void AdvancedTab::addFontFamilySelect() {
    using components::fonts::FontFamilyData;
    using components::fonts::Fonts;
    using components::fonts::ModFonts;

    MutableProperty<FontFamilyData> property(
        [this]() -> FontFamilyData { return FontFamilyData(settings.fontFamilyData); },
        [this](const FontFamilyData& font) {
            settings.fontFamilyData = static_cast<models::metadata::FontFamilyData>(font);
        });

    auto loadFonts = [this]() -> std::vector<FontFamilyData> {
        std::vector<FontFamilyData> result;
        // Add default font.
        result.push_back(FontFamilyData::defaultFont());

        // List mod fonts (on Android only API >= 26 supports custom mod fonts).
        const bool allowModFonts =
            !gdx::Gdx::isInitialized() ||
            gdx::Gdx::app().getType() != gdx::ApplicationType::Android ||
            OptionsPopupHelpers::resolveAndroidApiVersion() >= 26;
        if (allowModFonts && game.files) {
            const gdx::FileHandle modsFolder = game.files->getModsFolder();
            std::vector<FontFamilyData> modFonts;
            if (Fonts::isFontImplementationInitialized()) {
                modFonts = Fonts::fontImplementation().getModFonts(modsFolder);
            } else {
                modFonts = ModFonts::scan(modsFolder);
            }
            result.insert(result.end(), modFonts.begin(), modFonts.end());
        }

        // Add system fonts.
        const std::vector<FontFamilyData> systemFonts = Fonts::getSystemFonts();
        result.insert(result.end(), systemFonts.begin(), systemFonts.end());
        return result;
    };

    addAsyncSelectBox<FontFamilyData>(
        "Font family",
        std::move(property),
        std::move(loadFonts),
        utils::Dispatcher::DAEMON(),
        [this](const FontFamilyData&) { reloadWorldAndOptions(); });
}

void AdvancedTab::addFontSizeMultiplier() {
    addSlider("Font size multiplier", settings.fontSizeMultiplier, 0.7f, 1.5f, 0.05f, nullptr,
              [this](float /*value*/) { reloadWorldAndOptions(); });
}

void AdvancedTab::addGestureControls() {
    auto testButton = components::extensions::toTextButton("Test area");
    std::weak_ptr<gdx::TextButton> weakButton = testButton;

    auto reloadSettings = [weakButton]() {
        if (auto btn = weakButton.lock()) {
            if (auto attachments = components::input::ActorAttachments::get(*btn)) {
                attachments->reloadSettings();
            }
        }
    };

    gdx::Cell& longPressCell = addSlider("Long press delay", settings.longPressDelay, 0.2f, 4.0f,
                                         0.1f);
    longPressCell.padTop(20.0f);
    if (longPressCell.actor) {
        components::input::onChange(*longPressCell.actor,
                                    [reloadSettings](gdx::ChangeEvent*) { reloadSettings(); });
    }

    gdx::Cell& doubleTapCell = addSlider("Double tap interval", settings.multiTapInterval, 0.15f,
                                         1.0f, 0.05f);
    if (doubleTapCell.actor) {
        components::input::onChange(*doubleTapCell.actor,
                                    [reloadSettings](gdx::ChangeEvent*) { reloadSettings(); });
    }

    auto bindGestureTest = [testButton, weakButton](components::input::ActivationTypes type,
                                                    const std::string& labelText) {
        components::input::onActivation(
            *testButton,
            type,
            models::UncivSound::Click,
            /*noEquivalence=*/true,
            /*allowEventPropagation=*/true,
            Constants::DEFAULT_HALF_TAP_SQUARE_SIZE,
            [weakButton, labelText]() {
                auto btn = weakButton.lock();
                if (!btn) {
                    return;
                }
                btn->clearActions();
                btn->setText(models::translations::tr(labelText));
                btn->addAction(gdx::Actions::sequence({
                    gdx::Actions::delay(3.0f),
                    gdx::Actions::run([weakButton]() {
                        if (auto locked = weakButton.lock()) {
                            locked->setText(models::translations::tr("Test area"));
                        }
                    })
                }));
            });
    };

    bindGestureTest(components::input::ActivationTypes::Tap, "Single tap");
    bindGestureTest(components::input::ActivationTypes::RightClick, "Right-click");
    bindGestureTest(components::input::ActivationTypes::Doubletap, "Double-click");
    bindGestureTest(components::input::ActivationTypes::Longpress, "Long press");

    add(testButton).minWidth(240.0f).colspan(2).center().row();
}

void AdvancedTab::addMaxZoomSlider() {
    addSlider("Max zoom out", settings.maxWorldZoomOut, 2.0f, 6.0f, 1.0f, nullptr,
              [](float /*value*/) {
                  if (GUI::isWorldLoaded()) {
                      const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
                      if (hooks.reloadWorldMapMaxZoom) {
                          hooks.reloadWorldMapMaxZoom();
                      }
                  }
              })
        .padTop(20.0f);
}

void AdvancedTab::addTranslationGeneration() {
    if (!gdx::Gdx::isInitialized() ||
        gdx::Gdx::app().getType() != gdx::ApplicationType::Desktop) {
        return;
    }

    auto generateTranslationsButton =
        components::extensions::toTextButton("Generate translation files");
    components::input::keyShortcuts(*generateTranslationsButton).add(gdx::Input::Keys::F12);
    components::addTooltip(*generateTranslationsButton, std::string("F12"), 18.0f);

    // Cannot use UncivGame.Current.translations.modsWithTranslations here because it is
    // selective to the chosen language.
    std::vector<std::string> entries;
    entries.emplace_back("All mods");
    const std::string gnkName = models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK);
    if (!utils::isRunFromJar(*this)) {
        entries.push_back(gnkName);
    }

    std::vector<std::string> modNames;
    const auto& allBase = models::metadata::allBaseRulesets();
    for (const auto& [modName, ruleset] : models::ruleset::RulesetCache::instance()) {
        (void)ruleset;
        bool isBase = false;
        for (const auto base : allBase) {
            if (models::metadata::fullName(base) == modName) {
                isBase = true;
                break;
            }
        }
        if (!isBase) {
            modNames.push_back(modName);
        }
    }
    std::sort(modNames.begin(), modNames.end());
    entries.insert(entries.end(), modNames.begin(), modNames.end());

    auto modSelect =
        std::make_shared<components::widgets::TranslatedSelectBox>(entries, "All mods");
    auto backupCheckBox = components::extensions::toCheckBox("backup");

    std::weak_ptr<components::widgets::TranslatedSelectBox> weakModSelect = modSelect;
    std::weak_ptr<gdx::CheckBox> weakBackup = backupCheckBox;

    components::input::onChange(
        *modSelect,
        [weakModSelect, weakBackup, gnkName](gdx::ChangeEvent*) {
            auto select = weakModSelect.lock();
            auto backup = weakBackup.lock();
            if (!select || !backup) {
                return;
            }
            const auto selectedOpt = select->getSelected();
            backup->setDisabled(selectedOpt.has_value() && selectedOpt->value == gnkName);
        });

    const float halfStageWidth =
        getStage() != nullptr
            ? getStage()->getWidth() / 2.0f
            : (optionsPopup.stageToShowOn != nullptr ? optionsPopup.stageToShowOn->getWidth() / 2.0f
                                                     : 400.0f);

    addWrapped([&](gdx::Table& wrapped) {
        wrapped.defaults().space(10.0f);
        wrapped.add(generateTranslationsButton);
        wrapped.add(modSelect).maxWidth(halfStageWidth);
        wrapped.add(backupCheckBox);
    });

    gdx::Cell& resultCell = add().colspan(2);
    row();

    if (entries.size() == 1) {
        // Nothing to do - neither built-in translations nor mods.
        components::extensions::disable(*generateTranslationsButton);
        modSelect->setTouchable(gdx::Touchable::disabled);
        backupCheckBox->setDisabled(true);
        return;
    }

    std::weak_ptr<gdx::TextButton> weakGenButton = generateTranslationsButton;
    gdx::Cell* resultCellPtr = &resultCell;

    components::input::onActivation(
        *generateTranslationsButton,
        [this, weakGenButton, weakModSelect, weakBackup, resultCellPtr]() {
            if (resultCellPtr != nullptr) {
                OptionsPopupHelpers::setTableCellActor(*this, *resultCellPtr, nullptr);
            }
            if (auto btn = weakGenButton.lock()) {
                btn->setText(models::translations::tr(Constants::working));
                components::extensions::disable(*btn);
            }
            const auto select = weakModSelect.lock();
            const auto backup = weakBackup.lock();
            const std::string selectedMod =
                (select && select->getSelected().has_value()) ? select->getSelected()->value
                                                              : std::string("All mods");
            const bool doBackup = backup ? backup->isChecked() : false;

            utils::Concurrency::run(
                "WriteTranslations",
                [this, weakGenButton, resultCellPtr, selectedMod,
                 doBackup](utils::CoroutineScope& scope) {
                    const std::string result =
                        models::translations::TranslationFileWriter::writeNewTranslationFiles(
                            selectedMod, doBackup);
                    scope.launchOnGLThread([this, weakGenButton, resultCellPtr, result]() {
                        gdx::Stage* currentStage = getStage();
                        if (currentStage == nullptr) {
                            return; // Guard width in case the user closed Options in the meantime.
                        }
                        auto resultLabel = std::make_shared<components::widgets::WrappableLabel>(
                            result, currentStage->getWidth() / 2.0f, gdx::Color::GOLD);
                        resultLabel->setWrap(true);
                        const float labelHeight = resultLabel->getHeight() > 0.0f
                                                      ? resultLabel->getHeight()
                                                      : resultLabel->getPrefHeight();
                        if (resultCellPtr != nullptr) {
                            resultCellPtr->minHeight(labelHeight + 10.0f);
                            OptionsPopupHelpers::setTableCellActor(*this, *resultCellPtr,
                                                                   resultLabel);
                        }
                        if (auto btn = weakGenButton.lock()) {
                            btn->setText(models::translations::tr("Generate translation files"));
                            components::extensions::enable(*btn);
                        }
                    });
                });
        });
}

void AdvancedTab::addScreenhotGeneration() {
    if (!game.files || !game.files->getSave("ScreenshotGenerationGame").exists()) {
        return;
    }

    auto generateScreenshotsButton = components::extensions::toTextButton("Generate screenshots");
    std::weak_ptr<gdx::TextButton> weakButton = generateScreenshotsButton;

    components::input::onActivation(*generateScreenshotsButton, [this, weakButton]() {
        if (auto btn = weakButton.lock()) {
            btn->setText(models::translations::tr(Constants::working));
        }
        utils::Concurrency::run("GenerateScreenshot", [this](utils::CoroutineScope& scope) {
            const std::string extraImagesLocation = "../../extraImages";
            using ScreenSize = models::metadata::GameSettings::ScreenSize;
            // Advance y by 2 for every screenshot so each capture remains centered.
            std::vector<ScreenshotConfig> configs = {
                ScreenshotConfig{630, 500, ScreenSize::Medium,
                                 extraImagesLocation + "/itch.io image.png",
                                 logic::map::HexCoord(-2, 2), false},
                ScreenshotConfig{1280, 640, ScreenSize::Medium,
                                 extraImagesLocation + "/GithubPreviewImage.png",
                                 logic::map::HexCoord(-2, 4), true},
                ScreenshotConfig{1024, 500, ScreenSize::Medium,
                                 extraImagesLocation + "/Feature graphic - Google Play.png",
                                 logic::map::HexCoord(-2, 6), true},
                ScreenshotConfig{
                    1024, 500, ScreenSize::Medium,
                    "../../fastlane/metadata/android/en-US/images/featureGraphic.png",
                    logic::map::HexCoord(-2, 8), true}
            };
            generateScreenshots(scope, settings, std::move(configs));
        });
    });

    add(generateScreenshotsButton).colspan(2).row();
}

void AdvancedTab::generateScreenshots(utils::CoroutineScope& scope,
                                      models::metadata::GameSettings& targetSettings,
                                      std::vector<ScreenshotConfig> configs) {
    if (configs.empty()) {
        return;
    }
    const ScreenshotConfig currentConfig = configs.front();

    scope.launchOnGLThread([this, &targetSettings, configs = std::move(configs),
                            currentConfig](utils::CoroutineScope& glScope) mutable {
        if (!game.files) {
            return;
        }
        auto screenshotGame =
            std::make_shared<logic::GameInfo>(game.files->loadGameByName("ScreenshotGenerationGame"));
        targetSettings.screenSize = currentConfig.screenSize;
        auto newScreen = game.loadGame(screenshotGame);

        const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
        if (newScreen && hooks.prepareWorldScreenForScreenshot) {
            hooks.prepareWorldScreenForScreenshot(*newScreen,
                                                  currentConfig.width,
                                                  currentConfig.height,
                                                  currentConfig.centerTile,
                                                  currentConfig.attackCity);
        }

        // Wait 300ms off the GL thread so the resized/centered world frame can render before capture,
        // then capture the frame buffer on the GL thread and continue with remaining configs.
        glScope.launchOnThreadPool([this, &targetSettings,
                                    configs = std::move(configs),
                                    currentConfig](utils::CoroutineScope& ioScope) mutable {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            ioScope.launchOnGLThread([this, &targetSettings, configs = std::move(configs),
                                      currentConfig](utils::CoroutineScope& nextScope) mutable {
                const auto captureHooks = OptionsPopupHelpers::getRuntimeHooks();
                if (captureHooks.captureScreenshotToPng) {
                    captureHooks.captureScreenshotToPng(currentConfig.width,
                                                        currentConfig.height,
                                                        currentConfig.fileLocation);
                }
                auto remaining = utils::withoutItem(configs, currentConfig);
                if (!remaining.empty()) {
                    generateScreenshots(nextScope, targetSettings, std::move(remaining));
                }
            });
        });
    });
}

void AdvancedTab::addSetUserId() {
    auto idSetLabel = components::extensions::toLabel("");
    std::weak_ptr<gdx::Label> weakLabel = idSetLabel;

    auto takeUserIdFromClipboardButton =
        components::extensions::toTextButton("Take user ID from clipboard");
    components::input::onClick(*takeUserIdFromClipboardButton, [this, weakLabel]() {
        const std::string rawClipboard =
            gdx::Gdx::isInitialized() ? gdx::Gdx::app().getClipboard().getContents()
                                      : std::string{};
        const std::string clipboardContents = gdx::str::trim(rawClipboard);
        auto label = weakLabel.lock();

        if (!clipboardContents.empty() && utils::isUUID(clipboardContents)) {
            OptionsPopupHelpers::openConfirmPopup(
                getStage(),
                "Doing this will reset your current user ID to the clipboard contents - are you sure?",
                "Take user ID from clipboard",
                [this, clipboardContents, weakLabel]() {
                    settings.multiplayer.setUserId(clipboardContents);
                    if (auto locked = weakLabel.lock()) {
                        components::extensions::setFontColor(*locked, gdx::Color::WHITE)
                            .setText(models::translations::tr("ID successfully set!"));
                    }
                },
                /*force=*/true);
            if (label) {
                label->setVisible(true);
            }
        } else if (label) {
            label->setVisible(true);
            components::extensions::setFontColor(*label, gdx::Color::RED)
                .setText(models::translations::tr("Invalid ID!"));
        }
    });

    add(takeUserIdFromClipboardButton).pad(5.0f).colspan(2).row();
    add(idSetLabel).colspan(2).row();
}

} // namespace unciv::ui::popups::options
