#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::city {

/**
 * Controls automatic worker-to-tile assignment in a city.
 *
 * Order matters for building `CitizenManagementTable`.
 * Mirrors `com.unciv.logic.city.CityFocus : IsPartOfGameInfoSerialization` 1:1.
 */
enum class CityFocus {
    NoFocus = 0,
    /** Never clears existing assignments, only assigns new population using default focus. */
    Manual = 1,
    FoodFocus = 2,
    ProductionFocus = 3,
    GoldFocus = 4,
    ScienceFocus = 5,
    CultureFocus = 6,
    HappinessFocus = 7,
    FaithFocus = 8,
    GoldGrowthFocus = 9,
    ProductionGrowthFocus = 10
};

inline constexpr std::size_t CITY_FOCUS_COUNT = 11;

/** Static metadata describing a [CityFocus] enumerator. */
struct CityFocusMetadata {
    CityFocus focus;
    /** Canonical Kotlin enum constant name (e.g. `"NoFocus"`, `"FoodFocus"`). */
    std::string name;
    /** Display label formatted for `tr()`. */
    std::string label;
    /** Whether to show or hide in CityScreen's `CitizenManagementTable`. */
    bool tableEnabled;
    /** Which stat the default `getStatMultiplier` emphasizes, if any. */
    std::optional<models::stats::Stat> stat;
    /**
     * Canonical `KeyboardBinding` enum constant name matching upstream resolution:
     * matching enum name in `KeyboardBinding.entries`, or `"None"` otherwise.
     */
    std::string bindingName;
    /** All [models::stats::Stat] entries whose `getStatMultiplier(stat) != 1.0f`. */
    std::vector<models::stats::Stat> statValuesForFocus;
};

/**
 * Companion utilities, metadata accessors, stat multipliers, and JSON serialization helpers
 * mirroring `com.unciv.logic.city.CityFocus` and `CityFocus.Companion` 1:1.
 */
class CityFocusUtil {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** All 11 focuses in canonical declaration order (`CityFocus.entries`). */
    static const std::array<CityFocus, CITY_FOCUS_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<CityFocus, CITY_FOCUS_COUNT>& values();

    /** Returns full metadata for [focus]. */
    static const CityFocusMetadata& metadata(CityFocus focus);

    /** Canonical English enum constant name (e.g. `"NoFocus"`, `"FoodFocus"`). */
    static const std::string& name(CityFocus focus);

    /** Zero-based declaration ordinal matching Kotlin's `Enum.ordinal`. */
    static int ordinal(CityFocus focus);

    /** Display label formatted for `tr()` (`CityFocus.label`). */
    static const std::string& label(CityFocus focus);

    /** Whether to display in `CitizenManagementTable` (`CityFocus.tableEnabled`). */
    static bool tableEnabled(CityFocus focus);

    /** Primary emphasized [models::stats::Stat], if any (`CityFocus.stat`). */
    static std::optional<models::stats::Stat> stat(CityFocus focus);

    /** Canonical `KeyboardBinding` name associated with [focus] (`CityFocus.binding.name`). */
    static const std::string& bindingName(CityFocus focus);

    /**
     * Weight multiplier applied to [stat] during citizen assignment ranking.
     * Mirrors `CityFocus.getStatMultiplier(stat: Stat): Float`.
     */
    static float getStatMultiplier(CityFocus focus, models::stats::Stat stat);

    /**
     * All stats for which `getStatMultiplier(focus, stat) != 1.0f`, in `Stat.entries` order.
     * Mirrors `CityFocus.statValuesForFocus: List<Stat>`.
     */
    static const std::vector<models::stats::Stat>& statValuesForFocus(CityFocus focus);

    /**
     * Looks up the [CityFocus] whose primary `stat` equals [stat], falling back to
     * `CityFocus::NoFocus` if none match.
     * Mirrors `CityFocus.Companion.safeValueOf(stat: Stat): CityFocus`.
     */
    static CityFocus safeValueOf(models::stats::Stat stat);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static CityFocus valueOf(std::string_view focusName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<CityFocus> safeValueOf(std::string_view focusName);

    /** Returns true iff [focusName] matches a canonical [CityFocus] name. */
    static bool isValid(std::string_view focusName);

    /** Set of all canonical focus names in declaration order. */
    static const gdx::OrderedSet<std::string>& names();

    /**
     * Set used in `Automation`: all non-Food single-stat focuses targeting 0 surplus food.
     * Mirrors `CityFocus.Companion.zeroFoodFocuses`.
     */
    static const gdx::OrderedSet<CityFocus>& zeroFoodFocuses();

    /** Convenience predicate mirroring `focus in CityFocus.zeroFoodFocuses`. */
    static bool isZeroFoodFocus(CityFocus focus);

    static nlohmann::json toJson(CityFocus focus);
    static CityFocus fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::logic::city` for ergonomic ADL access.
const CityFocusMetadata& cityFocusMetadata(CityFocus focus);
const std::string& cityFocusName(CityFocus focus);
const std::string& cityFocusLabel(CityFocus focus);
bool cityFocusTableEnabled(CityFocus focus);
std::optional<models::stats::Stat> cityFocusStat(CityFocus focus);
const std::string& cityFocusBindingName(CityFocus focus);
float cityFocusStatMultiplier(CityFocus focus, models::stats::Stat stat);
const std::vector<models::stats::Stat>& cityFocusStatValuesForFocus(CityFocus focus);
CityFocus cityFocusValueOf(std::string_view focusName);
std::optional<CityFocus> cityFocusSafeValueOf(std::string_view focusName);
CityFocus cityFocusSafeValueOf(models::stats::Stat stat);

std::ostream& operator<<(std::ostream& os, CityFocus focus);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, CityFocus focus);
void from_json(const nlohmann::json& j, CityFocus& focus);

} // namespace unciv::logic::city
