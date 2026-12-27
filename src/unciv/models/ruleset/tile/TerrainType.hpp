#pragma once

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
 * Classification of terrain definitions in `Terrains.json`.
 *
 * Mirrors `com.unciv.models.ruleset.tile.TerrainType(val isBaseTerrain: Boolean)`.
 */
enum class TerrainType {
    Land,
    Water,
    TerrainFeature,
    NaturalWonder
};

inline constexpr std::size_t TERRAIN_TYPE_COUNT = 4;

/** Static metadata describing a `TerrainType` enumerator. */
struct TerrainTypeMetadata {
    TerrainType type;
    std::string name;
    bool isBaseTerrain;
};

/** Utility and lookup helpers mirroring Kotlin's `TerrainType` enum properties and companion. */
class TerrainTypeUtil {
public:
    /** All terrain types in canonical declaration order (`TerrainType.entries`). */
    static const std::array<TerrainType, TERRAIN_TYPE_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<TerrainType, TERRAIN_TYPE_COUNT>& values();

    /** Returns full metadata for the given `TerrainType`. */
    static const TerrainTypeMetadata& metadata(TerrainType type);

    /** Canonical English enum name (e.g. `"Land"`, `"TerrainFeature"`). */
    static const std::string& name(TerrainType type);

    /** Mirrors `TerrainType.isBaseTerrain` (`true` for `Land` and `Water`, `false` otherwise). */
    static bool isBaseTerrain(TerrainType type);

    /** Zero-based declaration ordinal matching Kotlin's `TerrainType.ordinal`. */
    static int ordinal(TerrainType type);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static TerrainType valueOf(std::string_view typeName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<TerrainType> safeValueOf(std::string_view typeName);

    /** Returns true iff `typeName` matches a canonical `TerrainType` name. */
    static bool isValid(std::string_view typeName);

    /** Ordered set of all canonical `TerrainType` names. */
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(TerrainType type);
    static TerrainType fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::ruleset::tile` for ergonomic ADL access.
const TerrainTypeMetadata& terrainTypeMetadata(TerrainType type);
const std::string& terrainTypeName(TerrainType type);
bool isBaseTerrain(TerrainType type);
TerrainType terrainTypeValueOf(std::string_view typeName);
std::optional<TerrainType> terrainTypeSafeValueOf(std::string_view typeName);

std::ostream& operator<<(std::ostream& os, TerrainType type);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, TerrainType type);
void from_json(const nlohmann::json& j, TerrainType& type);

} // namespace unciv::models::ruleset::tile
