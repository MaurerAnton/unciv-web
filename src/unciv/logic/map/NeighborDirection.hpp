#pragma once

#include "gdx/KotlinCompat.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::logic::map {

/**
 * The six hex neighbor directions identified by clock position (2, 4, 6, 8, 10, 12).
 *
 * Mirrors com.unciv.logic.map.NeighborDirection(val clockPosition: Int) 1:1.
 */
enum class NeighborDirection {
    TopRight,
    BottomRight,
    Bottom,
    BottomLeft,
    TopLeft,
    Top
};

inline constexpr std::size_t NEIGHBOR_DIRECTION_COUNT = 6;

/** Static metadata describing a NeighborDirection enumerator. */
struct NeighborDirectionMetadata {
    NeighborDirection direction;
    std::string name;
    int clockPosition;
};

/** Utility and lookup helpers mirroring NeighborDirection enum properties and companion. */
class NeighborDirectionUtil {
public:
    /** All directions in canonical declaration order (NeighborDirection.entries). */
    static const std::array<NeighborDirection, NEIGHBOR_DIRECTION_COUNT>& entries();

    /** Alias for entries() matching Java/Kotlin values(). */
    static const std::array<NeighborDirection, NEIGHBOR_DIRECTION_COUNT>& values();

    /** Returns full metadata for the given NeighborDirection. */
    static const NeighborDirectionMetadata& metadata(NeighborDirection direction);

    /** Canonical English enum name (e.g. "TopRight", "BottomLeft"). */
    static const std::string& name(NeighborDirection direction);

    /** Clock position for the direction (2, 4, 6, 8, 10, or 12). */
    static int clockPosition(NeighborDirection direction) noexcept;

    /** Zero-based declaration ordinal matching Kotlin's NeighborDirection.ordinal. */
    static int ordinal(NeighborDirection direction) noexcept;

    /**
     * Map from clock position (2, 4, 6, 8, 10, 12) to NeighborDirection.
     * Mirrors NeighborDirection.byClockPosition.
     */
    static const gdx::OrderedMap<int, NeighborDirection>& byClockPosition();

    /** Looks up a NeighborDirection by clock position, returning std::nullopt if invalid. */
    static std::optional<NeighborDirection> fromClockPosition(int clockPos) noexcept;

    /** Exact lookup by canonical enum name; throws std::invalid_argument if invalid. */
    static NeighborDirection valueOf(std::string_view dirName);

    /** Safe lookup by canonical enum name, returning std::nullopt if absent. */
    static std::optional<NeighborDirection> safeValueOf(std::string_view dirName);

    /** Returns true iff dirName matches a canonical NeighborDirection name. */
    static bool isValid(std::string_view dirName);

    /** Ordered set of all canonical NeighborDirection names. */
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(NeighborDirection direction);
    static NeighborDirection fromJson(const nlohmann::json& j);
};

// Free helper functions in unciv::logic::map for ergonomic ADL access.
const NeighborDirectionMetadata& neighborDirectionMetadata(NeighborDirection direction);
const std::string& neighborDirectionName(NeighborDirection direction);
int clockPosition(NeighborDirection direction) noexcept;
const gdx::OrderedMap<int, NeighborDirection>& neighborDirectionByClockPosition();
std::optional<NeighborDirection> neighborDirectionFromClockPosition(int clockPos) noexcept;
NeighborDirection neighborDirectionValueOf(std::string_view dirName);
std::optional<NeighborDirection> neighborDirectionSafeValueOf(std::string_view dirName);

std::ostream& operator<<(std::ostream& os, NeighborDirection direction);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, NeighborDirection direction);
void from_json(const nlohmann::json& j, NeighborDirection& direction);

} // namespace unciv::logic::map
