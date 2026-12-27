#include "desktop/CreateGameFromSettings.hpp"

#include "gdx/FilesAndNet.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/GameStarter.hpp"
#include "unciv/logic/multiplayer/storage/FileStorage.hpp"
#include "unciv/logic/multiplayer/storage/MultiplayerServer.hpp"
#include "unciv/logic/multiplayer/storage/UncivServerFileStorage.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"

#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>

namespace unciv::app::desktop {

// ============================================================================
// GameConfig
// ============================================================================

nlohmann::json GameConfig::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["gameParameters"] = gameParameters.toJson();
    j["mapParameters"] = mapParameters.toJson();
    if (!serverPassword.empty()) {
        j["serverPassword"] = serverPassword;
    }
    return j;
}

GameConfig GameConfig::fromJson(const nlohmann::json& j) {
    GameConfig config;
    if (!j.is_object()) {
        return config;
    }
    if (j.contains("gameParameters") && !j.at("gameParameters").is_null()) {
        config.gameParameters =
            models::metadata::GameParameters::fromJson(j.at("gameParameters"));
    }
    if (j.contains("mapParameters") && !j.at("mapParameters").is_null()) {
        config.mapParameters =
            logic::map::MapParameters::fromJson(j.at("mapParameters"));
    }
    if (j.contains("serverPassword") && j.at("serverPassword").is_string()) {
        config.serverPassword = j.at("serverPassword").get<std::string>();
    }
    return config;
}

void to_json(nlohmann::json& j, const GameConfig& config) {
    j = config.toJson();
}

void from_json(const nlohmann::json& j, GameConfig& config) {
    config = GameConfig::fromJson(j);
}

// ============================================================================
// CreateGameFromSettings
// ============================================================================

std::string CreateGameFromSettings::startGame(const std::string& settingPath) {
    return startGame(std::vector<std::string>{settingPath});
}

std::string CreateGameFromSettings::startGame(const std::vector<std::string>& settingPaths) {
    if (settingPaths.empty()) {
        throw std::invalid_argument("No settings file path provided");
    }

    const gdx::FileHandle configFile(settingPaths[0]);
    const GameConfig config = unciv::json::json().fromJsonFile<GameConfig>(configFile);

    if (config.gameParameters.isOnlineMultiplayer) {
        setupMultiplayer(config.gameParameters, config.serverPassword);
    }

    auto mapParamsPtr = std::make_shared<logic::map::MapParameters>(config.mapParameters);
    models::metadata::GameSetupInfo gameSetupInfo(
        config.gameParameters, std::move(mapParamsPtr), config.mapParameters.toJson());

    std::shared_ptr<logic::GameInfo> newGame =
        logic::GameStarter::startNewGameShared(std::move(gameSetupInfo));
    newGame->gameParameters.victoryTypes = newGame->ruleset.victories.keys();
    UncivGame::current().gameInfo = newGame;

    if (config.gameParameters.isOnlineMultiplayer) {
        logic::multiplayer::storage::MultiplayerServer multiplayerServer;
        multiplayerServer.uploadGame(*newGame, true);
    }

    const std::string gameId = newGame->gameId;
    std::cout << "Game started successfully with game id: " << gameId << "\n";
    return gameId;
}

void CreateGameFromSettings::setupMultiplayer(
    const models::metadata::GameParameters& gameParameters,
    const std::string& serverPassword) {
    models::metadata::GameSettings& gameSettings = UncivGame::current().settings;
    const std::string multiplayerServerUrl =
        gameParameters.multiplayerServerUrl.value_or("null");
    if (gameParameters.players.empty()) {
        throw std::out_of_range("Multiplayer GameParameters must contain at least one player");
    }
    const std::string userId = gameParameters.players[0].playerId;

    gameSettings.multiplayer.setServer(multiplayerServerUrl);
    gameSettings.multiplayer.setUserId(userId);
    gameSettings.multiplayer.setCurrentServerPassword(serverPassword);

    std::cout << "Multiplayer setup: server=" << multiplayerServerUrl
              << ", userId=" << userId << "\n";

    auto& storage = logic::multiplayer::storage::UncivServerFileStorage::instance();
    storage.serverUrl = multiplayerServerUrl;
    storage.timeout = 30000;

    const logic::multiplayer::storage::AuthStatus authStatus =
        storage.checkAuthStatus(userId, serverPassword);
    switch (authStatus) {
        case logic::multiplayer::storage::AuthStatus::UNREGISTERED:
            std::cout << "User not registered, authenticating...\n";
            storage.authenticate(userId, serverPassword);
            std::cout << "Authentication successful\n";
            break;
        case logic::multiplayer::storage::AuthStatus::VERIFIED:
            std::cout << "User already verified\n";
            break;
        case logic::multiplayer::storage::AuthStatus::UNAUTHORIZED:
            throw std::runtime_error("Authentication failed: Invalid credentials");
        case logic::multiplayer::storage::AuthStatus::UNKNOWN:
            std::cout << "Warning: Could not verify auth status, proceeding anyway\n";
            break;
    }
}

} // namespace unciv::app::desktop
