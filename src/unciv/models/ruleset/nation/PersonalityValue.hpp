#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::nation {

/**
 * Type of leader Personality focus.
 *
 * Associated values in `Personality` typically range from 0 (no focus) to 10 (double focus).
 * `5` is neutral.
 *
 * Mirrors `com.unciv.models.ruleset.nation.PersonalityValue`.
 */
enum class PersonalityValue {
    // Stat-focused personalities
    Production,
    Food,
    Gold,
    Science,
    Culture,
    Happiness,
    Faith,
    // Behaviour-focused personalities
    Military,            // Building a military but not necessarily using it
    Aggressive,          // How they use units aggressively or defensively in wars, or priority on war-related buildings
    DeclareWar,          // Likelihood of declaring war and acceptance of warmongering; zero means never declare war
    Commerce,            // Trading frequency, open borders and liberating city-states, less negative diplomacy impact
    Diplomacy,           // Likelihood of signing friendship, defensive pact, peace treaty and other diplomatic actions
    Loyal,               // Likelihood to make a long-lasting alliance with another civ and join wars with them
    Expansion,           // Founding/capturing new cities, opposite of a cultural victory
    DenounceWillingness  // Eagerness to denounce other civs
};

inline constexpr std::size_t PERSONALITY_VALUE_COUNT = 15;

/** Static metadata describing a `PersonalityValue` enumerator. */
struct PersonalityValueMetadata {
    PersonalityValue value;
    std::string name;
    /** Used for Civilopedia display (mirrors `PersonalityValue.description`). */
    std::string description;
    /** Corresponding float property name on `Personality` (e.g. `"declareWar"`). */
    std::string propertyName;
    /** Corresponding `Stat` for stat-focused values, or `std::nullopt` for behaviour values. */
    std::optional<stats::Stat> stat;
};

/**
 * Utility, lookup, and `Personality` property-binding helpers mirroring
 * `com.unciv.models.ruleset.nation.PersonalityValue` and its companion object.
 */
class PersonalityValueUtil {
public:
    /** All 15 personality values in canonical declaration order (`PersonalityValue.entries`). */
    static const std::array<PersonalityValue, PERSONALITY_VALUE_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<PersonalityValue, PERSONALITY_VALUE_COUNT>& values();

    /** Returns full metadata for the given `PersonalityValue`. */
    static const PersonalityValueMetadata& metadata(PersonalityValue value);

    /** Canonical English enum name (e.g. `"Production"`, `"DenounceWillingness"`). */
    static const std::string& name(PersonalityValue value);

    /** Civilopedia adjective description (e.g. `"Productive"`, `"Warmonger"`). */
    static const std::string& description(PersonalityValue value);

    /** Name of the corresponding float field on `Personality` (e.g. `"production"`, `"declareWar"`). */
    static const std::string& propertyName(PersonalityValue value);

    /** Zero-based declaration ordinal matching Kotlin's `PersonalityValue.ordinal`. */
    static int ordinal(PersonalityValue value);

    /**
     * Translates a `Stat` into the corresponding `PersonalityValue`.
     * Mirrors `PersonalityValue.Companion.get(stat: Stat)` (`PersonalityValue[Stat.Gold]`).
     */
    static PersonalityValue get(stats::Stat stat);

    /** Alias for `get(stat)`. */
    static PersonalityValue fromStat(stats::Stat stat) { return get(stat); }

    /** Returns the associated `Stat` for stat-focused personality values, or `std::nullopt`. */
    static std::optional<stats::Stat> toStat(PersonalityValue value);

    /** Returns true iff `value` is one of the 7 stat-focused personality values. */
    static bool isStatFocus(PersonalityValue value);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static PersonalityValue valueOf(std::string_view valueName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<PersonalityValue> safeValueOf(std::string_view valueName);

    /** Returns true iff `valueName` matches a canonical `PersonalityValue` name. */
    static bool isValid(std::string_view valueName);

    /** Ordered set of all canonical `PersonalityValue` names. */
    static const gdx::OrderedSet<std::string>& names();

    /**
     * Mutable property accessor mirroring `PersonalityValue.getProperty: Personality.() -> KMutableProperty0<Float>`.
     * Works with `Personality` (once complete) or any type exposing the 15 personality float fields.
     */
    template <typename PersonalityT>
    static float& getProperty(PersonalityValue value, PersonalityT& personality) {
        switch (value) {
            case PersonalityValue::Production: return personality.production;
            case PersonalityValue::Food: return personality.food;
            case PersonalityValue::Gold: return personality.gold;
            case PersonalityValue::Science: return personality.science;
            case PersonalityValue::Culture: return personality.culture;
            case PersonalityValue::Happiness: return personality.happiness;
            case PersonalityValue::Faith: return personality.faith;
            case PersonalityValue::Military: return personality.military;
            case PersonalityValue::Aggressive: return personality.aggressive;
            case PersonalityValue::DeclareWar: return personality.declareWar;
            case PersonalityValue::Commerce: return personality.commerce;
            case PersonalityValue::Diplomacy: return personality.diplomacy;
            case PersonalityValue::Loyal: return personality.loyal;
            case PersonalityValue::Expansion: return personality.expansion;
            case PersonalityValue::DenounceWillingness: return personality.denounceWillingness;
        }
        throw std::invalid_argument("Invalid PersonalityValue enum value");
    }

    /** Const overload of `getProperty`. */
    template <typename PersonalityT>
    static const float& getProperty(PersonalityValue value, const PersonalityT& personality) {
        switch (value) {
            case PersonalityValue::Production: return personality.production;
            case PersonalityValue::Food: return personality.food;
            case PersonalityValue::Gold: return personality.gold;
            case PersonalityValue::Science: return personality.science;
            case PersonalityValue::Culture: return personality.culture;
            case PersonalityValue::Happiness: return personality.happiness;
            case PersonalityValue::Faith: return personality.faith;
            case PersonalityValue::Military: return personality.military;
            case PersonalityValue::Aggressive: return personality.aggressive;
            case PersonalityValue::DeclareWar: return personality.declareWar;
            case PersonalityValue::Commerce: return personality.commerce;
            case PersonalityValue::Diplomacy: return personality.diplomacy;
            case PersonalityValue::Loyal: return personality.loyal;
            case PersonalityValue::Expansion: return personality.expansion;
            case PersonalityValue::DenounceWillingness: return personality.denounceWillingness;
        }
        throw std::invalid_argument("Invalid PersonalityValue enum value");
    }

    /** Returns a pointer-to-data-member (`float PersonalityT::*`) for the given `PersonalityValue`. */
    template <typename PersonalityT>
    static float PersonalityT::* memberPointer(PersonalityValue value) {
        switch (value) {
            case PersonalityValue::Production: return &PersonalityT::production;
            case PersonalityValue::Food: return &PersonalityT::food;
            case PersonalityValue::Gold: return &PersonalityT::gold;
            case PersonalityValue::Science: return &PersonalityT::science;
            case PersonalityValue::Culture: return &PersonalityT::culture;
            case PersonalityValue::Happiness: return &PersonalityT::happiness;
            case PersonalityValue::Faith: return &PersonalityT::faith;
            case PersonalityValue::Military: return &PersonalityT::military;
            case PersonalityValue::Aggressive: return &PersonalityT::aggressive;
            case PersonalityValue::DeclareWar: return &PersonalityT::declareWar;
            case PersonalityValue::Commerce: return &PersonalityT::commerce;
            case PersonalityValue::Diplomacy: return &PersonalityT::diplomacy;
            case PersonalityValue::Loyal: return &PersonalityT::loyal;
            case PersonalityValue::Expansion: return &PersonalityT::expansion;
            case PersonalityValue::DenounceWillingness: return &PersonalityT::denounceWillingness;
        }
        throw std::invalid_argument("Invalid PersonalityValue enum value");
    }

    static nlohmann::json toJson(PersonalityValue value);
    static PersonalityValue fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::ruleset::nation` for ergonomic ADL access.
const PersonalityValueMetadata& personalityValueMetadata(PersonalityValue value);
const std::string& personalityValueName(PersonalityValue value);
const std::string& personalityValueDescription(PersonalityValue value);
PersonalityValue personalityValueFromStat(stats::Stat stat);
PersonalityValue personalityValueValueOf(std::string_view valueName);
std::optional<PersonalityValue> personalityValueSafeValueOf(std::string_view valueName);

std::ostream& operator<<(std::ostream& os, PersonalityValue value);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, PersonalityValue value);
void from_json(const nlohmann::json& j, PersonalityValue& value);

} // namespace unciv::models::ruleset::nation
