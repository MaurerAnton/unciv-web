#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::screenreader {

/// Turns text made for the eye into text made for the ear: Unciv's symbols become words,
/// in the player's language, and markup and ruleset icons are removed.
///
/// Works on already translated text, so there must be no rules here that depend on the wording in some language.
class SpokenText {
public:
    using TranslatorFn = std::function<std::string(const std::string& text, bool hideIcons, bool hideStats)>;
    using NumberFormatterFn = std::function<std::string(float value)>;
    using DiacriticEmptyFn = std::function<bool()>;
    using DiacriticLookupFn = std::function<std::string(char32_t codepoint)>;

    /// Font symbol codepoints mirrored from com.unciv.ui.components.fonts.Fonts.
    struct Symbols {
        static constexpr char32_t TURN = U'\u23F3';
        static constexpr char32_t STRENGTH = U'\u2020';
        static constexpr char32_t RANGED_STRENGTH = U'\u2021';
        static constexpr char32_t MOVEMENT = U'\u27A1';
        static constexpr char32_t RANGE = U'\u2026';
        static constexpr char32_t HEALTH = U'\u2661';
        static constexpr char32_t PRODUCTION = U'\u2699';
        static constexpr char32_t GOLD = U'\u00A4';
        static constexpr char32_t FOOD = U'\u2042';
        static constexpr char32_t SCIENCE = U'\u237E';
        static constexpr char32_t CULTURE = U'\u266A';
        static constexpr char32_t HAPPINESS = U'\u2323';
        static constexpr char32_t FAITH = U'\u262E';
        static constexpr char32_t BULLET = U'\u2022';
        static constexpr char32_t PIPE = U'|';
        static constexpr char32_t RIGHT_ARROW = U'\u2192';
        static constexpr char32_t SORT_UP_ARROW = U'\u2191';
        static constexpr char32_t SORT_DOWN_ARROW = U'\u2193';
        static constexpr char32_t STATUS = U'\u25C9';
        static constexpr char32_t STAR = U'\u272F';
        static constexpr char32_t CLOCK = U'\u231A';
        static constexpr char32_t PENCIL = U'\u270F';
        static constexpr char32_t PLUS_MINUS = U'\u00B1';
    };

    /// Strips Gdx color markup like `[#004085bf]`, `[RED]`, and closing `[]`, then trims whitespace.
    static std::string removeMarkup(const std::string& text);

    /// Returns true if the text (after restoring fake-alphabet diacritics) contains any letter or digit.
    static bool hasWords(const std::string& text);

    /// Converts visible UI text into clean text ready for a screen reader speech engine.
    static std::string clean(const std::string& text);

    /// Translates text using the registered translation hook, or the built-in English fallback.
    static std::string translate(const std::string& text, bool hideIcons = false, bool hideStats = false);

    /// Formats a numeric value using the registered formatter hook, or the built-in English fallback.
    static std::string formatNumber(float value);

    /// Registers an external translation implementation (e.g. unciv::models::translations::tr).
    static void setTranslator(TranslatorFn translator);
    static void clearTranslator();

    /// Registers an external locale-aware number formatter (e.g. Number.tr()).
    static void setNumberFormatter(NumberFormatterFn formatter);
    static void clearNumberFormatter();

    /// Registers DiacriticSupport callbacks for restoring fake-alphabet glyphs before PUA icon removal.
    static void setDiacriticSupport(DiacriticEmptyFn isEmptyFn, DiacriticLookupFn getStringForFn);
    static void clearDiacriticSupport();

    /// UTF-8 and Unicode classification utilities shared across screenreader components.
    static std::vector<char32_t> decodeUtf8(std::string_view text);
    static void appendUtf8(std::string& out, char32_t cp);
    static std::string encodeUtf8(const std::vector<char32_t>& codepoints);
    static bool isPrivateUseArea(char32_t cp);
    static bool isUnicodeSpace(char32_t cp);
    static bool isUnicodeDecimalDigit(char32_t cp);
    static bool isUnicodeLetterOrDigit(char32_t cp);
    static std::string trimUnicode(std::string_view text);

private:
    static std::string stripColorMarkup(std::string_view text);
    static std::string restoreDiacritics(const std::string& text);
    static std::string removeRulesetIcons(std::string_view text);
    static std::string replaceTurnsAfterSymbol(std::string_view text);
    static std::string replaceTurnsBeforeSymbol(std::string_view text);
    static std::string turns(const std::string& count);
    static std::string replaceSymbols(const std::string& text);
    static std::string collapseWhitespace(std::string_view text);
    static std::string removeSpaceBeforePunctuation(std::string_view text);
    static std::string collapseRepeatedPunctuation(std::string_view text);
    static std::string defaultTranslateEnglish(const std::string& text);
};

} // namespace unciv::screenreader
