#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

// GameSettings - matches original project's GameSettings class
class GameSettings {
public:
    float buttonScale = 1.0f;
    float labelScale = 1.0f;
    std::string musicVolume = "50";
    std::string soundVolume = "50";
    bool isMusicOn = true;
    bool isSoundOn = true;
    bool tutorialsEnabled = true;
    bool animatedWater = true;
    std::string language = "English";
    std::string lastGame = "";
    std::vector<std::string> recentGames;
    
    nlohmann::json toJson() const;
    static GameSettings fromJson(const nlohmann::json& j);
};

} // namespace unciv