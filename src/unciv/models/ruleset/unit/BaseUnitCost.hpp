#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::models::ruleset::unit {

/**
 * Production and stat-purchase cost calculator for a [BaseUnit].
 *
 * Mirrors `com.unciv.models.ruleset.unit.BaseUnitCost` 1:1.
 */
class BaseUnitCost {
public:
    /**
     * Optional runtime callbacks decoupling `BaseUnitCost` from higher-layer
     * `Civilization`, `City`, `CivConstructions`, `Difficulty`, `Speed`, and `Era` definitions.
     *
     * Callbacks overlapping with `IConstruction::RuntimeHooks`, `GameContext::RuntimeHooks`,
     * or `Conditionals::RuntimeHooks` automatically fall back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `city.state`. */
        std::function<unique::GameContext(const logic::city::City& city)> getCityState;

        /** Mirrors `civInfo.state`. */
        std::function<unique::GameContext(const logic::civilization::Civilization& civInfo)>
            getCivState;

        /** Mirrors `civInfo.cities.size`. */
        std::function<int(const logic::civilization::Civilization& civInfo)> getCivCityCount;

        /** Mirrors `civInfo.civConstructions.builtItemsWithIncreasingCost[unitName]`. */
        std::function<int(const logic::civilization::Civilization& civInfo,
                          const std::string& unitName)>
            getCivBuiltItemsWithIncreasingCost;

        /** Mirrors `civInfo.civConstructions.boughtItemsWithIncreasingPrice[unitName]`. */
        std::function<int(const logic::civilization::Civilization& civInfo,
                          const std::string& unitName)>
            getCivBoughtItemsWithIncreasingPrice;

        /** Mirrors `civInfo.isCityState`. */
        std::function<bool(const logic::civilization::Civilization& civInfo)> isCivCityState;

        /** Mirrors `civInfo.isHuman()`. */
        std::function<bool(const logic::civilization::Civilization& civInfo)> isCivHuman;

        /** Mirrors `civInfo.getDifficulty().unitCostModifier`. */
        std::function<float(const logic::civilization::Civilization& civInfo)>
            getCivDifficultyUnitCostModifier;

        /** Mirrors `civInfo.gameInfo.getDifficulty().aiUnitCostModifier`. */
        std::function<float(const logic::civilization::Civilization& civInfo)>
            getGameInfoAiUnitCostModifier;

        /** Mirrors `civInfo.gameInfo.speed.productionCostModifier`. */
        std::function<float(const logic::civilization::Civilization& civInfo)>
            getCivSpeedProductionCostModifier;

        /** Mirrors `city.civ`. */
        std::function<const logic::civilization::Civilization*(const logic::city::City& city)>
            getCityCiv;

        /** Mirrors `city.getMatchingUniques(uniqueType, conditionalState)`. */
        std::function<std::vector<const unique::Unique*>(
            const logic::city::City& city,
            unique::UniqueType uniqueType,
            const unique::GameContext& conditionalState)>
            getCityMatchingUniques;

        /** Mirrors `city.matchesFilter(filter)`. */
        std::function<bool(const logic::city::City& city, std::string_view filter)>
            cityMatchesFilter;

        /** Mirrors `city.civ.gameInfo.speed.statCostModifiers[stat]!!`. */
        std::function<float(const logic::city::City& city, stats::Stat stat)>
            getCitySpeedStatCostModifier;

        /** Mirrors `city.civ.getEra().baseUnitBuyCost`. */
        std::function<int(const logic::city::City& city)> getCityEraBaseUnitBuyCost;
    };

    /** Non-owning pointer to the owning `BaseUnit` (`val baseUnit: BaseUnit`). */
    const BaseUnit* baseUnit = nullptr;

    explicit BaseUnitCost(const BaseUnit& unit) noexcept : baseUnit(&unit) {}
    explicit BaseUnitCost(const BaseUnit* unit) noexcept : baseUnit(unit) {}
    BaseUnitCost(const BaseUnitCost&) = default;
    BaseUnitCost& operator=(const BaseUnitCost&) = default;
    BaseUnitCost(BaseUnitCost&&) noexcept = default;
    BaseUnitCost& operator=(BaseUnitCost&&) noexcept = default;
    ~BaseUnitCost() = default;

    /** Rebinds this helper to [unit] (used by `BaseUnit` copy/move operations). */
    void setBaseUnit(const BaseUnit* unit) noexcept { baseUnit = unit; }

    /** Returns the bound `BaseUnit`; throws `std::logic_error` if null. */
    const BaseUnit& getBaseUnit() const;

    /** Mirrors `@Readonly fun getProductionCost(civInfo: Civilization, city: City?): Int`. */
    int getProductionCost(const logic::civilization::Civilization& civInfo,
                          const logic::city::City* city) const;

    /**
     * Contains only unit-specific uniques that allow purchasing with stat.
     * Mirrors `@Readonly fun canBePurchasedWithStat(city: City, stat: Stat): Boolean`.
     */
    bool canBePurchasedWithStat(const logic::city::City& city, stats::Stat stat) const;

    /** Mirrors `@Readonly fun getStatBuyCost(city: City, stat: Stat): Int?`. */
    std::optional<int> getStatBuyCost(const logic::city::City& city, stats::Stat stat) const;

    /** Mirrors `@Readonly fun getBaseBuyCosts(city: City, stat: Stat): Sequence<Float>`. */
    std::vector<float> getBaseBuyCosts(const logic::city::City& city, stats::Stat stat) const;

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::models::ruleset::unit
