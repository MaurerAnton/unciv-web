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
    
    // 8c7e8437e: a technology of the ancient or classical era may also be known
    // by a picture, and where the picture is missing only the name is drawn;
    // the same commit gave the screen where one is picked four colours, so that
    // the technology being researched now is told apart from one merely queued
    // behind it. The port knows a technology by its key alone, so neither the
    // pictures nor the colours exist here.
    std::string type;
    bool researched = false;
    int researchProgress = 0;
    // 4277bbc40: the screen where a technology is picked grew a two-pixel bar
    // down the side of every button - blue from the bottom for the science
    // already spent, white above it for what is still wanting - and a button no
    // longer shows one until something has been spent on it. A technology here
    // keeps the number of turns as a plain count, and the bar is not drawn.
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