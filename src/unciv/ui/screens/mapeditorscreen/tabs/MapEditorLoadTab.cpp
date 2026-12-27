#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorLoadTab.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/files/MapSaver.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::screens::mapeditorscreen::tabs {

namespace {

std::mutex& loadTabHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapEditorLoadTab::RuntimeHooks& loadTabHooksSlot() {
    static MapEditorLoadTab::RuntimeHooks hooks;
    return hooks;
}

MapEditorLoadTab::RuntimeHooks currentLoadTabHooks() {
    std::lock_guard<std::mutex> lock(loadTabHooksMutex());
    return loadTabHooksSlot();
}

/**
 * Standalone fallback mirroring `MapEditorFilesScroll` + `VerticalFileListScrollPane`.
 */
class FallbackMapEditorFilesScroll : public gdx::ScrollPane {
public:
    struct ListEntry {
        std::string mod;
        gdx::FileHandle file;
    };

    FallbackMapEditorFilesScroll(float initWidth,
                                 bool includeMods,
                                 std::function<void(const gdx::FileHandle&)> selectAction,
                                 std::function<void(const gdx::FileHandle&)> doubleClickAction)
        : existingSavesTable_(std::make_shared<gdx::Table>()),
          includeMods_(includeMods),
          selectAction_(std::move(selectAction)),
          doubleClickAction_(std::move(doubleClickAction)) {
        setActor(existingSavesTable_);
        setOverscroll(false, true);
        existingSavesTable_->defaults().pad(5.0f).maxWidth(initWidth);
    }

    void updateMaps() {
        std::vector<ListEntry> sortedFiles;

        auto localMaps = logic::files::MapSaver::getMaps();
        std::sort(localMaps.begin(),
                  localMaps.end(),
                  [](const gdx::FileHandle& a, const gdx::FileHandle& b) {
                      return a.lastModified() > b.lastModified();
                  });
        sortedFiles.reserve(localMaps.size());
        for (auto& file : localMaps) {
            sortedFiles.push_back(ListEntry{"", std::move(file)});
        }

        if (includeMods_) {
            const auto& cache = models::ruleset::RulesetCache::instance();
            for (const auto& [rulesetName, ruleset] : cache) {
                (void)rulesetName;
                if (!ruleset.folderLocation.has_value()) continue;
                const gdx::FileHandle& modFolder = *ruleset.folderLocation;
                const gdx::FileHandle mapsFolder =
                    modFolder.child(logic::files::MapSaver::mapsFolder);
                if (!mapsFolder.exists()) continue;
                auto modMaps = mapsFolder.list();
                std::sort(modMaps.begin(),
                          modMaps.end(),
                          [](const gdx::FileHandle& a, const gdx::FileHandle& b) {
                              return a.name() < b.name();
                          });
                const std::string modName = modFolder.name();
                for (auto& file : modMaps) {
                    sortedFiles.push_back(ListEntry{modName, std::move(file)});
                }
            }
        }

        existingSavesTable_->clearChildren();
        existingSavesTable_->clearActions();

        std::string lastMod;
        for (const auto& entry : sortedFiles) {
            if (entry.mod != lastMod) {
                // One header per Mod
                auto headerTable = std::make_shared<gdx::Table>();
                headerTable->add(images::ImageGetter::getDot(gdx::Color::LIGHT_GRAY))
                    .minHeight(2.0f)
                    .minWidth(15.0f);
                auto& labelCell =
                    headerTable->add(components::extensions::toLabel(entry.mod, gdx::Color::LIGHT_GRAY))
                        .left();
                components::extensions::pad(labelCell, 0.0f, 2.0f);
                headerTable->add(images::ImageGetter::getDot(gdx::Color::LIGHT_GRAY))
                    .minHeight(2.0f)
                    .growX()
                    .row();
                existingSavesTable_->add(headerTable).growX().row();
                lastMod = entry.mod;
            }

            auto fileButton = std::make_shared<gdx::TextButton>(entry.file.name());
            const gdx::FileHandle fileCopy = entry.file;
            components::input::onClick(*fileButton, [this, fileCopy]() {
                if (selectAction_) selectAction_(fileCopy);
            });
            components::input::onDoubleClick(*fileButton, [this, fileCopy]() {
                if (doubleClickAction_) doubleClickAction_(fileCopy);
            });
            existingSavesTable_->add(fileButton).growX().row();
        }

        existingSavesTable_->layout();
    }

    bool noMapsAvailable() const {
        if (!logic::files::MapSaver::getMaps().empty()) return false;
        if (!includeMods_) return true;
        const auto& cache = models::ruleset::RulesetCache::instance();
        for (const auto& [rulesetName, ruleset] : cache) {
            (void)rulesetName;
            if (!ruleset.folderLocation.has_value()) continue;
            const gdx::FileHandle mapsFolder =
                ruleset.folderLocation->child(logic::files::MapSaver::mapsFolder);
            if (mapsFolder.exists() && !mapsFolder.list().empty()) return false;
        }
        return true;
    }

private:
    std::shared_ptr<gdx::Table> existingSavesTable_;
    bool includeMods_ = false;
    std::function<void(const gdx::FileHandle&)> selectAction_;
    std::function<void(const gdx::FileHandle&)> doubleClickAction_;
};

} // namespace

MapEditorFilesScrollHandle createFallbackMapEditorFilesScroll(
    float initWidth,
    bool includeMods,
    std::function<void(const gdx::FileHandle&)> selectAction,
    std::function<void(const gdx::FileHandle&)> doubleClickAction) {
    auto fallback = std::make_shared<FallbackMapEditorFilesScroll>(
        initWidth, includeMods, std::move(selectAction), std::move(doubleClickAction));
    MapEditorFilesScrollHandle handle;
    handle.widget = fallback;
    handle.updateMaps = [fallback]() { fallback->updateMaps(); };
    handle.noMapsAvailable = [fallback]() { return fallback->noMapsAvailable(); };
    return handle;
}

MapEditorLoadTab::MapEditorLoadTab(MapEditorScreen* editorScreen, float headerHeight)
    : editorScreen_(editorScreen),
      loadButton_(components::extensions::toTextButton("Load map")),
      deleteButton_(components::extensions::toTextButton("Delete map")) {
    const RuntimeHooks hooks = currentLoadTabHooks();
    const float toolsWidth =
        (editorScreen_ != nullptr && hooks.getToolsWidth) ? hooks.getToolsWidth(*editorScreen_)
                                                          : 400.0f;
    const float initWidth = toolsWidth - 20.0f;

    auto onSelect = [this](const gdx::FileHandle& file) { selectFile(file); };
    auto onDoubleClick = [this](const gdx::FileHandle& file) { loadHandler(file); };
    if (hooks.createFilesScroll) {
        mapFiles_ = hooks.createFilesScroll(
            initWidth, /*includeMods=*/true, std::move(onSelect), std::move(onDoubleClick));
    } else {
        mapFiles_ = createFallbackMapEditorFilesScroll(
            initWidth, /*includeMods=*/true, std::move(onSelect), std::move(onDoubleClick));
    }

    auto buttonTable = std::make_shared<gdx::Table>();
    buttonTable->defaults().pad(10.0f).fillX();

    components::input::onActivation(*loadButton_, [this]() {
        if (chosenMap_.has_value()) {
            loadHandler(*chosenMap_);
        }
    });
    components::input::keyShortcuts(*loadButton_).add(components::input::KeyCharAndCode::RETURN);
    buttonTable->add(loadButton_);

    components::input::onActivation(*deleteButton_, [this]() { deleteHandler(); });
    components::input::keyShortcuts(*deleteButton_).add(components::input::KeyCharAndCode::DEL);
    buttonTable->add(deleteButton_);
    buttonTable->pack();

    float stageHeight = 720.0f;
    if (auto* st = resolveStage()) {
        stageHeight = st->getHeight();
    }
    const float fileTableHeight = stageHeight - headerHeight - buttonTable->getHeight() - 2.0f;
    if (mapFiles_.widget) {
        add(mapFiles_.widget).size(initWidth, fileTableHeight).padTop(10.0f).row();
    }
    add(buttonTable).row();
}

void MapEditorLoadTab::loadHandler(const gdx::FileHandle& mapFile) {
    auto launchLoad = [this, mapFile]() {
        const RuntimeHooks hooks = currentLoadTabHooks();
        auto jobBlock = [this, mapFile](utils::CoroutineScope& scope) {
            loaderThread(scope, mapFile);
        };
        if (editorScreen_ != nullptr && hooks.startBackgroundJob) {
            hooks.startBackgroundJob(*editorScreen_, "MapLoader", /*isDaemon=*/true, std::move(jobBlock));
        } else {
            utils::CoroutineScope scope(utils::Dispatcher::DAEMON());
            utils::Concurrency::run(
                std::optional<std::string_view>("MapLoader"), scope, std::move(jobBlock));
        }
    };

    const RuntimeHooks hooks = currentLoadTabHooks();
    if (editorScreen_ != nullptr && hooks.askIfDirtyForLoad) {
        hooks.askIfDirtyForLoad(*editorScreen_, std::move(launchLoad));
    } else {
        launchLoad();
    }
}

void MapEditorLoadTab::deleteHandler() {
    if (!chosenMap_.has_value()) return;
    const RuntimeHooks hooks = currentLoadTabHooks();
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

void MapEditorLoadTab::activated(int /*index*/,
                                 const std::string& /*caption*/,
                                 components::widgets::TabbedPager& pager) {
    pager.setScrollDisabled(true);
    const RuntimeHooks hooks = currentLoadTabHooks();
    if (editorScreen_ != nullptr && hooks.enableKeyboardPanningListener) {
        hooks.enableKeyboardPanningListener(*editorScreen_, false);
    }
    if (mapFiles_.updateMaps) {
        mapFiles_.updateMaps();
    }
    selectFile(std::nullopt);
}

void MapEditorLoadTab::deactivated(int /*index*/,
                                   const std::string& /*caption*/,
                                   components::widgets::TabbedPager& pager) {
    const RuntimeHooks hooks = currentLoadTabHooks();
    if (editorScreen_ != nullptr && hooks.enableKeyboardPanningListener) {
        hooks.enableKeyboardPanningListener(*editorScreen_, true);
    }
    pager.setScrollDisabled(false);
}

void MapEditorLoadTab::selectFile(std::optional<gdx::FileHandle> file) {
    chosenMap_ = std::move(file);
    const bool hasFile = chosenMap_.has_value();
    if (loadButton_) {
        components::extensions::setEnabled(*loadButton_, hasFile);
    }
    if (deleteButton_) {
        components::extensions::setEnabled(*deleteButton_, hasFile);
        deleteButton_->setColor(hasFile ? gdx::Color::SCARLET : gdx::Color::BROWN);
    }
}

void MapEditorLoadTab::loaderThread(utils::CoroutineScope& scope, const gdx::FileHandle& mapFile) {
    // Shared popup closer is accessed only on the GL thread; needPopup prevents late open
    // if loadMap fails before the GL runnable executes.
    auto popupCloser = std::make_shared<std::function<void()>>();
    auto needPopup = std::make_shared<std::atomic<bool>>(true);
    const std::string mapFileDisplay = mapFile.path();

    utils::Concurrency::runOnGLThread([this, needPopup, popupCloser]() {
        if (!needPopup->load()) return;
        const RuntimeHooks hooks = currentLoadTabHooks();
        if (editorScreen_ != nullptr && hooks.openLoadingPopup) {
            *popupCloser = hooks.openLoadingPopup(*editorScreen_);
        }
    });

    try {
        auto map = std::make_shared<logic::map::TileMap>(logic::files::MapSaver::loadMap(mapFile));
        if (!scope.isActive()) return;

        // For deprecated maps, set the base ruleset field if it is still saved in the mods field
        auto& cache = models::ruleset::RulesetCache::instance();
        std::optional<std::string> modBaseRuleset;
        for (const auto& modName : map->mapParameters.mods) {
            const auto* cached = cache.get(modName);
            if (cached != nullptr && cached->modOptions.isBaseRuleset) {
                modBaseRuleset = modName;
                break;
            }
        }
        if (modBaseRuleset.has_value()) {
            map->mapParameters.baseRuleset = *modBaseRuleset;
            map->mapParameters.mods.erase(*modBaseRuleset);
        }

        gdx::OrderedSet<std::string> requiredMods;
        requiredMods.insert(map->mapParameters.baseRuleset);
        for (const auto& modName : map->mapParameters.mods) {
            requiredMods.insert(modName);
        }

        std::vector<std::string> missingMods;
        for (const auto& modName : requiredMods) {
            if (!cache.containsKey(modName)) {
                missingMods.push_back(modName);
            }
        }
        if (!missingMods.empty()) {
            throw logic::MissingModsException(std::move(missingMods));
        }

        utils::Concurrency::runOnGLThread([this, map, mapFileDisplay, needPopup, popupCloser]() {
            // Stop ANRs while the map editor screen sets up
            gdx::Gdx::input().setInputProcessor(nullptr);
            try {
                auto ruleset =
                    models::ruleset::RulesetCache::instance().getComplexRuleset(map->mapParameters);
                auto rulesetIncompatibilities = map->getRulesetIncompatibility(ruleset);
                if (!rulesetIncompatibilities.empty()) {
                    map->removeMissingTerrainModReferences(ruleset);
                    std::vector<std::string> sortedIncompatibilities(
                        rulesetIncompatibilities.begin(), rulesetIncompatibilities.end());
                    std::sort(sortedIncompatibilities.begin(), sortedIncompatibilities.end());
                    std::vector<std::string> translatedIncompatibilities;
                    translatedIncompatibilities.reserve(sortedIncompatibilities.size());
                    for (const auto& entry : sortedIncompatibilities) {
                        translatedIncompatibilities.push_back(models::translations::tr(entry));
                    }
                    const std::string message =
                        "{This map has errors:}\n\n" +
                        gdx::str::join(translatedIncompatibilities, "\n") +
                        "\n\n{The incompatible elements have been removed.}";
                    showToast(message, 4000);
                }

                const RuntimeHooks hooks = currentLoadTabHooks();
                if (editorScreen_ != nullptr && hooks.loadMap) {
                    hooks.loadMap(*editorScreen_, std::move(*map), std::move(ruleset));
                }
                needPopup->store(false);
                if (*popupCloser) (*popupCloser)();
            } catch (const std::exception& ex) {
                needPopup->store(false);
                if (*popupCloser) (*popupCloser)();
                utils::Log::error("Error displaying map \"" + mapFileDisplay + "\"", ex);
                gdx::Gdx::input().setInputProcessor(resolveStage());
                showToast("Error loading map!");
            } catch (...) {
                needPopup->store(false);
                if (*popupCloser) (*popupCloser)();
                utils::Log::error("Error displaying map \"" + mapFileDisplay + "\"",
                                  std::current_exception());
                gdx::Gdx::input().setInputProcessor(resolveStage());
                showToast("Error loading map!");
            }
        });
    } catch (const logic::UncivShowableException& ex) {
        needPopup->store(false);
        const std::string showableMessage = ex.message();
        const std::exception_ptr exPtr = std::current_exception();
        utils::Concurrency::runOnGLThread(
            [this, mapFileDisplay, showableMessage, exPtr, popupCloser]() {
                if (*popupCloser) (*popupCloser)();
                utils::Log::error("Error loading map \"" + mapFileDisplay + "\"", exPtr);
                showToast("{Error loading map!}\n{" + showableMessage + "}");
            });
    } catch (const std::exception&) {
        needPopup->store(false);
        const std::exception_ptr exPtr = std::current_exception();
        utils::Concurrency::runOnGLThread([this, mapFileDisplay, exPtr, popupCloser]() {
            if (*popupCloser) (*popupCloser)();
            utils::Log::error("Error loading map \"" + mapFileDisplay + "\"", exPtr);
            showToast("{Error loading map!}");
        });
    } catch (...) {
        needPopup->store(false);
        const std::exception_ptr exPtr = std::current_exception();
        utils::Concurrency::runOnGLThread([this, mapFileDisplay, exPtr, popupCloser]() {
            if (*popupCloser) (*popupCloser)();
            utils::Log::error("Error loading map \"" + mapFileDisplay + "\"", exPtr);
            showToast("{Error loading map!}");
        });
    }
}

bool MapEditorLoadTab::noMapsAvailable() const {
    return mapFiles_.noMapsAvailable ? mapFiles_.noMapsAvailable() : true;
}

gdx::Stage* MapEditorLoadTab::resolveStage() const {
    const RuntimeHooks hooks = currentLoadTabHooks();
    if (editorScreen_ != nullptr && hooks.getStage) {
        return hooks.getStage(*editorScreen_);
    }
    return getStage();
}

void MapEditorLoadTab::showToast(const std::string& message, std::int64_t timeMs) const {
    const RuntimeHooks hooks = currentLoadTabHooks();
    if (editorScreen_ != nullptr && hooks.showToast) {
        hooks.showToast(message, *editorScreen_, timeMs);
    }
}

void MapEditorLoadTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(loadTabHooksMutex());
    loadTabHooksSlot() = std::move(hooks);
}

MapEditorLoadTab::RuntimeHooks MapEditorLoadTab::getRuntimeHooks() {
    return currentLoadTabHooks();
}

void MapEditorLoadTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(loadTabHooksMutex());
    loadTabHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::mapeditorscreen::tabs
