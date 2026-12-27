#include "unciv/ui/components/tilegroups/layers/TileLayerBorders.hpp"

#include "gdx/Math.hpp"

#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::components::tilegroups::layers {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool ownersEqual(const TileLayer::RuntimeHooks& hooks,
                 const view::ForeignCivView* lhs,
                 const view::ForeignCivView* rhs) {
    if (lhs == rhs) {
        return true;
    }
    if (lhs == nullptr || rhs == nullptr) {
        return false;
    }
    if (hooks.foreignCivsEqual) {
        return hooks.foreignCivsEqual(*lhs, *rhs);
    }
    if (hooks.getForeignCivName) {
        return hooks.getForeignCivName(*lhs) == hooks.getForeignCivName(*rhs);
    }
    return false;
}

std::optional<std::string> ownerCivName(const TileLayer::RuntimeHooks& hooks,
                                        const view::ForeignCivView* owner) {
    if (owner == nullptr || !hooks.getForeignCivName) {
        return std::nullopt;
    }
    return hooks.getForeignCivName(*owner);
}

} // namespace

TileLayerBorders::TileLayerBorders(TileGroup& tileGroupRef, float layerSize)
    : TileLayer(tileGroupRef, layerSize) {}

void TileLayerBorders::reset() {
    if (!borderSegments_.empty()) {
        for (const auto& entry : borderSegments_) {
            for (const auto& image : entry.second.images) {
                removeOwnedActor(image);
            }
        }
        borderSegments_.clear();
    }
}

void TileLayerBorders::updateBorders() {
    // This is longer than it could be, because of performance -
    // before fixing, about half (!) the time of update() was wasted on
    // removing all the border images and putting them back again!

    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView || !hooks.getTileViewOwner) {
        return;
    }

    view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return;
    }
    view::ForeignCivView* tileOwner = hooks.getTileViewOwner(*tileView);

    // If owner changed - clear previous borders
    if (!ownersEqual(hooks, previousTileOwner_, tileOwner)) {
        reset();
    }

    previousTileOwner_ = tileOwner;

    // No owner - no borders
    if (tileOwner == nullptr) {
        return;
    }

    view::TileMapView* tileMapView =
        hooks.getTileViewTileMap ? hooks.getTileViewTileMap(*tileView) : nullptr;
    if (tileMapView == nullptr) {
        return;
    }

    // Setup new borders
    const gdx::Color civOuterColor =
        hooks.getForeignCivOuterColor ? hooks.getForeignCivOuterColor(*tileOwner).cpy()
                                      : gdx::Color::WHITE;
    const gdx::Color civInnerColor =
        hooks.getForeignCivInnerColor ? hooks.getForeignCivInnerColor(*tileOwner).cpy()
                                      : gdx::Color::BLACK;

    const std::vector<view::TileView*> neighbors =
        hooks.getTileGroupNeighbors ? hooks.getTileGroupNeighbors(tileGroup)
                                    : std::vector<view::TileView*>{};

    for (view::TileView* neighbor : neighbors) {
        if (neighbor == nullptr) {
            continue;
        }
        bool shouldRemoveBorderSegment = false;
        bool shouldAddBorderSegment = false;

        bool borderSegmentShouldBeLeftConcave = false;
        bool borderSegmentShouldBeRightConcave = false;

        view::ForeignCivView* neighborOwner = hooks.getTileViewOwner(*neighbor);
        auto existingIt = borderSegments_.find(neighbor);
        const bool hasExistingSegment = (existingIt != borderSegments_.end());

        if (ownersEqual(hooks, neighborOwner, tileOwner) && hasExistingSegment) {
            // The neighbor used to not belong to us, but now it's ours
            shouldRemoveBorderSegment = true;
        } else if (!ownersEqual(hooks, neighborOwner, tileOwner)) {
            view::TileView* leftSharedNeighbor =
                hooks.getLeftSharedNeighbor
                    ? hooks.getLeftSharedNeighbor(*tileMapView, *tileView, *neighbor)
                    : nullptr;
            view::TileView* rightSharedNeighbor =
                hooks.getRightSharedNeighbor
                    ? hooks.getRightSharedNeighbor(*tileMapView, *tileView, *neighbor)
                    : nullptr;

            // If a shared neighbor doesn't exist (because it's past a map edge), we act as if
            // it's our tile for border concave/convex-ity purposes.
            // This is because we do not draw borders against non-existing tiles either.
            borderSegmentShouldBeLeftConcave =
                leftSharedNeighbor == nullptr ||
                ownersEqual(hooks, hooks.getTileViewOwner(*leftSharedNeighbor), tileOwner);
            borderSegmentShouldBeRightConcave =
                rightSharedNeighbor == nullptr ||
                ownersEqual(hooks, hooks.getTileViewOwner(*rightSharedNeighbor), tileOwner);

            if (!hasExistingSegment) {
                // There should be a border here but there isn't
                shouldAddBorderSegment = true;
            } else if (borderSegmentShouldBeLeftConcave != existingIt->second.isLeftConcave ||
                       borderSegmentShouldBeRightConcave != existingIt->second.isRightConcave) {
                // The concave/convex-ity of the border here is wrong
                shouldRemoveBorderSegment = true;
                shouldAddBorderSegment = true;
            }
        }

        if (shouldRemoveBorderSegment) {
            if (existingIt != borderSegments_.end()) {
                for (const auto& image : existingIt->second.images) {
                    removeOwnedActor(image);
                }
                borderSegments_.erase(existingIt);
            }
        }

        if (shouldAddBorderSegment) {
            BorderSegment borderSegment(
                {}, borderSegmentShouldBeLeftConcave, borderSegmentShouldBeRightConcave);

            std::string borderShapeString;
            if (borderSegment.isLeftConcave && borderSegment.isRightConcave) {
                borderShapeString = "Concave";
            } else if (!borderSegment.isLeftConcave && !borderSegment.isRightConcave) {
                borderShapeString = "Convex";
            } else if (!borderSegment.isLeftConcave && borderSegment.isRightConcave) {
                borderShapeString = "ConvexConcave";
            } else if (borderSegment.isLeftConcave && !borderSegment.isRightConcave) {
                borderShapeString = "ConcaveConvex";
            } else {
                throw std::logic_error("This shouldn't happen?");
            }

            const gdx::Vector2 relativeWorldPosition =
                hooks.getNeighborTilePositionAsWorldCoords
                    ? hooks.getNeighborTilePositionAsWorldCoords(*tileMapView, *tileView, *neighbor)
                    : gdx::Vector2::Zero;

            const int sign = (relativeWorldPosition.x < 0.0f) ? -1 : 1;
            const double ratio =
                (relativeWorldPosition.x != 0.0f)
                    ? (static_cast<double>(sign) * static_cast<double>(relativeWorldPosition.y) /
                       static_cast<double>(relativeWorldPosition.x))
                    : (static_cast<double>(sign) * static_cast<double>(relativeWorldPosition.y) >= 0.0
                           ? 1.0e30
                           : -1.0e30);
            const float angle =
                static_cast<float>(static_cast<double>(sign) * (std::atan(ratio) * 180.0 / kPi - 90.0));

            const std::string innerPath = detail::orFallbackHooked(
                strings, [&hooks, &borderShapeString](const TileSetStrings& s) -> std::string {
                    return hooks.getStringsBorder
                               ? hooks.getStringsBorder(s, borderShapeString, "Inner")
                               : std::string{};
                });
            auto innerBorderImage = setHexagonSize(detail::getImageOrFallback(innerPath));
            addOwnedActor(innerBorderImage);
            borderSegment.images.push_back(innerBorderImage);
            innerBorderImage->setRotation(innerBorderImage->getRotation() + angle);
            innerBorderImage->setColor(civOuterColor);

            const std::string outerPath = detail::orFallbackHooked(
                strings, [&hooks, &borderShapeString](const TileSetStrings& s) -> std::string {
                    return hooks.getStringsBorder
                               ? hooks.getStringsBorder(s, borderShapeString, "Outer")
                               : std::string{};
                });
            auto outerBorderImage = setHexagonSize(detail::getImageOrFallback(outerPath));
            addOwnedActor(outerBorderImage);
            borderSegment.images.push_back(outerBorderImage);
            outerBorderImage->setRotation(outerBorderImage->getRotation() + angle);
            outerBorderImage->setColor(civInnerColor);

            borderSegments_.insert_or_assign(neighbor, std::move(borderSegment));
        }
    }
}

// Inputs of updateBorders: our owner, and the owners of each visible neighbor and of the two
// tiles it shares with us (which decide concave/convex, and may themselves be unexplored, so
// they're not necessarily among the visible neighbors).
// Owner colors are constant per civ, and a change of owner is reflected in the owner name.
std::optional<std::int64_t> TileLayerBorders::getUpdateKey(const view::CivView* viewingCiv) const {
    (void)viewingCiv;
    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView || !hooks.getTileViewOwner) {
        return std::int64_t{0};
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return std::int64_t{0};
    }
    const view::ForeignCivView* tileOwner = hooks.getTileViewOwner(*tileView);
    if (tileOwner == nullptr) {
        return std::int64_t{0}; // no owner - no borders; nothing else is read
    }

    const view::TileMapView* tileMapView =
        hooks.getTileViewTileMap ? hooks.getTileViewTileMap(*tileView) : nullptr;

    std::int64_t key = detail::mixOptionalString(1LL, ownerCivName(hooks, tileOwner));

    const std::vector<view::TileView*> neighbors =
        hooks.getTileGroupNeighbors ? hooks.getTileGroupNeighbors(tileGroup)
                                    : std::vector<view::TileView*>{};

    for (const view::TileView* neighbor : neighbors) {
        if (neighbor == nullptr) {
            continue;
        }
        const logic::map::HexCoord neighborPos =
            hooks.getTileViewPosition ? hooks.getTileViewPosition(*neighbor)
                                      : logic::map::HexCoord::Zero;
        const view::ForeignCivView* neighborOwner = hooks.getTileViewOwner(*neighbor);
        const view::TileView* leftShared =
            (tileMapView != nullptr && hooks.getLeftSharedNeighbor)
                ? hooks.getLeftSharedNeighbor(*tileMapView, *tileView, *neighbor)
                : nullptr;
        const view::TileView* rightShared =
            (tileMapView != nullptr && hooks.getRightSharedNeighbor)
                ? hooks.getRightSharedNeighbor(*tileMapView, *tileView, *neighbor)
                : nullptr;

        key = detail::mixHexCoord(key, neighborPos);
        key = detail::mixOptionalString(key, ownerCivName(hooks, neighborOwner));
        key = detail::mixOptionalString(
            key, leftShared != nullptr ? ownerCivName(hooks, hooks.getTileViewOwner(*leftShared))
                                       : std::nullopt);
        key = detail::mixOptionalString(
            key, rightShared != nullptr ? ownerCivName(hooks, hooks.getTileViewOwner(*rightShared))
                                        : std::nullopt);
    }
    return key;
}

void TileLayerBorders::doUpdate(const view::CivView* viewingCiv) {
    (void)viewingCiv;
    updateBorders();
}

} // namespace unciv::ui::components::tilegroups::layers
