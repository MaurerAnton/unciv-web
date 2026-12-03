#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "core/GameConfig.hpp"
#include "models/Enums.hpp"

namespace unciv {
namespace game {

// BuildingStats describes what a building does; Building is one that exists in
// a city. The BuildingType enum lives in models/Enums.hpp together with all the
// other Unciv enums.

struct BuildingStats {
    std::string name;
    int cost = 0;
    int faithCost = 0;
    int maintenance = 0;
    int production = 0;
    int food = 0;
    int gold = 0;
    int science = 0;
    int culture = 0;
    int faith = 0;
    int happiness = 0;
    int greatPersonPoints = 0;
    std::string greatPersonType;
    std::vector<std::string> requiredTech;
    std::vector<std::string> requiredBuildings;
    bool isWonder = false;
    bool isNationalWonder = false;
    bool isProject = false;
    std::vector<std::string> abilities;
    std::string description;
    int era = 0;
};

class Building {
public:
    Building(BuildingType type);
    
    BuildingType type;
    bool built = false;
    int cityId = -1;
    
    BuildingStats getStats() const;
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<Building> fromJson(const nlohmann::json& j);
};

BuildingStats getBuildingStats(BuildingType type);

} // namespace game
} // namespace unciv
