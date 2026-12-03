#include "game/TileGroup.hpp"

namespace unciv {
namespace game {

TileGroup::TileGroup(TileInfo* tileInfo) : tileInfo(tileInfo) {}

void TileGroup::update() {
    // TODO: Update tile group
    // 8450d2cf6: the forest on a tile no longer covers the little heads that say
    // how many people live here - upstream draws them above it.
    // 1a6e4d30f: and the units standing in the city's fields belong on the tile
    // too, which upstream moved from the world's tile group to every tile group.
    // Both are a matter of what gets drawn on top of what; the port's tile group
    // does not paint either of them yet.
}

void TileGroup::setPosition(float x, float y) {
    // TODO: Set position
}

void TileGroup::resetOnPosition(Vector2 position) {
    // TODO: Reset position
}

float TileGroup::getX() const {
    return 0;
}

float TileGroup::getY() const {
    return 0;
}

nlohmann::json TileGroup::toJson() const {
    nlohmann::json j;
    if (tileInfo) j["tileInfo"] = tileInfo->toJson();
    return j;
}

std::unique_ptr<TileGroup> TileGroup::fromJson(const nlohmann::json& j) {
    auto group = std::make_unique<TileGroup>();
    if (j.contains("tileInfo")) {
        group->tileInfo = TileInfo::fromJson(j["tileInfo"]).release();
    }
    return group;
}

} // namespace game
} // namespace unciv
