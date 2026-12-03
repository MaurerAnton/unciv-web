#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "core/GameConfig.hpp"

#include "models/Enums.hpp"

namespace unciv {
namespace game {

struct TechnologyStats {
    std::string name;
    int cost = 0;
    int era = 0; // 0=Ancient, 1=Classical, 2=Medieval, 3=Renaissance, 4=Industrial, 5=Modern, 6=Atomic, 7=Information, 8=Future
    std::vector<std::string> prerequisites;
    std::vector<std::string> enablesUnits;
    std::vector<std::string> enablesBuildings;
    std::vector<std::string> enablesImprovements;
    std::vector<std::string> abilities;
    std::string description;
};

class Technology {
public:
    Technology(TechnologyType type);
    
    TechnologyType type;
    bool researched = false;
    int researchProgress = 0;
    int turnsToResearch = 0;
    
    TechnologyStats getStats() const;
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<Technology> fromJson(const nlohmann::json& j);
};

} // namespace game
} // namespace unciv
