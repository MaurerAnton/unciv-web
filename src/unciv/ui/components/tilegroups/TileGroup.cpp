#include "unciv/ui/components/tilegroups/TileGroup.hpp"

#include "unciv/logic/map/tile/Tile.hpp"

#include <cmath>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::components::tilegroups {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileGroup::RuntimeHooks& hooksSlot() {
    static TileGroup::RuntimeHooks hooks;
    return hooks;
}

float computeHexOriginY(float hexImageWidth) {
    const float halfW = hexImageWidth / 2.0f;
    const float quarterW = hexImageWidth / 4.0f;
    return std::sqrt(halfW * halfW - quarterW * quarterW);
}

} // namespace

TileGroup::RuntimeHooks TileGroup::currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

void TileGroup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

TileGroup::RuntimeHooks TileGroup::getRuntimeHooks() {
    return currentHooks();
}

void TileGroup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

TileGroup::TileGroup(view::TileView* tileView,
                     std::shared_ptr<TileSetStrings> tileSetStringsPtr,
                     float groupSize)
    : tileSetStrings(std::move(tileSetStringsPtr)),
      hexagonImageWidth(groupSize * 1.5f),
      hexagonImageOriginX(hexagonImageWidth / 2.0f),
      hexagonImageOriginY(computeHexOriginY(hexagonImageWidth)),
      hexagonImagePosition(-hexagonImageOriginX / 3.0f, -hexagonImageOriginY / 4.0f),
      tileView_(tileView) {
    initCommon(groupSize);
}

TileGroup::TileGroup(view::TileView* tileView,
                     TileSetStrings& tileSetStringsRef,
                     float groupSize)
    : TileGroup(tileView,
                std::shared_ptr<TileSetStrings>(std::shared_ptr<TileSetStrings>{},
                                                &tileSetStringsRef),
                groupSize) {}

TileGroup::TileGroup(logic::map::tile::Tile& tile,
                     std::shared_ptr<TileSetStrings> tileSetStringsPtr,
                     float groupSize)
    : tileSetStrings(std::move(tileSetStringsPtr)),
      hexagonImageWidth(groupSize * 1.5f),
      hexagonImageOriginX(hexagonImageWidth / 2.0f),
      hexagonImageOriginY(computeHexOriginY(hexagonImageWidth)),
      hexagonImagePosition(-hexagonImageOriginX / 3.0f, -hexagonImageOriginY / 4.0f),
      directTile_(&tile) {
    initCommon(groupSize);
}

TileGroup::TileGroup(logic::map::tile::Tile& tile,
                     TileSetStrings& tileSetStringsRef,
                     float groupSize)
    : TileGroup(tile,
                std::shared_ptr<TileSetStrings>(std::shared_ptr<TileSetStrings>{},
                                                &tileSetStringsRef),
                groupSize) {}

void TileGroup::initCommon(float groupSize) {
    const auto hooks = currentHooks();

    if (tileView_ != nullptr && hooks.tileNeighbors) {
        neighbors_ = hooks.tileNeighbors(*tileView_);
    }

    if (hooks.createLayerTerrain) layerTerrain = hooks.createLayerTerrain(*this, groupSize);
    if (hooks.createLayerFeatures) layerFeatures = hooks.createLayerFeatures(*this, groupSize);
    if (hooks.createLayerBorders) layerBorders = hooks.createLayerBorders(*this, groupSize);
    if (hooks.createLayerMisc) layerMisc = hooks.createLayerMisc(*this, groupSize);
    if (hooks.createLayerResource) layerResource = hooks.createLayerResource(*this, groupSize);
    if (hooks.createLayerImprovement) {
        layerImprovement = hooks.createLayerImprovement(*this, groupSize);
    }
    if (hooks.createLayerYield) layerYield = hooks.createLayerYield(*this, groupSize);
    if (hooks.createLayerOverlay) layerOverlay = hooks.createLayerOverlay(*this, groupSize);
    if (hooks.createLayerUnitArt) layerUnitArt = hooks.createLayerUnitArt(*this, groupSize);
    if (hooks.createLayerUnitFlag) layerUnitFlag = hooks.createLayerUnitFlag(*this, groupSize);
    if (hooks.createLayerCityButton) {
        layerCityButton = hooks.createLayerCityButton(*this, groupSize);
    }

    collectAllLayerBases();

    setSize(groupSize, groupSize);
    const logic::map::HexCoord pos = getTilePosition();
    setName("Tile(" + std::to_string(pos.x) + "," + std::to_string(pos.y) + ")");
    // Cannot be a NonTransformGroup as this causes font-rendered terrain to be upside-down.
    setTransform(false);

    // Layers are registered into TileMapLayer containers in TileGroupMap; they are not
    // scene-graph children of this Group (only this Group itself lives in tileGroupLayer).
    if (layerTerrain) {
        if (hooks.layerTerrainUpdate) {
            hooks.layerTerrainUpdate(*layerTerrain, nullptr);
        } else if (hooks.asBaseTerrain && hooks.layerUpdate) {
            if (auto* base = hooks.asBaseTerrain(layerTerrain.get())) {
                hooks.layerUpdate(*base, nullptr);
            }
        }
    }
}

void TileGroup::collectAllLayerBases() {
    allLayers_.clear();
    const auto hooks = currentHooks();
    auto pushIfPresent = [this](layers::TileLayer* base) {
        if (base != nullptr) allLayers_.push_back(base);
    };
    // Canonical order matching upstream TileGroup.allLayers:
    // Terrain, Features, Borders, Resource, Improvement, Misc, Yield,
    // Overlay, UnitArt, UnitFlag, CityButton.
    if (layerTerrain && hooks.asBaseTerrain) pushIfPresent(hooks.asBaseTerrain(layerTerrain.get()));
    if (layerFeatures && hooks.asBaseFeatures) {
        pushIfPresent(hooks.asBaseFeatures(layerFeatures.get()));
    }
    if (layerBorders && hooks.asBaseBorders) pushIfPresent(hooks.asBaseBorders(layerBorders.get()));
    if (layerResource && hooks.asBaseResource) {
        pushIfPresent(hooks.asBaseResource(layerResource.get()));
    }
    if (layerImprovement && hooks.asBaseImprovement) {
        pushIfPresent(hooks.asBaseImprovement(layerImprovement.get()));
    }
    if (layerMisc && hooks.asBaseMisc) pushIfPresent(hooks.asBaseMisc(layerMisc.get()));
    if (layerYield && hooks.asBaseYield) pushIfPresent(hooks.asBaseYield(layerYield.get()));
    if (layerOverlay && hooks.asBaseOverlay) pushIfPresent(hooks.asBaseOverlay(layerOverlay.get()));
    if (layerUnitArt && hooks.asBaseUnitArt) pushIfPresent(hooks.asBaseUnitArt(layerUnitArt.get()));
    if (layerUnitFlag && hooks.asBaseUnitFlag) {
        pushIfPresent(hooks.asBaseUnitFlag(layerUnitFlag.get()));
    }
    if (layerCityButton && hooks.asBaseCityButton) {
        pushIfPresent(hooks.asBaseCityButton(layerCityButton.get()));
    }
}

logic::map::HexCoord TileGroup::getTilePosition() const {
    if (tileView_ != nullptr) {
        const auto hooks = currentHooks();
        if (hooks.tilePosition) {
            return hooks.tilePosition(*tileView_);
        }
    }
    if (directTile_ != nullptr) {
        return directTile_->position;
    }
    return logic::map::HexCoord::Zero;
}

const logic::map::TileMap* TileGroup::getTileMap() const {
    if (tileView_ != nullptr) {
        const auto hooks = currentHooks();
        if (hooks.tileMap) {
            return hooks.tileMap(*tileView_);
        }
    }
    if (directTile_ != nullptr) {
        return directTile_->tileMap;
    }
    return nullptr;
}

bool TileGroup::isViewable(const view::CivView& viewingCiv) const {
    if (tileView_ == nullptr) return false;
    const auto hooks = currentHooks();
    if (hooks.tileIsForceVisible && hooks.tileIsForceVisible(*tileView_)) {
        return true;
    }
    if (hooks.civCanSeeTile && hooks.civCanSeeTile(viewingCiv, *tileView_)) {
        return true;
    }
    if (hooks.civIsSpectator && hooks.civIsSpectator(viewingCiv)) {
        return true;
    }
    return false;
}

void TileGroup::reset() {
    const auto hooks = currentHooks();
    if (layerTerrain && hooks.layerTerrainReset) hooks.layerTerrainReset(*layerTerrain);
    if (layerBorders && hooks.layerBordersReset) hooks.layerBordersReset(*layerBorders);
    if (layerMisc && hooks.layerMiscReset) hooks.layerMiscReset(*layerMisc);
    if (layerResource && hooks.layerResourceReset) hooks.layerResourceReset(*layerResource);
    if (layerImprovement && hooks.layerImprovementReset) {
        hooks.layerImprovementReset(*layerImprovement);
    }
    if (layerYield && hooks.layerYieldReset) hooks.layerYieldReset(*layerYield);
    if (layerOverlay && hooks.layerOverlayReset) hooks.layerOverlayReset(*layerOverlay);
    if (layerUnitArt && hooks.layerUnitArtReset) hooks.layerUnitArtReset(*layerUnitArt);
    if (layerUnitFlag && hooks.layerUnitFlagReset) hooks.layerUnitFlagReset(*layerUnitFlag);
}

void TileGroup::setAllLayersVisible(bool isVisible) {
    const auto hooks = currentHooks();
    if (!hooks.layerSetVisible) return;
    for (layers::TileLayer* layer : allLayers_) {
        if (layer != nullptr) {
            hooks.layerSetVisible(*layer, isVisible);
        }
    }
}

void TileGroup::update(view::CivView* viewingCiv) {
    const auto hooks = currentHooks();

    if (tileView_ != nullptr) {
        if (viewingCiv == nullptr) {
            if (hooks.tileGetCivView && hooks.tileGetCivView(*tileView_) != nullptr) {
                throw std::runtime_error(
                    "Shouldn't be able to get from civ-view to null-view -"
                    " civ-view is for games, null-view is for map editor and single-tile visualization!");
            }
        } else {
            if (hooks.civGetTileMapView && hooks.tileGetTileMapView && hooks.civGameViewGetTile) {
                const view::TileMapView* newTileMapView = hooks.civGetTileMapView(*viewingCiv);
                if (hooks.tileGetTileMapView(*tileView_) != newTileMapView) {
                    // We switched viewers - e.g. spectator changing who it's spectating as.
                    tileView_ = hooks.civGameViewGetTile(*viewingCiv, *tileView_);
                }
            }
        }
        if (tileView_ != nullptr && hooks.tileNeighbors) {
            neighbors_ = hooks.tileNeighbors(*tileView_);
        }
    }

    if (layerMisc) {
        if (hooks.layerMiscRemoveHexOutline) hooks.layerMiscRemoveHexOutline(*layerMisc);
        if (hooks.layerMiscHideTerrainOverlay) hooks.layerMiscHideTerrainOverlay(*layerMisc);
    }
    if (layerOverlay) {
        if (hooks.layerOverlayHideHighlight) hooks.layerOverlayHideHighlight(*layerOverlay);
        if (hooks.layerOverlayHideCrosshair) hooks.layerOverlayHideCrosshair(*layerOverlay);
        if (hooks.layerOverlayHideGoodCityLocationIndicator) {
            hooks.layerOverlayHideGoodCityLocationIndicator(*layerOverlay);
        }
    }

    // Do not update layers if tile is not explored by viewing player.
    if (viewingCiv != nullptr && tileView_ != nullptr) {
        const bool forceVisible =
            hooks.tileIsForceVisible && hooks.tileIsForceVisible(*tileView_);
        const bool explored =
            hooks.civHasExplored && hooks.civHasExplored(*viewingCiv, *tileView_);
        if (!(forceVisible || explored)) {
            // Layers are about to be hidden/reset, so cached update keys no longer describe state.
            if (hooks.layerInvalidate) {
                for (layers::TileLayer* layer : allLayers_) {
                    if (layer != nullptr) hooks.layerInvalidate(*layer);
                }
            }
            if (neighbors_.empty()) {
                // No explored neighbors - hide all layers.
                setAllLayersVisible(false);
            } else {
                // Has explored neighbors - reveal layers partially.
                setAllLayersVisible(true);
                reset();
                if (layerOverlay && hooks.layerOverlaySetUnexplored) {
                    hooks.layerOverlaySetUnexplored(*layerOverlay, viewingCiv);
                }
            }
            return;
        }
    }

    setAllLayersVisible(true);

    if (hooks.layerUpdate) {
        for (layers::TileLayer* layer : allLayers_) {
            if (layer != nullptr) {
                hooks.layerUpdate(*layer, viewingCiv);
            }
        }
    }
}

void TileGroup::removeWorkedIcon() {
    const auto hooks = currentHooks();
    if (layerMisc && hooks.layerMiscRemoveWorkedIcon) {
        hooks.layerMiscRemoveWorkedIcon(*layerMisc);
    }
}

void TileGroup::addWorkedIcon(std::shared_ptr<gdx::Actor> icon) {
    const auto hooks = currentHooks();
    if (layerMisc && hooks.layerMiscAddWorkedIcon) {
        hooks.layerMiscAddWorkedIcon(*layerMisc, std::move(icon));
    }
}

void TileGroup::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    gdx::Group::draw(batch, parentAlpha);
}

void TileGroup::act(float delta) {
    (void)delta;
}

} // namespace unciv::ui::components::tilegroups
