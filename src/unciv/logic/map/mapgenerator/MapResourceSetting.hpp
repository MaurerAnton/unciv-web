#pragma once

#include "gdx/KotlinCompat.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map::mapgenerator {

/**
 * Resource richness setting used during map generation.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.MapResourceSetting` 1:1.
 * Note: Kotlin's `default` enumerator is named `Default` (aliased as `defaultSetting`)
 * because `default` is a reserved C++ keyword; its canonical Kotlin enum name `"default"`
 * and display label `"Default"` are preserved identically in `MapResourceSettingUtil`.
 */
enum class MapResourceSetting {
    Sparse = 0,
    Default = 1,
    Abundant = 2,
    /** Deprecated since 4.10.7, moved to MapParameters. */
    StrategicBalance = 3,
    /** Deprecated since 4.10.7, moved to MapParameters. */
    LegendaryStart = 4,

    // Compatibility aliases matching Kotlin camelCase enumerator names where valid C++ identifiers.
    sparse = Sparse,
    defaultSetting = Default,
    abundant = Abundant,
    strategicBalance = StrategicBalance,
    legendaryStart = LegendaryStart
};

inline constexpr std::size_t MAP_RESOURCE_SETTING_COUNT = 5;

/** Static metadata describing a `MapResourceSetting` enumerator. */
struct MapResourceSettingMetadata {
    MapResourceSetting setting;
    /** Canonical Kotlin enum constant name (e.g. `"sparse"`, `"default"`, `"abundant"`). */
    std::string name;
    /** Display label serialized in `MapParameters.mapResources` (e.g. `"Sparse"`, `"Default"`). */
    std::string label;
    int randomLuxuriesPercent;
    int regionalLuxuriesDelta;
    float specialLuxuriesTargetFactor;
    float bonusFrequencyMultiplier;
    /** True for legacy settings annotated `@Deprecated("Since 4.10.7, moved to mapParameters")`. */
    bool deprecated;
};

/**
 * Companion utilities, property accessors, and lookup helpers mirroring
 * `MapResourceSetting` and `MapResourceSetting.Companion`.
 */
class MapResourceSettingUtil {
public:
    /** All 5 settings in canonical declaration order (`MapResourceSetting.entries`). */
    static const std::array<MapResourceSetting, MAP_RESOURCE_SETTING_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<MapResourceSetting, MAP_RESOURCE_SETTING_COUNT>& values();

    /** Returns full metadata for [setting]. */
    static const MapResourceSettingMetadata& metadata(MapResourceSetting setting);

    /** Canonical Kotlin enum constant name (`"sparse"`, `"default"`, `"abundant"`, ...). */
    static const std::string& name(MapResourceSetting setting);

    /** Display label (`"Sparse"`, `"Default"`, `"Abundant"`, `"Strategic Balance"`, `"Legendary Start"`). */
    static const std::string& label(MapResourceSetting setting);

    static int randomLuxuriesPercent(MapResourceSetting setting);
    static int regionalLuxuriesDelta(MapResourceSetting setting);
    static float specialLuxuriesTargetFactor(MapResourceSetting setting);
    static float bonusFrequencyMultiplier(MapResourceSetting setting);

    /** Mirrors private `MapResourceSetting.active()` (true iff not `@Deprecated`). */
    static bool isActive(MapResourceSetting setting);

    /** Returns true iff this setting is annotated `@Deprecated`. */
    static bool isDeprecated(MapResourceSetting setting);

    /** Zero-based declaration ordinal matching Kotlin's `Enum.ordinal`. */
    static int ordinal(MapResourceSetting setting);

    /** Mirrors `MapResourceSetting.Companion.activeLabels()`. */
    static std::vector<std::string> activeLabels();

    /**
     * Mirrors `MapResourceSetting.Companion.safeValueOf(label: String)`:
     * matches by display `label` (including deprecated entries) and falls back to `Default`.
     */
    static MapResourceSetting safeValueOf(std::string_view label);

    /** Exact lookup by Kotlin enum constant `name`; throws `std::invalid_argument` if invalid. */
    static MapResourceSetting valueOf(std::string_view enumName);

    /** Safe lookup by Kotlin enum constant `name`, returning `std::nullopt` if absent. */
    static std::optional<MapResourceSetting> safeValueOfName(std::string_view enumName);

    /** Returns true iff `enumName` matches a canonical Kotlin enum constant name. */
    static bool isValid(std::string_view enumName);

    /** Returns true iff `label` matches any entry's display label. */
    static bool isValidLabel(std::string_view label);

    /** Ordered set of all canonical Kotlin enum constant names. */
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(MapResourceSetting setting);
    static MapResourceSetting fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::logic::map::mapgenerator` for ergonomic ADL access.
const MapResourceSettingMetadata& mapResourceSettingMetadata(MapResourceSetting setting);
const std::string& mapResourceSettingName(MapResourceSetting setting);
const std::string& mapResourceSettingLabel(MapResourceSetting setting);
std::vector<std::string> mapResourceSettingActiveLabels();
MapResourceSetting mapResourceSettingSafeValueOf(std::string_view label);

std::ostream& operator<<(std::ostream& os, MapResourceSetting setting);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, MapResourceSetting setting);
void from_json(const nlohmann::json& j, MapResourceSetting& setting);

} // namespace unciv::logic::map::mapgenerator
