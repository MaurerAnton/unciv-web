#include "unciv/ui/components/tilegroups/layers/TileLayerFeatures.hpp"

#include "gdx/Math.hpp"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::components::tilegroups::layers {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool canSeeTile(const TileLayer::RuntimeHooks& hooks,
                const view::CivView* viewingCiv,
                const view::TileView& tileView) {
    if (viewingCiv == nullptr) {
        return true;
    }
    if (hooks.civViewCanSeeTile) {
        return hooks.civViewCanSeeTile(*viewingCiv, tileView);
    }
    return false;
}

} // namespace

TileLayerFeatures::TileLayerFeatures(TileGroup& tileGroupRef, float layerSize)
    : TileLayer(tileGroupRef, layerSize) {}

void TileLayerFeatures::updateRoadImages(const view::CivView* viewingCiv) {
    const auto hooks = getRuntimeHooks();
    if (hooks.isTileGroupForMapEditorIcon && hooks.isTileGroupForMapEditorIcon(tileGroup)) {
        return;
    }
    if (!hooks.getTileGroupTileView || !hooks.getTileViewRoadStatus) {
        return;
    }

    view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return;
    }

    view::TileMapView* tileMapView =
        hooks.getTileViewTileMap ? hooks.getTileViewTileMap(*tileView) : nullptr;
    const bool isTileVisible = canSeeTile(hooks, viewingCiv, *tileView);
    const logic::map::tile::RoadStatus ownRoadStatus = hooks.getTileViewRoadStatus(*tileView);

    const std::vector<view::TileView*> neighbors =
        hooks.getTileGroupNeighbors ? hooks.getTileGroupNeighbors(tileGroup)
                                    : std::vector<view::TileView*>{};

    for (view::TileView* neighbor : neighbors) {
        if (neighbor == nullptr) {
            continue;
        }
        auto it = roadImages_.find(neighbor);
        const logic::map::tile::RoadStatus currentStatus =
            (it != roadImages_.end()) ? it->second.roadStatus : logic::map::tile::RoadStatus::None;

        const logic::map::tile::RoadStatus neighborRoadStatus =
            hooks.getTileViewRoadStatus(*neighbor);

        logic::map::tile::RoadStatus roadStatus = logic::map::tile::RoadStatus::Railroad;
        if (!isTileVisible && !canSeeTile(hooks, viewingCiv, *neighbor)) {
            // Don't show roads on non-visible tiles
            roadStatus = logic::map::tile::RoadStatus::None;
        } else if (ownRoadStatus == logic::map::tile::RoadStatus::None ||
                   neighborRoadStatus == logic::map::tile::RoadStatus::None) {
            roadStatus = logic::map::tile::RoadStatus::None;
        } else if (ownRoadStatus == logic::map::tile::RoadStatus::Road ||
                   neighborRoadStatus == logic::map::tile::RoadStatus::Road) {
            roadStatus = logic::map::tile::RoadStatus::Road;
        } else {
            roadStatus = logic::map::tile::RoadStatus::Railroad;
        }

        if (currentStatus == roadStatus) {
            continue; // the image is correct
        }

        if (it == roadImages_.end()) {
            // Create when missing
            auto inserted = roadImages_.emplace(neighbor, RoadImage{});
            it = inserted.first;
        }

        RoadImage& roadImage = it->second;
        roadImage.roadStatus = roadStatus;

        if (roadImage.image != nullptr) {
            removeOwnedActor(roadImage.image);
            roadImage.image.reset();
        }
        if (roadStatus == logic::map::tile::RoadStatus::None) {
            continue; // no road image
        }

        const std::string roadPath = detail::orFallbackHooked(
            strings, [&hooks, roadStatus](const TileSetStrings& s) -> std::string {
                if (hooks.getStringsRoadImage) {
                    if (auto path = hooks.getStringsRoadImage(s, roadStatus)) {
                        return *path;
                    }
                }
                return {};
            });

        auto image = detail::getImageOrFallback(roadPath);
        roadImage.image = image;

        const gdx::Vector2 relativeWorldPosition =
            (tileMapView != nullptr && hooks.getNeighborTilePositionAsWorldCoords)
                ? hooks.getNeighborTilePositionAsWorldCoords(*tileMapView, *tileView, *neighbor)
                : gdx::Vector2::Zero;

        // Roads start at the tile origin; offset them to the tile centre then toward the neighbor.
        image->setPosition(
            tileX + 25.0f - relativeWorldPosition.x * 0.8f * 25.0f,
            tileY + 25.0f - relativeWorldPosition.y * 0.8f * 25.0f);

        image->setSize(10.0f, 6.0f);
        // So that the rotation is calculated from the middle of the road and not the edge.
        image->setOrigin(0.0f, 3.0f);

        image->setRotation(static_cast<float>(
            180.0 / kPi *
            std::atan2(static_cast<double>(relativeWorldPosition.y),
                       static_cast<double>(relativeWorldPosition.x))));

        addOwnedActor(image);
    }
}

// Inputs of updateRoadImages: own + neighbors' road status and visibility,
// and which neighbors are explored.
std::optional<std::int64_t> TileLayerFeatures::getUpdateKey(const view::CivView* viewingCiv) const {
    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView) {
        return std::int64_t{1};
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return std::int64_t{1};
    }

    const bool isForMapEditorIcon =
        hooks.isTileGroupForMapEditorIcon ? hooks.isTileGroupForMapEditorIcon(tileGroup) : false;
    const std::optional<std::string> viewerName =
        (viewingCiv != nullptr && hooks.getCivViewName)
            ? std::optional<std::string>(hooks.getCivViewName(*viewingCiv))
            : std::nullopt;
    const logic::map::tile::RoadStatus ownRoadStatus =
        hooks.getTileViewRoadStatus ? hooks.getTileViewRoadStatus(*tileView)
                                    : logic::map::tile::RoadStatus::None;

    std::int64_t key = 1LL;
    key = detail::mixBool(key, isForMapEditorIcon);
    key = detail::mixOptionalString(key, viewerName);
    key = detail::mixBool(key, canSeeTile(hooks, viewingCiv, *tileView));
    key = detail::mixInt(key, logic::map::tile::RoadStatusUtil::ordinal(ownRoadStatus));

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
        const logic::map::tile::RoadStatus neighborRoadStatus =
            hooks.getTileViewRoadStatus ? hooks.getTileViewRoadStatus(*neighbor)
                                        : logic::map::tile::RoadStatus::None;

        key = detail::mixHexCoord(key, neighborPos);
        key = detail::mixInt(key, logic::map::tile::RoadStatusUtil::ordinal(neighborRoadStatus));
        key = detail::mixBool(key, canSeeTile(hooks, viewingCiv, *neighbor));
    }
    return key;
}

void TileLayerFeatures::doUpdate(const view::CivView* viewingCiv) {
    updateRoadImages(viewingCiv);
}

void TileLayerFeatures::dim() {
    invalidate();
    forEachOwnedActor([](gdx::Actor& actor) {
        actor.getColor().a = 0.5f;
    });
}

} // namespace unciv::ui::components::tilegroups::layers
