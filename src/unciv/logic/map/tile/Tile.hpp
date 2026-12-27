#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/TileHistory.hpp"
#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"
#include "unciv/logic/map/tile/TileInterface.hpp"
#include "unciv/logic/map/tile/TileStatFunctions.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map::tile {

/**
 * Shared cached terrain-unique bundle corresponding to `TileMap.TerrainListData`.
 * Tiles sharing an identical ordered terrain list (`baseTerrain`, optional natural wonder,
 * and `terrainFeatures`) share a single immutable instance via `TileMap::tileUniqueMapCache`.
 */
struct TerrainListData {
    models::ruleset::unique::UniqueMap uniques;
    gdx::OrderedSet<std::string> terrainNameSet;

    TerrainListData() = default;
    TerrainListData(models::ruleset::unique::UniqueMap uniquesVal,
                    gdx::OrderedSet<std::string> terrainNameSetVal)
        : uniques(std::move(uniquesVal)), terrainNameSet(std::move(terrainNameSetVal)) {}

    bool operator==(const TerrainListData& other) const = default;
    bool operator!=(const TerrainListData& other) const { return !(*this == other); }

    static const TerrainListData& empty();
    static std::shared_ptr<const TerrainListData> emptyPtr();
};

/**
 * Represents a single hexagonal map tile with its terrain layers, natural wonder, resource,
 * improvement, improvement queue, roads, rivers, units, ownership, exploration state,
 * continent assignment, and ownership history.
 *
 * Mirrors `com.unciv.logic.map.tile.Tile : IsPartOfGameInfoSerialization, TileInterface<Tile>` 1:1.
 */
class Tile : public TileInterface<Tile> {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Single entry in [improvementQueue], tracking an improvement under construction
     * and the remaining worker turns (or `-1` for `CreatesOneImprovement` markers).
     *
     * Mirrors `Tile.ImprovementQueueEntry` 1:1.
     */
    class ImprovementQueueEntry {
    public:
        static constexpr bool isPartOfGameInfoSerialization = true;

        std::string improvement;

        ImprovementQueueEntry() = default;
        ImprovementQueueEntry(std::string improvementName, int turns)
            : improvement(std::move(improvementName)), turnsToImprovement_(turns) {}

        int getTurnsToImprovement() const noexcept { return turnsToImprovement_; }
        int turnsToImprovement() const noexcept { return turnsToImprovement_; }

        /** Formats `"$improvement: $turnsToImprovement<hourglass>"` matching `Fonts.turn` (U+23F3). */
        std::string toString() const;

        /**
         * Decrements remaining turns clamped at 0.
         * @return `true` if it is still counting down and not yet finished.
         */
        bool countDown() noexcept;

        ImprovementQueueEntry clone() const;

        bool operator==(const ImprovementQueueEntry& other) const noexcept = default;
        bool operator!=(const ImprovementQueueEntry& other) const noexcept = default;

        nlohmann::json toJson() const;
        static ImprovementQueueEntry fromJson(const nlohmann::json& j);

    private:
        int turnsToImprovement_ = 0;
    };

    /**
     * Optional runtime callbacks decoupling `Tile`, `TileStatFunctions`, and
     * `TileImprovementFunctions` from complete higher-layer definitions (`TileMap`,
     * `GameInfo`, `Civilization`, `City`, `MapUnit`, `MapGenerator`, `UncivGame`, `GUI`)
     * so header dependencies remain acyclic.
     *
     * Callbacks overlapping with `GameContext::RuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `Unique::RuntimeHooks`, or `UniqueTriggerActivation::RuntimeHooks` automatically fall
     * back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        // --- Profiling, Global / UI / MapGenerator ---
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;
        std::function<void()> clearUndoCheckpoints;
        std::function<void(const std::string& tutorialTask)> addCompletedTutorialTask;
        std::function<void(const models::ruleset::Ruleset& ruleset,
                           const std::vector<Tile*>& affectedTiles)>
            convertTerrains;

        // --- TileMap ---
        std::function<std::vector<Tile*>(const TileMap&, const HexCoord&, int distance)>
            getTileMapViewableTiles;
        std::function<std::vector<Tile*>(const TileMap&, const HexCoord&, int distance)>
            getTileMapTilesInDistance;
        std::function<std::vector<Tile*>(const TileMap&,
                                         const HexCoord&,
                                         int minDistance,
                                         int maxDistance)>
            getTileMapTilesInDistanceRange;
        std::function<std::vector<Tile*>(const TileMap&, const HexCoord&, int distance)>
            getTileMapTilesAtDistance;

        std::function<void(const TileMap&,
                           const HexCoord&,
                           int distance,
                           const std::function<void(Tile&)>& op)>
            forEachTileMapTileInDistance;
        std::function<void(const TileMap&,
                           const HexCoord&,
                           int distance,
                           const std::function<bool(const Tile&)>& filter,
                           const std::function<void(Tile&)>& op)>
            forEachTileMapTileInDistanceFiltered;
        std::function<void(const TileMap&,
                           const HexCoord&,
                           int minDistance,
                           int maxDistance,
                           const std::function<void(Tile&)>& op)>
            forEachTileMapTileInDistanceRange;
        std::function<void(const TileMap&,
                           const HexCoord&,
                           int minDistance,
                           int maxDistance,
                           const std::function<bool(const Tile&)>& filter,
                           const std::function<void(Tile&)>& op)>
            forEachTileMapTileInDistanceRangeFiltered;
        std::function<void(const TileMap&,
                           const HexCoord&,
                           int distance,
                           const std::function<void(Tile&)>& op)>
            forEachTileMapTileAtDistance;
        std::function<void(const TileMap&,
                           const HexCoord&,
                           int distance,
                           const std::function<bool(const Tile&)>& filter,
                           const std::function<void(Tile&)>& op)>
            forEachTileMapTileAtDistanceFiltered;

        std::function<const MapParameters*(const TileMap&)> getTileMapParameters;
        std::function<int(const TileMap&)> getTileMapWidth;
        std::function<HexCoord(const TileMap&, const HexCoord&)> getTileMapUnwrappedPosition;
        std::function<int(const TileMap&, const Tile&, const Tile&)> getNeighborTileClockPosition;
        std::function<bool(const TileMap&)> tileMapHasGameInfo;
        std::function<GameInfo*(const TileMap&)> getTileMapGameInfo;
        std::function<std::shared_ptr<const TerrainListData>(
            TileMap&,
            const std::vector<std::string>& terrainNameList,
            const std::function<std::shared_ptr<const TerrainListData>()>& factory)>
            getOrPutTileUniqueMapCache;

        // --- GameInfo ---
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;
        std::function<civilization::Civilization*(GameInfo&, const std::string& civName)>
            getGameInfoCivilization;
        std::function<std::vector<civilization::Civilization*>(const GameInfo&)>
            getGameInfoCivilizations;
        std::function<std::vector<civilization::Civilization*>(const GameInfo&)>
            getGameInfoAliveCityStates;
        std::function<bool(const GameInfo&)> isGameInfoGodMode;
        std::function<float(const GameInfo&)> getGameInfoSpeedModifier;

        // --- Civilization ---
        std::function<std::string(const civilization::Civilization&)> getCivId;
        std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;
        std::function<bool(const civilization::Civilization&, const Tile&)>
            civViewableTilesContains;
        std::function<bool(const civilization::Civilization&)> isCivSpectator;
        std::function<models::metadata::PlayerType(const civilization::Civilization&)>
            getCivPlayerType;
        std::function<std::optional<std::string>(const civilization::Civilization&,
                                                 const HexCoord&)>
            getCivLastSeenImprovement;
        std::function<void(civilization::Civilization&,
                           const HexCoord&,
                           const std::optional<std::string>&)>
            setCivLastSeenImprovement;
        std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
            civKnowsCiv;
        /** Mirrors `tileOwner.getDiplomacyManager(civInfo)!!.isConsideredFriendlyTerritory()`. */
        std::function<bool(const civilization::Civilization& tileOwner,
                           const civilization::Civilization& otherCiv)>
            isDiplomacyFriendlyTerritory;
        std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
            isCivAtWarWith;
        std::function<std::vector<city::City*>(const civilization::Civilization&)> getCivCities;
        std::function<bool(const civilization::Civilization&,
                           const models::ruleset::tile::TileResource*)>
            canCivSeeResource;
        std::function<bool(const civilization::Civilization&, std::string_view techName)>
            civIsTechResearched;
        std::function<bool(const civilization::Civilization&,
                           std::string_view filter,
                           const models::ruleset::unique::GameContext& state,
                           bool multiFilter)>
            civMatchesFilter;
        /** Mirrors `passingCiv.diplomacyFunctions.canPassThroughTiles(tileOwner)`. */
        std::function<bool(const civilization::Civilization& passingCiv,
                           const civilization::Civilization& tileOwner)>
            canCivPassThroughTiles;
        std::function<bool(const civilization::Civilization&)> civForestsAndJunglesAreRoads;
        std::function<void(civilization::Civilization&, const HexCoord&)> addCivNeutralRoad;
        std::function<void(civilization::Civilization&, const HexCoord&)> removeCivNeutralRoad;
        std::function<int(const civilization::Civilization&, const std::string& resourceName)>
            getCivResourceAmount;
        std::function<void(civilization::Civilization&,
                           const models::ruleset::tile::TileResource&,
                           int amount)>
            civGainStockpiledResource;
        std::function<bool(const civilization::Civilization&)> isCivCurrentPlayer;
        std::function<void(civilization::Civilization&)> updateCivResources;
        std::function<bool(const civilization::Civilization&)> isCivAlive;
        std::function<bool(const civilization::Civilization&)> isCivDefeated;
        std::function<bool(const civilization::Civilization&)> isCivMajor;
        std::function<std::vector<mapunit::MapUnit*>(const civilization::Civilization&)>
            getCivUnits;
        std::function<void(civilization::Civilization&,
                           const HexCoord& position,
                           const std::optional<HexCoord>& explorerPosition)>
            expandCivExploredRegion;
        std::function<bool(const civilization::Civilization&)> isCivInGoldenAge;
        std::function<void(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;
        std::function<std::vector<const models::ruleset::tile::TileImprovement*>(
            const civilization::Civilization&)>
            getCivUniqueImprovements;
        std::function<void(civilization::Civilization&)> handleCityStateObsoleteGlobalQuests;
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<bool(const models::ruleset::unique::Unique&)>&)>
            getCivTriggeredUniques;
        std::function<void(civilization::Civilization&,
                           const std::string& text,
                           const std::vector<HexCoord>& locations,
                           models::ruleset::unique::TriggerNotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivNotification;

        // --- City ---
        std::function<civilization::Civilization*(const city::City&)> getCityCiv;
        std::function<bool(const city::City&, const Tile&)> isCityWorkingTile;
        std::function<bool(const city::City&, const HexCoord&)> cityLockedTilesContains;
        std::function<bool(const city::City&)> cityHasJustBeenConquered;
        std::function<HexCoord(const city::City&)> getCityLocation;
        std::function<Tile*(const city::City&)> getCityCenterTile;
        std::function<void(city::City&)> cityReassignPopulationDeferred;
        std::function<std::string(const city::City&)> getCityName;
        std::function<void(
            const city::City&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCityMatchingUnique;
        std::function<bool(const city::City&, std::string_view filter)> cityMatchesInFilter;
        std::function<void(city::City&)> updateCityStats;
        std::function<void(city::City&, models::stats::Stat, int amount)> addCityStat;
        std::function<void(city::City&, const std::string& improvementName)>
            removeCityCreateOneImprovementConstruction;

        // --- MapUnit ---
        std::function<std::shared_ptr<mapunit::MapUnit>(const mapunit::MapUnit&)> cloneUnit;
        std::function<civilization::Civilization*(const mapunit::MapUnit&)> getUnitCiv;
        std::function<bool(const mapunit::MapUnit&)> isUnitEmbarked;
        std::function<models::ruleset::unique::GameContext(const mapunit::MapUnit&)> getUnitState;
        std::function<void(mapunit::MapUnit&, Tile&)> setUnitCurrentTile;
        std::function<std::string(const mapunit::MapUnit&)> getUnitOwnerName;
        std::function<void(mapunit::MapUnit&,
                           civilization::Civilization&,
                           bool updateCivInfoEntities)>
            assignUnitOwner;
        std::function<void(mapunit::MapUnit&, const models::ruleset::Ruleset&)> setUnitTransients;
        std::function<void(mapunit::MapUnit&)> clearUnitPathfindingCache;
        std::function<std::string(const mapunit::MapUnit&)> getUnitName;
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const mapunit::MapUnit&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<bool(const models::ruleset::unique::Unique&)>&)>
            getUnitTriggeredUniques;
        std::function<nlohmann::json(const mapunit::MapUnit&)> serializeUnit;
        std::function<std::shared_ptr<mapunit::MapUnit>(const nlohmann::json&)> deserializeUnit;
    };

    // --- Serialized fields ---
    std::shared_ptr<mapunit::MapUnit> militaryUnit;
    std::shared_ptr<mapunit::MapUnit> civilianUnit;
    std::vector<std::shared_ptr<mapunit::MapUnit>> airUnits;

    HexCoord position;
    std::string baseTerrain;
    std::vector<std::string> terrainFeatures;

    std::optional<std::string> naturalWonder;
    std::optional<std::string> resource;
    int resourceAmount = 0;

    std::optional<std::string> improvement;
    bool improvementIsPillaged = false;

    std::vector<ImprovementQueueEntry> improvementQueue;

    RoadStatus roadStatus = RoadStatus::None;
    bool roadIsPillaged = false;

    bool hasBottomRightRiver = false;
    bool hasBottomRiver = false;
    bool hasBottomLeftRiver = false;

    TileHistory history;

    // --- Transient fields ---
    TileMap* tileMap = nullptr;
    int zeroBasedIndex = 0;
    /** A tile can exist with a ruleset even without a [tileMap]. */
    const models::ruleset::Ruleset* ruleset = nullptr;

    TileImprovementFunctions improvementFunctions;
    TileStatFunctions stats;

    city::City* owningCity = nullptr;

    // Performance-critical cached terrain classification flags
    bool isLand = false;
    bool isWater = false;
    bool isOcean = false;

    int unitHeight = 0;
    int tileHeight = 0;

    std::vector<const models::ruleset::tile::Terrain*> terrainFeatureObjects;
    /** Ordered sequence of terrains: baseTerrain, optional naturalWonder, then terrainFeatures. */
    std::vector<const models::ruleset::tile::Terrain*> allTerrains;
    const models::ruleset::tile::Terrain* lastTerrain = nullptr;

    /** Between 0.0 and 1.0 - for map generation use only. */
    std::optional<double> humidity;
    /** Between -1.0 and 1.0 - for map generation use only. */
    std::optional<double> temperature;
    /** For map generation use only. */
    bool hasVegetation = false;

    models::ruleset::unique::GameContext stateThisTile =
        models::ruleset::unique::GameContext::emptyState();

    // --- Lifecycle ---
    Tile();
    Tile(const Tile& other);
    Tile& operator=(const Tile& other);
    Tile(Tile&& other) noexcept;
    Tile& operator=(Tile&& other) noexcept;
    ~Tile() override;

    // --- Derived & cached property accessors ---
    int latitude() const noexcept { return HexMath::getLatitude(position); }
    int getLatitude() const noexcept { return latitude(); }
    int longitude() const noexcept { return HexMath::getLongitude(position); }
    int getLongitude() const noexcept { return longitude(); }

    /** Lazily cached list of immediate neighboring tiles. Mirrors `val neighbors: Sequence<Tile>`. */
    const std::vector<Tile*>& neighbors() const;

    /** Mirrors `@Readonly override fun getNeighbors(): Sequence<Tile> = neighbors`. */
    std::vector<Tile*> getNeighbors() const override;

    /** Clears lazy neighbor and coastal-adjacency caches. */
    void invalidateNeighborsCache() const noexcept;

    /** Returns the shared cached terrain-uniques bundle. Mirrors `val cachedTerrainData`. */
    const TerrainListData& cachedTerrainData() const noexcept;
    const std::shared_ptr<const TerrainListData>& cachedTerrainDataPtr() const noexcept {
        return cachedTerrainData_;
    }

    /** Lazily resolved [TileResource] matching [resource], or `nullptr`. Mirrors `var tileResource`. */
    const models::ruleset::tile::TileResource* getTileResource() const;
    const models::ruleset::tile::TileResource* tileResource() const { return getTileResource(); }
    /** Sets both [resource] and the cached [TileResource] pointer (`tile.tileResource = value`). */
    void setTileResourceObject(const models::ruleset::tile::TileResource* value);
    /** Clears both [resource] and the cached [TileResource] pointer (`tile.tileResource = null`). */
    void clearTileResource() noexcept;

    /** Lazily resolved [TileImprovement] matching [improvement], or `nullptr`. Mirrors `var tileImprovement`. */
    const models::ruleset::tile::TileImprovement* getTileImprovement() const;
    const models::ruleset::tile::TileImprovement* tileImprovement() const {
        return getTileImprovement();
    }
    void setTileImprovementCache(const models::ruleset::tile::TileImprovement* value) noexcept {
        tileImprovementCache_ = value;
    }
    void invalidateTileImprovementCache() const noexcept { tileImprovementCache_ = nullptr; }

    /** Mirrors `val improvementInProgress get() = improvementQueue.firstOrNull()?.improvement`. */
    std::optional<std::string> getImprovementInProgress() const;
    std::optional<std::string> improvementInProgress() const { return getImprovementInProgress(); }

    /** Mirrors `val turnsToImprovement get() = improvementQueue.firstOrNull()?.turnsToImprovement ?: 0`. */
    int getTurnsToImprovement() const noexcept;
    int turnsToImprovement() const noexcept { return getTurnsToImprovement(); }

    const gdx::OrderedSet<std::string>& getExploredBy() const noexcept { return exploredBy_; }
    const std::string& getRoadOwnerName() const noexcept { return roadOwner_; }

    // --- Pure / readonly queries ---

    /**
     * Clones this tile. For stat diff checks, pass `addUnits = false` since units are meaningless.
     * Mirrors `@Readonly fun clone(addUnits: Boolean = true): Tile`.
     */
    Tile clone(bool addUnits = true) const;

    const models::ruleset::tile::Terrain* getHillTerrain() const;
    bool isHill() const;

    /** Returns military, civilian, and air units currently on this tile. */
    std::vector<mapunit::MapUnit*> getUnits() const;
    std::vector<std::shared_ptr<mapunit::MapUnit>> getUnitsShared() const;

    /** Performance shortcut mirroring `getFirstUnit()` (faster than `getUnits().front()`). */
    mapunit::MapUnit* getFirstUnit() const noexcept;

    city::City* getCity() const noexcept { return owningCity; }

    /** Returns the [Terrain] of [naturalWonder]; throws if no natural wonder exists on this tile. */
    const models::ruleset::tile::Terrain& getNaturalWonder() const;

    /** Actively observed tiles (no fog of war). */
    bool isVisible(const civilization::Civilization& player) const;

    /** Tiles that at some point have been explored (may have fog of war). */
    bool isExplored(const civilization::Civilization& player) const;

    bool isCityCenter() const noexcept { return isCityCenterInternal_; }
    bool isNaturalWonder() const noexcept { return naturalWonder.has_value(); }
    bool isImpassible() const noexcept;
    bool isBarbarianEncampment() const;
    bool hasImprovementInProgress() const noexcept { return !improvementQueue.empty(); }

    const models::ruleset::tile::TileImprovement* getTileImprovementInProgress() const;
    bool isPillaged() const noexcept { return improvementIsPillaged || roadIsPillaged; }

    std::optional<std::string> getUnpillagedImprovement() const;
    const models::ruleset::tile::TileImprovement* getUnpillagedTileImprovement() const;
    const models::ruleset::tile::TileImprovement* getRoadTileImprovement() const;

    /** Returns [RoadStatus] on this tile; a pillaged road counts as [RoadStatus::None]. */
    RoadStatus getUnpillagedRoad() const noexcept;
    const models::ruleset::tile::TileImprovement* getUnpillagedRoadImprovement() const;

    const models::ruleset::tile::TileImprovement* getImprovementToPillage() const;
    std::optional<std::string> getImprovementToPillageName() const;
    const models::ruleset::tile::TileImprovement* getImprovementToRepair() const;

    bool canPillageTile() const;
    bool canPillageTileImprovement() const;
    bool canPillageRoad() const;

    /**
     * Improvement to display, accounting for stale knowledge when a human player is no longer
     * actively watching this tile.
     * @param viewingCiv `nullptr` means civ-agnostic (always returns actual [improvement]).
     */
    std::optional<std::string> getShownImprovement(
        const civilization::Civilization* viewingCiv) const;

    /** Returns `true` if this tile has fallout or an equivalent terrain feature (`NullifyYields`). */
    bool hasFalloutEquivalent() const;

    int getRow() const noexcept { return HexMath::getRow(position); }
    int getColumn() const noexcept { return HexMath::getColumn(position); }

    const models::ruleset::tile::Terrain& getBaseTerrain() const;
    const models::ruleset::tile::Terrain* getBaseTerrainOrNull() const noexcept {
        return baseTerrainObject_;
    }
    bool isBaseTerrainObjectInitialized() const noexcept { return baseTerrainObject_ != nullptr; }

    civilization::Civilization* getOwner() const;
    civilization::Civilization* getRoadOwner() const;

    bool isFriendlyTerritory(const civilization::Civilization& civInfo) const;
    bool isEnemyTerritory(const civilization::Civilization& civInfo) const;

    bool isRoughTerrain() const;

    /** Checks whether any terrain of this tile has a matching unique of [uniqueType]. */
    bool terrainHasUnique(models::ruleset::unique::UniqueType uniqueType) const;
    bool terrainHasUnique(models::ruleset::unique::UniqueType uniqueType,
                          const models::ruleset::unique::GameContext& state) const;

    /** Returns all matching uniques of [uniqueType] from any terrain on this tile. */
    std::vector<const models::ruleset::unique::Unique*> getTerrainMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType) const;
    std::vector<const models::ruleset::unique::Unique*> getTerrainMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext) const;

    /** Returns all matching uniques of [uniqueType] from terrains, unpillaged improvement, and resource. */
    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType) const;
    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext) const;

    city::City* getWorkingCity() const;
    bool isBlockaded() const;
    bool isWorked() const;
    bool providesYield() const;
    bool isLocked() const;
    bool providesResources(const civilization::Civilization& civInfo) const;

    /** Adjacency check across rivers, fresh water, and neighboring tiles. */
    bool isAdjacentTo(std::string_view terrainFilter,
                      const civilization::Civilization* observingCiv = nullptr) const;

    /** Implements `UniqueParameterType.TileFilter` with MultiFilter support. */
    bool matchesFilter(std::string_view filter,
                       const civilization::Civilization* civInfo = nullptr) const;

    /** Implements `UniqueParameterType.TerrainFilter` with optional MultiFilter support. */
    bool matchesTerrainFilter(std::string_view filter,
                              const civilization::Civilization* observingCiv,
                              bool multiFilter = true) const;

    bool isAdjacentToCoast() const;

    std::vector<Tile*> getViewableTilesList(int distance) const;
    std::vector<Tile*> getTilesInDistance(int distance) const;
    std::vector<Tile*> getTilesInDistanceRange(int minDistance, int maxDistance) const;
    std::vector<Tile*> getTilesAtDistance(int distance) const;

    void forEachTileInDistance(int distance, const std::function<void(Tile&)>& op) const;
    void forEachTileInDistance(int distance,
                               const std::function<bool(const Tile&)>& filter,
                               const std::function<void(Tile&)>& op) const;
    void forEachTileInDistanceRange(int minDistance,
                                    int maxDistance,
                                    const std::function<void(Tile&)>& op) const;
    void forEachTileInDistanceRange(int minDistance,
                                    int maxDistance,
                                    const std::function<bool(const Tile&)>& filter,
                                    const std::function<void(Tile&)>& op) const;
    void forEachTileAtDistance(int distance, const std::function<void(Tile&)>& op) const;
    void forEachTileAtDistance(int distance,
                               const std::function<bool(const Tile&)>& filter,
                               const std::function<void(Tile&)>& op) const;

    float getDefensiveBonus(bool includeImprovementBonus = true,
                            const mapunit::MapUnit* unit = nullptr) const;

    /**
     * Shortest distance from this [Tile] to [otherTile] in count of tiles (including impassable tiles,
     * excluding origin), respecting world wrap when enabled on [tileMap].
     */
    int aerialDistanceTo(const Tile& otherTile) const;

    bool canBeSettled(const civilization::Civilization& civ) const;

    /** Returns `true` if this tile and [otherTile] share a river edge. */
    bool isConnectedByRiver(const Tile& otherTile) const;

    bool isAdjacentToRiver() const;

    /** Returns whether units of [civInfo] can pass through this tile considering only civ-wide rules. */
    bool canCivPassThrough(const civilization::Civilization& civInfo) const;

    bool hasConnection(const civilization::Civilization& civInfo) const;
    bool hasRoadConnection(const civilization::Civilization& civInfo,
                           bool mustBeUnpillaged) const;
    bool hasRailroadConnection(bool mustBeUnpillaged) const noexcept;
    RoadStatus getConnectionStatus(const civilization::Civilization& civInfo) const;

    gdx::OrderedSet<std::string> getRulesetIncompatibility(
        const models::ruleset::Ruleset& rulesetArg) const;

    int getContinent() const noexcept { return continent_; }

    /** Checks if this tile is marked as target tile for a `CreatesOneImprovement` building. */
    bool isMarkedForCreatesOneImprovement() const;
    /** Checks if this tile is marked as target tile for a `CreatesOneImprovement` building creating [improvementName]. */
    bool isMarkedForCreatesOneImprovement(std::string_view improvementName) const;

    /** Returns `false` if this is a standalone/fake tile without an owning [TileMap]. */
    bool isTilemapInitialized() const noexcept { return tileMap != nullptr; }

    // --- State-changing functions ---

    /**
     * Rebuilds terrain, unit, and owner transients.
     * Do not run this on cloned tiles (use [setTerrainTransients] instead).
     */
    void setTransients();
    void setTerrainTransients();
    void setUnitTransients(bool unitCivTransients);
    void setOwnerTransients();
    void setOwningCity(city::City* city);

    /**
     * Sets this tile's [resource] field (and optionally updates the cached [TileResource] pointer)
     * without changing [resourceAmount].
     */
    void setTileResource(const std::optional<std::string>& newResource, bool updateCache = true);
    void setTileResource(std::nullptr_t, bool updateCache = true);

    /**
     * Sets this tile's [resource] and, for Strategic resources, computes [resourceAmount]
     * from `ResourceAmountOnTiles` uniques, [majorDeposit], and `tileMap.mapParameters.mapResources`.
     */
    void setTileResource(const models::ruleset::tile::TileResource& newResource,
                         std::optional<bool> majorDeposit = std::nullopt);
    void setTileResource(const models::ruleset::tile::TileResource& newResource,
                         std::optional<bool> majorDeposit,
                         gdx::Random& rng);

    void setTerrainFeatures(std::vector<std::string> terrainFeatureList);
    void setBaseTerrain(const models::ruleset::tile::Terrain& baseTerrainObj);
    void addTerrainFeature(const std::string& terrainFeature);
    void removeTerrainFeature(const std::string& terrainFeature);
    void removeTerrainFeatures();

    /**
     * Removes references missing in [rulesetArg] (safe to run before [setTransients]).
     * Mirrors `fun removeMissingTerrainModReferences(ruleset: Ruleset)`.
     */
    void removeMissingTerrainModReferences(const models::ruleset::Ruleset& rulesetArg);

    /** Removes [mapUnit] from military/civilian/air slots without requiring transients. */
    void removeUnit(const mapunit::MapUnit* mapUnit);
    void removeUnit(const std::shared_ptr<mapunit::MapUnit>& mapUnit);

    void setImprovementBasic(const models::ruleset::tile::TileImprovement* tileImprovementVal);
    void setImprovementBasic(const models::ruleset::tile::TileImprovement& tileImprovementVal);
    void setImprovementBasic(std::nullptr_t);
    void setImprovementBasic(std::string_view improvementName);

    /** Removes improvement (does not remove roads). */
    void removeImprovement();

    void setImprovement(std::string_view improvementName,
                        civilization::Civilization* civToHandleCompletion = nullptr,
                        mapunit::MapUnit* unit = nullptr);
    void setImprovement(const models::ruleset::tile::TileImprovement* improvementVal,
                        civilization::Civilization* civToHandleCompletion = nullptr,
                        mapunit::MapUnit* unit = nullptr);
    void setImprovement(const models::ruleset::tile::TileImprovement& improvementVal,
                        civilization::Civilization* civToHandleCompletion = nullptr,
                        mapunit::MapUnit* unit = nullptr);
    void setImprovement(std::nullptr_t,
                        civilization::Civilization* civToHandleCompletion = nullptr,
                        mapunit::MapUnit* unit = nullptr);

    void removeRoad();
    void setRoadStatus(RoadStatus newRoadStatus, civilization::Civilization* creatingCivInfo);
    /** Clear road owner, for console `civ remove`. */
    void removeRoadOwner();

    void startWorkingOnImprovement(const models::ruleset::tile::TileImprovement& improvementArg,
                                   civilization::Civilization& civInfo,
                                   mapunit::MapUnit& unit);
    /** Clears [improvementQueue] unless marked for `CreatesOneImprovement`. */
    void stopWorkingOnImprovement();
    void queueImprovement(const models::ruleset::tile::TileImprovement& improvementArg,
                          const civilization::Civilization& civInfo,
                          const mapunit::MapUnit& unit);
    void queueImprovement(const std::string& improvementName, int turnsToImprovementVal);

    /**
     * Called when a Worker spends its turn building on this tile.
     * @return `true` if work completed this turn.
     */
    bool doWorkerTurn(mapunit::MapUnit& worker);

    /** Sets tile improvement or road to pillaged (destroying naval improvements or when Repair is absent). */
    void setPillaged();
    void setRepaired();

    void setExplored(civilization::Civilization& player,
                     bool isExploredVal,
                     const std::optional<HexCoord>& explorerPosition = std::nullopt);

    /**
     * Assigns a continent ID >= 0 to this tile (must only be set once at map generation).
     * Throws `std::runtime_error` if a continent is already assigned.
     */
    void setContinent(int continentVal);
    /** Clears continent ID (for map editor). */
    void clearContinent() noexcept { continent_ = -1; }

    /**
     * Sets the "has river" state on the shared edge with [otherTile] in any of the six directions.
     * @return `true` if the river edge state changed.
     */
    bool setConnectedByRiver(Tile& otherTile, bool newValue, bool convertTerrains = false);

    /** Debug summary of this tile. Mirrors `override fun toString(): String`. */
    std::string toString() const;

    // --- JSON serialization ---
    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static Tile fromJson(const nlohmann::json& j);

    // --- Runtime hook management ---
    /**
     * Registers tile-backed callbacks on lower-layer hook registries (`HexMath`, `TileHistory`,
     * `TileNormalizer`, `TileResource`, `GameContext`, `Unique`, `Conditionals`,
     * `UniqueTriggerActivation`) while preserving any hooks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    bool matchesSingleFilter(std::string_view filter,
                             const civilization::Civilization* civInfo = nullptr) const;
    bool matchesSingleTerrainFilter(std::string_view filter,
                                    const civilization::Civilization* observingCiv) const;

    void resetAdjacentToRiverTransient(bool isKnownTrue = false) noexcept;
    bool forestOrJungleAreRoads(const civilization::Civilization& civInfo) const;
    double approximateMajorDepositDistribution() const;
    void updateUniqueMap();
    void clearAllPathfindingCaches();

    // Private serialized fields
    gdx::OrderedSet<std::string> exploredBy_;
    std::string roadOwner_;
    int continent_ = -1;

    // Private transient fields and caches
    civilization::Civilization* roadOwnerObject_ = nullptr;
    bool isCityCenterInternal_ = false;
    const models::ruleset::tile::Terrain* baseTerrainObject_ = nullptr;
    std::shared_ptr<const TerrainListData> cachedTerrainData_;

    mutable std::optional<std::vector<Tile*>> neighborsCache_;
    mutable std::optional<bool> isAdjacentToCoastCache_;
    mutable const models::ruleset::tile::TileResource* tileResourceCache_ = nullptr;
    mutable const models::ruleset::tile::TileImprovement* tileImprovementCache_ = nullptr;
    mutable bool isAdjacentToRiver_ = false;
    mutable bool isAdjacentToRiverKnown_ = false;
};

std::ostream& operator<<(std::ostream& os, const Tile::ImprovementQueueEntry& entry);
std::ostream& operator<<(std::ostream& os, const Tile& tile);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const Tile::ImprovementQueueEntry& entry);
void from_json(const nlohmann::json& j, Tile::ImprovementQueueEntry& entry);
void to_json(nlohmann::json& j, const Tile& tile);
void from_json(const nlohmann::json& j, Tile& tile);

} // namespace unciv::logic::map::tile
