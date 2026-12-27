#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/logic/map/pathingmap/PathingMapCache.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map::mapunit::movement {

/**
 * Ordered map of tiles reachable within the current turn to their parent tile and total movement.
 * Should contain the current unit location even when the unit has no remaining movement.
 *
 * Mirrors `com.unciv.logic.map.mapunit.movement.PathsToTilesWithinTurn` 1:1 (shared with
 * `unciv::logic::map::pathingmap::PathsToTilesWithinTurn` to keep header dependencies acyclic).
 */
using PathsToTilesWithinTurn = pathingmap::PathsToTilesWithinTurn;

/**
 * Cache for the results of [UnitMovement::getDistanceToTiles] accounting for zone of control
 * and [UnitMovement::getShortestPath] for AI units.
 *
 * Often the AI checks reachability via `canReach` and immediately follows with `headTowards`;
 * caching avoids redundant pathfinding calculations over a long game or large map.
 *
 * Mirrors `com.unciv.logic.map.mapunit.movement.PathfindingCache` 1:1.
 */
class PathfindingCache {
public:
    explicit PathfindingCache(const MapUnit& unitRef) noexcept : unit_(unitRef) {}
    PathfindingCache(const PathfindingCache&) = delete;
    PathfindingCache& operator=(const PathfindingCache&) = delete;
    PathfindingCache(PathfindingCache&&) = delete;
    PathfindingCache& operator=(PathfindingCache&&) = delete;
    ~PathfindingCache() = default;

    std::vector<tile::Tile*> getShortestPathCache(const tile::Tile& destination) const;

    void setShortestPathCache(const tile::Tile& destination,
                              std::vector<tile::Tile*> newShortestPath);

    /** Cached result of the default [UnitMovement::getDistanceToTiles]. AI only, same validity as the shortest path cache. */
    std::optional<PathsToTilesWithinTurn> getDistanceToTilesCache() const;

    void setDistanceToTilesCache(PathsToTilesWithinTurn paths);

    void clear();

private:
    /**
     * Checks if the caches are valid (only checking if the unit has moved or consumed movement
     * points; the `isHuman()` check is performed in the public functions because invalid caches
     * have specific behavior).
     */
    bool isValid() const;

    const MapUnit& unit_;
    std::vector<tile::Tile*> shortestPathCache_;
    const tile::Tile* destination_ = nullptr;
    float movement_ = -1.0f;
    const tile::Tile* currentTile_ = nullptr;
    std::optional<PathsToTilesWithinTurn> distanceToTilesCache_;
};

/**
 * Handles all movement-related logic for a [MapUnit]:
 *
 * - `getMovementToTilesAtPosition` performs a breadth-first search outwards from a given
 *   position, calculating movement cost to every tile within remaining movement (including
 *   backtracking when cheaper paths are found), producing a [PathsToTilesWithinTurn].
 * - `getShortestPath` performs multi-turn pathing, iteratively expanding frontier tiles
 *   ordered by preference until reaching the destination (sharing per-search caches).
 * - `teleportToClosestMoveableTile` displaces units when borders, trades, or diplomacy
 *   invalidate their tile, searching nearby tiles with BFS before falling back to owned cities.
 * - `moveToTile` and `swapMoveToTile` execute movement, air rebase, paradrop, carrier payload
 *   transport, escort synchronization, and unit/escort-pair swaps.
 *
 * Mirrors `com.unciv.logic.map.mapunit.movement.UnitMovement` 1:1.
 */
class UnitMovement {
public:
    /**
     * Entry stored in [PathsToTilesWithinTurn], pairing a reachable tile with its parent tile
     * and cumulative movement cost within the turn.
     * Mirrors `UnitMovement.ParentTileAndTotalMovement` 1:1.
     */
    using ParentTileAndTotalMovement = pathingmap::ParentTileAndTotalMovement;

    /** Thrown by [getTileToMoveToThisTurn] when no path exists to the requested destination. */
    class UnreachableDestinationException : public std::runtime_error {
    public:
        explicit UnreachableDestinationException(const std::string& msg)
            : std::runtime_error(msg) {}
    };

    /** Diagnostic reason explaining why a unit cannot pass through or enter a tile. */
    enum class CannotMoveToReason {
        TerrainImpassable,
        BoatCannotGoOnLand,
        CannotEmbark,
        CannotEnterOcean,
        CannotEnterForeignLand,
        CannotEnterCityCenter,
        EscortCannotMove,
        TileIsNotEmpty,
        NoAirUnitTransport
    };

    static constexpr std::size_t CANNOT_MOVE_TO_REASON_COUNT = 9;

    /**
     * Optional runtime callbacks decoupling `UnitMovement` and `PathfindingCache` from complete
     * higher-layer definitions (`Civilization`, `TechManager`, `DiplomacyManager`, `City`,
     * `GameInfo`, `UncivGame`, `Timers`) so header dependencies remain acyclic.
     *
     * Overlapping callbacks automatically fall back to `MapUnit::RuntimeHooks`,
     * `Tile::RuntimeHooks`, `TileMap::RuntimeHooks`, `MapPathing::RuntimeHooks`,
     * `PathingMap::RuntimeHooks`, `BaseUnit::RuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `Unique::RuntimeHooks`, and `UniqueTriggerActivation::RuntimeHooks` when left unset here.
     */
    struct RuntimeHooks {
        // --- Profiling & Global Settings ---
        /** Mirrors `Timers.timeThis(name, block)`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;

        /** Mirrors `UncivGame.Current.settings`. */
        std::function<const models::metadata::GameSettings*()> getGameSettings;

        // --- Civilization & TechManager ---
        /** Mirrors `civ.hasExplored(tile)`. Defaults to `tile.isExplored(civ)`. */
        std::function<bool(const civilization::Civilization& civ, const tile::Tile& tile)>
            civHasExplored;

        /** Mirrors `civ.isHuman()`. */
        std::function<bool(const civilization::Civilization& civ)> isCivHuman;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const civilization::Civilization& civ)> isCivCityState;

        /** Mirrors `civ.isAtWarWith(other)`. */
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& other)>
            isCivAtWarWith;

        /** Mirrors `civ.gameInfo.gameParameters.godMode`. */
        std::function<bool(const civilization::Civilization& civ)> isCivGodMode;

        /** Mirrors `civ.passThroughImpassableUnlocked`. */
        std::function<bool(const civilization::Civilization& civ)> civPassThroughImpassableUnlocked;

        /** Mirrors `civ.passableImpassables.contains(terrainName)`. */
        std::function<bool(const civilization::Civilization& civ, std::string_view terrainName)>
            civPassableImpassablesContains;

        /** Mirrors `civ.tech.unitsCanEmbark`. */
        std::function<bool(const civilization::Civilization& civ)> civTechUnitsCanEmbark;

        /** Mirrors `civ.tech.embarkedUnitsCanEnterOcean`. */
        std::function<bool(const civilization::Civilization& civ)>
            civTechEmbarkedUnitsCanEnterOcean;

        /** Mirrors `civ.tech.allUnitsCanEnterOcean`. */
        std::function<bool(const civilization::Civilization& civ)> civTechAllUnitsCanEnterOcean;

        /** Mirrors `civ.tech.specificUnitsCanEnterOcean`. */
        std::function<bool(const civilization::Civilization& civ)>
            civTechSpecificUnitsCanEnterOcean;

        /** Mirrors `civ.viewableTiles.contains(tile)`. */
        std::function<bool(const civilization::Civilization& civ, const tile::Tile& tile)>
            civViewableTilesContains;

        /** Mirrors `civ.hasUnique(uniqueType)`. */
        std::function<bool(const civilization::Civilization& civ,
                           models::ruleset::unique::UniqueType uniqueType)>
            civHasUnique;

        /** Mirrors `civ.forEachMatchingUnique(uniqueType, gameContext, op)`. */
        std::function<void(
            const civilization::Civilization& civ,
            models::ruleset::unique::UniqueType uniqueType,
            const models::ruleset::unique::GameContext& gameContext,
            const std::function<void(const models::ruleset::unique::Unique&)>& op)>
            forEachCivMatchingUnique;

        /** Mirrors `civ.updateStatsForNextTurn()`. */
        std::function<void(civilization::Civilization& civ)> updateCivStatsForNextTurn;

        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const civilization::Civilization& civ)> getCivCities;

        // --- City ---
        /** Mirrors `city.getTiles()`. */
        std::function<std::vector<tile::Tile*>(const city::City& city)> getCityTiles;

        /** Mirrors `city.civ`. */
        std::function<civilization::Civilization*(const city::City& city)> getCityCiv;

        /** Mirrors `city.getMaxAirUnits()`. */
        std::function<int(const city::City& city)> getCityMaxAirUnits;

        /** Mirrors `city.hasJustBeenConquered`. */
        std::function<bool(const city::City& city)> cityHasJustBeenConquered;

        // --- Diplomacy ---
        /**
         * Mirrors `tileOwner.getDiplomacyManager(otherCiv)?.isRelationshipLevelLT(level)`.
         * Returning `std::nullopt` indicates no diplomacy manager exists.
         */
        std::function<std::optional<bool>(
            const civilization::Civilization& tileOwner,
            const civilization::Civilization& otherCiv,
            civilization::diplomacy::RelationshipLevel level)>
            isDiplomacyRelationshipLevelLT;
    };

    /** Owning map unit bound to this movement controller. */
    MapUnit& unit;

    explicit UnitMovement(MapUnit& unitRef);
    UnitMovement(const UnitMovement&) = delete;
    UnitMovement& operator=(const UnitMovement&) = delete;
    UnitMovement(UnitMovement&&) = delete;
    UnitMovement& operator=(UnitMovement&&) = delete;
    ~UnitMovement() = default;

    bool isUnknownTileWeShouldAssumeToBePassable(const tile::Tile& tile) const;

    /**
     * Gets the tiles the unit could move to at [position] with [unitMovement].
     * Does not consider if tiles can actually be entered; use [canMoveTo] for that.
     * If a tile can be reached within the turn, but cannot be passed through, the total
     * distance to it is set to [unitMovement].
     */
    PathsToTilesWithinTurn getMovementToTilesAtPosition(
        const HexCoord& position,
        float unitMovement,
        bool considerZoneOfControl = true,
        const utils::BitSet* tilesToIgnoreBitset = nullptr,
        std::vector<std::optional<bool>>* canPassThroughCache = nullptr,
        std::unordered_map<int, float>* movementCostCache = nullptr,
        bool includeOtherEscortUnit = true) const;

    PathsToTilesWithinTurn getMovementToTilesAtPosition(
        const HexCoord& position,
        float unitMovement,
        bool considerZoneOfControl,
        const utils::BitSet* tilesToIgnoreBitset,
        std::vector<std::optional<bool>>& canPassThroughCache,
        std::unordered_map<int, float>& movementCostCache,
        bool includeOtherEscortUnit = true) const;

    /**
     * Does not consider if [destination] can actually be entered; use [canMoveTo] for that.
     * Returns an empty vector if there is no way to get to the destination.
     */
    std::vector<tile::Tile*> getShortestPath(tile::Tile& destination,
                                             bool avoidDamagingTerrain = false) const;

    tile::Tile& getTileToMoveToThisTurn(tile::Tile& finalDestination) const;

    /** @return The tile that we reached this turn. */
    tile::Tile& headTowards(tile::Tile& destination);

    /**
     * Performance-heavy - use as last resort, only after checking everything else.
     * Also note that REACHABLE tiles are not necessarily tiles that the unit CAN ENTER.
     * @see canReachInCurrentTurn
     */
    bool canReach(const tile::Tile& destination) const;

    /** Cached and thus not as performance-heavy as [canReach]. */
    bool canReachInCurrentTurn(const tile::Tile& destination) const;

    /**
     * @param includeOtherEscortUnit determines whether this method also checks the other
     * escort unit if it has one. Leave as default unless you know what this method does.
     */
    std::vector<tile::Tile*> getReachableTilesInCurrentTurn(
        bool includeOtherEscortUnit = true) const;

    /** Returns whether we can perform a swap move to [destination]. */
    bool canUnitSwapTo(const tile::Tile& destination) const;

    /** Returns the tiles to which we can perform a swap move. */
    std::vector<tile::Tile*> getUnitSwappableTiles() const;

    /**
     * Displaces a unit - chooses a viable tile close by if possible and teleports the unit there.
     * Does not use movement points or check for a possible route. Does not teleport transported
     * units on their own; they are teleported when the carrying unit is moved. Does not capture
     * enemy civilians. CAN DESTROY THE UNIT.
     */
    void teleportToClosestMoveableTile();

    /**
     * Moves the units [unit] is carrying from [origin] to [destination], keeping them transported.
     * Deliberately does not use `MapUnit::canTransport`, which rejects passengers already aboard
     * a full carrier.
     */
    void teleportTransportedUnitsTo(tile::Tile& origin, tile::Tile& destination);

    void moveToTile(tile::Tile& destination, bool considerZoneOfControl = true);

    /**
     * Swaps this unit with the unit on [destination].
     * Precondition: this unit can swap-move to [destination], as determined by [canUnitSwapTo].
     */
    void swapMoveToTile(tile::Tile& destination, bool keepEscorting = false);

    /**
     * Designates whether we can enter [tile] without attacking.
     * DOES NOT designate whether we can reach [tile] in the current turn.
     *
     * @param includeOtherEscortUnit determines whether to also check the other escort unit.
     * @param carriedPayload passengers to count for a carrier (for [moveToTile] to pass the ones
     * snapshotted at the origin). When null, counts passengers on the carrier's current tile.
     */
    bool canMoveTo(const tile::Tile& tile,
                   bool assumeCanPassThrough = false,
                   bool allowSwap = false,
                   bool includeOtherEscortUnit = true,
                   const std::vector<MapUnit*>* carriedPayload = nullptr) const;

    std::optional<CannotMoveToReason> getCannotMoveToReason(
        const tile::Tile& tile,
        bool assumeCanPassThrough = false,
        bool allowSwap = false,
        bool includeOtherEscortUnit = true,
        const std::vector<MapUnit*>* carriedPayload = nullptr) const;

    /**
     * Returns whether this unit can pass through [tile].
     * Sometimes a tile can be passed through but not entered; use [canMoveTo] for entry checks.
     */
    bool canPassThrough(const tile::Tile& tile, bool includeOtherEscortUnit = true) const;

    std::optional<CannotMoveToReason> cannotPassThroughReason(
        const tile::Tile& tile,
        bool includeOtherEscortUnit = true) const;

    /**
     * @param includeOtherEscortUnit determines whether to also check the other escort unit.
     */
    PathsToTilesWithinTurn getDistanceToTiles(
        bool considerZoneOfControl = true,
        std::vector<std::optional<bool>>* passThroughCacheNew = nullptr,
        std::unordered_map<int, float>* movementCostCache = nullptr,
        bool includeOtherEscortUnit = true) const;

    PathsToTilesWithinTurn getDistanceToTiles(
        bool considerZoneOfControl,
        std::vector<std::optional<bool>>& passThroughCacheNew,
        std::unordered_map<int, float>& movementCostCache,
        bool includeOtherEscortUnit = true) const;

    /**
     * Gets a road path for the "Connect road" unit action. A valid path must include the
     * current tile.
     */
    std::optional<std::vector<tile::Tile*>> getRoadPath(tile::Tile& destinationTile) const;

    void clearPathfindingCache();

    // --- Enum helpers for CannotMoveToReason ---
    static const std::array<CannotMoveToReason, CANNOT_MOVE_TO_REASON_COUNT>&
    cannotMoveToReasonEntries();
    static const std::string& cannotMoveToReasonName(CannotMoveToReason reason);
    static CannotMoveToReason cannotMoveToReasonValueOf(std::string_view name);
    static std::optional<CannotMoveToReason> cannotMoveToReasonSafeValueOf(std::string_view name);

    // --- Runtime hook management ---
    /**
     * Registers `UnitMovement` and `MovementCost` callbacks on lower-layer hook registries
     * (`MapUnit`, `TileMap`, `BaseUnit`, `PathingMap`) while preserving any hooks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    bool canReachCommon(const tile::Tile& destination,
                        const std::function<bool(const tile::Tile&)>& specificFunction) const;

    /**
     * Returns whether we can perform a unit swap move to [reachableTile], given that it is
     * reachable in the current turn.
     */
    bool canUnitSwapToReachableTile(
        const tile::Tile& reachableTile,
        bool checkEscorted = true,
        const PathsToTilesWithinTurn* unitPaths = nullptr) const;

    bool hasValidExploredPathTo(
        const tile::Tile& destination,
        const PathsToTilesWithinTurn* precomputedPaths = nullptr) const;

    void swapMoveEscortPair(tile::Tile& destination);

    bool isCityCenterCannotEnter(const tile::Tile& tile) const;

    /** Owned passengers already aboard on the carrier's current tile. */
    std::vector<MapUnit*> snapshotTransportedPassengers() const;
    std::vector<std::shared_ptr<MapUnit>> snapshotTransportedPassengersShared() const;

    /**
     * A loaded carrier may only end its turn where the whole payload still fits in carrier slots.
     * City air slots are a separate pool; same-tile placement stays allowed.
     */
    bool carrierPayloadCannotEnter(const tile::Tile& tile,
                                   bool allowSwap,
                                   const std::vector<MapUnit*>* payload) const;

    /** Military or civilian unit standing on [tile] that a swap would move away. */
    const MapUnit* unitLeavingOnSwap(const tile::Tile& tile) const;

    /**
     * Checks whether destination transported aircraft plus [payload] (excluding departing swap
     * passengers and duplicates) fit into carrier slots.
     */
    bool carriedPayloadFits(const tile::Tile& tile,
                            const std::vector<MapUnit*>& payload,
                            bool allowSwap) const;

    std::optional<CannotMoveToReason> getAirUnitCannotMoveToReason(
        const tile::Tile& tile,
        const MapUnit& targetUnit) const;

    /** Can a paratrooper land at [destination] at [distance]? */
    bool canParadropOn(const tile::Tile& destination, int distance) const;

    bool unitSpecificAllowOcean() const;

    /**
     * Returns the set of tiles reached between [from] and [to] while ignoring foreign-border
     * diplomacy restrictions.
     */
    std::unordered_set<tile::Tile*> getPathBetweenTiles(tile::Tile& from, tile::Tile& to);

    pathingmap::PathingMap& getAStarPathing() const;
    pathingmap::PathingMap& getAStarPathingWithoutZoneControl() const;
    pathingmap::PathingMap& getAStarPathingWithoutEscort() const;
    pathingmap::PathingMap& getRoadPathing() const;

    UnitMovement& movementFor(MapUnit& target) const;

    mutable PathfindingCache pathfindingCache_;
    mutable std::mutex lazyMutex_;
    mutable std::unique_ptr<pathingmap::PathingMap> aStarPathing_;
    mutable std::unique_ptr<pathingmap::PathingMap> aStarPathingWithoutZoneControl_;
    mutable std::unique_ptr<pathingmap::PathingMap> aStarPathingWithoutEscort_;
    mutable std::unique_ptr<pathingmap::PathingMap> roadPathing_;
};

std::ostream& operator<<(std::ostream& os, UnitMovement::CannotMoveToReason reason);
void to_json(nlohmann::json& j, UnitMovement::CannotMoveToReason reason);
void from_json(const nlohmann::json& j, UnitMovement::CannotMoveToReason& reason);

} // namespace unciv::logic::map::mapunit::movement
