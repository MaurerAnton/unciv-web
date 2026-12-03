#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "game/CameraStageBaseScreen.hpp"
#include "models/TileInfo.hpp"
#include "models/CityInfo.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/Vector2.hpp"
#include "models/LinqHashMap.hpp"

namespace unciv {
namespace game {

// CivilopediaScreen - matches original project's CivilopediaScreen class
class CivilopediaScreen : public CameraStageBaseScreen {
public:
    CivilopediaScreen(UnCivGame* game);
    
    void update();
    void addTechs();
    void addBuildings();
    void addUnits();
    void addImprovements();
    void addResources();
    void addTerrains();
};

} // namespace game
} // namespace unciv
