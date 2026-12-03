#pragma once

#include <string>
#include <vector>
#include <memory>
#include <nlohmann/json.hpp>

#include "core/GameConfig.hpp"

#include "models/Enums.hpp"

namespace unciv {
namespace game {

struct TileYield {
    int food = 0;
    int production = 0;
    int gold = 0;
    int science = 0;
    int culture = 0;
    int faith = 0;
    
    TileYield& operator+=(const TileYield& other) {
        food += other.food;
        production += other.production;
        gold += other.gold;
        science += other.science;
        culture += other.culture;
        faith += other.faith;
        return *this;
    }
};

class Tile {
public:
    Tile(int x, int y);
    
    // Position
    int x, y;
    
    // Terrain
    TerrainType terrain = TerrainType::OCEAN;
    FeatureType feature = FeatureType::NONE;
    ResourceType resource = ResourceType::NONE;
    bool resourceRevealed = false;
    
    // Improvement
    ImprovementType improvement = ImprovementType::NONE;
    int improvementOwner = -1; // Player ID
    
    // Ownership
    int owner = -1; // Player ID who owns this tile
    int workedBy = -1; // City ID working this tile
    
    // Units
    std::vector<int> unitIds; // Unit IDs on this tile
    
    // Rivers/roads
    bool hasRiver = false;
    bool hasRoad = false;
    bool hasRailroad = false;
    
    // Calculate yields
    TileYield calculateYield() const;
    bool isPassable() const;
    bool isWater() const;
    bool canFoundCity() const;
    int movementCost() const;
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<Tile> fromJson(const nlohmann::json& j);
};

} // namespace game
} // namespace unciv
