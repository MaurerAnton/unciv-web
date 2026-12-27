#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapVisualization.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/TileMapView.hpp"
#include "unciv/view/View.hpp"

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::view {

class CityView;
class DiplomacyManagerView;
class ForeignCityView;
class ForeignCivView;
class ForeignMapUnitView;
class MapUnitView;
class SpyView;
class TileView;

/**
 * View of a [logic::GameInfo] from the perspective of [viewer].
 *
 * Mirrors `com.unciv.view.GameView` 1:1.
 */
class GameView : public View<logic::GameInfo> {
public:
    /** Self-view of the viewing civilization (`val civView: CivView`). */
    CivView civView;

    /** Lazy cache of [TileView]s for `gameInfo.tileMap` (`val tileMapView: TileMapView`). */
    TileMapView tileMapView;

    GameView(logic::GameInfo& gameInfo,
             logic::civilization::Civilization& viewer,
             bool spectatorMode = false);

    GameView(const GameView&) = delete;
    GameView& operator=(const GameView&) = delete;
    GameView(GameView&&) = delete;
    GameView& operator=(GameView&&) = delete;
    ~GameView() override;

    /** Non-null viewer civilization (`override val viewer: Civilization`). */
    logic::civilization::Civilization& viewer() const;
    logic::civilization::Civilization& getViewer() const { return viewer(); }

    // --- Navigation ---

    CivView getCivView(logic::civilization::Civilization& civ) const;
    CityView getCityView(logic::city::City& city) const;
    ForeignCityView getForeignCityView(logic::city::City& city) const;
    ForeignMapUnitView getForeignMapUnitView(logic::map::mapunit::MapUnit& unit) const;
    MapUnitView getMapUnitView(logic::map::mapunit::MapUnit& unit) const;

    /**
     * Thread-safe cached lookup mirroring:
     * `foreignCivViews.getOrPut(civ) { ForeignCivView(civ, viewer, spectatorMode, this) }`.
     */
    ForeignCivView& getForeignCivView(logic::civilization::Civilization& civ) const;

    /**
     * Looks up a civilization by [civID] and returns a pointer to its cached [ForeignCivView],
     * or `nullptr` if no civilization has that ID.
     */
    ForeignCivView* getForeignCivView(const std::string& civID) const;

    DiplomacyManagerView getDiplomacyManagerView(
        logic::civilization::diplomacy::DiplomacyManager& diplomacyManager) const;

    SpyView getSpyView(models::Spy& spy) const;

    // --- Data retrieval ---

    int getTurn() const noexcept;
    std::optional<logic::VictoryData> getVictoryData() const;

    /** Returns the cached [TileView] for [tile] from `tileMapView`. */
    TileView& getTile(logic::map::tile::Tile& tile) const;

    /**
     * Resolves the same tile from this game's viewing perspective,
     * e.g. after a spectator toggles fog of war.
     */
    TileView& getTile(const TileView& tileView) const;

    /**
     * Units whose past movements may be displayed from this view's perspective.
     * Mirrors `@Readonly fun getUnitsWithVisibleMovementHistory(): Sequence<ForeignMapUnitView>`.
     */
    std::vector<ForeignMapUnitView> getUnitsWithVisibleMovementHistory() const;

    /**
     * Visible attacks, including records retained after the attacking unit has disappeared.
     * Mirrors `@Readonly fun getVisibleAttacks(): Sequence<Pair<HexCoord, HexCoord>>`.
     */
    std::vector<std::pair<logic::map::HexCoord, logic::map::HexCoord>> getVisibleAttacks() const;

private:
    logic::map::MapVisualization mapVisualization_;

    mutable std::mutex foreignCivViewsMutex_;
    mutable std::unordered_map<const logic::civilization::Civilization*,
                               std::unique_ptr<ForeignCivView>>
        foreignCivViews_;
};

} // namespace unciv::view
