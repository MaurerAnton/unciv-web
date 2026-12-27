#include "unciv/logic/civilization/ExploredRegion.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <cmath>
#include <mutex>
#include <utility>

namespace unciv::logic::civilization {

namespace {

std::mutex& exploredRegionHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ExploredRegion::RuntimeHooks& exploredRegionHooksSlot() {
    static ExploredRegion::RuntimeHooks hooks;
    return hooks;
}

ExploredRegion::RuntimeHooks currentExploredRegionHooks() {
    std::lock_guard<std::mutex> lock(exploredRegionHooksMutex());
    return exploredRegionHooksSlot();
}

} // namespace

ExploredRegion ExploredRegion::clone() const {
    ExploredRegion toReturn;
    toReturn.topLeft_.set(topLeft_);
    toReturn.bottomRight_.set(bottomRight_);
    return toReturn;
}

void ExploredRegion::setMapParameters(const map::MapParameters& mapParameters) {
    worldWrap_ = mapParameters.worldWrap;
    evenMapWidth_ = worldWrap_;

    if (mapParameters.shape == map::MapShape::rectangular) {
        mapRadius_ = static_cast<float>(mapParameters.mapSize.width / 2);
        evenMapWidth_ = (mapParameters.mapSize.width % 2 == 0) || evenMapWidth_;
        rectangularMap_ = true;
    } else {
        mapRadius_ = static_cast<float>(mapParameters.mapSize.radius);
        rectangularMap_ = false;
    }
}

void ExploredRegion::expandToInclude(const map::HexCoord& tilePosition,
                                     const std::optional<map::HexCoord>& explorerPosition) {
    bool mapExplored = false;
    float longitude = static_cast<float>(map::HexMath::getLongitude(tilePosition));
    const float latitude = static_cast<float>(map::HexMath::getLatitude(tilePosition));

    // First time call
    if (isEmpty()) {
        topLeft_.set(longitude, latitude);
        bottomRight_.set(longitude, latitude);
        shouldRecalculateCoords_ = true;
        shouldUpdateMinimap_ = true;
        return;
    }

    // Check X coord
    if (topLeft_.x >= bottomRight_.x) {
        if (longitude > topLeft_.x) {
            // For world wrap maps when the maximumX is reached, we move to a minimumX - 1f
            if (worldWrap_ && longitude == mapRadius_) {
                longitude = mapRadius_ * -1.0f;
            }
            topLeft_.x = longitude;
            mapExplored = true;
        } else if (longitude < bottomRight_.x) {
            // For world wrap maps when the minimumX is reached, we move to a maximumX + 1f
            if (worldWrap_ && longitude == (mapRadius_ * -1.0f + 1.0f)) {
                longitude = mapRadius_ + 1.0f;
            }
            bottomRight_.x = longitude;
            mapExplored = true;
        }
    } else {
        // When we cross the map edge with world wrap, the vectors are swapped along the x-axis
        if (longitude < bottomRight_.x && longitude > topLeft_.x) {
            float rightSideDistance = 0.0f;
            float leftSideDistance = 0.0f;

            // If we have explorerPosition, get distance to explorer.
            // This solves situations when a newly explored cell is in the middle of an unexplored area.
            if (explorerPosition.has_value()) {
                const float explorerLongitude =
                    static_cast<float>(map::HexMath::getLongitude(*explorerPosition));

                if (explorerLongitude < 0.0f && bottomRight_.x > 0.0f) {
                    // The explorer is still on the right edge of the map, but has explored over the edge
                    rightSideDistance = mapRadius_ * 2.0f + explorerLongitude - bottomRight_.x;
                } else {
                    rightSideDistance = std::fabs(explorerLongitude - bottomRight_.x);
                }

                if (explorerLongitude > 0.0f && topLeft_.x < 0.0f) {
                    // The explorer is still on the left edge of the map, but has explored over the edge
                    leftSideDistance = mapRadius_ * 2.0f - explorerLongitude + topLeft_.x;
                } else {
                    leftSideDistance = std::fabs(topLeft_.x - explorerLongitude);
                }
            } else {
                // If we don't have explorerPosition, we calculate the distance to the edges of the explored region
                // e.g. when capitals are revealed
                rightSideDistance = bottomRight_.x - longitude;
                leftSideDistance = longitude - topLeft_.x;
            }

            // Expand region from the nearest edge
            if (rightSideDistance > leftSideDistance) {
                topLeft_.x = longitude;
            } else {
                bottomRight_.x = longitude;
            }

            mapExplored = true;
        }
    }

    // Check Y coord
    if (latitude > topLeft_.y) {
        topLeft_.y = latitude;
        mapExplored = true;
    } else if (latitude < bottomRight_.y) {
        bottomRight_.y = latitude;
        mapExplored = true;
    }

    if (mapExplored) {
        shouldRecalculateCoords_ = true;
        shouldUpdateMinimap_ = true;
    }
}

void ExploredRegion::calculateStageCoords(float mapMaxX, float mapMaxY) {
    shouldRecalculateCoords_ = false;

    // Check if we explored the whole world wrap map horizontally
    shouldRestrictX_ = (bottomRight_.x - topLeft_.x) != 1.0f;

    // Get world (x;y)
    const gdx::Vector2 topLeftWorld = map::HexMath::worldFromLatLong(topLeft_, tileRadius_);
    const gdx::Vector2 bottomRightWorld = map::HexMath::worldFromLatLong(bottomRight_, tileRadius_);

    // Convert X to the stage coords
    const float mapCenterX = evenMapWidth_
        ? (mapMaxX + TILE_GROUP_SIZE + 4.0f) * 0.5f
        : mapMaxX * 0.5f;
    float left = mapCenterX + topLeftWorld.x;
    float right = mapCenterX + bottomRightWorld.x;

    // World wrap over edge check
    if (left > mapMaxX) {
        left = 10.0f;
    }
    if (right < 0.0f) {
        right = mapMaxX - 10.0f;
    }

    // Convert Y to the stage coords
    const float mapCenterY = rectangularMap_
        ? mapMaxY * 0.5f + TILE_GROUP_SIZE * 0.25f
        : mapMaxY * 0.5f;
    const float top = mapCenterY - topLeftWorld.y;
    const float bottom = mapCenterY - bottomRightWorld.y;

    topLeftStage_.set(left, top);
    bottomRightStage_.set(right, bottom);

    // Calculate rectangle for positioning the camera viewport on the minimap
    const float yOffset = tileRadius_ * std::sqrt(3.0f) * 0.5f;
    exploredRectangle_.x = left - tileRadius_;
    exploredRectangle_.y = mapMaxY - bottom - yOffset * 0.5f;
    exploredRectangle_.width = static_cast<float>(getWidth()) * tileRadius_ * 1.5f;
    exploredRectangle_.height = static_cast<float>(getHeight()) * yOffset;
}

bool ExploredRegion::isPositionInRegion(const map::HexCoord& position) const noexcept {
    if (isEmpty()) {
        return false;
    }
    const float lon = static_cast<float>(map::HexMath::getLongitude(position));
    const float lat = static_cast<float>(map::HexMath::getLatitude(position));
    if (lat > topLeft_.y || lat < bottomRight_.y) {
        return false;
    }
    if (topLeft_.x >= bottomRight_.x) {
        return lon <= topLeft_.x && lon >= bottomRight_.x; // plain range
    }
    return lon <= topLeft_.x || lon >= bottomRight_.x; // wrapped: outside the gap
}

int ExploredRegion::getWidth() const noexcept {
    const float result = (topLeft_.x >= bottomRight_.x)
        ? (topLeft_.x - bottomRight_.x)
        : (mapRadius_ * 2.0f - (bottomRight_.x - topLeft_.x));
    return static_cast<int>(result) + 1;
}

int ExploredRegion::getHeight() const noexcept {
    return static_cast<int>(topLeft_.y - bottomRight_.y) + 1;
}

float ExploredRegion::getMinimapLeft(float tileSize) const noexcept {
    return (topLeft_.x + 1.0f) * tileSize * -0.75f;
}

void ExploredRegion::rebuildFor(const map::TileMap& tileMap, const Civilization& civ) {
    const RuntimeHooks hooks = currentExploredRegionHooks();
    std::vector<map::HexCoord> exploredPositions;
    exploredPositions.reserve(tileMap.values().size());
    for (const auto& tilePtr : tileMap.values()) {
        if (!tilePtr) {
            continue;
        }
        const bool explored = hooks.civHasExplored
            ? hooks.civHasExplored(civ, *tilePtr)
            : tilePtr->isExplored(civ);
        if (explored) {
            exploredPositions.push_back(tilePtr->position);
        }
    }
    rebuildFrom(tileMap.mapParameters, exploredPositions);
}

void ExploredRegion::rebuildFrom(const map::MapParameters& mapParameters,
                                 const std::vector<map::HexCoord>& exploredPositions) {
    rebuildFrom(mapParameters, exploredPositions.begin(), exploredPositions.end());
}

nlohmann::json ExploredRegion::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    const json::UncivJson jsonInstance = json::json();
    const json::Vector2Serializer vecSerializer;
    if (topLeft_ != gdx::Vector2::Zero) {
        obj["topLeft"] = vecSerializer.write(jsonInstance, topLeft_);
    }
    if (bottomRight_ != gdx::Vector2::Zero) {
        obj["bottomRight"] = vecSerializer.write(jsonInstance, bottomRight_);
    }
    return obj;
}

ExploredRegion ExploredRegion::fromJson(const nlohmann::json& j) {
    ExploredRegion region;
    if (!j.is_object()) {
        return region;
    }
    const json::UncivJson jsonInstance = json::json();
    const json::Vector2Serializer vecSerializer;
    if (j.contains("topLeft") && !j.at("topLeft").is_null()) {
        region.topLeft_ = vecSerializer.read(jsonInstance, j.at("topLeft"));
    }
    if (j.contains("bottomRight") && !j.at("bottomRight").is_null()) {
        region.bottomRight_ = vecSerializer.read(jsonInstance, j.at("bottomRight"));
    }
    return region;
}

void ExploredRegion::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(exploredRegionHooksMutex());
    exploredRegionHooksSlot() = std::move(hooks);
}

ExploredRegion::RuntimeHooks ExploredRegion::getRuntimeHooks() {
    return currentExploredRegionHooks();
}

void ExploredRegion::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(exploredRegionHooksMutex());
    exploredRegionHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const ExploredRegion& region) {
    j = region.toJson();
}

void from_json(const nlohmann::json& j, ExploredRegion& region) {
    region = ExploredRegion::fromJson(j);
}

} // namespace unciv::logic::civilization
