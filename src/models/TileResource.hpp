#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "models/Enums.hpp"
#include "models/FullStats.hpp"

namespace unciv {

// TileResource model - matches original project's TileResource class
class TileResource {
public:
    TileResource() = default;
    TileResource(const std::string& type);
    
    std::string type;
    std::string name;
    std::string description;
    std::string civilopedia;
    std::string resourceClass; // bonus, luxury, strategic
    int food = 0;
    int production = 0;
    int gold = 0;
    int science = 0;
    int culture = 0;
    int faith = 0;
    int happiness = 0;
    std::vector<std::string> terrains;
    std::vector<std::string> features;
    std::string requiredTech;
    std::string improvement;
    // The building that improves this resource (Granary for wheat, Stable for cattle)
    std::string building;
    // Revealed by which technology, empty when always visible
    std::string revealedBy;
    FullStats improvementStats;
    int quantity = 1;
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<TileResource> fromJson(const nlohmann::json& j);
};

} // namespace unciv