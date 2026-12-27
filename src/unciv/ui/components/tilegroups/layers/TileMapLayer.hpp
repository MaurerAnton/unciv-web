#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayer.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerBorders.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerCityButton.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerFeatures.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerMisc.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerOverlay.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerTerrain.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerUnitFlag.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerUnitSprite.hpp"

#include <cstddef>
#include <type_traits>
#include <vector>

namespace unciv::ui::components::tilegroups::layers {

/**
 * Type-erased non-template base for [TileMapLayer] so [TileLayer] and [TileGroupMap]
 * can hold a `TileMapLayerBase*` (mirroring Kotlin `TileMapLayer<*>`) and iterate
 * layer slots polymorphically without template instantiation overhead.
 */
class TileMapLayerBase : public gdx::Group {
public:
    TileMapLayerBase(int initialCapacity, bool actable = false, bool touchable = false);
    ~TileMapLayerBase() override = default;

    /** Number of registered [TileLayer] slots in this map layer container. */
    virtual std::size_t tileLayerCount() const noexcept = 0;

    /** Type-erased access to the registered [TileLayer] at [index]. */
    virtual TileLayer* tileLayerAt(std::size_t index) noexcept = 0;
    virtual const TileLayer* tileLayerAt(std::size_t index) const noexcept = 0;

    /** Returns the first registered [TileLayer], or `nullptr` if empty. */
    TileLayer* firstTileLayerOrNull() noexcept {
        return tileLayerCount() > 0U ? tileLayerAt(0U) : nullptr;
    }
    const TileLayer* firstTileLayerOrNull() const noexcept {
        return tileLayerCount() > 0U ? tileLayerAt(0U) : nullptr;
    }

    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
    gdx::Actor* hit(float x, float y, bool touchable) override;

protected:
    bool actable_ = false;
};

/**
 * Container holding all [TileLayer] instances of one subtype across the whole map,
 * forming a single rendering/interaction layer in `TileGroupMap`.
 *
 * Keeping each layer type in its own Group lets `TileGroupMap` short-circuit [hit]
 * and [act] at the layer boundary instead of iterating every tile actor:
 * non-interactive layers have `touchable = Touchable::disabled` so [hit] returns null
 * without recursing into N children; [act] is suppressed unless [actable] is true.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileMapLayer<T : TileLayer>` 1:1.
 */
template <typename T>
class TileMapLayer : public TileMapLayerBase {
public:
    static_assert(std::is_base_of_v<TileLayer, T>,
                  "TileMapLayer<T> requires T to derive from TileLayer");

    /** Mirrors `val tileLayers = ArrayList<T>(initialCapacity)`. */
    std::vector<T*> tileLayers;

    explicit TileMapLayer(int initialCapacity,
                          bool actable = false,
                          bool touchable = false)
        : TileMapLayerBase(initialCapacity, actable, touchable) {
        if (initialCapacity > 0) {
            tileLayers.reserve(static_cast<std::size_t>(initialCapacity));
        }
    }

    ~TileMapLayer() override = default;

    /** Register a tile-layer and flush its buffered images into this Group. */
    void add(T& layer, float tileX, float tileY) {
        tileLayers.push_back(&layer);
        layer.attachTo(*this, tileX, tileY);
    }

    /** Pointer convenience overload for registering a tile-layer. */
    void add(T* layer, float tileX, float tileY) {
        if (layer != nullptr) {
            add(*layer, tileX, tileY);
        }
    }

    std::size_t tileLayerCount() const noexcept override {
        return tileLayers.size();
    }

    TileLayer* tileLayerAt(std::size_t index) noexcept override {
        return index < tileLayers.size() ? static_cast<TileLayer*>(tileLayers[index]) : nullptr;
    }

    const TileLayer* tileLayerAt(std::size_t index) const noexcept override {
        return index < tileLayers.size() ? static_cast<const TileLayer*>(tileLayers[index]) : nullptr;
    }

    void act(float delta) override {
        TileMapLayerBase::act(delta);
    }

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override {
        TileMapLayerBase::draw(batch, parentAlpha);
    }

    gdx::Actor* hit(float x, float y, bool touchable) override {
        return TileMapLayerBase::hit(x, y, touchable);
    }
};

// Individual inheritors for perf data only (mirroring TileMapLayer.kt 1:1)

class TerrainMapLayer : public TileMapLayer<TileLayerTerrain> {
public:
    explicit TerrainMapLayer(int initialCapacity,
                             bool actable = false,
                             bool touchable = false);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

class FeaturesMapLayer : public TileMapLayer<TileLayerFeatures> {
public:
    explicit FeaturesMapLayer(int initialCapacity,
                              bool actable = false,
                              bool touchable = false);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

class BordersMapLayer : public TileMapLayer<TileLayerBorders> {
public:
    explicit BordersMapLayer(int initialCapacity,
                             bool actable = false,
                             bool touchable = false);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

class ResourceMapLayer : public TileMapLayer<TileLayerResource> {
public:
    explicit ResourceMapLayer(int initialCapacity,
                              bool actable = false,
                              bool touchable = false);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

class ImprovementMapLayer : public TileMapLayer<TileLayerImprovement> {
public:
    explicit ImprovementMapLayer(int initialCapacity,
                                 bool actable = false,
                                 bool touchable = false);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

class MiscMapLayer : public TileMapLayer<TileLayerMisc> {
public:
    explicit MiscMapLayer(int initialCapacity,
                          bool actable = false,
                          bool touchable = false);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

class YieldMapLayer : public TileMapLayer<TileLayerYield> {
public:
    explicit YieldMapLayer(int initialCapacity,
                           bool actable = false,
                           bool touchable = false);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

class UnitSpriteMapLayer : public TileMapLayer<TileLayerUnitSprite> {
public:
    explicit UnitSpriteMapLayer(int initialCapacity,
                                bool actable = false,
                                bool touchable = false);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

class OverlayMapLayer : public TileMapLayer<TileLayerOverlay> {
public:
    explicit OverlayMapLayer(int initialCapacity,
                             bool actable = false,
                             bool touchable = false);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

class UnitFlagMapLayer : public TileMapLayer<TileLayerUnitFlag> {
public:
    explicit UnitFlagMapLayer(int initialCapacity,
                              bool actable = false,
                              bool touchable = false);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

class CityButtonMapLayer : public TileMapLayer<TileLayerCityButton> {
public:
    explicit CityButtonMapLayer(int initialCapacity,
                                bool actable = false,
                                bool touchable = false);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

} // namespace unciv::ui::components::tilegroups::layers
