#include "unciv/ui/screens/victoryscreen/ReplayMap.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <unordered_set>

namespace unciv::ui::screens::victoryscreen {

namespace {

constexpr double kPiDouble = 3.14159265358979323846;

logic::civilization::Civilization* resolveOwningCiv(
    logic::map::tile::Tile& tile, std::optional<int> turn) {
    if (!turn.has_value()) {
        return tile.getOwner();
    }
    return MinimapTileEntry::getOwningCivFromHistory(tile, *turn);
}

bool isTileCityCenterAtTurn(logic::map::tile::Tile& tile, std::optional<int> turn) {
    if (!turn.has_value()) {
        return tile.isCityCenter();
    }
    return tile.history.getState(*turn).cityCenterType !=
           logic::map::tile::TileHistory::TileHistoryState::CityCenterType::None;
}

} // namespace

// ============================================================================
// MinimapTileEntry
// ============================================================================

void MinimapTileEntry::ActorChange::updateActorsIn(gdx::Group& group) const {
    for (const auto& actor : removed) {
        if (actor) {
            group.removeActor(actor.get());
        }
    }
    for (const auto& actor : added) {
        if (actor) {
            group.addActor(actor);
        }
    }
}

MinimapTileEntry::MinimapTileEntry(logic::map::tile::Tile& tileRef, float tileSize)
    : tile(tileRef), image(images::ImageGetter::getImage("OtherIcons/Hexagon")) {
    const gdx::Vector2 positionalVector = logic::map::HexMath::hex2WorldCoords(tile.position);

    image->setVisible(false);
    image->setSize(tileSize, tileSize);
    image->setPosition(
        positionalVector.x * 0.5f * tileSize,
        positionalVector.y * 0.5f * tileSize);
}

bool MinimapTileEntry::isUnrevealed() const {
    return !image->isVisible();
}

void MinimapTileEntry::updateColor(bool isTileUnrevealed, std::optional<int> turn) {
    image->setVisible(utils::DebugUtils::VISIBLE_MAP || !isTileUnrevealed);
    if (!image->isVisible()) {
        return;
    }
    const bool isCityCenter = isTileCityCenterAtTurn(tile, turn);
    owningCiv = resolveOwningCiv(tile, turn);
    if (isCityCenter && !tile.isWater && owningCiv != nullptr) {
        image->setColor(owningCiv->nation().getInnerColor().cpy());
    } else if (owningCiv != nullptr && !tile.isWater) {
        image->setColor(owningCiv->nation().getOuterColor().cpy());
    } else {
        image->setColor(tile.getBaseTerrain().getColor().lerp(gdx::Color::GRAY, 0.5f));
    }
}

MinimapTileEntry::ActorChange MinimapTileEntry::updateBorders(std::optional<int> turn) {
    logic::civilization::Civilization* owningCivLocal = resolveOwningCiv(tile, turn);

    std::vector<std::shared_ptr<gdx::Image>> imagesBefore;
    imagesBefore.reserve(neighborToBorderImage_.size());
    for (const auto& entry : neighborToBorderImage_) {
        imagesBefore.push_back(entry.second);
    }

    if (tile.tileMap != nullptr) {
        for (logic::map::tile::Tile* neighbor : tile.neighbors()) {
            if (neighbor == nullptr) {
                continue;
            }
            logic::civilization::Civilization* neighborOwningCiv =
                resolveOwningCiv(*neighbor, turn);
            const bool shouldHaveBorderDisplayed =
                owningCivLocal != nullptr && neighborOwningCiv != owningCivLocal;
            if (!shouldHaveBorderDisplayed) {
                neighborToBorderImage_.erase(neighbor);
                continue;
            }
            if (auto* existing = neighborToBorderImage_.getPtr(neighbor)) {
                (*existing)->setColor(owningCivLocal->nation().getInnerColor());
                continue;
            }

            auto borderImage = images::ImageGetter::getWhiteDot();
            borderImage->clearActions();

            const float hexagonEdgeLength = image->getWidth() / 2.0f;

            borderImage->setSize(hexagonEdgeLength, hexagonEdgeLength / 4.0f);
            borderImage->setOrigin(gdx::Align::center);
            const float hexagonCenterX = image->getX() + image->getWidth() / 2.0f;
            borderImage->setX(hexagonCenterX - borderImage->getWidth() / 2.0f);
            const float hexagonCenterY = image->getY() + image->getHeight() / 2.0f;
            borderImage->setY(hexagonCenterY - borderImage->getHeight() / 2.0f);

            const gdx::Vector2 relativeWorldPosition =
                tile.tileMap->getNeighborTilePositionAsWorldCoords(tile, *neighbor);
            const int sign = relativeWorldPosition.x < 0.0f ? -1 : 1;
            const float rawAngle =
                static_cast<float>(sign) * relativeWorldPosition.y / relativeWorldPosition.x;
            const float angle = static_cast<float>(sign) *
                static_cast<float>(
                    std::atan(static_cast<double>(rawAngle)) * 180.0 / kPiDouble - 90.0);

            borderImage->moveBy(
                -relativeWorldPosition.x * hexagonEdgeLength / 2.0f,
                -relativeWorldPosition.y * hexagonEdgeLength / 2.0f);
            borderImage->setRotation(borderImage->getRotation() + angle);
            borderImage->setColor(owningCivLocal->nation().getInnerColor());
            neighborToBorderImage_.insertOrAssign(neighbor, borderImage);
        }
    }

    std::vector<std::shared_ptr<gdx::Image>> imagesAfter;
    imagesAfter.reserve(neighborToBorderImage_.size());
    for (const auto& entry : neighborToBorderImage_) {
        imagesAfter.push_back(entry.second);
    }

    std::unordered_set<const gdx::Image*> beforeSet;
    beforeSet.reserve(imagesBefore.size());
    for (const auto& img : imagesBefore) {
        beforeSet.insert(img.get());
    }
    std::unordered_set<const gdx::Image*> afterSet;
    afterSet.reserve(imagesAfter.size());
    for (const auto& img : imagesAfter) {
        afterSet.insert(img.get());
    }

    std::vector<std::shared_ptr<gdx::Actor>> removed;
    for (const auto& img : imagesBefore) {
        if (afterSet.find(img.get()) == afterSet.end()) {
            removed.push_back(img);
        }
    }
    std::vector<std::shared_ptr<gdx::Actor>> added;
    for (const auto& img : imagesAfter) {
        if (beforeSet.find(img.get()) == beforeSet.end()) {
            added.push_back(img);
        }
    }

    return ActorChange(std::move(removed), std::move(added));
}

MinimapTileEntry::ActorChange MinimapTileEntry::updateCityCircle(std::optional<int> turn) {
    auto prevCircle = cityCircleImage_;
    logic::civilization::Civilization* owningCivLocal = resolveOwningCiv(tile, turn);
    const bool isCityCenter = isTileCityCenterAtTurn(tile, turn);

    if (owningCivLocal == nullptr || !isCityCenter) {
        std::vector<std::shared_ptr<gdx::Actor>> removed;
        if (prevCircle) {
            removed.push_back(prevCircle);
        }
        return ActorChange(std::move(removed), {});
    }

    const models::ruleset::nation::Nation& nation = owningCivLocal->nation();
    const bool isCapital = !turn.has_value()
        ? (tile.getCity() != nullptr && tile.getCity()->isCapital())
        : (tile.history.getState(*turn).cityCenterType ==
           logic::map::tile::TileHistory::TileHistoryState::CityCenterType::Capital);
    const float nationIconSize =
        (isCapital && owningCivLocal->isMajorCiv ? 1.667f : 1.25f) * image->getWidth();
    auto cityCircle = components::extensions::surroundWithCircle(
        images::ImageGetter::getCircle(nation.getInnerColor()),
        nationIconSize,
        /*resizeActor=*/true,
        nation.getOuterColor());
    const float hexCenterXPosition = image->getX() + image->getWidth() / 2.0f;
    cityCircle->setX(hexCenterXPosition - nationIconSize / 2.0f);
    const float hexCenterYPosition = image->getY() + image->getHeight() / 2.0f;
    cityCircle->setY(hexCenterYPosition - nationIconSize / 2.0f);
    cityCircleImage_ = cityCircle;

    std::vector<std::shared_ptr<gdx::Actor>> removed;
    if (prevCircle) {
        removed.push_back(prevCircle);
    }
    return ActorChange(std::move(removed), {cityCircle});
}

logic::civilization::Civilization* MinimapTileEntry::getOwningCivFromHistory(
    logic::map::tile::Tile& tile, int turn) {
    const auto state = tile.history.getState(turn);
    if (!state.owningCivName.has_value()) {
        return nullptr;
    }
    if (tile.tileMap == nullptr || tile.tileMap->gameInfo == nullptr) {
        return nullptr;
    }
    return tile.tileMap->gameInfo->getCivilizationOrNull(*state.owningCivName);
}

// ============================================================================
// IndependentMiniMap
// ============================================================================

IndependentMiniMap::IndependentMiniMap(logic::map::TileMap& tileMapRef)
    : tileMap(tileMapRef) {}

void IndependentMiniMap::deferredInit(float maxWidth, float maxHeight) {
    const float tileSize = calcTileSize(maxWidth, maxHeight);
    minimapTiles = createReplayMap(tileSize);

    gdx::Rectangle tileExtension(
        std::numeric_limits<float>::max(),
        std::numeric_limits<float>::max(),
        0.0f,
        0.0f);
    float topX = -std::numeric_limits<float>::max();
    float topY = -std::numeric_limits<float>::max();
    float bottomX = std::numeric_limits<float>::max();
    float bottomY = std::numeric_limits<float>::max();

    for (const auto& minimapTile : minimapTiles) {
        const auto& image = minimapTile.image;
        addActor(image);

        topX = std::max(topX, image->getX() + tileSize);
        topY = std::max(topY, image->getY() + tileSize);
        bottomX = std::min(bottomX, image->getX());
        bottomY = std::min(bottomY, image->getY());
    }
    if (!minimapTiles.empty()) {
        tileExtension = gdx::Rectangle(bottomX, bottomY, topX - bottomX, topY - bottomY);
    }

    for (const auto& child : getChildren()) {
        if (child) {
            child->moveBy(-tileExtension.x, -tileExtension.y);
        }
    }

    setSize(tileExtension.width, tileExtension.height);
}

bool IndependentMiniMap::includeTileFilter(logic::map::tile::Tile& /*tile*/) {
    return true;
}

std::vector<MinimapTileEntry> IndependentMiniMap::createReplayMap(float tileSize) {
    std::vector<MinimapTileEntry> tiles;
    tiles.reserve(tileMap.values().size());
    for (const auto& tilePtr : tileMap.values()) {
        if (!tilePtr) {
            continue;
        }
        if (includeTileFilter(*tilePtr)) {
            tiles.emplace_back(*tilePtr, tileSize);
            tiles.back().updateColor(false, std::nullopt);
        }
    }
    return tiles;
}

// ============================================================================
// LoadMapPreview
// ============================================================================

LoadMapPreview::LoadMapPreview(logic::map::TileMap& tileMapRef,
                               float maxWidth,
                               float maxHeight)
    : IndependentMiniMap(tileMapRef) {
    deferredInit(maxWidth, maxHeight);
}

float LoadMapPreview::calcTileSize(float maxWidth, float maxHeight) {
    float height = 0.0f;
    float width = 0.0f;
    const logic::map::MapSize& mapSize = tileMap.mapParameters.mapSize;
    if (tileMap.mapParameters.shape != logic::map::MapShape::rectangular) {
        height = static_cast<float>(mapSize.radius * 2) + 1.0f;
        width = height;
    } else {
        height = static_cast<float>(mapSize.height);
        width = static_cast<float>(mapSize.width);
    }
    return std::min(
        maxWidth / (width + 0.6f) / 1.5f * 2.0f,
        maxHeight / (height + 0.6f) / std::sqrt(3.0f) * 2.0f);
}

// ============================================================================
// ReplayMap
// ============================================================================

ReplayMap::ReplayMap(logic::map::TileMap& tileMapRef,
                     logic::civilization::Civilization& viewingCivRef,
                     float maxWidth,
                     float maxHeight)
    : IndependentMiniMap(tileMapRef), viewingCiv(viewingCivRef) {
    deferredInit(maxWidth, maxHeight);
}

float ReplayMap::calcTileSize(float maxWidth, float maxHeight) {
    const float height =
        static_cast<float>(viewingCiv.exploredRegion.getHeight());
    const float width =
        static_cast<float>(viewingCiv.exploredRegion.getWidth());
    return std::min(
        maxHeight / (height + 1.5f) / std::sqrt(3.0f) * 4.0f,
        maxWidth / (width + 0.5f) / 0.75f);
}

bool ReplayMap::includeTileFilter(logic::map::tile::Tile& tile) {
    return tile.isExplored(viewingCiv);
}

void ReplayMap::update(int turn) {
    const bool viewingCivIsDefeated =
        (viewingCiv.gameInfo != nullptr &&
         viewingCiv.gameInfo->victoryData.has_value()) ||
        !viewingCiv.isAlive();
    for (auto& minimapTile : minimapTiles) {
        const bool isVisible =
            viewingCivIsDefeated || viewingCiv.hasExplored(minimapTile.tile);
        minimapTile.updateColor(!isVisible, turn);
        if (isVisible) {
            minimapTile.updateBorders(turn).updateActorsIn(*this);
            minimapTile.updateCityCircle(turn).updateActorsIn(*this);
        }
    }
}

} // namespace unciv::ui::screens::victoryscreen
