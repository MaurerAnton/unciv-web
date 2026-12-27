#pragma once

#include "unciv/ForwardDecls.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::models::translations {

/** Maximum allowed recursion depth when validating nested `<...>` conditionals. */
inline constexpr int MAX_CONDITIONAL_NESTING = 666;

/** Concept matching numeric types supported by locale-aware `tr(number)` formatting. */
template <typename T>
concept TranslatableNumber =
    std::is_arithmetic_v<std::remove_cv_t<T>> &&
    !std::is_same_v<std::remove_cv_t<T>, bool> &&
    !std::is_same_v<std::remove_cv_t<T>, char> &&
    !std::is_same_v<std::remove_cv_t<T>, wchar_t> &&
    !std::is_same_v<std::remove_cv_t<T>, char8_t> &&
    !std::is_same_v<std::remove_cv_t<T>, char16_t> &&
    !std::is_same_v<std::remove_cv_t<T>, char32_t>;

// Runtime hooks decoupling lower-layer translation functions from UncivGame and UI fonts.
using TranslationsProvider = std::function<const Translations*()>;
using LanguageProvider = std::function<std::string()>;
using ActiveModsProvider = std::function<std::unordered_set<std::string>()>;
using RulesetIconLookup = std::function<std::optional<std::string>(std::string_view objectName)>;

/** Registers the active Translations source (mirrors `UncivGame.Current.translations`). */
void setTranslationsProvider(TranslationsProvider provider);

/** Convenience helper binding a non-owning pointer to a Translations instance. */
void setActiveTranslations(const Translations* translations);

/** Registers an optional override for the active language (overrides TranslationCache lookup). */
void setLanguageProvider(LanguageProvider provider);

/** Registers an optional override for the active mod set (overrides TranslationCache lookup). */
void setActiveModsProvider(ActiveModsProvider provider);

/** Registers a lookup callback mirroring `FontRulesetIcons.rulesetObjectNameToChar`. */
void setRulesetIconLookup(RulesetIconLookup lookup);

/** Resets all runtime translation extension hooks to their default unset state. */
void clearTranslationExtensionHooks();

/** Wires `Stats::setTranslationHooks` and `SpokenText` callbacks to `unciv::models::translations::tr`. */
void registerStatsAndScreenReaderHooks();

/**
 * Translates a string using the current language and active Translations instance.
 *
 * Input text can take four forms:
 * - plain: translated directly by dictionary lookup
 * - placeholders: contains `[...]` placeholder segments (reordered per translation)
 * - sentences: contains `{...}` partial phrases translated individually
 * - conditionals: contains `<...>` modifier clauses reordered and capitalized per language
 *
 * @param text      The input string to translate.
 * @param hideIcons Disables auto-inserting icons for ruleset objects and serialized Stats.
 * @param hideStats Disables auto-inserting icons for individual Stat names (only when no [], {}, <> brackets).
 * @return The translated string, defaulting to the input string with placeholder/sentence brackets removed.
 */
std::string tr(std::string_view text, bool hideIcons = false, bool hideStats = false);

/**
 * Translates a string into the specified target language.
 */
std::string tr(std::string_view text, std::string_view language,
               bool hideIcons = false, bool hideStats = false);

/**
 * String-literal overload preventing `const char*` from implicitly converting to `bool hideIcons`.
 */
std::string tr(std::string_view text, const char* language,
               bool hideIcons = false, bool hideStats = false);

/**
 * Translates a string directly against an explicit `Translations` instance, language, and active mods set.
 */
std::string trWithTranslations(std::string_view text,
                               const Translations& translations,
                               std::string_view language,
                               const std::unordered_set<std::string>& activeMods = {},
                               bool hideIcons = false,
                               bool hideStats = false);

// Numeric translation implementation entry points (mirroring `Number.tr()` and `Number.tr(language)`).
std::string trNumber(std::int64_t value);
std::string trNumber(std::uint64_t value);
std::string trNumber(double value);
std::string trNumber(std::int64_t value, std::string_view language);
std::string trNumber(std::uint64_t value, std::string_view language);
std::string trNumber(double value, std::string_view language);

/** Formats a number according to the current language (mirrors `Number.tr()`). */
template <TranslatableNumber T>
inline std::string tr(T value) {
    using CleanT = std::remove_cv_t<T>;
    if constexpr (std::is_floating_point_v<CleanT>) {
        return trNumber(static_cast<double>(value));
    } else if constexpr (std::is_signed_v<CleanT>) {
        return trNumber(static_cast<std::int64_t>(value));
    } else {
        return trNumber(static_cast<std::uint64_t>(value));
    }
}

/** Formats a number according to a specific language (mirrors `Number.tr(language)`). */
template <TranslatableNumber T>
inline std::string tr(T value, std::string_view language) {
    using CleanT = std::remove_cv_t<T>;
    if constexpr (std::is_floating_point_v<CleanT>) {
        return trNumber(static_cast<double>(value), language);
    } else if constexpr (std::is_signed_v<CleanT>) {
        return trNumber(static_cast<std::int64_t>(value), language);
    } else {
        return trNumber(static_cast<std::uint64_t>(value), language);
    }
}

/**
 * Finds the top-level `[...]` parameters in a string while preserving nested braces.
 * For example, `"The city of [New [York]]"` returns `{"New [York]"}`.
 * Removes `<...>` conditionals first (meant for Unique parsing).
 */
std::vector<std::string> getPlaceholderParameters(std::string_view text);

/**
 * Produces the translation lookup key / Unique placeholder text for the input.
 * Replaces all top-level `[...]` parameters with `"[]"`, supporting nesting.
 * Removes `<...>` conditionals first.
 */
std::string getPlaceholderText(std::string_view text);

/**
 * Compares `getPlaceholderText(text)` with `str`, using a fast first-character rejection check.
 */
bool equalsPlaceholderText(std::string_view text, std::string_view str);

/**
 * Quickly tests whether `text` (after removing conditionals) contains at least one matched `[...]` pair.
 */
bool hasPlaceholderParameters(std::string_view text);

/**
 * Substitutes top-level `[...]` placeholders in order with the provided strings.
 * Throws `std::invalid_argument` if `text` contains more placeholders than replacement strings.
 */
std::string fillPlaceholders(std::string_view text);
std::string fillPlaceholders(std::string_view text, const std::vector<std::string>& strings);

/** Variadic convenience overload mirroring Kotlin `String.fillPlaceholders(vararg strings: String)`. */
template <typename... Args>
    requires (sizeof...(Args) > 0 && (std::convertible_to<Args, std::string_view> && ...))
inline std::string fillPlaceholders(std::string_view text, Args&&... args) {
    std::vector<std::string> params;
    params.reserve(sizeof...(Args));
    (params.emplace_back(std::string_view(std::forward<Args>(args))), ...);
    return fillPlaceholders(text, params);
}

/** Extracts top-level `{...}` subsentence parts (used by TranslationFileWriter). */
std::vector<std::string> getPartsInsideCurlies(std::string_view text);

/** Extracts top-level `<...>` modifier/conditional texts, supporting nesting of `<>` inside `[]`. */
std::vector<std::string> getModifierTexts(std::string_view text);

/** Alias for `getModifierTexts(text)` returning top-level `<...>` conditional texts. */
std::vector<std::string> getConditionals(std::string_view text);

/**
 * Parses top-level `<...>` modifier clauses into `Unique` instances.
 * Requires `Unique.hpp` to be included at the call site when instantiated.
 */
template <typename UniqueT = unciv::models::ruleset::unique::Unique>
inline std::vector<UniqueT> getModifiers(std::string_view text) {
    const std::vector<std::string> modifierTexts = getModifierTexts(text);
    std::vector<UniqueT> result;
    result.reserve(modifierTexts.size());
    for (const auto& modText : modifierTexts) {
        result.emplace_back(modText);
    }
    return result;
}

/**
 * Returns `text` with top-level `<...>` modifiers removed and trailing Unicode whitespace trimmed.
 * Spaces immediately following a removed modifier are stripped during scanning.
 */
std::string removeConditionals(std::string_view text);

/**
 * Validates well-formedness and nesting depth of `<...>` conditionals.
 * @return `std::nullopt` if valid, otherwise a diagnostic describing the first problem found.
 */
std::optional<std::string> validateConditionals(std::string_view text);

/**
 * Removes matched `[` and `]` brackets while retaining their inner text (recursively for nested brackets).
 */
std::string stripSquareBrackets(std::string_view text);

} // namespace unciv::models::translations
