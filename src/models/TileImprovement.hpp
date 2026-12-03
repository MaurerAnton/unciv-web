#pragma once

#include <string>
#include <vector>
#include <memory>
#include <nlohmann/json.hpp>

#include "models/FullStats.hpp"

namespace unciv {

// TileImprovement model - matches original project's TileImprovement class
class TileImprovement {
public:
    TileImprovement() = default;
    TileImprovement(const std::string& type);
    
    std::string type;
    std::string name;
    std::string description;
    std::string civilopedia;
    int food = 0;
    int production = 0;
    int gold = 0;
    int science = 0;
    int culture = 0;
    int faith = 0;
    std::vector<std::string> terrains;
    std::vector<std::string> features;
    std::vector<std::string> resources;
    std::string requiredTech;
    // 2f9d6af69: once improvingTech is researched the improvement also grants
    // improvingTechStats ("Improvements on tiles can advance").
    std::string improvingTech;
    FullStats improvingTechStats;
    bool removesFeature = false;
    int time = 3;
    // f7e7506b7: how long a worker really needs - Citizenship and the Pyramids
    // both make him a quarter faster.
    int GetTurnsToBuild(const class CivilizationInfo* civInfo) const;
    int maintenance = 0;
    std::vector<std::string> abilities;
    
    // Upstream TileImprovement.GetDescription - the picker screens show this.
    std::string GetDescription() const;

    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<TileImprovement> fromJson(const nlohmann::json& j);
};

} // namespace unciv