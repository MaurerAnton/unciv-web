#pragma once

#include "unciv/ForwardDecls.hpp"

#include <functional>
#include <optional>
#include <vector>

namespace unciv::logic::map {

/**
 * Centralized pathfinding utilities built on `AStar`, including road-construction pathing
 * and civilization-level / unit-level tile connectivity.
 *
 * Mirrors `com.unciv.logic.map.MapPathing` 1:1.
 */
class MapPathing {
public:
    /**
     * Optional runtime callbacks decoupling `MapPathing` from higher-layer logic types
     * (`Civilization`, `MapUnit`, `TileImprovementFunctions`) so headers remain acyclic.
     *
     * Callbacks overlapping with `TileResource::RuntimeHooks` or `BaseUnit::RuntimeHooks`
     * automatically fall back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `tile.hasRoadConnection(civ, mustBeUnpillaged)`. */
        std::function<bool(const tile::Tile& tile,
                           const civilization::Civilization& civ,
                           bool mustBeUnpillaged)>
            hasRoadConnection;

        /** Mirrors `tile.hasRailroadConnection(mustBeUnpillaged)`. */
        std::function<bool(const tile::Tile& tile, bool mustBeUnpillaged)> hasRailroadConnection;

        /** Mirrors `civ.hasExplored(tile)`. */
        std::function<bool(const civilization::Civilization& civ, const tile::Tile& tile)>
            civHasExplored;

        /** Mirrors `tile.canCivPassThrough(civ)`. */
        std::function<bool(const tile::Tile& tile, const civilization::Civilization& civ)>
            canCivPassThrough;

        /** Mirrors `tile.improvementFunctions.canBuildImprovement(improvement, state)`. */
        std::function<bool(const tile::Tile& tile,
                           const models::ruleset::tile::TileImprovement& improvement,
                           const models::ruleset::unique::GameContext& state)>
            canBuildImprovement;

        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const civilization::Civilization& civ)>
            getCivState;
    };

    MapPathing() = delete;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /**
     * Movement cost heuristic for worker road pathing: prefers tiles already connected by roads
     * or railroads (cost 0.5f) over unconnected tiles (cost 1.0f), ignoring river penalties.
     *
     * Mirrors `internal fun roadPreferredMovementCost(civ: Civilization, from: Tile, to: Tile): Float`.
     */
    static float roadPreferredMovementCost(const civilization::Civilization& civ,
                                           const tile::Tile& from,
                                           const tile::Tile& to);

    /**
     * Determines whether [tile] can be traversed as part of a worker road path for [civ].
     *
     * Mirrors `fun isValidRoadPathTile(civ: Civilization, tile: Tile): Boolean`.
     */
    static bool isValidRoadPathTile(const civilization::Civilization& civ,
                                    const tile::Tile& tile);

    /**
     * Calculates the optimal path for road construction between [startTile] and [endTile]
     * using `AStar`.
     *
     * @return Ordered list of tiles from [startTile] to [endTile], or `std::nullopt` if none exists.
     */
    static std::optional<std::vector<tile::Tile*>> getRoadPath(
        const civilization::Civilization& civ,
        tile::Tile& startTile,
        tile::Tile& endTile);

    /**
     * Calculates an optimal path between [startTile] and [endTile] for [unit] using `AStar`.
     *
     * Mirrors `private fun getPath(unit, startTile, endTile, predicate, cost, heuristic)`.
     * @return Ordered list of tiles from [startTile] to [endTile], or `std::nullopt` if none exists.
     */
    static std::optional<std::vector<tile::Tile*>> getPath(
        const mapunit::MapUnit& unit,
        tile::Tile& startTile,
        tile::Tile& endTile,
        const std::function<bool(const mapunit::MapUnit&, const tile::Tile&)>& predicate,
        const std::function<float(const mapunit::MapUnit&, const tile::Tile&, const tile::Tile&)>&
            cost,
        const std::function<float(const mapunit::MapUnit&, const tile::Tile&, const tile::Tile&)>&
            heuristic);

    /** Default unit-cost function (`1.0f`) used by `getConnection`. */
    static float defaultConnectionCost(const civilization::Civilization& civ,
                                       const tile::Tile& from,
                                       const tile::Tile& to) noexcept;

    /** Default aerial-distance heuristic used by `getConnection`. */
    static float defaultConnectionHeuristic(const civilization::Civilization& civ,
                                            const tile::Tile& from,
                                            const tile::Tile& to);

    /**
     * Gets a connection from [startTile] to [endTile] using `AStar` parameterized by [civ].
     *
     * Mirrors `fun getConnection(civ, startTile, endTile, predicate, cost, heuristic)`.
     * @return Ordered list of tiles from [startTile] to [endTile], or `std::nullopt` if none exists.
     */
    static std::optional<std::vector<tile::Tile*>> getConnection(
        const civilization::Civilization& civ,
        tile::Tile& startTile,
        tile::Tile& endTile,
        const std::function<bool(const civilization::Civilization&, const tile::Tile&)>& predicate,
        const std::function<float(const civilization::Civilization&,
                                  const tile::Tile&,
                                  const tile::Tile&)>& cost = defaultConnectionCost,
        const std::function<float(const civilization::Civilization&,
                                  const tile::Tile&,
                                  const tile::Tile&)>& heuristic = defaultConnectionHeuristic);
};

} // namespace unciv::logic::map
