#pragma once

#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include <nlohmann/json.hpp>

#include "core/GameConfig.hpp"
#include "game/Unit.hpp"
#include "game/Building.hpp"

#include "models/Enums.hpp"

namespace unciv {
namespace game {

class City {
public:
    City(int id, const std::string& name, int owner, int x, int y);
    
    int id;
    std::string name;
    int owner;
    int x, y; // Position on map
    
    // Population
    int population = 1;
    int food = 0;
    int foodNeeded = 15; // Base food needed for growth
    
    // Production
    int production = 0;
    std::string producing; // Building/Unit name being produced
    int productionProgress = 0;
    int productionNeeded = 0;
    bool productionIsUnit = false;
    
    // Yields
    int goldPerTurn = 0;
    int sciencePerTurn = 0;
    int culturePerTurn = 0;
    int faithPerTurn = 0;
    int tourismPerTurn = 0;
    
    // Buildings
    std::vector<BuildingType> buildings;
    
    // Worked tiles
    std::vector<std::pair<int, int>> workedTiles; // (x, y) coordinates
    
    // Citizens
    int specialists = 0;
    std::unordered_map<std::string, int> specialistSlots; // type -> count
    
    // Defense
    int garrisonUnitId = -1;
    int defenseStrength = 0;
    int maxHealth = 200;
    int currentHealth = 200;
    
    // Religion
    int majorityReligion = -1;
    std::unordered_map<int, int> religiousPressure; // religion -> pressure
    
    // Happiness
    int localHappiness = 0;
    
    // Culture
    int culture = 0;
    int cultureNeeded = 0;
    int borderGrowthTurns = 0;
    
    // Stats
    void recalculateYields(const class Map* map);
    void processTurn();
    void grow();
    void changeProduction(const std::string& itemName, bool isUnit);
    void addBuilding(BuildingType building);
    bool hasBuilding(BuildingType building) const;
    int getBuildingCount(BuildingType building) const;
    
    // Tile work
    bool canWorkTile(int tileX, int tileY, const class Map* map) const;
    void setWorkedTile(int tileX, int tileY, bool worked);
    
    // Purchase
    bool canPurchaseUnit(UnitType unitType, int& goldCost, int& faithCost) const;
    bool canPurchaseBuilding(BuildingType building, int& goldCost, int& faithCost) const;
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<City> fromJson(const nlohmann::json& j);
};

} // namespace game
} // namespace unciv
