#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace unciv::logic::automation::unit {

/**
 * Evaluates and ranks candidate map tiles for founding a new city with a settler-capable unit.
 *
 * Mirrors `com.unciv.logic.automation.unit.CityLocationTileRanker` 1:1, preserving explored-tile
 * visibility and unexplored-ring estimation semantics from the upstream view layer.
 */
class CityLocationTileRanker {
public:
    CityLocationTileRanker() = delete;

    /**
     * Result container holding the ranked tile map alongside the best reachable city site
     * and its score.
     *
     * Mirrors `CityLocationTileRanker.BestTilesToFoundCity` 1:1.
     */
    class BestTilesToFoundCity {
    public:
        gdx::OrderedMap<map::tile::Tile*, float> tileRankMap;
        map::tile::Tile* bestTile = nullptr;
        float bestTileRank = 0.0f;

        BestTilesToFoundCity() = default;
    };

    /**
     * Optional runtime callbacks decoupling `CityLocationTileRanker` from `Automation`.
     * When unset, built-in fallback implements the exact `Automation.rankStatsValue` formula.
     */
    struct RuntimeHooks {
        /** Mirrors `Automation.rankStatsValue(stats, civ)`. */
        std::function<float(const models::stats::Stats& stats,
                            const unciv::logic::civilization::Civilization& civ)>
            rankStatsValue;
    };

    /**
     * Returns a map of candidate tiles to their ranking plus the highest-valued reachable tile
     * and its score.
     *
     * Mirrors `fun getBestTilesToFoundCity(unit, distanceToSearch = null, minimumValue)`.
     */
    static BestTilesToFoundCity getBestTilesToFoundCity(
        map::mapunit::MapUnit& unit,
        std::optional<int> distanceToSearch,
        float minimumValue);

    /** Convenience overload using default `distanceToSearch = std::nullopt`. */
    static BestTilesToFoundCity getBestTilesToFoundCity(
        map::mapunit::MapUnit& unit,
        float minimumValue);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static bool canSettleTile(const map::tile::Tile& tile,
                              const unciv::logic::civilization::Civilization& civ,
                              const std::vector<unciv::logic::city::City*>& nearbyCities);

    static float rankTileToSettle(map::tile::Tile& newCityTile,
                                  const unciv::logic::civilization::Civilization& civ,
                                  const std::vector<unciv::logic::city::City*>& nearbyCities,
                                  std::unordered_map<map::tile::Tile*, float>& baseTileMap,
                                  float unexploredTilePrior = 0.0f);

    static float getDistanceToCityModifier(const map::tile::Tile& newCityTile,
                                           const std::vector<unciv::logic::city::City*>& nearbyCities,
                                           const unciv::logic::civilization::Civilization& civ);

    static float rankTile(
        map::tile::Tile& rankTile,
        const unciv::logic::civilization::Civilization& civ,
        bool onCoast,
        std::unordered_set<const models::ruleset::tile::TileResource*>& newUniqueLuxuryResources,
        std::unordered_map<map::tile::Tile*, float>& baseTileMap);
};

} // namespace unciv::logic::automation::unit
