#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <concepts>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::logic::city {

/**
 * Hierarchical stat breakdown node used by [CityStats] to store per-source
 * base stats and percentage bonuses.
 *
 * Mirrors `com.unciv.logic.city.StatTreeNode` 1:1.
 */
class StatTreeNode {
public:
    gdx::OrderedMap<std::string, StatTreeNode> children;

    StatTreeNode() = default;
    StatTreeNode(const StatTreeNode&) = default;
    StatTreeNode& operator=(const StatTreeNode&) = default;
    StatTreeNode(StatTreeNode&&) noexcept = default;
    StatTreeNode& operator=(StatTreeNode&&) noexcept = default;
    ~StatTreeNode() = default;

    /** Sets a single stat value directly on this node's inner stats. */
    void setInnerStat(models::stats::Stat stat, float value);

    /** Adds [newStats] at the child path given by [hierarchyList], ignoring null or empty stats. */
    void addStats(const models::stats::Stats* newStats,
                  const std::vector<std::string>& hierarchyList);

    /** Reference convenience overload of `addStats`. */
    void addStats(const models::stats::Stats& newStats,
                  const std::vector<std::string>& hierarchyList);

    /** Optional convenience overload of `addStats`. */
    void addStats(const std::optional<models::stats::Stats>& newStats,
                  const std::vector<std::string>& hierarchyList);

    /** Variadic overload mirroring `fun addStats(newStats: Stats?, vararg hierarchyList: String)`. */
    template <typename... Args>
        requires (sizeof...(Args) == 0 || (std::convertible_to<Args, std::string> && ...))
    void addStats(const models::stats::Stats* newStats, Args&&... hierarchy) {
        std::vector<std::string> hierarchyList;
        hierarchyList.reserve(sizeof...(Args));
        (hierarchyList.emplace_back(std::forward<Args>(hierarchy)), ...);
        addStats(newStats, hierarchyList);
    }

    template <typename... Args>
        requires (sizeof...(Args) == 0 || (std::convertible_to<Args, std::string> && ...))
    void addStats(const models::stats::Stats& newStats, Args&&... hierarchy) {
        std::vector<std::string> hierarchyList;
        hierarchyList.reserve(sizeof...(Args));
        (hierarchyList.emplace_back(std::forward<Args>(hierarchy)), ...);
        addStats(&newStats, hierarchyList);
    }

    template <typename... Args>
        requires (sizeof...(Args) == 0 || (std::convertible_to<Args, std::string> && ...))
    void addStats(const std::optional<models::stats::Stats>& newStats, Args&&... hierarchy) {
        if (!newStats.has_value()) {
            return;
        }
        std::vector<std::string> hierarchyList;
        hierarchyList.reserve(sizeof...(Args));
        (hierarchyList.emplace_back(std::forward<Args>(hierarchy)), ...);
        addStats(&(*newStats), hierarchyList);
    }

    /** Merges [otherTree] recursively into this node. */
    void add(const StatTreeNode& otherTree);

    /** Deep-clones this node and all descendant nodes. */
    StatTreeNode clone() const;

    /** Computes the aggregate sum of `innerStats` and all descendant nodes. */
    models::stats::Stats totalStats() const;
    models::stats::Stats getTotalStats() const { return totalStats(); }

    const std::optional<models::stats::Stats>& getInnerStats() const noexcept {
        return innerStats_;
    }

    bool operator==(const StatTreeNode& other) const = default;
    bool operator!=(const StatTreeNode& other) const = default;

private:
    void addInnerStats(const models::stats::Stats& stats);
    void addStatsAtDepth(const models::stats::Stats& newStats,
                         const std::vector<std::string>& hierarchyList,
                         std::size_t depth);

    std::optional<models::stats::Stats> innerStats_;
};

/**
 * Holds and calculates [models::stats::Stats] and happiness breakdowns for a [City].
 *
 * No field needs to be saved, all are calculated on the fly, so its field in [City]
 * is transient and not part of GameInfo serialization.
 *
 * Mirrors `com.unciv.logic.city.CityStats` 1:1.
 */
class CityStats {
public:
    /** Non-owning pointer to the owning [City] (rebound on `City` copy/move). */
    City* city = nullptr;

    // --- Transient calculated fields ---

    StatTreeNode baseStatTree;
    StatTreeNode statPercentBonusTree;

    /** Computed from `baseStatTree` and `statPercentBonusTree` for player UI breakdown. */
    models::stats::StatMap finalStatList;

    gdx::OrderedMap<std::string, float> happinessList;
    models::stats::Stats statsFromTiles;

    /** Cached total city yields so callers do not recompute on every query. */
    models::stats::Stats currentCityStats;

    // --- Lifecycle ---

    explicit CityStats(City* cityPtr = nullptr) noexcept : city(cityPtr) {}
    explicit CityStats(City& cityRef) noexcept : city(&cityRef) {}
    CityStats(const CityStats&) = default;
    CityStats& operator=(const CityStats&) = default;
    CityStats(CityStats&&) noexcept = default;
    CityStats& operator=(CityStats&&) noexcept = default;
    ~CityStats() = default;

    bool isCityInitialized() const noexcept { return city != nullptr; }
    City& getCity();
    const City& getCity() const;

    // --- Pure / readonly queries ---

    /** Conversion ratio when converting city production into [stat] (base 0.25f). */
    float getStatConversionRate(models::stats::Stat stat) const;

    /** Computes growth-only food bonuses for positive [totalFood] surplus. */
    models::stats::StatMap getGrowthBonus(float totalFood) const;

    /** Returns true if this annexed city incurs extra occupation unhappiness. */
    bool hasExtraAnnexUnhappiness() const;

    /** Computes per-specialist yields including city/civ specialist uniques. */
    models::stats::Stats getStatsOfSpecialist(const std::string& specialistName) const;

    /** Checks whether the city is connected to the capital via [roadType] (or any medium if not Railroad). */
    bool isConnectedToCapital(map::tile::RoadStatus roadType) const;

    /** Highest [RoadStatus] among mediums connecting this city to the capital, or `RoadStatus::None`. */
    map::tile::RoadStatus getRoadTypeOfConnectionToCapital() const;

    /** Whether excess [food] converts into production while building [currentConstruction]. */
    bool canConvertFoodToProduction(float food,
                                    const models::ruleset::IConstruction& currentConstruction) const;

    /**
     * Calculates conversion of excess [food] to production when
     * `UniqueType::ConvertFoodToProductionWhenConstructed` is at the front of the build queue.
     */
    static float getProductionFromExcessiveFood(float food) noexcept;

    // --- State-changing methods ---

    /** Recomputes [statsFromTiles] across city center, worked tiles, and yield-without-population tiles. */
    void updateTileStats();

    /**
     * Recomputes [happinessList] from difficulty, population, specialists, buildings,
     * tile yields, uniques, and positive happiness percentage modifiers.
     */
    void updateCityHappiness(const StatTreeNode& statsFromBuildings);
    void updateCityHappiness(const StatTreeNode& statsFromBuildings,
                             const models::stats::Stats& statsFromSpecialists,
                             const StatTreeNode& statsFromUniquesBySource);

    /**
     * Recalculates tile stats (optional), base stats, percent bonuses, happiness,
     * final stat breakdown, [currentCityStats], and optionally civ-level next-turn stats.
     *
     * Passing `currentConstruction == nullptr` defaults to `city.cityConstructions.getCurrentConstruction()`.
     */
    void update(const models::ruleset::IConstruction* currentConstruction = nullptr,
                bool updateTileStatsFlag = true,
                bool updateCivStats = true,
                bool calculateGrowthModifiers = true);

    void update(const models::ruleset::IConstruction& currentConstruction,
                bool updateTileStatsFlag = true,
                bool updateCivStats = true,
                bool calculateGrowthModifiers = true);

private:
    models::stats::Stats getStatsFromTradeRoute() const;
    std::optional<models::stats::Stats> getStatsFromProduction(float production) const;
    std::optional<models::stats::Stats> getStatPercentBonusesFromRailroad() const;
    std::optional<models::stats::Stats> getStatPercentBonusesFromPuppetCity() const;
    models::stats::Stats getStatsFromSpecialists(
        const models::Counter<std::string>& specialists) const;
    StatTreeNode getStatsFromUniquesBySource() const;
    static std::optional<models::stats::Stats> getStatPercentBonusesFromGoldenAge(
        bool isGoldenAge);
    StatTreeNode getStatsPercentBonusesFromUniquesBySource(
        const models::ruleset::IConstruction& currentConstruction) const;
    std::optional<models::stats::Stats> getStatPercentBonusesFromUnitSupply() const;
    bool constructionMatchesFilter(const models::ruleset::IConstruction& construction,
                                   std::string_view filter) const;
    float getBuildingMaintenanceCosts() const;

    void updateBaseStatList(const StatTreeNode& statsFromBuildings,
                            const models::stats::Stats& statsFromSpecialists,
                            const StatTreeNode& statsFromUniquesBySource);
    StatTreeNode getStatPercentBonusList(
        const models::ruleset::IConstruction& currentConstruction) const;
    void updateStatPercentBonusList(const models::ruleset::IConstruction& currentConstruction);
    void updateFinalStatList(const models::ruleset::IConstruction& currentConstruction,
                             bool calculateGrowthModifiers = true);
    float calcFoodEaten() const;
};

} // namespace unciv::logic::city
