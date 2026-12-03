#pragma once

#include <vector>
#include <memory>
#include <unordered_map>
#include <nlohmann/json.hpp>

#include "game/Tile.hpp"

namespace unciv {
namespace game {

class Map {
public:
    Map(int width, int height);
    
    int width, height;
    std::vector<std::unique_ptr<Tile>> tiles;
    
    Tile* getTile(int x, int y);
    const Tile* getTile(int x, int y) const;
    Tile* getTileWrap(int x, int y);
    
    // Hex coordinate conversion
    static std::pair<int, int> axialToOffset(int q, int r);
    static std::pair<int, int> offsetToAxial(int col, int row);
    std::vector<std::pair<int, int>> getNeighbors(int x, int y) const;
    static int hexDistance(int x1, int y1, int x2, int y2);
    std::vector<Tile*> getTilesInRange(int x, int y, int range);
    
    // Pathfinding
    struct PathResult {
        std::vector<std::pair<int, int>> path;
        int totalCost = 0;
        bool found = false;
    };
    PathResult findPath(int startX, int startY, int endX, int endY, int maxMovement = 999) const;
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<Map> fromJson(const nlohmann::json& j);
    
private:
    int index(int x, int y) const { return y * width + x; }
};

} // namespace game
} // namespace unciv
