// fc7b6529f: this is where upstream's game saves came in - a whole game written
// out to json and read back. The port writes the civilization it knows about;
// a map of tiles and their units still has to follow it.
#include "game/pickerscreens/GameSaver.hpp"
#include "game/UnCivGame.hpp"
#include <fstream>
#include <filesystem>

namespace unciv {
namespace game {

const std::string GameSaver::saveFilesFolder = "SaveFiles";

std::string GameSaver::GetSave(const std::string& gameName) {
    return saveFilesFolder + "/" + gameName + ".json";
}

std::string GameSaver::GetSavePath(const std::string& saveName) {
    return "saves/" + saveName + ".json";
}

bool GameSaver::SaveGame(UnCivGame* game, const std::string& saveName) {
    if (!game || !game->civInfo) return false;
    
    std::string path = GetSavePath(saveName);
    std::filesystem::create_directories("saves");
    
    nlohmann::json j;
    j["civInfo"] = game->civInfo->toJson();
    j["settings"] = game->settings.toJson();
    j["turn"] = game->civInfo->turns;
    
    std::ofstream file(path);
    if (!file.is_open()) return false;
    
    file << j.dump(4);
    file.close();
    
    return true;
}

bool GameSaver::LoadGame(UnCivGame* game, const std::string& saveName) {
    std::string path = GetSavePath(saveName);
    if (!std::filesystem::exists(path)) return false;
    
    std::ifstream file(path);
    if (!file.is_open()) return false;
    
    nlohmann::json j;
    file >> j;
    file.close();
    
    // TODO: Load game state from JSON
    return true;
}

bool GameSaver::DeleteSave(const std::string& saveName) {
    std::string path = GetSavePath(saveName);
    return std::filesystem::remove(path);
}

bool GameSaver::SaveExists(const std::string& saveName) {
    return std::filesystem::exists(GetSavePath(saveName));
}

std::vector<std::string> GameSaver::GetSaveList() {
    std::vector<std::string> saves;
    if (!std::filesystem::exists("saves")) return saves;
    
    for (const auto& entry : std::filesystem::directory_iterator("saves")) {
        if (entry.path().extension() == ".json") {
            saves.push_back(entry.path().stem().string());
        }
    }
    
    return saves;
}

} // namespace game
} // namespace unciv
