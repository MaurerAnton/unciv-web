#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/ui/components/NonTransformGroup.hpp"
#include "unciv/ui/images/ClippingImage.hpp"
#include "unciv/ui/screens/worldscreen/minimap/MinimapTile.hpp"

#include <functional>
#include <memory>
#include <vector>

namespace unciv::ui::screens::worldscreen::worldmap {
class WorldMapHolder;
} // namespace unciv::ui::screens::worldscreen::worldmap

namespace unciv::logic::civilization {
class ExploredRegion;
} // namespace unciv::logic::civilization

namespace unciv::ui::screens::worldscreen::minimap {

/**
 * Layer group holding the minimap tile hexagon images.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.minimap.TileLayerGroup` 1:1.
 */
class TileLayerGroup : public components::NonTransformGroup {
public:
    TileLayerGroup() = default;
    ~TileLayerGroup() override = default;

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
};

/**
 * Interactive world minimap widget displaying explored tiles, civilization borders,
 * city circles, and camera viewport indicator(s).
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.minimap.Minimap` 1:1.
 */
class Minimap : public components::NonTransformGroup {
public:
    /**
     * Runtime callbacks decoupling `Minimap` from the not-yet-translated `WorldMapHolder`
     * and `WorldScreen`.
     */
    struct RuntimeHooks {
        /** Mirrors `mapHolder.tileMap`. */
        std::function<logic::map::TileMap*(worldmap::WorldMapHolder& mapHolder)> getTileMap;

        /** Mirrors `mapHolder.worldScreen.stage`. */
        std::function<gdx::Stage*(worldmap::WorldMapHolder& mapHolder)> getWorldScreenStage;

        /** Mirrors `mapHolder.continuousScrollingX`. */
        std::function<bool(const worldmap::WorldMapHolder& mapHolder)> isContinuousScrollingX;

        /** Mirrors `mapHolder.onViewportChangedListener = listener`. */
        std::function<void(
            worldmap::WorldMapHolder& mapHolder,
            std::function<void(float worldWidth,
                               float worldHeight,
                               const gdx::Rectangle& worldViewport)> listener)>
            setOnViewportChangedListener;

        /** Mirrors `mapHolder.setCenterPosition(position)`. */
        std::function<void(worldmap::WorldMapHolder& mapHolder,
                           const logic::map::HexCoord& position)>
            setCenterPosition;
    };

    worldmap::WorldMapHolder& mapHolder;

    Minimap(worldmap::WorldMapHolder& mapHolder,
            int minimapSize,
            logic::civilization::Civilization* civInfo);
    ~Minimap() override;

    /**
     * Returns the closest minimap size for [targetSize] in pixels.
     * If [touchInside], the minimap is kept within [targetSize],
     * otherwise the minimap touches [targetSize] from outside.
     */
    int getClosestMinimapSize(const gdx::Vector2& targetSize, bool touchInside = false) const;

    void update(logic::civilization::Civilization& viewingCiv);

    // For debugging purposes
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    float calcTileSize(const gdx::Vector2& minimapSize) const;
    float calcMinTileSize(int minimapSize) const;
    gdx::Vector2 calcMinimapSize(int minimapSize) const;
    std::vector<std::shared_ptr<images::ClippingImage>> createScrollPositionIndicators() const;
    std::vector<MinimapTile> createMinimapTiles(float tileSize) const;
    void addClickListener();

    /**
     * Transform and set coordinates for the scrollPositionIndicator.
     * Requires `scrollPositionIndicators_` to be `ClippingImage`s to keep the displayed
     * portion of the indicator within the bounds of the minimap.
     */
    void updateScrollPosition(float worldWidth,
                              float worldHeight,
                              const gdx::Rectangle& worldViewport);

    logic::map::TileMap* getTileMap() const;
    gdx::Stage* getWorldScreenStage() const;
    bool isContinuousScrollingX() const;
    void setMapCenterPosition(const logic::map::HexCoord& position);

    logic::civilization::Civilization* civInfo_ = nullptr;
    std::shared_ptr<TileLayerGroup> tileLayer_;
    std::shared_ptr<components::NonTransformGroup> borderLayer_;
    std::shared_ptr<components::NonTransformGroup> cityLayer_;

    std::vector<MinimapTile> minimapTiles_;
    std::vector<std::shared_ptr<images::ClippingImage>> scrollPositionIndicators_;

    float tileSize_ = 0.0f;
    float tileMapWidth_ = 0.0f;
    float tileMapHeight_ = 0.0f;

    // Don't use AI exploredRegion in case some glitch passes us an AI civInfo
    logic::civilization::ExploredRegion* exploredRegion_ = nullptr;

    std::shared_ptr<bool> aliveToken_;
};

} // namespace unciv::ui::screens::worldscreen::minimap
