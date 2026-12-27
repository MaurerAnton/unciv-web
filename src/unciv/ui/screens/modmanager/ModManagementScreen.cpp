#include "unciv/ui/screens/modmanager/ModManagementScreen.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/github/Github.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/tilesets/TileSetCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ActivationTypes.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/Log.hpp"
#include "unciv/utils/PlatformSpecific.hpp"

#include <algorithm>
#include <exception>
#include <ios>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::modmanager {

namespace {

std::mutex& screenHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ModManagementScreen::RuntimeHooks& screenHooksSlot() {
    static ModManagementScreen::RuntimeHooks hooks;
    return hooks;
}

constexpr float kOriginalFontSize = models::metadata::GameSettings::kOriginalFontSize;

} // namespace

// ============================================================================
// Companion helpers
// ============================================================================

std::string ModManagementScreen::cleanModName(std::string_view modName) {
    return gdx::str::replaceAll(modName, "   ", " - ");
}

// ============================================================================
// ModsScrollPane
// ============================================================================

ModManagementScreen::ModsScrollPane::ModsScrollPane(std::shared_ptr<gdx::Actor> widget,
                                                    const gdx::Skin& skin)
    : components::widgets::AutoScrollPane(std::move(widget), skin, "mods-scroll") {
    // Let them fade away, but more slowly than default (1, 1)
    setupFadeScrollBars(3.0f, 3.0f);
}

void ModManagementScreen::ModsScrollPane::setupFadeScrollBars(float fadeAlphaSeconds,
                                                              float fadeDelaySeconds) {
    fadeAlphaSeconds_ = fadeAlphaSeconds;
    fadeDelaySeconds_ = fadeDelaySeconds;
    setFadeScrollBars(true);
}

// ============================================================================
// Construction, destruction & lifecycle
// ============================================================================

ModManagementScreen::ModManagementScreen()
    : ModManagementScreen(std::nullopt, std::nullopt) {}

ModManagementScreen::ModManagementScreen(
    std::optional<std::unordered_map<std::string, ModUIData>> previousInstalledMods,
    std::optional<std::unordered_map<std::string, ModUIData>> previousOnlineMods) {
    initialize(std::move(previousInstalledMods), std::move(previousOnlineMods));
}

ModManagementScreen::~ModManagementScreen() {
    alive_->store(false, std::memory_order_release);
    if (!disposed_) {
        dispose();
    }
}

void ModManagementScreen::initialize(
    std::optional<std::unordered_map<std::string, ModUIData>> previousInstalledMods,
    std::optional<std::unordered_map<std::string, ModUIData>> previousOnlineMods) {
    game_ = UncivGame::currentOrNull();

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkin) {
        skin_ = hooks.getSkin();
    }
    if (!skin_) {
        skin_ = std::make_shared<gdx::Skin>();
        skin_->defaultFont = std::make_shared<gdx::BitmapFont>(kOriginalFontSize);
    }

    if (hooks.getSkinStrings) {
        skinStrings_ = hooks.getSkinStrings();
    } else {
        skinStrings_ = models::skins::SkinStrings();
    }

    // Initialize Stage with ExtendViewport matching BaseScreen's virtual height calculation.
    float virtualHeight = 600.0f;
    if (game_ != nullptr) {
        virtualHeight = models::metadata::GameSettings::screenSizeGetHeight(
            game_->settings.screenSize);
    }
    if (virtualHeight <= 0.0f) {
        virtualHeight = 600.0f;
    }

    auto viewport = std::make_shared<gdx::ExtendViewport>(virtualHeight, virtualHeight);
    if (gdx::Gdx::isInitialized()) {
        const int screenW = (std::max)(1, gdx::Gdx::graphics().getWidth());
        const int screenH = (std::max)(1, gdx::Gdx::graphics().getHeight());
        viewport->update(screenW, screenH, true);
    }
    stage_ = std::make_shared<gdx::Stage>(std::move(viewport));
    components::input::installShortcutDispatcher(*stage_, &globalShortcuts_);

    initPickerPane();

    // Initialize column tables, scroll panes, and options manager.
    installedModsTable_ = std::make_shared<gdx::Table>();
    installedModsTable_->defaults().pad(10.0f);
    scrollInstalledMods_ = std::make_shared<ModsScrollPane>(installedModsTable_, *skin_);

    onlineModsTable_ = std::make_shared<gdx::Table>();
    onlineModsTable_->defaults().pad(10.0f);
    scrollOnlineMods_ = std::make_shared<ModsScrollPane>(onlineModsTable_, *skin_);

    modActionTable_ = std::make_shared<ModInfoAndActionPane>();
    scrollActionTable_ = std::make_shared<ModsScrollPane>(modActionTable_, *skin_);

    optionsManager_ = std::make_unique<ModManagementOptions>(*this);

    // Populate metadata pools.
    if (previousInstalledMods.has_value()) {
        installedModInfo_ = std::move(*previousInstalledMods);
    } else {
        installedModInfo_.reserve(models::ruleset::RulesetCache::instance().size());
    }

    if (previousOnlineMods.has_value()) {
        onlineModInfo_ = std::move(*previousOnlineMods);
    } else if (game_ != nullptr && game_->files != nullptr) {
        const std::vector<ModUIData> cached = game_->files->loadModCache<ModUIData>();
        onlineModInfo_.reserve(cached.size());
        for (const ModUIData& entry : cached) {
            onlineModInfo_[entry.name] = entry;
        }
    }

    if (game_ != nullptr && game_->files != nullptr) {
        excludedModAuthors_ = game_->files->loadExcludedModAuthors();
    }
    modButtons_.reserve(100U);

    // PickerScreen styling and close action (with tileset check).
    bottomTable_->setBackground(skinStrings_.getUiBackground(
        "ModManagementScreen/BottomTable", std::nullopt, skinStrings_.skinConfig.clearColor));
    topTable_->setBackground(skinStrings_.getUiBackground(
        "ModManagementScreen/TopTable", std::nullopt, skinStrings_.skinConfig.clearColor));
    topTable_->top(); // So short lists won't vertically center everything including headers

    rightSideButton_->setVisible(false);
    components::input::onActivation(*closeButton_, [this]() {
        const std::vector<std::string> tileSets = images::ImageGetter::getAvailableTilesets();
        if (game_ != nullptr) {
            if (!tileSets.empty() && !gdx::contains(tileSets, game_->settings.tileSet)) {
                game_->settings.tileSet = tileSets.front();
            }
            auto poppedScreen = game_->popScreen();

            // We want to immediately display/hide Scenario button based on changes
            const auto gameHooks = UncivGame::getRuntimeHooks();
            const bool isMainMenu = poppedScreen != nullptr && gameHooks.asMainMenuScreen &&
                                    gameHooks.asMainMenuScreen(poppedScreen) != nullptr;
            if (isMainMenu) {
                const RuntimeHooks currentHooks = getRuntimeHooks();
                if (currentHooks.replaceWithNewMainMenuScreen) {
                    currentHooks.replaceWithNewMainMenuScreen(*game_);
                } else if (gameHooks.createMainMenuScreen) {
                    game_->replaceCurrentScreen(gameHooks.createMainMenuScreen);
                }
            }
        }
    });
    components::input::keyShortcuts(*closeButton_).add(components::input::KeyCharAndCode::BACK);

    const float labelWidth = (std::max)(stage_->getWidth() / 2.0f - 60.0f, 60.0f);
    modDescriptionLabel_ = std::make_shared<components::widgets::WrappableLabel>("", labelWidth);
    modDescriptionLabel_->setWrap(true);

    // Replace the PickerScreen's descriptionLabel
    auto labelWrapper = std::make_shared<gdx::Table>();
    labelWrapper->defaults().top().left().growX();
    descriptionLabel_->remove();
    labelWrapper->row();
    labelWrapper->add(modDescriptionLabel_).row();
    descriptionScroll_->setActor(std::move(labelWrapper));

    isPortrait_ = isNarrowerThan4to3();
    if (isPortrait_) {
        initPortrait();
    } else {
        initLandscape();
    }
    showLoadingImage();

    if (installedModInfo_.empty()) {
        refreshInstalledModInfo();
    }

    refreshInstalledModTable();

    refreshOnlineModTable(); // Refresh table - chances are we have cached data...
    reloadOnlineMods();      // ... and still try to get fresh data from online
}

void ModManagementScreen::initPickerPane() {
    closeButton_ = components::extensions::toTextButton(Constants::close);

    descriptionLabel_ = std::make_shared<gdx::Label>("");
    descriptionLabel_->setWrap(true);
    auto descriptionWithPad = std::make_shared<gdx::Table>();
    descriptionWithPad->add(descriptionLabel_).pad(10.0f).grow();
    descriptionScroll_ = std::make_shared<components::widgets::AutoScrollPane>(
        std::move(descriptionWithPad), *skin_);

    rightSideButton_ = components::extensions::toTextButton("");
    components::extensions::disable(*rightSideButton_);
    rightSideGroup_ = std::make_shared<gdx::Table>();
    rightSideGroup_->add(rightSideButton_).row();

    bottomTable_ = std::make_shared<gdx::Table>();
    bottomTable_->add(closeButton_).pad(10.0f);
    bottomTable_->add(descriptionScroll_).grow();
    bottomTable_->add(rightSideGroup_).pad(10.0f).right();

    topTable_ = std::make_shared<gdx::Table>();
    scrollPane_ = std::make_shared<components::widgets::AutoScrollPane>(topTable_);
    // ModManagementScreen passes disableScroll = true to PickerScreen
    scrollPane_->setScrollingDisabled(true, true);
    scrollPane_->clearListeners();

    pickerPane_ = std::make_shared<gdx::Table>();
    pickerPane_->setFillParent(true);
    pickerPane_->add(scrollPane_).grow().row();
    pickerPane_->add(bottomTable_).growX().maxHeight(150.0f).row();
    stage_->addActor(pickerPane_);
    pickerPane_->validate();
}

void ModManagementScreen::show() {}

void ModManagementScreen::render(float delta) {
    if (!stage_) {
        return;
    }
    stage_->act(delta);
    screenreader::ScreenReaderController::onRender(*stage_);
    stage_->draw();
}

void ModManagementScreen::resize(int width, int height) {
    if (!stage_ || !stage_->getViewport()) {
        return;
    }
    if (stage_->getViewport()->getScreenWidth() != width ||
        stage_->getViewport()->getScreenHeight() != height) {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.onResizeRecreate) {
            hooks.onResizeRecreate(recreate());
            return;
        }
        stage_->getViewport()->update(width, height, true);
    }
}

void ModManagementScreen::pause() {}

void ModManagementScreen::resume() {}

void ModManagementScreen::hide() {}

void ModManagementScreen::dispose() {
    // Make sure the worker threads will not continue trying their time-intensive job
    {
        std::lock_guard<std::mutex> lock(searchJobMutex_);
        if (runningSearchJob_.isValid()) {
            runningSearchJob_.cancel();
        }
    }
    stopBackgroundTasks_.store(true, std::memory_order_release);
    disposed_ = true;
    if (stage_) {
        stage_->dispose();
    }
}

std::shared_ptr<ModManagementScreen> ModManagementScreen::recreate() const {
    return std::shared_ptr<ModManagementScreen>(
        new ModManagementScreen(installedModInfo_, onlineModInfo_));
}

bool ModManagementScreen::isNarrowerThan4to3() const {
    if (!stage_) {
        return false;
    }
    return components::extensions::isNarrowerThan4to3(*stage_);
}

// ============================================================================
// Portrait & Landscape layout
// ============================================================================

void ModManagementScreen::initPortrait() {
    topTable_->defaults().top().pad(0.0f);

    optionsCell_ = &topTable_->add().top().growX();
    topTable_->row();

    {
        components::widgets::ExpanderTab::Config cfg;
        cfg.title = optionsManager_->getInstalledHeader();
        cfg.expanderWidth = stage_->getWidth();
        cfg.initContent = [this](gdx::Table& it) {
            it.add(scrollInstalledMods_).growX().maxHeight(stage_->getHeight() / 2.0f);
        };
        installedExpanderTab_ = std::make_shared<components::widgets::ExpanderTab>(std::move(cfg));
        topTable_->add(installedExpanderTab_).top().growX().row();
    }

    {
        components::widgets::ExpanderTab::Config cfg;
        cfg.title = optionsManager_->getOnlineHeader();
        cfg.expanderWidth = stage_->getWidth();
        cfg.initContent = [this](gdx::Table& it) {
            it.add(scrollOnlineMods_).growX().maxHeight(stage_->getHeight() / 2.0f);
        };
        onlineExpanderTab_ = std::make_shared<components::widgets::ExpanderTab>(std::move(cfg));
        topTable_->add(onlineExpanderTab_).top().padTop(10.0f).growX().row();
    }

    topTable_->add().expandY().row(); // keep action / info on the bottom if there's room to spare

    {
        components::widgets::ExpanderTab::Config cfg;
        cfg.title = "Mod info and options";
        cfg.expanderWidth = stage_->getWidth();
        cfg.initContent = [this](gdx::Table& it) {
            it.add(scrollActionTable_).growX().maxHeight(stage_->getHeight() / 2.0f);
        };
        auto infoExpander = std::make_shared<components::widgets::ExpanderTab>(std::move(cfg));
        topTable_->add(std::move(infoExpander)).bottom().padTop(10.0f).growX().row();
    }
}

void ModManagementScreen::initLandscape() {
    // Header row
    topTable_->add().expandX(); // empty cols left and right for separator
    installedHeaderLabel_ = components::extensions::toLabel(optionsManager_->getInstalledHeader());
    components::input::onClick(*installedHeaderLabel_, [this]() {
        optionsManager_->installedHeaderClicked();
    });
    topTable_->add(installedHeaderLabel_).pad(15.0f).minWidth(200.0f).padLeft(25.0f);

    onlineHeaderLabel_ = components::extensions::toLabel(optionsManager_->getOnlineHeader());
    components::input::onClick(*onlineHeaderLabel_, [this]() {
        optionsManager_->onlineHeaderClicked();
    });
    topTable_->add(onlineHeaderLabel_).pad(15.0f);
    topTable_->add(components::extensions::toLabel("")).minWidth(200.0f); // placeholder for "Mod actions"
    topTable_->add().expandX().row();

    // Horizontal separator looking like the SplitPane handle
    components::extensions::addSeparator(*topTable_, gdx::Color::CLEAR, 5, 3.0f);

    // Main row containing the three 'blocks': installed, online and information
    topTable_->add().expandX(); // skip empty first column
    topTable_->add(scrollInstalledMods_);
    topTable_->add(scrollOnlineMods_);
    topTable_->add(scrollActionTable_);
    topTable_->add().expandX().row();
}

void ModManagementScreen::setOptionsCellActor(std::shared_ptr<gdx::Actor> actor) {
    if (optionsCell_ == nullptr) {
        return;
    }
    if (optionsCell_->actor != nullptr) {
        optionsCell_->actor->remove();
    }
    optionsCell_->setActor(actor);
    if (actor != nullptr && topTable_ != nullptr) {
        topTable_->addActor(std::move(actor));
        topTable_->invalidateHierarchy();
    }
}

void ModManagementScreen::showLoadingImage() {
    components::widgets::LoadingImage::Style loadingStyle;
    loadingStyle.circleColor = gdx::Color::DARK_GRAY;
    loadingStyle.loadingColor = gdx::Color::FIREBRICK;
    // Size should fit where the Search and Filter expander will go, which is 48f high and set
    // topRight with 2f margin. When changing this, also change setPosition in landscape mode.
    auto loadingWidget = std::make_shared<components::widgets::LoadingImage>(40.0f, loadingStyle);
    loading_ = loadingWidget;

    if (isPortrait_) {
        if (optionsCell_ != nullptr) {
            optionsCell_->pad(4.0f);
            setOptionsCellActor(loadingWidget);
        }
    } else {
        optionsManager_->expander->remove();
        loadingWidget->setPosition(
            stage_->getWidth() - 6.0f, stage_->getHeight() - 6.0f, gdx::Align::topRight);
        stage_->addActor(loadingWidget);
    }

    loadingWidget->show(); // Now that it's on stage, start animation
    replaceLoadingWithOptions();

    // Allow clicking the loading icon to stop the query
    components::input::onClick(*loadingWidget, [this]() {
        bool wasActive = false;
        {
            std::lock_guard<std::mutex> lock(searchJobMutex_);
            if (runningSearchJob_.isValid() && runningSearchJob_.isActive()) {
                wasActive = true;
                runningSearchJob_.cancel();
            }
        }
        if (!wasActive) {
            return;
        }
        markOnlineQueryIncomplete();
    });
}

void ModManagementScreen::replaceLoadingWithOptions() {
    auto actorToRemove = loading_;
    if (!actorToRemove) {
        return;
    }
    loading_.reset();
    actorToRemove->remove();
    actorToRemove->dispose();

    if (isPortrait_) {
        if (optionsCell_ != nullptr) {
            optionsCell_->pad(0.0f);
            setOptionsCellActor(optionsManager_->expander);
        }
    } else {
        stage_->addActor(optionsManager_->expander);
        optionsManager_->expanderChangeEvent = [this]() {
            optionsManager_->expander->pack();
            optionsManager_->expander->setPosition(
                stage_->getWidth() - 2.0f, stage_->getHeight() - 2.0f, gdx::Align::topRight);
        };
        if (optionsManager_->expanderChangeEvent) {
            optionsManager_->expanderChangeEvent();
        }
    }
}

// ============================================================================
// Online GitHub search pagination
// ============================================================================

void ModManagementScreen::reloadOnlineMods() {
    tryDownloadPage(1);
}

void ModManagementScreen::tryDownloadPage(int pageNum) {
    auto alive = alive_;
    utils::Job job = utils::Concurrency::run(
        std::optional<std::string_view>("GitHubSearch"),
        [this, alive, pageNum](utils::CoroutineScope& scope) {
            std::optional<logic::github::GithubAPI::RepoSearch> repoSearch;
            try {
                repoSearch = logic::github::Github::tryGetGithubReposWithTopic(
                    pageNum, amountPerPage);
            } catch (const std::exception& ex) {
                utils::Log::error("Could not download mod list", ex);
                if (alive->load(std::memory_order_acquire)) {
                    std::lock_guard<std::mutex> lock(searchJobMutex_);
                    runningSearchJob_ = utils::Job();
                }
                return;
            }

            if (!scope.isActive() || !repoSearch.has_value() ||
                !alive->load(std::memory_order_acquire)) {
                return;
            }

            auto searchPtr =
                std::make_shared<logic::github::GithubAPI::RepoSearch>(std::move(*repoSearch));
            scope.launchOnGLThread([this, alive, searchPtr, pageNum]() {
                if (!alive->load(std::memory_order_acquire)) {
                    return;
                }
                addModInfoFromRepoSearch(std::move(*searchPtr), pageNum);
            });

            if (alive->load(std::memory_order_acquire)) {
                std::lock_guard<std::mutex> lock(searchJobMutex_);
                runningSearchJob_ = utils::Job();
            }
        });

    std::lock_guard<std::mutex> lock(searchJobMutex_);
    runningSearchJob_ = std::move(job);
}

void ModManagementScreen::addModInfoFromRepoSearch(
    logic::github::GithubAPI::RepoSearch repoSearch,
    int pageNum) {
    for (auto& repo : repoSearch.items) {
        if (stopBackgroundTasks_.load(std::memory_order_acquire)) {
            return;
        }
        repo.name = logic::github::repoNameToFolderName(repo.name);

        models::ruleset::Ruleset* installedMod = nullptr;
        for (auto& [key, cachedRuleset] : models::ruleset::RulesetCache::instance()) {
            (void)key;
            if (cachedRuleset.name == repo.name) {
                installedMod = &cachedRuleset;
                break;
            }
        }

        const bool isUpdatedVersionOfInstalledMod =
            installedMod != nullptr &&
            !installedMod->modOptions.lastUpdated.empty() &&
            installedMod->modOptions.lastUpdated != repo.pushed_at;

        if (installedMod != nullptr) {
            if (isUpdatedVersionOfInstalledMod) {
                const auto infoIt = installedModInfo_.find(repo.name);
                if (infoIt != installedModInfo_.end()) {
                    infoIt->second.hasUpdate = true;
                    const auto btnIt = modButtons_.find(infoIt->second);
                    if (btnIt != modButtons_.end() && btnIt->second != nullptr) {
                        btnIt->second->updateUIData(infoIt->second);
                        btnIt->second->updateIndicators();
                    }
                }
            }

            if (installedMod->modOptions.author.empty()) {
                try {
                    if (!installedMod->folderLocation.has_value()) {
                        throw std::runtime_error(
                            "Installed mod has no folderLocation: " + installedMod->name);
                    }
                    logic::github::Github::rewriteModOptions(repo, *installedMod->folderLocation);
                } catch (const unciv::json::SerializationException& ex) {
                    utils::Log::error("Error while adding mod info from repo search:", ex);
                    return;
                } catch (const std::exception& ex) {
                    utils::Log::error("Error while adding mod info from repo search:", ex);
                    return;
                }
                installedMod->modOptions.author = repo.owner.login;
                installedMod->modOptions.modSize = repo.size;
                installedMod->modOptions.topics = repo.topics;
            }
        }

        ModUIData mod(repo, isUpdatedVersionOfInstalledMod);
        onlineModInfo_[repo.name] = mod;
        modButtons_.erase(mod); // Remove cached mod button since we have NEW DATA
        if (mod.matchesFilter(optionsManager_->getFilter()) &&
            !gdx::contains(excludedModAuthors_, mod.author())) {
            onlineModsTable_->add(getCachedModButton(mod)).row();
        }
    }

    if (game_ != nullptr && game_->files != nullptr) {
        std::vector<ModUIData> cacheSnapshot;
        cacheSnapshot.reserve(onlineModInfo_.size());
        for (const auto& [name, data] : onlineModInfo_) {
            (void)name;
            cacheSnapshot.push_back(data);
        }
        auto filesPtr = game_->files;
        utils::Concurrency::run(
            std::optional<std::string_view>("Cache mod list"),
            [filesPtr, cacheSnapshot = std::move(cacheSnapshot)]() {
                filesPtr->saveModCache<ModUIData>(cacheSnapshot);
            });
    }

    // Now the tasks after the 'page' of search results has been fully processed.
    // The search has reached the last page!
    if (static_cast<int>(repoSearch.items.size()) < amountPerPage) {
        // Check: It is also not impossible we missed a mod - just inform user
        if (repoSearch.incomplete_results) {
            markOnlineQueryIncomplete();
        }
    }

    onlineModsTable_->pack();
    // Shouldn't actor.parent.actor = actor be a no-op? No, it has side effects we need.
    scrollOnlineMods_->setActor(onlineModsTable_);

    // Continue search unless last page was reached
    if (static_cast<int>(repoSearch.items.size()) >= amountPerPage &&
        !stopBackgroundTasks_.load(std::memory_order_acquire)) {
        tryDownloadPage(pageNum + 1);
    }
}

void ModManagementScreen::markOnlineQueryIncomplete() {
    auto retryLabel = components::extensions::toLabel(
        "Online query result is incomplete", gdx::Color::RED);
    retryLabel->setTouchable(gdx::Touchable::enabled);
    components::input::onClick(*retryLabel, [this]() {
        showLoadingImage();
        reloadOnlineMods();
    });
    onlineModsTable_->add(std::move(retryLabel));
}

// ============================================================================
// Selection synchronization between installed and online columns
// ============================================================================

void ModManagementScreen::syncOnlineSelected(const std::string& modName,
                                             const std::shared_ptr<ModDecoratedButton>& button) {
    syncSelected(modName, button, installedModInfo_, *scrollInstalledMods_);
}

void ModManagementScreen::syncInstalledSelected(
    const std::string& modName,
    const std::shared_ptr<ModDecoratedButton>& button) {
    syncSelected(modName, button, onlineModInfo_, *scrollOnlineMods_);
}

void ModManagementScreen::syncSelected(
    const std::string& modName,
    const std::shared_ptr<ModDecoratedButton>& button,
    const std::unordered_map<std::string, ModUIData>& modNameToData,
    gdx::ScrollPane& scroll) {
    // Manage selection color for user selection
    if (lastSelectedButton_ != nullptr) {
        lastSelectedButton_->setColor(gdx::Color::WHITE);
    }
    if (button != nullptr) {
        button->setColor(gdx::Color::BLUE);
    }
    lastSelectedButton_ = button;
    if (lastSelectedButton_ != lastSyncMarkedButton_ && lastSyncMarkedButton_ != nullptr) {
        lastSyncMarkedButton_->setColor(gdx::Color::WHITE);
    }
    lastSyncMarkedButton_.reset();

    // Look for sync-able same mod in other list
    const auto dataIt = modNameToData.find(modName);
    if (dataIt == modNameToData.end()) {
        return;
    }
    const auto btnIt = modButtons_.find(dataIt->second);
    if (btnIt == modButtons_.end() || btnIt->second == nullptr) {
        return;
    }
    auto buttonInOtherList = btnIt->second;

    // Scroll into view - we know the containing Tables all have cell default padding 10f
    const auto scrollActor = scroll.getActor();
    const float actorWidth = scrollActor != nullptr ? scrollActor->getWidth() : 0.0f;
    scroll.scrollTo(0.0f,
                    buttonInOtherList->getY() - 10.0f,
                    actorWidth,
                    buttonInOtherList->getHeight() + 20.0f,
                    true,
                    false);
    // Color it so it's easier to find. ROYAL and SLATE are too dark.
    buttonInOtherList->setColor(gdx::Color::valueOf("7499ab")); // about halfway between royal and sky
    lastSyncMarkedButton_ = std::move(buttonInOtherList);
}

// ============================================================================
// Download from URL popup & online button actions
// ============================================================================

std::shared_ptr<gdx::TextButton> ModManagementScreen::getDownloadFromUrlButton() {
    auto downloadButton = components::extensions::toTextButton("Download mod from URL");
    components::input::onClick(*downloadButton, [this]() {
        openDownloadFromUrlPopup();
    });
    return downloadButton;
}

void ModManagementScreen::openDownloadFromUrlPopup() {
    if (!stage_) {
        return;
    }

    auto popup = std::make_shared<gdx::Table>();
    popup->setName("DownloadFromUrlPopup");
    popup->setBackground(skinStrings_.getUiBackground(
        "General/Border", std::nullopt, gdx::Color(0x102035EEu)));
    popup->pad(20.0f);
    popup->defaults().pad(10.0f);

    const float popupLabelWidth = (std::max)(stage_->getWidth() * 0.5f, 200.0f);
    auto promptLabel = std::make_shared<components::widgets::WrappableLabel>(
        "Please enter the mod repository -or- archive zip -or- branch -or- release -or- commit url:",
        popupLabelWidth);
    promptLabel->setWrap(true);
    popup->add(std::move(promptLabel)).row();

    auto textField = std::make_shared<components::widgets::UncivTextField>("");
    textField->setMaxLength(666);
    popup->add(textField).width(stage_->getWidth() / 2.0f).row();

    auto pasteLinkButton = components::extensions::toTextButton("Paste from clipboard");
    components::input::onClick(*pasteLinkButton, [textField]() {
        textField->setText(gdx::Gdx::app().getClipboard().getContents());
    });
    popup->add(std::move(pasteLinkButton)).row();

    auto closePopup = [popup]() {
        popup->remove();
    };

    auto actualDownloadButton = components::extensions::toTextButton("Download");
    auto alive = alive_;
    components::input::onClick(
        *actualDownloadButton,
        [this, alive, actualDownloadButton, textField, closePopup]() {
            setStartingDownload(*actualDownloadButton);
            const std::string enteredUrl = textField->getText();
            utils::Concurrency::run([this, alive, actualDownloadButton, enteredUrl, closePopup]() {
                std::optional<logic::github::GithubAPI::Repo> repoOpt =
                    logic::github::GithubAPI::Repo::parseUrl(enteredUrl);
                if (!alive->load(std::memory_order_acquire)) {
                    return;
                }
                if (!repoOpt.has_value()) {
                    utils::Concurrency::runOnGLThread([this, alive, actualDownloadButton]() {
                        if (!alive->load(std::memory_order_acquire)) {
                            return;
                        }
                        showToast("\xC2\xAB" "RED" "\xC2\xBB" "{Invalid link!}" "\xC2\xAB" "\xC2\xBB");
                        actualDownloadButton->setText(models::translations::tr("Download"));
                        components::extensions::enable(*actualDownloadButton);
                    });
                } else {
                    auto repoPtr = std::make_shared<logic::github::GithubAPI::Repo>(
                        std::move(*repoOpt));
                    downloadMod(
                        std::move(repoPtr),
                        [alive, actualDownloadButton](
                            logic::github::DownloadAndExtractState state,
                            std::optional<int> progress) {
                            const std::string translated = models::translations::tr(
                                logic::github::downloadAndExtractStateMessage(state, progress));
                            utils::Concurrency::runOnGLThread(
                                [alive, actualDownloadButton, translated]() {
                                    if (!alive->load(std::memory_order_acquire)) {
                                        return;
                                    }
                                    actualDownloadButton->setText(translated);
                                });
                        },
                        closePopup);
                }
            });
        });
    popup->add(actualDownloadButton).row();

    auto closeButton = components::extensions::toTextButton(Constants::close);
    components::input::onActivation(*closeButton, closePopup);
    components::input::keyShortcuts(*closeButton).add(components::input::KeyCharAndCode::BACK);
    popup->add(std::move(closeButton)).row();

    popup->pack();
    components::extensions::center(*popup, *stage_);
    stage_->addActor(std::move(popup));
}

void ModManagementScreen::onlineButtonAction(
    std::shared_ptr<logic::github::GithubAPI::Repo> repo,
    const std::shared_ptr<ModDecoratedButton>& button) {
    if (!repo) {
        return;
    }
    syncOnlineSelected(repo->name, button);
    showModDescription(repo->name);

    if (!repo->hasUpdatedSize) {
        // Setting this later would mean a failed query is repeated on the next mod click,
        // and click-spamming would launch several GitHub queries.
        repo->hasUpdatedSize = true;
        auto alive = alive_;
        utils::Concurrency::run(
            std::optional<std::string_view>("GitHubParser"),
            [this, alive, repo](utils::CoroutineScope& scope) {
                try {
                    const int repoSize = logic::github::Github::getRepoSize(*repo);
                    if (repoSize > -1 && alive->load(std::memory_order_acquire)) {
                        scope.launchOnGLThread([this, alive, repo, repoSize]() {
                            if (!alive->load(std::memory_order_acquire)) {
                                return;
                            }
                            repo->size = repoSize;
                            if (selectedMod_ == repo) {
                                modActionTable_->updateSize(repoSize);
                            }
                        });
                    }
                } catch (const std::ios_base::failure&) {
                    // Parsing of mod size failed, do nothing
                } catch (const std::runtime_error&) {
                    // Network or JSON error while parsing mod size, do nothing
                }
            });
    }

    rightSideButton_->setVisible(true);
    components::extensions::enable(*rightSideButton_);
    const auto installedIt = installedModInfo_.find(repo->name);
    const bool hasUpdate = (installedIt != installedModInfo_.end() && installedIt->second.hasUpdate);
    const std::string label = hasUpdate
                                  ? ("Update [" + cleanModName(repo->name) + "]")
                                  : ("Download [" + cleanModName(repo->name) + "]");
    rightSideButton_->setText(models::translations::tr(label));
    components::input::clearActivationActions(*rightSideButton_,
                                              components::input::ActivationTypes::Tap);

    if (utils::PlatformSpecific::current().canDownloadFromUrl()) {
        auto alive = alive_;
        components::input::onClick(*rightSideButton_, [this, alive, repo]() {
            setStartingDownload(*rightSideButton_);
            // If updating an installed mod, download from the branch it was originally installed from
            if (const auto* installedRuleset =
                    models::ruleset::RulesetCache::instance().get(repo->name)) {
                if (!installedRuleset->modOptions.defaultBranch.empty()) {
                    repo->default_branch = installedRuleset->modOptions.defaultBranch;
                }
            }
            downloadMod(
                repo,
                [this, alive](logic::github::DownloadAndExtractState state,
                              std::optional<int> progress) {
                    const std::string translated = models::translations::tr(
                        logic::github::downloadAndExtractStateMessage(state, progress));
                    utils::Concurrency::runOnGLThread([this, alive, translated]() {
                        if (!alive->load(std::memory_order_acquire)) {
                            return;
                        }
                        rightSideButton_->setText(translated);
                    });
                },
                [this, alive]() {
                    if (!alive->load(std::memory_order_acquire)) {
                        return;
                    }
                    setFinishedDownload(*rightSideButton_);
                });
        });
    } else {
        components::extensions::disable(*rightSideButton_);
    }

    selectedMod_ = repo;
    modActionTable_->update(*repo);
}

void ModManagementScreen::setStartingDownload(gdx::TextButton& button) {
    button.setText(models::translations::tr("Downloading..."));
    components::extensions::disable(button);
}

void ModManagementScreen::setFinishedDownload(gdx::TextButton& button) {
    // Note while setStartingDownload is called from three places, this one is only used once.
    // This serves as reminder that the other uses will close or clear and repopulate the button's container.
    button.setText(models::translations::tr("Downloaded!"));
    // Not re-enabling it here: Changing selection does
}

// ============================================================================
// Background mod download & cache refresh
// ============================================================================

void ModManagementScreen::downloadMod(
    std::shared_ptr<logic::github::GithubAPI::Repo> repo,
    std::function<void(logic::github::DownloadAndExtractState, std::optional<int>)>
        updateProgressPercent,
    std::function<void()> postAction) {
    if (!repo) {
        return;
    }
    auto alive = alive_;
    utils::Concurrency::run(
        std::optional<std::string_view>("DownloadMod"),
        [this, alive, repo, updateProgressPercent = std::move(updateProgressPercent),
         postAction = std::move(postAction)](utils::CoroutineScope& scope) {
            try {
                std::optional<gdx::FileHandle> modFolderOpt =
                    repo->downloadAndExtract(updateProgressPercent);
                if (!modFolderOpt.has_value()) {
                    // downloadAndExtract returns nullopt for 404 errors and the like -> display something!
                    throw std::runtime_error("Exception during GitHub download");
                }
                const gdx::FileHandle modFolder = std::move(*modFolderOpt);
                scope.launchOnGLThread([this, alive, modFolder, postAction]() {
                    if (!alive->load(std::memory_order_acquire)) {
                        return;
                    }
                    const std::string repoName = modFolder.name(); // repo.name still has replaced '-'s
                    auto closeToast = showToast("[" + repoName + "] Downloaded!");
                    reloadCachesAfterModChange(/*isDelete=*/false, modFolder.name(),
                                               [this, closeToast, repoName]() {
                                                   if (closeToast) {
                                                       closeToast();
                                                   }
                                                   const std::string msg =
                                                       "{[" + repoName +
                                                       "] was downloaded, but is defective!}"
                                                       "\n{For more information, see Options-Locate mod errors.}";
                                                   showToast(msg, 4000);
                                               });

                    if (const auto* downloadedRuleset =
                            models::ruleset::RulesetCache::instance().get(repoName)) {
                        if (downloadedRuleset->modOptions.hasUnique(
                                models::ruleset::unique::UniqueType::ModIsAudioVisualOnly)) {
                            if (game_ != nullptr) {
                                game_->settings.visualMods.add(repoName);
                            }
                        }
                    }

                    updateInstalledModUIData(repoName);
                    refreshInstalledModTable();
                    if (lastSelectedButton_ != nullptr) {
                        syncOnlineSelected(repoName, lastSelectedButton_);
                    }
                    showModDescription(repoName);
                    unMarkUpdatedMod(repoName);
                    if (postAction) {
                        postAction();
                    }
                });
            } catch (const logic::UncivShowableException& ex) {
                utils::Log::error("Could not download " + repo->toString(), ex);
                const std::string exMessage = ex.message();
                scope.launchOnGLThread([this, alive, exMessage, postAction]() {
                    if (!alive->load(std::memory_order_acquire)) {
                        return;
                    }
                    showToast(exMessage);
                    if (postAction) {
                        postAction();
                    }
                });
            } catch (const std::exception& ex) {
                utils::Log::error("Could not download " + repo->toString(), ex);
                const std::string repoName = repo->name;
                scope.launchOnGLThread([this, alive, repoName, postAction]() {
                    if (!alive->load(std::memory_order_acquire)) {
                        return;
                    }
                    showToast("Could not download [" + repoName + "]");
                    if (postAction) {
                        postAction();
                    }
                });
            }
        });
}

void ModManagementScreen::updateInstalledModUIData(const std::string& modName) {
    models::ruleset::Ruleset* ruleset = models::ruleset::RulesetCache::instance().get(modName);
    if (ruleset == nullptr) {
        return; // Bail if download was not actually successful
    }
    // When someone marks a Mod as 'permanent audiovisual', then deletes it, then redownloads,
    // that 'permanent audiovisual' will still be valid.
    const bool isVisual = (game_ != nullptr) && game_->settings.visualMods.contains(modName);
    ModUIData newModUIData(ruleset, isVisual);
    installedModInfo_[modName] = newModUIData;

    // The ModUIData in the actual button is now out of sync, but can be indexed using the new instance
    const auto btnIt = modButtons_.find(newModUIData);
    if (btnIt != modButtons_.end() && btnIt->second != nullptr) {
        auto button = btnIt->second;
        button->updateUIData(newModUIData);
        // The listeners have also captured a now outdated ModUIData
        components::input::clearActivationActions(*button,
                                                  components::input::ActivationTypes::Tap);
        setModButtonOnClick(button, newModUIData);
        // Simulate click to update the ModInfoAndActionPane
        installedButtonAction(newModUIData, button);
    }
}

void ModManagementScreen::unMarkUpdatedMod(const std::string& name) {
    if (const auto it = installedModInfo_.find(name); it != installedModInfo_.end()) {
        it->second.hasUpdate = false;
        const auto btnIt = modButtons_.find(it->second);
        if (btnIt != modButtons_.end() && btnIt->second != nullptr) {
            btnIt->second->updateUIData(it->second);
            btnIt->second->updateIndicators();
        }
    }
    if (const auto it = onlineModInfo_.find(name); it != onlineModInfo_.end()) {
        it->second.hasUpdate = false;
        const auto btnIt = modButtons_.find(it->second);
        if (btnIt != modButtons_.end() && btnIt->second != nullptr) {
            btnIt->second->updateUIData(it->second);
            btnIt->second->setText(cleanModName(name));
        }
    }
    if (optionsManager_->sortInstalled == ModManagementOptions::SortType::Status) {
        refreshInstalledModTable();
    }
    if (optionsManager_->sortOnline == ModManagementOptions::SortType::Status) {
        refreshOnlineModTable();
    }
}

void ModManagementScreen::refreshInstalledModActions(const models::ruleset::Ruleset& mod) {
    selectedMod_.reset();
    // Show mod information first - this starts by clearing modActionTable
    modActionTable_->update(mod);

    const std::string modName = mod.name;
    const std::string defaultBranch = mod.modOptions.defaultBranch;

    // The mod may have been deleted by the user while an update download was in progress
    const auto infoIt = installedModInfo_.find(modName);
    if (infoIt == installedModInfo_.end()) {
        return;
    }
    ModUIData& modInfo = infoIt->second;

    // Offer 'permanent visual mod' toggle
    const bool isVisualMod = (game_ != nullptr) && game_->settings.visualMods.contains(modName);
    if (modInfo.isVisual != isVisualMod) {
        modInfo.isVisual = isVisualMod;
        const auto btnIt = modButtons_.find(modInfo);
        if (btnIt != modButtons_.end() && btnIt->second != nullptr) {
            btnIt->second->updateUIData(modInfo);
            btnIt->second->updateIndicators();
        }
    }

    modActionTable_->addVisualCheckBox(isVisualMod, [this, modName](bool checked) {
        if (game_ != nullptr) {
            if (checked) {
                game_->settings.visualMods.add(modName);
            } else {
                game_->settings.visualMods.erase(modName);
            }
            game_->settings.save();
        }
        images::ImageGetter::reloadImages();
        if (const auto* refreshedMod = models::ruleset::RulesetCache::instance().get(modName)) {
            refreshInstalledModActions(*refreshedMod);
        }
        if (optionsManager_->sortInstalled == ModManagementOptions::SortType::Status) {
            refreshInstalledModTable();
        }
    });

    auto checkModButton =
        components::extensions::toTextButton("Check [" + cleanModName(modInfo.name) + "]");
    components::input::onClick(*checkModButton, [this, modName]() {
        openModCheckOptionsPopup(modName);
    });
    modActionTable_->add(std::move(checkModButton)).row();

    auto updateModButton = modActionTable_->addUpdateModButton(modInfo);
    if (!updateModButton) {
        return;
    }
    auto alive = alive_;
    components::input::onClick(
        *updateModButton,
        [this, alive, updateModButton, modName, defaultBranch]() {
            setStartingDownload(*updateModButton);
            const auto onlineIt = onlineModInfo_.find(modName);
            if (onlineIt == onlineModInfo_.end() || onlineIt->second.repo == nullptr) {
                return;
            }
            auto repo = onlineIt->second.repo;
            // Use the branch the mod was originally downloaded from, not the repo's current default
            if (!defaultBranch.empty()) {
                repo->default_branch = defaultBranch;
            }
            downloadMod(
                std::move(repo),
                [alive, updateModButton](logic::github::DownloadAndExtractState state,
                                         std::optional<int> progress) {
                    const std::string translated = models::translations::tr(
                        logic::github::downloadAndExtractStateMessage(state, progress));
                    utils::Concurrency::runOnGLThread([alive, updateModButton, translated]() {
                        if (!alive->load(std::memory_order_acquire)) {
                            return;
                        }
                        updateModButton->setText(translated);
                    });
                },
                [this, alive, modName]() {
                    if (!alive->load(std::memory_order_acquire)) {
                        return;
                    }
                    if (const auto* refreshedMod =
                            models::ruleset::RulesetCache::instance().get(modName)) {
                        refreshInstalledModActions(*refreshedMod);
                    }
                });
        });
}

void ModManagementScreen::refreshInstalledModInfo() {
    installedModInfo_.clear();
    for (auto& [key, mod] : models::ruleset::RulesetCache::instance()) {
        (void)key;
        if (mod.name.empty()) {
            continue;
        }
        const bool isVisual = (game_ != nullptr) && game_->settings.visualMods.contains(mod.name);
        installedModInfo_[mod.name] = ModUIData(&mod, isVisual);
    }
}

std::shared_ptr<ModDecoratedButton> ModManagementScreen::getCachedModButton(const ModUIData& mod) {
    const auto it = modButtons_.find(mod);
    if (it != modButtons_.end() && it->second != nullptr) {
        return it->second;
    }
    auto newButton = std::make_shared<ModDecoratedButton>(mod);
    setModButtonOnClick(newButton, mod);
    modButtons_[mod] = newButton;
    return newButton;
}

void ModManagementScreen::setModButtonOnClick(const std::shared_ptr<ModDecoratedButton>& button,
                                              const ModUIData& mod) {
    if (mod.isInstalled()) {
        components::input::onClick(*button, [this, mod, button]() {
            installedButtonAction(mod, button);
        });
    } else {
        components::input::onClick(*button, [this, repo = mod.repo, button]() {
            onlineButtonAction(repo, button);
        });
    }
}

void ModManagementScreen::refreshInstalledModTable() {
    const std::string newHeaderText = optionsManager_->getInstalledHeader();
    if (installedHeaderLabel_ != nullptr) {
        installedHeaderLabel_->setText(newHeaderText);
    }
    if (installedExpanderTab_ != nullptr) {
        installedExpanderTab_->setText(newHeaderText);
    }

    installedModsTable_->clearChildren();
    const ModManagementOptions::Filter filter = optionsManager_->getFilter();

    std::vector<const ModUIData*> sortedMods;
    sortedMods.reserve(installedModInfo_.size());
    for (const auto& [name, data] : installedModInfo_) {
        (void)name;
        sortedMods.push_back(&data);
    }
    const auto comparator =
        ModManagementOptions::sortTypeComparator(optionsManager_->sortInstalled);
    std::stable_sort(sortedMods.begin(), sortedMods.end(),
                     [comparator](const ModUIData* a, const ModUIData* b) {
                         return comparator(*a, *b);
                     });

    for (const ModUIData* mod : sortedMods) {
        if (!mod->matchesFilter(filter)) {
            continue;
        }
        installedModsTable_->add(getCachedModButton(*mod)).row();
    }
}

void ModManagementScreen::installedButtonAction(
    const ModUIData& mod,
    const std::shared_ptr<ModDecoratedButton>& button) {
    rightSideButton_->setVisible(true);

    syncInstalledSelected(mod.name, button);
    if (mod.ruleset != nullptr) {
        refreshInstalledModActions(*mod.ruleset);
    }
    const std::string deleteText = "Delete [" + cleanModName(mod.name) + "]";
    rightSideButton_->setText(models::translations::tr(deleteText));
    // Don't let the player think they can delete Vanilla and G&K rulesets
    const bool canDelete = (mod.ruleset != nullptr) && mod.ruleset->folderLocation.has_value();
    components::extensions::setEnabled(*rightSideButton_, canDelete);
    showModDescription(mod.name);
    // clearListeners would also kill mouseover styling
    components::input::clearActivationActions(*rightSideButton_,
                                              components::input::ActivationTypes::Tap);
    const std::string modName = mod.name;
    components::input::onClick(*rightSideButton_, [this, modName, deleteText]() {
        components::extensions::setEnabled(*rightSideButton_, false);
        showConfirmPopup(
            "Are you SURE you want to delete this mod?",
            deleteText,
            /*isConfirmPositive=*/false,
            /*restoreDefault=*/[this]() {
                components::extensions::setEnabled(*rightSideButton_, true);
            },
            /*action=*/[this, modName]() {
                if (const auto* ruleset = models::ruleset::RulesetCache::instance().get(modName)) {
                    deleteMod(*ruleset);
                }
                modActionTable_->clear();
                rightSideButton_->setText(
                    models::translations::tr("[" + cleanModName(modName) + "] was deleted."));
            });
    });
}

void ModManagementScreen::deleteMod(const models::ruleset::Ruleset& mod) {
    const std::string modName = mod.name;
    if (mod.folderLocation.has_value()) {
        mod.folderLocation->deleteDirectory();
    }
    reloadCachesAfterModChange(/*isDelete=*/true, modName);
    installedModInfo_.erase(modName);
    unMarkUpdatedMod(modName);
    refreshInstalledModTable();
}

void ModManagementScreen::reloadCachesAfterModChange(bool isDelete,
                                                     const std::string& modName,
                                                     std::function<void()> onError) {
    if (isDelete) {
        models::ruleset::RulesetCache::instance().erase(modName);
    } else {
        const std::vector<std::string> errorLines =
            models::ruleset::RulesetCache::instance().reloadSingleRuleset(modName);
        if (!errorLines.empty() && onError) {
            onError();
        }
    }

    models::tilesets::TileSetCache::instance().loadTileSetConfigs();
    images::ImageGetter::reloadImages();
    if (UncivGame::isCurrentInitialized()) {
        UncivGame::current().translations.tryReadTranslationForCurrentLanguage();
    }
}

void ModManagementScreen::refreshOnlineModTable() {
    const std::string newHeaderText = optionsManager_->getOnlineHeader();
    if (onlineHeaderLabel_ != nullptr) {
        onlineHeaderLabel_->setText(newHeaderText);
    }
    if (onlineExpanderTab_ != nullptr) {
        onlineExpanderTab_->setText(newHeaderText);
    }

    onlineModsTable_->clearChildren();
    if (utils::PlatformSpecific::current().canDownloadFromUrl()) {
        onlineModsTable_->add(getDownloadFromUrlButton()).row();
    }

    const ModManagementOptions::Filter filter = optionsManager_->getFilter();
    // Important: sortedMods holds pointers to the original values so referenced buttons stay valid.
    // We update layout here without replacing ModUIData instances so button references stay valid.
    std::vector<const ModUIData*> sortedMods;
    sortedMods.reserve(onlineModInfo_.size());
    for (const auto& [name, data] : onlineModInfo_) {
        (void)name;
        sortedMods.push_back(&data);
    }
    const auto comparator = ModManagementOptions::sortTypeComparator(optionsManager_->sortOnline);
    std::stable_sort(sortedMods.begin(), sortedMods.end(),
                     [comparator](const ModUIData* a, const ModUIData* b) {
                         return comparator(*a, *b);
                     });

    for (const ModUIData* mod : sortedMods) {
        if (!mod->matchesFilter(filter) || gdx::contains(excludedModAuthors_, mod->author())) {
            continue;
        }
        onlineModsTable_->add(getCachedModButton(*mod)).row();
    }

    onlineModsTable_->pack();
    scrollOnlineMods_->setActor(onlineModsTable_);
}

void ModManagementScreen::showModDescription(const std::string& modName) {
    const auto onlineIt = onlineModInfo_.find(modName);
    const std::string onlineModDescription =
        (onlineIt != onlineModInfo_.end()) ? onlineIt->second.description : std::string();

    const auto installedIt = installedModInfo_.find(modName);
    const std::string installedModDescription =
        (installedIt != installedModInfo_.end()) ? installedIt->second.description : std::string();

    const std::string separator =
        (onlineModDescription.empty() || installedModDescription.empty()) ? "" : "\n";
    modDescriptionLabel_->setText(onlineModDescription + separator + installedModDescription);
}

// ============================================================================
// Popup helpers (delegating to RuntimeHooks with built-in Scene2D fallbacks)
// ============================================================================

std::function<void()> ModManagementScreen::showToast(const std::string& message,
                                                     std::int64_t durationMs) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showToast) {
        return hooks.showToast(message, *this, durationMs);
    }
    if (!stage_) {
        return {};
    }

    auto toastTable = std::make_shared<gdx::Table>();
    toastTable->setName("ToastPopup");
    toastTable->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.1f, 0.1f, 0.15f, 0.9f)));
    toastTable->pad(12.0f);

    auto toastLabel = std::make_shared<components::widgets::ColorMarkupLabel>(message);
    toastLabel->setWrap(true);
    toastLabel->setAlignment(gdx::Align::center);
    toastTable->add(std::move(toastLabel)).width(stage_->getWidth() / 2.0f);
    toastTable->pack();
    toastTable->setPosition(
        (stage_->getWidth() - toastTable->getWidth()) * 0.5f,
        stage_->getHeight() - (toastTable->getHeight() + 20.0f));

    const float durationSeconds = static_cast<float>((std::max)(durationMs, std::int64_t{0})) / 1000.0f;
    toastTable->addAction(gdx::Actions::sequence({
        gdx::Actions::delay(durationSeconds),
        gdx::Actions::removeActor()
    }));
    stage_->addActor(toastTable);

    return [toastTable]() {
        toastTable->clearActions();
        toastTable->remove();
    };
}

void ModManagementScreen::showConfirmPopup(const std::string& question,
                                           const std::string& confirmText,
                                           bool isConfirmPositive,
                                           std::function<void()> restoreDefault,
                                           std::function<void()> action) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showConfirmPopup) {
        hooks.showConfirmPopup(*this,
                               question,
                               confirmText,
                               isConfirmPositive,
                               std::move(restoreDefault),
                               std::move(action));
        return;
    }
    if (!stage_) {
        return;
    }

    auto popup = std::make_shared<gdx::Table>();
    popup->setName("ConfirmPopup");
    popup->setBackground(skinStrings_.getUiBackground(
        "General/Border", std::nullopt, gdx::Color(0x102035EEu)));
    popup->pad(20.0f);
    popup->defaults().pad(10.0f);

    auto promptLabel = components::extensions::toLabel(question);
    promptLabel->setAlignment(gdx::Align::center);
    popup->add(std::move(promptLabel)).colspan(2).row();

    auto cancelButton = components::extensions::toTextButton(Constants::cancel);
    components::input::onActivation(
        *cancelButton,
        [popup, restoreFn = std::move(restoreDefault)]() {
            popup->remove();
            if (restoreFn) {
                restoreFn();
            }
        });
    components::input::keyShortcuts(*cancelButton).add(components::input::KeyCharAndCode::BACK);
    popup->add(std::move(cancelButton));

    auto confirmButton = components::extensions::toTextButton(confirmText);
    components::input::onActivation(
        *confirmButton,
        [popup, actionFn = std::move(action)]() {
            popup->remove();
            if (actionFn) {
                actionFn();
            }
        });
    components::input::keyShortcuts(*confirmButton).add(components::input::KeyCharAndCode::RETURN);
    popup->add(std::move(confirmButton)).row();

    popup->pack();
    components::extensions::center(*popup, *stage_);
    stage_->addActor(std::move(popup));
}

void ModManagementScreen::openModCheckOptionsPopup(const std::string& modName) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openOptionsPopup) {
        hooks.openOptionsPopup(*this, "ModCheck", modName);
        return;
    }
    utils::Log::debug("OptionsPopup(ModCheck, %s) hook not registered", modName);
}

// ============================================================================
// RuntimeHooks registry
// ============================================================================

void ModManagementScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(screenHooksMutex());
    screenHooksSlot() = std::move(hooks);
}

ModManagementScreen::RuntimeHooks ModManagementScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(screenHooksMutex());
    return screenHooksSlot();
}

void ModManagementScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(screenHooksMutex());
    screenHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::modmanager
