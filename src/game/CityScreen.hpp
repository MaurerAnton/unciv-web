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

// CityScreen - matches original project's CityScreen class
class CityScreen : public CameraStageBaseScreen {
public:
    CityInfo* cityInfo;
    
    CityScreen(UnCivGame* game, CityInfo* cityInfo);
    
    void update();
    void createNextTurnButton();
    void addCityInfo();
    void addWorkedTiles();
    // 1c1756721: tiles nobody has explored yet are left out of the view.
    void addStatsTable();
    void addBuyButtons();
    // 80e3d1689: the wonders / specialist buildings / buildings headings are
    // only drawn when something falls under them - deferred with the rest of
    // the table, since the port has no city screen widgets yet.
    void addBuildingsTable();
};

} // namespace game
} // namespace unciv
