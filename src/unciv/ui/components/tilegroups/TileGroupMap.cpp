#include "unciv/ui/components/tilegroups/TileGroupMap.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::components::tilegroups {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileGroupMapHooks& hooksSlot() {
    static TileGroupMapHooks hooks;
    return hooks;
}

TileGroupMapHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

} // namespace

void setTileGroupMapHooks(TileGroupMapHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

TileGroupMapHooks getTileGroupMapHooks() {
    return currentHooks();
}

void resetTileGroupMapHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = TileGroupMapHooks{};
}

DefaultTileMapLayerGroup::DefaultTileMapLayerGroup(MapLayerKind kind,
                                                   int initialCapacity,
                                                   bool actable,
                                                   bool touchable)
    : kind_(kind), actable_(actable) {
    setTransform(false);
    setTouchable(touchable ? gdx::Touchable::childrenOnly : gdx::Touchable::disabled);
    if (initialCapacity > 0) {
        tileXPositions_.reserve(static_cast<std::size_t>(initialCapacity));
        tileYPositions_.reserve(static_cast<std::size_t>(initialCapacity));
    }
}

void DefaultTileMapLayerGroup::recordTilePosition(float tileX, float tileY) {
    tileXPositions_.push_back(tileX);
    tileYPositions_.push_back(tileY);
}

void DefaultTileMapLayerGroup::shiftTileXAt(std::size_t index, float dx) {
    if (index < tileXPositions_.size()) {
        tileXPositions_[index] += dx;
    }
}

void DefaultTileMapLayerGroup::act(float delta) {
    if (actable_) {
        gdx::Group::act(delta);
    }
}

TileGroupClickLayer::TileGroupClickLayer(int initialCapacity) {
    (void)initialCapacity;
    setName("TileGroupLayer");
    setTransform(false);
    setTouchable(gdx::Touchable::childrenOnly);
}

void TileGroupClickLayer::act(float delta) {
    (void)delta;
}

void TileGroupClickLayer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    (void)batch;
    (void)parentAlpha;
}

namespace detail {

std::shared_ptr<gdx::Group> makeMapLayerContainer(MapLayerKind kind,
                                                  int capacity,
                                                  bool actable,
                                                  bool touchable) {
    const auto hooks = currentHooks();
    if (hooks.createMapLayer) {
        auto layer = hooks.createMapLayer(kind, capacity, actable, touchable);
        if (layer) return layer;
    }
    return std::make_shared<DefaultTileMapLayerGroup>(kind, capacity, actable, touchable);
}

void registerTileIntoMapLayer(MapLayerKind kind,
                              gdx::Group& mapLayer,
                              TileGroup& group,
                              float tileX,
                              float tileY) {
    const auto hooks = currentHooks();
    if (hooks.attachTileLayer) {
        hooks.attachTileLayer(kind, mapLayer, group, tileX, tileY);
        return;
    }
    if (auto* defLayer = dynamic_cast<DefaultTileMapLayerGroup*>(&mapLayer)) {
        defLayer->recordTilePosition(tileX, tileY);
    }
}

std::size_t mapLayerTileCount(const gdx::Group& mapLayer) {
    const auto hooks = currentHooks();
    if (hooks.getTileLayerCount) {
        return hooks.getTileLayerCount(mapLayer);
    }
    if (const auto* defLayer = dynamic_cast<const DefaultTileMapLayerGroup*>(&mapLayer)) {
        return defLayer->tileCount();
    }
    return 0;
}

float mapLayerTileX(const gdx::Group& mapLayer, std::size_t index) {
    const auto hooks = currentHooks();
    if (hooks.getTileLayerX) {
        return hooks.getTileLayerX(mapLayer, index);
    }
    if (const auto* defLayer = dynamic_cast<const DefaultTileMapLayerGroup*>(&mapLayer)) {
        return defLayer->tileXAt(index);
    }
    return 0.0f;
}

void shiftMapLayerTileX(gdx::Group& mapLayer, std::size_t index, float dx) {
    const auto hooks = currentHooks();
    if (hooks.shiftTileLayerX) {
        hooks.shiftTileLayerX(mapLayer, index, dx);
        return;
    }
    if (auto* defLayer = dynamic_cast<DefaultTileMapLayerGroup*>(&mapLayer)) {
        defLayer->shiftTileXAt(index, dx);
    }
}

float queryZoomableWidth(const widgets::ZoomableScrollPane* pane, const gdx::ScrollPane* scroll) {
    if (scroll != nullptr) return scroll->getWidth();
    if (pane != nullptr) {
        const auto hooks = currentHooks();
        if (hooks.getZoomableWidth) return hooks.getZoomableWidth(*pane);
    }
    return 0.0f;
}

float queryZoomableScrollX(const widgets::ZoomableScrollPane* pane, const gdx::ScrollPane* scroll) {
    if (scroll != nullptr) return scroll->getScrollX();
    if (pane != nullptr) {
        const auto hooks = currentHooks();
        if (hooks.getZoomableScrollX) return hooks.getZoomableScrollX(*pane);
    }
    return 0.0f;
}

} // namespace detail

} // namespace unciv::ui::components::tilegroups
