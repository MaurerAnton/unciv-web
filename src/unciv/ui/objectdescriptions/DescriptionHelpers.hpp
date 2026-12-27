#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::ui::objectdescriptions {

/**
 * UTF-8 font glyph constants mirroring `com.unciv.ui.components.fonts.Fonts`
 * (encoded with pure ASCII hex escapes).
 */
namespace fonts {
inline constexpr const char* kTurn = "\xE2\x8F\xB3";            // U+23F3
inline constexpr const char* kStrength = "\xE2\x80\xA0";        // U+2020
inline constexpr const char* kRangedStrength = "\xE2\x80\xA1";  // U+2021
inline constexpr const char* kMovement = "\xE2\x9E\xA1";        // U+27A1
inline constexpr const char* kRange = "\xE2\x80\xA6";           // U+2026
inline constexpr const char* kProduction = "\xE2\x9A\x99";      // U+2699
inline constexpr const char* kGold = "\xC2\xA4";                // U+00A4
inline constexpr const char* kScience = "\xE2\x8D\xBE";         // U+237E
inline constexpr const char* kBullet = "\xE2\x80\xA2";          // U+2022
} // namespace fonts

/** Callback emitting zero or more leading separator lines before uniques output. */
using LeadingSeparatorEmitter = std::function<void(std::vector<FormattedLineData>&)>;

/** Default separator emitter matching Kotlin `{ yield(FormattedLine()) }`. */
LeadingSeparatorEmitter defaultLeadingSeparator();

/**
 * Appends user-visible Uniques as translated text to [lineList].
 *
 * Follows JSON order.
 * Mirrors `IHasUniques.uniquesToDescription(lineList, exclude)`.
 */
std::vector<std::string>& uniquesToDescription(
    const models::ruleset::unique::IHasUniques& source,
    std::vector<std::string>& lineList,
    const std::function<bool(const models::ruleset::unique::Unique&)>& exclude = nullptr);

/**
 * Returns a fresh list of user-visible Uniques as translated text.
 * Mirrors `IHasUniques.uniquesToDescription(exclude = ...)`.
 */
std::vector<std::string> uniquesToDescription(
    const models::ruleset::unique::IHasUniques& source,
    const std::function<bool(const models::ruleset::unique::Unique&)>& exclude = nullptr);

/**
 * Builds a list of user-visible Uniques as `FormattedLineData` entries.
 * Pass an empty `LeadingSeparatorEmitter{}` (or `nullptr`) to omit any leading separator.
 * Mirrors `IHasUniques.uniquesToCivilopediaTextLines(leadingSeparator, colorConsumesResources, exclude)`.
 */
std::vector<FormattedLineData> uniquesToCivilopediaTextLines(
    const models::ruleset::unique::IHasUniques& source,
    const LeadingSeparatorEmitter& leadingSeparator = defaultLeadingSeparator(),
    bool colorConsumesResources = false,
    const std::function<bool(const models::ruleset::unique::Unique&)>& exclude = nullptr,
    const models::ruleset::Ruleset* ruleset = nullptr);

/**
 * Appends user-visible Uniques as `FormattedLineData` entries to [lineList].
 * Mirrors `IHasUniques.uniquesToCivilopediaTextLines(lineList, leadingSeparator, colorConsumesResources, exclude)`.
 */
void uniquesToCivilopediaTextLines(
    const models::ruleset::unique::IHasUniques& source,
    std::vector<FormattedLineData>& lineList,
    const LeadingSeparatorEmitter& leadingSeparator = defaultLeadingSeparator(),
    bool colorConsumesResources = false,
    const std::function<bool(const models::ruleset::unique::Unique&)>& exclude = nullptr,
    const models::ruleset::Ruleset* ruleset = nullptr);

/**
 * Mirrors `String.getConsumesAmountString(amount, isStockpiled, available)` from
 * `com.unciv.ui.components.extensions.FormattingExtensions`.
 */
std::string getConsumesAmountString(std::string_view resourceName,
                                    int amount,
                                    bool isStockpiled,
                                    int available = -1);

/**
 * Mirrors `String.getCostsAmountString(amount, available)` from
 * `com.unciv.ui.components.extensions.FormattingExtensions`.
 */
std::string getCostsAmountString(std::string_view resourceName,
                                 int amount,
                                 int available = -1);

/**
 * Mirrors `Int.toStringSigned()` from `com.unciv.ui.components.extensions.FormattingExtensions`.
 */
std::string toStringSigned(int value);

/**
 * Formats a `double` matching Kotlin/Java `Double.toString()` (preserving `.0` for integers).
 */
std::string formatDoubleKotlin(double value);

/**
 * Escapes ECMAScript regular-expression metacharacters so [literal] matches verbatim.
 */
std::string escapeRegex(std::string_view literal);

} // namespace unciv::ui::objectdescriptions
