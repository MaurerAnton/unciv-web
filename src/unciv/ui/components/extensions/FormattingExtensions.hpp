#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"

#include <chrono>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace unciv::ui::components::extensions {

/**
 * Time unit enum mirroring Java's `java.time.temporal.ChronoUnit` subset
 * used when formatting `gdx::Duration` values.
 * Declaration order ascends from smallest to largest unit (so descending
 * comparison iterates Days -> Hours -> Minutes -> Seconds).
 */
enum class ChronoUnit {
    Seconds = 0,
    Minutes = 1,
    Hours = 2,
    Days = 3
};

/** Returns the standard Java `ChronoUnit.toString()` label ("Seconds", "Minutes", "Hours", "Days"). */
std::string chronoUnitName(ChronoUnit unit);

/** Translate a percentage number - e.g. "25" - to the multiplication value - e.g. 1.25f. */
float toPercent(std::string_view value);

/** Translate a percentage number - e.g. 25 - to the multiplication value - e.g. 1.25f. */
float toPercent(int value);

/** Translate a percentage number - e.g. 25.0f - to the multiplication value - e.g. 1.25f. */
float toPercent(float value);

/**
 * Convert a resource name into "Consumes [amount] [resource]" string (untranslated).
 *
 * @param resourceName The resource name.
 * @param amount       The consumed quantity.
 * @param isStockpiled Whether to append " /<turn-glyph>".
 * @param available    Appends " ({[available] available})" when >= 0.
 */
std::string getConsumesAmountString(std::string_view resourceName,
                                    int amount,
                                    bool isStockpiled,
                                    int available = -1);

/**
 * Convert a resource name into "Costs [amount] [resource]" string (untranslated).
 *
 * @param resourceName The resource name.
 * @param amount       The cost quantity.
 * @param available    Appends " ({[available] available})" when >= 0.
 */
std::string getCostsAmountString(std::string_view resourceName,
                                 int amount,
                                 int available = -1);

/** Convert a resource name into "Need [amount] more [resource]" string (untranslated). */
std::string getNeedMoreAmountString(std::string_view resourceName, int amount);

/** Formats an integer with a leading '+' if positive, localized via `tr`. */
std::string toStringSigned(int value);

/** Formats the [duration] into a translated string (e.g. "[2] Hours, [5] Minutes"). */
std::string formatDuration(gdx::Duration duration);

/** Formats the [duration] into a translated string showing only the most significant time unit. */
std::string formatDurationShort(gdx::Duration duration);

/**
 * Standardize date formatting so dates are presented in a consistent style and all decisions
 * to change date handling are encapsulated here.
 *
 * Mirrors `com.unciv.ui.components.extensions.UncivDateFormat`.
 */
class UncivDateFormat {
public:
    UncivDateFormat() = delete;

    /** Format a date (`gdx::Instant`) to ISO format with minutes ("yyyy-MM-dd HH:mm"). */
    static std::string formatDate(gdx::Instant date);

    /**
     * Parse an UTC date as passed by online APIs ("yyyy-MM-dd'T'HH:mm:ss'Z'").
     * Example: `UncivDateFormat::parseDate("2021-04-11T14:43:33Z")`.
     * Throws `std::invalid_argument` if the input does not match the UTC format.
     */
    static gdx::Instant parseDate(std::string_view text);
};

/** Format a Vector2 like (0,0) instead of (0.0,0.0) like `Vector2::toString()` does. */
std::string toPrettyString(const gdx::Vector2& vec);

} // namespace unciv::ui::components::extensions
