#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/metadata/LocaleCode.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace unciv::models::translations {

class Translations;

/**
 * Mirrors java.text.ParsePosition for stateful number parsing.
 */
struct ParsePosition {
    int index = 0;
    int errorIndex = -1;

    constexpr ParsePosition() noexcept = default;
    explicit constexpr ParsePosition(int startIndex) noexcept : index(startIndex) {}

    constexpr int getIndex() const noexcept { return index; }
    constexpr void setIndex(int newIndex) noexcept { index = newIndex; }
    constexpr int getErrorIndex() const noexcept { return errorIndex; }
    constexpr void setErrorIndex(int newErrorIndex) noexcept { errorIndex = newErrorIndex; }

    constexpr bool operator==(const ParsePosition& other) const noexcept = default;
};

/**
 * Mirrors java.text.DecimalFormatSymbols with full Unicode codepoint support
 * (including non-ASCII numeral systems such as Bangla and Persian digits,
 * NBSP / NNBSP grouping separators, and Unicode minus signs).
 */
struct DecimalFormatSymbols {
    char32_t zeroDigit = U'0';
    char32_t decimalSeparator = U'.';
    char32_t groupingSeparator = U',';
    char32_t minusSign = U'-';
    char32_t percent = U'%';
    std::string infinity = "Infinity";
    std::string nan = "NaN";

    std::string zeroDigitUtf8() const;
    std::string decimalSeparatorUtf8() const;
    std::string groupingSeparatorUtf8() const;
    std::string minusSignUtf8() const;

    static DecimalFormatSymbols getInstance(const metadata::Locale& locale);

    bool operator==(const DecimalFormatSymbols& other) const = default;
};

/**
 * Numeric value parsed or formatted by DecimalFormat (mirrors java.lang.Number).
 */
struct ParsedNumber {
    bool isInteger = true;
    std::int64_t longValue = 0;
    double doubleValue = 0.0;

    static constexpr ParsedNumber fromLong(std::int64_t value) noexcept {
        return ParsedNumber{true, value, static_cast<double>(value)};
    }

    static constexpr ParsedNumber fromDouble(double value) noexcept {
        return ParsedNumber{false, static_cast<std::int64_t>(value), value};
    }

    constexpr int toInt() const noexcept {
        return isInteger ? static_cast<int>(longValue) : static_cast<int>(doubleValue);
    }
    constexpr std::int64_t toLong() const noexcept {
        return isInteger ? longValue : static_cast<std::int64_t>(doubleValue);
    }
    constexpr float toFloat() const noexcept {
        return isInteger ? static_cast<float>(longValue) : static_cast<float>(doubleValue);
    }
    constexpr double toDouble() const noexcept {
        return isInteger ? static_cast<double>(longValue) : doubleValue;
    }

    constexpr bool operator==(const ParsedNumber& other) const noexcept {
        if (isInteger && other.isInteger) return longValue == other.longValue;
        return toDouble() == other.toDouble();
    }
};

/**
 * Cross-platform Unicode-aware DecimalFormat mirroring java.text.DecimalFormat
 * for locale-dependent number formatting, parsing, and reformatting.
 */
class DecimalFormat {
public:
    DecimalFormatSymbols decimalFormatSymbols;
    std::string positivePrefix;
    std::string positiveSuffix;
    std::string negativePrefix = "-";
    std::string negativeSuffix;
    bool isGroupingUsed = true;
    int groupingSize = 3;
    bool isParseIntegerOnly = false;
    int minimumIntegerDigits = 1;
    int minimumFractionDigits = 0;
    int maximumFractionDigits = 3;
    int multiplier = 1;

    DecimalFormat() = default;
    DecimalFormat(std::string_view pattern, DecimalFormatSymbols symbols);

    static DecimalFormat getInstance(const metadata::Locale& locale);
    static DecimalFormat fallback(const metadata::Locale& locale);

    DecimalFormat clone() const { return *this; }

    std::string format(std::int64_t value) const;
    std::string format(std::uint64_t value) const;
    std::string format(double value) const;
    std::string format(const ParsedNumber& value) const;

    template <typename NumT>
        requires(std::is_arithmetic_v<std::remove_cv_t<NumT>> &&
                 !std::is_same_v<std::remove_cv_t<NumT>, bool> &&
                 !std::is_same_v<std::remove_cv_t<NumT>, std::int64_t> &&
                 !std::is_same_v<std::remove_cv_t<NumT>, std::uint64_t> &&
                 !std::is_same_v<std::remove_cv_t<NumT>, double>)
    std::string format(NumT value) const {
        using CleanT = std::remove_cv_t<NumT>;
        if constexpr (std::is_floating_point_v<CleanT>) {
            return format(static_cast<double>(value));
        } else if constexpr (std::is_signed_v<CleanT>) {
            return format(static_cast<std::int64_t>(value));
        } else {
            return format(static_cast<std::uint64_t>(value));
        }
    }

    /**
     * Parses a number from `text` starting at `pos.index`, supporting both ASCII digits
     * and the locale's `decimalFormatSymbols.zeroDigit` range. Updates `pos.index` on success
     * or `pos.errorIndex` on failure.
     */
    std::optional<ParsedNumber> parse(std::string_view text, ParsePosition& pos) const;
    std::optional<ParsedNumber> parse(std::string_view text) const;

    void applyPattern(std::string_view pattern);

private:
    std::string formatUnsignedIntegerDigits(std::string_view asciiIntDigits,
                                            std::string_view asciiFracDigits,
                                            bool negative) const;
    std::string localizeDigits(std::string_view asciiDigits) const;
};

/**
 * Caches active mods and repeatedly used values that are only dependent on language.
 * Call `getLangData()` to get a `LanguageCache` instance with `conditionalsAfterUnique`,
 * `shouldCapitalize`, `spaceEquivalent`, `sortPriorities`, `numberRegexPattern`,
 * `format`, `parse`, and `reformat`.
 *
 * Invalidation and update is automatic for active mods, and manual via `invalidateLanguage()`
 * for language-dependent translation entries.
 *
 * Mirrors com.unciv.models.translations.TranslationCache 1:1.
 */
class TranslationCache {
public:
    /** Snapshot of the currently active game's mod parameters (when a GameInfo exists). */
    struct ActiveGameModsSnapshot {
        bool hasGameInfo = false;
        gdx::OrderedSet<std::string> mods;
        std::string baseRuleset;
    };

    using LanguageProvider = std::function<std::string()>;
    using TranslationsProvider = std::function<const Translations*()>;
    using ActiveGameModsProvider = std::function<ActiveGameModsSnapshot()>;

    /**
     * Per-language cached configuration, conditional ordering priorities, and number formatter.
     * Mirrors TranslationCache.LanguageCache 1:1.
     */
    class LanguageCache {
    public:
        /** The language this cache was created for. */
        std::string language;

        /** A Locale matching the current language (via LocaleCode::getLocale). */
        metadata::Locale locale;

        /** Mirrors Translations::placeConditionalsAfterUnique(language). */
        bool conditionalsAfterUnique = true;

        /** Mirrors Translations::shouldCapitalize(language). */
        bool shouldCapitalize = true;

        /** Mirrors Translations::getSpaceEquivalent(language). */
        std::string spaceEquivalent = " ";

        /** Conditional placeholderText -> ordinal sort priority. */
        std::unordered_map<std::string, int> sortPriorities;

        /**
         * Canonical PCRE/Java regex pattern able to find numbers formatted in the current
         * language or plain positive ASCII digit numbers.
         * Use `findNextNumber` / `replaceNumbers` / `reformatNumbersInText` for safe,
         * cross-platform UTF-8 matching (avoids std::regex lookbehind / multibyte limitations).
         */
        std::string numberRegexPattern;

        LanguageCache(std::string lang,
                      metadata::Locale loc,
                      bool conditionalsAfter,
                      bool capitalize,
                      std::string spaceEquiv,
                      std::unordered_map<std::string, int> priorities,
                      std::string numberPattern,
                      DecimalFormat formatterPrototype);

        /** Formats a numeric value using this language's DecimalFormat. */
        std::string format(std::int64_t value) const;
        std::string format(std::uint64_t value) const;
        std::string format(double value) const;
        std::string format(const ParsedNumber& value) const;

        template <typename NumT>
            requires(std::is_arithmetic_v<std::remove_cv_t<NumT>> &&
                     !std::is_same_v<std::remove_cv_t<NumT>, bool> &&
                     !std::is_same_v<std::remove_cv_t<NumT>, std::int64_t> &&
                     !std::is_same_v<std::remove_cv_t<NumT>, std::uint64_t> &&
                     !std::is_same_v<std::remove_cv_t<NumT>, double>)
        std::string format(NumT value) const {
            return formatterPrototype_.format(value);
        }

        /** Parses `text` to a ParsedNumber, updating `pos`. */
        std::optional<ParsedNumber> parse(std::string_view text, ParsePosition& pos) const;

        /**
         * Reformats a number given as plain ASCII digits or in this language's format;
         * returns std::nullopt if it does not parse completely.
         */
        std::optional<std::string> reformat(std::string_view numericString) const;

        /** Returns a fresh mutable clone of this language's DecimalFormat. */
        DecimalFormat getMutableFormatter() const { return formatterPrototype_.clone(); }

        /**
         * Finds the next number span `[startByte, endByte)` in UTF-8 `text` starting at `fromPos`,
         * matching the exact grammar of `TranslationCache.LanguageCache.getNumberRegex`.
         */
        std::optional<std::pair<std::size_t, std::size_t>> findNextNumber(
            std::string_view text, std::size_t fromPos = 0) const;

        /**
         * Replaces every matched number token in `text` by applying `transform(tokenView)`.
         */
        template <typename TransformFn>
        std::string replaceNumbers(std::string_view text, TransformFn&& transform) const {
            std::string out;
            out.reserve(text.size());
            std::size_t cursor = 0;
            while (cursor < text.size()) {
                auto match = findNextNumber(text, cursor);
                if (!match.has_value()) {
                    out.append(text.data() + cursor, text.size() - cursor);
                    break;
                }
                const auto [start, end] = *match;
                if (start > cursor) {
                    out.append(text.data() + cursor, start - cursor);
                }
                out.append(transform(text.substr(start, end - start)));
                cursor = end;
            }
            return out;
        }

        /**
         * Scans `text` for formatted or ASCII numbers and reformats each with `reformat`,
         * mirroring the number-scan pass in `String.translateIndividualWord`.
         */
        std::string reformatNumbersInText(std::string_view text) const;

        /** Constructs a LanguageCache for `language` using the active Translations instance. */
        static LanguageCache of(const std::string& language);

        /** Constructs a LanguageCache for `language` using an explicit Translations instance. */
        static LanguageCache of(const std::string& language, const Translations& translations);

        /** Builds the Java-compatible regex pattern string for `formatter`. */
        static std::string buildNumberRegexPattern(const DecimalFormat& formatter);

    private:
        /** Cloned in `getMutableFormatter()`. */
        DecimalFormat formatterPrototype_;
    };

    /**
     * Mods active in the current game, or set by MainMenuScreen via
     * `Translations::translationActiveMods`. Insertion order is preserved.
     */
    static const gdx::OrderedSet<std::string>& activeMods();

    /** Convenience copy of `activeMods()` as an `std::unordered_set<std::string>`. */
    static std::unordered_set<std::string> activeModsSet();

    /** Returns the language from settings and maintains dependent cached values. */
    static const std::string& language();

    /** Returns the raw configured language setting without building a LanguageCache. */
    static std::string getConfiguredLanguage();

    /** Returns the cached LanguageCache for the current language (thread-safe snapshot). */
    static const LanguageCache& getLangData();

    /** Returns a shared_ptr to the current LanguageCache for explicit lifetime control. */
    static std::shared_ptr<const LanguageCache> getLangDataShared();

    /** Call this when updating translation tables (e.g., UncivGame::translations). */
    static void invalidateLanguage();

    /** Manually invalidates the active mods cache. */
    static void invalidateActiveMods();

    /**
     * Returns a DecimalFormat for the current language, cloned to make your copy mutable.
     */
    static DecimalFormat getNumberFormatter();

    /** Uncached, bypassing the cached language, for unit tests and Number.tr(language). */
    static DecimalFormat getNumberFormatForLanguage(const std::string& language);

    // Optional runtime integration hooks (default standalone behavior requires no setup).
    static void setLanguageProvider(LanguageProvider provider);
    static void setLanguage(std::string language);
    static void setTranslationsProvider(TranslationsProvider provider);
    static void setActiveGameModsProvider(ActiveGameModsProvider provider);
    static void resetProviders();

private:
    static DecimalFormat getNumberFormat(const metadata::Locale& locale);
    static DecimalFormat getFallbackDecimalFormat(const metadata::Locale& locale);

    class ActiveModsCache {
    public:
        gdx::OrderedSet<std::string> activeMods;

        ActiveModsCache(gdx::OrderedSet<std::string> mods, std::int32_t hash);
        bool isValid() const;

        static std::shared_ptr<ActiveModsCache> create();

    private:
        std::int32_t cachedHash_ = 0;

        static std::int32_t getCurrentHash(const ActiveGameModsSnapshot& snapshot,
                                           const gdx::OrderedSet<std::string>& fallbackMods);
        static gdx::OrderedSet<std::string> getCurrentSet(
            const ActiveGameModsSnapshot& snapshot,
            const gdx::OrderedSet<std::string>& fallbackMods);
    };

    struct CacheState;
    static CacheState& cacheState();
    static const Translations& resolveTranslations();
    static ActiveGameModsSnapshot resolveActiveGameMods();
};

} // namespace unciv::models::translations
