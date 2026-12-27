#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/models/stats/GameResource.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>

namespace unciv::models::stats {

/**
 * The seven fundamental yield/currency stats in Unciv.
 *
 * Mirrors `com.unciv.models.stats.Stat`.
 * Declaration order matches `Stat.entries` in upstream Kotlin.
 */
enum class Stat {
    Production,
    Food,
    Gold,
    Science,
    Culture,
    Happiness,
    Faith
};

inline constexpr std::size_t STAT_COUNT = 7;

/** Static metadata describing a [Stat] enumerator. */
struct StatMetadata {
    Stat stat;
    std::string name;
    std::string notificationIcon;
    std::string purchaseSoundName;
    char32_t codePoint;
    std::string character;
    gdx::Color color;
    bool isCityWide;
};

/** `GameResource` adapter wrapping a [Stat] value. */
class StatGameResource final : public GameResource {
public:
    explicit StatGameResource(Stat stat);

    const std::string& getName() const override;
    Kind getKind() const override { return Kind::Stat; }
    std::optional<Stat> asStat() const override { return stat_; }

    Stat stat() const { return stat_; }

private:
    Stat stat_;
};

/**
 * Companion utilities and EnumLookup functionality for [Stat].
 * Mirrors `Stat.Companion : EnumLookup<Stat>(entries)`.
 */
class StatUtil {
public:
    /** All seven stats in canonical declaration order (`Stat.entries`). */
    static const std::array<Stat, STAT_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<Stat, STAT_COUNT>& values();

    /** Returns full metadata for the given [Stat]. */
    static const StatMetadata& metadata(Stat stat);

    /** Canonical English enum name (e.g. "Production", "Gold"). */
    static const std::string& name(Stat stat);

    /** Notification icon texture path (e.g. "StatIcons/Production"). */
    static const std::string& notificationIcon(Stat stat);

    /** Base filename of the purchase sound (`UncivSound::fileName`, e.g. "coin"). */
    static const std::string& purchaseSoundName(Stat stat);

    /** Unicode code point of the font icon symbol (from `Fonts`). */
    static char32_t codePoint(Stat stat);

    /** UTF-8 string containing the font icon character for this stat. */
    static const std::string& character(Stat stat);

    /** UI accent color for this stat. */
    static const gdx::Color& color(Stat stat);

    /** True for city-scoped stats (`Production`, `Food`), false for civ-wide stats. */
    static bool isCityWide(Stat stat);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static Stat valueOf(std::string_view statName);

    /** Safe lookup by canonical enum name (`EnumLookup::safeValueOf`). */
    static std::optional<Stat> safeValueOf(std::string_view statName);

    /** Returns true iff [statName] matches a canonical [Stat] name (`EnumLookup::isValid`). */
    static bool isValid(std::string_view statName);

    /** Mirrors `Stat.isStat(name)`. */
    static bool isStat(std::string_view statName);

    /** Set of all canonical stat names in declaration order (`EnumLookup::names`). */
    static const gdx::OrderedSet<std::string>& names();

    /** Mirrors `Stat.statsUsableToBuy = setOf(Gold, Food, Science, Culture, Faith)`. */
    static const gdx::OrderedSet<Stat>& statsUsableToBuy();

    /** Mirrors `Stat.statsWithCivWideField = setOf(Gold, Science, Culture, Faith, Happiness)`. */
    static const gdx::OrderedSet<Stat>& statsWithCivWideField();

    /** Unicode code points of all 7 stat font symbols (`Stat.fontChars`). */
    static const gdx::OrderedSet<char32_t>& fontChars();

    /** UTF-8 single-glyph strings for all 7 stat font symbols. */
    static const gdx::OrderedSet<std::string>& fontCharStrings();

    /** Returns true if UTF-8 [text] contains any stat font icon glyph. */
    static bool containsFontChar(std::string_view text);

    static bool isUsableToBuy(Stat stat);
    static bool hasCivWideField(Stat stat);

    /** Returns the static-lifetime `GameResource` view of [stat]. */
    static const GameResource& asGameResource(Stat stat);

    static nlohmann::json toJson(Stat stat);
    static Stat fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::stats` for ergonomic ADL access.
const StatMetadata& statMetadata(Stat stat);
const std::string& statName(Stat stat);
const std::string& statNotificationIcon(Stat stat);
const std::string& statPurchaseSoundName(Stat stat);
char32_t statCodePoint(Stat stat);
const std::string& statCharacter(Stat stat);
const gdx::Color& statColor(Stat stat);
bool isStatCityWide(Stat stat);
bool isStat(std::string_view statName);
Stat statValueOf(std::string_view statName);
std::optional<Stat> statSafeValueOf(std::string_view statName);
const GameResource& asGameResource(Stat stat);

std::ostream& operator<<(std::ostream& os, Stat stat);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, Stat stat);
void from_json(const nlohmann::json& j, Stat& stat);

} // namespace unciv::models::stats
