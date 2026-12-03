#include "game/Map.hpp"
#include <queue>
#include <unordered_map>
#include <limits>
#include <algorithm>

namespace unciv {
namespace game {

Map::Map(int width, int height) : width(width), height(height) {
    tiles.reserve(width * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            tiles.push_back(std::make_unique<Tile>(x, y));
        }
    }
}

Tile* Map::getTile(int x, int y) {
    if (x < 0 || x >= width || y < 0 || y >= height) return nullptr;
    return tiles[index(x, y)].get();
}

const Tile* Map::getTile(int x, int y) const {
    if (x < 0 || x >= width || y < 0 || y >= height) return nullptr;
    return tiles[index(x, y)].get();
}

Tile* Map::getTileWrap(int x, int y) {
    // Wrap X (longitude), not Y (latitude)
    x = ((x % width) + width) % width;
    if (y < 0 || y >= height) return nullptr;
    return tiles[index(x, y)].get();
}

std::pair<int, int> Map::axialToOffset(int q, int r) {
    int col = q;
    int row = r + (q - (q & 1)) / 2;
    return {col, row};
}

std::pair<int, int> Map::offsetToAxial(int col, int row) {
    int q = col;
    int r = row - (col - (col & 1)) / 2;
    return {q, r};
}

std::vector<std::pair<int, int>> Map::getNeighbors(int x, int y) const {
    std::vector<std::pair<int, int>> neighbors;
    
    // Even-q vertical layout
    const int evenQ_dx[6] = {+1, 0, -1, -1, 0, +1};
    const int evenQ_dy[6] = {0, +1, +1, 0, -1, -1};
    const int oddQ_dx[6] = {+1, +1, 0, -1, -1, 0};
    const int oddQ_dy[6] = {0, +1, +1, 0, -1, -1};
    
    const int* dx = (x % 2 == 0) ? evenQ_dx : oddQ_dx;
    const int* dy = (x % 2 == 0) ? evenQ_dy : oddQ_dy;
    
    for (int i = 0; i < 6; ++i) {
        int nx = x + dx[i];
        int ny = y + dy[i];
        if (getTile(nx, ny)) {
            neighbors.push_back({nx, ny});
        }
    }
    
    return neighbors;
}

int Map::hexDistance(int x1, int y1, int x2, int y2) {
    auto [q1, r1] = offsetToAxial(x1, y1);
    auto [q2, r2] = offsetToAxial(x2, y2);
    
    int dq = std::abs(q1 - q2);
    int dr = std::abs(r1 - r2);
    int ds = std::abs((-q1 - r1) - (-q2 - r2));
    
    return std::max({dq, dr, ds});
}

std::vector<Tile*> Map::getTilesInRange(int x, int y, int range) {
    std::vector<Tile*> result;
    for (int dy = -range; dy <= range; ++dy) {
        for (int dx = -range; dx <= range; ++dx) {
            if (hexDistance(x, y, x + dx, y + dy) <= range) {
                Tile* t = getTile(x + dx, y + dy);
                if (t) result.push_back(t);
            }
        }
    }
    return result;
}

Map::PathResult Map::findPath(int startX, int startY, int endX, int endY, int maxMovement) const {
    PathResult result;
    
    const Tile* start = getTile(startX, startY);
    const Tile* end = getTile(endX, endY);
    if (!start || !end || !start->isPassable() || !end->isPassable()) {
        return result;
    }
    
    if (startX == endX && startY == endY) {
        result.found = true;
        return result;
    }
    
    // A* pathfinding
    struct Node {
        int x, y;
        int g = 0; // Cost from start
        int f = 0; // g + heuristic
        const Node* parent = nullptr;
        
        bool operator>(const Node& other) const { return f > other.f; }
    };
    
    auto heuristic = [&](int x, int y) {
        return hexDistance(x, y, endX, endY);
    };
    
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> openSet;
    std::unordered_map<int, Node> openMap; // key = y * width + x
    std::unordered_map<int, Node> closedMap;
    
    Node startNode{startX, startY, 0, heuristic(startX, startY), nullptr};
    openSet.push(startNode);
    openMap[startY * width + startX] = startNode;
    
    while (!openSet.empty()) {
        Node current = openSet.top();
        openSet.pop();
        
        int currentKey = current.y * width + current.x;
        if (closedMap.count(currentKey)) continue;
        closedMap[currentKey] = current;
        
        if (current.x == endX && current.y == endY) {
            // Reconstruct path
            const Node* node = &closedMap[currentKey];
            while (node) {
                result.path.push_back({node->x, node->y});
                if (node->parent) {
                    node = node->parent;
                } else {
                    break;
                }
            }
            std::reverse(result.path.begin(), result.path.end());
            result.totalCost = current.g;
            result.found = true;
            return result;
        }
        
        if (current.g >= maxMovement) continue;
        
        for (auto [nx, ny] : getNeighbors(current.x, current.y)) {
            const Tile* neighbor = getTile(nx, ny);
            if (!neighbor || !neighbor->isPassable()) continue;
            
            int neighborKey = ny * width + nx;
            if (closedMap.count(neighborKey)) continue;
            
            int moveCost = neighbor->movementCost();
            int newG = current.g + moveCost;
            
            if (newG > maxMovement) continue;
            
            auto it = openMap.find(neighborKey);
            if (it == openMap.end() || newG < it->second.g) {
                Node neighborNode{nx, ny, newG, newG + heuristic(nx, ny), &closedMap[currentKey]};
                openSet.push(neighborNode);
                openMap[neighborKey] = neighborNode;
            }
        }
    }
    
    return result;
}

nlohmann::json Map::toJson() const {
    nlohmann::json j;
    j["width"] = width;
    j["height"] = height;
    j["tiles"] = nlohmann::json::array();
    
    for (const auto& tile : tiles) {
        j["tiles"].push_back(tile->toJson());
    }
    
    return j;
}

std::unique_ptr<Map> Map::fromJson(const nlohmann::json& j) {
    int width = j["width"];
    int height = j["height"];
    auto map = std::make_unique<Map>(width, height);
    
    for (const auto& tileJson : j["tiles"]) {
        int x = tileJson["x"];
        int y = tileJson["y"];
        auto tile = Tile::fromJson(tileJson);
        map->tiles[map->index(x, y)] = std::move(tile);
    }
    
    return map;
}

} // namespace game
} // namespace unciv
