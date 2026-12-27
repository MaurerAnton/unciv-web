#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::map::tile {

/**
 * Sums all [models::stats::Stats] entries in a labelled stats breakdown list.
 * Mirrors `@Readonly fun List<Pair<String, Stats>>.toStats(): Stats`.
 */
models::stats::Stats toStats(
    const std::vector<std::pair<std::string, models::stats::Stats>>& breakdown);

/**
 * Computes tile yields, source-by-source yield breakdowns, percentage modifiers,
 * starting-location scores, and improvement stat deltas for a [Tile].
 *
 * Mirrors `com.unciv.logic.map.tile.TileStatFunctions` 1:1.
 */
class TileStatFunctions {
public:
    /**
     * Yield category bucket used when applying tile percentage modifiers.
     * Mirrors `TileStatFunctions.TilePercentageCategory` 1:1.
     */
    enum class TilePercentageCategory {
        Terrain = 0,
        Improvement = 1,
        Road = 2
    };

    Tile& tile;

    explicit TileStatFunctions(Tile& tileRef) noexcept : tile(tileRef) {}
    TileStatFunctions(const TileStatFunctions& other) noexcept : tile(other.tile) {}
    TileStatFunctions& operator=(const TileStatFunctions&) = delete;
    TileStatFunctions(TileStatFunctions&& other) noexcept : tile(other.tile) {}
    TileStatFunctions& operator=(TileStatFunctions&&) = delete;
    ~TileStatFunctions() = default;

    /** Clears the lazily cached River terrain pointer (e.g. when `tile.ruleset` changes). */
    void invalidateCache() const noexcept {
        riverTerrainCached_ = false;
        riverTerrainCache_ = nullptr;
    }

    /**
     * Computes final tile yields using `tile.getCity()` as the city context.
     * Mirrors `@Readonly fun getTileStats(observingCiv: Civilization?): Stats`.
     */
    models::stats::Stats getTileStats(
        const civilization::Civilization* observingCiv) const;

    /**
     * Computes final tile yields including percentage modifiers for terrain, improvement, and road.
     * Mirrors `@Readonly fun getTileStats(city: City?, observingCiv: Civilization?): Stats`.
     */
    models::stats::Stats getTileStats(
        const city::City* city,
        const civilization::Civilization* observingCiv) const;

    /**
     * Computes the labelled, non-empty, cloned breakdown of flat tile yields before percentage scaling.
     * Mirrors `@Readonly fun getTileStatsBreakdown(city: City?, observingCiv: Civilization?)`.
     */
    std::vector<std::pair<std::string, models::stats::Stats>> getTileStatsBreakdown(
        const city::City* city,
        const civilization::Civilization* observingCiv) const;

    /**
     * Computes the basic terrain stats breakdown to start off [getTileStats] or [getTileStartScore],
     * returning an independently mutable list.
     * Mirrors `@Readonly fun getTerrainStatsBreakdown(gameContext: GameContext = GameContext())`.
     */
    std::vector<std::pair<std::string, models::stats::Stats>> getTerrainStatsBreakdown(
        const models::ruleset::unique::GameContext& gameContext =
            models::ruleset::unique::GameContext()) const;

    /**
     * Computes percentage yield bonuses bucketed by [TilePercentageCategory] (`Terrain`, `Improvement`, `Road`).
     * Mirrors `@Readonly fun getTilePercentageStats(observingCiv: Civilization?, city: City?)`.
     */
    std::map<TilePercentageCategory, models::stats::Stats> getTilePercentageStats(
        const civilization::Civilization* observingCiv,
        const city::City* city) const;

    /**
     * Scores this tile as a potential starting/settling location considering tiles within distance 2,
     * hills, rivers, mountains, and coastal adjacency.
     * Mirrors `fun getTileStartScore(cityCenterMinStats: Stats): Float`.
     */
    float getTileStartScore(const models::stats::Stats& cityCenterMinStats) const;

    /**
     * Returns the extra stats gained if this tile switched to [improvement]
     * (may be negative if switching to a worse improvement).
     * Mirrors `@Readonly fun getStatDiffForImprovement(...)`.
     */
    models::stats::Stats getStatDiffForImprovement(
        const models::ruleset::tile::TileImprovement& improvement,
        const civilization::Civilization& observingCiv,
        const city::City* city,
        const models::stats::Stats* currentTileStats = nullptr) const;

private:
    const models::ruleset::tile::Terrain* getRiverTerrain() const;

    static models::stats::Stats missingFromMinimum(const models::stats::Stats& current,
                                                   const models::stats::Stats& minimumStats);

    static std::vector<std::pair<std::string, models::stats::Stats>> getSingleTerrainStats(
        const models::ruleset::tile::Terrain& terrain,
        const models::ruleset::unique::GameContext& gameContext);

    float getTileStartYield(const models::stats::Stats& minimumStats) const;

    models::stats::Stats getExtraImprovementStats(
        const models::ruleset::tile::TileImprovement& improvement,
        const civilization::Civilization& observingCiv,
        const city::City* city) const;

    mutable bool riverTerrainCached_ = false;
    mutable const models::ruleset::tile::Terrain* riverTerrainCache_ = nullptr;
};

} // namespace unciv::logic::map::tile
