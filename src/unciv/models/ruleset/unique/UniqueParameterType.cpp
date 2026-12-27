#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"

#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/expressions/Expressions.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/stats/SubStat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models::ruleset::unique {

namespace {

// ============================================================================
// Constants mirrored from com.unciv.Constants, BeliefType, SpyAction, Suppression
// ============================================================================

constexpr std::string_view kUppercaseAll = "All";
constexpr std::string_view kLowercaseAll = "all";
constexpr std::string_view kWounded = "Wounded";
constexpr std::string_view kFortified = "Fortified";
constexpr std::string_view kBarbarians = "Barbarians";
constexpr std::string_view kEmbarked = "Embarked";
constexpr std::string_view kCityStates = "City-States";
constexpr std::string_view kAiPlayer = "AI player";
constexpr std::string_view kHumanPlayer = "Human player";
constexpr std::string_view kFreshWaterFilter = "Fresh Water";
constexpr std::string_view kCoastal = "Coastal";
constexpr std::string_view kRiver = "River";
constexpr std::string_view kImpassable = "Impassable";
constexpr std::string_view kAllRoad = "All Road";
constexpr const char* kGrassland = "Grassland";
constexpr const char* kHill = "Hill";
constexpr const char* kForest = "Forest";
constexpr std::string_view kCancelImprovementOrder = "Cancel improvement order";
constexpr std::string_view kThisUnit = "This Unit";
constexpr std::string_view kTargetUnit = "Target Unit";

constexpr const char* kSuppressionParameterDocExample =
    "Tinman is supposed to automatically upgrade at tech Clockwork, and therefore Servos for its upgrade Mecha may not yet be researched!"
    " -or- *is supposed to automatically upgrade*";

constexpr const char* kSuppressionParameterDocDescription =
    "Suppresses one specific Ruleset validation warning. "
    "This can specify the full text verbatim including correct upper/lower case, "
    "or it can be a wildcard case-insensitive simple pattern starting and ending in an asterisk ('*'). "
    "If the suppression unique is used within an object or as modifier (not ModOptions), "
    "the wildcard symbols can be omitted, as selectivity is better due to the limited scope.";

constexpr std::size_t kSuppressionMinimumSelectivity = 12;
constexpr std::string_view kSuppressionDeprecationPattern =
    "unique \"~\" is deprecated as of ~, replace with";
constexpr std::string_view kSuppressionUntypedPattern =
    "unique \"~\" not found in Unciv's unique types, and is not used as a filtering unique";

bool isAllKeyword(std::string_view value) noexcept {
    return value == kUppercaseAll || value == kLowercaseAll;
}

// ============================================================================
// Thread-safe runtime hook storage
// ============================================================================

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UniqueParameterTypeUtil::RuntimeHooks& hooksSlot() {
    static UniqueParameterTypeUtil::RuntimeHooks hooks;
    return hooks;
}

UniqueParameterTypeUtil::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

// ============================================================================
// Index & helper utilities
// ============================================================================

std::size_t parameterTypeIndex(UniqueParameterType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(UNIQUE_PARAMETER_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid UniqueParameterType enum value");
    }
    return static_cast<std::size_t>(raw);
}

void appendSet(gdx::OrderedSet<std::string>& dst, const gdx::OrderedSet<std::string>& src) {
    for (const std::string& item : src) {
        dst.insert(item);
    }
}

std::string_view removeSurrounding(std::string_view text,
                                   std::string_view prefix,
                                   std::string_view suffix) noexcept {
    if (text.size() >= prefix.size() + suffix.size() &&
        gdx::str::startsWith(text, prefix) &&
        gdx::str::endsWith(text, suffix)) {
        return text.substr(prefix.size(), text.size() - prefix.size() - suffix.size());
    }
    return text;
}

// ============================================================================
// Kotlin-exact numeric parsing (locale-independent, cross-platform C++20)
// ============================================================================

bool isAsciiDigit(char ch) noexcept {
    return ch >= '0' && ch <= '9';
}

bool isAsciiHexDigit(char ch) noexcept {
    return (ch >= '0' && ch <= '9') ||
           (ch >= 'a' && ch <= 'f') ||
           (ch >= 'A' && ch <= 'F');
}

/**
 * Exact 1:1 mirror of Kotlin/JVM `String.toIntOrNull()` (base 10, no whitespace trimming,
 * optional single '+' or '-', signed 32-bit range).
 */
std::optional<std::int32_t> parseKotlinIntOrNull(std::string_view text) noexcept {
    if (text.empty()) {
        return std::nullopt;
    }
    std::size_t digitStart = 0;
    bool hasPlus = false;
    if (text[0] == '+') {
        hasPlus = true;
        digitStart = 1;
    } else if (text[0] == '-') {
        digitStart = 1;
    }
    if (digitStart >= text.size()) {
        return std::nullopt;
    }
    for (std::size_t i = digitStart; i < text.size(); ++i) {
        if (!isAsciiDigit(text[i])) {
            return std::nullopt;
        }
    }
    const char* parseBegin = hasPlus ? (text.data() + 1) : text.data();
    const char* parseEnd = text.data() + text.size();
    std::int32_t value = 0;
    const auto [ptr, ec] = std::from_chars(parseBegin, parseEnd, value);
    if (ec != std::errc{} || ptr != parseEnd) {
        return std::nullopt;
    }
    return value;
}

/**
 * Exact 1:1 mirror of Kotlin/JVM `String.toFloatOrNull() != null`
 * (`ScreenFloatValueRegEx` matching `java.lang.Float.parseFloat` syntax).
 */
bool isKotlinFloatLiteral(std::string_view text) noexcept {
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && static_cast<unsigned char>(text[start]) <= 0x20u) {
        ++start;
    }
    while (end > start && static_cast<unsigned char>(text[end - 1]) <= 0x20u) {
        --end;
    }
    if (start >= end) {
        return false;
    }

    std::string_view s = text.substr(start, end - start);
    if (s[0] == '+' || s[0] == '-') {
        s.remove_prefix(1);
        if (s.empty()) {
            return false;
        }
    }

    if (s == "NaN" || s == "Infinity") {
        return true;
    }

    // Optional float/double type suffix `[fFdD]` allowed after Number (both decimal and hex-float).
    const char last = s.back();
    if (last == 'f' || last == 'F' || last == 'd' || last == 'D') {
        s.remove_suffix(1);
        if (s.empty()) {
            return false;
        }
    }

    // Case 1: Hexadecimal floating-point literal: 0[xX](HexDigits.? | HexDigits?.HexDigits)[pP][+-]?Digits
    if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        std::size_t i = 2;
        std::size_t intHexDigits = 0;
        while (i < s.size() && isAsciiHexDigit(s[i])) {
            ++i;
            ++intHexDigits;
        }
        std::size_t fracHexDigits = 0;
        if (i < s.size() && s[i] == '.') {
            ++i;
            while (i < s.size() && isAsciiHexDigit(s[i])) {
                ++i;
                ++fracHexDigits;
            }
        }
        if (intHexDigits == 0 && fracHexDigits == 0) {
            return false;
        }
        if (i >= s.size() || (s[i] != 'p' && s[i] != 'P')) {
            return false;
        }
        ++i;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) {
            ++i;
        }
        std::size_t expDigits = 0;
        while (i < s.size() && isAsciiDigit(s[i])) {
            ++i;
            ++expDigits;
        }
        return expDigits > 0 && i == s.size();
    }

    // Case 2: Decimal floating-point literal: (Digits.?Digits? | .Digits)([eE][+-]?Digits)?
    std::size_t i = 0;
    std::size_t intDigits = 0;
    while (i < s.size() && isAsciiDigit(s[i])) {
        ++i;
        ++intDigits;
    }
    std::size_t fracDigits = 0;
    if (i < s.size() && s[i] == '.') {
        ++i;
        while (i < s.size() && isAsciiDigit(s[i])) {
            ++i;
            ++fracDigits;
        }
    }
    if (intDigits == 0 && fracDigits == 0) {
        return false;
    }
    if (i < s.size()) {
        if (s[i] != 'e' && s[i] != 'E') {
            return false;
        }
        ++i;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) {
            ++i;
        }
        std::size_t expDigits = 0;
        while (i < s.size() && isAsciiDigit(s[i])) {
            ++i;
            ++expDigits;
        }
        if (expDigits == 0) {
            return false;
        }
    }
    return i == s.size();
}

// ============================================================================
// MultiFilter (mirrors com.unciv.logic.MultiFilter 1:1)
// ============================================================================

constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

bool isMultiFilterAnd(std::string_view input) noexcept {
    return !input.empty() &&
           input.front() == '{' &&
           input.back() == '}' &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == ']' &&
           gdx::str::startsWith(input, kNotPrefix);
}

template <typename Predicate>
bool evalMultiFilter(std::string_view input,
                     const Predicate& filterFunction,
                     bool forUniqueValidityTests) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = removeSurrounding(input, "{", "}");
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = inner.find(kAndSeparator, pos);
            if (next == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction, forUniqueValidityTests);
            }
            if (!evalMultiFilter(
                    inner.substr(pos, next - pos), filterFunction, forUniqueValidityTests)) {
                return false;
            }
            pos = next + kAndSeparator.size();
        }
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner = removeSurrounding(input, kNotPrefix, "]");
        const bool internalResult =
            evalMultiFilter(inner, filterFunction, forUniqueValidityTests);
        return forUniqueValidityTests ? internalResult : !internalResult;
    }
    return filterFunction(input);
}

// ============================================================================
// Suppression.isValidFilter default implementation (mirrors Suppression.kt 1:1)
// ============================================================================

bool hasCommonSubstringLength(std::string_view x,
                              std::string_view y,
                              std::size_t minCommonLength) noexcept {
    if (x.size() <= minCommonLength || y.size() <= minCommonLength) {
        return false;
    }
    const std::size_t xLimit = x.size() - minCommonLength;
    const std::size_t yLimit = y.size() - minCommonLength;
    for (std::size_t xIndex = 0; xIndex < xLimit; ++xIndex) {
        for (std::size_t yIndex = 0; yIndex < yLimit; ++yIndex) {
            std::size_t matched = 0;
            const std::size_t maxLen = (std::min)(x.size() - xIndex, y.size() - yIndex);
            while (matched < maxLen) {
                const auto cx = static_cast<unsigned char>(x[xIndex + matched]);
                const auto cy = static_cast<unsigned char>(y[yIndex + matched]);
                if (std::tolower(cx) != std::tolower(cy)) {
                    break;
                }
                ++matched;
                if (matched >= minCommonLength) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool defaultSuppressionIsValidFilter(std::string_view parameterText) noexcept {
    if (parameterText.find('{') != std::string_view::npos ||
        parameterText.find('<') != std::string_view::npos) {
        return false;
    }
    if (hasCommonSubstringLength(
            parameterText, kSuppressionDeprecationPattern, kSuppressionMinimumSelectivity)) {
        return false;
    }
    if (hasCommonSubstringLength(
            parameterText, kSuppressionUntypedPattern, kSuppressionMinimumSelectivity)) {
        return false;
    }
    const bool startsStar = !parameterText.empty() && parameterText.front() == '*';
    const bool endsStar = !parameterText.empty() && parameterText.back() == '*';
    if (startsStar != endsStar) {
        return false;
    }
    if (parameterText.size() < kSuppressionMinimumSelectivity + 2) {
        return false;
    }
    return true;
}

// ============================================================================
// Ruleset hook query helpers (gracefully handle null ruleset or unset hooks)
// ============================================================================

gdx::OrderedSet<std::string> queryKeys(
    const std::function<gdx::OrderedSet<std::string>(const Ruleset&)>& getter,
    const Ruleset* ruleset) {
    if (ruleset == nullptr || !getter) {
        return {};
    }
    return getter(*ruleset);
}

bool queryHasKey(
    const std::function<bool(const Ruleset&, std::string_view)>& directCheck,
    const std::function<gdx::OrderedSet<std::string>(const Ruleset&)>& keysGetter,
    const Ruleset* ruleset,
    std::string_view key) {
    if (ruleset == nullptr) {
        return false;
    }
    if (directCheck) {
        return directCheck(*ruleset, key);
    }
    if (keysGetter) {
        return keysGetter(*ruleset).contains(std::string(key));
    }
    return false;
}

bool queryAnyUnique(
    const std::function<bool(const Ruleset&, std::string_view)>& predicate,
    const Ruleset* ruleset,
    std::string_view parameterText) {
    if (ruleset == nullptr || !predicate) {
        return false;
    }
    return predicate(*ruleset, parameterText);
}

// ============================================================================
// Static metadata table (all 63 entries in exact upstream declaration order)
// ============================================================================

struct RawParameterTypeEntry {
    UniqueParameterType type;
    const char* name;
    const char* parameterName;
    const char* docExample;
    const char* docDescription; // nullptr means std::nullopt
    const char* displayName;    // nullptr means default to parameterName
    UniqueParameterErrorSeverity severityDefault;
};

constexpr UniqueParameterErrorSeverity kDefaultSeverity =
    UniqueParameterErrorSeverity::RulesetSpecific;
constexpr UniqueParameterErrorSeverity kInvariantSeverity =
    UniqueParameterErrorSeverity::RulesetInvariant;
constexpr UniqueParameterErrorSeverity kFilteringSeverity =
    UniqueParameterErrorSeverity::PossibleFilteringUnique;

constexpr std::array<RawParameterTypeEntry, UNIQUE_PARAMETER_TYPE_COUNT> kRawEntries = {{
    {
        UniqueParameterType::Number,
        "Number",
        "amount",
        "3",
        "This indicates a whole number, possibly with a + or - sign, such as `2`, `+13`, or `-3`",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::PositiveNumber,
        "PositiveNumber",
        "positiveAmount",
        "3",
        "This indicates a positive whole number, larger than zero, a '+' sign is optional",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::NonNegativeNumber,
        "NonNegativeNumber",
        "nonNegativeAmount",
        "3",
        "This indicates a non-negative whole number, larger than or equal to zero, a '+' sign is optional",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::Fraction,
        "Fraction",
        "fraction",
        "0.5",
        "Indicates a fractional number, which can be negative",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::RelativeNumber,
        "RelativeNumber",
        "relativeAmount",
        "+20",
        "This indicates a number, usually with a + or - sign, such as `+25` (this kind of parameter is often followed by '%' which is nevertheless not part of the value)",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::Countable,
        "Countable",
        "countable",
        "1000",
        "This indicates a number or a numeric variable."
        "They can be tested in the developer console with `civ checkcountable` - for example, `civ checkcountable \"[Iron]+2\"`",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::KeywordAll,
        "KeywordAll",
        "'all'",
        "All",
        nullptr,
        nullptr,
        kInvariantSeverity
    },
    {
        UniqueParameterType::CombatantFilter,
        "CombatantFilter",
        "combatantFilter",
        "City",
        "This indicates a combatant, which can either be a unit or a city (when bombarding). Must either be `City` or a `mapUnitFilter`",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::MapUnitFilter,
        "MapUnitFilter",
        "mapUnitFilter",
        "Wounded",
        nullptr,
        "Map Unit Filters",
        kDefaultSeverity
    },
    {
        UniqueParameterType::BaseUnitFilter,
        "BaseUnitFilter",
        "baseUnitFilter",
        "Melee",
        nullptr,
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::UnitTypeFilter,
        "UnitTypeFilter",
        "unitType",
        "Water",
        "Can be 'Land', 'Water', 'Air', any unit type, a filtering Unique on a unit type",
        "Unit Type Filters",
        kDefaultSeverity
    },
    {
        UniqueParameterType::UnitName,
        "UnitName",
        "unit",
        "Musketman",
        nullptr,
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::GreatPerson,
        "GreatPerson",
        "greatPerson",
        "Great General",
        nullptr,
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::Stats,
        "Stats",
        "stats",
        "+1 Gold, +2 Production",
        "For example: `+2 Production, +3 Food`. Note that the stat names need to be capitalized!",
        nullptr,
        kInvariantSeverity
    },
    {
        UniqueParameterType::StatName,
        "StatName",
        "stat",
        "Culture",
        "This is one of the 7 major stats in the game - `Gold`, `Science`, `Production`, `Food`, `Happiness`, `Culture` and `Faith`. Note that the stat names need to be capitalized!",
        nullptr,
        kInvariantSeverity
    },
    {
        UniqueParameterType::CivWideStatName,
        "CivWideStatName",
        "civWideStat",
        "Gold",
        "All the following stats have civ-wide fields: `Gold`, `Science`, `Culture`, `Faith`",
        nullptr,
        kInvariantSeverity
    },
    {
        UniqueParameterType::CivFilter,
        "CivFilter",
        "civFilter",
        "City-States",
        nullptr,
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::NationFilter,
        "NationFilter",
        "nationFilter",
        "City-States",
        nullptr,
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::CityFilter,
        "CityFilter",
        "cityFilter",
        "Your",
        nullptr,
        "City filters",
        kDefaultSeverity
    },
    {
        UniqueParameterType::InCityFilter,
        "InCityFilter",
        "inCityFilter",
        "in all cities",
        nullptr,
        "In City Filters",
        kFilteringSeverity
    },
    {
        UniqueParameterType::BuildingName,
        "BuildingName",
        "buildingName",
        "Library",
        "The name of any building",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::BuildingFilter,
        "BuildingFilter",
        "buildingFilter",
        "Culture",
        nullptr,
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::PopulationFilter,
        "PopulationFilter",
        "populationFilter",
        "Followers of this Religion",
        nullptr,
        "Population Filters",
        kInvariantSeverity
    },
    {
        UniqueParameterType::TerrainFilter,
        "TerrainFilter",
        "terrainFilter",
        "Fresh Water",
        nullptr,
        "Terrain Filters",
        kDefaultSeverity
    },
    {
        UniqueParameterType::TileFilter,
        "TileFilter",
        "tileFilter",
        "Farm",
        "Anything that can be used either in an improvementFilter or in a terrainFilter can be used here, plus 'unimproved'",
        "Tile Filters",
        kDefaultSeverity
    },
    {
        UniqueParameterType::SimpleTerrain,
        "SimpleTerrain",
        "simpleTerrain",
        "Elevated",
        nullptr,
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::BaseTerrain,
        "BaseTerrain",
        "baseTerrain",
        kGrassland,
        "The name of any terrain that is a base terrain according to the json file",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::TerrainFeature,
        "TerrainFeature",
        "terrainFeature",
        kHill,
        "The name of any terrain that is a terrain feature according to the json file",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::TerrainName,
        "TerrainName",
        "terrainName",
        kForest,
        nullptr,
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::RegionType,
        "RegionType",
        "regionType",
        "Hybrid",
        nullptr,
        "Region Types",
        kDefaultSeverity
    },
    {
        UniqueParameterType::TerrainQuality,
        "TerrainQuality",
        "terrainQuality",
        "Undesirable",
        nullptr,
        "Terrain Quality",
        kInvariantSeverity
    },
    {
        UniqueParameterType::Promotion,
        "Promotion",
        "promotion",
        "Shock I",
        "The name of any promotion",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::Era,
        "Era",
        "era",
        "Ancient era",
        "The name of any era",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::EraFilter,
        "EraFilter",
        "eraFilter",
        "Ancient era",
        "The name of an era, `any era`, `Starting Era`, `pre-[era]`, `post-[era]`",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::Speed,
        "Speed",
        "speed",
        "Quick",
        "The name of any speed",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::Difficulty,
        "Difficulty",
        "difficulty",
        "Prince",
        "The name of any difficulty",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::ImprovementName,
        "ImprovementName",
        "improvementName",
        "Trading Post",
        "The name of any improvement excluding 'Cancel improvement order'",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::ImprovementFilter,
        "ImprovementFilter",
        "improvementFilter",
        "All Road",
        nullptr,
        "Improvement Filters",
        kDefaultSeverity
    },
    {
        UniqueParameterType::Resource,
        "Resource",
        "resource",
        "Iron",
        "The name of any resource",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::StockpiledResource,
        "StockpiledResource",
        "stockpiledResource",
        "Mana",
        "The name of any stockpiled resource",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::Stockpile,
        "Stockpile",
        "stockpile",
        "Mana",
        "The name of any stockpiled resource",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::ResourceFilter,
        "ResourceFilter",
        "resourceFilter",
        "Strategic",
        "A resource name, type, 'all', or a Stat listed in the resource's improvementStats",
        nullptr,
        kFilteringSeverity
    },
    {
        UniqueParameterType::BeliefTypeName,
        "BeliefTypeName",
        "beliefType",
        "Follower",
        "'Pantheon', 'Follower', 'Founder' or 'Enhancer'",
        nullptr,
        kInvariantSeverity
    },
    {
        UniqueParameterType::SpyAction,
        "SpyAction",
        "spyAction",
        "Counter-intelligence",
        "A spy action display name, e.g. `Counter-intelligence`, `Stealing Tech`",
        nullptr,
        kInvariantSeverity
    },
    {
        UniqueParameterType::Belief,
        "Belief",
        "belief",
        "God of War",
        "The name of any belief",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::ReligionFilter,
        "ReligionFilter",
        "religionFilter",
        "major",
        nullptr,
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::FoundingOrEnhancing,
        "FoundingOrEnhancing",
        "foundingOrEnhancing",
        "founding",
        "`founding` or `enhancing`",
        "Prophet Action Filters",
        kInvariantSeverity
    },
    {
        UniqueParameterType::Event,
        "Event",
        "event",
        "Inspiration",
        "The name of any event",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::Technology,
        "Technology",
        "tech",
        "Agriculture",
        "The name of any tech",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::TechFilter,
        "TechFilter",
        "techFilter",
        "Agriculture",
        nullptr,
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::Specialist,
        "Specialist",
        "specialist",
        "Merchant",
        "The name of any specialist",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::Policy,
        "Policy",
        "policy",
        "Oligarchy",
        "The name of any policy",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::PolicyFilter,
        "PolicyFilter",
        "policyFilter",
        "Oligarchy",
        "The name of any policy, a filtering Unique, any branch (matching only the branch itself),"
        " a branch name with \" Completed\" appended (matches if the branch is completed),"
        " or a policy branch as `[branchName] branch` (matching all policies in that branch).",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::VictoryT,
        "VictoryT",
        "victoryType",
        "Domination",
        "The name of any victory type: 'Cultural', 'Diplomatic', 'Domination', 'Scientific', 'Time' or one of your mod's VictoryTypes.json names",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::UnitNameGroup,
        "UnitNameGroup",
        "unitNameGroup",
        "Scientist",
        "The name of a unit name group found in UnitNameGroups.json, or one of their unique tags",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::CostOrStrength,
        "CostOrStrength",
        "costOrStrength",
        "Cost",
        "`Cost` or `Strength`",
        nullptr,
        kInvariantSeverity
    },
    {
        UniqueParameterType::UnitTriggerTarget,
        "UnitTriggerTarget",
        "unitTriggerTarget",
        "This Unit",
        "`This Unit` or `Target Unit`",
        nullptr,
        kDefaultSeverity
    },
    {
        UniqueParameterType::ModName,
        "ModName",
        "modFilter",
        "DeCiv Redux",
        "A Mod name, case-sensitive _or_ a simple wildcard filter beginning and ending in an Asterisk, case-insensitive.\n"
        "Note that this must use the Mod name as Unciv displays it, not the Repository name.\n"
        "There is a conversion affecting dashes and leading/trailing blanks. Please make sure not to get confused.",
        "Mod name filter",
        kInvariantSeverity
    },
    {
        UniqueParameterType::ValidationWarning,
        "ValidationWarning",
        "validationWarning",
        kSuppressionParameterDocExample,
        kSuppressionParameterDocDescription,
        "Mod-check warning",
        kInvariantSeverity
    },
    {
        UniqueParameterType::CivilopediaLink,
        "CivilopediaLink",
        "pediaLink",
        "Units/Settler",
        "A Civilopedia link in the form category/entry",
        "Unique Specials",
        kInvariantSeverity
    },
    {
        UniqueParameterType::Comment,
        "Comment",
        "comment",
        "comment",
        nullptr,
        "Unique Specials",
        kDefaultSeverity
    },
    {
        UniqueParameterType::LeaderTitle,
        "LeaderTitle",
        "leaderTitle",
        "Sovereign [leaderName] the Great",
        "Provides a leader title that includes the leader's name in parameters.",
        "Leader Title",
        kDefaultSeverity
    },
    {
        UniqueParameterType::Unknown,
        "Unknown",
        "param",
        "Unknown",
        nullptr,
        nullptr,
        kDefaultSeverity
    }
}};

const std::vector<UniqueParameterTypeMetadata>& metadataTable() {
    static const std::vector<UniqueParameterTypeMetadata> kTable = [] {
        std::vector<UniqueParameterTypeMetadata> table;
        table.reserve(UNIQUE_PARAMETER_TYPE_COUNT);
        for (const RawParameterTypeEntry& raw : kRawEntries) {
            UniqueParameterTypeMetadata meta;
            meta.type = raw.type;
            meta.name = raw.name;
            meta.parameterName = raw.parameterName;
            meta.docExample = raw.docExample;
            if (raw.docDescription != nullptr) {
                meta.docDescription = std::string(raw.docDescription);
            }
            meta.displayName = raw.displayName != nullptr ? raw.displayName : raw.parameterName;
            meta.severityDefault = raw.severityDefault;
            table.push_back(std::move(meta));
        }
        return table;
    }();
    return kTable;
}

const std::array<gdx::OrderedSet<std::string>, UNIQUE_PARAMETER_TYPE_COUNT>&
staticKnownValuesTable() {
    static const std::array<gdx::OrderedSet<std::string>, UNIQUE_PARAMETER_TYPE_COUNT> kSets = [] {
        std::array<gdx::OrderedSet<std::string>, UNIQUE_PARAMETER_TYPE_COUNT> sets{};

        auto setFor = [&](UniqueParameterType type) -> gdx::OrderedSet<std::string>& {
            return sets[static_cast<std::size_t>(type)];
        };

        auto addAllKeyword = [](gdx::OrderedSet<std::string>& target) {
            target.insert(std::string(kUppercaseAll));
            target.insert(std::string(kLowercaseAll));
        };

        // KeywordAll
        addAllKeyword(setFor(UniqueParameterType::KeywordAll));

        // CombatantFilter
        setFor(UniqueParameterType::CombatantFilter) = {"City"};

        // MapUnitFilter
        setFor(UniqueParameterType::MapUnitFilter) = {
            std::string(kWounded),
            std::string(kFortified),
            std::string(kBarbarians),
            "Barbarian",
            "City-State",
            std::string(kEmbarked),
            "Non-City",
            "other"
        };

        // BaseUnitFilter
        {
            auto& s = setFor(UniqueParameterType::BaseUnitFilter);
            s = {
                "Melee", "Ranged", "Civilian", "Military", "non-air",
                "Nuclear Weapon", "Great Person", "Religious", "relevant"
            };
            addAllKeyword(s);
        }

        // UnitTypeFilter
        setFor(UniqueParameterType::UnitTypeFilter) = {"Land", "Water", "Air"};

        // CivWideStatName
        {
            auto& s = setFor(UniqueParameterType::CivWideStatName);
            for (stats::Stat stat : stats::StatUtil::statsWithCivWideField()) {
                s.insert(stats::StatUtil::name(stat));
            }
        }

        // CivFilter
        setFor(UniqueParameterType::CivFilter) = {
            std::string(kAiPlayer),
            std::string(kHumanPlayer),
            "Open Borders",
            "Friendly",
            "Hostile",
            "Known"
        };

        // NationFilter
        {
            auto& s = setFor(UniqueParameterType::NationFilter);
            s = {std::string(kCityStates), "City-State", "Major"};
            addAllKeyword(s);
        }

        // CityFilter
        {
            auto& s = setFor(UniqueParameterType::CityFilter);
            s = {
                "Your",
                "Coastal",
                "Capital",
                "Non-occupied",
                "Garrisoned",
                "Enemy",
                "Foreign",
                "Annexed",
                "Puppeted",
                "Resisting",
                "Razing",
                "Holy"
            };
            addAllKeyword(s);
        }

        // InCityFilter
        {
            auto& s = setFor(UniqueParameterType::InCityFilter);
            s = {
                "in this city",
                "in all cities",
                "in your cities",
                "in all coastal cities",
                "in capital",
                "in all non-occupied cities",
                "in all cities with a world wonder",
                "in all cities connected to capital",
                "in all cities with a garrison",
                "in all cities in which the majority religion is a major religion",
                "in all cities in which the majority religion is an enhanced religion",
                "in non-enemy foreign cities",
                "in enemy cities",
                "in foreign cities",
                "in annexed cities",
                "in puppeted cities",
                "in resisting cities",
                "in cities being razed",
                "in holy cities",
                "in City-State cities",
                "in cities following this religion",
                "in cities following our religion"
            };
            addAllKeyword(s);
        }

        // BuildingFilter
        {
            auto& s = setFor(UniqueParameterType::BuildingFilter);
            s = {
                "Building", "Buildings", "Wonder", "Wonders",
                "National Wonder", "National", "World Wonder", "World",
                "International Project"
            };
            appendSet(s, stats::StatUtil::names());
            addAllKeyword(s);
        }

        // PopulationFilter
        setFor(UniqueParameterType::PopulationFilter) = {
            "Population",
            "Specialists",
            "Unemployed",
            "Followers of the Majority Religion",
            "Followers of this Religion"
        };

        // TerrainFilter
        {
            auto& s = setFor(UniqueParameterType::TerrainFilter);
            s = {
                "Terrain",
                std::string(kCoastal),
                std::string(kRiver),
                "Open terrain",
                "Rough terrain",
                "Water resource",
                "resource",
                "Foreign Land",
                "Foreign",
                "Friendly Land",
                "Friendly",
                "Enemy Land",
                "Enemy",
                "your",
                "Unowned",
                "Terrain Feature",
                "Featureless",
                std::string(kFreshWaterFilter),
                "non-fresh water",
                "Natural Wonder",
                std::string(kImpassable),
                "Land",
                "Water"
            };
            for (tile::ResourceType resType : tile::ResourceTypeUtil::entries()) {
                s.insert(tile::ResourceTypeUtil::name(resType) + " resource");
            }
            addAllKeyword(s);
        }

        // TileFilter
        setFor(UniqueParameterType::TileFilter) = {
            "unimproved",
            "improved",
            "worked",
            "pillaged",
            std::string(kAllRoad),
            "Great Improvement"
        };

        // SimpleTerrain
        setFor(UniqueParameterType::SimpleTerrain) = {"Elevated", "Water", "Land"};

        // RegionType
        setFor(UniqueParameterType::RegionType) = {"Hybrid"};

        // TerrainQuality
        setFor(UniqueParameterType::TerrainQuality) = {
            "Undesirable", "Food", "Desirable", "Production"
        };

        // EraFilter
        setFor(UniqueParameterType::EraFilter) = {"any era", "Starting Era"};

        // ImprovementFilter
        {
            auto& s = setFor(UniqueParameterType::ImprovementFilter);
            s = {
                "Improvement",
                std::string(kAllRoad),
                "Great Improvement",
                "Great"
            };
            addAllKeyword(s);
        }

        // Stockpile
        {
            auto& s = setFor(UniqueParameterType::Stockpile);
            appendSet(s, stats::StatUtil::names());
            appendSet(s, stats::SubStatUtil::names());
        }

        // ResourceFilter
        {
            auto& s = setFor(UniqueParameterType::ResourceFilter);
            s.insert("any");
            addAllKeyword(s);
        }

        // BeliefTypeName (mirrors BeliefType.entries.map { it.name }.toSet())
        setFor(UniqueParameterType::BeliefTypeName) = {
            "None", "Pantheon", "Founder", "Follower", "Enhancer", "Any"
        };

        // SpyAction (mirrors com.unciv.models.SpyAction.entries.map { it.displayString }.toSet())
        setFor(UniqueParameterType::SpyAction) = {
            "None",
            "Moving",
            "Establishing Network",
            "Observing City",
            "Stealing Tech",
            "Rigging Elections",
            "Coup",
            "Counter-intelligence",
            "Dead"
        };

        // ReligionFilter
        setFor(UniqueParameterType::ReligionFilter) = {
            "any", "major", "enhanced", "your", "foreign", "enemy"
        };

        // FoundingOrEnhancing
        setFor(UniqueParameterType::FoundingOrEnhancing) = {"founding", "enhancing"};

        // TechFilter
        addAllKeyword(setFor(UniqueParameterType::TechFilter));

        // PolicyFilter
        addAllKeyword(setFor(UniqueParameterType::PolicyFilter));

        // CostOrStrength
        setFor(UniqueParameterType::CostOrStrength) = {"Cost", "Strength"};

        // UnitTriggerTarget
        setFor(UniqueParameterType::UnitTriggerTarget) = {
            std::string(kThisUnit),
            std::string(kTargetUnit)
        };

        return sets;
    }();
    return kSets;
}

const std::unordered_map<std::string, UniqueParameterType>& valuesByParamNameMap() {
    static const std::unordered_map<std::string, UniqueParameterType> kMap = [] {
        std::unordered_map<std::string, UniqueParameterType> map;
        map.reserve(UNIQUE_PARAMETER_TYPE_COUNT);
        for (const RawParameterTypeEntry& raw : kRawEntries) {
            map.emplace(raw.parameterName, raw.type);
        }
        return map;
    }();
    return kMap;
}

const std::unordered_map<std::string, UniqueParameterType>& valuesByEnumNameMap() {
    static const std::unordered_map<std::string, UniqueParameterType> kMap = [] {
        std::unordered_map<std::string, UniqueParameterType> map;
        map.reserve(UNIQUE_PARAMETER_TYPE_COUNT);
        for (const RawParameterTypeEntry& raw : kRawEntries) {
            map.emplace(raw.name, raw.type);
        }
        return map;
    }();
    return kMap;
}

// ============================================================================
// Standalone Countables fallback (mirrors Countables.kt when hooks are unset)
// ============================================================================

enum class FallbackCountableKind {
    Integer,
    Turns,
    Year,
    Cities,
    Units,
    Stats,
    StatOrResourcePerTurn,
    PolicyBranches,
    FilteredCities,
    FilteredUnits,
    Carried,
    FilteredBuildings,
    FilteredBuildingsByCivs,
    FilteredPopulation,
    FilteredCitiesByCivs,
    FilteredPolicies,
    FilteredPoliciesByCivs,
    FilteredTechnologies,
    KnownCivs,
    RemainingCivs,
    WorkedTilesCity,
    WorkedTiles,
    OwnedTiles,
    TileFilterTiles,
    TileResources,
    TileResourcesByCivs,
    CityStates,
    EraNumber,
    GameSpeedModifier,
    Expression
};

std::optional<FallbackCountableKind> matchFallbackCountable(
    std::string_view parameterText,
    const Ruleset* ruleset,
    const UniqueParameterTypeUtil::RuntimeHooks& hooks);

expressions::CountableProvider makeFallbackExpressionProvider(
    const UniqueParameterTypeUtil::RuntimeHooks& hooks) {
    expressions::CountableProvider provider;
    provider.getMatching = [hooks](std::string_view param,
                                   const Ruleset* ruleset)
        -> std::optional<expressions::ResolvedCountable> {
        if (!matchFallbackCountable(param, ruleset, hooks).has_value()) {
            return std::nullopt;
        }
        expressions::ResolvedCountable resolved;
        resolved.eval = [](std::string_view, const GameContext*) -> std::optional<int> {
            return std::nullopt;
        };
        return resolved;
    };
    return provider;
}

std::optional<FallbackCountableKind> matchFallbackCountable(
    std::string_view parameterText,
    const Ruleset* ruleset,
    const UniqueParameterTypeUtil::RuntimeHooks& hooks) {
    if (parseKotlinIntOrNull(parameterText).has_value()) {
        return FallbackCountableKind::Integer;
    }
    if (parameterText == "turns") {
        return FallbackCountableKind::Turns;
    }
    if (parameterText == "year") {
        return FallbackCountableKind::Year;
    }
    if (parameterText == "Cities") {
        return FallbackCountableKind::Cities;
    }
    if (parameterText == "Units") {
        return FallbackCountableKind::Units;
    }
    if (stats::StatUtil::isStat(parameterText)) {
        return FallbackCountableKind::Stats;
    }
    if (ruleset != nullptr &&
        !parameterText.empty() &&
        parameterText.front() == '[' &&
        gdx::str::endsWith(parameterText, "] Per Turn")) {
        const auto params = translations::getPlaceholderParameters(parameterText);
        if (!params.empty()) {
            const std::string& p = params.front();
            if (stats::StatUtil::isStat(p) ||
                queryHasKey(hooks.hasTileResource, hooks.getTileResourceKeys, ruleset, p)) {
                return FallbackCountableKind::StatOrResourcePerTurn;
            }
        }
    }
    if (parameterText == "Completed Policy branches") {
        return FallbackCountableKind::PolicyBranches;
    }
    if (translations::equalsPlaceholderText(parameterText, "[] Cities")) {
        return FallbackCountableKind::FilteredCities;
    }
    if (translations::equalsPlaceholderText(parameterText, "[] Units")) {
        return FallbackCountableKind::FilteredUnits;
    }
    if (translations::equalsPlaceholderText(parameterText, "Carried [] units")) {
        return FallbackCountableKind::Carried;
    }
    if (translations::equalsPlaceholderText(parameterText, "[] Buildings")) {
        return FallbackCountableKind::FilteredBuildings;
    }
    if (translations::equalsPlaceholderText(parameterText, "[] Buildings by [] Civilizations")) {
        return FallbackCountableKind::FilteredBuildingsByCivs;
    }
    if (translations::equalsPlaceholderText(parameterText, "[] in [] Cities")) {
        return FallbackCountableKind::FilteredPopulation;
    }
    if (translations::equalsPlaceholderText(parameterText, "[] Cities of [] Civilizations")) {
        return FallbackCountableKind::FilteredCitiesByCivs;
    }
    if (translations::equalsPlaceholderText(parameterText, "Adopted [] Policies")) {
        return FallbackCountableKind::FilteredPolicies;
    }
    if (translations::equalsPlaceholderText(
            parameterText, "Adopted [] Policies by [] Civilizations")) {
        return FallbackCountableKind::FilteredPoliciesByCivs;
    }
    if (translations::equalsPlaceholderText(parameterText, "Researched [] Technologies")) {
        return FallbackCountableKind::FilteredTechnologies;
    }
    if (translations::equalsPlaceholderText(parameterText, "Known [] Civilizations")) {
        return FallbackCountableKind::KnownCivs;
    }
    if (translations::equalsPlaceholderText(parameterText, "Remaining [] Civilizations")) {
        return FallbackCountableKind::RemainingCivs;
    }
    if (translations::equalsPlaceholderText(parameterText, "Worked [] Tiles in this city")) {
        return FallbackCountableKind::WorkedTilesCity;
    }
    if (translations::equalsPlaceholderText(parameterText, "Worked [] Tiles")) {
        return FallbackCountableKind::WorkedTiles;
    }
    if (translations::equalsPlaceholderText(parameterText, "Owned [] Tiles")) {
        return FallbackCountableKind::OwnedTiles;
    }
    if (translations::equalsPlaceholderText(parameterText, "[] Tiles")) {
        return FallbackCountableKind::TileFilterTiles;
    }
    if (ruleset != nullptr &&
        queryHasKey(hooks.hasTileResource, hooks.getTileResourceKeys, ruleset, parameterText)) {
        return FallbackCountableKind::TileResources;
    }
    if (translations::equalsPlaceholderText(
            parameterText, "[] resource of [] Civilizations")) {
        return FallbackCountableKind::TileResourcesByCivs;
    }
    if (parameterText == "City-States") {
        return FallbackCountableKind::CityStates;
    }
    if (parameterText == "Era number") {
        return FallbackCountableKind::EraNumber;
    }
    if (translations::equalsPlaceholderText(parameterText, "Speed modifier for []")) {
        return FallbackCountableKind::GameSpeedModifier;
    }
    if (ruleset != nullptr) {
        const expressions::Expressions exprEngine;
        const auto provider = makeFallbackExpressionProvider(hooks);
        if (exprEngine.matches(parameterText, ruleset, provider)) {
            return FallbackCountableKind::Expression;
        }
    }
    return std::nullopt;
}

std::optional<UniqueParameterErrorSeverity> fallbackCountableErrorSeverity(
    std::string_view parameterText,
    const Ruleset* ruleset,
    const UniqueParameterTypeUtil::RuntimeHooks& hooks) {
    const auto matched = matchFallbackCountable(parameterText, ruleset, hooks);
    if (!matched.has_value()) {
        return UniqueParameterErrorSeverity::RulesetSpecific;
    }

    auto translatedSeverity = [&](UniqueParameterType paramType)
        -> std::optional<UniqueParameterErrorSeverity> {
        const auto params = translations::getPlaceholderParameters(parameterText);
        if (params.empty()) {
            return UniqueParameterErrorSeverity::RulesetInvariant;
        }
        return UniqueParameterTypeUtil::getErrorSeverity(paramType, params[0], ruleset);
    };

    auto twoParamSeverity = [&](UniqueParameterType firstType, UniqueParameterType secondType)
        -> std::optional<UniqueParameterErrorSeverity> {
        const auto params = translations::getPlaceholderParameters(parameterText);
        if (params.size() < 2) {
            return UniqueParameterErrorSeverity::RulesetInvariant;
        }
        if (const auto firstErr =
                UniqueParameterTypeUtil::getErrorSeverity(firstType, params[0], ruleset);
            firstErr.has_value()) {
            return firstErr;
        }
        return UniqueParameterTypeUtil::getErrorSeverity(secondType, params[1], ruleset);
    };

    switch (*matched) {
        case FallbackCountableKind::Integer:
        case FallbackCountableKind::Turns:
        case FallbackCountableKind::Year:
        case FallbackCountableKind::Cities:
        case FallbackCountableKind::Units:
        case FallbackCountableKind::Stats:
        case FallbackCountableKind::PolicyBranches:
        case FallbackCountableKind::TileResources:
        case FallbackCountableKind::CityStates:
        case FallbackCountableKind::EraNumber:
            return std::nullopt;

        case FallbackCountableKind::StatOrResourcePerTurn: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (params.empty()) {
                return UniqueParameterErrorSeverity::RulesetInvariant;
            }
            if (stats::StatUtil::isStat(params[0])) {
                return UniqueParameterTypeUtil::getErrorSeverity(
                    UniqueParameterType::StatName, params[0], ruleset);
            }
            return UniqueParameterTypeUtil::getErrorSeverity(
                UniqueParameterType::Resource, params[0], ruleset);
        }

        case FallbackCountableKind::FilteredCities:
            return translatedSeverity(UniqueParameterType::CityFilter);
        case FallbackCountableKind::FilteredUnits:
        case FallbackCountableKind::Carried:
            return translatedSeverity(UniqueParameterType::MapUnitFilter);
        case FallbackCountableKind::FilteredBuildings:
            return translatedSeverity(UniqueParameterType::BuildingFilter);
        case FallbackCountableKind::FilteredBuildingsByCivs:
            return twoParamSeverity(
                UniqueParameterType::BuildingFilter, UniqueParameterType::CivFilter);
        case FallbackCountableKind::FilteredPopulation:
            return twoParamSeverity(
                UniqueParameterType::PopulationFilter, UniqueParameterType::CityFilter);
        case FallbackCountableKind::FilteredCitiesByCivs:
            return twoParamSeverity(
                UniqueParameterType::CityFilter, UniqueParameterType::CivFilter);
        case FallbackCountableKind::FilteredPolicies:
            return translatedSeverity(UniqueParameterType::PolicyFilter);
        case FallbackCountableKind::FilteredPoliciesByCivs:
            return twoParamSeverity(
                UniqueParameterType::PolicyFilter, UniqueParameterType::CivFilter);
        case FallbackCountableKind::FilteredTechnologies:
            return translatedSeverity(UniqueParameterType::TechFilter);
        case FallbackCountableKind::KnownCivs:
        case FallbackCountableKind::RemainingCivs:
            return translatedSeverity(UniqueParameterType::CivFilter);
        case FallbackCountableKind::WorkedTilesCity:
        case FallbackCountableKind::WorkedTiles:
        case FallbackCountableKind::OwnedTiles:
        case FallbackCountableKind::TileFilterTiles:
            return translatedSeverity(UniqueParameterType::TileFilter);
        case FallbackCountableKind::TileResourcesByCivs:
            return twoParamSeverity(
                UniqueParameterType::ResourceFilter, UniqueParameterType::CivFilter);
        case FallbackCountableKind::GameSpeedModifier: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            if (!params.empty() && stats::StatUtil::isStat(params[0])) {
                return std::nullopt;
            }
            return UniqueParameterErrorSeverity::RulesetInvariant;
        }
        case FallbackCountableKind::Expression: {
            const expressions::Expressions exprEngine;
            const auto provider = makeFallbackExpressionProvider(hooks);
            const auto exprSeverity = exprEngine.getErrorSeverity(parameterText, ruleset, provider);
            if (!exprSeverity.has_value()) {
                return std::nullopt;
            }
            switch (*exprSeverity) {
                case expressions::Expressions::ErrorSeverity::PossibleFilteringUnique:
                    return UniqueParameterErrorSeverity::PossibleFilteringUnique;
                case expressions::Expressions::ErrorSeverity::RulesetSpecific:
                    return UniqueParameterErrorSeverity::RulesetSpecific;
                case expressions::Expressions::ErrorSeverity::RulesetInvariant:
                    return UniqueParameterErrorSeverity::RulesetInvariant;
            }
            return UniqueParameterErrorSeverity::RulesetInvariant;
        }
    }
    return UniqueParameterErrorSeverity::RulesetSpecific;
}

gdx::OrderedSet<std::string> fallbackCountableAutocomplete(
    const Ruleset* ruleset,
    const UniqueParameterTypeUtil::RuntimeHooks& hooks) {
    gdx::OrderedSet<std::string> out;
    out.insert("turns");
    out.insert("year");
    out.insert("Cities");
    out.insert("Units");
    appendSet(out, stats::StatUtil::names());

    for (const std::string& statName : stats::StatUtil::names()) {
        out.insert("[" + statName + "] Per Turn");
    }
    for (const std::string& resourceName : queryKeys(hooks.getTileResourceKeys, ruleset)) {
        out.insert("[" + resourceName + "] Per Turn");
    }

    out.insert("Completed Policy branches");
    out.insert("[cityFilter] Cities");

    const auto unitTypes = queryKeys(hooks.getUnitTypeKeys, ruleset);
    const auto units = queryKeys(hooks.getUnitKeys, ruleset);
    for (const std::string& ut : unitTypes) {
        out.insert("[" + ut + "] Units");
    }
    for (const std::string& u : units) {
        out.insert("[" + u + "] Units");
    }
    for (const std::string& ut : unitTypes) {
        out.insert("Carried [" + ut + "] units");
    }
    for (const std::string& u : units) {
        out.insert("Carried [" + u + "] units");
    }

    for (const std::string& policyFilter :
         UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
             UniqueParameterType::PolicyFilter, ruleset)) {
        out.insert("Adopted [" + policyFilter + "] Policies");
    }
    for (const std::string& techFilter :
         UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
             UniqueParameterType::TechFilter, ruleset)) {
        out.insert("Researched [" + techFilter + "] Technologies");
    }
    const auto civFilters = UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
        UniqueParameterType::CivFilter, ruleset);
    for (const std::string& civFilter : civFilters) {
        out.insert("Known [" + civFilter + "] Civilizations");
    }
    for (const std::string& civFilter : civFilters) {
        out.insert("Remaining [" + civFilter + "] Civilizations");
    }

    appendSet(out, queryKeys(hooks.getTileResourceKeys, ruleset));
    out.insert("City-States");
    out.insert("Era number");
    for (stats::Stat stat : stats::StatUtil::entries()) {
        out.insert("Speed modifier for [" + stats::StatUtil::name(stat) + "]");
    }
    return out;
}

// ============================================================================
// UnitTriggerTarget helper
// ============================================================================

bool isUnitTriggerRadiusForm(std::string_view parameterText) {
    return translations::equalsPlaceholderText(
        parameterText, "Every [] unit within [] tiles");
}

} // namespace

// ============================================================================
// UniqueComplianceError
// ============================================================================

UniqueComplianceError::UniqueComplianceError(
    std::string parameterNameValue,
    std::vector<UniqueParameterType> acceptableParameterTypesValue,
    UniqueParameterErrorSeverity errorSeverityValue)
    : parameterName(std::move(parameterNameValue)),
      acceptableParameterTypes(std::move(acceptableParameterTypesValue)),
      errorSeverity(errorSeverityValue) {}

nlohmann::json UniqueComplianceError::toJson() const {
    nlohmann::json typesJson = nlohmann::json::array();
    for (UniqueParameterType t : acceptableParameterTypes) {
        typesJson.push_back(UniqueParameterTypeUtil::toJson(t));
    }
    return nlohmann::json{
        {"parameterName", parameterName},
        {"acceptableParameterTypes", std::move(typesJson)},
        {"errorSeverity", UniqueTypeUtil::toJson(errorSeverity)}
    };
}

UniqueComplianceError UniqueComplianceError::fromJson(const nlohmann::json& j) {
    if (!j.is_object()) {
        throw std::invalid_argument("Expected JSON object for UniqueComplianceError");
    }
    UniqueComplianceError result;
    if (j.contains("parameterName") && j["parameterName"].is_string()) {
        result.parameterName = j["parameterName"].get<std::string>();
    }
    if (j.contains("acceptableParameterTypes") && j["acceptableParameterTypes"].is_array()) {
        result.acceptableParameterTypes.reserve(j["acceptableParameterTypes"].size());
        for (const auto& elem : j["acceptableParameterTypes"]) {
            result.acceptableParameterTypes.push_back(UniqueParameterTypeUtil::fromJson(elem));
        }
    }
    if (j.contains("errorSeverity")) {
        result.errorSeverity = UniqueTypeUtil::errorSeverityFromJson(j["errorSeverity"]);
    }
    return result;
}

// ============================================================================
// UniqueParameterTypeUtil - Metadata & Enumeration
// ============================================================================

const std::array<UniqueParameterType, UNIQUE_PARAMETER_TYPE_COUNT>&
UniqueParameterTypeUtil::entries() {
    static const std::array<UniqueParameterType, UNIQUE_PARAMETER_TYPE_COUNT> kEntries = [] {
        std::array<UniqueParameterType, UNIQUE_PARAMETER_TYPE_COUNT> arr{};
        for (std::size_t i = 0; i < UNIQUE_PARAMETER_TYPE_COUNT; ++i) {
            arr[i] = kRawEntries[i].type;
        }
        return arr;
    }();
    return kEntries;
}

const std::array<UniqueParameterType, UNIQUE_PARAMETER_TYPE_COUNT>&
UniqueParameterTypeUtil::values() {
    return entries();
}

const UniqueParameterTypeMetadata& UniqueParameterTypeUtil::metadata(UniqueParameterType type) {
    return metadataTable()[parameterTypeIndex(type)];
}

const std::string& UniqueParameterTypeUtil::name(UniqueParameterType type) {
    return metadata(type).name;
}

const std::string& UniqueParameterTypeUtil::parameterName(UniqueParameterType type) {
    return metadata(type).parameterName;
}

const std::string& UniqueParameterTypeUtil::docExample(UniqueParameterType type) {
    return metadata(type).docExample;
}

const std::optional<std::string>& UniqueParameterTypeUtil::docDescription(
    UniqueParameterType type) {
    return metadata(type).docDescription;
}

const std::string& UniqueParameterTypeUtil::displayName(UniqueParameterType type) {
    return metadata(type).displayName;
}

UniqueParameterErrorSeverity UniqueParameterTypeUtil::severityDefault(UniqueParameterType type) {
    return metadata(type).severityDefault;
}

const gdx::OrderedSet<std::string>& UniqueParameterTypeUtil::staticKnownValues(
    UniqueParameterType type) {
    return staticKnownValuesTable()[parameterTypeIndex(type)];
}

// ============================================================================
// UniqueParameterTypeUtil - Validation (getErrorSeverity / isKnownValue / autocomplete)
// ============================================================================

std::optional<UniqueParameterErrorSeverity> UniqueParameterTypeUtil::getErrorSeverity(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset& ruleset) {
    return getErrorSeverity(type, parameterText, &ruleset);
}

std::optional<UniqueParameterErrorSeverity> UniqueParameterTypeUtil::getErrorSeverity(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset* ruleset) {
    switch (type) {
        case UniqueParameterType::Number:
        case UniqueParameterType::RelativeNumber:
            return getInvariantSeverityUnless(parameterText, [](std::string_view s) {
                return parseKotlinIntOrNull(s).has_value();
            });

        case UniqueParameterType::PositiveNumber:
            return getInvariantSeverityUnless(parameterText, [](std::string_view s) {
                const auto parsed = parseKotlinIntOrNull(s);
                return parsed.has_value() && *parsed > 0;
            });

        case UniqueParameterType::NonNegativeNumber:
            return getInvariantSeverityUnless(parameterText, [](std::string_view s) {
                const auto parsed = parseKotlinIntOrNull(s);
                return parsed.has_value() && *parsed >= 0;
            });

        case UniqueParameterType::Fraction:
            return getInvariantSeverityUnless(parameterText, [](std::string_view s) {
                return isKotlinFloatLiteral(s);
            });

        case UniqueParameterType::Countable: {
            const auto hooks = currentHooks();
            if (ruleset != nullptr && hooks.countableGetErrorSeverity) {
                return hooks.countableGetErrorSeverity(parameterText, *ruleset);
            }
            return fallbackCountableErrorSeverity(parameterText, ruleset, hooks);
        }

        case UniqueParameterType::CombatantFilter:
        case UniqueParameterType::MapUnitFilter:
        case UniqueParameterType::BaseUnitFilter:
        case UniqueParameterType::UnitTypeFilter:
        case UniqueParameterType::CivFilter:
        case UniqueParameterType::NationFilter:
        case UniqueParameterType::CityFilter:
        case UniqueParameterType::BuildingFilter:
        case UniqueParameterType::TerrainFilter:
        case UniqueParameterType::TileFilter:
        case UniqueParameterType::EraFilter:
        case UniqueParameterType::ImprovementFilter:
        case UniqueParameterType::ResourceFilter:
        case UniqueParameterType::TechFilter:
        case UniqueParameterType::PolicyFilter:
            return getErrorSeverityForFilter(type, parameterText, ruleset);

        case UniqueParameterType::TerrainFeature: {
            const auto hooks = currentHooks();
            if (ruleset != nullptr && hooks.getTerrainType) {
                const auto terrainType = hooks.getTerrainType(*ruleset, parameterText);
                if (terrainType.has_value() && *terrainType == tile::TerrainType::TerrainFeature) {
                    return std::nullopt;
                }
            }
            return UniqueParameterErrorSeverity::RulesetSpecific;
        }

        case UniqueParameterType::ImprovementName:
            if (parameterText == kCancelImprovementOrder) {
                return UniqueParameterErrorSeverity::RulesetInvariant;
            }
            return getErrorSeverityViaKnownValue(type, parameterText, ruleset);

        case UniqueParameterType::UnitTriggerTarget: {
            if (!isUnitTriggerRadiusForm(parameterText)) {
                return getErrorSeverityViaKnownValue(type, parameterText, ruleset);
            }
            const auto subParams = translations::getPlaceholderParameters(parameterText);
            if (subParams.size() != 2) {
                return UniqueParameterErrorSeverity::RulesetInvariant;
            }
            const auto filterSeverity =
                getErrorSeverity(UniqueParameterType::MapUnitFilter, subParams[0], ruleset);
            const auto radiusSeverity =
                getErrorSeverity(UniqueParameterType::NonNegativeNumber, subParams[1], ruleset);
            if (!filterSeverity.has_value() && !radiusSeverity.has_value()) {
                return std::nullopt;
            }
            if (!filterSeverity.has_value()) {
                return radiusSeverity;
            }
            if (!radiusSeverity.has_value()) {
                return filterSeverity;
            }
            return (std::max)(*filterSeverity, *radiusSeverity);
        }

        case UniqueParameterType::Comment:
        case UniqueParameterType::Unknown:
            return std::nullopt;

        default:
            return getErrorSeverityViaKnownValue(type, parameterText, ruleset);
    }
}

bool UniqueParameterTypeUtil::isKnownValue(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset& ruleset) {
    return isKnownValue(type, parameterText, &ruleset);
}

bool UniqueParameterTypeUtil::isKnownValue(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset* ruleset) {
    const std::string paramStr(parameterText);

    switch (type) {
        case UniqueParameterType::Countable: {
            const auto hooks = currentHooks();
            if (ruleset != nullptr && hooks.countableIsKnownValue) {
                return hooks.countableIsKnownValue(parameterText, *ruleset);
            }
            return matchFallbackCountable(parameterText, ruleset, hooks).has_value();
        }

        case UniqueParameterType::CombatantFilter:
            return staticKnownValues(type).contains(paramStr) ||
                   isKnownValue(UniqueParameterType::MapUnitFilter, parameterText, ruleset) ||
                   isKnownValue(UniqueParameterType::CityFilter, parameterText, ruleset) ||
                   isKnownValue(UniqueParameterType::InCityFilter, parameterText, ruleset);

        case UniqueParameterType::MapUnitFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            const auto hooks = currentHooks();
            if (queryHasKey(hooks.hasUnitPromotion, hooks.getUnitPromotionKeys, ruleset, parameterText)) {
                return true;
            }
            if (queryAnyUnique(hooks.anyUnitPromotionHasTagUnique, ruleset, parameterText)) {
                return true;
            }
            return isKnownValue(UniqueParameterType::CivFilter, parameterText, ruleset) ||
                   isKnownValue(UniqueParameterType::BaseUnitFilter, parameterText, ruleset);
        }

        case UniqueParameterType::BaseUnitFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            if (!getErrorSeverity(UniqueParameterType::UnitName, parameterText, ruleset).has_value()) {
                return true;
            }
            const auto hooks = currentHooks();
            if (queryAnyUnique(hooks.anyUnitHasFilteringUnique, ruleset, parameterText)) {
                return true;
            }
            return isKnownValue(UniqueParameterType::UnitTypeFilter, parameterText, ruleset) ||
                   isKnownValue(UniqueParameterType::TechFilter, parameterText, ruleset);
        }

        case UniqueParameterType::UnitTypeFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            const auto hooks = currentHooks();
            if (queryHasKey(hooks.hasUnitType, hooks.getUnitTypeKeys, ruleset, parameterText)) {
                return true;
            }
            return queryAnyUnique(hooks.anyUnitTypeHasFilteringUnique, ruleset, parameterText);
        }

        case UniqueParameterType::Stats:
            return stats::Stats::isStats(parameterText);

        case UniqueParameterType::CivFilter:
            return staticKnownValues(type).contains(paramStr) ||
                   isKnownValue(UniqueParameterType::NationFilter, parameterText, ruleset);

        case UniqueParameterType::NationFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            const auto hooks = currentHooks();
            if (queryHasKey(hooks.hasNation, hooks.getNationKeys, ruleset, parameterText)) {
                return true;
            }
            return queryAnyUnique(hooks.anyNationHasTagUnique, ruleset, parameterText);
        }

        case UniqueParameterType::CityFilter:
            return staticKnownValues(type).contains(paramStr) ||
                   staticKnownValues(UniqueParameterType::InCityFilter).contains(paramStr);

        case UniqueParameterType::InCityFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            constexpr std::string_view kPrefix = "in [";
            constexpr std::string_view kSuffix = "] cities";
            if (parameterText.size() >= kPrefix.size() + kSuffix.size() &&
                gdx::str::startsWith(parameterText, kPrefix) &&
                gdx::str::endsWith(parameterText, kSuffix)) {
                const std::string_view inner = removeSurrounding(parameterText, kPrefix, kSuffix);
                const auto& cityStatic = staticKnownValues(UniqueParameterType::CityFilter);
                return evalMultiFilter(
                    inner,
                    [&](std::string_view token) {
                        return cityStatic.contains(std::string(token));
                    },
                    true);
            }
            return false;
        }

        case UniqueParameterType::BuildingFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            if (isKnownValue(UniqueParameterType::BuildingName, parameterText, ruleset)) {
                return true;
            }
            const auto hooks = currentHooks();
            if (queryAnyUnique(hooks.anyBuildingHasTagUnique, ruleset, parameterText)) {
                return true;
            }
            return isKnownValue(UniqueParameterType::TechFilter, parameterText, ruleset);
        }

        case UniqueParameterType::TerrainFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            const auto hooks = currentHooks();
            if (queryHasKey(hooks.hasTerrain, hooks.getTerrainKeys, ruleset, parameterText)) {
                return true;
            }
            if (queryHasKey(hooks.hasTileResource, hooks.getTileResourceKeys, ruleset, parameterText)) {
                return true;
            }
            if (queryAnyUnique(hooks.anyTerrainHasFilteringUnique, ruleset, parameterText)) {
                return true;
            }
            return queryAnyUnique(hooks.anyTileResourceHasFilteringUnique, ruleset, parameterText);
        }

        case UniqueParameterType::TileFilter:
            return staticKnownValues(type).contains(paramStr) ||
                   isKnownValue(UniqueParameterType::ImprovementFilter, parameterText, ruleset) ||
                   isKnownValue(UniqueParameterType::TerrainFilter, parameterText, ruleset) ||
                   isKnownValue(UniqueParameterType::CivFilter, parameterText, ruleset);

        case UniqueParameterType::ImprovementFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            if (isKnownValue(UniqueParameterType::ImprovementName, parameterText, ruleset)) {
                return true;
            }
            const auto hooks = currentHooks();
            return queryAnyUnique(hooks.anyTileImprovementHasTagUnique, ruleset, parameterText);
        }

        case UniqueParameterType::ResourceFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            const auto hooks = currentHooks();
            if (queryHasKey(hooks.hasTileResource, hooks.getTileResourceKeys, ruleset, parameterText)) {
                return true;
            }
            if (tile::ResourceTypeUtil::isValid(parameterText)) {
                return true;
            }
            return stats::StatUtil::isStat(parameterText);
        }

        case UniqueParameterType::ReligionFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            const auto hooks = currentHooks();
            if (queryHasKey(hooks.hasReligion, hooks.getReligionNames, ruleset, parameterText)) {
                return true;
            }
            if (queryHasKey(hooks.hasBelief, hooks.getBeliefKeys, ruleset, parameterText)) {
                return true;
            }
            return queryAnyUnique(hooks.anyBeliefHasTagUnique, ruleset, parameterText);
        }

        case UniqueParameterType::TechFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            const auto hooks = currentHooks();
            if (queryHasKey(hooks.hasTechnology, hooks.getTechnologyKeys, ruleset, parameterText)) {
                return true;
            }
            if (queryAnyUnique(hooks.anyTechnologyHasTagUnique, ruleset, parameterText)) {
                return true;
            }
            return isKnownValue(UniqueParameterType::EraFilter, parameterText, ruleset);
        }

        case UniqueParameterType::PolicyFilter: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            const auto hooks = currentHooks();
            if (queryHasKey(hooks.hasPolicy, hooks.getPolicyKeys, ruleset, parameterText)) {
                return true;
            }
            constexpr std::string_view kBranchPrefix = "[";
            constexpr std::string_view kBranchSuffix = "] branch";
            if (parameterText.size() >= kBranchPrefix.size() + kBranchSuffix.size() &&
                parameterText.front() == '[' &&
                gdx::str::endsWith(parameterText, kBranchSuffix)) {
                const std::string_view branchName =
                    removeSurrounding(parameterText, kBranchPrefix, kBranchSuffix);
                if (queryHasKey(
                        hooks.hasPolicyBranch, hooks.getPolicyBranchKeys, ruleset, branchName)) {
                    return true;
                }
            }
            return queryAnyUnique(hooks.anyPolicyHasTagUnique, ruleset, parameterText);
        }

        case UniqueParameterType::UnitNameGroup: {
            const auto hooks = currentHooks();
            if (queryHasKey(
                    hooks.hasUnitNameGroup, hooks.getUnitNameGroupKeys, ruleset, parameterText)) {
                return true;
            }
            if (ruleset != nullptr && hooks.anyUnitNameGroupHasTagUnique) {
                return hooks.anyUnitNameGroupHasTagUnique(
                    *ruleset, parameterText, GameContext::ignoreConditionalsContext());
            }
            return false;
        }

        case UniqueParameterType::UnitTriggerTarget: {
            if (staticKnownValues(type).contains(paramStr)) {
                return true;
            }
            if (isUnitTriggerRadiusForm(parameterText)) {
                const auto subParams = translations::getPlaceholderParameters(parameterText);
                if (subParams.size() == 2) {
                    return isKnownValue(UniqueParameterType::MapUnitFilter, subParams[0], ruleset) &&
                           isKnownValue(UniqueParameterType::NonNegativeNumber, subParams[1], ruleset);
                }
            }
            return false;
        }

        case UniqueParameterType::ModName: {
            for (metadata::BaseRuleset base : metadata::allBaseRulesets()) {
                if (metadata::fullName(base) == parameterText) {
                    return true; // Verbatim builtin
                }
            }
            if (parameterText == "*Civ V -*" || parameterText == "*Civ V - *") {
                return true; // Wildcard filter for builtin
            }
            if (parameterText.find('-') != std::string_view::npos) {
                return false; // Only Builtin ruleset names can contain '-'
            }
            // Wildcard on both ends and no wildcard in between: ^\*[^*]+\*$
            if (parameterText.size() >= 3 &&
                parameterText.front() == '*' &&
                parameterText.back() == '*' &&
                parameterText.substr(1, parameterText.size() - 2).find('*') ==
                    std::string_view::npos) {
                return true;
            }
            // One-sided wildcards aren't implemented upstream (returns true per UniqueParameterType.kt)
            if (!parameterText.empty() &&
                (parameterText.front() == '*' || parameterText.back() == '*')) {
                return true;
            }
            return true;
        }

        case UniqueParameterType::ValidationWarning: {
            const auto hooks = currentHooks();
            if (hooks.suppressionIsValidFilter) {
                return hooks.suppressionIsValidFilter(parameterText);
            }
            return defaultSuppressionIsValidFilter(parameterText);
        }

        case UniqueParameterType::CivilopediaLink: {
            const std::size_t firstSlash = parameterText.find('/');
            if (firstSlash == std::string_view::npos ||
                firstSlash == 0 ||
                firstSlash + 1 >= parameterText.size()) {
                return false;
            }
            return parameterText.find('/', firstSlash + 1) == std::string_view::npos;
        }

        case UniqueParameterType::LeaderTitle: {
            const auto params = translations::getPlaceholderParameters(parameterText);
            return params.size() == 1 && params[0] == "leaderName";
        }

        default:
            return getKnownValuesForAutocomplete(type, ruleset).contains(paramStr);
    }
}

gdx::OrderedSet<std::string> UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
    UniqueParameterType type,
    const Ruleset& ruleset) {
    return getKnownValuesForAutocomplete(type, &ruleset);
}

gdx::OrderedSet<std::string> UniqueParameterTypeUtil::getKnownValuesForAutocomplete(
    UniqueParameterType type,
    const Ruleset* ruleset) {
    switch (type) {
        case UniqueParameterType::Countable: {
            const auto hooks = currentHooks();
            if (ruleset != nullptr && hooks.countableGetKnownValuesForAutocomplete) {
                return hooks.countableGetKnownValuesForAutocomplete(*ruleset);
            }
            return fallbackCountableAutocomplete(ruleset, hooks);
        }

        case UniqueParameterType::CombatantFilter: {
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::MapUnitFilter, ruleset));
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::CityFilter, ruleset));
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::InCityFilter, ruleset));
            return out;
        }

        case UniqueParameterType::MapUnitFilter: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, queryKeys(hooks.getUnitPromotionKeys, ruleset));
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::CivFilter, ruleset));
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::BaseUnitFilter, ruleset));
            return out;
        }

        case UniqueParameterType::BaseUnitFilter: {
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::UnitName, ruleset));
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::UnitTypeFilter, ruleset));
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::TechFilter, ruleset));
            return out;
        }

        case UniqueParameterType::UnitTypeFilter: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, queryKeys(hooks.getUnitTypeKeys, ruleset));
            return out;
        }

        case UniqueParameterType::UnitName: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getUnitKeys, ruleset);
        }

        case UniqueParameterType::GreatPerson: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getGreatPersonUnitKeys, ruleset);
        }

        case UniqueParameterType::StatName:
            return stats::StatUtil::names();

        case UniqueParameterType::CivFilter: {
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::NationFilter, ruleset));
            return out;
        }

        case UniqueParameterType::NationFilter: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, queryKeys(hooks.getNationKeys, ruleset));
            return out;
        }

        case UniqueParameterType::BuildingName: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getBuildingKeys, ruleset);
        }

        case UniqueParameterType::BuildingFilter: {
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::BuildingName, ruleset));
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::TechFilter, ruleset));
            return out;
        }

        case UniqueParameterType::PopulationFilter: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, queryKeys(hooks.getSpecialistKeys, ruleset));
            return out;
        }

        case UniqueParameterType::TerrainFilter: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, queryKeys(hooks.getTerrainKeys, ruleset));
            appendSet(out, queryKeys(hooks.getTileResourceKeys, ruleset));
            return out;
        }

        case UniqueParameterType::TileFilter: {
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::ImprovementFilter, ruleset));
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::TerrainFilter, ruleset));
            return out;
        }

        case UniqueParameterType::SimpleTerrain: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, queryKeys(hooks.getTerrainKeys, ruleset));
            return out;
        }

        case UniqueParameterType::BaseTerrain: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getBaseTerrainKeys, ruleset);
        }

        case UniqueParameterType::TerrainName: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getTerrainKeys, ruleset);
        }

        case UniqueParameterType::RegionType: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, queryKeys(hooks.getRegionTerrainKeys, ruleset));
            return out;
        }

        case UniqueParameterType::Promotion: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getUnitPromotionKeys, ruleset);
        }

        case UniqueParameterType::Era: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getEraKeys, ruleset);
        }

        case UniqueParameterType::EraFilter: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            for (const std::string& eraName : queryKeys(hooks.getEraKeys, ruleset)) {
                out.insert(eraName);
                out.insert("pre-[" + eraName + "]");
                out.insert("post-[" + eraName + "]");
            }
            return out;
        }

        case UniqueParameterType::Speed: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getSpeedKeys, ruleset);
        }

        case UniqueParameterType::Difficulty: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getDifficultyKeys, ruleset);
        }

        case UniqueParameterType::ImprovementName: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = queryKeys(hooks.getTileImprovementKeys, ruleset);
            out.erase(std::string(kCancelImprovementOrder));
            return out;
        }

        case UniqueParameterType::ImprovementFilter: {
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::ImprovementName, ruleset));
            return out;
        }

        case UniqueParameterType::Resource: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getTileResourceKeys, ruleset);
        }

        case UniqueParameterType::StockpiledResource: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getStockpiledResourceKeys, ruleset);
        }

        case UniqueParameterType::Stockpile: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = queryKeys(hooks.getStockpiledResourceKeys, ruleset);
            appendSet(out, staticKnownValues(type));
            return out;
        }

        case UniqueParameterType::ResourceFilter: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, queryKeys(hooks.getTileResourceKeys, ruleset));
            for (tile::ResourceType resType : tile::ResourceTypeUtil::entries()) {
                out.insert(tile::ResourceTypeUtil::name(resType));
            }
            appendSet(out, stats::StatUtil::names());
            return out;
        }

        case UniqueParameterType::Belief: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getBeliefKeys, ruleset);
        }

        case UniqueParameterType::Event: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getEventKeys, ruleset);
        }

        case UniqueParameterType::Technology: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getTechnologyKeys, ruleset);
        }

        case UniqueParameterType::TechFilter: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, queryKeys(hooks.getTechnologyKeys, ruleset));
            appendSet(out, getKnownValuesForAutocomplete(UniqueParameterType::EraFilter, ruleset));
            return out;
        }

        case UniqueParameterType::Specialist: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getSpecialistKeys, ruleset);
        }

        case UniqueParameterType::Policy: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getPolicyKeys, ruleset);
        }

        case UniqueParameterType::PolicyFilter: {
            const auto hooks = currentHooks();
            gdx::OrderedSet<std::string> out = staticKnownValues(type);
            appendSet(out, queryKeys(hooks.getPolicyKeys, ruleset));
            for (const std::string& branchName : queryKeys(hooks.getPolicyBranchKeys, ruleset)) {
                out.insert("[" + branchName + "] branch");
            }
            return out;
        }

        case UniqueParameterType::VictoryT: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getVictoryKeys, ruleset);
        }

        case UniqueParameterType::UnitNameGroup: {
            const auto hooks = currentHooks();
            return queryKeys(hooks.getUnitNameGroupKeys, ruleset);
        }

        default:
            return staticKnownValues(type);
    }
}

std::optional<UniqueParameterErrorSeverity> UniqueParameterTypeUtil::getErrorSeverityForFilter(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset& ruleset) {
    return getErrorSeverityForFilter(type, parameterText, &ruleset);
}

std::optional<UniqueParameterErrorSeverity> UniqueParameterTypeUtil::getErrorSeverityForFilter(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset* ruleset) {
    const bool known = evalMultiFilter(
        parameterText,
        [&](std::string_view single) {
            return isKnownValue(type, single, ruleset);
        },
        true);
    if (known) {
        return std::nullopt;
    }
    return UniqueParameterErrorSeverity::PossibleFilteringUnique;
}

std::optional<UniqueParameterErrorSeverity> UniqueParameterTypeUtil::getErrorSeverityViaKnownValue(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset& ruleset) {
    return getErrorSeverityViaKnownValue(type, parameterText, &ruleset, severityDefault(type));
}

std::optional<UniqueParameterErrorSeverity> UniqueParameterTypeUtil::getErrorSeverityViaKnownValue(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset& ruleset,
    UniqueParameterErrorSeverity errorSeverity) {
    return getErrorSeverityViaKnownValue(type, parameterText, &ruleset, errorSeverity);
}

std::optional<UniqueParameterErrorSeverity> UniqueParameterTypeUtil::getErrorSeverityViaKnownValue(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset* ruleset) {
    return getErrorSeverityViaKnownValue(type, parameterText, ruleset, severityDefault(type));
}

std::optional<UniqueParameterErrorSeverity> UniqueParameterTypeUtil::getErrorSeverityViaKnownValue(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset* ruleset,
    UniqueParameterErrorSeverity errorSeverity) {
    if (isKnownValue(type, parameterText, ruleset)) {
        return std::nullopt;
    }
    return errorSeverity;
}

// ============================================================================
// UniqueParameterTypeUtil - TranslationFileWriter integration
// ============================================================================

bool UniqueParameterTypeUtil::isTranslationWriterGuess(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset& ruleset) {
    return isTranslationWriterGuess(type, parameterText, &ruleset);
}

bool UniqueParameterTypeUtil::isTranslationWriterGuess(
    UniqueParameterType type,
    std::string_view parameterText,
    const Ruleset* ruleset) {
    switch (type) {
        case UniqueParameterType::UnitTypeFilter: {
            const auto hooks = currentHooks();
            return queryHasKey(hooks.hasUnitType, hooks.getUnitTypeKeys, ruleset, parameterText) ||
                   staticKnownValues(type).contains(std::string(parameterText));
        }

        case UniqueParameterType::BuildingFilter:
            return !isAllKeyword(parameterText) &&
                   !getErrorSeverity(type, parameterText, ruleset).has_value();

        case UniqueParameterType::TerrainFilter: {
            const auto hooks = currentHooks();
            return queryHasKey(hooks.hasTerrain, hooks.getTerrainKeys, ruleset, parameterText) ||
                   (!isAllKeyword(parameterText) &&
                    staticKnownValues(type).contains(std::string(parameterText)));
        }

        case UniqueParameterType::ImprovementFilter:
            return !isAllKeyword(parameterText) &&
                   !getErrorSeverityForFilter(type, parameterText, ruleset).has_value();

        default:
            return !getErrorSeverity(type, parameterText, ruleset).has_value();
    }
}

gdx::OrderedSet<std::string> UniqueParameterTypeUtil::getTranslationWriterStringsForOutput(
    UniqueParameterType type) {
    switch (type) {
        case UniqueParameterType::ModName:
        case UniqueParameterType::Comment:
        case UniqueParameterType::LeaderTitle:
            return scanExistingValues(type);
        default:
            return staticKnownValues(type);
    }
}

gdx::OrderedSet<std::string> UniqueParameterTypeUtil::scanExistingValues(
    UniqueParameterType type) {
    const auto hooks = currentHooks();
    gdx::OrderedSet<std::string> result;
    if (!hooks.getCachedBaseRuleset || !hooks.getAllUniques) {
        return result;
    }
    for (metadata::BaseRuleset baseRuleset : metadata::allBaseRulesets()) {
        const Ruleset* ruleset = hooks.getCachedBaseRuleset(metadata::fullName(baseRuleset));
        if (ruleset == nullptr) {
            continue;
        }
        for (const std::string& value : scanExistingValues(type, *ruleset)) {
            result.insert(value);
        }
    }
    return result;
}

std::vector<std::string> UniqueParameterTypeUtil::scanExistingValues(
    UniqueParameterType type,
    const Ruleset& ruleset) {
    return scanExistingValues(type, &ruleset);
}

std::vector<std::string> UniqueParameterTypeUtil::scanExistingValues(
    UniqueParameterType type,
    const Ruleset* ruleset) {
    std::vector<std::string> result;
    if (ruleset == nullptr) {
        return result;
    }
    const auto hooks = currentHooks();
    if (!hooks.getAllUniques) {
        return result;
    }
    const std::vector<ScannedUniqueRecord> uniques = hooks.getAllUniques(*ruleset);
    for (const ScannedUniqueRecord& unique : uniques) {
        if (!unique.type.has_value()) {
            continue;
        }
        const auto& paramMap = parameterTypeMap(*unique.type);
        const std::size_t count = (std::min)(unique.params.size(), paramMap.size());
        for (std::size_t index = 0; index < count; ++index) {
            if (gdx::contains(paramMap[index], type)) {
                result.push_back(unique.params[index]);
            }
        }
    }
    return result;
}

const std::array<UniqueParameterType, TRANSLATION_WRITER_GUESSING_ORDER_COUNT>&
UniqueParameterTypeUtil::translationWriterGuessingOrder() {
    static constexpr std::array<UniqueParameterType, TRANSLATION_WRITER_GUESSING_ORDER_COUNT>
        kOrder = {
            UniqueParameterType::Number,
            UniqueParameterType::StatName,
            UniqueParameterType::UnitName,
            UniqueParameterType::ImprovementName,
            UniqueParameterType::Resource,
            UniqueParameterType::Technology,
            UniqueParameterType::Promotion,
            UniqueParameterType::BuildingFilter,
            UniqueParameterType::UnitTypeFilter,
            UniqueParameterType::Stats,
            UniqueParameterType::ImprovementFilter,
            UniqueParameterType::CityFilter,
            UniqueParameterType::InCityFilter,
            UniqueParameterType::TileFilter,
            UniqueParameterType::Unknown
        };
    return kOrder;
}

UniqueParameterType UniqueParameterTypeUtil::guessTypeForTranslationWriter(
    std::string_view parameterNameValue,
    const Ruleset& ruleset) {
    return guessTypeForTranslationWriter(parameterNameValue, &ruleset);
}

UniqueParameterType UniqueParameterTypeUtil::guessTypeForTranslationWriter(
    std::string_view parameterNameValue,
    const Ruleset* ruleset) {
    for (UniqueParameterType candidate : translationWriterGuessingOrder()) {
        if (isTranslationWriterGuess(candidate, parameterNameValue, ruleset)) {
            return candidate;
        }
    }
    return UniqueParameterType::Unknown;
}

const std::vector<std::vector<UniqueParameterType>>& UniqueParameterTypeUtil::parameterTypeMap(
    UniqueType uniqueType) {
    static const std::vector<std::vector<std::vector<UniqueParameterType>>> kMaps = [] {
        std::vector<std::vector<std::vector<UniqueParameterType>>> allMaps;
        allMaps.reserve(UNIQUE_TYPE_COUNT);
        for (UniqueType ut : UniqueTypeUtil::entries()) {
            allMaps.push_back(
                UniqueTypeUtil::parameterTypeMap<UniqueParameterType>(
                    ut, &UniqueParameterTypeUtil::safeValueOf));
        }
        return allMaps;
    }();
    const int raw = static_cast<int>(uniqueType);
    if (raw < 0 || raw >= static_cast<int>(UNIQUE_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid UniqueType enum value");
    }
    return kMaps[static_cast<std::size_t>(raw)];
}

// ============================================================================
// UniqueParameterTypeUtil - Lookup & Serialization
// ============================================================================

std::optional<UniqueParameterType> UniqueParameterTypeUtil::safeValueOf(std::string_view param) {
    const auto& map = valuesByParamNameMap();
    const auto it = map.find(std::string(param));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

UniqueParameterType UniqueParameterTypeUtil::valueOf(std::string_view enumName) {
    const auto parsed = safeValueOfByEnumName(enumName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::unique::UniqueParameterType." +
            std::string(enumName));
    }
    return *parsed;
}

std::optional<UniqueParameterType> UniqueParameterTypeUtil::safeValueOfByEnumName(
    std::string_view enumName) {
    const auto& map = valuesByEnumNameMap();
    const auto it = map.find(std::string(enumName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool UniqueParameterTypeUtil::isValidParameterName(std::string_view param) {
    return safeValueOf(param).has_value();
}

bool UniqueParameterTypeUtil::isValidEnumName(std::string_view enumName) {
    return safeValueOfByEnumName(enumName).has_value();
}

const gdx::OrderedSet<std::string>& UniqueParameterTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const RawParameterTypeEntry& raw : kRawEntries) {
            out.insert(std::string(raw.name));
        }
        return out;
    }();
    return kNames;
}

const gdx::OrderedSet<std::string>& UniqueParameterTypeUtil::parameterNames() {
    static const gdx::OrderedSet<std::string> kParamNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const RawParameterTypeEntry& raw : kRawEntries) {
            out.insert(std::string(raw.parameterName));
        }
        return out;
    }();
    return kParamNames;
}

void UniqueParameterTypeUtil::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

UniqueParameterTypeUtil::RuntimeHooks UniqueParameterTypeUtil::getRuntimeHooks() {
    return currentHooks();
}

void UniqueParameterTypeUtil::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

nlohmann::json UniqueParameterTypeUtil::toJson(UniqueParameterType type) {
    return nlohmann::json(name(type));
}

UniqueParameterType UniqueParameterTypeUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for UniqueParameterType");
    }
    const std::string raw = j.get<std::string>();
    if (const auto byEnum = safeValueOfByEnumName(raw); byEnum.has_value()) {
        return *byEnum;
    }
    if (const auto byParam = safeValueOf(raw); byParam.has_value()) {
        return *byParam;
    }
    throw std::invalid_argument("No UniqueParameterType matching '" + raw + "'");
}

// ============================================================================
// Free ADL helpers & stream/JSON hooks
// ============================================================================

const UniqueParameterTypeMetadata& uniqueParameterTypeMetadata(UniqueParameterType type) {
    return UniqueParameterTypeUtil::metadata(type);
}

const std::string& uniqueParameterTypeName(UniqueParameterType type) {
    return UniqueParameterTypeUtil::name(type);
}

const std::string& uniqueParameterName(UniqueParameterType type) {
    return UniqueParameterTypeUtil::parameterName(type);
}

const std::string& uniqueParameterDocExample(UniqueParameterType type) {
    return UniqueParameterTypeUtil::docExample(type);
}

const std::optional<std::string>& uniqueParameterDocDescription(UniqueParameterType type) {
    return UniqueParameterTypeUtil::docDescription(type);
}

const std::string& uniqueParameterDisplayName(UniqueParameterType type) {
    return UniqueParameterTypeUtil::displayName(type);
}

UniqueParameterErrorSeverity uniqueParameterSeverityDefault(UniqueParameterType type) {
    return UniqueParameterTypeUtil::severityDefault(type);
}

const gdx::OrderedSet<std::string>& uniqueParameterStaticKnownValues(UniqueParameterType type) {
    return UniqueParameterTypeUtil::staticKnownValues(type);
}

UniqueParameterType uniqueParameterTypeValueOf(std::string_view enumName) {
    return UniqueParameterTypeUtil::valueOf(enumName);
}

std::optional<UniqueParameterType> uniqueParameterTypeSafeValueOf(std::string_view param) {
    return UniqueParameterTypeUtil::safeValueOf(param);
}

std::optional<UniqueParameterType> uniqueParameterTypeSafeValueOfByEnumName(
    std::string_view enumName) {
    return UniqueParameterTypeUtil::safeValueOfByEnumName(enumName);
}

std::string toString(UniqueParameterType type) {
    return UniqueParameterTypeUtil::name(type);
}

std::ostream& operator<<(std::ostream& os, UniqueParameterType type) {
    return os << UniqueParameterTypeUtil::name(type);
}

void to_json(nlohmann::json& j, UniqueParameterType type) {
    j = UniqueParameterTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, UniqueParameterType& type) {
    type = UniqueParameterTypeUtil::fromJson(j);
}

void to_json(nlohmann::json& j, const UniqueComplianceError& error) {
    j = error.toJson();
}

void from_json(const nlohmann::json& j, UniqueComplianceError& error) {
    error = UniqueComplianceError::fromJson(j);
}

} // namespace unciv::models::ruleset::unique
