#pragma once

#include <string>
#include <vector>

namespace unciv {

struct GameConfig {
    std::string windowTitle = "UnCiv";
    int windowWidth = 1280;
    int windowHeight = 720;
    bool fullscreen = false;
    bool vsync = true;
    std::string dataPath = "data/";
    std::string ruleset = "base";
};

struct PlayerConfig {
    std::string name = "Player";
    std::string civilization = "random";
    int difficulty = 2; // 0-4: Settler, Chieftain, Warlord, Prince, King+
};

struct MapConfig {
    int width = 80;
    int height = 52;
    std::string mapScript = "continents";
    int seaLevel = 50; // 0-100
    int worldAge = 50; // 0-100
    int temperature = 50; // 0-100
    int rainfall = 50; // 0-100
    int resources = 50; // 0-100
};

} // namespace unciv