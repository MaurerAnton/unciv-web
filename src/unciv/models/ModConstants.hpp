#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <nlohmann/json.hpp>
#include <string>

namespace unciv::models {

/**
 * Used as a member of ModOptions for moddable "constants" - factors in formulae and such.
 *
 * When combining mods, this is merged per constant/field, not as an entire object like
 * other RulesetObjects. If a Mod comes with a non-default value, it is copied, otherwise
 * the parent value is left intact. If several mods change the same field, the last one wins.
 *
 * Supports equality contract to enable JSON serialization to recognize unchanged defaults.
 */
struct ModConstants {
    // Max amount of experience that can be gained from combat with barbarians
    int maxXPfromBarbarians = 30;

    // Formula for city Strength:
    // Strength = baseStrength + strengthPerPop + strengthFromTiles +
    //            ((%techs * multiplier) ^ exponent) * fullMultiplier +
    //            (garrisonBonus * garrisonUnitStrength * garrisonUnitHealth/100) +
    //            defensiveBuildingStrength
    // where %techs is the percentage of techs in the tech tree that are complete.
    // If no techs exist in this ruleset, %techs = 0.5 (=50%).
    double cityStrengthBase = 8.0;
    double cityStrengthPerPop = 0.4;
    double cityStrengthFromTechsMultiplier = 5.5;
    double cityStrengthFromTechsExponent = 2.8;
    double cityStrengthFromTechsFullMultiplier = 1.0;
    double cityStrengthFromGarrison = 0.2;

    // Formula for Unit Supply:
    // Supply = unitSupplyBase (difficulties.json) +
    //          unitSupplyPerCity * amountOfCities (difficulties.json) +
    //          unitSupplyPerPopulation * amountOfPopulationInAllCities
    // unitSupplyBase, unitSupplyPerCity and unitSupplyPerPopulation can also be increased through uniques.
    double unitSupplyPerPopulation = 0.5;

    // The minimal distance that must be between any two cities, not counting the tiles cities are on.
    // e.g. "C__C", where "C" is a tile with a city and "_" is a tile without a city, has a distance of 2.
    // First constant is for cities on the same landmass, the second is for cities on different continents.
    int minimalCityDistance = 3;
    int minimalCityDistanceOnDifferentContinents = 2;

    int baseCityBombardRange = 2;
    int cityWorkRange = 3;
    int cityExpandRange = 5;

    // Number of air units that can be stationed in a city
    int cityAirUnitCapacity = 6;

    // Modifies how much the gold value of a one-sided trade is applied to the gifts diplomatic modifier.
    // E.g. one side offers a city, resource or gold for nothing in return.
    float goldGiftMultiplier = 1.0f;
    // Modifies how much the gold value of a regular trade is applied to the gifts diplomatic modifier.
    float goldGiftTradeMultiplier = 0.8f;
    // Modifies how quickly the GaveUsGifts diplomacy modifier runs out. A higher value makes it run out quicker.
    // Normally gifts reduce by ~2.5% per turn depending on diplomatic relations with the default value.
    float goldGiftDegradationMultiplier = 1.0f;

    /**
     * Constants used to calculate Unit Upgrade gold Cost (can only be modded all-or-nothing).
     * Value equality allows JSON serialization to omit it when unchanged from defaults.
     */
    struct UnitUpgradeCost {
        float base = 10.0f;
        float perProduction = 2.0f;
        float eraMultiplier = 0.0f;  // 0.3 in Civ5 cpp sources but 0 in xml
        float exponent = 1.0f;
        int roundTo = 5;

        bool operator==(const UnitUpgradeCost& other) const = default;
        bool operator!=(const UnitUpgradeCost& other) const { return !(*this == other); }

        int hashCode() const;
        std::string toString() const;
        nlohmann::json toJson() const;
        static UnitUpgradeCost fromJson(const nlohmann::json& j);
    };
    UnitUpgradeCost unitUpgradeCost{};

    // NaturalWonderGenerator uses these to determine the number of Natural Wonders to spawn for a given map size.
    // With these values, radius * mul + add gives a 1-2-3-4-5 progression for Unciv predefined map sizes
    // and a 2-3-4-5-6-7 progression for the original Civ5 map sizes.
    float naturalWonderCountMultiplier = 0.124f;
    float naturalWonderCountAddedConstant = 0.1f;

    // MapGenerator.spreadAncientRuins: number of ruins = suitable tile count * this
    float ancientRuinCountMultiplier = 0.025f;
    // MapGenerator.spawnLakesAndCoasts: Water bodies up to this tile count become Lakes
    int maxLakeSize = 10;
    // RiverGenerator: river frequency and length bounds
    float riverCountMultiplier = 0.01f;
    int minRiverLength = 5;
    int maxRiverLength = 666;  // Do not set to less than the maximal map radius. Set to 0 to disable river generation.

    // Factors in formula for Maximum Number of foundable Religions
    int religionLimitBase = 1;
    float religionLimitMultiplier = 0.5f;

    // Factors in formula for pantheon cost
    int pantheonBase = 10;
    int pantheonGrowth = 5;

    // AI behaviour
    int workboatAutomationSearchMaxTiles = 37;
    float minimumCityLocationTileValue = 53.0f;

    // Civilization
    int minimumWarDuration = 10;
    int baseTurnsUntilRevolt = 4;
    int cityStateElectionTurns = 15;

    // Economy
    int maxGoldTradeOffer = 10000;

    // City State Tribute: maximum points from Force ranking towards reaching Tribute willingness threshold
    int tributeGlobalModifier = 100;  // 75 in BNW
    int tributeLocalModifier = 100;   // 125 in BNW

    // Espionage
    int maxSpyRank = 3;
    // How much of a skill bonus each rank gives.
    // Rank 0 is 100, rank 1 is 130, and so on. Half as much for a coup.
    int spyRankSkillPercentBonus = 30;
    // Rank 2 is +25% tech steal rate, rank 3 is +50%, and so on.
    int spyRankStealPercentBonus = 25;
    // Steal cost equal to 125% of the most expensive stealable tech.
    float spyTechStealCostModifier = 1.25f;

    // Score value of things
    int scoreFromPopulation = 3;  // 4 in BNW
    int scoreFromWonders = 40;    // 25 in BNW

    // UI: If set >= 0, ImprovementPicker will silently skip improvements whose tech requirement
    // is more advanced than your current Era + this.
    int maxImprovementTechErasForward = -1;

    /** Copies any field whose value in other differs from ModConstants::defaults. */
    void merge(const ModConstants& other);

    bool operator==(const ModConstants& other) const = default;
    bool operator!=(const ModConstants& other) const { return !(*this == other); }
    bool equals(const ModConstants& other) const { return *this == other; }

    int hashCode() const;

    /** Formats non-default fields as "{name:val,...}", or "defaults" if all match defaults. */
    std::string toString() const;

    nlohmann::json toJson(bool includeDefaults = false) const;
    static ModConstants fromJson(const nlohmann::json& j);

    /** Default ModConstants instance used by merge(), toString(), and JSON serialization. */
    static const ModConstants defaults;
};

void to_json(nlohmann::json& j, const ModConstants::UnitUpgradeCost& cost);
void from_json(const nlohmann::json& j, ModConstants::UnitUpgradeCost& cost);
void to_json(nlohmann::json& j, const ModConstants& constants);
void from_json(const nlohmann::json& j, ModConstants& constants);

} // namespace unciv::models

namespace std {

template <>
struct hash<unciv::models::ModConstants::UnitUpgradeCost> {
    std::size_t operator()(const unciv::models::ModConstants::UnitUpgradeCost& cost) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(cost.hashCode()));
    }
};

template <>
struct hash<unciv::models::ModConstants> {
    std::size_t operator()(const unciv::models::ModConstants& constants) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(constants.hashCode()));
    }
};

} // namespace std
