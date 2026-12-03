#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "models/TileInfo.hpp"
#include "models/Vector2.hpp"

namespace unciv {
namespace game {

// TileGroup - matches original project's TileGroup class
class TileGroup {
public:
    TileInfo* tileInfo = nullptr;
    
    TileGroup() = default;
    explicit TileGroup(TileInfo* tileInfo);
    
    void update();
    void setPosition(float x, float y);
    void resetOnPosition(Vector2 position);
    
    float getX() const;
    float getY() const;
    
    nlohmann::json toJson() const;
    static std::unique_ptr<TileGroup> fromJson(const nlohmann::json& j);
};

} // namespace game
} // namespace unciv
