#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace unciv::logic::map::mapunit {

/**
 * Per-unit transient cache of movement, tile-entry, improvement, and aura uniques.
 *
 * Keeps hot pathfinding loops (`getMovementCostBetweenAdjacentTiles`,
 * `getDistanceToTilesWithinTurn`, `getShortestPath`, `canReach`) fast by precomputing
 * boolean flags and categorized double-movement terrain entries whenever unit uniques change.
 *
 * Mirrors `com.unciv.logic.map.mapunit.MapUnitCache` 1:1.
 */
class MapUnitCache {
public:
    /** Used for `getMovementCostBetweenAdjacentTiles` only, based on order of testing. */
    enum class DoubleMovementTerrainTarget {
        Feature,
        Base,
        Hill,
        Filter
    };

    /** Cached double-movement terrain rule pairing its classification with the granting [Unique]. */
    class DoubleMovement {
    public:
        DoubleMovementTerrainTarget terrainTarget = DoubleMovementTerrainTarget::Filter;
        models::ruleset::unique::Unique unique;

        DoubleMovement() = default;
        DoubleMovement(DoubleMovementTerrainTarget target,
                       models::ruleset::unique::Unique uniqueObj)
            : terrainTarget(target), unique(std::move(uniqueObj)) {}

        bool operator==(const DoubleMovement& other) const = default;
        bool operator!=(const DoubleMovement& other) const = default;
    };

    // Performance flags for getMovementCostBetweenAdjacentTiles
    bool ignoresTerrainCost = false;
    bool ignoresZoneOfControl = false;
    bool allTilesCosts1 = false;
    bool canMoveOnWater = false;
    bool canPassThroughImpassableTiles = false;
    bool roughTerrainPenalty = false;

    /** `true` if movement is 0 _or_ the unit has `UniqueType::CannotMove`. */
    bool cannotMove = false;

    /**
     * If set, causes an early exit in `getMovementCostBetweenAdjacentTiles`:
     * no double-movement uniques, `roughTerrainPenalty`, or `ignoreHillMovementCost`.
     */
    bool noTerrainMovementUniques = false;

    /** If set, causes a second early exit in `getMovementCostBetweenAdjacentTiles`. */
    bool noBaseTerrainOrHillDoubleMovementUniques = false;

    /** If set, skips `tile.matchesFilter` tests for double movement in `getMovementCostBetweenAdjacentTiles`. */
    bool noFilteredDoubleMovementUniques = false;

    /** Mod-friendly cache of double-movement terrains keyed by terrain/filter parameter. */
    std::unordered_map<std::string, DoubleMovement> doubleMovementInTerrain;

    bool canEnterIceTiles = false;
    bool cannotEmbark = false;
    bool cannotEnterOceanTiles = false;
    bool canEnterForeignTerrain = false;
    bool canEnterCityStates = false;
    std::optional<float> costToDisembark;
    std::optional<float> costToEmbark;

    /** Map where the key represents the tileFilter, and the value is how far away the tile could be. */
    std::unordered_map<std::string, int> paradropDestinationTileFilters;

    bool hasUniqueToBuildImprovements = false; // Not canBuildImprovements to avoid confusion
    bool hasUniqueToCreateWaterImprovements = false;

    bool hasStrengthBonusInRadiusUnique = false;
    bool hasCitadelPlacementUnique = false;

    models::ruleset::unique::GameContext state = models::ruleset::unique::GameContext::emptyState();

    explicit MapUnitCache(MapUnit& mapUnitRef) noexcept;
    explicit MapUnitCache(MapUnit* mapUnitPtr) noexcept;
    MapUnitCache(const MapUnitCache&) = default;
    MapUnitCache& operator=(const MapUnitCache&) = default;
    MapUnitCache(MapUnitCache&&) noexcept = default;
    MapUnitCache& operator=(MapUnitCache&&) noexcept = default;
    ~MapUnitCache() = default;

    /** Rebinds the owning [MapUnit] pointer after a copy or move of the parent [MapUnit]. */
    void rebindMapUnit(MapUnit& mapUnitRef) noexcept { mapUnit_ = &mapUnitRef; }
    MapUnit* getMapUnitPtr() const noexcept { return mapUnit_; }

    /** Recomputes all cached flags, double-movement entries, embark costs, and `state`. */
    void updateUniques();

    /**
     * Set of all [UniqueType] values affecting unit movement caching and pathfinding invalidation.
     * Mirrors `MapUnitCache.Companion.UnitMovementUniques`.
     */
    static const gdx::OrderedSet<models::ruleset::unique::UniqueType>& unitMovementUniques();
    static const gdx::OrderedSet<models::ruleset::unique::UniqueType> UnitMovementUniques;

    static const std::string& doubleMovementTerrainTargetName(DoubleMovementTerrainTarget target);

private:
    MapUnit* mapUnit_ = nullptr;
};

std::ostream& operator<<(std::ostream& os, MapUnitCache::DoubleMovementTerrainTarget target);

} // namespace unciv::logic::map::mapunit
