#pragma once

#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/models/metadata/GameParameters.hpp"

#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::app::desktop {

/**
 * Configuration schema for creating games from JSON files.
 * Represents the complete game setup including map parameters,
 * game parameters, and optional multiplayer server password.
 *
 * Mirrors `com.unciv.app.desktop.GameConfig` 1:1.
 */
struct GameConfig {
    models::metadata::GameParameters gameParameters;
    logic::map::MapParameters mapParameters;
    std::string serverPassword;

    GameConfig() = default;
    GameConfig(models::metadata::GameParameters gameParams,
               logic::map::MapParameters mapParams = {},
               std::string password = "")
        : gameParameters(std::move(gameParams)),
          mapParameters(std::move(mapParams)),
          serverPassword(std::move(password)) {}

    bool operator==(const GameConfig& other) const {
        return gameParameters == other.gameParameters &&
               mapParameters == other.mapParameters &&
               serverPassword == other.serverPassword;
    }
    bool operator!=(const GameConfig& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static GameConfig fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const GameConfig& config);
void from_json(const nlohmann::json& j, GameConfig& config);

/**
 * Utility for creating and starting games from JSON configuration files.
 * Enables headless game creation without the UI client.
 *
 * Mirrors `com.unciv.app.desktop.CreateGameFromSettings` 1:1.
 */
class CreateGameFromSettings {
public:
    /**
     * Creates and starts a new game from a JSON configuration file.
     *
     * @param settingPath Path to the JSON configuration file
     * @return The game ID of the created game
     * @throws std::exception if authentication fails or game creation errors occur
     */
    static std::string startGame(const std::string& settingPath);

    /** Overload mirroring Kotlin `vararg settingPath: String`. */
    static std::string startGame(const std::vector<std::string>& settingPaths);

private:
    /**
     * Configures multiplayer settings and authenticates with the server.
     *
     * @throws std::runtime_error if authentication fails with invalid credentials
     */
    static void setupMultiplayer(const models::metadata::GameParameters& gameParameters,
                                 const std::string& serverPassword);
};

} // namespace unciv::app::desktop
