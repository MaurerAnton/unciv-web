#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "game/TileGroup.hpp"
#include "models/TileInfo.hpp"

namespace unciv {
namespace game {

// WorldTileGroup - matches original project's WorldTileGroup class
class WorldTileGroup : public TileGroup {
public:
    bool isExplored = false;
    
    WorldTileGroup() = default;
    explicit WorldTileGroup(TileInfo* tileInfo);
    
    void updateIsExplored();
    void updateViewable();
    void updateTerrain();
    void updateFeature();
    void updateResource();
    void updateImprovement();
    void updateUnit();
    void updateCity();
    
    void setForceVisible(bool visible);
    bool isViewable();
};

} // namespace game
} // namespace unciv
