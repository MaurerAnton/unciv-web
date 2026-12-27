#pragma once

#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::ui::components::widgets {
class ZoomableScrollPane;
} // namespace unciv::ui::components::widgets

namespace unciv::ui::components::tilegroups {

/** Identifies each of the 11 typed `TileMapLayer` containers managed by `TileGroupMap`. */
enum class MapLayerKind {
    Terrain,
    Features,
    Borders,
    Resource,
    Improvement,
    Misc,
    Yield,
    UnitSprite,
    Overlay,
    UnitFlag,
    CityButton
};

/**
 * Runtime hooks connecting `TileGroupMap` to concrete `TileMapLayer` subclasses
 * and `ZoomableScrollPane` translated in other batches.
 */
struct TileGroupMapHooks {
    /** Creates the concrete `TileMapLayer` subclass for [kind] as a `gdx::Group`. */
    std::function<std::shared_ptr<gdx::Group>(MapLayerKind kind,
                                              int initialCapacity,
                                              bool actable,
                                              bool touchable)>
        createMapLayer;

    /** Registers [group]'s layer for [kind] into [mapLayer] at `(tileX, tileY)`. */
    std::function<void(MapLayerKind kind,
                       gdx::Group& mapLayer,
                       TileGroup& group,
                       float tileX,
                       float tileY)>
        attachTileLayer;

    /** Returns the number of tile layers registered inside [mapLayer]. */
    std::function<std::size_t(const gdx::Group& mapLayer)> getTileLayerCount;

    /** Returns `tileX` of the `index`-th tile layer in [mapLayer]. */
    std::function<float(const gdx::Group& mapLayer, std::size_t index)> getTileLayerX;

    /** Shifts `tileX` and every actor owned by the `index`-th tile layer in [mapLayer] by [dx]. */
    std::function<void(gdx::Group& mapLayer, std::size_t index, float dx)> shiftTileLayerX;

    /** Accessors for a forward-declared `ZoomableScrollPane*` when not passed as `gdx::ScrollPane*`. */
    std::function<float(const widgets::ZoomableScrollPane&)> getZoomableWidth;
    std::function<float(const widgets::ZoomableScrollPane&)> getZoomableScrollX;
};

void setTileGroupMapHooks(TileGroupMapHooks hooks);
TileGroupMapHooks getTileGroupMapHooks();
void resetTileGroupMapHooks();

/**
 * Default container `gdx::Group` used by `TileGroupMap` when external `TileMapLayer` hooks
 * are not registered. Mirrors `TileMapLayer` actable/touchable flags and tracks per-tile X
 * coordinates for world-wrap repositioning.
 */
class DefaultTileMapLayerGroup : public gdx::Group {
public:
    DefaultTileMapLayerGroup(MapLayerKind kind,
                             int initialCapacity,
                             bool actable = false,
                             bool touchable = false);

    MapLayerKind kind() const noexcept { return kind_; }
    void recordTilePosition(float tileX, float tileY);
    std::size_t tileCount() const noexcept { return tileXPositions_.size(); }
    float tileXAt(std::size_t index) const noexcept { return tileXPositions_[index]; }
    void shiftTileXAt(std::size_t index, float dx);

    void act(float delta) override;

private:
    MapLayerKind kind_;
    bool actable_ = false;
    std::vector<float> tileXPositions_;
    std::vector<float> tileYPositions_;
};

/** Click-target group holding `TileGroup` instances; performs no `act` or `draw`. */
class TileGroupClickLayer : public gdx::Group {
public:
    explicit TileGroupClickLayer(int initialCapacity);
    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

namespace detail {
std::shared_ptr<gdx::Group> makeMapLayerContainer(MapLayerKind kind,
                                                  int capacity,
                                                  bool actable,
                                                  bool touchable);
void registerTileIntoMapLayer(MapLayerKind kind,
                              gdx::Group& mapLayer,
                              TileGroup& group,
                              float tileX,
                              float tileY);
std::size_t mapLayerTileCount(const gdx::Group& mapLayer);
float mapLayerTileX(const gdx::Group& mapLayer, std::size_t index);
void shiftMapLayerTileX(gdx::Group& mapLayer, std::size_t index, float dx);
float queryZoomableWidth(const widgets::ZoomableScrollPane* pane, const gdx::ScrollPane* scroll);
float queryZoomableScrollX(const widgets::ZoomableScrollPane* pane, const gdx::ScrollPane* scroll);
} // namespace detail

/** Non-template polymorphic base for `TileGroupMap<T>` (mirrors Kotlin `TileGroupMap<*>`). */
class TileGroupMapBase : public gdx::Group {
public:
    ~TileGroupMapBase() override = default;
};

/**
 * A (potentially partial) map view organizing a collection of [TileGroup]s into
 * render-ordered layer containers with viewport culling and optional horizontal world-wrap.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.TileGroupMap<T : TileGroup> : Group` 1:1.
 */
template <typename T = TileGroup>
    requires std::derived_from<T, TileGroup>
class TileGroupMap : public TileGroupMapBase {
public:
    /** Vertical size of a hex in world coordinates (distance between opposing horizontal edges). */
    static constexpr float groupSize = 50.0f;

    /** Length of the diagonal of a hex (`groupSize * sqrt(4/3)`). */
    static constexpr float groupSizeDiagonal = groupSize * 1.1547005f;

    /** Horizontal displacement per hex column. */
    static constexpr float groupHorizontalAdvance = groupSizeDiagonal * 3.0f / 4.0f;

    /** Whether `act()` should propagate to children. */
    bool shouldAct = true;

    /** Whether `hit()` should propagate to children. */
    bool shouldHit = true;

    const bool worldWrap = false;

    TileGroupMap(gdx::ScrollPane* mapHolder,
                 const std::vector<std::shared_ptr<T>>& tileGroups,
                 bool worldWrapFlag = false,
                 const std::unordered_set<const T*>* tileGroupsToUnwrap = nullptr)
        : worldWrap(worldWrapFlag), scrollPaneHolder_(mapHolder) {
        initialize(tileGroups, tileGroupsToUnwrap);
    }

    TileGroupMap(widgets::ZoomableScrollPane* mapHolder,
                 const std::vector<std::shared_ptr<T>>& tileGroups,
                 bool worldWrapFlag = false,
                 const std::unordered_set<const T*>* tileGroupsToUnwrap = nullptr)
        : worldWrap(worldWrapFlag), zoomableHolder_(mapHolder) {
        initialize(tileGroups, tileGroupsToUnwrap);
    }

    ~TileGroupMap() override = default;

    gdx::ScrollPane* getScrollPaneHolder() const noexcept { return scrollPaneHolder_; }
    widgets::ZoomableScrollPane* getZoomableHolder() const noexcept { return zoomableHolder_; }
    const std::vector<std::shared_ptr<T>>& getSortedTileGroups() const noexcept {
        return sortedTileGroups_;
    }

    /** Returns the positional coordinates of the TileGroupMap center for [stageCoords]. */
    gdx::Vector2 getPositionalVector(const gdx::Vector2& stageCoords) const {
        const float trueGroupSize = 0.8f * groupSize;
        return gdx::Vector2(bottomX_, bottomY_)
            .add(stageCoords)
            .sub(groupSize / 2.0f, groupSize / 2.0f)
            .scl(1.0f / trueGroupSize);
    }

    void act(float delta) override {
        if (shouldAct) {
            gdx::Group::act(delta);
        }
    }

    gdx::Actor* hit(float x, float y, bool touchable) override {
        if (shouldHit) {
            return gdx::Group::hit(x, y, touchable);
        }
        return nullptr;
    }

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override {
        // Propagate viewport culling area into each layer container.
        if (cullingArea_.has_value()) {
            const gdx::Rectangle& ca = *cullingArea_;
            const float expand = groupSize * 1.5f;
            expandedCullingArea_.set(ca.x - expand, ca.y - expand,
                                     ca.width + expand * 2.0f, ca.height + expand * 2.0f);
            for (const auto& entry : allMapLayers_) {
                if (!entry.group) continue;
                const gdx::Rectangle& culling =
                    entry.needsExpandedCulling ? expandedCullingArea_ : ca;
                entry.group->setCullingArea(culling);
            }
        }

        if (worldWrap) {
            const float holderWidth =
                detail::queryZoomableWidth(zoomableHolder_, scrollPaneHolder_);
            const float holderScrollX =
                detail::queryZoomableScrollX(zoomableHolder_, scrollPaneHolder_);

            // Prevent flickering when zoomed out so you can see entire map.
            const float visibleMapWidth =
                (holderWidth > maxVisibleMapWidth_) ? maxVisibleMapWidth_ : holderWidth;

            // Where are viewport boundaries?
            const float rightSide = holderScrollX + visibleMapWidth / 2.0f;
            const float leftSide = holderScrollX - visibleMapWidth / 2.0f;

            // Have we looked beyond map?
            const float diffRight = rightSide - drawTopX_;
            const float diffLeft = leftSide - drawBottomX_;

            const bool beyondRight = diffRight >= 0.0f;
            const bool beyondLeft = diffLeft <= 0.0f;

            if (beyondRight || beyondLeft) {
                float newBottomX = (std::numeric_limits<float>::max)();
                float newTopX = -(std::numeric_limits<float>::max)();

                // First TileMapLayer (Terrain) serves as the reference layer.
                gdx::Group* referenceMapLayer = nullptr;
                for (const auto& entry : allMapLayers_) {
                    if (entry.isTileMapLayer && entry.group) {
                        referenceMapLayer = entry.group.get();
                        break;
                    }
                }

                if (referenceMapLayer != nullptr) {
                    const std::size_t count = detail::mapLayerTileCount(*referenceMapLayer);
                    for (std::size_t i = 0; i < count; ++i) {
                        const float refTileX = detail::mapLayerTileX(*referenceMapLayer, i);
                        bool shouldMove = false;
                        if (beyondRight) {
                            shouldMove = (refTileX - drawBottomX_ <= diffRight);
                        } else if (beyondLeft) {
                            shouldMove = (refTileX + groupSize + 4.0f >= drawTopX_ + diffLeft);
                        }

                        if (shouldMove) {
                            const float dx = beyondRight ? width_ : -width_;
                            for (const auto& entry : allMapLayers_) {
                                if (!entry.isTileMapLayer || !entry.group) continue;
                                detail::shiftMapLayerTileX(*entry.group, i, dx);
                            }
                            if (i < sortedTileGroups_.size() && sortedTileGroups_[i]) {
                                sortedTileGroups_[i]->setX(sortedTileGroups_[i]->getX() + dx);
                            }
                        }
                        const float updatedTileX = detail::mapLayerTileX(*referenceMapLayer, i);
                        newBottomX = std::min(newBottomX, updatedTileX);
                        newTopX = std::max(newTopX, updatedTileX + groupSize + 4.0f);
                    }
                }

                // Also reposition any actors added directly to this group (e.g. transient overlays).
                for (const auto& child : children_) {
                    if (!child || mapLayerPtrSet_.count(child.get()) > 0) continue;
                    if (beyondRight) {
                        if (child->getX() - drawBottomX_ <= diffRight) {
                            child->setX(child->getX() + width_);
                        }
                    } else if (beyondLeft) {
                        if (child->getX() + groupSize + 4.0f >= drawTopX_ + diffLeft) {
                            child->setX(child->getX() - width_);
                        }
                    }
                }

                drawBottomX_ = newBottomX;
                drawTopX_ = newTopX;
            }
        }

        gdx::Group::draw(batch, parentAlpha);
    }

private:
    struct LayerEntry {
        std::shared_ptr<gdx::Group> group;
        bool isTileMapLayer = true;
        bool needsExpandedCulling = false;
    };

    void initialize(const std::vector<std::shared_ptr<T>>& tileGroups,
                    const std::unordered_set<const T*>* tileGroupsToUnwrap) {
        topX_ = -(std::numeric_limits<float>::max)();
        topY_ = -(std::numeric_limits<float>::max)();
        bottomX_ = (std::numeric_limits<float>::max)();
        bottomY_ = (std::numeric_limits<float>::max)();

        for (const auto& tileGroup : tileGroups) {
            if (!tileGroup) continue;
            logic::map::HexCoord hexPos = tileGroup->getTilePosition();
            if (tileGroupsToUnwrap != nullptr &&
                tileGroupsToUnwrap->count(tileGroup.get()) > 0) {
                if (const auto* tileMap = tileGroup->getTileMap()) {
                    hexPos = tileMap->getUnwrappedPosition(hexPos);
                }
            }
            const gdx::Vector2 positionalVector = logic::map::HexMath::hex2WorldCoords(hexPos);

            tileGroup->setPosition(positionalVector.x * 0.8f * groupSize,
                                   positionalVector.y * 0.8f * groupSize);

            if (worldWrap) {
                topX_ = std::max(topX_, tileGroup->getX() + groupSize * 1.2f);
            } else {
                topX_ = std::max(topX_, tileGroup->getX() + groupSize + 4.0f);
            }
            topY_ = std::max(topY_, tileGroup->getY() + groupSize);
            bottomX_ = std::min(bottomX_, tileGroup->getX());
            bottomY_ = std::min(bottomY_, tileGroup->getY());
        }

        if (tileGroups.empty()) {
            topX_ = 0.0f;
            topY_ = 0.0f;
            bottomX_ = 0.0f;
            bottomY_ = 0.0f;
        }

        for (const auto& group : tileGroups) {
            if (!group) continue;
            group->moveBy(-bottomX_, -bottomY_);
        }

        drawTopX_ = topX_ - bottomX_;
        drawBottomX_ = 0.0f;

        const int numberOfTileGroups = static_cast<int>(tileGroups.size());

        auto terrainMapLayer =
            detail::makeMapLayerContainer(MapLayerKind::Terrain, numberOfTileGroups, false, false);
        auto featureMapLayer =
            detail::makeMapLayerContainer(MapLayerKind::Features, numberOfTileGroups, false, false);
        auto borderMapLayer =
            detail::makeMapLayerContainer(MapLayerKind::Borders, numberOfTileGroups, false, false);
        auto resourceMapLayer =
            detail::makeMapLayerContainer(MapLayerKind::Resource, numberOfTileGroups, false, false);
        auto improvementMapLayer = detail::makeMapLayerContainer(
            MapLayerKind::Improvement, numberOfTileGroups, false, false);
        // TileLayerMisc.workedIcon may receive touches, so the container must forward them.
        auto miscMapLayer =
            detail::makeMapLayerContainer(MapLayerKind::Misc, numberOfTileGroups, false, true);
        auto yieldMapLayer =
            detail::makeMapLayerContainer(MapLayerKind::Yield, numberOfTileGroups, false, false);
        auto unitSpriteMapLayer = detail::makeMapLayerContainer(
            MapLayerKind::UnitSprite, numberOfTileGroups, false, false);
        auto overlayMapLayer =
            detail::makeMapLayerContainer(MapLayerKind::Overlay, numberOfTileGroups, false, false);
        auto tileGroupLayer = std::make_shared<TileGroupClickLayer>(numberOfTileGroups);
        // Requires actable=true because UnitIconGroup.selectUnit() adds a repeating action.
        auto unitFlagMapLayer =
            detail::makeMapLayerContainer(MapLayerKind::UnitFlag, numberOfTileGroups, true, false);
        // CityButton wrapper Groups are Touchable.childrenOnly and move up/down on click.
        auto cityButtonMapLayer =
            detail::makeMapLayerContainer(MapLayerKind::CityButton, numberOfTileGroups, true, true);

        // Group by (x + y) and sort buckets descending to match upstream rendering depth order.
        std::map<int, std::vector<std::shared_ptr<T>>, std::greater<int>> grouped;
        for (const auto& group : tileGroups) {
            if (!group) continue;
            const logic::map::HexCoord pos = group->getTilePosition();
            grouped[pos.x + pos.y].push_back(group);
        }

        sortedTileGroups_.clear();
        sortedTileGroups_.reserve(tileGroups.size());
        for (auto& [key, bucket] : grouped) {
            (void)key;
            for (auto& group : bucket) {
                sortedTileGroups_.push_back(std::move(group));
            }
        }

        for (const auto& group : sortedTileGroups_) {
            const float gx = group->getX();
            const float gy = group->getY();
            detail::registerTileIntoMapLayer(MapLayerKind::Terrain, *terrainMapLayer, *group, gx, gy);
            detail::registerTileIntoMapLayer(MapLayerKind::Features, *featureMapLayer, *group, gx, gy);
            detail::registerTileIntoMapLayer(MapLayerKind::Borders, *borderMapLayer, *group, gx, gy);
            detail::registerTileIntoMapLayer(MapLayerKind::Resource, *resourceMapLayer, *group, gx, gy);
            detail::registerTileIntoMapLayer(
                MapLayerKind::Improvement, *improvementMapLayer, *group, gx, gy);
            detail::registerTileIntoMapLayer(MapLayerKind::Misc, *miscMapLayer, *group, gx, gy);
            detail::registerTileIntoMapLayer(MapLayerKind::Yield, *yieldMapLayer, *group, gx, gy);
            detail::registerTileIntoMapLayer(
                MapLayerKind::UnitSprite, *unitSpriteMapLayer, *group, gx, gy);
            detail::registerTileIntoMapLayer(MapLayerKind::Overlay, *overlayMapLayer, *group, gx, gy);
            detail::registerTileIntoMapLayer(MapLayerKind::UnitFlag, *unitFlagMapLayer, *group, gx, gy);
            detail::registerTileIntoMapLayer(
                MapLayerKind::CityButton, *cityButtonMapLayer, *group, gx, gy);
        }

        for (const auto& group : tileGroups) {
            if (group) tileGroupLayer->addActor(group);
        }

        allMapLayers_ = {
            {terrainMapLayer, true, false},
            {featureMapLayer, true, false},
            {borderMapLayer, true, true},
            {resourceMapLayer, true, false},
            {improvementMapLayer, true, false},
            // TileGroups for click detection; kept below miscMapLayer so miscMapLayer is
            // hit-tested first (city-screen workedIcon clicks).
            {tileGroupLayer, false, false},
            {miscMapLayer, true, false},
            {yieldMapLayer, true, false},
            {unitSpriteMapLayer, true, false},
            {overlayMapLayer, true, false},
            {unitFlagMapLayer, true, false},
            {cityButtonMapLayer, true, true}
        };

        mapLayerPtrSet_.clear();
        for (const auto& entry : allMapLayers_) {
            if (entry.group) {
                mapLayerPtrSet_.insert(entry.group.get());
                addActor(entry.group);
            }
        }

        const float mapWidth = topX_ - bottomX_;
        const float mapHeight = topY_ - bottomY_;

        for (const auto& entry : allMapLayers_) {
            if (entry.group) {
                entry.group->setSize(mapWidth, mapHeight);
            }
        }

        setSize(mapWidth, mapHeight);
        setCullingArea(gdx::Rectangle(0.0f, 0.0f, mapWidth, mapHeight));
        maxVisibleMapWidth_ = mapWidth - groupSize * 1.5f;
    }

    gdx::ScrollPane* scrollPaneHolder_ = nullptr;
    widgets::ZoomableScrollPane* zoomableHolder_ = nullptr;

    float topX_ = -(std::numeric_limits<float>::max)();
    float topY_ = -(std::numeric_limits<float>::max)();
    float bottomX_ = (std::numeric_limits<float>::max)();
    float bottomY_ = (std::numeric_limits<float>::max)();

    float drawTopX_ = 0.0f;
    float drawBottomX_ = 0.0f;
    float maxVisibleMapWidth_ = 0.0f;

    std::vector<LayerEntry> allMapLayers_;
    std::unordered_set<const gdx::Actor*> mapLayerPtrSet_;
    gdx::Rectangle expandedCullingArea_;
    std::vector<std::shared_ptr<T>> sortedTileGroups_;
};

} // namespace unciv::ui::components::tilegroups
