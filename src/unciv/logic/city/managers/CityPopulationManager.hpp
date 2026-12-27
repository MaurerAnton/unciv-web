#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::city::managers {

/**
 * Manages a city's population count, food storage, starvation/growth turns,
 * specialist allocations, and automatic citizen assignment/unassignment.
 *
 * Mirrors `com.unciv.logic.city.managers.CityPopulationManager : IsPartOfGameInfoSerialization` 1:1.
 */
class CityPopulationManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Optional runtime callbacks decoupling `CityPopulationManager` from complete `City`,
     * `CityStats`, `CityConstructions`, `Civilization`, `GameInfo`, and `Automation` definitions
     * so header dependencies remain acyclic.
     *
     * Overlapping callbacks automatically fall back to `CityResources::RuntimeHooks`,
     * `CityExpansionManager::RuntimeHooks`, `GreatPersonPointsBreakdown`,
     * `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`, `Building::RuntimeHooks`,
     * `Conditionals::RuntimeHooks`, `Unique::RuntimeHooks`, and
     * `UniqueTriggerActivation::RuntimeHooks` when left unset here.
     */
    struct RuntimeHooks {
        // --- Profiling ---
        /** Mirrors `Timers.timeThis(name, block)`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;

        // --- City ---
        /** Mirrors `city.civ`. */
        std::function<civilization::Civilization*(const City&)> getCityCiv;

        /** Mirrors `city.name`. */
        std::function<std::string(const City&)> getCityName;

        /** Mirrors `city.location`. */
        std::function<map::HexCoord(const City&)> getCityLocation;

        /** Mirrors `city.getCenterTile()`. */
        std::function<map::tile::Tile*(const City&)> getCityCenterTile;

        /** Mirrors `city.getWorkedTiles()`. */
        std::function<std::vector<map::tile::Tile*>(const City&)> getCityWorkedTiles;

        /** Mirrors `city.getWorkableTiles()`. */
        std::function<std::vector<map::tile::Tile*>(const City&)> getCityWorkableTiles;

        /** Mirrors `city.getWorkRange()`. */
        std::function<int(const City&)> getCityWorkRange;

        /** Mirrors `city.workTile(tile)`. */
        std::function<bool(City&, map::tile::Tile&)> workCityTile;

        /** Mirrors `city.stopWorkingTile(tile)`. */
        std::function<bool(City&, map::tile::Tile&)> stopCityWorkingTile;

        /** Mirrors `city.isStarving()`. */
        std::function<bool(const City&)> isCityStarving;

        /** Mirrors `city.isGrowing()`. */
        std::function<bool(const City&)> isCityGrowing;

        /** Mirrors `city.foodForNextTurn()`. */
        std::function<int(const City&)> getCityFoodForNextTurn;

        /** Mirrors `city.avoidGrowth`. */
        std::function<bool(const City&)> isCityAvoidGrowth;

        /** Mirrors `city.manualSpecialists`. */
        std::function<bool(const City&)> isCityManualSpecialists;

        /** Mirrors `city.shouldReassignPopulation = value`. */
        std::function<void(City&, bool shouldReassign)> setCityShouldReassignPopulation;

        /** Mirrors `city.currentGPPBonus = value`. */
        std::function<void(City&, int bonus)> setCityCurrentGPPBonus;

        /** Mirrors `city.getGreatPersonPercentageBonus()`. Defaults to `GreatPersonPointsBreakdown`. */
        std::function<int(const City&)> getCityGreatPersonPercentageBonus;

        /** Mirrors `&city.cityStats.currentCityStats` (mutable for incremental food update in loop). */
        std::function<models::stats::Stats*(City&)> getCityCurrentCityStats;

        /** Mirrors `city.cityStats.update(updateCivStats = ...)`. */
        std::function<void(City&, bool updateCivStats)> updateCityStats;

        /** Mirrors `city.cityConstructions.getBuiltBuildings()`. */
        std::function<std::vector<const models::ruleset::Building*>(const City&)>
            getCityBuiltBuildings;

        /** Mirrors `city.state`. */
        std::function<models::ruleset::unique::GameContext(const City&)> getCityState;

        /** Mirrors `city.forEachMatchingUnique(uniqueType, city.state, true, op)`. */
        std::function<void(
            const City&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCityMatchingUnique;

        /** Mirrors `city.matchesInFilter(filter)`. */
        std::function<bool(const City&, std::string_view filter)> cityMatchesInFilter;

        /** Mirrors `&city.religion`. */
        std::function<CityReligionManager*(City&)> getCityReligionManager;

        /** Optional const overload mirroring `&city.religion`. */
        std::function<const CityReligionManager*(const City&)> getCityReligionManagerConst;

        /** Optional direct override mirroring `city.religion.getFollowersOfMajorityReligion()`. */
        std::function<int(const City&)> getCityFollowersOfMajorityReligion;

        /** Optional direct override mirroring `city.religion.updatePressureOnPopulationChange(delta)`. */
        std::function<void(City&, int populationChangeAmount)>
            updateCityReligionPressureOnPopulationChange;

        // --- Civilization & GameInfo ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;

        /** Mirrors `gameInfo.speed.modifier`. */
        std::function<float(const GameInfo&)> getGameInfoSpeedModifier;

        /** Mirrors `gameInfo.getDifficulty().aiCityGrowthModifier`. */
        std::function<float(const GameInfo&)> getGameInfoAiCityGrowthModifier;

        /** Mirrors `gameInfo.isReligionEnabled()`. */
        std::function<bool(const GameInfo&)> isGameInfoReligionEnabled;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const civilization::Civilization&)> isCivCityState;

        /** Mirrors `civ.isHuman()`. */
        std::function<bool(const civilization::Civilization&)> isCivHuman;

        /** Mirrors `civ.addNotification(text, location, category, *icons)`. */
        std::function<void(
            civilization::Civilization&,
            const std::string& text,
            const std::vector<models::ruleset::unique::TriggerNotificationAction>& actions,
            models::ruleset::unique::TriggerNotificationCategory category,
            const std::vector<std::string>& icons)>
            addCivNotification;

        // --- Automation ---
        /** Mirrors `Automation.CityWorkRankingContext(city)` (opaque handle for one pass). */
        std::function<std::shared_ptr<void>(const City&)> createCityWorkRankingContext;

        /** Mirrors `Automation.rankStatsForCityWork(stats, rankingContext, areWeRankingSpecialist)`. */
        std::function<float(const models::stats::Stats& stats,
                            const std::shared_ptr<void>& rankingContext,
                            bool areWeRankingSpecialist)>
            rankStatsForCityWorkWithContext;

        /** Mirrors `Automation.rankSpecialist(specialist, rankingContext)`. */
        std::function<float(const std::string& specialist,
                            const std::shared_ptr<void>& rankingContext)>
            rankSpecialistWithContext;

        /** Mirrors `Automation.rankStatsForCityWork(stats, city, areWeRankingSpecialist)`. */
        std::function<float(const models::stats::Stats& stats,
                            const City& city,
                            bool areWeRankingSpecialist)>
            rankStatsForCityWork;

        /** Mirrors `Automation.rankTileForCityWork(tile, city)`. */
        std::function<float(const map::tile::Tile& tile, const City& city)> rankTileForCityWork;

        /** Mirrors `Automation.rankSpecialist(specialist, city)`. */
        std::function<float(const std::string& specialist, const City& city)> rankSpecialist;
    };

    /** Transient back-pointer to the owning [City] (`@Transient lateinit var city: City`). */
    City* city = nullptr;

    /** Current city population (mirrors `var population = 1`). */
    int population = 1;

    /** Stored food toward next population growth (`var foodStored = 0`). */
    int foodStored = 0;

    /** Currently assigned specialists keyed by specialist name. */
    models::Counter<std::string> specialistAllocations;

    CityPopulationManager() = default;
    CityPopulationManager(const CityPopulationManager&) = default;
    CityPopulationManager& operator=(const CityPopulationManager&) = default;
    CityPopulationManager(CityPopulationManager&&) noexcept = default;
    CityPopulationManager& operator=(CityPopulationManager&&) noexcept = default;
    ~CityPopulationManager() = default;

    bool isCityInitialized() const noexcept { return city != nullptr; }
    City& getCity();
    const City& getCity() const;

    int getPopulation() const noexcept { return population; }

    /** Mirrors `@Readonly fun getNewSpecialists() = specialistAllocations`. */
    const models::Counter<std::string>& getNewSpecialists() const noexcept {
        return specialistAllocations;
    }
    models::Counter<std::string>& getNewSpecialists() noexcept {
        return specialistAllocations;
    }

    // --- Pure / readonly queries ---

    /** Mirrors `fun clone(): CityPopulationManager`. */
    CityPopulationManager clone() const;

    /** Mirrors `@Readonly fun getNumberOfSpecialists() = getNewSpecialists().values.sum()`. */
    int getNumberOfSpecialists() const { return getNewSpecialists().sumValues(); }

    /** Population not assigned to worked tiles or specialist slots. */
    int getFreePopulation() const;

    /** Total food required to grow from `population` to `population + 1`. */
    int getFoodToNextPopulation() const;

    /** Turns until starvation loss; `std::nullopt` means infinity (not starving). */
    std::optional<int> getNumTurnsToStarvation() const;

    /** Turns until population growth; `std::nullopt` means infinity (not growing). */
    std::optional<int> getNumTurnsToNewPopulation() const;

    /** Implements `UniqueParameterType.PopulationFilter`. */
    int getPopulationFilterAmount(std::string_view filter) const;

    /** Maximum number of specialists allowed across all built buildings in this city. */
    models::Counter<std::string> getMaxSpecialists() const;

    // --- State-changing functions ---

    /** Processes one turn of food gain/loss, starvation, growth, carryover, and notifications. */
    void nextTurn(int food);

    /** Adjusts population by [count] (clamped so population stays >= 1), updating work and religion. */
    void addPopulation(int count);

    /** Sets population to [count] via `addPopulation(-population + count)`. */
    void setPopulation(int count);

    /** Only assigns free population (`internal fun autoAssignPopulation()`). */
    void autoAssignPopulation();

    /** Releases invalid or excess tile workers and specialists until `getFreePopulation() >= 0`. */
    void unassignExtraPopulation();

    bool operator==(const CityPopulationManager& other) const {
        return population == other.population &&
               foodStored == other.foodStored &&
               specialistAllocations == other.specialistAllocations;
    }
    bool operator!=(const CityPopulationManager& other) const {
        return !(*this == other);
    }

    // --- JSON serialization ---
    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static CityPopulationManager fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

void to_json(nlohmann::json& j, const CityPopulationManager& manager);
void from_json(const nlohmann::json& j, CityPopulationManager& manager);

} // namespace unciv::logic::city::managers
