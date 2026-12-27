#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorOptionsTab.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/files/FileChooser.hpp"
#include "unciv/logic/files/MapSaver.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/utils/Log.hpp"

#include <exception>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen::tabs {

namespace {

std::mutex& optionsTabHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapEditorOptionsTab::RuntimeHooks& optionsTabHooksSlot() {
    static MapEditorOptionsTab::RuntimeHooks hooks;
    return hooks;
}

MapEditorOptionsTab::RuntimeHooks currentOptionsTabHooks() {
    std::lock_guard<std::mutex> lock(optionsTabHooksMutex());
    return optionsTabHooksSlot();
}

} // namespace

const std::array<MapEditorOptionsTab::TileMatchFuzziness,
                 MapEditorOptionsTab::TILE_MATCH_FUZZINESS_COUNT>&
MapEditorOptionsTab::tileMatchFuzzinessEntries() {
    static const std::array<TileMatchFuzziness, TILE_MATCH_FUZZINESS_COUNT> kEntries = {
        TileMatchFuzziness::CompleteMatch,
        TileMatchFuzziness::NoImprovement,
        TileMatchFuzziness::BaseAndFeatures,
        TileMatchFuzziness::BaseTerrain,
        TileMatchFuzziness::LandOrWater
    };
    return kEntries;
}

const std::string& MapEditorOptionsTab::tileMatchFuzzinessLabel(TileMatchFuzziness value) {
    static const std::string kCompleteMatch = "Complete match";
    static const std::string kNoImprovement = "Except improvements";
    static const std::string kBaseAndFeatures = "Base and terrain features";
    static const std::string kBaseTerrain = "Base terrain only";
    static const std::string kLandOrWater = "Land or water only";
    switch (value) {
        case TileMatchFuzziness::CompleteMatch:
            return kCompleteMatch;
        case TileMatchFuzziness::NoImprovement:
            return kNoImprovement;
        case TileMatchFuzziness::BaseAndFeatures:
            return kBaseAndFeatures;
        case TileMatchFuzziness::BaseTerrain:
            return kBaseTerrain;
        case TileMatchFuzziness::LandOrWater:
            return kLandOrWater;
    }
    return kCompleteMatch;
}

MapEditorOptionsTab::MapEditorOptionsTab(MapEditorScreen* editorScreen)
    : editorScreen_(editorScreen),
      seedLabel_(components::extensions::toLabel("", gdx::Color::GOLD)),
      copySeedButton_(components::extensions::toTextButton("Copy to clipboard")),
      copyMapButton_(components::extensions::toTextButton("Copy to clipboard")),
      pasteMapButton_(components::extensions::toTextButton("Load copied data")),
      overlayFileButton_(std::make_shared<gdx::TextButton>("")) {
    const RuntimeHooks hooks = currentOptionsTabHooks();

    top();
    defaults().pad(10.0f);

    add(components::extensions::toLabel("Tile Matching Criteria", gdx::Color::GOLD)).row();
    for (TileMatchFuzziness option : tileMatchFuzzinessEntries()) {
        auto check = components::extensions::toCheckBox(
            tileMatchFuzzinessLabel(option),
            option == tileMatchFuzziness_,
            [this, option](bool) { tileMatchFuzziness_ = option; });
        add(check).row();
        tileMatchGroup_.add(check);
    }
    components::extensions::addSeparator(*this, gdx::Color::GRAY);

    add(seedLabel_).row();
    add(copySeedButton_).row();
    components::input::onClick(*copySeedButton_, [this]() {
        gdx::Gdx::app().getClipboard().setContents(seedToCopy_);
    });
    components::extensions::addSeparator(*this, gdx::Color::GRAY);

    add(components::extensions::toLabel("Map copy and paste", gdx::Color::GOLD)).row();
    components::input::onActivation(*copyMapButton_, [this]() { copyHandler(); });
    components::input::keyShortcuts(*copyMapButton_)
        .add(components::input::KeyCharAndCode::ctrl('c'));
    components::input::onActivation(*pasteMapButton_, [this]() { pasteHandler(); });
    components::input::keyShortcuts(*pasteMapButton_)
        .add(components::input::KeyCharAndCode::ctrl('v'));

    auto copyPasteRow = std::make_shared<gdx::Table>();
    copyPasteRow->add(copyMapButton_).padRight(15.0f);
    copyPasteRow->add(pasteMapButton_);
    add(copyPasteRow).row();

    auto wesnothButton = components::extensions::toTextButton("Import a Wesnoth map");
    components::input::onActivation(*wesnothButton, [this]() {
        const RuntimeHooks activeHooks = currentOptionsTabHooks();
        if (editorScreen_ != nullptr && activeHooks.importWesnothMap) {
            activeHooks.importWesnothMap(*editorScreen_);
        }
    });
    add(wesnothButton).row();

    auto odImportButton = components::extensions::toTextButton("Import an Open Doctrines map");
    components::input::onActivation(*odImportButton, [this]() {
        const RuntimeHooks activeHooks = currentOptionsTabHooks();
        if (editorScreen_ != nullptr && activeHooks.importOdMap) {
            activeHooks.importOdMap(*editorScreen_);
        }
    });
    add(odImportButton).row();

    auto odExportButton = components::extensions::toTextButton("Export as an Open Doctrines map");
    components::input::onActivation(*odExportButton, [this]() {
        const RuntimeHooks activeHooks = currentOptionsTabHooks();
        if (editorScreen_ != nullptr && activeHooks.exportOdMap) {
            activeHooks.exportOdMap(*editorScreen_);
        }
    });
    add(odExportButton);
    components::extensions::addSeparator(*this, gdx::Color::GRAY);

    bool initialWorldWrap = false;
    if (editorScreen_ != nullptr && hooks.getTileMap) {
        if (auto* tileMap = hooks.getTileMap(*editorScreen_)) {
            initialWorldWrap = tileMap->mapParameters.worldWrap;
        }
    }
    worldWrapCheckBox_ = components::extensions::toCheckBox(
        "Current map: World Wrap",
        initialWorldWrap,
        [this](bool checked) {
            const RuntimeHooks activeHooks = currentOptionsTabHooks();
            if (editorScreen_ != nullptr && activeHooks.setWorldWrap) {
                activeHooks.setWorldWrap(*editorScreen_, checked);
            }
        });
    add(worldWrapCheckBox_).growX().row();
    components::extensions::addSeparator(*this, gdx::Color::GRAY);

    add(components::extensions::toLabel("Overlay image", gdx::Color::GOLD)).row();
    showOverlayFileName();
    components::input::onClick(*overlayFileButton_, [this]() {
        gdx::Stage* targetStage = resolveStage();
        if (targetStage == nullptr) return;
        const RuntimeHooks activeHooks = currentOptionsTabHooks();
        std::optional<gdx::FileHandle> currentOverlay;
        if (editorScreen_ != nullptr && activeHooks.getOverlayFile) {
            currentOverlay = activeHooks.getOverlayFile(*editorScreen_);
        }
        auto dialog = logic::files::FileChooser::createLoadDialog(
            *targetStage,
            std::string("Choose an image"),
            currentOverlay,
            [this](bool success, const gdx::FileHandle& file) {
                if (!success) return;
                const RuntimeHooks innerHooks = currentOptionsTabHooks();
                if (editorScreen_ != nullptr && innerHooks.setOverlayFile) {
                    innerHooks.setOverlayFile(*editorScreen_, file);
                }
                showOverlayFileName();
            });
        dialog->setFilter(logic::files::FileChooser::createExtensionFilter({"png", "jpg", "jpeg"}));
        dialog->open();
    });
    add(overlayFileButton_).fillX().row();

    float initialOverlayAlpha = 0.33f;
    if (editorScreen_ != nullptr && hooks.getOverlayAlpha) {
        initialOverlayAlpha = hooks.getOverlayAlpha(*editorScreen_);
    }
    overlayAlphaSlider_ = std::make_shared<components::widgets::UncivSlider>(
        0.0f,
        1.0f,
        0.05f,
        /*vertical=*/false,
        /*plusMinus=*/true,
        initialOverlayAlpha,
        models::UncivSound::Slider,
        components::widgets::UncivSlider::TipType::Permanent,
        nullptr,
        [this](float value) {
            const RuntimeHooks activeHooks = currentOptionsTabHooks();
            if (editorScreen_ != nullptr && activeHooks.setOverlayAlpha) {
                activeHooks.setOverlayAlpha(*editorScreen_, value);
            }
        });

    auto alphaRow = std::make_shared<gdx::Table>();
    alphaRow->add(components::extensions::toLabel(
                      "Overlay opacity:",
                      gdx::Color::WHITE,
                      Constants::defaultFontSize,
                      gdx::Align::left))
        .left();
    alphaRow->add(overlayAlphaSlider_).right();
    add(alphaRow).row();
}

void MapEditorOptionsTab::copyHandler() {
    if (editorScreen_ == nullptr) return;
    const RuntimeHooks hooks = currentOptionsTabHooks();
    if (hooks.getMapCloneForSave) {
        logic::map::TileMap clone = hooks.getMapCloneForSave(*editorScreen_);
        gdx::Gdx::app().getClipboard().setContents(logic::files::MapSaver::mapToSavedString(clone));
        return;
    }
    if (hooks.getTileMap) {
        if (auto* tileMap = hooks.getTileMap(*editorScreen_)) {
            logic::map::TileMap clone = tileMap->clone();
            clone.setTransients(nullptr, /*setUnitCivTransients=*/false);
            gdx::Gdx::app().getClipboard().setContents(
                logic::files::MapSaver::mapToSavedString(clone));
        }
    }
}

void MapEditorOptionsTab::pasteHandler() {
    try {
        const std::string clipboardContentsString =
            gdx::str::trim(gdx::Gdx::app().getClipboard().getContents());
        logic::map::TileMap loadedMap =
            logic::files::MapSaver::mapFromSavedString(clipboardContentsString);
        const RuntimeHooks hooks = currentOptionsTabHooks();
        if (editorScreen_ != nullptr && hooks.loadMap) {
            hooks.loadMap(*editorScreen_, std::move(loadedMap));
        }
    } catch (const std::exception& ex) {
        utils::Log::error("Could not load map", ex);
        showToast("Could not load map!");
    } catch (...) {
        utils::Log::error("Could not load map", std::current_exception());
        showToast("Could not load map!");
    }
}

void MapEditorOptionsTab::showOverlayFileName() {
    if (!overlayFileButton_) return;
    std::optional<gdx::FileHandle> overlayFile;
    const RuntimeHooks hooks = currentOptionsTabHooks();
    if (editorScreen_ != nullptr && hooks.getOverlayFile) {
        overlayFile = hooks.getOverlayFile(*editorScreen_);
    }

    if (!overlayFile.has_value()) {
        overlayFileButton_->setText(models::translations::tr("Click to choose a file"));
        if (auto lbl = overlayFileButton_->getLabel()) {
            lbl->getStyle().fontColor.a = 0.5f;
        }
    } else {
        overlayFileButton_->setText(overlayFile->path());
        if (auto lbl = overlayFileButton_->getLabel()) {
            lbl->getStyle().fontColor.a = 1.0f;
        }
    }
}

bool MapEditorOptionsTab::canChangeWorldWrap() const {
    if (editorScreen_ == nullptr) return false;
    const RuntimeHooks hooks = currentOptionsTabHooks();
    if (!hooks.getTileMap) return false;
    const auto* tileMap = hooks.getTileMap(*editorScreen_);
    if (tileMap == nullptr) return false;

    const auto& params = tileMap->mapParameters;
    // Cannot change for hexagonal at all, as non-ww must always have an odd number of columns
    // and ww must have an even number of columns.
    if (params.shape != logic::map::MapShape::rectangular) return false;
    // Too small?
    if (params.mapSize.radius < logic::map::MapSize::Tiny().radius) return false;
    // Even-width rectangular maps have no problems, though that is not always saved in mapSize.
    if (params.mapSize.width % 2 == 0) return true;
    // The recorded width may have been reduced to even by the TileMap constructor.
    // In such a case we allow turning WW off, and editorScreen.setWorldWrap will fix the width.
    return params.worldWrap;
}

void MapEditorOptionsTab::update() {
    components::extensions::setEnabled(
        *pasteMapButton_, gdx::Gdx::app().getClipboard().hasContents());
    bool currentWorldWrap = false;
    const RuntimeHooks hooks = currentOptionsTabHooks();
    if (editorScreen_ != nullptr && hooks.getTileMap) {
        if (const auto* tileMap = hooks.getTileMap(*editorScreen_)) {
            currentWorldWrap = tileMap->mapParameters.worldWrap;
        }
    }
    worldWrapCheckBox_->setChecked(currentWorldWrap);
    worldWrapCheckBox_->setDisabled(!canChangeWorldWrap());
    showOverlayFileName();
}

void MapEditorOptionsTab::activated(int index,
                                    const std::string& caption,
                                    components::widgets::TabbedPager& pager) {
    (void)index;
    (void)caption;
    (void)pager;

    const RuntimeHooks hooks = currentOptionsTabHooks();
    if (editorScreen_ != nullptr && hooks.getTileMap) {
        if (const auto* tileMap = hooks.getTileMap(*editorScreen_)) {
            seedToCopy_ = std::to_string(tileMap->mapParameters.seed);
        }
    }
    seedLabel_->setText(models::translations::tr("Current map RNG seed: [" + seedToCopy_ + "]"));
    update();
    if (editorScreen_ != nullptr && hooks.getOverlayAlpha) {
        overlayAlphaSlider_->setValue(hooks.getOverlayAlpha(*editorScreen_));
    }
}

void MapEditorOptionsTab::deactivated(int index,
                                      const std::string& caption,
                                      components::widgets::TabbedPager& pager) {
    (void)index;
    (void)caption;
    (void)pager;

    const RuntimeHooks hooks = currentOptionsTabHooks();
    if (editorScreen_ != nullptr && hooks.setTileMatchFuzziness) {
        hooks.setTileMatchFuzziness(*editorScreen_, tileMatchFuzziness_);
    }
}

gdx::Stage* MapEditorOptionsTab::resolveStage() const {
    if (gdx::Stage* ownStage = getStage()) return ownStage;
    const RuntimeHooks hooks = currentOptionsTabHooks();
    if (editorScreen_ != nullptr && hooks.getStage) {
        return hooks.getStage(*editorScreen_);
    }
    return nullptr;
}

void MapEditorOptionsTab::showToast(const std::string& message, std::int64_t timeMs) const {
    const RuntimeHooks hooks = currentOptionsTabHooks();
    if (editorScreen_ != nullptr && hooks.showToast) {
        hooks.showToast(message, *editorScreen_, timeMs);
    }
}

void MapEditorOptionsTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(optionsTabHooksMutex());
    optionsTabHooksSlot() = std::move(hooks);
}

MapEditorOptionsTab::RuntimeHooks MapEditorOptionsTab::getRuntimeHooks() {
    return currentOptionsTabHooks();
}

void MapEditorOptionsTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(optionsTabHooksMutex());
    optionsTabHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::mapeditorscreen::tabs
