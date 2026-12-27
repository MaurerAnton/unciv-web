#pragma once

#include <memory>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "models/CivilizationInfo.hpp"
#include "models/Diplomacy.hpp"
#include "models/TileMap.hpp"

namespace unciv {

// Coordinates a full multi-civilization match: map, player civilization,
// AI rival civilizations, barbarians, diplomacy, turn cycle, and victory state.
class GameInfo {
public:
    std::unique_ptr<TileMap> tileMap;
    std::vector<std::unique_ptr<CivilizationInfo>> civilizations;
    DiplomacyManager diplomacy;

    std::string difficulty = "Chieftain";
    std::string winnerCivName;
    std::string victoryType; // "", "Domination", "Science", "Cultural", "Defeat"
    bool continueAfterVictory = false;

    CivilizationInfo* playerCiv() const;
    CivilizationInfo* getCivByName(const std::string& name) const;
    CivilizationInfo* getCivByOwner(int owner) const;

    bool startNewGame(const std::string& playerCivName = "Babylon",
                      const std::string& difficultyName = "Chieftain",
                      int numRivals = 3,
                      int mapWidth = 40,
                      int mapHeight = 26,
                      unsigned int seed = 0);

    void nextTurn();
    void updatePlayerExplored();
    void checkContacts();
    void checkVictoryConditions();
    void setDifficulty(const std::string& difficultyName);

    nlohmann::json toJson() const;
    static std::unique_ptr<GameInfo> fromJson(const nlohmann::json& j);

private:
    void wirePointers();
    void runAiTurn(CivilizationInfo* ai);
    void runAiCityProduction(CivilizationInfo* ai);
    void runAiDiplomacy(CivilizationInfo* ai);
};

} // namespace unciv
