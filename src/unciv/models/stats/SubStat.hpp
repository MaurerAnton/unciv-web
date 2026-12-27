#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/stats/GameResource.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>

namespace unciv::models::stats {

/**
 * Secondary game resources that behave like stats but are not part of the
 * primary 7-field [Stats] container.
 *
 * Mirrors `com.unciv.models.stats.SubStat`.
 */
enum class SubStat {
    GoldenAgePoints,
    StoredFood // city-scoped
};

inline constexpr std::size_t SUBSTAT_COUNT = 2;

/** Static metadata describing a [SubStat] enumerator. */
struct SubStatMetadata {
    SubStat subStat;
    std::string name; // Kotlin Enum.name (e.g. "GoldenAgePoints")
    std::string text; // Display/rules text (e.g. "Golden Age points")
    std::string icon; // NotificationIcon texture path
};

/** `GameResource` adapter wrapping a [SubStat] value. */
class SubStatGameResource final : public GameResource {
public:
    explicit SubStatGameResource(SubStat subStat);

    const std::string& getName() const override;
    Kind getKind() const override { return Kind::SubStat; }
    std::optional<SubStat> asSubStat() const override { return subStat_; }

    SubStat subStat() const { return subStat_; }

private:
    SubStat subStat_;
};

/**
 * Companion utilities and EnumLookup functionality for [SubStat].
 * Mirrors `SubStat.Companion : EnumLookup<SubStat>(entries, { it.text })`.
 */
class SubStatUtil {
public:
    /** All sub-stats in declaration order (`SubStat.entries`). */
    static const std::array<SubStat, SUBSTAT_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<SubStat, SUBSTAT_COUNT>& values();

    static const SubStatMetadata& metadata(SubStat subStat);

    /** Kotlin enum identifier name ("GoldenAgePoints", "StoredFood"). */
    static const std::string& name(SubStat subStat);

    /** Human-readable/ruleset text ("Golden Age points", "Stored Food"). */
    static const std::string& text(SubStat subStat);

    /** Notification icon texture path ("StatIcons/Happiness", "StatIcons/Food"). */
    static const std::string& icon(SubStat subStat);

    /**
     * Safe lookup by `text` key (mirrors `EnumLookup<SubStat>(entries, { it.text }).safeValueOf`).
     * E.g. `"Golden Age points"` -> `SubStat::GoldenAgePoints`.
     */
    static std::optional<SubStat> safeValueOf(std::string_view textKey);

    /**
     * Checks whether [textKey] matches a `SubStat::text` value
     * (mirrors `EnumLookup<SubStat>(entries, { it.text }).isValid`).
     */
    static bool isValid(std::string_view textKey);

    /**
     * Set of all `SubStat::text` keys in declaration order
     * (mirrors `EnumLookup<SubStat>(entries, { it.text }).names()`).
     */
    static const gdx::OrderedSet<std::string>& names();

    /**
     * Lookup by Kotlin enum constant name ("GoldenAgePoints" / "StoredFood"),
     * matching Kotlin `SubStat.valueOf`. Throws `std::invalid_argument` if invalid.
     */
    static SubStat valueOf(std::string_view enumName);

    /** Safe lookup by Kotlin enum constant name ("GoldenAgePoints" / "StoredFood"). */
    static std::optional<SubStat> safeValueOfByEnumName(std::string_view enumName);

    /** Returns the static-lifetime `GameResource` view of [subStat]. */
    static const GameResource& asGameResource(SubStat subStat);

    static nlohmann::json toJson(SubStat subStat);
    static SubStat fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::stats` for ergonomic ADL access.
const SubStatMetadata& subStatMetadata(SubStat subStat);
const std::string& subStatName(SubStat subStat);
const std::string& subStatText(SubStat subStat);
const std::string& subStatIcon(SubStat subStat);
SubStat subStatValueOf(std::string_view enumName);
std::optional<SubStat> subStatSafeValueOf(std::string_view textKey);
const GameResource& asGameResource(SubStat subStat);

std::ostream& operator<<(std::ostream& os, SubStat subStat);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, SubStat subStat);
void from_json(const nlohmann::json& j, SubStat& subStat);

} // namespace unciv::models::stats
