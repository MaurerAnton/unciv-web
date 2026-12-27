#include "unciv/ui/screens/mapeditorscreen/MapEditorScreen.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/files/MapSaver.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/ui/components/InputDisabling.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardPanningListener.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerOverlay.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/ImageWithCustomSize.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/ui/popups/ToastPopup.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen {

struct MapEditorScreen::AutosaveState {
    std::mutex mutex;
    std::condition_variable cv;
    std::atomic<bool> cancelled{false};
};

namespace {

std::mutex& mapEditorScreenHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapEditorScreen::RuntimeHooks& mapEditorScreenHooksSlot() {
    static MapEditorScreen::RuntimeHooks hooks;
    return hooks;
}

/**
 * Fallback zoom button pair matching `worldscreen::ZoomButtonPair` when its factory hook
 * is not registered yet.
 */
std::shared_ptr<gdx::Actor> createFallbackZoomButtonPair(EditorMapHolder& holder) {
    auto table = std::make_shared<gdx::Table>();
    table->setName("ZoomButtonPair");

    auto makeZoomButton = [](const std::string& iconName, std::function<void()> onTap) {
        auto icon = images::ImageGetter::getImage(iconName);
        components::extensions::setSize(*icon, 30.0f);
        auto circle = components::extensions::surroundWithCircle(std::move(icon), 40.0f);
        components::input::onClick(*circle, std::move(onTap));
        return circle;
    };

    auto zoomOutBtn = makeZoomButton("OtherIcons/ZoomOut", [&holder]() { holder.zoomOut(); });
    auto zoomInBtn = makeZoomButton("OtherIcons/ZoomIn", [&holder]() { holder.zoomIn(); });

    table->add(std::move(zoomOutBtn)).pad(10.0f);
    table->add(std::move(zoomInBtn)).pad(10.0f);
    table->pack();
    return table;
}

/**
 * Parses basic PNG/GIF/BMP/JPEG image headers to validate and extract dimensions when no native
 * texture decoder hook is registered.
 */
std::pair<int, int> probeImageDimensions(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() >= 24 &&
        bytes[0] == 0x89 && bytes[1] == 0x50 && bytes[2] == 0x4E && bytes[3] == 0x47 &&
        bytes[4] == 0x0D && bytes[5] == 0x0A && bytes[6] == 0x1A && bytes[7] == 0x0A) {
        // PNG IHDR width/height (big-endian)
        const int w = (static_cast<int>(bytes[16]) << 24) | (static_cast<int>(bytes[17]) << 16) |
                      (static_cast<int>(bytes[18]) << 8) | static_cast<int>(bytes[19]);
        const int h = (static_cast<int>(bytes[20]) << 24) | (static_cast<int>(bytes[21]) << 16) |
                      (static_cast<int>(bytes[22]) << 8) | static_cast<int>(bytes[23]);
        if (w > 0 && h > 0) {
            return {w, h};
        }
    }
    if (bytes.size() >= 10 &&
        bytes[0] == 'G' && bytes[1] == 'I' && bytes[2] == 'F' && bytes[3] == '8' &&
        (bytes[4] == '7' || bytes[4] == '9') && bytes[5] == 'a') {
        // GIF width/height (little-endian)
        const int w = static_cast<int>(bytes[6]) | (static_cast<int>(bytes[7]) << 8);
        const int h = static_cast<int>(bytes[8]) | (static_cast<int>(bytes[9]) << 8);
        if (w > 0 && h > 0) {
            return {w, h};
        }
    }
    if (bytes.size() >= 26 && bytes[0] == 'B' && bytes[1] == 'M') {
        // BMP DIB header width/height (little-endian)
        const int w = static_cast<int>(bytes[18]) | (static_cast<int>(bytes[19]) << 8) |
                      (static_cast<int>(bytes[20]) << 16) | (static_cast<int>(bytes[21]) << 24);
        int h = static_cast<int>(bytes[22]) | (static_cast<int>(bytes[23]) << 8) |
                (static_cast<int>(bytes[24]) << 16) | (static_cast<int>(bytes[25]) << 24);
        if (h < 0) {
            h = -h;
        }
        if (w > 0 && h > 0) {
            return {w, h};
        }
    }
    if (bytes.size() >= 4 && bytes[0] == 0xFF && bytes[1] == 0xD8) {
        // JPEG SOF0..SOF3 marker scan
        std::size_t i = 2;
        while (i + 9 < bytes.size()) {
            if (bytes[i] != 0xFF) {
                ++i;
                continue;
            }
            const std::uint8_t marker = bytes[i + 1];
            if (marker == 0xD9 || marker == 0xDA) {
                break;
            }
            const std::size_t segLen =
                (static_cast<std::size_t>(bytes[i + 2]) << 8) | bytes[i + 3];
            if (segLen < 2 || i + 2 + segLen > bytes.size()) {
                break;
            }
            if ((marker >= 0xC0 && marker <= 0xC3) && segLen >= 7) {
                const int h = (static_cast<int>(bytes[i + 5]) << 8) | bytes[i + 6];
                const int w = (static_cast<int>(bytes[i + 7]) << 8) | bytes[i + 8];
                if (w > 0 && h > 0) {
                    return {w, h};
                }
            }
            i += 2 + segLen;
        }
    }
    throw std::runtime_error("Unsupported or invalid image data");
}

std::shared_ptr<gdx::Texture> loadOverlayTextureFromFile(const gdx::FileHandle& overlayFile) {
    const auto hooks = MapEditorScreen::getRuntimeHooks();
    if (hooks.loadOverlayTexture) {
        auto tex = hooks.loadOverlayTexture(overlayFile);
        if (!tex) {
            throw std::runtime_error("Overlay texture decoder returned null");
        }
        return tex;
    }

    const auto imageGetterHooks = images::ImageGetter::getRuntimeHooks();
    if (imageGetterHooks.loadExternalTexture) {
        auto tex = imageGetterHooks.loadExternalTexture(overlayFile);
        if (!tex) {
            throw std::runtime_error("External texture decoder returned null");
        }
        return tex;
    }

    if (!overlayFile.exists() || overlayFile.isDirectory()) {
        throw std::runtime_error("Overlay image file does not exist");
    }
    const std::vector<std::uint8_t> bytes = overlayFile.readBytes();
    const auto [width, height] = probeImageDimensions(bytes);
    return std::make_shared<gdx::Texture>(width, height, overlayFile.path());
}

} // namespace

MapEditorScreen::MapEditorScreen(std::optional<logic::map::TileMap> map)
    : basescreen::BaseScreen(),
      newMapParameters(getDefaultParameters()),
      descriptionTextField(std::make_shared<components::widgets::UncivTextField>(
          "Enter a description for the users of this map")),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    if (!map.has_value()) {
        const auto* gnk = models::ruleset::RulesetCache::instance().get(
            models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK));
        ruleset = (gnk != nullptr) ? *gnk : models::ruleset::Ruleset();
        tileMap = logic::map::TileMap(logic::map::MapSize::Tiny().radius, ruleset, false);
        tileMap.mapParameters.mapSize = logic::map::MapSize::Tiny();
    } else {
        ruleset = (map->ruleset != nullptr)
                      ? *map->ruleset
                      : models::ruleset::RulesetCache::instance().getComplexRuleset(
                            map->mapParameters);
        tileMap = std::move(*map);
        descriptionTextField->setText(tileMap.description);
    }

    mapHolder = newMapHolder(); // Sets up ImageGetter, translations, and all dirty/refresh flags
    isDirty = false;
    components::input::onChange(*descriptionTextField, [this](gdx::ChangeEvent*) {
        isDirty = true;
    });

    tabs = std::make_shared<MapEditorMainTabs>(*this);
    toolsDrawer_ = MapEditorToolsDrawer::create(tabs, getStage(), *mapHolder);

    // Top-level pager binds its own shortcuts; sub-tab shortcuts are registered here.
    auto selectGeneratePage = [this](int index) {
        if (tabs) {
            tabs->selectPage(1);
            tabs->selectGeneratePage(index);
        }
    };
    globalShortcuts.add(components::input::KeyCharAndCode::ctrl('n'),
                        [selectGeneratePage]() { selectGeneratePage(0); });
    globalShortcuts.add(components::input::KeyCharAndCode::ctrl('g'),
                        [selectGeneratePage]() { selectGeneratePage(1); });
    globalShortcuts.add(components::input::KeyCharAndCode::BACK,
                        [this]() { closeEditor(); });

    startMapAutosaveLoop();
}

MapEditorScreen::~MapEditorScreen() {
    if (!disposed_) {
        dispose();
    }
}

void MapEditorScreen::startMapAutosaveLoop() {
    auto state = std::make_shared<AutosaveState>();
    {
        std::lock_guard<std::mutex> lock(jobsMutex_);
        autosaveState_ = state;
    }

    if (utils::Concurrency::isSingleThreadedPlatform()) {
        // Avoid blocking the single-threaded Emscripten main loop; drive ticks from render().
        singleThreadedAutosaveActive_ = true;
        autosaveElapsedSeconds_ = 0.0f;
        return;
    }

    startBackgroundJob("MapEditorAutosaveLoop", true,
                       [this, state, alive = aliveToken_](utils::CoroutineScope& scope) {
                           while (true) {
                               {
                                   std::unique_lock<std::mutex> stateLock(state->mutex);
                                   state->cv.wait_for(
                                       stateLock,
                                       std::chrono::seconds(10),
                                       [&state, &scope]() {
                                           return state->cancelled.load() || !scope.isActive();
                                       });
                               }

                               if (state->cancelled.load() || !scope.isActive() ||
                                   !alive || !alive->load()) {
                                   return;
                               }
                               if (!isDirty) {
                                   continue;
                               }

                               try {
                                   logic::map::TileMap mapToSave = getMapCloneForSave();
                                   if (state->cancelled.load() || !scope.isActive() ||
                                       !alive->load()) {
                                       return;
                                   }
                                   mapToSave.assignContinents(
                                       logic::map::TileMap::AssignContinentsMode::Reassign);
                                   if (state->cancelled.load() || !scope.isActive() ||
                                       !alive->load()) {
                                       return;
                                   }
                                   logic::files::MapSaver::saveMap("Autosave", mapToSave);
                               } catch (const std::exception& ex) {
                                   utils::Log::error("Failed to autosave map", ex);
                               } catch (...) {
                                   utils::Log::error("Failed to autosave map");
                               }
                           }
                       });
}

void MapEditorScreen::runAutosaveTick() {
    if (!isDirty) {
        return;
    }
    try {
        logic::map::TileMap mapToSave = getMapCloneForSave();
        mapToSave.assignContinents(logic::map::TileMap::AssignContinentsMode::Reassign);
        logic::files::MapSaver::saveMap("Autosave", mapToSave);
    } catch (const std::exception& ex) {
        utils::Log::error("Failed to autosave map", ex);
    } catch (...) {
        utils::Log::error("Failed to autosave map");
    }
}

models::ruleset::Ruleset MapEditorScreen::getCivilopediaRuleset() {
    return ruleset;
}

logic::map::MapParameters MapEditorScreen::getDefaultParameters() {
    if (!UncivGame::isCurrentInitialized()) {
        return logic::map::MapParameters();
    }
    const auto lastSetup = UncivGame::current().settings.lastGameSetup;
    if (!lastSetup) {
        return logic::map::MapParameters();
    }

    logic::map::MapParameters cloned;
    if (lastSetup->mapParameters) {
        cloned = lastSetup->mapParameters->clone();
    } else if (!lastSetup->mapParametersJson.is_null() &&
               lastSetup->mapParametersJson.is_object()) {
        cloned = logic::map::MapParameters::fromJson(lastSetup->mapParametersJson);
    }

    cloned.reseed();
    const std::vector<std::string> baseRulesets =
        models::ruleset::RulesetCache::instance().getSortedBaseRulesets();
    const std::unordered_set<std::string> baseSet(baseRulesets.begin(), baseRulesets.end());
    for (const std::string& baseName : baseSet) {
        cloned.mods.erase(baseName);
    }
    return cloned;
}

void MapEditorScreen::saveDefaultParameters(const logic::map::MapParameters& parameters) {
    if (!UncivGame::isCurrentInitialized()) {
        return;
    }
    auto& settings = UncivGame::current().settings;
    models::metadata::GameParameters gameParameters =
        settings.lastGameSetup ? settings.lastGameSetup->gameParameters
                               : models::metadata::GameParameters();
    auto mapParamsPtr = std::make_shared<logic::map::MapParameters>(parameters.clone());
    settings.lastGameSetup = std::make_shared<models::metadata::GameSetupInfo>(
        std::move(gameParameters), mapParamsPtr, mapParamsPtr->toJson());
    settings.save();
}

float MapEditorScreen::getToolsWidth() const {
    return getStage().getWidth() * 0.4f;
}

void MapEditorScreen::setWorldWrap(bool newValue) {
    if (newValue == tileMap.mapParameters.worldWrap) {
        return;
    }
    setWorldWrapFixOddWidth(newValue);
    if (newValue && overlayFile_.has_value()) {
        setOverlayFile(std::nullopt);
        popups::ToastPopup::create(
            "An overlay image is incompatible with world wrap and was deactivated.",
            getStage(),
            4000);
        if (tabs) {
            tabs->updateOptionsTab();
        }
    }
    recreateMapHolder();
}

void MapEditorScreen::setWorldWrapFixOddWidth(bool newValue) {
    // Turning *off* WW and finding an odd width means it must have been rounded
    // down by the TileMap constructor - fix so we can turn it back on later.
    if (tileMap.mapParameters.worldWrap &&
        tileMap.mapParameters.mapSize.width % 2 != 0 &&
        tileMap.mapParameters.shape == logic::map::MapShape::rectangular) {
        --tileMap.mapParameters.mapSize.width;
    }
    tileMap.mapParameters.worldWrap = newValue;
}

void MapEditorScreen::recreateMapHolder(std::function<void()> actionWhileRemoved) {
    components::InputDisabling::withInputDisabled([&]() {
        const float savedScale = mapHolder ? mapHolder->getScaleX() : 1.0f;
        clearOverlayImages();
        if (mapHolder) {
            mapHolder->remove();
        }
        if (actionWhileRemoved) {
            actionWhileRemoved();
        }
        mapHolder = newMapHolder();
        mapHolder->zoom(savedScale);
    });
}

std::shared_ptr<EditorMapHolder> MapEditorScreen::newMapHolder() {
    images::ImageGetter::setNewRuleset(ruleset);
    // Refresh skin & font glyphs so mod-overridden emoji icons re-render cleanly.
    BaseScreen::setSkin();

    tileMap.setTransients(ruleset, false);
    tileMap.setStartingLocationsTransients();
    if (UncivGame* g = resolveGame()) {
        g->translations.translationActiveMods = ruleset.mods;
    }

    auto newHolder = std::make_shared<EditorMapHolder>(
        *this, tileMap, [this](logic::map::tile::Tile& tile) {
            if (tileClickHandler) {
                tileClickHandler(tile);
            }
        });

    if (UncivGame* g = resolveGame()) {
        newHolder->mapPanningSpeed = g->settings.mapPanningSpeed;
    }
    enableKeyboardPanningListener(newHolder.get(), true);
    if (gdx::Gdx::isInitialized() &&
        gdx::Gdx::app().getType() == gdx::ApplicationType::Desktop) {
        if (UncivGame* g = resolveGame()) {
            newHolder->isAutoScrollEnabled = g->settings.mapAutoScroll;
        }
    }

    if (auto wrapperGroup = newHolder->getWrapperGroup()) {
        // The initially empty Group allocated by ZoomableScrollPane as its inner ScrollPane actor.
        addOverlayToMapHolder(*wrapperGroup);
    }

    if (auto root = getStage().getRoot()) {
        root->addActorAt(0, newHolder);
    }
    getStage().setScrollFocus(newHolder.get());

    isDirty = true;
    modsTabNeedsRefresh = true;
    editTabsNeedRefresh = true;
    naturalWondersNeedRefresh = true;

    if (zoomController_) {
        zoomController_->remove();
        zoomController_.reset();
    }
    if (UncivGame* g = resolveGame(); g != nullptr && g->settings.showZoomButtons) {
        const RuntimeHooks hooks = getRuntimeHooks();
        zoomController_ = hooks.createZoomButtonPair
                              ? hooks.createZoomButtonPair(*newHolder)
                              : createFallbackZoomButtonPair(*newHolder);
        if (zoomController_) {
            zoomController_->setPosition(10.0f, 10.0f);
            getStage().addActor(zoomController_);
        }
    }

    return newHolder;
}

void MapEditorScreen::enableKeyboardPanningListener(EditorMapHolder* holder, bool enable) {
    if (auto root = getStage().getRoot()) {
        std::vector<std::shared_ptr<components::input::KeyboardPanningListener>> oldListeners;
        for (const auto& listener : root->getListeners()) {
            if (auto panning =
                    std::dynamic_pointer_cast<components::input::KeyboardPanningListener>(
                        listener)) {
                oldListeners.push_back(std::move(panning));
            }
        }
        for (const auto& oldPanningListener : oldListeners) {
            root->removeListener(oldPanningListener); // Otherwise they accumulate
            oldPanningListener->dispose();
        }
        if (!enable) {
            return;
        }
        EditorMapHolder* targetHolder = (holder != nullptr) ? holder : mapHolder.get();
        if (targetHolder != nullptr) {
            root->addListener(std::make_shared<components::input::KeyboardPanningListener>(
                *targetHolder, /*allowWASD=*/false));
        }
    }
}

void MapEditorScreen::enableKeyboardPanningListener(bool enable) {
    enableKeyboardPanningListener(nullptr, enable);
}

components::input::DispatcherVetoer MapEditorScreen::getShortcutDispatcherVetoer() {
    return components::input::KeyShortcutDispatcherVeto::createTileGroupMapDispatcherVetoer();
}

void MapEditorScreen::loadMap(logic::map::TileMap map,
                              std::optional<models::ruleset::Ruleset> newRuleset,
                              int selectPage) {
    clearOverlayImages();
    if (mapHolder) {
        mapHolder->remove();
    }
    tileMap = std::move(map);
    descriptionTextField->setText(tileMap.description);
    ruleset = newRuleset.has_value()
                  ? std::move(*newRuleset)
                  : models::ruleset::RulesetCache::instance().getComplexRuleset(
                        tileMap.mapParameters);
    removeUnitsWithMissingNations(ruleset);
    mapHolder = newMapHolder();
    isDirty = false;
    screenReaderInputProcessor_ = screenreader::ScreenReaderController::inputFor(getStage());
    if (gdx::Gdx::isInitialized()) {
        gdx::Gdx::input().setInputProcessor(screenReaderInputProcessor_.get());
    }
    if (tabs) {
        tabs->selectPage(selectPage); // Must be done _after_ resetting inputProcessor
    }
}

logic::map::TileMap MapEditorScreen::getMapCloneForSave() const {
    logic::map::TileMap cloned = tileMap.clone();
    cloned.setTransients(cloned.ruleset != nullptr ? nullptr : &ruleset, false);
    return cloned;
}

void MapEditorScreen::applyRuleset(const models::ruleset::Ruleset& newRuleset,
                                   const std::string& newBaseRuleset,
                                   const gdx::OrderedSet<std::string>& mods) {
    recreateMapHolder([&]() {
        tileMap.mapParameters.baseRuleset = newBaseRuleset;
        tileMap.mapParameters.mods = mods;
        ruleset = newRuleset;
        tileMap.ruleset = &ruleset;
    });

    removeUnitsWithMissingNations(ruleset);
    modsTabNeedsRefresh = false;
}

void MapEditorScreen::removeUnitsWithMissingNations(const models::ruleset::Ruleset& forRuleset) {
    for (const auto& tilePtr : tileMap.values()) {
        if (!tilePtr) {
            continue;
        }
        const std::vector<logic::map::mapunit::MapUnit*> unitsSnapshot = tilePtr->getUnits();
        for (logic::map::mapunit::MapUnit* unit : unitsSnapshot) {
            if (unit != nullptr && !forRuleset.nations.contains(unit->owner)) {
                unit->removeFromTile();
            }
        }
    }
}

void MapEditorScreen::closeEditor() {
    askIfDirty(
        "Do you want to leave without saving the recent changes?",
        "Leave",
        false,
        [this]() {
            cancelJobs();
            if (UncivGame* g = resolveGame()) {
                g->popScreen();
            }
        });
}

void MapEditorScreen::askIfDirty(const std::string& question,
                                 const std::string& confirmText,
                                 bool isConfirmPositive,
                                 std::function<void()> action) {
    if (!isDirty) {
        if (action) {
            action();
        }
        return;
    }
    auto popup = std::make_shared<popups::ConfirmPopup>(
        getStage(), question, confirmText, isConfirmPositive, nullptr, std::move(action));
    popup->open();
}

void MapEditorScreen::askIfDirtyForLoad(std::function<void()> action) {
    askIfDirty("Do you want to load another map without saving the recent changes?",
               "Load map",
               false,
               std::move(action));
}

void MapEditorScreen::hideSelection() {
    for (const auto& group : highlightedTileGroups_) {
        if (group && group->layerOverlay) {
            group->layerOverlay->hideHighlight();
        }
    }
    highlightedTileGroups_.clear();
}

void MapEditorScreen::highlightTile(logic::map::tile::Tile& tile, const gdx::Color& color) {
    if (!mapHolder) {
        return;
    }
    const auto it = mapHolder->tileGroups.find(&tile);
    if (it == mapHolder->tileGroups.end() || !it->second) {
        return;
    }
    if (it->second->layerOverlay) {
        it->second->layerOverlay->showHighlight(color);
    }
    highlightedTileGroups_.push_back(it->second);
}

void MapEditorScreen::updateTile(logic::map::tile::Tile& tile) {
    if (!mapHolder) {
        return;
    }
    const auto it = mapHolder->tileGroups.find(&tile);
    if (it == mapHolder->tileGroups.end() || !it->second) {
        return;
    }
    it->second->update();
}

void MapEditorScreen::updateAndHighlight(logic::map::tile::Tile& tile, const gdx::Color& color) {
    updateTile(tile);
    highlightTile(tile, color);
}

std::shared_ptr<basescreen::BaseScreen> MapEditorScreen::recreate() {
    cancelJobs();
    return std::make_shared<MapEditorScreen>(tileMap);
}

void MapEditorScreen::render(float delta) {
    if (singleThreadedAutosaveActive_) {
        autosaveElapsedSeconds_ += delta;
        if (autosaveElapsedSeconds_ >= 10.0f) {
            autosaveElapsedSeconds_ = 0.0f;
            runAutosaveTick();
        }
    }
    basescreen::BaseScreen::render(delta);
}

void MapEditorScreen::dispose() {
    if (disposed_) {
        return;
    }
    disposed_ = true;
    if (aliveToken_) {
        aliveToken_->store(false);
    }
    cancelJobs();
    clearOverlayImages();
    enableKeyboardPanningListener(nullptr, false);
    basescreen::BaseScreen::dispose();
}

void MapEditorScreen::startBackgroundJob(const std::string& name,
                                         bool isDaemon,
                                         std::function<void(utils::CoroutineScope&)> block) {
    utils::CoroutineScope scope(
        isDaemon ? utils::Dispatcher::DAEMON() : utils::Dispatcher::NON_DAEMON());
    utils::Job newJob = utils::Concurrency::run(
        std::optional<std::string_view>(name), scope, std::move(block));
    {
        std::lock_guard<std::mutex> lock(jobsMutex_);
        jobs_.push_back(newJob);
    }
    auto alive = aliveToken_;
    newJob.invokeOnCompletion([this, alive, newJob](std::optional<utils::CancellationException>) {
        if (!alive || !alive->load()) {
            return;
        }
        std::lock_guard<std::mutex> lock(jobsMutex_);
        jobs_.erase(std::remove(jobs_.begin(), jobs_.end(), newJob), jobs_.end());
    });
}

void MapEditorScreen::startBackgroundJob(const std::string& name,
                                         std::function<void(utils::CoroutineScope&)> block) {
    startBackgroundJob(name, true, std::move(block));
}

void MapEditorScreen::cancelJobs() {
    singleThreadedAutosaveActive_ = false;
    std::shared_ptr<AutosaveState> stateToCancel;
    std::vector<utils::Job> snapshot;
    {
        std::lock_guard<std::mutex> lock(jobsMutex_);
        stateToCancel = std::move(autosaveState_);
        snapshot.assign(jobs_.begin(), jobs_.end());
        jobs_.clear();
    }
    if (stateToCancel) {
        {
            std::lock_guard<std::mutex> stateLock(stateToCancel->mutex);
            stateToCancel->cancelled.store(true);
        }
        stateToCancel->cv.notify_all();
    }
    for (const auto& job : snapshot) {
        if (job.isValid()) {
            job.cancel();
        }
    }
}

// ============================================================================
// Overlay Image
// ============================================================================

void MapEditorScreen::setOverlayFile(std::optional<gdx::FileHandle> value) {
    overlayFile_ = std::move(value);
    overlayFileChanged(overlayFile_);
}

void MapEditorScreen::setOverlayAlpha(float value) {
    overlayAlpha_ = value;
    overlayAlphaChanged(value);
}

void MapEditorScreen::clearOverlayImages() {
    if (!imageOverlay_) {
        return;
    }
    auto oldImage = std::move(imageOverlay_);
    imageOverlay_.reset();
    oldImage->remove();
    if (auto trd = std::dynamic_pointer_cast<gdx::TextureRegionDrawable>(oldImage->getDrawable())) {
        if (auto texture = trd->getRegion().getTexture()) {
            texture->dispose();
        }
    }
}

void MapEditorScreen::overlayFileChanged(const std::optional<gdx::FileHandle>& value) {
    clearOverlayImages();
    if (!value.has_value()) {
        return;
    }
    if (tileMap.mapParameters.worldWrap) {
        setWorldWrapFixOddWidth(false);
        popups::ToastPopup::create(
            "World wrap is incompatible with an overlay and was deactivated.",
            getStage(),
            4000);
        if (tabs) {
            tabs->updateOptionsTab();
        }
    }
    recreateMapHolder();
}

void MapEditorScreen::overlayAlphaChanged(float value) {
    if (imageOverlay_) {
        imageOverlay_->getColor().a = value;
    }
}

void MapEditorScreen::addOverlayToMapHolder(gdx::Group& newHolderContent) {
    clearOverlayImages();
    if (!overlayFile_.has_value()) {
        return;
    }

    try {
        auto texture = loadOverlayTextureFromFile(*overlayFile_);
        texture->setFilter(gdx::Texture::TextureFilter::Linear,
                           gdx::Texture::TextureFilter::Linear);
        imageOverlay_ = std::make_shared<images::ImageWithCustomSize>(
            gdx::TextureRegion(std::move(texture)));
    } catch (const std::exception& ex) {
        utils::Log::error("Invalid overlay image", ex);
        setOverlayFile(std::nullopt);
        popups::ToastPopup::create("Invalid overlay image", getStage(), 3000);
        if (tabs) {
            tabs->updateOptionsTab();
        }
        return;
    } catch (...) {
        utils::Log::error("Invalid overlay image");
        setOverlayFile(std::nullopt);
        popups::ToastPopup::create("Invalid overlay image", getStage(), 3000);
        if (tabs) {
            tabs->updateOptionsTab();
        }
        return;
    }

    if (imageOverlay_) {
        imageOverlay_->setTouchable(gdx::Touchable::disabled);
        imageOverlay_->setFillParent(true);
        imageOverlay_->getColor().a = overlayAlpha_;
        newHolderContent.addActor(imageOverlay_);
    }
}

void MapEditorScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapEditorScreenHooksMutex());
    mapEditorScreenHooksSlot() = std::move(hooks);
}

MapEditorScreen::RuntimeHooks MapEditorScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapEditorScreenHooksMutex());
    return mapEditorScreenHooksSlot();
}

void MapEditorScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapEditorScreenHooksMutex());
    mapEditorScreenHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::mapeditorscreen
