#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorSaveTab.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/files/MapSaver.hpp"
#include "unciv/logic/map/MapParameters.hpp"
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

std::mutex& saveTabHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapEditorSaveTab::RuntimeHooks& saveTabHooksSlot() {
    static MapEditorSaveTab::RuntimeHooks hooks;
    return hooks;
}

MapEditorSaveTab::RuntimeHooks currentSaveTabHooks() {
    std::lock_guard<std::mutex> lock(saveTabHooksMutex());
    return saveTabHooksSlot();
}

} // namespace

MapEditorSaveTab::MapEditorSaveTab(MapEditorScreen* editorScreen, float headerHeight)
    : editorScreen_(editorScreen),
      saveButton_(components::extensions::toTextButton("Save map")),
      deleteButton_(components::extensions::toTextButton("Delete map")),
      quitButton_(components::extensions::toTextButton("Exit map editor")),
      mapNameTextField_(std::make_shared<components::widgets::UncivTextField>("Map Name")) {
    const RuntimeHooks hooks = currentSaveTabHooks();
    const float toolsWidth =
        (editorScreen_ != nullptr && hooks.getToolsWidth) ? hooks.getToolsWidth(*editorScreen_)
                                                          : 400.0f;
    const float initWidth = toolsWidth - 40.0f;

    auto onSelect = [this](const gdx::FileHandle& file) { selectFile(file); };
    auto onDoubleClick = [this](const gdx::FileHandle& file) { saveHandler(file); };
    if (hooks.createFilesScroll) {
        mapFiles_ = hooks.createFilesScroll(
            initWidth, /*includeMods=*/false, std::move(onSelect), std::move(onDoubleClick));
    } else {
        mapFiles_ = createFallbackMapEditorFilesScroll(
            initWidth, /*includeMods=*/false, std::move(onSelect), std::move(onDoubleClick));
    }

    mapNameTextField_->setMaxLength(100);
    mapNameTextField_->setTextFieldFilter(
        [](const components::widgets::TextFieldWithFixes&, char ch) {
            return ch != '\\' && ch != '/';
        });
    mapNameTextField_->selectAll();
    // Do NOT take keyboard focus here; the tab is not yet visible.
    add(mapNameTextField_).pad(10.0f).fillX().row();

    auto buttonTable = std::make_shared<gdx::Table>();
    buttonTable->defaults().pad(10.0f).fillX();

    components::input::onActivation(*saveButton_, [this]() { saveHandler(std::nullopt); });
    components::input::keyShortcuts(*saveButton_).add(components::input::KeyCharAndCode::RETURN);
    components::input::onChange(*mapNameTextField_, [this](gdx::ChangeEvent*) {
        if (saveButton_) {
            components::extensions::setEnabled(
                *saveButton_, !gdx::str::isBlank(mapNameTextField_->getText()));
        }
    });
    buttonTable->add(saveButton_);

    components::input::onActivation(*deleteButton_, [this]() { deleteHandler(); });
    components::input::keyShortcuts(*deleteButton_).add(components::input::KeyCharAndCode::DEL);
    buttonTable->add(deleteButton_);

    components::input::onClick(*quitButton_, [this]() {
        const RuntimeHooks curHooks = currentSaveTabHooks();
        if (editorScreen_ != nullptr && curHooks.closeEditor) {
            curHooks.closeEditor(*editorScreen_);
        }
    });
    buttonTable->add(quitButton_);
    buttonTable->pack();

    float stageHeight = 720.0f;
    if (auto* st = resolveStage()) {
        stageHeight = st->getHeight();
    }
    const float fileTableHeight =
        stageHeight - headerHeight - mapNameTextField_->getPrefHeight() - buttonTable->getHeight() -
        22.0f;
    if (mapFiles_.widget) {
        add(mapFiles_.widget).height(fileTableHeight).fillX().row();
    }
    add(buttonTable).row();
}

void MapEditorSaveTab::setSaveButton(bool enabled) {
    if (!saveButton_) return;
    components::extensions::setEnabled(*saveButton_, enabled);
    saveButton_->setText(models::translations::tr(enabled ? "Save map" : Constants::working));
}

void MapEditorSaveTab::saveHandler(const std::optional<gdx::FileHandle>& mapFile) {
    if (!mapNameTextField_) return;
    if (mapFile.has_value()) {
        mapNameTextField_->setText(mapFile->name());
    }
    const std::string mapName = mapNameTextField_->getText();
    if (gdx::str::isBlank(mapName)) return;

    const RuntimeHooks hooks = currentSaveTabHooks();
    if (editorScreen_ != nullptr && hooks.getTileMap) {
        if (auto* tileMap = hooks.getTileMap(*editorScreen_)) {
            tileMap->mapParameters.name = mapName;
            tileMap->mapParameters.type = logic::map::MapGeneratedMainType::custom;
            if (hooks.getDescriptionText) {
                tileMap->description = hooks.getDescriptionText(*editorScreen_);
            }
        }
    }

    setSaveButton(false);
    auto jobBlock = [this, mapName](utils::CoroutineScope& scope) {
        saverThread(scope, mapName);
    };
    if (editorScreen_ != nullptr && hooks.startBackgroundJob) {
        hooks.startBackgroundJob(*editorScreen_, "MapSaver", /*isDaemon=*/false, std::move(jobBlock));
    } else {
        utils::CoroutineScope scope(utils::Dispatcher::NON_DAEMON());
        utils::Concurrency::run(
            std::optional<std::string_view>("MapSaver"), scope, std::move(jobBlock));
    }
}

void MapEditorSaveTab::deleteHandler() {
    if (!chosenMap_.has_value()) return;
    const RuntimeHooks hooks = currentSaveTabHooks();
    auto doDelete = [this]() {
        if (chosenMap_.has_value()) {
            chosenMap_->deleteFile();
        }
        if (mapFiles_.updateMaps) {
            mapFiles_.updateMaps();
        }
    };
    if (editorScreen_ != nullptr && hooks.showConfirmPopup) {
        hooks.showConfirmPopup(*editorScreen_,
                               "Are you sure you want to delete this map?",
                               "Delete map",
                               std::move(doDelete));
    }
}

void MapEditorSaveTab::activated(int /*index*/,
                                 const std::string& /*caption*/,
                                 components::widgets::TabbedPager& pager) {
    pager.setScrollDisabled(true);
    const RuntimeHooks hooks = currentSaveTabHooks();
    if (editorScreen_ != nullptr && hooks.enableKeyboardPanningListener) {
        hooks.enableKeyboardPanningListener(*editorScreen_, false);
    }
    if (mapFiles_.updateMaps) {
        mapFiles_.updateMaps();
    }
    selectFile(std::nullopt);
}

void MapEditorSaveTab::deactivated(int /*index*/,
                                   const std::string& /*caption*/,
                                   components::widgets::TabbedPager& pager) {
    const RuntimeHooks hooks = currentSaveTabHooks();
    if (editorScreen_ != nullptr && hooks.enableKeyboardPanningListener) {
        hooks.enableKeyboardPanningListener(*editorScreen_, true);
    }
    pager.setScrollDisabled(false);
    if (auto* st = resolveStage()) {
        st->setKeyboardFocus(nullptr);
    }
}

void MapEditorSaveTab::selectFile(std::optional<gdx::FileHandle> file) {
    chosenMap_ = std::move(file);
    std::string nextName;
    if (chosenMap_.has_value()) {
        nextName = chosenMap_->name();
    } else {
        const RuntimeHooks hooks = currentSaveTabHooks();
        if (editorScreen_ != nullptr && hooks.getTileMap) {
            if (const auto* tileMap = hooks.getTileMap(*editorScreen_)) {
                nextName = tileMap->mapParameters.name;
            }
        }
    }
    if (gdx::str::isBlank(nextName)) {
        nextName = models::translations::tr("My new map");
    }

    if (mapNameTextField_) {
        mapNameTextField_->setText(nextName);
        // Set caret to end of text without active selection (mirrors setSelection(Int.MAX_VALUE, Int.MAX_VALUE))
        const int endPos = static_cast<int>(mapNameTextField_->getText().size());
        mapNameTextField_->setHasSelection(false);
        mapNameTextField_->setSelectionStart(endPos);
        mapNameTextField_->setCursorPosition(endPos);
        if (auto* st = resolveStage()) {
            st->setKeyboardFocus(mapNameTextField_.get());
        }
    }

    if (saveButton_) {
        components::extensions::setEnabled(*saveButton_, true);
    }
    const bool hasFile = chosenMap_.has_value();
    if (deleteButton_) {
        components::extensions::setEnabled(*deleteButton_, hasFile);
        deleteButton_->setColor(hasFile ? gdx::Color::SCARLET : gdx::Color::BROWN);
    }
}

void MapEditorSaveTab::saverThread(utils::CoroutineScope& scope, const std::string& mapName) {
    try {
        const RuntimeHooks hooks = currentSaveTabHooks();
        logic::map::TileMap mapToSave;
        if (editorScreen_ != nullptr && hooks.getMapCloneForSave) {
            mapToSave = hooks.getMapCloneForSave(*editorScreen_);
        } else if (editorScreen_ != nullptr && hooks.getTileMap) {
            if (const auto* tileMap = hooks.getTileMap(*editorScreen_)) {
                mapToSave = tileMap->clone();
                mapToSave.setTransients(nullptr, /*setUnitCivTransients=*/false);
            }
        }
        if (!scope.isActive()) return;
        mapToSave.assignContinents(logic::map::TileMap::AssignContinentsMode::Reassign);
        if (!scope.isActive()) return;
        logic::files::MapSaver::saveMap(mapName, mapToSave);
        utils::Concurrency::runOnGLThread([this]() {
            showToast("Map saved successfully!");
            const RuntimeHooks glHooks = currentSaveTabHooks();
            if (editorScreen_ != nullptr && glHooks.setIsDirty) {
                glHooks.setIsDirty(*editorScreen_, false);
            }
            setSaveButton(true);
        });
    } catch (const std::exception& ex) {
        utils::Log::error("Failed to save map", ex);
        utils::Concurrency::runOnGLThread([this]() {
            const RuntimeHooks glHooks = currentSaveTabHooks();
            if (editorScreen_ != nullptr && glHooks.showErrorPopup) {
                glHooks.showErrorPopup(
                    "It looks like your map can't be saved!", *editorScreen_, /*force=*/true);
            }
            setSaveButton(true);
        });
    } catch (...) {
        utils::Log::error("Failed to save map", std::current_exception());
        utils::Concurrency::runOnGLThread([this]() {
            const RuntimeHooks glHooks = currentSaveTabHooks();
            if (editorScreen_ != nullptr && glHooks.showErrorPopup) {
                glHooks.showErrorPopup(
                    "It looks like your map can't be saved!", *editorScreen_, /*force=*/true);
            }
            setSaveButton(true);
        });
    }
}

gdx::Stage* MapEditorSaveTab::resolveStage() const {
    const RuntimeHooks hooks = currentSaveTabHooks();
    if (editorScreen_ != nullptr && hooks.getStage) {
        return hooks.getStage(*editorScreen_);
    }
    return getStage();
}

void MapEditorSaveTab::showToast(const std::string& message, std::int64_t timeMs) const {
    const RuntimeHooks hooks = currentSaveTabHooks();
    if (editorScreen_ != nullptr && hooks.showToast) {
        hooks.showToast(message, *editorScreen_, timeMs);
    }
}

void MapEditorSaveTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(saveTabHooksMutex());
    saveTabHooksSlot() = std::move(hooks);
}

MapEditorSaveTab::RuntimeHooks MapEditorSaveTab::getRuntimeHooks() {
    return currentSaveTabHooks();
}

void MapEditorSaveTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(saveTabHooksMutex());
    saveTabHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::mapeditorscreen::tabs
