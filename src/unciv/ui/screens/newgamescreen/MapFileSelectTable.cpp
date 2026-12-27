#include "unciv/ui/screens/newgamescreen/MapFileSelectTable.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/files/MapSaver.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/SmallButtonStyle.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace unciv::ui::screens::newgamescreen {

namespace {

std::mutex& mapFileSelectHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapFileSelectTable::RuntimeHooks& mapFileSelectHooksSlot() {
    static MapFileSelectTable::RuntimeHooks hooks;
    return hooks;
}

MapFileSelectTable::RuntimeHooks currentMapFileSelectHooks() {
    std::lock_guard<std::mutex> lock(mapFileSelectHooksMutex());
    return mapFileSelectHooksSlot();
}

models::metadata::LocaleCollator resolveCollator() {
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings.getCollatorFromLocale();
    }
    return models::metadata::LocaleCollator(models::metadata::Locale::getDefault());
}

} // namespace

void MapFileSelectTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapFileSelectHooksMutex());
    mapFileSelectHooksSlot() = std::move(hooks);
}

MapFileSelectTable::RuntimeHooks MapFileSelectTable::getRuntimeHooks() {
    return currentMapFileSelectHooks();
}

void MapFileSelectTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapFileSelectHooksMutex());
    mapFileSelectHooksSlot() = RuntimeHooks{};
}

std::string MapFileSelectTable::MapWrapper::getCategoryName() const {
    const std::string grandparentName = fileHandle.parent().parent().name();
    if (!grandparentName.empty()) {
        return grandparentName;
    }
    return mapPreview.mapParameters.baseRuleset;
}

MapFileSelectTable::MapFileSelectTable(NewGameScreen* newGameScreen,
                                       logic::map::MapParameters& mapParameters)
    : gdx::Table(),
      newGameScreen_(newGameScreen),
      mapParameters_(&mapParameters),
      mapCategorySelectBox_(std::make_shared<gdx::SelectBox<std::string>>()),
      mapFileSelectBox_(std::make_shared<gdx::SelectBox<MapWrapper>>()),
      loadingIcon_(std::make_shared<components::widgets::LoadingImage>(
          30.0f,
          []() {
              components::widgets::LoadingImage::Style st;
              st.loadingColor = gdx::Color::SCARLET;
              return st;
          }())),
      useNationsFromMapButton_(components::extensions::toTextButton(
          "Select players from starting locations",
          components::SmallButtonStyle())),
      miniMapWrapper_(std::make_shared<gdx::Container>()),
      preselectedName_(mapParameters.name),
      descriptionLabel_([]() {
          auto lbl = components::extensions::toLabel("");
          lbl->setWrap(true);
          return lbl;
      }()),
      columnWidth_(resolveColumnWidth()),
      collator_(resolveCollator()) {
    // Take care that this class can be instantiated cheaply and does not do heavy lifting
    // right away - it may not be displayed at all.
    auto headerTable = std::make_shared<gdx::Table>();
    components::extensions::pad(headerTable->defaults(), 5.0f, 10.0f); // Must stay same as in MapParametersTable
    auto mapCategoryLabel = components::extensions::toLabel("{Map Mod}:");
    auto mapFileLabel = components::extensions::toLabel("{Map file}:");
    // Because some people give very long names to their maps
    const float selectBoxWidth =
        columnWidth_ - 80.0f -
        std::max(mapFileLabel->getPrefWidth(), mapCategoryLabel->getPrefWidth());
    headerTable->add(mapCategoryLabel).left();
    headerTable->add(mapCategorySelectBox_).width(selectBoxWidth).right().row();
    headerTable->add(mapFileLabel).left();
    headerTable->add(mapFileSelectBox_).width(selectBoxWidth).right().row();
    add(std::move(headerTable)).growX();

    add(loadingIcon_).padRight(5.0f).padLeft(0.0f).row();

    useNationsButtonCell_ = &add(std::shared_ptr<gdx::Actor>{}).pad(0.0f);
    row();

    descriptionLabelCell_ = &add(descriptionLabel_).width(columnWidth_ - 20.0f);
    descriptionLabelCell_->height(0.0f).row();

    add(miniMapWrapper_)
        .pad(15.0f)
        .maxWidth(columnWidth_ - 20.0f)
        .colspan(2)
        .center()
        .row();

    components::input::onActivation(*useNationsFromMapButton_, [this]() { onUseNationsFromMap(); });
}

MapFileSelectTable::MapFileSelectTable(NewGameScreen& newGameScreen,
                                       logic::map::MapParameters& mapParameters)
    : MapFileSelectTable(&newGameScreen, mapParameters) {}

MapFileSelectTable::~MapFileSelectTable() {
    alive_->store(false);
    cancelBackgroundJobs();
}

float MapFileSelectTable::resolveColumnWidth() const {
    const RuntimeHooks hooks = currentMapFileSelectHooks();
    if (newGameScreen_ != nullptr && hooks.getColumnWidth) {
        return hooks.getColumnWidth(*newGameScreen_);
    }
    return 400.0f;
}

models::metadata::GameSetupInfo* MapFileSelectTable::resolveGameSetupInfo() const {
    const RuntimeHooks hooks = currentMapFileSelectHooks();
    if (newGameScreen_ != nullptr && hooks.getGameSetupInfo) {
        return hooks.getGameSetupInfo(*newGameScreen_);
    }
    return nullptr;
}

models::ruleset::Ruleset* MapFileSelectTable::resolveRuleset() const {
    const RuntimeHooks hooks = currentMapFileSelectHooks();
    if (newGameScreen_ != nullptr && hooks.getRuleset) {
        return hooks.getRuleset(*newGameScreen_);
    }
    return nullptr;
}

std::vector<gdx::FileHandle> MapFileSelectTable::getUnsortedMapFiles() {
    std::vector<gdx::FileHandle> files = logic::files::MapSaver::getMaps();
    for (const auto& entry : models::ruleset::RulesetCache::instance()) {
        if (!entry.second.folderLocation.has_value()) {
            continue;
        }
        const gdx::FileHandle mapsFolder =
            entry.second.folderLocation->child(logic::files::MapSaver::mapsFolder);
        if (mapsFolder.exists()) {
            const auto listed = mapsFolder.list();
            files.insert(files.end(), listed.begin(), listed.end());
        }
    }
    return files;
}

std::vector<gdx::FileHandle> MapFileSelectTable::getMapFilesSorted() {
    std::vector<gdx::FileHandle> files = getUnsortedMapFiles();
    std::stable_sort(files.begin(), files.end(),
                     [](const gdx::FileHandle& lhs, const gdx::FileHandle& rhs) {
                         return lhs.lastModified() > rhs.lastModified();
                     });
    return files;
}

bool MapFileSelectTable::isRecentlyModified(const gdx::FileHandle& file) {
    return file.lastModified() > gdx::currentTimeMillis() - 900000LL; // 900s = quarter hour
}

bool MapFileSelectTable::isNotEmpty() const {
    return !getUnsortedMapFiles().empty();
}

void MapFileSelectTable::activateCustomMaps() {
    if (isActivated_) {
        if (loadingIcon_->isShowing()) {
            return; // Default map selection will be handled when background loading finishes
        }
        onCategorySelectBoxChange(); // Coming back to this after fully loading make sure selections are OK
        return;
    }
    // Code to only run once per NewGameScreen lifetime, after user switches from
    // generated map to custom map, no matter how many times they repeat that.
    isActivated_ = true;
    preselectedName_ = mapParameters_->name;
    components::input::onChange(*mapCategorySelectBox_, [this](gdx::ChangeEvent*) {
        if (!suppressCategoryChangeEvents_) {
            onCategorySelectBoxChange();
        }
    });
    components::input::onChange(*mapFileSelectBox_, [this](gdx::ChangeEvent*) {
        if (!suppressFileChangeEvents_) {
            onFileSelectBoxChange();
        }
    });
    addMapWrappersAsync();
}

void MapFileSelectTable::addMapWrappersAsync() {
    loadingIcon_->show();
    utils::Concurrency::run([this, alive = alive_]() {
        if (!alive->load()) {
            return;
        }
        const std::vector<gdx::FileHandle> mapFiles = getMapFilesSorted();
        for (const gdx::FileHandle& file : mapFiles) {
            if (!alive->load()) {
                return;
            }
            std::optional<MapWrapper> wrapper;
            try {
                wrapper = MapWrapper{file, logic::files::MapSaver::loadMapPreview(file)};
            } catch (...) {
                continue;
            }
            if (!wrapper.has_value()) {
                continue;
            }
            {
                std::lock_guard<std::mutex> lock(mapWrappersMutex_);
                mapWrappers_.push_back(*wrapper);
            }
            MapWrapper copiedWrapper = *wrapper;
            utils::Concurrency::runOnGLThread(
                [this, alive, copiedWrapper = std::move(copiedWrapper)]() {
                    if (!alive->load()) {
                        return;
                    }
                    addAsyncEntryToSelectBoxes(copiedWrapper);
                });
        }

        utils::Concurrency::runOnGLThread([this, alive]() {
            if (!alive->load()) {
                return;
            }
            std::weak_ptr<components::widgets::LoadingImage> weakIcon = loadingIcon_;
            loadingIcon_->hide([weakIcon]() {
                if (auto icon = weakIcon.lock()) {
                    icon->remove();
                }
            });
            // Re-sort lower SelectBox, and trigger map selection (mod select, description and preview)
            onCategorySelectBoxChange();
        });
    });
}

void MapFileSelectTable::addAsyncEntryToSelectBoxes(const MapWrapper& mapWrapper) {
    // Take the mod name where the map is stored, or if it's not a mod map, the base ruleset it's saved for
    const std::string categoryName = mapWrapper.getCategoryName();

    const auto& existingCategories = mapCategorySelectBox_->getItems();
    const bool alreadyPresent =
        std::find(existingCategories.begin(), existingCategories.end(), categoryName) !=
        existingCategories.end();

    if (!alreadyPresent) {
        std::string sortToTop;
        if (auto* setupInfo = resolveGameSetupInfo()) {
            sortToTop = setupInfo->gameParameters.baseRuleset;
        }
        const std::optional<std::string> currentSel = mapCategorySelectBox_->getSelected();
        const std::string select = currentSel.has_value() ? *currentSel : categoryName;

        // Keep Ruleset SelectBox sorted while async is running - few entries
        std::vector<std::string> newItems = existingCategories;
        newItems.push_back(categoryName);
        std::stable_sort(newItems.begin(), newItems.end(),
                         [this, &sortToTop](const std::string& lhs, const std::string& rhs) {
                             const bool lhsNotTop = (lhs != sortToTop);
                             const bool rhsNotTop = (rhs != sortToTop);
                             if (lhsNotTop != rhsNotTop) {
                                 return lhsNotTop < rhsNotTop;
                             }
                             return collator_(lhs, rhs);
                         });
        withoutCategoryChangeEvents([this, &newItems, &select]() {
            mapCategorySelectBox_->setItems(std::move(newItems));
            mapCategorySelectBox_->setSelected(select);
        });
    }

    const std::optional<std::string> selectedCat = mapCategorySelectBox_->getSelected();
    if (!selectedCat.has_value() || *selectedCat != categoryName) {
        return;
    }

    // Add the maps themselves as they come, preserving the currently selected entry
    withoutFileChangeEvents([this, &mapWrapper]() {
        const std::optional<MapWrapper> prevSelected = mapFileSelectBox_->getSelected();
        std::vector<MapWrapper> items = mapFileSelectBox_->getItems();
        items.push_back(mapWrapper);
        mapFileSelectBox_->setItems(std::move(items));
        if (prevSelected.has_value()) {
            mapFileSelectBox_->setSelected(*prevSelected);
        }
    });
}

void MapFileSelectTable::onCategorySelectBoxChange() {
    const std::optional<std::string> selectedRuleset = mapCategorySelectBox_->getSelected();

    std::vector<MapWrapper> mapFiles;
    {
        std::lock_guard<std::mutex> lock(mapWrappersMutex_);
        for (const MapWrapper& wrapper : mapWrappers_) {
            if (selectedRuleset.has_value() && wrapper.getCategoryName() == *selectedRuleset) {
                mapFiles.push_back(wrapper);
            }
        }
    }

    std::stable_sort(mapFiles.begin(), mapFiles.end(),
                     [this](const MapWrapper& lhs, const MapWrapper& rhs) {
                         return collator_(lhs.toString(), rhs.toString());
                     });

    auto getPreselect = [&]() -> std::optional<MapWrapper> {
        if (mapFiles.empty()) {
            return std::nullopt;
        }
        std::optional<std::string> modOptionPreselect;
        if (selectedRuleset.has_value()) {
            if (const auto* rs = models::ruleset::RulesetCache::instance().get(*selectedRuleset)) {
                const auto uniques = rs->modOptions.getMatchingUniques(
                    models::ruleset::unique::UniqueType::ModMapPreselection);
                if (!uniques.empty() && !uniques.front()->params.empty()) {
                    modOptionPreselect = uniques.front()->params[0];
                }
            }
        }
        if (modOptionPreselect.has_value()) {
            for (const MapWrapper& candidate : mapFiles) {
                if (candidate.fileHandle.name() == *modOptionPreselect) {
                    return candidate;
                }
            }
        } else {
            const MapWrapper* recent = nullptr;
            std::int64_t oldestTimestamp = mapFiles.front().fileHandle.lastModified();
            for (const MapWrapper& candidate : mapFiles) {
                const std::int64_t modTime = candidate.fileHandle.lastModified();
                if (modTime < oldestTimestamp) {
                    oldestTimestamp = modTime;
                }
                if (isRecentlyModified(candidate.fileHandle)) {
                    if (recent == nullptr || modTime > recent->fileHandle.lastModified()) {
                        recent = &candidate;
                    }
                }
            }
            // Do not use most recent if all maps in the category have the same time within
            // a tenth of a second (like a mod unzip does)
            if (recent != nullptr &&
                ((recent->fileHandle.lastModified() - oldestTimestamp) > 100LL ||
                 mapFiles.size() == 1)) {
                return *recent;
            }
        }
        for (const MapWrapper& candidate : mapFiles) {
            if (candidate.fileHandle.name() == preselectedName_) {
                return candidate;
            }
        }
        return mapFiles.front();
    };

    const std::optional<MapWrapper> selectedItem = getPreselect();

    // Avoid the overhead of doing a full updateRuleset + updateTables + startMapPreview
    // (all expensive) for something that will be overthrown momentarily
    withoutFileChangeEvents([this, &mapFiles, &selectedItem]() {
        mapFileSelectBox_->setItems(std::move(mapFiles));
        if (selectedItem.has_value()) {
            mapFileSelectBox_->setSelected(*selectedItem);
        }
    });

    // Now, we want this to *always* run even when setting mapFileSelectBox.selected would
    // not have fired the event (which it won't if the selection is already as asked).
    // Reasons:
    // * Mods that trip validation in updateRuleset
    // * Update description and minimap preview
    onFileSelectBoxChange();
    // In the event described above, we now have: mapFileSelectBox.selected != selectedItem.
    // Do NOT try to put back the "bad" preselection!
}

void MapFileSelectTable::onFileSelectBoxChange() {
    cancelBackgroundJobs();
    const std::optional<MapWrapper> selectionOpt = mapFileSelectBox_->getSelected();
    if (!selectionOpt.has_value()) {
        return;
    }
    const MapWrapper selection = *selectionOpt;

    std::vector<std::string> baseRulesets;
    std::vector<std::string> mapRequiredMods;
    for (const std::string& modName : selection.mapPreview.mapParameters.mods) {
        const auto* cached = models::ruleset::RulesetCache::instance().get(modName);
        if (cached != nullptr && cached->modOptions.isBaseRuleset) {
            baseRulesets.push_back(modName);
        } else {
            mapRequiredMods.push_back(modName);
        }
    }
    const std::string mapBaseRuleset =
        !baseRulesets.empty() ? baseRulesets.front() : selection.mapPreview.mapParameters.baseRuleset;

    const RuntimeHooks hooks = currentMapFileSelectHooks();
    auto* setupInfo = resolveGameSetupInfo();

    bool success = true;
    if (setupInfo != nullptr) {
        auto& gameParameters = setupInfo->gameParameters;
        // If the currently selected ruleset already satisfies the map's requirements, keep it
        // instead of clobbering the user's mod selection (e.g. when switching between maps of
        // the same base ruleset)
        bool containsAllRequired = true;
        for (const std::string& reqMod : mapRequiredMods) {
            if (!gameParameters.mods.contains(reqMod)) {
                containsAllRequired = false;
                break;
            }
        }
        const bool currentRulesetIsCompatible =
            (gameParameters.baseRuleset == mapBaseRuleset) && containsAllRequired;

        if (!currentRulesetIsCompatible) {
            gameParameters.mods.clear();
            for (const std::string& reqMod : mapRequiredMods) {
                gameParameters.mods.insert(reqMod);
            }
            gameParameters.baseRuleset = mapBaseRuleset;
            if (newGameScreen_ != nullptr && hooks.tryUpdateRuleset) {
                success = hooks.tryUpdateRuleset(*newGameScreen_, true);
            }
        }
    }

    auto rng = models::ruleset::unique::GameContext().stateBasedRandom(
        "MapFileSelectTable.onFileSelectBoxChange",
        static_cast<std::int32_t>(gdx::currentTimeMillis()));

    if (success) {
        mapNations_.clear();
        mapHumanPick_.reset();
        const auto* ruleset = resolveRuleset();
        if (ruleset != nullptr) {
            for (const std::string& nationName : selection.mapPreview.getDeclaredNations()) {
                if (const auto* nation = ruleset->nations.getPtr(nationName)) {
                    if (nation->isMajorCiv()) {
                        mapNations_.push_back(*nation);
                    }
                }
            }
            std::vector<std::string> humanCandidates;
            for (const std::string& nationName : selection.mapPreview.getNationsForHumanPlayer()) {
                if (const auto* nation = ruleset->nations.getPtr(nationName)) {
                    if (nation->isMajorCiv()) {
                        humanCandidates.push_back(nationName);
                    }
                }
            }
            if (!humanCandidates.empty()) {
                mapHumanPick_ = rng.random(humanCandidates);
            }
        }
    } else {
        mapNations_.clear();
        mapHumanPick_.reset();
    }

    if (useNationsButtonCell_ != nullptr) {
        if (mapNations_.empty()) {
            if (useNationsButtonCell_->actor) {
                removeActor(useNationsButtonCell_->actor.get());
            }
            useNationsButtonCell_->setActor(nullptr);
            useNationsButtonCell_->height(0.0f).pad(0.0f);
            invalidateHierarchy();
        } else {
            components::extensions::enable(*useNationsFromMapButton_);
            if (useNationsButtonCell_->actor.get() != useNationsFromMapButton_.get()) {
                if (useNationsButtonCell_->actor) {
                    removeActor(useNationsButtonCell_->actor.get());
                }
                addActor(useNationsFromMapButton_);
                useNationsButtonCell_->setActor(useNationsFromMapButton_);
            }
            useNationsButtonCell_->height(useNationsFromMapButton_->getPrefHeight())
                .padLeft(5.0f)
                .padTop(10.0f);
            invalidateHierarchy();
        }
    }

    const gdx::FileHandle mapFile = selection.fileHandle;
    mapParameters_->name = mapFile.name();
    if (setupInfo != nullptr) {
        setupInfo->mapFile = mapFile;
    }

    if (newGameScreen_ != nullptr && hooks.updateTables) {
        hooks.updateTables(*newGameScreen_);
    }
    hideMiniMap();
    if (success) {
        startMapPreview(mapFile);
    } else {
        // Mod error - the options have been reset by updateRuleset.
        // Note SelectBox doesn't react sensibly to _any_ clear - Group, Selection or items.
        std::vector<MapWrapper> items = mapFileSelectBox_->getItems();
        const int idx = mapFileSelectBox_->getSelectedIndex();
        if (idx >= 0 && idx < static_cast<int>(items.size())) {
            items.erase(items.begin() + idx);
        }
        // Changing the array itself is not enough, SelectBox gets out of sync, need to call setItems()
        mapFileSelectBox_->setItems(std::move(items));
        // Mirror LibGDX setItems triggering a nested onFileSelectBoxChange()
        if (!suppressFileChangeEvents_) {
            onFileSelectBoxChange();
        }
    }
}

void MapFileSelectTable::startMapPreview(const gdx::FileHandle& mapFile) {
    auto job = utils::Concurrency::run(
        [this, alive = alive_, mapFile](utils::CoroutineScope& scope) {
            try {
                logic::map::TileMap map = logic::files::MapSaver::loadMap(mapFile);
                if (!scope.isActive() || !alive->load()) {
                    return;
                }
                if (const auto* ruleset = resolveRuleset()) {
                    map.setTransients(*ruleset, false);
                }
                if (!scope.isActive() || !alive->load()) {
                    return;
                }
                // ReplayMap still paints outside its bounds - so we subtract padding and a little extra
                const float size = std::min(columnWidth_ - 40.0f, 500.0f);
                const RuntimeHooks hooks = currentMapFileSelectHooks();
                std::shared_ptr<gdx::Group> miniMap;
                if (hooks.createLoadMapPreview) {
                    miniMap = hooks.createLoadMapPreview(map, size, size);
                } else {
                    miniMap = std::make_shared<gdx::Group>();
                    miniMap->setSize(size, size);
                }
                const std::string description = map.description;
                if (!scope.isActive() || !alive->load()) {
                    return;
                }
                utils::Concurrency::runOnGLThread([this, alive, description, miniMap]() {
                    if (!alive->load()) {
                        return;
                    }
                    showDescription(description);
                    showMinimap(miniMap);
                });
            } catch (...) {
                // Ignore map load/preview failures silently, mirroring upstream
            }
        });
    job.invokeOnCompletion([this, alive = alive_](std::optional<utils::CancellationException>) {
        if (!alive->load()) {
            return;
        }
        mapPreviewJob_.reset();
    });
    mapPreviewJob_ = std::move(job);
}

void MapFileSelectTable::cancelBackgroundJobs() {
    if (mapPreviewJob_.has_value()) {
        mapPreviewJob_->cancel();
        mapPreviewJob_.reset();
    }
    if (miniMapWrapper_) {
        miniMapWrapper_->clearActions();
    }
}

void MapFileSelectTable::showMinimap(std::shared_ptr<gdx::Group> miniMap) {
    if (miniMapWrapper_->getActor().get() == miniMap.get()) {
        return;
    }
    miniMapWrapper_->clearActions();
    miniMapWrapper_->getColor().a = 0.0f;
    activeMiniMap_ = miniMap;
    miniMapWrapper_->setActor(std::move(miniMap));
    miniMapWrapper_->invalidateHierarchy();
    miniMapWrapper_->addAction(gdx::Actions::fadeIn(0.2f));
}

void MapFileSelectTable::showDescription(const std::string& text) {
    descriptionLabel_->setText(text);
    descriptionLabel_->setWidth(columnWidth_ - 20.0f);
    if (descriptionLabelCell_ != nullptr) {
        descriptionLabelCell_
            ->height(text.empty() ? 0.0f : descriptionLabel_->getPrefHeight())
            .padTop(text.empty() ? 0.0f : 10.0f);
    }
}

void MapFileSelectTable::hideMiniMap() {
    const auto currentActor = miniMapWrapper_->getActor();
    if (!currentActor) {
        return;
    }
    const RuntimeHooks hooks = currentMapFileSelectHooks();
    bool isPreview = false;
    if (hooks.isLoadMapPreview) {
        isPreview = hooks.isLoadMapPreview(currentActor.get());
    } else {
        auto active = activeMiniMap_.lock();
        isPreview = (active && active.get() == currentActor.get());
    }
    if (!isPreview) {
        return;
    }

    miniMapWrapper_->clearActions();
    std::weak_ptr<gdx::Container> weakWrapper = miniMapWrapper_;
    miniMapWrapper_->addAction(gdx::Actions::sequence({
        gdx::Actions::fadeOut(0.4f),
        gdx::Actions::run([this, alive = alive_, weakWrapper]() {
            if (!alive->load()) {
                return;
            }
            if (auto wrapper = weakWrapper.lock()) {
                // In portrait, simply removing the map preview will cause the layout to "jump".
                // With a dummy holding the empty space, it jumps later and not as far.
                auto dummy = std::make_shared<gdx::Group>();
                if (auto cur = wrapper->getActor()) {
                    dummy->setSize(cur->getWidth(), cur->getHeight());
                }
                activeMiniMap_.reset();
                wrapper->setActor(std::move(dummy));
            }
        })
    }));
}

void MapFileSelectTable::onUseNationsFromMap() {
    components::extensions::disable(*useNationsFromMapButton_);

    const RuntimeHooks hooks = currentMapFileSelectHooks();
    std::vector<models::metadata::Player>* players = nullptr;
    if (newGameScreen_ != nullptr && hooks.getPlayerPickerPlayers) {
        players = hooks.getPlayerPickerPlayers(*newGameScreen_);
    } else if (auto* setupInfo = resolveGameSetupInfo()) {
        players = &setupInfo->gameParameters.players;
    }
    if (players == nullptr) {
        return;
    }

    players->clear();

    struct NationWithTranslation {
        models::ruleset::nation::Nation nation;
        std::string translatedName;
    };

    std::vector<NationWithTranslation> sorted;
    sorted.reserve(mapNations_.size());
    for (const auto& nation : mapNations_) {
        sorted.push_back(NationWithTranslation{
            nation,
            models::translations::tr(nation.name, /*hideIcons=*/true)
        });
    }

    std::stable_sort(
        sorted.begin(), sorted.end(),
        [this](const NationWithTranslation& lhs, const NationWithTranslation& rhs) {
            const bool lhsNotHuman = !mapHumanPick_.has_value() || lhs.nation.name != *mapHumanPick_;
            const bool rhsNotHuman = !mapHumanPick_.has_value() || rhs.nation.name != *mapHumanPick_;
            if (lhsNotHuman != rhsNotHuman) {
                return lhsNotHuman < rhsNotHuman;
            }
            return collator_(lhs.translatedName, rhs.translatedName);
        });

    for (const auto& entry : sorted) {
        const auto playerType =
            (mapHumanPick_.has_value() && entry.nation.name == *mapHumanPick_)
                ? logic::civilization::PlayerTypeUtil::toMetadataPlayerType(
                      logic::civilization::PlayerType::Human)
                : logic::civilization::PlayerTypeUtil::toMetadataPlayerType(
                      logic::civilization::PlayerType::AI);
        players->emplace_back(
            std::make_shared<models::ruleset::nation::Nation>(entry.nation),
            entry.nation.name,
            playerType);
    }

    if (newGameScreen_ != nullptr && hooks.updatePlayerPickerTable) {
        hooks.updatePlayerPickerTable(*newGameScreen_);
    }
}

} // namespace unciv::ui::screens::newgamescreen
