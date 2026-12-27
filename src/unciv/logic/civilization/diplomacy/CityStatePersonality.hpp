#pragma once

#include "gdx/KotlinCompat.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::diplomacy {

/**
 * Personality archetype assigned to a City-State, affecting influence decay and quest behavior.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.CityStatePersonality` 1:1.
 */
enum class CityStatePersonality {
    Friendly,
    Neutral,
    Hostile,
    Irrational
};

inline constexpr std::size_t CITY_STATE_PERSONALITY_COUNT = 4;

/**
 * Companion utilities, lookup helpers, and JSON serialization for [CityStatePersonality].
 */
class CityStatePersonalityUtil {
public:
    /** All personalities in canonical declaration order (`CityStatePersonality.entries`). */
    static const std::array<CityStatePersonality, CITY_STATE_PERSONALITY_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `CityStatePersonality.values()`. */
    static const std::array<CityStatePersonality, CITY_STATE_PERSONALITY_COUNT>& values();

    /** Canonical enum constant name (`"Friendly"`, `"Neutral"`, `"Hostile"`, `"Irrational"`). */
    static const std::string& name(CityStatePersonality personality);

    /** Zero-based declaration ordinal matching Kotlin's `CityStatePersonality.ordinal`. */
    static int ordinal(CityStatePersonality personality);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static CityStatePersonality valueOf(std::string_view personalityName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<CityStatePersonality> safeValueOf(std::string_view personalityName);

    /** Null-safe C-string overload returning `std::nullopt` for `nullptr` or unknown names. */
    static std::optional<CityStatePersonality> safeValueOf(const char* personalityName);

    /** Null-opt overload mirroring Kotlin's `safeValueOf(null)`. */
    static std::optional<CityStatePersonality> safeValueOf(std::nullopt_t) noexcept {
        return std::nullopt;
    }

    /** Nullable overload mirroring Kotlin's `fun safeValueOf(name: String?)` without implicit conversion ambiguity. */
    template <typename OptT>
        requires std::same_as<std::remove_cvref_t<OptT>, std::optional<std::string>>
    static std::optional<CityStatePersonality> safeValueOf(const OptT& personalityName) {
        if (!personalityName.has_value()) {
            return std::nullopt;
        }
        return safeValueOf(std::string_view(*personalityName));
    }

    /** Returns `true` iff [personalityName] matches a canonical [CityStatePersonality] name. */
    static bool isValid(std::string_view personalityName);

    /** Ordered set of all canonical [CityStatePersonality] names. */
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(CityStatePersonality personality);
    static CityStatePersonality fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::logic::civilization::diplomacy` for ergonomic ADL access.
const std::string& cityStatePersonalityName(CityStatePersonality personality);
int cityStatePersonalityOrdinal(CityStatePersonality personality);
CityStatePersonality cityStatePersonalityValueOf(std::string_view personalityName);
std::optional<CityStatePersonality> cityStatePersonalitySafeValueOf(
    std::string_view personalityName);
std::optional<CityStatePersonality> cityStatePersonalitySafeValueOf(const char* personalityName);
inline std::optional<CityStatePersonality> cityStatePersonalitySafeValueOf(
    std::nullopt_t) noexcept {
    return std::nullopt;
}
template <typename OptT>
    requires std::same_as<std::remove_cvref_t<OptT>, std::optional<std::string>>
std::optional<CityStatePersonality> cityStatePersonalitySafeValueOf(const OptT& personalityName) {
    return CityStatePersonalityUtil::safeValueOf(personalityName);
}

std::ostream& operator<<(std::ostream& os, CityStatePersonality personality);

// nlohmann::json ADL serialization hooks for CityStatePersonality.
void to_json(nlohmann::json& j, CityStatePersonality personality);
void from_json(const nlohmann::json& j, CityStatePersonality& personality);

} // namespace unciv::logic::civilization::diplomacy
