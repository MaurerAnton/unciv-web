#include "unciv/ui/screens/devconsole/ConsoleGameCommands.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/ui/screens/devconsole/CliInput.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleResponse.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::devconsole {

ConsoleGameCommands::ConsoleGameCommands() {
    subcommands.emplace(
        "setdifficulty",
        std::make_shared<ConsoleAction>(
            "game setdifficulty <difficulty>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                const models::ruleset::nation::Difficulty* difficulty =
                    params[0].findOrNull(console.gameInfo->ruleset.difficulties);
                if (difficulty == nullptr) {
                    throw ConsoleErrorException("Unrecognized difficulty");
                }
                console.gameInfo->difficulty = difficulty->name;
                console.gameInfo->setTransients();
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "setturn",
        std::make_shared<ConsoleAction>(
            "game setturn <nonNegativeAmount>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                const int turn = params[0].toInt();
                console.gameInfo->turns = turn;
                console.gameInfo->setTransients();
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "add-spectator",
        std::make_shared<ConsoleAction>(
            "game add-spectator",
            [](DevConsolePopup& console, const std::vector<CliInput>& /*params*/) {
                logic::civilization::Civilization* existingSpectator =
                    getSpectatorOrNull(*console.gameInfo);
                if (existingSpectator != nullptr) {
                    throw ConsoleErrorException("Spectator already exists");
                }
                console.gameInfo->getSpectator("");
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "remove-spectator",
        std::make_shared<ConsoleAction>(
            "game remove-spectator",
            [](DevConsolePopup& console, const std::vector<CliInput>& /*params*/) {
                logic::civilization::Civilization* existingSpectator =
                    getSpectatorOrNull(*console.gameInfo);
                if (existingSpectator == nullptr) {
                    throw ConsoleErrorException("No Spectator in this game");
                }
                logic::GameInfo* gameInfoPtr = console.gameInfo;
                worldscreen::WorldScreen* screenPtr = console.screen;
                auto confirmPopup = std::make_shared<popups::ConfirmPopup>(
                    console.stageToShowOn,
                    "Warning: This needs to save and reload an autosave",
                    "Do it anyway",
                    [gameInfoPtr, screenPtr, existingSpectator]() {
                        doRemoveSpectator(gameInfoPtr, screenPtr, existingSpectator);
                    });
                confirmPopup->open(true);
                return DevConsoleResponse::OK;
            }));
}

logic::civilization::Civilization* ConsoleGameCommands::getSpectatorOrNull(
    logic::GameInfo& gameInfo) {
    for (const auto& civ : gameInfo.civilizations) {
        if (civ && civ->nation().isSpectator()) {
            return civ.get();
        }
    }
    return nullptr;
}

void ConsoleGameCommands::doRemoveSpectator(
    logic::GameInfo* gameInfo,
    worldscreen::WorldScreen* screenPtr,
    logic::civilization::Civilization* existingSpectator) {
    if (gameInfo == nullptr || existingSpectator == nullptr) {
        return;
    }

    // Verify spectator is still present and keep it alive during cleanup
    std::shared_ptr<logic::civilization::Civilization> spectatorGuard;
    for (const auto& civ : gameInfo->civilizations) {
        if (civ.get() == existingSpectator) {
            spectatorGuard = civ;
            break;
        }
    }
    if (!spectatorGuard) {
        return;
    }

    if (gameInfo->currentPlayerCiv == existingSpectator) {
        gameInfo->currentPlayer = "";
    }

    auto& civs = gameInfo->civilizations;
    civs.erase(
        std::remove_if(civs.begin(),
                       civs.end(),
                       [existingSpectator](
                           const std::shared_ptr<logic::civilization::Civilization>& civ) {
                           return civ.get() == existingSpectator;
                       }),
        civs.end());
    gameInfo->updateCivMap();

    // Remove spectator entries from everyone's diplomacy maps
    for (const auto& civ : gameInfo->civilizations) {
        if (civ) {
            civ->diplomacy.erase(std::string(Constants::spectator));
        }
    }

    // Saving and reloading clears up the rest
    UncivGame& currentGame = UncivGame::current();
    if (!currentGame.files) {
        throw std::logic_error("UncivGame::files is not initialized");
    }
    currentGame.files->autosaves.autoSaveForDevConsole(*gameInfo);
    DevConsolePopup::setWorldScreenShouldUpdate(screenPtr, false);

    const DevConsolePopup::RuntimeHooks consoleHooks = DevConsolePopup::getRuntimeHooks();
    if (consoleHooks.removeWorldScreens) {
        consoleHooks.removeWorldScreens(currentGame);
    } else {
        const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
        if (auto ws = currentGame.worldScreen();
            ws && gameHooks.worldScreenToBaseScreen && gameHooks.getScreenTypeIndex) {
            if (auto wsBase = gameHooks.worldScreenToBaseScreen(ws)) {
                currentGame.removeScreensOfType(gameHooks.getScreenTypeIndex(*wsBase));
            }
        }
    }

    auto newGame = std::make_shared<logic::GameInfo>(
        currentGame.files->autosaves.loadLatestAutosave());
    utils::Concurrency::runOnGLThread([newGame = std::move(newGame)]() {
        UncivGame::current().loadGame(newGame, nullptr, true);
    });
}

} // namespace unciv::ui::screens::devconsole
