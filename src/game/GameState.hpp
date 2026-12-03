#pragma once

#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include <nlohmann/json.hpp>

#include "core/GameConfig.hpp"
#include "game/Map.hpp"
#include "game/Player.hpp"
#include "game/Unit.hpp"

#include "models/Enums.hpp"

namespace unciv {
namespace game {

struct NewGameSettings {
    MapConfig mapConfig;
    std::vector<PlayerConfig> players;
    int turnLimit = 500;
    int currentTurn = 0;
    int gameSpeed = 1; // 0=Quick, 1=Standard, 2=Epic, 3=Marathon
    int difficulty = 2; // 0-4
    bool enableRuins = true;
    bool enableBarbarians = true;
    bool enableCityStates = true;
    std::string ruleset = "base";
};

class GameState {
public:
    GameState(const NewGameSettings& settings);
    
    NewGameSettings settings;
    GamePhase phase = GamePhase::SETUP;
    VictoryType victory = VictoryType::NONE;
    int winner = -1;
    int currentPlayer = 0;
    int currentTurn = 0;
    int currentYear = -4000;
    
    std::unique_ptr<Map> map;
    std::vector<std::unique_ptr<Player>> players;
    std::vector<int> turnOrder; // Player IDs in turn order
    int activePlayerIndex = 0;
    
    // World Congress
    int worldCongressTurns = 0;
    std::vector<std::string> activeResolutions;
    
    // Game events
    std::vector<std::string> gameLog;
    
    // Methods
    void initialize();
    void nextTurn();
    void nextPlayer();
    Player* getActivePlayer();
    Player* getPlayer(int playerId);
    void addLog(const std::string& message);
    bool checkVictory();
    void endGame(int winner, VictoryType type);
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<GameState> fromJson(const nlohmann::json& j);
};

} // namespace game
} // namespace unciv
