#pragma once

#include "gdx/KotlinCompat.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace unciv::ui::components::fonts {

/**
 * Inclusive UTF-16 code-unit range mirroring Kotlin's CharRange (U+0000..U+FFFF).
 * An empty range has first > last (matching CharRange.EMPTY = 1..0).
 */
struct CharRange {
    char16_t first = static_cast<char16_t>(1);
    char16_t last = static_cast<char16_t>(0);

    constexpr CharRange() noexcept = default;
    constexpr CharRange(char16_t firstChar, char16_t lastChar) noexcept
        : first(firstChar), last(lastChar) {}

    constexpr bool isEmpty() const noexcept { return first > last; }
    constexpr bool contains(char16_t ch) const noexcept { return !isEmpty() && ch >= first && ch <= last; }

    static constexpr CharRange empty() noexcept {
        return CharRange(static_cast<char16_t>(1), static_cast<char16_t>(0));
    }

    bool operator==(const CharRange& other) const noexcept {
        if (isEmpty() && other.isEmpty()) return true;
        return first == other.first && last == other.last;
    }
    bool operator!=(const CharRange& other) const noexcept { return !(*this == other); }
};

/**
 * An engine to support languages with heavy diacritic usage through Gdx Scene2D.
 *
 * Concepts:
 * - Gdx text rendering assumes one Char -> one Glyph (and left-to-right).
 * - The underlying OS/font rasterizer can render glyphs created by combining diacritic joiners
 *   with base characters.
 * - Combinations in translated texts are recognized at translation-loading time and mapped to a
 *   "fake alphabet" starting from the top of the Unicode Private Use Area (U+F8FF downward,
 *   sharing the PUA with FontRulesetIcons which allocates from U+E000 upward).
 * - At render time, NativeBitmapFontData uses getStringFor() to map fake alphabet codepoints back
 *   to their original UTF-8 codepoint sequences.
 *
 * Mirrors com.unciv.ui.components.fonts.DiacriticSupport 1:1.
 */
class DiacriticSupport {
public:
    /** Translation file keys used by create() / fromTranslations() factory. */
    struct TranslationKeys {
        static constexpr const char* enable = "diacritics_support";
        static constexpr const char* rangeStart = "unicode_block_start_character";
        static constexpr const char* rangeEnd = "unicode_block_end_character";
        static constexpr const char* left = "left_joining_diacritics";
        static constexpr const char* right = "right_joining_diacritics";
        static constexpr const char* joiner = "left_and_right_joiners";
    };

    /** Primary constructor (used by factory and unit tests). */
    DiacriticSupport(bool enabled,
                     CharRange range,
                     std::string_view leftDiacritics,
                     std::string_view rightDiacritics,
                     std::string_view joinerDiacritics);

    /** Factory extracting constructor parameters from a translation map (mirrors companion invoke). */
    static DiacriticSupport create(const gdx::OrderedMap<std::string, std::string>& translations);
    static DiacriticSupport create(const std::unordered_map<std::string, std::string>& translations);

    /** Prepares static tables for a complete start-over before translation loading. */
    static void reset();

    /**
     * Main lookup for rendering text glyphs after translation loading has populated the fake alphabet.
     * @param ch The real or "fake alphabet" codepoint stored by remapDiacritics().
     * @return UTF-8 string containing the original one-to-many codepoint sequence.
     */
    static std::string getStringFor(char16_t ch);
    static std::string getStringFor(char32_t codepoint);

    /** Frees inverse mapping data after remapDiacritics() processing is finished to save memory. */
    static void freeTranslationData();

    /** Other "fake" alphabets (FontRulesetIcons) can use U+E000 up to and including this codepoint. */
    static char16_t getCurrentFreeCode();

    /** If true, callers need not remap chars at render time via getStringFor(). */
    static bool isEmpty();

    /**
     * Installs DiacriticSupport callbacks into Translations::setDiacriticHooks and
     * SpokenText::setDiacriticSupport so lower layers use this exact engine.
     */
    static void registerRuntimeHooks();

    /** Visible for testing: returns all distinct combined sequences currently in inverseMap (UTF-8). */
    std::unordered_set<std::string> getKnownCombinations() const;

    /** Set at instantiation: if false, the translation loader need not run remapDiacritics(). */
    bool isEnabled() const noexcept { return enabled_; }

    /** Replaces combos of diacritics/joiners and non-BMP characters with fake-alphabet PUA codepoints. */
    std::string remapDiacritics(std::string_view value);

private:
    enum class CharClass : std::uint8_t {
        None,
        Base,
        LeftJoiner,
        RightJoiner,
        LeftRightJoiner,
        Surrogate
    };

    struct LineData;

    static constexpr std::uint16_t startingReplacementCodepoint = 63743U; // 0xF8FF
    static constexpr char16_t defaultRangeStart = static_cast<char16_t>(0x0021U);
    static constexpr char16_t defaultRangeEnd = static_cast<char16_t>(0xFFEEU);

    static bool charClassExpectsRightJoin(CharClass cls) noexcept;
    static CharClass classifyUnicodeCategory(char16_t ch) noexcept;
    static std::u16string parseDiacriticEntry(const std::string* rawEntry);

    CharClass getCharClass(char16_t ch) const noexcept;
    char16_t getReplacementChar(const std::u16string& joined);
    char16_t createReplacementChar(const std::u16string& joined);
    void processChar(CharClass cls, LineData& data, char16_t ch);

    bool enabled_ = false;
    std::unordered_map<char16_t, CharClass> charClassMap_;
};

} // namespace unciv::ui::components::fonts
