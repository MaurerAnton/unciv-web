#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::tile {

/**
 * Classification of tile resources in `TileResources.json`.
 *
 * Mirrors `com.unciv.models.ruleset.tile.ResourceType(val color: String)`.
 */
enum class ResourceType {
    Luxury,
    Strategic,
    Bonus
};

inline constexpr std::size_t RESOURCE_TYPE_COUNT = 3;

/** Static metadata describing a `ResourceType` enumerator. */
struct ResourceTypeMetadata {
    ResourceType type;
    std::string name;
    /** Hex RGB color string matching Kotlin's `ResourceType.color` (e.g. `"#ffd800"`). */
    std::string color;
};

/** Utility and lookup helpers mirroring Kotlin's `ResourceType` enum methods and companion. */
class ResourceTypeUtil {
public:
    /** All resource types in canonical declaration order (`ResourceType.entries`). */
    static const std::array<ResourceType, RESOURCE_TYPE_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<ResourceType, RESOURCE_TYPE_COUNT>& values();

    /** Returns full metadata for the given `ResourceType`. */
    static const ResourceTypeMetadata& metadata(ResourceType type);

    /** Canonical English enum name (`"Luxury"`, `"Strategic"`, `"Bonus"`). */
    static const std::string& name(ResourceType type);

    /** Hex RGB color string (`"#ffd800"`, `"#c14d00"`, `"#a8c3c9"`). */
    static const std::string& color(ResourceType type);

    /**
     * Parses `color(type)` into a `gdx::Color`.
     * Mirrors `ResourceType.getColor(): Color = Color.valueOf(color)`.
     */
    static gdx::Color getColor(ResourceType type);

    /** Zero-based declaration ordinal matching Kotlin's `ResourceType.ordinal`. */
    static int ordinal(ResourceType type);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static ResourceType valueOf(std::string_view typeName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<ResourceType> safeValueOf(std::string_view typeName);

    /** Returns true iff `typeName` matches a canonical `ResourceType` name. */
    static bool isValid(std::string_view typeName);

    /** Ordered set of all canonical `ResourceType` names. */
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(ResourceType type);
    static ResourceType fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::ruleset::tile` for ergonomic ADL access.
const ResourceTypeMetadata& resourceTypeMetadata(ResourceType type);
const std::string& resourceTypeName(ResourceType type);
const std::string& resourceTypeColor(ResourceType type);
gdx::Color getColor(ResourceType type);
ResourceType resourceTypeValueOf(std::string_view typeName);
std::optional<ResourceType> resourceTypeSafeValueOf(std::string_view typeName);

std::ostream& operator<<(std::ostream& os, ResourceType type);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, ResourceType type);
void from_json(const nlohmann::json& j, ResourceType& type);

} // namespace unciv::models::ruleset::tile
