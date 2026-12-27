#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityFocus.hpp"
#include "unciv/logic/city/CityStats.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

// Forward declarations for higher-layer view wrappers in their exact upstream namespace.
namespace unciv::view {
class CivView;
class ForeignCivView;
class TileView;
} // namespace unciv::view

namespace unciv::logic::automation {

/**
 * Qualitative assessment of another civilization's military force relative to our own.
 *
 * Mirrors `com.unciv.logic.automation.ThreatLevel` 1:1 in exact declaration order.
 */
enum class ThreatLevel {
    VeryLow = 0,
    Low = 1,
    Medium = 2,
    High = 3,
    VeryHigh = 4
};

inline constexpr std::size_t THREAT_LEVEL_COUNT = 5;

/** Companion utilities, lookup helpers, and JSON serialization for [ThreatLevel]. */
class ThreatLevelUtil {
public:
    static const std::array<ThreatLevel, THREAT_LEVEL_COUNT>& entries();
    static const std::array<ThreatLevel, THREAT_LEVEL_COUNT>& values();

    static const std::string& name(ThreatLevel level);
    static int ordinal(ThreatLevel level) noexcept;

    static ThreatLevel valueOf(std::string_view levelName);
    static std::optional<ThreatLevel> safeValueOf(std::string_view levelName);
    static bool isValid(std::string_view levelName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(ThreatLevel level);
    static ThreatLevel fromJson(const nlohmann::json& j);
};

const std::string& threatLevelName(ThreatLevel level);
int threatLevelOrdinal(ThreatLevel level) noexcept;
ThreatLevel threatLevelValueOf(std::string_view levelName);
std::optional<ThreatLevel> threatLevelSafeValueOf(std::string_view levelName);
std::ostream& operator<<(std::ostream& os, ThreatLevel level);
void to_json(nlohmann::json& j, ThreatLevel level);
void from_json(const nlohmann::json& j, ThreatLevel& level);

/**
 * Core AI evaluation helpers: citizen work & specialist ranking, military unit selection,
 * barbarian fear heuristic, strategic resource rationing, threat assessment, tile ranking,
 * and `CreatesOneImprovement` tile placement selection.
 *
 * Mirrors `com.unciv.logic.automation.Automation` 1:1.
 */
class Automation {
public:
    Automation() = delete;

    /**
     * Optional runtime callbacks allowing higher-layer `unciv::view::*` overloads to unwrap
     * views without creating a circular dependency from `logic::automation` to `view`.
     */
    struct RuntimeHooks {
        /** Mirrors `civView.getCiv()`. */
        std::function<const logic::civilization::Civilization*(const view::CivView&)>
            getCivViewCiv;

        /** Mirrors `foreignCivView.getCiv()`. */
        std::function<const logic::civilization::Civilization*(const view::ForeignCivView&)>
            getForeignCivViewCiv;

        /** Mirrors `tileView.unwrap()`. */
        std::function<const map::tile::Tile*(const view::TileView&)> getTileViewTile;
    };

    /**
     * Precomputed city-level constants for [rankStatsForCityWork], avoiding redundant unique
     * queries and [logic::city::CityStats] lookups when ranking many tiles/specialists in one pass.
     *
     * Mirrors `Automation.CityWorkRankingContext` 1:1.
     */
    class CityWorkRankingContext {
    public:
        const logic::city::City& city;
        logic::city::CityFocus cityAIFocus = logic::city::CityFocus::NoFocus;
        const logic::city::CityStats& cityStatsObj;
        const models::ruleset::IConstruction& currentConstruction;
        bool isPerpetualConstruction = false;
        bool allTechsAreResearched = false;
        bool isSmallCity = false;
        bool civGoldNegative = false;
        int civHappiness = 0;
        bool isAI = false;
        float foodToNextPopThreshold = 0.0f;
        bool growthNullified = false;
        float growthMultiplier = 1.0f;
        float specialistHappinessBonus = 0.0f;

        explicit CityWorkRankingContext(const logic::city::City& cityRef);

        float getFoodModWeight(float surplusFood) const noexcept;
    };

    static float rankTileForCityWork(const map::tile::Tile& tile, const logic::city::City& city);

    static float rankSpecialist(const std::string& specialist, const logic::city::City& city);
    static float rankSpecialist(const std::string& specialist,
                                const CityWorkRankingContext& context);

    static float rankStatsForCityWork(const models::stats::Stats& stats,
                                      const logic::city::City& city,
                                      bool areWeRankingSpecialist);
    static float rankStatsForCityWork(const models::stats::Stats& stats,
                                      const CityWorkRankingContext& context,
                                      bool areWeRankingSpecialist);

    static void tryTrainMilitaryUnit(logic::city::City& city);

    static const models::ruleset::unit::BaseUnit* chooseMilitaryUnit(
        const logic::city::City& city,
        const std::vector<const models::ruleset::unit::BaseUnit*>& availableUnits);

    /** Determines whether [civInfo] should be allocating military to fending off barbarians. */
    static bool afraidOfBarbarians(const logic::civilization::Civilization& civInfo);
    static bool afraidOfBarbarians(const view::CivView& civView);

    /** Checks resource scarcity making a construction undesirable. */
    static bool allowAutomatedConstruction(
        const logic::civilization::Civilization& civInfo,
        const logic::city::City& city,
        const models::ruleset::INonPerpetualConstruction& construction);
    static bool allowAutomatedConstruction(
        const view::CivView& civView,
        const logic::city::City& city,
        const models::ruleset::INonPerpetualConstruction& construction);

    /**
     * Determines whether the AI should be willing to spend strategic resources to build
     * [construction] for [civInfo], assuming we are actually able to do so.
     */
    static bool allowSpendingResource(
        const logic::civilization::Civilization& civInfo,
        const models::ruleset::INonPerpetualConstruction& construction,
        const logic::city::City* cityInfo = nullptr);
    static bool allowSpendingResource(
        const view::CivView& civView,
        const models::ruleset::INonPerpetualConstruction& construction,
        const logic::city::City* cityInfo = nullptr);

    static ThreatLevel threatAssessment(const logic::civilization::Civilization& assessor,
                                        const logic::civilization::Civilization& assessed);
    static ThreatLevel threatAssessment(const view::CivView& assessorView,
                                        const view::ForeignCivView& assessedView);

    /** Support `UniqueType::CreatesOneImprovement` unique - find best tile for placement automation. */
    static map::tile::Tile* getTileForConstructionImprovement(
        const logic::city::City& city,
        const models::ruleset::tile::TileImprovement& improvement);

    /** Ranks a tile for any purpose except the expansion algorithm of cities. */
    static float rankTile(const map::tile::Tile& tile,
                          const logic::civilization::Civilization& civInfo);
    static float rankTile(const view::TileView& tileView, const view::CivView& civView);

    static float rankStatsValue(const models::stats::Stats& stats,
                                const logic::civilization::Civilization& civInfo);
    static float rankStatsValue(const models::stats::Stats& stats, const view::CivView& civView);

    /**
     * Wires `Automation` callbacks into `CityPopulationManager::RuntimeHooks` and
     * `City::RuntimeHooks` while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static bool improvementIsRemovable(const logic::city::City& city, const map::tile::Tile& tile);
};

} // namespace unciv::logic::automation
