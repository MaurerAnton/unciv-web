#include "unciv/ui/screens/mainmenuscreen/MainMenuScreen.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/GameStarter.hpp"
#include "unciv/logic/HolidayDates.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerator.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/tilesets/TileSetCache.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/tilegroups/TileGroupMap.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/images/IconTextButton.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/mainmenuscreen/EasterEggFloatingArt.hpp"
#include "unciv/ui/screens/mainmenuscreen/EasterEggRulesets.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <mutex>
#include <new>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::ui::screens::mainmenuscreen {

namespace {

std::mutex& mainMenuHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MainMenuScreen::RuntimeHooks& mainMenuHooksSlot() {
    static MainMenuScreen::RuntimeHooks hooks;
    return hooks;
}

MainMenuScreen::RuntimeHooks currentMainMenuHooks() {
    std::lock_guard<std::mutex> lock(mainMenuHooksMutex());
    return mainMenuHooksSlot();
}

int scaleCoord(float value, float scale) {
    return std::max(6, static_cast<int>(std::ceil(value * scale)));
}

void removeChildAt(gdx::Group& group, std::size_t index) {
    const auto& children = group.getChildren();
    if (index < children.size() && children[index]) {
        group.removeActor(children[index].get());
    }
}

} // namespace

// ============================================================================
// MainMenuScreen
// ============================================================================

MainMenuScreen::MainMenuScreen()
    : basescreen::BaseScreen(),
      backgroundStack_(std::make_shared<gdx::Stack>()),
      singleColumn_(isCrampedPortrait()),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    audio::SoundPlayer::initializeForMainMenu();

    auto background = skinStrings.getUiBackground(
        "MainMenuScreen/Background", std::nullopt, clearColor);
    const RuntimeHooks hooks = currentMainMenuHooks();
    if (hooks.createBackgroundActor) {
        backgroundStack_->addActor(hooks.createBackgroundActor(background, gdx::Align::center));
    } else {
        auto fallbackBg = std::make_shared<gdx::Image>(background);
        fallbackBg->setScaling(gdx::Scaling::fill);
        fallbackBg->setFillParent(true);
        backgroundStack_->addActor(std::move(fallbackBg));
    }
    stage->addActor(backgroundStack_);
    backgroundStack_->setFillParent(true);

    // If we were in a mod, some of the resource images for the background map we're creating
    // will not exist unless we reset the ruleset and images.
    const models::ruleset::Ruleset baseRuleset =
        models::ruleset::RulesetCache::instance().getVanillaRuleset();
    images::ImageGetter::setNewRuleset(baseRuleset);

    UncivGame* activeGame = resolveGame();
    const bool enableEasterEggs =
        (activeGame != nullptr) ? activeGame->settings.enableEasterEggs : true;
    if (enableEasterEggs) {
        if (const auto holiday = logic::HolidayDates::getHolidayByDate(); holiday.has_value()) {
            EasterEggFloatingArt::create(*stage, logic::HolidayDates::holidayName(*holiday));
        }
        if (const auto easterEggMod = EasterEggRulesets::getTodayEasterEggRuleset();
            easterEggMod.has_value()) {
            easterEggRuleset_ = models::ruleset::RulesetCache::instance().getComplexRuleset(
                baseRuleset, std::vector<models::ruleset::Ruleset>{*easterEggMod});
        }
    }
    backgroundMapRuleset_ = easterEggRuleset_.has_value() ? *easterEggRuleset_ : baseRuleset;

    // Extreme safeguard: should an invalid settings.tileSet ever make it past the guard in
    // UncivGame::create, simply omit the background so the user can still reach Options.
    if (activeGame != nullptr &&
        models::tilesets::TileSetCache::instance().contains(activeGame->settings.tileSet)) {
        startBackgroundMapGeneration();
    }

    auto column1 = std::make_shared<gdx::Table>();
    column1->defaults().pad(10.0f).fillX();
    auto column2 = singleColumn_ ? column1 : std::make_shared<gdx::Table>();
    if (!singleColumn_) {
        column2->defaults().pad(10.0f).fillX();
    }

    if (activeGame != nullptr && activeGame->files &&
        activeGame->files->autosaves.autosaveExists()) {
        auto resumeTable = getMenuButton(
            "Resume", "OtherIcons/Resume", components::input::KeyboardBinding::Resume,
            [this]() { resumeGame(); });
        column1->add(resumeTable).row();
    }

    auto quickstartTable = getMenuButton(
        "Quickstart", "OtherIcons/Quickstart", components::input::KeyboardBinding::Quickstart,
        [this]() { quickstartNewGame(); });
    column1->add(quickstartTable).row();

    auto newGameButton = getMenuButton(
        "Start new game", "OtherIcons/New", components::input::KeyboardBinding::StartNewGame,
        [this]() {
            const RuntimeHooks current = currentMainMenuHooks();
            if (UncivGame* g = resolveGame(); g != nullptr && current.createNewGameScreen) {
                g->pushScreen([factory = current.createNewGameScreen]() { return factory(); });
            }
        });
    column1->add(newGameButton).row();

    auto loadGameTable = getMenuButton(
        "Load game", "OtherIcons/Load", components::input::KeyboardBinding::MainMenuLoad,
        [this]() {
            const RuntimeHooks current = currentMainMenuHooks();
            if (UncivGame* g = resolveGame(); g != nullptr && current.createLoadGameScreen) {
                g->pushScreen([factory = current.createLoadGameScreen]() { return factory(); });
            }
        });
    column1->add(loadGameTable).row();

    auto multiplayerTable = getMenuButton(
        "Multiplayer", "OtherIcons/Multiplayer", components::input::KeyboardBinding::Multiplayer,
        [this]() {
            UncivGame* g = resolveGame();
            if (g != nullptr && g->supportsOnlineMultiplayer()) {
                const RuntimeHooks current = currentMainMenuHooks();
                if (current.createMultiplayerScreen) {
                    g->pushScreen([factory = current.createMultiplayerScreen]() {
                        return factory();
                    });
                }
            } else {
                showToast("Online multiplayer is unavailable in the browser preview.");
            }
        });
    column2->add(multiplayerTable).row();

    auto mapEditorScreenTable = getMenuButton(
        "Map editor", "OtherIcons/MapEditor", components::input::KeyboardBinding::MapEditor,
        [this]() {
            const RuntimeHooks current = currentMainMenuHooks();
            if (UncivGame* g = resolveGame(); g != nullptr && current.createMapEditorScreen) {
                g->pushScreen([factory = current.createMapEditorScreen]() { return factory(); });
            }
        });
    column2->add(mapEditorScreenTable).row();

    auto modsTable = getMenuButton(
        "Mods", "OtherIcons/Mods", components::input::KeyboardBinding::ModManager,
        [this]() {
            const RuntimeHooks current = currentMainMenuHooks();
            if (UncivGame* g = resolveGame(); g != nullptr && current.createModManagementScreen) {
                g->pushScreen([factory = current.createModManagementScreen]() {
                    return factory();
                });
            }
        });
    column2->add(modsTable).row();

    auto optionsTable = getMenuButton(
        "Options", "OtherIcons/Options", components::input::KeyboardBinding::MainMenuOptions,
        [this]() { openOptionsPopup(); });
    components::input::onLongPress(*optionsTable, [this]() {
        openOptionsPopup(std::nullopt, true);
    });
    column2->add(optionsTable).row();

    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(10.0f);
    table->add(column1);
    if (!singleColumn_) {
        table->add(column2);
    }
    table->pack();

    auto scrollPane = std::make_shared<components::widgets::AutoScrollPane>(table);
    scrollPane->setFillParent(true);
    stage->addActor(scrollPane);
    components::extensions::center(*table, *scrollPane);

    globalShortcuts.add(components::input::KeyboardBinding::QuitMainMenu, [this]() {
        if (hasOpenPopups()) {
            closeAllPopups();
            return;
        }
        if (UncivGame* g = resolveGame()) {
            (void)g->popScreen();
        }
    });

    auto questionLabel = components::extensions::toLabel(
        "?", gdx::Color::WHITE, 48, gdx::Align::center);
    questionLabel->setAlignment(gdx::Align::center);
    auto civilopediaInnerCircle = components::extensions::surroundWithCircle(
        questionLabel, buttonsSize, true, skinStrings.skinConfig.baseColor);
    // Compensate font baseline inside the circular button.
    questionLabel->setY(
        questionLabel->getY() - components::fonts::Fonts::getDescenderHeight(48) * 0.5f);
    auto civilopediaButton = components::extensions::surroundWithThinCircle(
        civilopediaInnerCircle, gdx::Color::WHITE);
    civilopediaButton->setTouchable(gdx::Touchable::enabled);
    // Passing the binding directly to onActivation gives a size 26 tooltip; attach size 30 explicitly.
    components::input::onActivation(*civilopediaButton, [this]() { openCivilopedia(); });
    components::input::keyShortcuts(*civilopediaButton)
        .add(components::input::KeyboardBinding::Civilopedia);
    components::addTooltip(
        *civilopediaButton, components::input::KeyboardBinding::Civilopedia, 30.0f);
    civilopediaButton->setPosition(buttonsPosFromEdge, buttonsPosFromEdge);
    stage->addActor(civilopediaButton);

    auto rightSideButtons = std::make_shared<gdx::Table>();
    rightSideButtons->defaults().space(10.0f);

    auto discordButton = components::extensions::surroundWithThinCircle(
        components::extensions::surroundWithCircle(
            images::ImageGetter::getImage("OtherIcons/Discord"),
            buttonsSize,
            true,
            skinStrings.skinConfig.baseColor),
        gdx::Color::WHITE);
    components::input::onActivation(*discordButton, []() {
        if (gdx::Gdx::isInitialized()) {
            gdx::Gdx::net().openURI("https://discord.gg/bjrB4Xw");
        }
    });
    rightSideButtons->add(discordButton);

    auto githubButton = components::extensions::surroundWithThinCircle(
        components::extensions::surroundWithCircle(
            images::ImageGetter::getImage("OtherIcons/Github"),
            buttonsSize,
            true,
            skinStrings.skinConfig.baseColor),
        gdx::Color::WHITE);
    components::input::onActivation(*githubButton, []() {
        if (gdx::Gdx::isInitialized()) {
            gdx::Gdx::net().openURI(Constants::uncivRepoURL);
        }
    });
    rightSideButtons->add(githubButton);

    rightSideButtons->pack();
    rightSideButtons->setPosition(
        stage->getWidth() - buttonsPosFromEdge, buttonsPosFromEdge, gdx::Align::bottomRight);
    stage->addActor(rightSideButtons);

    auto versionLabel = components::extensions::toLabel(
        "{Version} " + UncivGame::version().text);
    versionLabel->setAlignment(gdx::Align::center);
    auto versionTable = std::make_shared<gdx::Table>();
    gdx::Color versionBgColor = gdx::Color::DARK_GRAY.cpy();
    versionBgColor.a = 0.7f;
    versionTable->setBackground(skinStrings.getUiBackground(
        "MainMenuScreen/Version",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        versionBgColor));
    versionTable->add(versionLabel);
    versionTable->pack();
    versionTable->setPosition(stage->getWidth() * 0.5f, 10.0f, gdx::Align::bottom);
    versionTable->setTouchable(gdx::Touchable::enabled);
    components::input::onClick(*versionTable, [this]() { showAboutPopup(); });
    stage->addActor(versionTable);
}

MainMenuScreen::~MainMenuScreen() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
    stopBackgroundMapGeneration();
}

std::shared_ptr<gdx::Table> MainMenuScreen::getMenuButton(
    const std::string& text,
    const std::string& icon,
    components::input::KeyboardBinding binding,
    std::function<void()> function) {
    auto table = std::make_shared<gdx::Table>();
    table->pad(15.0f, 30.0f, 15.0f, 30.0f);
    table->setBackground(skinStrings.getUiBackground(
        "MainMenuScreen/MenuButton",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        skinStrings.skinConfig.baseColor));
    table->add(images::ImageGetter::getImage(icon)).size(50.0f).padRight(20.0f);

    auto label = components::extensions::toLabel(text, gdx::Color::WHITE, 30, gdx::Align::left);
    gdx::Cell& labelCell = table->add(label).expand().left().minWidth(200.0f);
    images::padTopDescent(labelCell, 30.0f / components::fonts::Fonts::ORIGINAL_FONT_SIZE);

    table->setTouchable(gdx::Touchable::enabled);
    components::input::onActivation(*table, binding, [this, fn = std::move(function)]() {
        stopBackgroundMapGeneration();
        if (fn) {
            fn();
        }
    });

    table->pack();
    return table;
}

void MainMenuScreen::startBackgroundMapGeneration() {
    stopBackgroundMapGeneration(); // shouldn't be necessary as resize re-instantiates this class

    const float stageW = stage ? stage->getWidth() : 0.0f;
    const float stageH = stage ? stage->getHeight() : 0.0f;
    const models::ruleset::Ruleset rulesetSnapshot = backgroundMapRuleset_;
    const bool enableEasterEggs =
        (resolveGame() != nullptr) ? resolveGame()->settings.enableEasterEggs : true;
    auto alive = aliveToken_;

    utils::Job job = utils::Concurrency::run(
        std::string_view("ShowMapBackground"),
        [this, alive, stageW, stageH, rulesetSnapshot, enableEasterEggs](
            utils::CoroutineScope& scope) {
            // MapSize::Small has enough tiles for standard aspect ratios; scale for extreme ones.
            const float mapWidth =
                stageW / components::tilegroups::TileGroupMap<>::groupHorizontalAdvance;
            const float mapHeight =
                stageH / components::tilegroups::TileGroupMap<>::groupSize;
            // Scale values chosen so a common 4:3 screen minus taskbar matches MapSize::Small.
            const logic::map::MapSize backgroundMapSize(
                scaleCoord(mapWidth, 0.77f), scaleCoord(mapHeight, 1.0f));

            logic::map::MapParameters mapParams;
            mapParams.shape = logic::map::MapShape::rectangular;
            mapParams.mapSize = backgroundMapSize;
            mapParams.type = logic::map::MapType::pangaea;
            mapParams.temperatureintensity = 0.7f;
            mapParams.waterThreshold = -0.1f; // mainly land, gets about 30% water
            if (enableEasterEggs) {
                EasterEggRulesets::modifyForEasterEgg(mapParams);
            }

            logic::map::mapgenerator::MapGenerator generator(rulesetSnapshot, scope);
            auto newMap = std::make_shared<logic::map::TileMap>(generator.generateMap(mapParams));

            utils::launchOnGLThread(scope, [this, alive, rulesetSnapshot, newMap]() {
                if (!alive->load()) {
                    return;
                }
                images::ImageGetter::setNewRuleset(rulesetSnapshot, true);

                const RuntimeHooks hooks = currentMainMenuHooks();
                std::shared_ptr<gdx::Actor> mapHolder;
                if (hooks.createEditorMapHolder) {
                    mapHolder = hooks.createEditorMapHolder(*this, newMap);
                }
                if (!mapHolder) {
                    auto fallbackHolder = std::make_shared<gdx::Group>();
                    fallbackHolder->setName("EditorMapHolder");
                    mapHolder = std::move(fallbackHolder);
                }

                gdx::Color holderColor = mapHolder->getColor().cpy();
                holderColor.a = 0.0f;
                mapHolder->setColor(holderColor);
                backgroundStack_->addActor(mapHolder);

                if (backgroundMapExists_) {
                    mapHolder->addAction(gdx::Actions::sequence({
                        gdx::Actions::fadeIn(mapFadeTime),
                        gdx::Actions::run([this, alive]() {
                            if (!alive->load() || !backgroundStack_) {
                                return;
                            }
                            removeChildAt(*backgroundStack_, 1U);
                        })
                    }));
                } else {
                    backgroundMapExists_ = true;
                    mapHolder->addAction(gdx::Actions::fadeIn(mapFirstFadeTime));
                }
            });
        });

    {
        std::lock_guard<std::mutex> lock(jobMutex_);
        backgroundMapGenerationJob_ = job;
    }

    job.invokeOnCompletion([this, alive, job](std::optional<utils::CancellationException> cause) {
        if (!alive->load()) {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(jobMutex_);
            if (backgroundMapGenerationJob_.has_value() && *backgroundMapGenerationJob_ == job) {
                backgroundMapGenerationJob_.reset();
            }
        }
        if (cause.has_value()) {
            return;
        }
        utils::Concurrency::runOnGLThread([this, alive]() {
            if (!alive->load() || !backgroundStack_) {
                return;
            }
            backgroundStack_->addAction(gdx::Actions::sequence({
                gdx::Actions::delay(mapReplaceDelay),
                gdx::Actions::run([this, alive]() {
                    if (alive->load()) {
                        startBackgroundMapGeneration();
                    }
                })
            }));
        });
    });
}

void MainMenuScreen::stopBackgroundMapGeneration() {
    if (backgroundStack_) {
        backgroundStack_->clearActions();
    }
    std::optional<utils::Job> currentJob;
    {
        std::lock_guard<std::mutex> lock(jobMutex_);
        currentJob = backgroundMapGenerationJob_;
        backgroundMapGenerationJob_.reset();
    }
    if (!currentJob.has_value() || !currentJob->isValid()) {
        return;
    }
    if (currentJob->isCancelled()) {
        return;
    }
    currentJob->cancel();
}

void MainMenuScreen::resumeGame() {
    if (GUI::isWorldLoaded()) {
        const RuntimeHooks hooks = currentMainMenuHooks();
        const auto currentTileSet = hooks.getWorldMapTileSetStrings
            ? hooks.getWorldMapTileSetStrings()
            : std::nullopt;
        const auto& currentGameSetting = GUI::getSettings();

        const bool tilesetChanged = currentTileSet.has_value() &&
            (currentTileSet->tileSetName != currentGameSetting.tileSet ||
             currentTileSet->unitSetName != currentGameSetting.unitSet);

        if (tilesetChanged) {
            if (UncivGame* g = resolveGame()) {
                if (hooks.removeWorldScreens) {
                    hooks.removeWorldScreens(*g);
                } else {
                    const auto gameHooks = UncivGame::getRuntimeHooks();
                    if (auto ws = g->worldScreen();
                        ws && gameHooks.worldScreenToBaseScreen && gameHooks.getScreenTypeIndex) {
                        if (auto wsBase = gameHooks.worldScreenToBaseScreen(ws)) {
                            g->removeScreensOfType(gameHooks.getScreenTypeIndex(*wsBase));
                        }
                    }
                }
            }
            autoLoadGame();
        } else {
            GUI::resetToWorldScreen();
            if (hooks.closeWorldScreenMenuPopups) {
                hooks.closeWorldScreenMenuPopups(GUI::getWorldScreen());
            }
        }
    } else {
        autoLoadGame();
    }
}

void MainMenuScreen::quickstartNewGame() {
    showToast(Constants::working);
    const std::string errorText = "Cannot start game with the default new game parameters!";
    auto alive = aliveToken_;

    utils::Concurrency::run(
        std::string_view("QuickStart"),
        [this, alive, errorText](utils::CoroutineScope& scope) {
            std::shared_ptr<logic::GameInfo> newGame;
            // Can fail when starting the game...
            try {
                models::metadata::GameSetupInfo setupInfo =
                    models::metadata::GameSetupInfo::fromSettings(std::string("Chieftain"));
                if (setupInfo.gameParameters.victoryTypes.empty()) {
                    const models::ruleset::Ruleset ruleSet =
                        models::ruleset::RulesetCache::instance().getComplexRuleset(
                            setupInfo.gameParameters);
                    for (const auto* victory : ruleSet.selectableVictories()) {
                        if (victory != nullptr) {
                            setupInfo.gameParameters.victoryTypes.push_back(victory->name);
                        }
                    }
                }
                newGame = logic::GameStarter::startNewGameShared(std::move(setupInfo));
            } catch (const logic::UncivShowableException&) {
                const auto [message, ignored] = resolveLoadExceptionMessage(std::current_exception());
                (void)ignored;
                utils::launchOnGLThread(scope, [this, alive, message]() {
                    if (alive->load()) {
                        showToast(message);
                    }
                });
                return;
            } catch (const std::exception&) {
                utils::launchOnGLThread(scope, [this, alive, errorText]() {
                    if (alive->load()) {
                        showToast(errorText);
                    }
                });
                return;
            }

            // ...or when loading the game
            try {
                if (UncivGame* g = resolveGame()) {
                    (void)g->loadGame(newGame);
                }
            } catch (const std::bad_alloc&) {
                utils::launchOnGLThread(scope, [this, alive]() {
                    if (alive->load()) {
                        showToast("Not enough memory on phone to load game!");
                    }
                });
            } catch (const logic::UncivShowableException&) {
                const auto [message, ignored] = resolveLoadExceptionMessage(std::current_exception());
                (void)ignored;
                utils::launchOnGLThread(scope, [this, alive, message]() {
                    if (alive->load()) {
                        showToast(message);
                    }
                });
            } catch (const std::exception&) {
                utils::launchOnGLThread(scope, [this, alive, errorText]() {
                    if (alive->load()) {
                        showToast(errorText);
                    }
                });
            }
        });
}

models::ruleset::Ruleset MainMenuScreen::getCivilopediaRuleset() {
    if (easterEggRuleset_.has_value()) {
        return *easterEggRuleset_;
    }
    if (const UncivGame* g = resolveGame()) {
        if (g->settings.lastGameSetup) {
            return models::ruleset::RulesetCache::instance().getComplexRuleset(
                g->settings.lastGameSetup->gameParameters);
        }
    }
    const std::string& gnkName =
        models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK);
    if (const auto* rs = models::ruleset::RulesetCache::instance().get(gnkName)) {
        return *rs;
    }
    throw std::logic_error("No ruleset found");
}

void MainMenuScreen::openCivilopedia(const std::string& link) {
    stopBackgroundMapGeneration();
    const models::ruleset::Ruleset ruleset = getCivilopediaRuleset();
    if (UncivGame::isCurrentInitialized()) {
        UncivGame::current().translations.translationActiveMods = ruleset.mods;
    }
    images::ImageGetter::setNewRuleset(ruleset);
    setSkin();
    BaseScreen::openCivilopedia(ruleset, link);
}

std::shared_ptr<basescreen::BaseScreen> MainMenuScreen::recreate() {
    stopBackgroundMapGeneration();
    return std::make_shared<MainMenuScreen>();
}

void MainMenuScreen::resume() {
    startBackgroundMapGeneration();
}

components::input::DispatcherVetoer MainMenuScreen::getShortcutDispatcherVetoer() {
    // We contain a map...
    return components::input::KeyShortcutDispatcherVeto::createTileGroupMapDispatcherVetoer();
}

// ============================================================================
// Hook helpers and standalone fallbacks
// ============================================================================

void MainMenuScreen::showToast(const std::string& message) {
    const RuntimeHooks hooks = currentMainMenuHooks();
    if (hooks.showToast) {
        hooks.showToast(message, *this);
        return;
    }
    if (!stage) {
        return;
    }
    auto toastTable = std::make_shared<gdx::Table>();
    toastTable->setName("ToastPopup");
    toastTable->pad(12.0f, 20.0f, 12.0f, 20.0f);
    toastTable->setBackground(skinStrings.getUiBackground(
        "General/Popup",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        skinStrings.skinConfig.baseColor));
    auto label = components::extensions::toLabel(message);
    label->setAlignment(gdx::Align::center);
    toastTable->add(label);
    toastTable->pack();
    toastTable->setPosition(
        stage->getWidth() * 0.5f, stage->getHeight() - 20.0f, gdx::Align::top);
    toastTable->addAction(gdx::Actions::sequence({
        gdx::Actions::delay(2.0f),
        gdx::Actions::fadeOut(0.4f),
        gdx::Actions::removeActor()
    }));
    stage->addActor(toastTable);
}

void MainMenuScreen::showAboutPopup() {
    const RuntimeHooks hooks = currentMainMenuHooks();
    if (hooks.showAboutPopup) {
        hooks.showAboutPopup(*this);
        return;
    }
    if (!stage) {
        return;
    }
    auto popup = std::make_shared<gdx::Table>();
    popup->setName("AboutPopup");
    popup->pad(20.0f);
    popup->setBackground(skinStrings.getUiBackground(
        "General/Popup",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        skinStrings.skinConfig.baseColor));
    popup->add(components::extensions::toLabel("{Version} " + UncivGame::version().text))
        .padBottom(15.0f)
        .row();
    auto closeBtn = components::extensions::toTextButton(Constants::close);
    std::weak_ptr<gdx::Table> weakPopup = popup;
    components::input::onActivation(*closeBtn, [weakPopup]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
    });
    popup->add(closeBtn).row();
    popup->pack();
    components::extensions::center(*popup, *stage);
    stage->addActor(popup);
}

bool MainMenuScreen::hasOpenPopups() const {
    const RuntimeHooks hooks = currentMainMenuHooks();
    if (hooks.hasOpenPopups) {
        return hooks.hasOpenPopups(*this);
    }
    const auto baseHooks = BaseScreen::getRuntimeHooks();
    if (baseHooks.getActivePopup) {
        return baseHooks.getActivePopup(*this) != nullptr;
    }
    return false;
}

void MainMenuScreen::closeAllPopups() {
    const RuntimeHooks hooks = currentMainMenuHooks();
    if (hooks.closeAllPopups) {
        hooks.closeAllPopups(*this);
    }
}

void MainMenuScreen::autoLoadGame() {
    const RuntimeHooks hooks = currentMainMenuHooks();
    if (hooks.quickSaveAutoLoadGame) {
        hooks.quickSaveAutoLoadGame(*this);
        return;
    }
    UncivGame* g = resolveGame();
    if (g == nullptr || !g->files) {
        return;
    }
    auto alive = aliveToken_;
    utils::Concurrency::run(
        std::string_view("QuickLoad"),
        [this, alive, g](utils::CoroutineScope& scope) {
            try {
                auto loaded = std::make_shared<logic::GameInfo>(
                    g->files->autosaves.loadLatestAutosave());
                (void)g->loadGame(loaded);
            } catch (const std::exception&) {
                const auto [message, ignored] = resolveLoadExceptionMessage(std::current_exception());
                (void)ignored;
                utils::launchOnGLThread(scope, [this, alive, message]() {
                    if (alive->load()) {
                        showToast(message);
                    }
                });
            }
        });
}

std::pair<std::string, bool> MainMenuScreen::resolveLoadExceptionMessage(
    std::exception_ptr ex) const {
    const RuntimeHooks hooks = currentMainMenuHooks();
    if (hooks.getLoadExceptionMessage) {
        return hooks.getLoadExceptionMessage(ex);
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getLoadExceptionMessage) {
        return {gameHooks.getLoadExceptionMessage(ex), true};
    }
    if (ex) {
        try {
            std::rethrow_exception(ex);
        } catch (const logic::UncivShowableException& showable) {
            return {showable.message(), true};
        } catch (const std::exception& stdEx) {
            return {stdEx.what() ? std::string(stdEx.what()) : std::string("Error loading game"), false};
        } catch (...) {
            return {"Error loading game", false};
        }
    }
    return {"Error loading game", false};
}

void MainMenuScreen::registerRuntimeHooks() {
    BaseScreen::registerRuntimeHooks();

    auto hooks = UncivGame::getRuntimeHooks();
    if (!hooks.createMainMenuScreen) {
        hooks.createMainMenuScreen = []() -> std::shared_ptr<basescreen::BaseScreen> {
            return std::make_shared<MainMenuScreen>();
        };
    }
    if (!hooks.createMainMenuScreenTyped) {
        hooks.createMainMenuScreenTyped = []() -> std::shared_ptr<MainMenuScreen> {
            return std::make_shared<MainMenuScreen>();
        };
    }
    if (!hooks.mainMenuScreenToBaseScreen) {
        hooks.mainMenuScreenToBaseScreen =
            [](const std::shared_ptr<MainMenuScreen>& screen)
                -> std::shared_ptr<basescreen::BaseScreen> {
            return std::static_pointer_cast<basescreen::BaseScreen>(screen);
        };
    }
    if (!hooks.asMainMenuScreen) {
        hooks.asMainMenuScreen =
            [](const std::shared_ptr<basescreen::BaseScreen>& screen)
                -> std::shared_ptr<MainMenuScreen> {
            return std::dynamic_pointer_cast<MainMenuScreen>(screen);
        };
    }
    UncivGame::setRuntimeHooks(std::move(hooks));
}

void MainMenuScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mainMenuHooksMutex());
    mainMenuHooksSlot() = std::move(hooks);
}

MainMenuScreen::RuntimeHooks MainMenuScreen::getRuntimeHooks() {
    return currentMainMenuHooks();
}

void MainMenuScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mainMenuHooksMutex());
    mainMenuHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::mainmenuscreen
