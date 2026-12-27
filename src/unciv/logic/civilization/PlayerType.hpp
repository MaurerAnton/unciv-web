#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/metadata/Player.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization {

/**
 * Distinguishes AI-controlled civilizations from human-controlled civilizations.
 *
 * Mirrors `com.unciv.logic.civilization.PlayerType : IsPartOfGameInfoSerialization` 1:1.
 */
enum class PlayerType {
    AI,
    Human
};

inline constexpr std::size_t PLAYER_TYPE_COUNT = 2;

/**
 * Companion utilities, lookup helpers, metadata conversion, and JSON serialization
 * for [PlayerType].
 */
class PlayerTypeUtil {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** All player types in canonical declaration order (`PlayerType.entries`). */
    static const std::array<PlayerType, PLAYER_TYPE_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `PlayerType.values()`. */
    static const std::array<PlayerType, PLAYER_TYPE_COUNT>& values();

    /** Canonical enum constant name (`"AI"` or `"Human"`). */
    static const std::string& name(PlayerType type);

    /** Zero-based declaration ordinal matching Kotlin's `PlayerType.ordinal`. */
    static int ordinal(PlayerType type);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static PlayerType valueOf(std::string_view typeName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<PlayerType> safeValueOf(std::string_view typeName);

    /** Returns `true` iff [typeName] matches a canonical [PlayerType] name. */
    static bool isValid(std::string_view typeName);

    /** Ordered set of all canonical [PlayerType] names. */
    static const gdx::OrderedSet<std::string>& names();

    /** Bridges to `unciv::models::metadata::PlayerType` without ODR conflict. */
    static constexpr models::metadata::PlayerType toMetadataPlayerType(PlayerType type) noexcept {
        return type == PlayerType::Human ? models::metadata::PlayerType::Human
                                         : models::metadata::PlayerType::AI;
    }

    /** Bridges from `unciv::models::metadata::PlayerType` without ODR conflict. */
    static constexpr PlayerType fromMetadataPlayerType(
        models::metadata::PlayerType type) noexcept {
        return type == models::metadata::PlayerType::Human ? PlayerType::Human
                                                           : PlayerType::AI;
    }

    static nlohmann::json toJson(PlayerType type);
    static PlayerType fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::logic::civilization` for ergonomic ADL access.
const std::string& playerTypeName(PlayerType type);
int playerTypeOrdinal(PlayerType type);
PlayerType playerTypeValueOf(std::string_view typeName);
std::optional<PlayerType> playerTypeSafeValueOf(std::string_view typeName);

std::ostream& operator<<(std::ostream& os, PlayerType type);

// nlohmann::json ADL serialization hooks for PlayerType.
void to_json(nlohmann::json& j, PlayerType type);
void from_json(const nlohmann::json& j, PlayerType& type);

} // namespace unciv::logic::civilization
