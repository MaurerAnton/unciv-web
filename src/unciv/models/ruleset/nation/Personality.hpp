#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/nation/PersonalityValue.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::nation {

/**
 * A Leader Personality as defined in `Personalities.json`.
 *
 * - Linked to a `Nation` via `Nation::personality`
 * - Contains biases for stats (`production`..`faith`) and behaviours (`military`..`denounceWillingness`)
 * - These biases can be indexed with a `PersonalityValue` key via `get`/`set` or `operator[]`
 * - Defines `preferredVictoryType`
 * - Defines Policy branch preferences in `priorities`
 * - Can have `civilopediaText`, but not `uniques` (guarded by `RulesetValidator`)
 * - API: `scaledFocus`, `inverseScaledFocus`, `modifierFocus`, `inverseModifierFocus`, `scaleStats`
 *
 * Mirrors `com.unciv.models.ruleset.nation.Personality : RulesetObject()` 1:1.
 */
class Personality : public RulesetObject {
public:
    static constexpr const char* NEUTRAL_VICTORY_TYPE = "Neutral";

    /**
     * Optional runtime callbacks decoupling `Personality` Civilopedia rendering from
     * complete `Ruleset` and `NationDescriptions`.
     */
    struct RuntimeHooks {
        /**
         * Returns nations in `ruleset.nations.values` whose `personality == personalityName`,
         * preserving ruleset insertion order.
         */
        std::function<std::vector<const Nation*>(const Ruleset& ruleset,
                                                 const std::string& personalityName)>
            getNationsWithPersonality;

        /** Optional override mirroring `NationDescriptions.getCivilopediaTextHeaderImpl()`. */
        std::function<std::optional<nlohmann::json>(const Personality& personality)>
            getCivilopediaTextHeader;

        /** Optional override mirroring `NationDescriptions.getPersonalityCivilopediaTextLines(ruleset)`. */
        std::function<std::vector<nlohmann::json>(const Personality& personality,
                                                  const Ruleset& ruleset)>
            getPersonalityCivilopediaTextLines;
    };

    // Stat-focused biases (0..10, 5 is neutral)
    float production = 5.0f;
    float food = 5.0f;
    float gold = 5.0f;
    float science = 5.0f;
    float culture = 5.0f;
    float happiness = 5.0f;
    float faith = 5.0f;

    // Behaviour-focused biases (0..10, 5 is neutral)
    float military = 5.0f;
    float aggressive = 5.0f;
    float declareWar = 5.0f;
    float commerce = 5.0f;
    float diplomacy = 5.0f;
    float loyal = 5.0f;
    float expansion = 5.0f;
    float denounceWillingness = 5.0f;

    /** Policy preferences preserving insertion order (`var priorities = LinkedHashMap<String, Int>()`). */
    gdx::OrderedMap<std::string, int> priorities;
    std::string preferredVictoryType = NEUTRAL_VICTORY_TYPE;
    bool isNeutralPersonality = false;

    Personality() = default;
    explicit Personality(std::string nameValue);
    Personality(const Personality&) = default;
    Personality& operator=(const Personality&) = default;
    Personality(Personality&&) noexcept = default;
    Personality& operator=(Personality&&) noexcept = default;
    ~Personality() override = default;

    /**
     * Lazily initialized neutral personality singleton (`isNeutralPersonality = true`).
     * Mirrors `Personality.Companion.neutralPersonality`.
     */
    static const Personality& neutralPersonality();

    /**
     * Scales the value to a more meaningful range, where 10 is 2, 5 is 1, and 0 is 0.
     * Mirrors `fun scaledFocus(value: PersonalityValue): Float`.
     */
    float scaledFocus(PersonalityValue value) const;

    /**
     * Inverse scales the value to a more meaningful range, where 0 is 2, 5 is 1, and 10 is 0.
     * Mirrors `fun inverseScaledFocus(value: PersonalityValue): Float`.
     */
    float inverseScaledFocus(PersonalityValue value) const;

    /**
     * @param weight A value between 0 and 1 that determines how much the modifier deviates from 1.
     * @return A modifier between 0 and 2 centered around 1 based on the personality value and weight.
     */
    float modifierFocus(PersonalityValue value, float weight) const;

    /**
     * An inverted version of `modifierFocus`: a personality value of 0 becomes 10, 8 becomes 2, etc.
     * @param weight A value between 0 and 1 that determines how much the modifier deviates from 1.
     * @return A modifier between 0 and 2 centered around 1 based on the personality value and weight.
     */
    float inverseModifierFocus(PersonalityValue value, float weight) const;

    /**
     * Scales `stats` in place based on this personality and `weight`, returning `stats`.
     * Mirrors `fun scaleStats(stats: Stats, weight: Float): Stats`.
     */
    stats::Stats& scaleStats(stats::Stats& stats, float weight) const;

    /** Rvalue convenience overload of `scaleStats`. */
    stats::Stats scaleStats(stats::Stats&& stats, float weight) const;

    /** Indexed read mirroring `operator fun get(value: PersonalityValue): Float`. */
    float get(PersonalityValue value) const;

    /** Indexed write mirroring `operator fun set(personalityValue: PersonalityValue, value: Float)`. */
    void set(PersonalityValue personalityValue, float value);

    /** Mutable indexed operator access (`personality[PersonalityValue::Science] = 8f`). */
    float& operator[](PersonalityValue value);

    /** Const indexed operator access (`float v = personality[PersonalityValue::Science]`). */
    float operator[](PersonalityValue value) const;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Personality`. */
    unique::UniqueTarget getUniqueTarget() const override;

    // Civilopedia overrides
    /** Mirrors `override fun makeLink(): String = "Personality/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getIconName() = ""`. */
    std::string getIconName() const override;

    /** Mirrors `override fun getCivilopediaTextHeader() = getCivilopediaTextHeaderImpl()`. */
    std::optional<nlohmann::json> getCivilopediaTextHeader() const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset) = getPersonalityCivilopediaTextLines(ruleset)`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /**
     * Short summary listing non-neutral `preferredVictoryType` and all highest-scoring focus
     * descriptions wrapped in `[...]`, distinct and comma-separated.
     * Mirrors `NationDescriptions.getShortDescription()`.
     */
    std::string getShortDescription() const;

    /** Used in Nation Civilopedia UI (`override fun toString() = getShortDescription()`). */
    std::string toString() const override;

    Personality clone() const;

    bool equals(const Personality& other) const;
    bool operator==(const Personality& other) const { return equals(other); }
    bool operator!=(const Personality& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Personality fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    float& nameToVariable(PersonalityValue value);
    const float& nameToVariable(PersonalityValue value) const;
};

// nlohmann::json ADL serialization hooks for Personality.
void to_json(nlohmann::json& j, const Personality& personality);
void from_json(const nlohmann::json& j, Personality& personality);

} // namespace unciv::models::ruleset::nation
