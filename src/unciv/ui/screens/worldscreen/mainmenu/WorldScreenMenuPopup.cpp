#include "unciv/ui/screens/worldscreen/mainmenu/WorldScreenMenuPopup.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"
#include "unciv/ui/screens/mainmenuscreen/MainMenuScreen.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"
#include "unciv/ui/screens/worldscreen/mainmenu/WorldScreenMusicPopup.hpp"

#include <algorithm>
#include <exception>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen::mainmenu {

namespace {

std::mutex& menuPopupHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

WorldScreenMenuPopup::RuntimeHooks& menuPopupHooksSlot() {
    static WorldScreenMenuPopup::RuntimeHooks hooks;
    return hooks;
}

std::shared_ptr<basescreen::BaseScreen> resolveWorldScreenBase(
    worldscreen::WorldScreen& worldScreenRef) {
    if (!UncivGame::isCurrentInitialized()) {
        return nullptr;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (!gameHooks.worldScreenToBaseScreen) {
        return nullptr;
    }
    if (auto ws = UncivGame::current().worldScreen(); ws && ws.get() == &worldScreenRef) {
        return gameHooks.worldScreenToBaseScreen(ws);
    }
    return nullptr;
}

} // namespace

// ============================================================================
// RuntimeHooks management
// ============================================================================

void WorldScreenMenuPopup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(menuPopupHooksMutex());
    menuPopupHooksSlot() = std::move(hooks);
}

WorldScreenMenuPopup::RuntimeHooks WorldScreenMenuPopup::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(menuPopupHooksMutex());
    return menuPopupHooksSlot();
}

void WorldScreenMenuPopup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(menuPopupHooksMutex());
    menuPopupHooksSlot() = RuntimeHooks{};
}

void WorldScreenMenuPopup::registerRuntimeHooks() {
    auto mainMenuHooks = mainmenuscreen::MainMenuScreen::getRuntimeHooks();
    if (!mainMenuHooks.closeWorldScreenMenuPopups) {
        mainMenuHooks.closeWorldScreenMenuPopups = [](worldscreen::WorldScreen& ws) {
            try {
                gdx::Stage& stage = resolveWorldScreenStage(ws);
                const std::vector<popups::Popup*> openPopups = popups::popups(stage);
                for (popups::Popup* popup : openPopups) {
                    if (auto* menuPopup = dynamic_cast<WorldScreenMenuPopup*>(popup)) {
                        menuPopup->close();
                    }
                }
            } catch (const std::exception&) {
                // Stage hook not registered yet.
            }
        };
        mainmenuscreen::MainMenuScreen::setRuntimeHooks(std::move(mainMenuHooks));
    }
}

// ============================================================================
// Static WorldScreen resolution & table layout helpers
// ============================================================================

gdx::Stage& WorldScreenMenuPopup::resolveWorldScreenStage(
    worldscreen::WorldScreen& worldScreenRef) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getStage) {
        if (gdx::Stage* st = hooks.getStage(worldScreenRef)) {
            return *st;
        }
    }

    const auto musicHooks = WorldScreenMusicPopup::getRuntimeHooks();
    if (musicHooks.getStage) {
        if (gdx::Stage* st = musicHooks.getStage(worldScreenRef)) {
            return *st;
        }
    }

    const auto consoleHooks = devconsole::DevConsolePopup::getRuntimeHooks();
    if (consoleHooks.getStage) {
        if (gdx::Stage* st = consoleHooks.getStage(worldScreenRef)) {
            return *st;
        }
    }

    const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (auto base = resolveWorldScreenBase(worldScreenRef)) {
        if (gameHooks.getScreenStage) {
            if (gdx::Stage* st = gameHooks.getScreenStage(*base)) {
                return *st;
            }
        }
        if (base->getStagePtr()) {
            return base->getStage();
        }
    }

    if (UncivGame::isCurrentInitialized()) {
        if (auto currentScreen = UncivGame::current().getScreen()) {
            if (gameHooks.getScreenStage) {
                if (gdx::Stage* st = gameHooks.getScreenStage(*currentScreen)) {
                    return *st;
                }
            }
            if (currentScreen->getStagePtr()) {
                return currentScreen->getStage();
            }
        }
    }

    throw std::logic_error(
        "WorldScreenMenuPopup::resolveWorldScreenStage: no stage hook registered for WorldScreen");
}

logic::GameInfo* WorldScreenMenuPopup::resolveWorldScreenGameInfo(
    worldscreen::WorldScreen& worldScreenRef) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getGameInfo) {
        if (logic::GameInfo* gi = hooks.getGameInfo(worldScreenRef)) {
            return gi;
        }
    }

    const auto musicHooks = WorldScreenMusicPopup::getRuntimeHooks();
    if (musicHooks.getGameInfo) {
        if (logic::GameInfo* gi = musicHooks.getGameInfo(worldScreenRef)) {
            return gi;
        }
    }

    const auto consoleHooks = devconsole::DevConsolePopup::getRuntimeHooks();
    if (consoleHooks.getGameInfo) {
        if (logic::GameInfo* gi = consoleHooks.getGameInfo(worldScreenRef)) {
            return gi;
        }
    }

    const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto gi = gameHooks.getWorldScreenGameInfo(worldScreenRef)) {
            return gi.get();
        }
    }

    if (UncivGame::isCurrentInitialized() && UncivGame::current().gameInfo) {
        return UncivGame::current().gameInfo.get();
    }

    return nullptr;
}

UncivGame* WorldScreenMenuPopup::resolveWorldScreenGame(
    worldscreen::WorldScreen& worldScreenRef) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getGame) {
        if (UncivGame* g = hooks.getGame(worldScreenRef)) {
            return g;
        }
    }
    return UncivGame::currentOrNull();
}

int WorldScreenMenuPopup::cellColumn(const gdx::Table& table, const gdx::Cell& targetCell) {
    int col = 0;
    for (const auto& cellPtr : table.getCells()) {
        if (!cellPtr) {
            continue;
        }
        if (cellPtr.get() == &targetCell) {
            return col;
        }
        if (cellPtr->endRow_) {
            col = 0;
        } else {
            col += cellPtr->colspan_;
        }
    }
    return 0;
}

// ============================================================================
// Factory & Constructor
// ============================================================================

std::shared_ptr<WorldScreenMenuPopup> WorldScreenMenuPopup::create(
    worldscreen::WorldScreen& worldScreenRef, bool expertMode) {
    auto popup = std::make_shared<WorldScreenMenuPopup>(worldScreenRef, expertMode);
    if (auto root = popup->stageToShowOn.getRoot()) {
        // Replace the non-owning aliasing handle inserted during constructor open() with
        // an owning shared_ptr so the stage retains the popup until close().
        root->removeActor(popup.get());
        popup->stageToShowOn.addActor(popup);
    }
    return popup;
}

WorldScreenMenuPopup::WorldScreenMenuPopup(worldscreen::WorldScreen& worldScreenRef,
                                           bool expertMode)
    : popups::Popup(resolveWorldScreenStage(worldScreenRef), popups::Popup::Scrollability::All),
      worldScreen(worldScreenRef) {
    stopWorldScreenAutoPlay();
    defaults().fillX();

    logic::GameInfo* gameInfo = resolveWorldScreenGameInfo(worldScreen);
    UncivGame* game = resolveWorldScreenGame(worldScreen);

    const bool showSave =
        (gameInfo != nullptr) ? !gameInfo->gameParameters.isOnlineMultiplayer : true;
    const bool showMusic =
        (game != nullptr && game->musicController != nullptr)
            ? game->musicController->isMusicAvailable()
            : false;
    const bool showConsole = showSave && expertMode;
    const int buttonCount =
        8 + (showSave ? 1 : 0) + (showMusic ? 1 : 0) + (showConsole ? 1 : 0);

    const auto measurePrefHeight = [this]() {
        const float ownH = getPrefHeight();
        const float innerH = innerTable ? innerTable->getPrefHeight() : 0.0f;
        return (std::max)(ownH, innerH);
    };
    const auto measurePrefWidth = [this]() {
        const float ownW = getPrefWidth();
        const float innerW = innerTable ? innerTable->getPrefWidth() : 0.0f;
        return (std::max)(ownW, innerW);
    };

    const float emptyPrefHeight = measurePrefHeight();
    gdx::Cell& firstCell = addButton("Main menu", [this]() {
        if (UncivGame* g = resolveWorldScreenGame(worldScreen)) {
            g->goToMainMenu();
        }
    });

    const float currentPrefWidth = measurePrefWidth();
    const float currentPrefHeight = measurePrefHeight();
    singleColumn_ =
        isWorldScreenCrampedPortrait() ||
        2.0f * currentPrefWidth > maxPopupWidth || // Very coarse: Assume width of translated "Main menu" is representative
        static_cast<float>(buttonCount) * (currentPrefHeight - emptyPrefHeight) + emptyPrefHeight <
            maxPopupHeight;
    nextColumn(firstCell);

    nextColumn(addButton("Civilopedia", components::input::KeyboardBinding::Civilopedia, [this]() {
        auto selfGuard = weak_from_this().lock();
        close();
        openWorldScreenCivilopedia();
    }));

    if (showSave) {
        nextColumn(addButton("Save game", components::input::KeyboardBinding::SaveGame, [this]() {
            auto selfGuard = weak_from_this().lock();
            close();
            openWorldScreenSaveGameScreen();
        }));
    }

    nextColumn(addButton("Load game", components::input::KeyboardBinding::LoadGame, [this]() {
        auto selfGuard = weak_from_this().lock();
        close();
        openWorldScreenLoadGameScreen();
    }));

    nextColumn(addButton("Start new game", components::input::KeyboardBinding::NewGame, [this]() {
        auto selfGuard = weak_from_this().lock();
        close();
        openWorldScreenNewGameScreen();
    }));

    nextColumn(
        addButton("Victory status", components::input::KeyboardBinding::VictoryScreen, [this]() {
            auto selfGuard = weak_from_this().lock();
            close();
            openWorldScreenVictoryScreen();
        }));

    gdx::Cell& optionsCell =
        addButton("Options", components::input::KeyboardBinding::Options, [this]() {
            auto selfGuard = weak_from_this().lock();
            close();
            openWorldScreenOptionsPopup(false);
        });
    if (optionsCell.actor) {
        components::input::onLongPress(*optionsCell.actor, [this]() {
            auto selfGuard = weak_from_this().lock();
            close();
            openWorldScreenOptionsPopup(true);
        });
    }
    nextColumn(optionsCell);

    if (showMusic) {
        nextColumn(addButton("Music", components::input::KeyboardBinding::MusicPlayer, [this]() {
            auto selfGuard = weak_from_this().lock();
            worldscreen::WorldScreen& ws = worldScreen;
            close();
            auto musicPopup = std::make_shared<WorldScreenMusicPopup>(ws);
            musicPopup->open(true);
        }));
    }

    if (showConsole) {
        nextColumn(addButton(
            "Developer Console",
            components::input::KeyboardBinding::DeveloperConsole,
            [this]() {
                auto selfGuard = weak_from_this().lock();
                close();
                openWorldScreenDeveloperConsole();
            }));
    }

    nextColumn(addButton(
        "Exit",
        std::nullopt,
        popups::Popup::getNamedTextButtonStyle("negative"),
        [this]() {
            auto selfGuard = weak_from_this().lock();
            close();
            gdx::Gdx::app().exit();
        }));

    gdx::Cell& closeCell = addCloseButton();
    const int closeCol = bottomTable ? cellColumn(*bottomTable, closeCell) : 0;
    closeCell.colspan((singleColumn_ || closeCol == 1) ? 1 : 2);
    pack();

    open(true);
}

// ============================================================================
// Private helpers
// ============================================================================

void WorldScreenMenuPopup::nextColumn(gdx::Cell& cell) {
    const int col = bottomTable ? cellColumn(*bottomTable, cell) : 0;
    if (!singleColumn_ && col == 0) {
        return;
    }
    row();
}

bool WorldScreenMenuPopup::isWorldScreenCrampedPortrait() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.isCrampedPortrait) {
        return hooks.isCrampedPortrait(worldScreen);
    }
    if (auto base = resolveWorldScreenBase(worldScreen)) {
        return base->isCrampedPortrait();
    }
    const bool isPortrait = stageToShowOn.getHeight() > stageToShowOn.getWidth();
    if (!isPortrait) {
        return false;
    }
    const UncivGame* game = resolveWorldScreenGame(worldScreen);
    const float virtualHeight =
        game != nullptr
            ? models::metadata::GameSettings::screenSizeGetHeight(game->settings.screenSize)
            : 600.0f;
    return virtualHeight <= 700.0f;
}

void WorldScreenMenuPopup::stopWorldScreenAutoPlay() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.stopAutoPlay) {
        hooks.stopAutoPlay(worldScreen);
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.stopWorldScreenAutoPlay) {
        gameHooks.stopWorldScreenAutoPlay(worldScreen);
        return;
    }
    const auto gameInfoHooks = logic::GameInfo::getRuntimeHooks();
    if (gameInfoHooks.stopAutoPlay) {
        gameInfoHooks.stopAutoPlay();
    }
}

void WorldScreenMenuPopup::openWorldScreenCivilopedia() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openCivilopedia) {
        hooks.openCivilopedia(worldScreen);
        return;
    }
    if (auto base = resolveWorldScreenBase(worldScreen)) {
        base->openCivilopedia();
        return;
    }
    GUI::openCivilopedia();
}

void WorldScreenMenuPopup::openWorldScreenSaveGameScreen() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openSaveGameScreen) {
        hooks.openSaveGameScreen(worldScreen);
    }
}

void WorldScreenMenuPopup::openWorldScreenLoadGameScreen() {
    UncivGame* game = resolveWorldScreenGame(worldScreen);
    if (game == nullptr) {
        return;
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.createLoadGameScreen) {
        game->pushScreen([factory = hooks.createLoadGameScreen]() { return factory(); });
        return;
    }

    const auto mainMenuHooks = mainmenuscreen::MainMenuScreen::getRuntimeHooks();
    if (mainMenuHooks.createLoadGameScreen) {
        game->pushScreen([factory = mainMenuHooks.createLoadGameScreen]() { return factory(); });
    }
}

void WorldScreenMenuPopup::openWorldScreenNewGameScreen() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openNewGameScreen) {
        hooks.openNewGameScreen(worldScreen);
        return;
    }

    UncivGame* game = resolveWorldScreenGame(worldScreen);
    logic::GameInfo* gameInfo = resolveWorldScreenGameInfo(worldScreen);
    const auto victoryHooks = victoryscreen::VictoryScreen::getRuntimeHooks();
    if (game != nullptr && gameInfo != nullptr && victoryHooks.createNewGameScreen) {
        models::metadata::GameSetupInfo newGameSetupInfo =
            models::metadata::GameSetupInfo::fromGameInfo(*gameInfo);
        newGameSetupInfo.reseedMapParameters();
        game->pushScreen([factory = victoryHooks.createNewGameScreen,
                          setup = std::move(newGameSetupInfo)]() { return factory(setup); });
    }
}

void WorldScreenMenuPopup::openWorldScreenVictoryScreen() {
    UncivGame* game = resolveWorldScreenGame(worldScreen);
    if (game == nullptr) {
        return;
    }
    worldscreen::WorldScreen* wsPtr = &worldScreen;
    game->pushScreen([wsPtr]() { return std::make_shared<victoryscreen::VictoryScreen>(*wsPtr); });
}

void WorldScreenMenuPopup::openWorldScreenOptionsPopup(bool withDebug) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openOptionsPopup) {
        hooks.openOptionsPopup(worldScreen, withDebug);
        return;
    }
    if (auto base = resolveWorldScreenBase(worldScreen)) {
        base->openOptionsPopup(std::nullopt, withDebug);
        return;
    }
    const auto baseHooks = basescreen::BaseScreen::getRuntimeHooks();
    if (baseHooks.openOptionsPopup && UncivGame::isCurrentInitialized()) {
        if (auto currentScreen = UncivGame::current().getScreen()) {
            baseHooks.openOptionsPopup(*currentScreen, std::nullopt, withDebug, {});
        }
    }
}

void WorldScreenMenuPopup::openWorldScreenDeveloperConsole() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openDeveloperConsole) {
        hooks.openDeveloperConsole(worldScreen);
        return;
    }

    logic::GameInfo* gameInfo = resolveWorldScreenGameInfo(worldScreen);
    if (gameInfo != nullptr) {
        // No cheating unless you're by yourself, ignoring a possible spectator.
        int activeHumans = 0;
        for (const auto& civ : gameInfo->civilizations) {
            if (civ && civ->isHuman() && !civ->isSpectator) {
                ++activeHumans;
            }
        }
        if (activeHumans > 1) {
            return;
        }
    }

    auto consolePopup = std::make_shared<devconsole::DevConsolePopup>(worldScreen);
    if (auto root = consolePopup->stageToShowOn.getRoot()) {
        root->removeActor(consolePopup.get());
        consolePopup->stageToShowOn.addActor(consolePopup);
    }
}

} // namespace unciv::ui::screens::worldscreen::mainmenu
