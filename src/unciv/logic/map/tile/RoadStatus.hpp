#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::logic::map::tile {

/**
 * Road upgrade level on a map tile.
 *
 * You can use [RoadStatusUtil::name] to identify [Road] and [Railroad]
 * in string-based identification, as done in [RoadStatusUtil::improvement].
 *
 * Note: Order is important - ordinal values ARE compared (please interpret as "roadLevel"):
 * `RoadStatus::None < RoadStatus::Road < RoadStatus::Railroad`.
 *
 * Mirrors `com.unciv.logic.map.tile.RoadStatus` 1:1.
 */
enum class RoadStatus {
    None = 0,
    Road = 1,
    Railroad = 2
};

inline constexpr std::size_t ROAD_STATUS_COUNT = 3;

/** Static metadata describing a [RoadStatus] enumerator. */
struct RoadStatusMetadata {
    RoadStatus status;
    /** Canonical Kotlin enum constant name (`"None"`, `"Road"`, `"Railroad"`). */
    std::string name;
    /** Gold upkeep per turn. */
    int upkeep;
    /** Base movement cost across this road type. */
    float movement;
    /** Improved movement cost across this road type (e.g. after Machinery). */
    float movementImproved;
    /** Name of the worker removal action, or `std::nullopt` for [RoadStatus::None]. */
    std::optional<std::string> removeAction;
};

/**
 * Companion utilities, property accessors, and serialization helpers for [RoadStatus].
 *
 * Mirrors Kotlin's `RoadStatus` enum properties (`upkeep`, `movement`, `movementImproved`,
 * `removeAction`), `improvement(ruleset)`, and standard enum operations 1:1.
 */
class RoadStatusUtil {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** All road statuses in canonical declaration order (`RoadStatus.entries`). */
    static const std::array<RoadStatus, ROAD_STATUS_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `RoadStatus.values()`. */
    static const std::array<RoadStatus, ROAD_STATUS_COUNT>& values();

    /** Returns full metadata for the given [RoadStatus]. */
    static const RoadStatusMetadata& metadata(RoadStatus status);

    /** Canonical English enum constant name (`"None"`, `"Road"`, `"Railroad"`). */
    static const std::string& name(RoadStatus status);

    /** Zero-based declaration ordinal matching Kotlin's `RoadStatus.ordinal` ("roadLevel"). */
    static int ordinal(RoadStatus status);

    /** Mirrors `RoadStatus.upkeep`. */
    static int upkeep(RoadStatus status);

    /** Mirrors `RoadStatus.movement`. */
    static float movement(RoadStatus status);

    /** Mirrors `RoadStatus.movementImproved`. */
    static float movementImproved(RoadStatus status);

    /** Mirrors `RoadStatus.removeAction` (`std::nullopt` for [RoadStatus::None]). */
    static const std::optional<std::string>& removeAction(RoadStatus status);

    /**
     * Resolves the corresponding [models::ruleset::tile::TileImprovement] in [ruleset]
     * via `ruleset.tileImprovements[name]`.
     * Returns `nullptr` for [RoadStatus::None] (or if absent from [ruleset]).
     * Mirrors `@Readonly fun improvement(ruleset: Ruleset)`.
     */
    static const models::ruleset::tile::TileImprovement* improvement(
        RoadStatus status,
        const models::ruleset::Ruleset& ruleset);

    /** Mutable overload resolving the improvement in a non-const [ruleset]. */
    static models::ruleset::tile::TileImprovement* improvement(
        RoadStatus status,
        models::ruleset::Ruleset& ruleset);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static RoadStatus valueOf(std::string_view statusName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<RoadStatus> safeValueOf(std::string_view statusName);

    /** Lookup by worker removal action name (e.g. `"Remove Road"` -> [RoadStatus::Road]). */
    static std::optional<RoadStatus> fromRemoveAction(std::string_view actionName);

    /** Returns `true` iff [statusName] matches a canonical [RoadStatus] name. */
    static bool isValid(std::string_view statusName);

    /** Ordered set of all canonical [RoadStatus] names. */
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(RoadStatus status);
    static RoadStatus fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::logic::map::tile` for ergonomic ADL access.
const RoadStatusMetadata& roadStatusMetadata(RoadStatus status);
const std::string& roadStatusName(RoadStatus status);
int roadStatusOrdinal(RoadStatus status);
int roadStatusUpkeep(RoadStatus status);
float roadStatusMovement(RoadStatus status);
float roadStatusMovementImproved(RoadStatus status);
const std::optional<std::string>& roadStatusRemoveAction(RoadStatus status);
const models::ruleset::tile::TileImprovement* roadStatusImprovement(
    RoadStatus status,
    const models::ruleset::Ruleset& ruleset);
models::ruleset::tile::TileImprovement* roadStatusImprovement(
    RoadStatus status,
    models::ruleset::Ruleset& ruleset);
RoadStatus roadStatusValueOf(std::string_view statusName);
std::optional<RoadStatus> roadStatusSafeValueOf(std::string_view statusName);

std::ostream& operator<<(std::ostream& os, RoadStatus status);

// nlohmann::json ADL serialization hooks for RoadStatus.
void to_json(nlohmann::json& j, RoadStatus status);
void from_json(const nlohmann::json& j, RoadStatus& status);

} // namespace unciv::logic::map::tile
