#include "unciv/ui/screens/mapeditorscreen/MapEditorOdImporter.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/files/FileChooser.hpp"
#include "unciv/logic/map/OdMapExport.hpp"
#include "unciv/logic/map/OdMapImport.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/ui/popups/ToastPopup.hpp"
#include "unciv/ui/screens/mapeditorscreen/MapEditorScreen.hpp"
#include "unciv/utils/Log.hpp"

#include <exception>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen {

std::optional<gdx::FileHandle> MapEditorOdImporter::lastFileFolder = std::nullopt;

struct MapEditorOdImporter::State {
    MapEditorScreen& editorScreen;
    std::mutex mutex;
    const models::ruleset::Ruleset* cachedRuleset = nullptr;
    utils::Job importJob;

    explicit State(MapEditorScreen& screen) : editorScreen(screen) {}

    const models::ruleset::Ruleset& getRuleset() {
        std::lock_guard<std::mutex> lock(mutex);
        if (cachedRuleset == nullptr) {
            cachedRuleset = models::ruleset::RulesetCache::instance().get(
                models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK));
            if (cachedRuleset == nullptr) {
                throw std::logic_error("Civ V - Gods & Kings base ruleset is not loaded");
            }
        }
        return *cachedRuleset;
    }

    void cancelJob() {
        utils::Job jobToCancel;
        {
            std::lock_guard<std::mutex> lock(mutex);
            jobToCancel = std::move(importJob);
            importJob = utils::Job{};
        }
        if (jobToCancel.isValid()) {
            jobToCancel.cancel();
        }
    }

    void setJob(utils::Job newJob) {
        std::lock_guard<std::mutex> lock(mutex);
        importJob = std::move(newJob);
    }
};

MapEditorOdImporter::MapEditorOdImporter(MapEditorScreen& editorScreen)
    : state_(std::make_shared<State>(editorScreen)) {}

void MapEditorOdImporter::dispose() {
    if (state_) {
        state_->cancelJob();
    }
}

void MapEditorOdImporter::onImportButtonClicked() {
    if (!state_) {
        return;
    }
    auto state = state_;
    state->editorScreen.askIfDirtyForLoad([state]() { openFileDialog(state); });
}

void MapEditorOdImporter::onExportButtonClicked() {
    if (!state_) {
        return;
    }
    auto state = state_;
    auto chooser = logic::files::FileChooser::createSaveDialog(
        state->editorScreen.getStage(),
        std::string("Export as an Open Doctrines map"),
        lastFileFolder,
        [state](bool success, const gdx::FileHandle& file) {
            if (!success) {
                return;
            }
            lastFileFolder = file.parent();
            const gdx::FileHandle targetFile =
                (file.extension() == "odmap") ? file : file.sibling(file.name() + ".odmap");
            startExport(state, targetFile);
        });
    chooser->setFilter(logic::files::FileChooser::createExtensionFilter({"odmap"}));
    chooser->open();
}

void MapEditorOdImporter::startExport(const std::shared_ptr<State>& state,
                                      const gdx::FileHandle& file) {
    state->cancelJob();
    auto map = std::make_shared<logic::map::TileMap>(state->editorScreen.getMapCloneForSave());
    std::string name = state->editorScreen.tileMap.mapParameters.name;
    if (gdx::str::isBlank(name)) {
        name = "Unciv map";
    }

    utils::Job job = utils::Concurrency::run(
        std::string_view("Open Doctrines map export"),
        [state, map, file, name]() {
            try {
                logic::map::OdMapExport::write(*map, file, name);
                utils::Concurrency::runOnGLThread([state, fileName = file.name()]() {
                    popups::ToastPopup::create(
                        "Map exported as [" + fileName + "]", state->editorScreen.getStage());
                });
            } catch (const logic::UncivShowableException& ex) {
                utils::Log::error("Could not export map", ex);
                utils::Concurrency::runOnGLThread([state, msg = ex.message()]() {
                    popups::ToastPopup::create(msg, state->editorScreen.getStage(), 4000);
                });
            } catch (const std::exception& ex) {
                utils::Log::error("Could not export map", ex);
                utils::Concurrency::runOnGLThread([state]() {
                    popups::ToastPopup::create(
                        "Could not save map!", state->editorScreen.getStage());
                });
            } catch (...) {
                utils::Log::error("Could not export map");
                utils::Concurrency::runOnGLThread([state]() {
                    popups::ToastPopup::create(
                        "Could not save map!", state->editorScreen.getStage());
                });
            }
        });
    state->setJob(std::move(job));
}

void MapEditorOdImporter::openFileDialog(const std::shared_ptr<State>& state) {
    auto chooser = logic::files::FileChooser::createLoadDialog(
        state->editorScreen.getStage(),
        std::string("Choose an Open Doctrines map"),
        lastFileFolder,
        [state](bool success, const gdx::FileHandle& file) {
            if (!success) {
                return;
            }
            startImport(state, file);
            lastFileFolder = file.parent();
        });
    chooser->setFilter(logic::files::FileChooser::createExtensionFilter({"odmap"}));
    chooser->open();
}

void MapEditorOdImporter::startImport(const std::shared_ptr<State>& state,
                                      const gdx::FileHandle& file) {
    state->cancelJob();
    utils::Job job = utils::Concurrency::run(
        std::string_view("Open Doctrines map import"),
        [state, file]() {
            try {
                auto map = std::make_shared<logic::map::TileMap>(
                    logic::map::OdMapImport::read(file, state->getRuleset()));
                utils::Concurrency::runOnGLThread([state, map]() {
                    state->editorScreen.loadMap(std::move(*map));
                });
            } catch (const logic::UncivShowableException& ex) {
                utils::Log::error("Could not load map", ex);
                utils::Concurrency::runOnGLThread([state, msg = ex.message()]() {
                    popups::ToastPopup::create(msg, state->editorScreen.getStage(), 4000);
                });
            } catch (const std::exception& ex) {
                utils::Log::error("Could not load map", ex);
                utils::Concurrency::runOnGLThread([state]() {
                    popups::ToastPopup::create(
                        "Could not load map!", state->editorScreen.getStage());
                });
            } catch (...) {
                utils::Log::error("Could not load map");
                utils::Concurrency::runOnGLThread([state]() {
                    popups::ToastPopup::create(
                        "Could not load map!", state->editorScreen.getStage());
                });
            }
        });
    state->setJob(std::move(job));
}

} // namespace unciv::ui::screens::mapeditorscreen
