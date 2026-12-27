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

namespace unciv::logic::civilization::diplomacy {

/**
 * Diplomatic state between two civilizations.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.DiplomaticStatus : IsPartOfGameInfoSerialization` 1:1.
 * Underlying type intentionally remains default `int` to match `ForwardDecls.hpp`.
 */
enum class DiplomaticStatus {
    Peace,
    Protector, // City-state's diplomacy for major civ can be marked as Protector, not vice versa.
    War,
    DefensivePact
};

inline constexpr std::size_t DIPLOMATIC_STATUS_COUNT = 4;

/**
 * Companion utilities, lookup helpers, and JSON serialization for [DiplomaticStatus].
 */
class DiplomaticStatusUtil {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** All diplomatic statuses in canonical declaration order (`DiplomaticStatus.entries`). */
    static const std::array<DiplomaticStatus, DIPLOMATIC_STATUS_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `DiplomaticStatus.values()`. */
    static const std::array<DiplomaticStatus, DIPLOMATIC_STATUS_COUNT>& values();

    /** Canonical enum constant name (`"Peace"`, `"Protector"`, `"War"`, `"DefensivePact"`). */
    static const std::string& name(DiplomaticStatus status);

    /** Zero-based declaration ordinal matching Kotlin's `DiplomaticStatus.ordinal`. */
    static int ordinal(DiplomaticStatus status);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static DiplomaticStatus valueOf(std::string_view statusName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<DiplomaticStatus> safeValueOf(std::string_view statusName);

    /** Returns `true` iff [statusName] matches a canonical [DiplomaticStatus] name. */
    static bool isValid(std::string_view statusName);

    /** Ordered set of all canonical [DiplomaticStatus] names. */
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(DiplomaticStatus status);
    static DiplomaticStatus fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::logic::civilization::diplomacy` for ergonomic ADL access.
const std::string& diplomaticStatusName(DiplomaticStatus status);
int diplomaticStatusOrdinal(DiplomaticStatus status);
DiplomaticStatus diplomaticStatusValueOf(std::string_view statusName);
std::optional<DiplomaticStatus> diplomaticStatusSafeValueOf(std::string_view statusName);

std::ostream& operator<<(std::ostream& os, DiplomaticStatus status);

// nlohmann::json ADL serialization hooks for DiplomaticStatus.
void to_json(nlohmann::json& j, DiplomaticStatus status);
void from_json(const nlohmann::json& j, DiplomaticStatus& status);

} // namespace unciv::logic::civilization::diplomacy
