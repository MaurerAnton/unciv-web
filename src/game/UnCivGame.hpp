#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "models/GameSettings.hpp"
#include "models/CivilizationInfo.hpp"

namespace unciv {
namespace game {

// UnCivGame - matches original project's UnCivGame class
class UnCivGame {
public:
    static UnCivGame* Current;
    
    CivilizationInfo* civInfo = nullptr;
    GameSettings settings;
    
    class WorldScreen* worldScreen = nullptr;
    class CameraStageBaseScreen* currentScreen = nullptr;
    
    UnCivGame();
    
    void create();
    void startNewGame();
    void setWorldScreen();
    void setScreen(class CameraStageBaseScreen* screen);
    
    template<typename T>
    T GetFromJson(const std::string& name);
    
    void SetupGameBasics();
};

} // namespace game
} // namespace unciv
