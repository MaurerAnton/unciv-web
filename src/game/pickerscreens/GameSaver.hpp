#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "game/UnCivGame.hpp"

namespace unciv {
namespace game {

// GameSaver - matches original project's GameSaver class
class GameSaver {
public:
    static const std::string saveFilesFolder;

    static std::string GetSave(const std::string& gameName);
    static std::string GetSavePath(const std::string& saveName);
    static bool SaveGame(UnCivGame* game, const std::string& saveName);
    static bool LoadGame(UnCivGame* game, const std::string& saveName);
    static bool DeleteSave(const std::string& saveName);
    static bool SaveExists(const std::string& saveName);
    
    static std::vector<std::string> GetSaveList();
};

} // namespace game
} // namespace unciv
