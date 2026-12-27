#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/widgets/IconCircleGroup.hpp"

#include <memory>
#include <optional>

namespace unciv::ui::screens::worldscreen::minimap {

/**
 * Single hex tile representation inside `Minimap`, managing its terrain color,
 * city circle marker, and civilization border segments.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.minimap.MinimapTile` 1:1.
 */
class MinimapTile {
public:
    /** Set of actors to remove from and add to a layer group when borders or cities update. */
    class ActorChange {
    public:
        gdx::OrderedSet<std::shared_ptr<gdx::Actor>> removed;
        gdx::OrderedSet<std::shared_ptr<gdx::Actor>> added;

        ActorChange() = default;
        ActorChange(gdx::OrderedSet<std::shared_ptr<gdx::Actor>> removedActors,
                    gdx::OrderedSet<std::shared_ptr<gdx::Actor>> addedActors);

        void updateActorsIn(gdx::Group& group) const;
    };

    logic::map::tile::Tile& tile;
    std::shared_ptr<gdx::Image> image;
    logic::civilization::Civilization* owningCiv = nullptr;

    MinimapTile(logic::map::tile::Tile& tile, float tileSize);

    MinimapTile(const MinimapTile&) = default;
    MinimapTile(MinimapTile&&) noexcept = default;
    MinimapTile& operator=(const MinimapTile&) = delete;
    MinimapTile& operator=(MinimapTile&&) = delete;
    ~MinimapTile() = default;

    bool isUnrevealed() const;

    void updateColor(bool isTileUnrevealed, std::optional<int> turn = std::nullopt);

    ActorChange updateBorders(std::optional<int> turn = std::nullopt);

    ActorChange updateCityCircle(std::optional<int> turn = std::nullopt);

    static logic::civilization::Civilization* getOwningCivFromHistory(
        logic::map::tile::Tile& tile, int turn);

private:
    std::shared_ptr<components::widgets::IconCircleGroup<gdx::Image>> cityCircleImage_;
    gdx::OrderedMap<logic::map::tile::Tile*, std::shared_ptr<gdx::Image>> neighborToBorderImage_;
};

} // namespace unciv::ui::screens::worldscreen::minimap
