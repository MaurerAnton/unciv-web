#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

// Technology model - matches original project's Technology class
class Technology {
public:
    Technology() = default;
    Technology(const std::string& type);
    
    std::string type;
    bool researched = false;
    int researchProgress = 0;
    int turnsToResearch = 0;
    int cost = 0;
    int era = 0;
    std::vector<std::string> prerequisites;
    std::vector<std::string> enablesUnits;
    std::vector<std::string> enablesBuildings;
    std::vector<std::string> enablesImprovements;
    std::vector<std::string> abilities;
    std::string description;
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<Technology> fromJson(const nlohmann::json& j);
};

} // namespace unciv