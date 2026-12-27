#include "unciv/ui/screens/worldscreen/minimap/MinimapTile.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/map/tile/TileHistory.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <cmath>
#include <utility>

namespace unciv::ui::screens::worldscreen::minimap {

namespace {

using CityCenterType = logic::map::tile::TileHistory::TileHistoryState::CityCenterType;

logic::civilization::Civilization* resolveOwningCiv(
    logic::map::tile::Tile& tile, std::optional<int> turn) {
    if (!turn.has_value()) {
        return tile.getOwner();
    }
    return MinimapTile::getOwningCivFromHistory(tile, *turn);
}

bool resolveIsCityCenter(logic::map::tile::Tile& tile, std::optional<int> turn) {
    if (!turn.has_value()) {
        return tile.isCityCenter();
    }
    return tile.history.getState(*turn).cityCenterType != CityCenterType::None;
}

} // namespace

// ============================================================================
// MinimapTile::ActorChange
// ============================================================================

MinimapTile::ActorChange::ActorChange(
    gdx::OrderedSet<std::shared_ptr<gdx::Actor>> removedActors,
    gdx::OrderedSet<std::shared_ptr<gdx::Actor>> addedActors)
    : removed(std::move(removedActors)), added(std::move(addedActors)) {}

void MinimapTile::ActorChange::updateActorsIn(gdx::Group& group) const {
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

// ============================================================================
// MinimapTile
// ============================================================================

MinimapTile::MinimapTile(logic::map::tile::Tile& tileRef, float tileSize)
    : tile(tileRef),
      image(images::ImageGetter::getImage("OtherIcons/Hexagon")) {
    const gdx::Vector2 positionalVector = logic::map::HexMath::hex2WorldCoords(tile.position);

    if (image) {
        image->setVisible(false);
        image->setSize(tileSize, tileSize);
        image->setPosition(
            positionalVector.x * 0.5f * tileSize,
            positionalVector.y * 0.5f * tileSize);
    }
}

bool MinimapTile::isUnrevealed() const {
    return !image || !image->isVisible();
}

void MinimapTile::updateColor(bool isTileUnrevealed, std::optional<int> turn) {
    if (!image) {
        return;
    }
    image->setVisible(utils::DebugUtils::VISIBLE_MAP || !isTileUnrevealed);
    if (!image->isVisible()) {
        return;
    }

    const bool isCityCenter = resolveIsCityCenter(tile, turn);
    logic::civilization::Civilization* tileOwner = resolveOwningCiv(tile, turn);
    if (isCityCenter && !tile.isWater && tileOwner != nullptr) {
        image->setColor(tileOwner->nation().getInnerColor().cpy());
    } else if (tileOwner != nullptr && !tile.isWater) {
        image->setColor(tileOwner->nation().getOuterColor().cpy());
    } else {
        image->setColor(tile.getBaseTerrain().getColor().lerp(gdx::Color::GRAY, 0.5f));
    }
}

MinimapTile::ActorChange MinimapTile::updateBorders(std::optional<int> turn) {
    logic::civilization::Civilization* tileOwner = resolveOwningCiv(tile, turn);

    gdx::OrderedSet<std::shared_ptr<gdx::Actor>> imagesBefore;
    for (const auto& entry : neighborToBorderImage_) {
        imagesBefore.insert(entry.second);
    }

    if (tile.tileMap != nullptr && image != nullptr) {
        for (logic::map::tile::Tile* neighbor : tile.neighbors()) {
            if (neighbor == nullptr) {
                continue;
            }
            logic::civilization::Civilization* neighborOwningCiv =
                resolveOwningCiv(*neighbor, turn);
            const bool shouldHaveBorderDisplayed =
                tileOwner != nullptr && neighborOwningCiv != tileOwner;
            if (!shouldHaveBorderDisplayed) {
                neighborToBorderImage_.erase(neighbor);
                continue;
            }
            if (auto* existing = neighborToBorderImage_.getPtr(neighbor)) {
                if (*existing) {
                    (*existing)->setColor(tileOwner->nation().getInnerColor().cpy());
                }
                continue;
            }

            auto borderImage = images::ImageGetter::getWhiteDot();

            // Copied from tilegroup border logic
            const float hexagonEdgeLength = image->getWidth() / 2.0f;

            borderImage->setSize(hexagonEdgeLength, hexagonEdgeLength / 4.0f);
            borderImage->setOrigin(gdx::Align::center);
            const float hexagonCenterX = image->getX() + image->getWidth() / 2.0f;
            borderImage->setX(hexagonCenterX - borderImage->getWidth() / 2.0f);
            const float hexagonCenterY = image->getY() + image->getHeight() / 2.0f;
            borderImage->setY(hexagonCenterY - borderImage->getHeight() / 2.0f);
            // Until this point, the border image is now CENTERED on the tile it's a border for

            const gdx::Vector2 relativeWorldPosition =
                tile.tileMap->getNeighborTilePositionAsWorldCoords(tile, *neighbor);
            const int sign = relativeWorldPosition.x < 0.0f ? -1 : 1;
            constexpr double piDouble = static_cast<double>(gdx::MathUtils::PI);
            double atanRadians = 0.0;
            if (relativeWorldPosition.x == 0.0f) {
                atanRadians = relativeWorldPosition.y >= 0.0f ? (piDouble * 0.5) : (-piDouble * 0.5);
            } else {
                atanRadians = std::atan(static_cast<double>(sign) *
                                        static_cast<double>(relativeWorldPosition.y) /
                                        static_cast<double>(relativeWorldPosition.x));
            }
            const float angle = static_cast<float>(sign) *
                static_cast<float>(atanRadians * 180.0 / piDouble - 90.0);

            borderImage->moveBy(
                -relativeWorldPosition.x * hexagonEdgeLength / 2.0f,
                -relativeWorldPosition.y * hexagonEdgeLength / 2.0f);
            borderImage->setRotation(borderImage->getRotation() + angle);
            borderImage->setColor(tileOwner->nation().getInnerColor().cpy());
            neighborToBorderImage_.insertOrAssign(neighbor, borderImage);
        }
    }

    gdx::OrderedSet<std::shared_ptr<gdx::Actor>> imagesAfter;
    for (const auto& entry : neighborToBorderImage_) {
        imagesAfter.insert(entry.second);
    }

    gdx::OrderedSet<std::shared_ptr<gdx::Actor>> removed;
    for (const auto& actor : imagesBefore) {
        if (!imagesAfter.contains(actor)) {
            removed.insert(actor);
        }
    }
    gdx::OrderedSet<std::shared_ptr<gdx::Actor>> added;
    for (const auto& actor : imagesAfter) {
        if (!imagesBefore.contains(actor)) {
            added.insert(actor);
        }
    }

    return ActorChange(std::move(removed), std::move(added));
}

MinimapTile::ActorChange MinimapTile::updateCityCircle(std::optional<int> turn) {
    auto prevCircle = cityCircleImage_;
    logic::civilization::Civilization* tileOwner = resolveOwningCiv(tile, turn);
    const bool isCityCenter = resolveIsCityCenter(tile, turn);

    if (tileOwner == nullptr || !isCityCenter || image == nullptr) {
        cityCircleImage_.reset();
        gdx::OrderedSet<std::shared_ptr<gdx::Actor>> removed;
        if (prevCircle) {
            removed.insert(prevCircle);
        }
        return ActorChange(std::move(removed), {});
    }

    const models::ruleset::nation::Nation& nation = tileOwner->nation();
    const bool isCapital = !turn.has_value()
        ? (tile.getCity() != nullptr && tile.getCity()->isCapital())
        : (tile.history.getState(*turn).cityCenterType == CityCenterType::Capital);
    const float nationIconSize =
        (isCapital && tileOwner->isMajorCiv ? 1.667f : 1.25f) * image->getWidth();

    auto innerCircle = images::ImageGetter::getCircle(nation.getInnerColor().cpy());
    auto cityCircle = std::make_shared<components::widgets::IconCircleGroup<gdx::Image>>(
        nationIconSize,
        std::move(innerCircle),
        true,
        nation.getOuterColor().cpy());
    if (cityCircle->circle && !cityCircle->circle->getDrawable()) {
        cityCircle->circle->setDrawable(images::ImageGetter::getCircleDrawable());
    }

    const float hexCenterXPosition = image->getX() + image->getWidth() / 2.0f;
    cityCircle->setX(hexCenterXPosition - nationIconSize / 2.0f);
    const float hexCenterYPosition = image->getY() + image->getHeight() / 2.0f;
    cityCircle->setY(hexCenterYPosition - nationIconSize / 2.0f);
    cityCircleImage_ = cityCircle;

    gdx::OrderedSet<std::shared_ptr<gdx::Actor>> removed;
    if (prevCircle) {
        removed.insert(prevCircle);
    }
    gdx::OrderedSet<std::shared_ptr<gdx::Actor>> added;
    added.insert(cityCircle);
    return ActorChange(std::move(removed), std::move(added));
}

logic::civilization::Civilization* MinimapTile::getOwningCivFromHistory(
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

} // namespace unciv::ui::screens::worldscreen::minimap
