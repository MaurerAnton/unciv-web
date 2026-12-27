#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace unciv::ui::screens::victoryscreen {

/**
 * Self-contained tile representation used by [IndependentMiniMap] and [ReplayMap].
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.minimap.MinimapTile` 1:1.
 */
class MinimapTileEntry {
public:
    /** Group of actors to remove and add when a tile's borders or city circle change. */
    class ActorChange {
    public:
        std::vector<std::shared_ptr<gdx::Actor>> removed;
        std::vector<std::shared_ptr<gdx::Actor>> added;

        ActorChange() = default;
        ActorChange(std::vector<std::shared_ptr<gdx::Actor>> removedActors,
                    std::vector<std::shared_ptr<gdx::Actor>> addedActors)
            : removed(std::move(removedActors)), added(std::move(addedActors)) {}

        void updateActorsIn(gdx::Group& group) const;
    };

    logic::map::tile::Tile& tile;
    std::shared_ptr<gdx::Image> image;
    logic::civilization::Civilization* owningCiv = nullptr;

    MinimapTileEntry(logic::map::tile::Tile& tileRef, float tileSize);

    bool isUnrevealed() const;

    void updateColor(bool isTileUnrevealed, std::optional<int> turn = std::nullopt);
    ActorChange updateBorders(std::optional<int> turn = std::nullopt);
    ActorChange updateCityCircle(std::optional<int> turn = std::nullopt);

    static logic::civilization::Civilization* getOwningCivFromHistory(
        logic::map::tile::Tile& tile, int turn);

private:
    std::shared_ptr<gdx::Actor> cityCircleImage_;
    gdx::OrderedMap<logic::map::tile::Tile*, std::shared_ptr<gdx::Image>> neighborToBorderImage_;
};

/**
 * Base for a MiniMap not intertwined with a WorldScreen.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.IndependentMiniMap` 1:1.
 */
class IndependentMiniMap : public gdx::Group {
public:
    explicit IndependentMiniMap(logic::map::TileMap& tileMap);
    ~IndependentMiniMap() override = default;

    logic::map::TileMap& tileMap;

protected:
    std::vector<MinimapTileEntry> minimapTiles;

    /** Call this in the init of derived classes (needs to be deferred so virtual overrides work). */
    virtual void deferredInit(float maxWidth, float maxHeight);

    /** Calculates a tile radius in screen coordinates not exceeding (`maxWidth`, `maxHeight`). */
    virtual float calcTileSize(float maxWidth, float maxHeight) = 0;

    /** Controls which tiles are included. */
    virtual bool includeTileFilter(logic::map::tile::Tile& tile);

private:
    std::vector<MinimapTileEntry> createReplayMap(float tileSize);
};

/**
 * A minimap with no WorldScreen dependencies, always showing the entire map.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.LoadMapPreview` 1:1.
 */
class LoadMapPreview : public IndependentMiniMap {
public:
    LoadMapPreview(logic::map::TileMap& tileMap, float maxWidth, float maxHeight);
    ~LoadMapPreview() override = default;

protected:
    float calcTileSize(float maxWidth, float maxHeight) override;
};

/**
 * A minimap with no WorldScreen dependencies, with the ability to show historical states.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.ReplayMap` 1:1.
 */
class ReplayMap : public IndependentMiniMap {
public:
    ReplayMap(logic::map::TileMap& tileMap,
              logic::civilization::Civilization& viewingCiv,
              float maxWidth,
              float maxHeight);
    ~ReplayMap() override = default;

    logic::civilization::Civilization& viewingCiv;

    void update(int turn);

protected:
    float calcTileSize(float maxWidth, float maxHeight) override;
    bool includeTileFilter(logic::map::tile::Tile& tile) override;
};

} // namespace unciv::ui::screens::victoryscreen
