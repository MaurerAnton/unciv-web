#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Game speed definition loaded from `Speeds.json` (e.g. Quick, Standard, Epic, Marathon),
 * specifying cost/length modifiers, turn-to-year intervals, and speed-level uniques.
 *
 * Mirrors `com.unciv.models.ruleset.Speed : RulesetObject()` 1:1.
 */
class Speed : public RulesetObject {
public:
    /**
     * Optional runtime callbacks decoupling `Speed::getCivilopediaTextLines` from UI
     * `FormattedLine` automatic link resolution for speed uniques.
     */
    struct RuntimeHooks {
        /** Mirrors `FormattedLine.getUniqueLink(unique)` for a given ruleset. */
        std::function<std::string(const Ruleset&, const unique::Unique&)> resolveUniqueLink;
    };

    /**
     * Single interval entry in a speed's turn-to-year schedule.
     * Mirrors `Speed.YearsPerTurn(val yearInterval: Float, val untilTurn: Int)`.
     */
    struct YearsPerTurn {
        float yearInterval = 0.0f;
        int untilTurn = 0;

        YearsPerTurn() = default;
        YearsPerTurn(float yearIntervalValue, int untilTurnValue);
        explicit YearsPerTurn(const gdx::OrderedMap<std::string, float>& rawRow);
        explicit YearsPerTurn(const std::unordered_map<std::string, float>& rawRow);

        bool operator==(const YearsPerTurn& other) const = default;
        bool operator!=(const YearsPerTurn& other) const { return !(*this == other); }

        nlohmann::json toJson() const;
        static YearsPerTurn fromJson(const nlohmann::json& j);
    };

    static constexpr const char* DEFAULT = "Quick";
    static constexpr const char* DEFAULTFORSIMULATION = "Standard";

    static constexpr float DEFAULT_MODIFIER = 1.0f;
    static constexpr float DEFAULT_CITY_STATE_TRIBUTE_SCALING_INTERVAL = 6.5f;
    static constexpr int DEFAULT_RELIGIOUS_PRESSURE_ADJACENT_CITY = 6;
    static constexpr int DEFAULT_PEACE_DEAL_DURATION = 10;
    static constexpr int DEFAULT_DEAL_DURATION = 30;
    static constexpr float DEFAULT_START_YEAR = -4000.0f;

    float modifier = DEFAULT_MODIFIER;
    float goldCostModifier = DEFAULT_MODIFIER;
    float productionCostModifier = DEFAULT_MODIFIER;
    float scienceCostModifier = DEFAULT_MODIFIER;
    float cultureCostModifier = DEFAULT_MODIFIER;
    float faithCostModifier = DEFAULT_MODIFIER;
    float goldGiftModifier = DEFAULT_MODIFIER;
    float cityStateTributeScalingInterval = DEFAULT_CITY_STATE_TRIBUTE_SCALING_INTERVAL;
    float barbarianModifier = DEFAULT_MODIFIER;
    float improvementBuildLengthModifier = DEFAULT_MODIFIER;
    float goldenAgeLengthModifier = DEFAULT_MODIFIER;
    int religiousPressureAdjacentCity = DEFAULT_RELIGIOUS_PRESSURE_ADJACENT_CITY;
    int peaceDealDuration = DEFAULT_PEACE_DEAL_DURATION;
    int dealDuration = DEFAULT_DEAL_DURATION;
    float startYear = DEFAULT_START_YEAR;
    std::vector<gdx::OrderedMap<std::string, float>> turns;

    Speed() = default;
    explicit Speed(std::string nameValue);
    Speed(const Speed& other);
    Speed& operator=(const Speed& other);
    Speed(Speed&& other) noexcept;
    Speed& operator=(Speed&& other) noexcept;
    ~Speed() override = default;

    /**
     * Lazily parsed list of [YearsPerTurn] intervals built from `turns`.
     * Automatically refreshes if `turns` changes.
     * Mirrors `val yearsPerTurn: ArrayList<YearsPerTurn> by lazy`.
     */
    const std::vector<YearsPerTurn>& yearsPerTurn() const;
    const std::vector<YearsPerTurn>& getYearsPerTurn() const { return yearsPerTurn(); }

    /** End of defined turn range, used for starting Era's `startPercent` calculation. */
    int numTotalTurns() const;

    /**
     * Calculate a Year from a turn number.
     *
     * Note that years can have fractional parts and the integer part of the year for two
     * consecutive turns can be equal. Returned as `float` to enable fractional display.
     *
     * @param turn The logical turn number, any offset from starting in an advanced Era already added in.
     * Mirrors `fun turnToYear(turn: Int): Float`.
     */
    float turnToYear(int turn) const;

    /**
     * Lazily built map from each [stats::Stat] to its speed cost modifier
     * (`Food` and `Happiness` map to `1.0f`).
     * Automatically refreshes if any cost modifier changes.
     * Mirrors `val statCostModifiers: EnumMap<Stat, Float> by lazy`.
     */
    const gdx::OrderedMap<stats::Stat, float>& statCostModifiers() const;
    const gdx::OrderedMap<stats::Stat, float>& getStatCostModifiers() const {
        return statCostModifiers();
    }

    /** Convenience lookup returning `statCostModifiers().at(stat)`. */
    float getStatCostModifier(stats::Stat stat) const;

    /** Clears lazy caches (`yearsPerTurn` and `statCostModifiers`). */
    void invalidateCaches() const noexcept;

    // Note: Speed uniques are treated as part of GlobalUniques.
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun makeLink(): String = "Speed/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getCivilopediaTextHeader() = FormattedLine(name, header = 2)`. */
    std::optional<nlohmann::json> getCivilopediaTextHeader() const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset)`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /** Mirrors `override fun getSortGroup(ruleset: Ruleset): Int = (modifier * 1000).toInt()`. */
    int getSortGroup(const Ruleset& ruleset) const override;

    Speed clone() const;

    bool equals(const Speed& other) const;
    bool operator==(const Speed& other) const { return equals(other); }
    bool operator!=(const Speed& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Speed fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    mutable std::optional<std::vector<YearsPerTurn>> yearsPerTurnCache_;
    mutable std::vector<gdx::OrderedMap<std::string, float>> cachedTurnsSource_;

    mutable std::optional<gdx::OrderedMap<stats::Stat, float>> statCostModifiersCache_;
    mutable std::array<float, 5> cachedStatModifierSource_{
        DEFAULT_MODIFIER, DEFAULT_MODIFIER, DEFAULT_MODIFIER, DEFAULT_MODIFIER, DEFAULT_MODIFIER};
};

// nlohmann::json ADL serialization hooks for Speed::YearsPerTurn and Speed.
void to_json(nlohmann::json& j, const Speed::YearsPerTurn& entry);
void from_json(const nlohmann::json& j, Speed::YearsPerTurn& entry);

void to_json(nlohmann::json& j, const Speed& speed);
void from_json(const nlohmann::json& j, Speed& speed);

} // namespace unciv::models::ruleset
