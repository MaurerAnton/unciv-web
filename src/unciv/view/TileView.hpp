#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"
#include "unciv/logic/map/tile/TileInterface.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/view/View.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::view {

class CityCombatantView;
class CityView;
class CivView;
class CombatantView;
class ForeignCityView;
class ForeignCivView;
class ForeignMapUnitView;
class GameView;
class MapUnitCombatantView;
class MapUnitView;
class PathingMapView;
class RoadPathingCache;
class TileMapView;

/**
 * View of a [logic::map::tile::Tile] from the perspective of [viewer] via [tileMapView].
 *
 * Mirrors `com.unciv.view.TileView` 1:1.
 */
class TileView : public View<logic::map::tile::Tile>,
                 public logic::map::tile::TileInterface<TileView> {
public:
    /**
     * Optional runtime callbacks for converting `CityCombatantView` / `MapUnitCombatantView`
     * to `CombatantView` without requiring `CombatantView.hpp` before it is linked.
     */
    struct RuntimeHooks {
        std::function<std::shared_ptr<CombatantView>(const std::shared_ptr<CityCombatantView>&)>
            cityCombatantToCombatantView;
        std::function<std::shared_ptr<CombatantView>(const std::shared_ptr<MapUnitCombatantView>&)>
            unitCombatantToCombatantView;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /**
     * Registers `TileView` unwrapping callbacks across automation and sibling view hook
     * registries (`Automation`, `ThreatManager`, `CivView`, `CityView`, `CityConstructionsView`,
     * `ForeignCityView`, `ForeignMapUnitView`, `MapUnitView`) while preserving any hooks
     * already installed.
     */
    static void registerRuntimeHooks();

    TileView(logic::map::tile::Tile& tile,
             TileMapView& tileMapViewRef,
             logic::civilization::Civilization* viewer,
             bool spectatorModeVal = false);

    TileView(std::shared_ptr<logic::map::tile::Tile> ownedTile,
             TileMapView& tileMapViewRef,
             logic::civilization::Civilization* viewer,
             bool spectatorModeVal = false);

    TileView(const TileView&) = default;
    TileView& operator=(const TileView&) = default;
    TileView(TileView&&) noexcept = default;
    TileView& operator=(TileView&&) noexcept = default;
    ~TileView() override = default;

    // Navigation
    CivView* getCivView() const;
    std::optional<ForeignCityView> owningCity() const;
    /** The city whose center is this tile, if any. */
    std::optional<ForeignCityView> getCity() const;
    std::optional<ForeignCityView> getWorkingCity() const;
    ForeignCivView* getOwner() const;

    std::optional<ForeignMapUnitView> civilianUnit() const;
    std::optional<ForeignMapUnitView> militaryUnit() const;
    std::vector<ForeignMapUnitView> getVisibleUnits() const;
    std::shared_ptr<CombatantView> getCombatant() const;

    // Data retrieval
    logic::map::HexCoord position() const;
    bool isExplored() const;
    /** Actively observed by [viewer] (no fog of war). */
    bool isVisible() const;
    /**
     * `true` when this tile should be shown regardless of exploration/tech: there is no real
     * [viewer] (e.g. civilopedia/map editor previews), debug mode has the whole map revealed,
     * or [getCivView] is watching a defeated game play out.
     */
    bool isForceVisible() const;

    /** Neighbors the viewer has explored. */
    std::vector<TileView*> getNeighbors() const override;

    int getNeighborClockPosition(const TileView& neighbor) const;

    /** Cached terrain name set from the wrapped tile's terrain data. */
    const gdx::OrderedSet<std::string>& getCachedTerrainNameSet() const;

    std::vector<TileView> getExploredTilesAtDistance(int distance) const;

    /**
     * Views only expose explored tiles, so unexplored tiles at [distance] are estimated as a full
     * hex ring (`6 * distance`) minus the explored ones, clamped to `>= 0`.
     */
    int estimateUnexploredTilesAtDistance(int distance) const;

    std::vector<TileView> getExploredTilesInDistance(int distance) const;

    /**
     * Number of immediate existing neighbors of this explored tile that [viewer] has not yet
     * explored. Returns 0 if [viewer] is null or has not explored this tile.
     */
    int countUnexploredNeighbors() const;

    bool isCityCenter() const;
    int getContinent() const;
    bool isAdjacentToRiver() const;
    /** `true` if the viewer treats this tile as road-connected. */
    bool hasConnection() const;
    /** `true` if a road could be planned through this tile by [viewer]. */
    bool isValidRoadPathTile() const;

    /**
     * Best road path from this tile to [destination], or `std::nullopt` if there is none.
     * Uses A* if settings enable it (with [cache]); otherwise uses the simple connection search.
     */
    std::optional<std::vector<TileView>> getRoadPath(const TileView& destination,
                                                     RoadPathingCache& cache) const;

    /** Best road path from this tile to any of [destinations], or `std::nullopt` if none is reachable. */
    std::optional<std::vector<TileView>> getRoadPathToAny(
        const std::unordered_set<TileView>& destinations,
        int maxBfsReachPadding,
        RoadPathingCache& cache) const;
    std::optional<std::vector<TileView>> getRoadPathToAny(
        const gdx::OrderedSet<TileView>& destinations,
        int maxBfsReachPadding,
        RoadPathingCache& cache) const;

    bool isWorked() const;
    bool isBlockaded() const;
    bool providesYield() const;
    bool isLocked() const;
    bool isImpassible() const;
    bool canPillageTileImprovement() const;
    bool canPillageRoad() const;
    ForeignCivView* getRoadOwner() const;
    bool isBarbarianEncampment() const;
    bool isFriendlyTerritory() const;
    bool isAdjacentTo(std::string_view terrainFilter) const;
    float getDefensiveBonus() const;
    int aerialDistanceTo(const TileView& other) const;
    std::optional<std::string> getShownImprovement() const;

    const std::string& baseTerrain() const;
    const std::vector<std::string>& terrainFeatures() const;
    const models::ruleset::tile::TileResource* getViewableResource(const CivView* viewingCiv) const;
    const std::optional<std::string>& resource() const;
    int resourceAmount() const;
    const std::optional<std::string>& naturalWonder() const;
    logic::map::tile::RoadStatus roadStatus() const;
    bool roadIsPillaged() const;
    bool improvementIsPillaged() const;
    std::optional<std::string> improvementInProgress() const;
    const std::optional<std::string>& improvement() const;
    int turnsToImprovement() const;
    int tileHeight() const;
    const models::ruleset::tile::TileImprovement* getImprovementToRepair() const;
    bool isMarkedForCreatesOneImprovement() const;

    bool isLand() const;
    bool isWater() const;
    bool hasBottomRightRiver() const;
    bool hasBottomRiver() const;
    bool hasBottomLeftRiver() const;
    const models::ruleset::Ruleset& getRuleset() const;

    models::stats::Stats getTileStats(const CivView* viewingCiv,
                                      const CityView* cityView = nullptr) const;
    std::vector<std::pair<std::string, models::stats::Stats>> getTileStatsBreakdown(
        const CivView* viewingCiv,
        const CityView* cityView = nullptr) const;

    /** Base terrain, natural wonder (if any), then terrain features, in order. */
    std::vector<const models::ruleset::tile::Terrain*> getAllTerrains() const;

    /** [pretendLastTerrainRemoved] checks against a copy of this tile with its top terrain feature removed. */
    gdx::OrderedSet<logic::map::tile::ImprovementBuildingProblem> getImprovementBuildingProblems(
        const models::ruleset::tile::TileImprovement& improvement,
        const MapUnitView& unitView,
        bool pretendLastTerrainRemoved = false) const;

    /**
     * Whether the viewing civ can currently build [improvement] on this tile.
     * If [unitView] is given, its unit's own context is taken into account as well.
     */
    bool canBuildImprovement(const models::ruleset::tile::TileImprovement& improvement,
                             const MapUnitView* unitView = nullptr) const;

    /**
     * A copy of this tile with [removeTerrainFeature] and/or the improvement removed, for
     * evaluating changes without applying them. Not cached and not part of the map.
     */
    TileView withRemovals(const std::optional<std::string>& removeTerrainFeature,
                          bool removeImprovement) const;

    /**
     * Stat difference between this tile and an alternative version of it.
     * Modifications apply in order: [removeTerrainFeature], [removeImprovement], [setImprovement].
     */
    models::stats::Stats getStatDiffForAlternative(
        const std::optional<std::string>& removeTerrainFeature = std::nullopt,
        bool removeImprovement = false,
        const models::ruleset::tile::TileImprovement* setImprovement = nullptr,
        const models::stats::Stats* currentTileStats = nullptr) const;

    /** Per-turn maintenance of [improvement] on this tile as negative stats. */
    models::stats::Stats getImprovementMaintenance(
        const models::ruleset::tile::TileImprovement& improvement,
        const CivView& civView) const;

    bool providesResources(const CivView& viewingCiv) const;

    TileMapView& getTileMap() const;
    TileMapView& tileMapView() const { return getTileMap(); }

    /** For icon/preview rendering of a single tile that has no backing [logic::map::TileMap]. */
    static TileView forSingleTile(logic::map::tile::Tile tile);

private:
    std::optional<ForeignCityView> toForeignCityView(logic::city::City& city) const;
    bool isVisible(const logic::map::mapunit::MapUnit& unit) const;
    ForeignMapUnitView toForeignMapUnitView(logic::map::mapunit::MapUnit& unit) const;
    PathingMapView getRoadPathingMap(logic::civilization::Civilization& viewerRef,
                                     RoadPathingCache& cache) const;
    logic::map::tile::Tile getTileWithoutLastTerrain() const;

    logic::map::tile::Tile* tile_ = nullptr;
    TileMapView* tileMapView_ = nullptr;
    // Lifetime anchors used exclusively by `forSingleTile` previews.
    std::shared_ptr<logic::map::TileMap> ownedTileMap_;
    std::shared_ptr<TileMapView> ownedTileMapView_;
};

// Extension helpers built on top of the TileView API, mirroring TileView.kt 1:1.
const models::ruleset::tile::Terrain& getBaseTerrain(const TileView& tileView);
logic::map::tile::RoadStatus getUnpillagedRoad(const TileView& tileView);
bool isHill(const TileView& tileView);
/** Only considers explored neighbors. */
bool isAdjacentToCoast(const TileView& tileView);
bool isNaturalWonder(const TileView& tileView);
bool terrainHasUnique(const TileView& tileView, models::ruleset::unique::UniqueType uniqueType);
std::vector<const models::ruleset::unique::Unique*> getTerrainMatchingUniques(
    const TileView& tileView, models::ruleset::unique::UniqueType uniqueType);
bool hasUnexploredNeighbor(const TileView& tileView);

} // namespace unciv::view

namespace std {

template <>
struct hash<unciv::view::TileView> {
    std::size_t operator()(const unciv::view::TileView& tileView) const noexcept {
        return tileView.hashCode();
    }
};

} // namespace std
