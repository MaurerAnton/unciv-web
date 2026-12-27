#include "unciv/ui/components/tilegroups/layers/TileMapLayer.hpp"

#include "unciv/ui/components/tilegroups/layers/TileLayerBorders.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerCityButton.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerFeatures.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerMisc.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerOverlay.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerTerrain.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerUnitFlag.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerUnitSprite.hpp"

namespace unciv::ui::components::tilegroups::layers {

TileMapLayerBase::TileMapLayerBase(int initialCapacity, bool actable, bool touchable)
    : actable_(actable) {
    setTransform(false);
    setTouchable(touchable ? gdx::Touchable::childrenOnly : gdx::Touchable::disabled);
    if (initialCapacity > 0) {
        // Rough estimate: ~2 images/tile on average.
        children_.reserve(static_cast<std::size_t>(initialCapacity) * 2U);
    }
}

void TileMapLayerBase::act(float delta) {
    if (actable_) {
        gdx::Group::act(delta);
    }
}

void TileMapLayerBase::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    gdx::Group::draw(batch, parentAlpha);
}

gdx::Actor* TileMapLayerBase::hit(float x, float y, bool touchable) {
    return gdx::Group::hit(x, y, touchable);
}

TerrainMapLayer::TerrainMapLayer(int initialCapacity, bool actable, bool touchable)
    : TileMapLayer<TileLayerTerrain>(initialCapacity, actable, touchable) {}

void TerrainMapLayer::act(float delta) {
    TileMapLayer<TileLayerTerrain>::act(delta);
}

void TerrainMapLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    TileMapLayer<TileLayerTerrain>::draw(batch, parentAlpha);
}

FeaturesMapLayer::FeaturesMapLayer(int initialCapacity, bool actable, bool touchable)
    : TileMapLayer<TileLayerFeatures>(initialCapacity, actable, touchable) {}

void FeaturesMapLayer::act(float delta) {
    TileMapLayer<TileLayerFeatures>::act(delta);
}

void FeaturesMapLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    TileMapLayer<TileLayerFeatures>::draw(batch, parentAlpha);
}

BordersMapLayer::BordersMapLayer(int initialCapacity, bool actable, bool touchable)
    : TileMapLayer<TileLayerBorders>(initialCapacity, actable, touchable) {}

void BordersMapLayer::act(float delta) {
    TileMapLayer<TileLayerBorders>::act(delta);
}

void BordersMapLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    TileMapLayer<TileLayerBorders>::draw(batch, parentAlpha);
}

ResourceMapLayer::ResourceMapLayer(int initialCapacity, bool actable, bool touchable)
    : TileMapLayer<TileLayerResource>(initialCapacity, actable, touchable) {}

void ResourceMapLayer::act(float delta) {
    TileMapLayer<TileLayerResource>::act(delta);
}

void ResourceMapLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    TileMapLayer<TileLayerResource>::draw(batch, parentAlpha);
}

ImprovementMapLayer::ImprovementMapLayer(int initialCapacity, bool actable, bool touchable)
    : TileMapLayer<TileLayerImprovement>(initialCapacity, actable, touchable) {}

void ImprovementMapLayer::act(float delta) {
    TileMapLayer<TileLayerImprovement>::act(delta);
}

void ImprovementMapLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    TileMapLayer<TileLayerImprovement>::draw(batch, parentAlpha);
}

MiscMapLayer::MiscMapLayer(int initialCapacity, bool actable, bool touchable)
    : TileMapLayer<TileLayerMisc>(initialCapacity, actable, touchable) {}

void MiscMapLayer::act(float delta) {
    TileMapLayer<TileLayerMisc>::act(delta);
}

void MiscMapLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    TileMapLayer<TileLayerMisc>::draw(batch, parentAlpha);
}

YieldMapLayer::YieldMapLayer(int initialCapacity, bool actable, bool touchable)
    : TileMapLayer<TileLayerYield>(initialCapacity, actable, touchable) {}

void YieldMapLayer::act(float delta) {
    TileMapLayer<TileLayerYield>::act(delta);
}

void YieldMapLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    TileMapLayer<TileLayerYield>::draw(batch, parentAlpha);
}

UnitSpriteMapLayer::UnitSpriteMapLayer(int initialCapacity, bool actable, bool touchable)
    : TileMapLayer<TileLayerUnitSprite>(initialCapacity, actable, touchable) {}

void UnitSpriteMapLayer::act(float delta) {
    TileMapLayer<TileLayerUnitSprite>::act(delta);
}

void UnitSpriteMapLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    TileMapLayer<TileLayerUnitSprite>::draw(batch, parentAlpha);
}

OverlayMapLayer::OverlayMapLayer(int initialCapacity, bool actable, bool touchable)
    : TileMapLayer<TileLayerOverlay>(initialCapacity, actable, touchable) {}

void OverlayMapLayer::act(float delta) {
    TileMapLayer<TileLayerOverlay>::act(delta);
}

void OverlayMapLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    TileMapLayer<TileLayerOverlay>::draw(batch, parentAlpha);
}

UnitFlagMapLayer::UnitFlagMapLayer(int initialCapacity, bool actable, bool touchable)
    : TileMapLayer<TileLayerUnitFlag>(initialCapacity, actable, touchable) {}

void UnitFlagMapLayer::act(float delta) {
    TileMapLayer<TileLayerUnitFlag>::act(delta);
}

void UnitFlagMapLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    TileMapLayer<TileLayerUnitFlag>::draw(batch, parentAlpha);
}

CityButtonMapLayer::CityButtonMapLayer(int initialCapacity, bool actable, bool touchable)
    : TileMapLayer<TileLayerCityButton>(initialCapacity, actable, touchable) {}

void CityButtonMapLayer::act(float delta) {
    TileMapLayer<TileLayerCityButton>::act(delta);
}

void CityButtonMapLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    TileMapLayer<TileLayerCityButton>::draw(batch, parentAlpha);
}

} // namespace unciv::ui::components::tilegroups::layers
