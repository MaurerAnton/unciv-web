#include "game/GameState.hpp"
#include "game/Map.hpp"
#include <nlohmann/json.hpp>
#include <random>
#include <algorithm>

namespace unciv {
namespace game {

GameState::GameState(const NewGameSettings& settings) : settings(settings) {
    map = std::make_unique<Map>(settings.mapConfig.width, settings.mapConfig.height);
    initialize();
}

void GameState::initialize() {
    // Create players
    for (size_t i = 0; i < settings.players.size(); ++i) {
        const auto& pc = settings.players[i];
        auto player = std::make_unique<Player>(static_cast<int>(i), pc.name, pc.civilization, PlayerType::HUMAN);
        players.push_back(std::move(player));
        turnOrder.push_back(static_cast<int>(i));
    }
    
    // TODO: Generate map with terrains, resources, etc.
    // TODO: Place starting units for each player
    // TODO: Place city-states and barbarians
    
    phase = GamePhase::PLAYING;
    currentTurn = 0;
    currentYear = -4000;
    activePlayerIndex = 0;
    currentPlayer = turnOrder[0];
    
    addLog("Game started!");
}

void GameState::nextTurn() {
    currentTurn++;
    
    // Calculate year
    if (currentTurn < 100) {
        currentYear = -4000 + currentTurn * 40;
    } else if (currentTurn < 200) {
        currentYear = 0 + (currentTurn - 100) * 20;
    } else if (currentTurn < 300) {
        currentYear = 1000 + (currentTurn - 200) * 10;
    } else if (currentTurn < 400) {
        currentYear = 1500 + (currentTurn - 300) * 5;
    } else if (currentTurn < 450) {
        currentYear = 1750 + (currentTurn - 400) * 2;
    } else {
        currentYear = 1850 + (currentTurn - 450) * 1;
    }
    
    // Process each player
    for (int playerId : turnOrder) {
        currentPlayer = playerId;
        Player* player = getPlayer(playerId);
        if (player) {
            player->processTurn();
        }
    }
    
    activePlayerIndex = 0;
    currentPlayer = turnOrder[0];
    
    // Check victory
    if (checkVictory()) {
        phase = GamePhase::GAME_OVER;
    }
    
    // Check turn limit
    if (currentTurn >= settings.turnLimit) {
        endGame(-1, VictoryType::TIME);
    }
    
    addLog("Turn " + std::to_string(currentTurn) + " (" + std::to_string(currentYear) + ")");
}

void GameState::nextPlayer() {
    activePlayerIndex = (activePlayerIndex + 1) % turnOrder.size();
    currentPlayer = turnOrder[activePlayerIndex];
}

Player* GameState::getActivePlayer() {
    return getPlayer(currentPlayer);
}

Player* GameState::getPlayer(int playerId) {
    if (playerId >= 0 && playerId < static_cast<int>(players.size())) {
        return players[playerId].get();
    }
    return nullptr;
}

void GameState::addLog(const std::string& message) {
    gameLog.push_back("Turn " + std::to_string(currentTurn) + ": " + message);
    if (gameLog.size() > 1000) {
        gameLog.erase(gameLog.begin());
    }
}

bool GameState::checkVictory() {
    // Check domination (last player standing with capital)
    int alivePlayers = 0;
    int lastPlayer = -1;
    for (auto& player : players) {
        if (player->getCapital()) {
            alivePlayers++;
            lastPlayer = player->id;
        }
    }
    
    if (alivePlayers <= 1 && lastPlayer >= 0) {
        endGame(lastPlayer, VictoryType::DOMINATION);
        return true;
    }
    
    // Check science victory (spaceship launched)
    for (auto& player : players) {
        // TODO: Check if spaceship completed
    }
    
    // Check culture victory (influential over all)
    // TODO: Implement tourism/culture victory
    
    // Check diplomatic victory (world leader)
    // TODO: Implement world congress
    
    return false;
}

void GameState::endGame(int winner, VictoryType type) {
    this->winner = winner;
    this->victory = type;
    phase = GamePhase::GAME_OVER;
    
    if (winner >= 0) {
        Player* p = getPlayer(winner);
        if (p) {
            addLog("Game Over! " + p->name + " wins by " + 
                (type == VictoryType::DOMINATION ? "Domination" :
                 type == VictoryType::SCIENCE ? "Science" :
                 type == VictoryType::CULTURE ? "Culture" :
                 type == VictoryType::DIPLOMATIC ? "Diplomatic" :
                 type == VictoryType::TIME ? "Time" : "Score"));
        }
    } else {
        addLog("Game Over! Time limit reached.");
    }
}

nlohmann::json GameState::toJson() const {
    nlohmann::json j;
    j["phase"] = static_cast<int>(phase);
    j["victory"] = static_cast<int>(victory);
    j["winner"] = winner;
    j["currentPlayer"] = currentPlayer;
    j["currentTurn"] = currentTurn;
    j["currentYear"] = currentYear;
    j["activePlayerIndex"] = activePlayerIndex;
    j["turnOrder"] = turnOrder;
    j["worldCongressTurns"] = worldCongressTurns;
    j["activeResolutions"] = activeResolutions;
    j["gameLog"] = gameLog;
    
    j["map"] = map->toJson();
    
    j["players"] = nlohmann::json::array();
    for (const auto& player : players) {
        j["players"].push_back(player->toJson());
    }
    
    // Settings
    j["settings"]["mapConfig"]["width"] = settings.mapConfig.width;
    j["settings"]["mapConfig"]["height"] = settings.mapConfig.height;
    j["settings"]["mapConfig"]["mapScript"] = settings.mapConfig.mapScript;
    j["settings"]["mapConfig"]["seaLevel"] = settings.mapConfig.seaLevel;
    j["settings"]["mapConfig"]["worldAge"] = settings.mapConfig.worldAge;
    j["settings"]["mapConfig"]["temperature"] = settings.mapConfig.temperature;
    j["settings"]["mapConfig"]["rainfall"] = settings.mapConfig.rainfall;
    j["settings"]["mapConfig"]["resources"] = settings.mapConfig.resources;
    j["settings"]["turnLimit"] = settings.turnLimit;
    j["settings"]["gameSpeed"] = settings.gameSpeed;
    j["settings"]["difficulty"] = settings.difficulty;
    j["settings"]["enableRuins"] = settings.enableRuins;
    j["settings"]["enableBarbarians"] = settings.enableBarbarians;
    j["settings"]["enableCityStates"] = settings.enableCityStates;
    j["settings"]["ruleset"] = settings.ruleset;
    
    j["settings"]["players"] = nlohmann::json::array();
    for (const auto& pc : settings.players) {
        j["settings"]["players"].push_back({
            {"name", pc.name},
            {"civilization", pc.civilization},
            {"difficulty", pc.difficulty}
        });
    }
    
    return j;
}

std::unique_ptr<GameState> GameState::fromJson(const nlohmann::json& j) {
    NewGameSettings settings;
    settings.mapConfig.width = j["settings"]["mapConfig"]["width"];
    settings.mapConfig.height = j["settings"]["mapConfig"]["height"];
    settings.mapConfig.mapScript = j["settings"]["mapConfig"]["mapScript"];
    settings.mapConfig.seaLevel = j["settings"]["mapConfig"]["seaLevel"];
    settings.mapConfig.worldAge = j["settings"]["mapConfig"]["worldAge"];
    settings.mapConfig.temperature = j["settings"]["mapConfig"]["temperature"];
    settings.mapConfig.rainfall = j["settings"]["mapConfig"]["rainfall"];
    settings.mapConfig.resources = j["settings"]["mapConfig"]["resources"];
    settings.turnLimit = j["settings"]["turnLimit"];
    settings.gameSpeed = j["settings"]["gameSpeed"];
    settings.difficulty = j["settings"]["difficulty"];
    settings.enableRuins = j["settings"]["enableRuins"];
    settings.enableBarbarians = j["settings"]["enableBarbarians"];
    settings.enableCityStates = j["settings"]["enableCityStates"];
    settings.ruleset = j["settings"]["ruleset"];
    
    for (const auto& pc : j["settings"]["players"]) {
        PlayerConfig p;
        p.name = pc["name"];
        p.civilization = pc["civilization"];
        p.difficulty = pc["difficulty"];
        settings.players.push_back(p);
    }
    
    auto game = std::make_unique<GameState>(settings);
    game->phase = static_cast<GamePhase>(j["phase"]);
    game->victory = static_cast<VictoryType>(j["victory"]);
    game->winner = j["winner"];
    game->currentPlayer = j["currentPlayer"];
    game->currentTurn = j["currentTurn"];
    game->currentYear = j["currentYear"];
    game->activePlayerIndex = j["activePlayerIndex"];
    game->turnOrder = j["turnOrder"].get<std::vector<int>>();
    game->worldCongressTurns = j["worldCongressTurns"];
    game->activeResolutions = j["activeResolutions"].get<std::vector<std::string>>();
    game->gameLog = j["gameLog"].get<std::vector<std::string>>();
    
    game->map = Map::fromJson(j["map"]);
    
    for (const auto& playerJson : j["players"]) {
        game->players.push_back(Player::fromJson(playerJson));
    }
    
    return game;
}

} // namespace game
} // namespace unciv
