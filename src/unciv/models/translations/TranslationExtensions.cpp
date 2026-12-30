#include "unciv/models/translations/TranslationExtensions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/metadata/LocaleCode.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/translations/TranslationCache.hpp"
#include "unciv/models/translations/TranslationEntry.hpp"
#include "unciv/models/translations/Translations.hpp"
#include "unciv/screenreader/SpokenText.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::models::translations {

namespace {

// Feature flags mirrored 1:1 from TranslationExtensions.kt.
// Note: ObsoleteRegexes (squareBraceRegex, curlyBraceRegex, pointyBraceRegex) are deprecated
// upstream in favor of the nesting-aware parsePairs / findMatchingAnyKind scanner below.
constexpr bool kSupportNestingSquare = true;
constexpr bool kSupportNestingSquareReplacement = true;
constexpr bool kSupportNestingCurly = true;
constexpr bool kSupportNestingPointy = true;
constexpr bool kSupportNestingHelpers = true;

constexpr std::ptrdiff_t kNoFirstPos = std::numeric_limits<std::ptrdiff_t>::min();

struct ExtensionHooksState {
    std::mutex mutex;
    TranslationsProvider translationsProvider;
    LanguageProvider languageProvider;
    ActiveModsProvider activeModsProvider;
    RulesetIconLookup rulesetIconLookup;
};

ExtensionHooksState& hooksState() {
    static auto* state = new ExtensionHooksState();
    return *state;
}

// ============================================================================
// UTF-8 & Unicode classification / casing helpers
// ============================================================================

char32_t decodeNextUtf8(std::string_view text, std::size_t& pos) {
    if (pos >= text.size()) return 0;
    const unsigned char b0 = static_cast<unsigned char>(text[pos]);
    if (b0 < 0x80U) {
        ++pos;
        return static_cast<char32_t>(b0);
    }
    if ((b0 & 0xE0U) == 0xC0U && pos + 1 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        if ((b1 & 0xC0U) == 0x80U) {
            pos += 2;
            return ((static_cast<char32_t>(b0 & 0x1FU) << 6) |
                    static_cast<char32_t>(b1 & 0x3FU));
        }
    }
    if ((b0 & 0xF0U) == 0xE0U && pos + 2 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U) {
            pos += 3;
            return ((static_cast<char32_t>(b0 & 0x0FU) << 12) |
                    (static_cast<char32_t>(b1 & 0x3FU) << 6) |
                    static_cast<char32_t>(b2 & 0x3FU));
        }
    }
    if ((b0 & 0xF8U) == 0xF0U && pos + 3 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        const unsigned char b3 = static_cast<unsigned char>(text[pos + 3]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U && (b3 & 0xC0U) == 0x80U) {
            pos += 4;
            return ((static_cast<char32_t>(b0 & 0x07U) << 18) |
                    (static_cast<char32_t>(b1 & 0x3FU) << 12) |
                    (static_cast<char32_t>(b2 & 0x3FU) << 6) |
                    static_cast<char32_t>(b3 & 0x3FU));
        }
    }
    ++pos;
    return static_cast<char32_t>(b0);
}

void appendUtf8(std::string& out, char32_t cp) {
    if (cp < 0x80U) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800U) {
        out.push_back(static_cast<char>(0xC0U | ((cp >> 6) & 0x1FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp < 0x10000U) {
        out.push_back(static_cast<char>(0xE0U | ((cp >> 12) & 0x0FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else {
        out.push_back(static_cast<char>(0xF0U | ((cp >> 18) & 0x07U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
}

// Mirrors Java/Kotlin Char.isWhitespace() (Character.isWhitespace):
// Space separators excluding U+00A0 / U+2007 / U+202F, line/paragraph separators, and ASCII controls.
bool isUnicodeWhitespace(char32_t cp) noexcept {
    if (cp == 0x20U || (cp >= 0x09U && cp <= 0x0DU) || (cp >= 0x1CU && cp <= 0x1FU)) {
        return true;
    }
    return cp == 0x1680U || (cp >= 0x2000U && cp <= 0x2006U) ||
           (cp >= 0x2008U && cp <= 0x200AU) || cp == 0x2028U || cp == 0x2029U ||
           cp == 0x205FU || cp == 0x3000U;
}

bool isUnicodeDigit(char32_t cp) noexcept {
    return (cp >= U'0' && cp <= U'9') ||
           (cp >= 0x0660U && cp <= 0x0669U) || // Arabic-Indic
           (cp >= 0x06F0U && cp <= 0x06F9U) || // Extended Arabic-Indic
           (cp >= 0x0966U && cp <= 0x096FU) || // Devanagari
           (cp >= 0x09E6U && cp <= 0x09EFU) || // Bengali
           (cp >= 0x0E50U && cp <= 0x0E59U) || // Thai
           (cp >= 0xFF10U && cp <= 0xFF19U);   // Fullwidth
}

bool containsAnyUnicodeDigit(std::string_view text) {
    std::size_t pos = 0;
    while (pos < text.size()) {
        if (isUnicodeDigit(decodeNextUtf8(text, pos))) {
            return true;
        }
    }
    return false;
}

void trimEndUnicodeInPlace(std::string& sb) {
    std::size_t pos = 0;
    std::size_t lastNonWsEnd = 0;
    while (pos < sb.size()) {
        const char32_t cp = decodeNextUtf8(sb, pos);
        if (!isUnicodeWhitespace(cp)) {
            lastNonWsEnd = pos;
        }
    }
    if (lastNonWsEnd < sb.size()) {
        sb.resize(lastNonWsEnd);
    }
}

std::string_view trimStartUnicode(std::string_view text) {
    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t before = pos;
        const char32_t cp = decodeNextUtf8(text, pos);
        if (!isUnicodeWhitespace(cp)) {
            return text.substr(before);
        }
    }
    return {};
}

bool isTurkicLocale(const metadata::Locale& locale) noexcept {
    return locale.language == "tr" || locale.language == "az";
}

std::string uppercaseCodePoint(char32_t cp, const metadata::Locale& locale) {
    if (isTurkicLocale(locale) && cp == U'i') {
        std::string out;
        appendUtf8(out, 0x0130U); // Latin Capital Letter I With Dot Above
        return out;
    }
    if (cp == 0x00DFU) { // German sharp s
        return "SS";
    }
    if (cp >= U'a' && cp <= U'z') {
        return std::string(1, static_cast<char>(cp - U'a' + U'A'));
    }
    char32_t mapped = cp;
    if ((cp >= 0x00E0U && cp <= 0x00F6U) || (cp >= 0x00F8U && cp <= 0x00FEU)) {
        mapped = cp - 0x20U;
    } else if (cp == 0x00FFU) {
        mapped = 0x0178U;
    } else if (cp >= 0x0100U && cp <= 0x0177U) {
        if (cp <= 0x0137U && (cp & 1U) == 1U) {
            mapped = cp - 1U;
        } else if (cp >= 0x013AU && cp <= 0x0148U && (cp & 1U) == 0U) {
            mapped = cp - 1U;
        } else if (cp >= 0x014BU && cp <= 0x0177U && (cp & 1U) == 1U) {
            mapped = cp - 1U;
        }
    } else if (cp == 0x017AU || cp == 0x017CU || cp == 0x017EU) {
        mapped = cp - 1U;
    } else if (cp >= 0x03B1U && cp <= 0x03C1U) {
        mapped = cp - 0x20U;
    } else if (cp == 0x03C2U) {
        mapped = 0x03A3U;
    } else if (cp >= 0x03C3U && cp <= 0x03CBU) {
        mapped = cp - 0x20U;
    } else if (cp == 0x03ACU) {
        mapped = 0x0386U;
    } else if (cp >= 0x03ADU && cp <= 0x03AFU) {
        mapped = cp - 0x25U;
    } else if (cp == 0x03CCU) {
        mapped = 0x038CU;
    } else if (cp == 0x03CDU || cp == 0x03CEU) {
        mapped = cp - 0x3FU;
    } else if (cp >= 0x0430U && cp <= 0x044FU) {
        mapped = cp - 0x20U;
    } else if (cp >= 0x0450U && cp <= 0x045FU) {
        mapped = cp - 0x50U;
    } else if (cp >= 0x0461U && cp <= 0x0481U && (cp & 1U) == 1U) {
        mapped = cp - 1U;
    } else if (cp >= 0x048BU && cp <= 0x04BFU && (cp & 1U) == 1U) {
        mapped = cp - 1U;
    } else if (cp >= 0x04C2U && cp <= 0x04CEU && (cp & 1U) == 0U) {
        mapped = cp - 1U;
    } else if (cp >= 0x04D1U && cp <= 0x052FU && (cp & 1U) == 1U) {
        mapped = cp - 1U;
    }

    std::string out;
    appendUtf8(out, mapped);
    return out;
}

std::string lowercaseCodePoint(char32_t cp, const metadata::Locale& locale) {
    if (isTurkicLocale(locale)) {
        if (cp == U'I') {
            std::string out;
            appendUtf8(out, 0x0131U); // Latin Small Letter Dotless I
            return out;
        }
        if (cp == 0x0130U) {
            return "i";
        }
    }
    if (cp == 0x0130U) {
        return "i";
    }
    if (cp >= U'A' && cp <= U'Z') {
        return std::string(1, static_cast<char>(cp - U'A' + U'a'));
    }
    char32_t mapped = cp;
    if ((cp >= 0x00C0U && cp <= 0x00D6U) || (cp >= 0x00D8U && cp <= 0x00DEU)) {
        mapped = cp + 0x20U;
    } else if (cp == 0x0178U) {
        mapped = 0x00FFU;
    } else if (cp >= 0x0100U && cp <= 0x0177U) {
        if (cp <= 0x0136U && (cp & 1U) == 0U) {
            mapped = cp + 1U;
        } else if (cp >= 0x0139U && cp <= 0x0147U && (cp & 1U) == 1U) {
            mapped = cp + 1U;
        } else if (cp >= 0x014AU && cp <= 0x0176U && (cp & 1U) == 0U) {
            mapped = cp + 1U;
        }
    } else if (cp == 0x0179U || cp == 0x017BU || cp == 0x017DU) {
        mapped = cp + 1U;
    } else if (cp >= 0x0391U && cp <= 0x03A1U) {
        mapped = cp + 0x20U;
    } else if (cp >= 0x03A3U && cp <= 0x03ABU) {
        mapped = cp + 0x20U;
    } else if (cp == 0x0386U) {
        mapped = 0x03ACU;
    } else if (cp >= 0x0388U && cp <= 0x038AU) {
        mapped = cp + 0x25U;
    } else if (cp == 0x038CU) {
        mapped = 0x03CCU;
    } else if (cp == 0x038EU || cp == 0x038FU) {
        mapped = cp + 0x3FU;
    } else if (cp >= 0x0410U && cp <= 0x042FU) {
        mapped = cp + 0x20U;
    } else if (cp >= 0x0400U && cp <= 0x040FU) {
        mapped = cp + 0x50U;
    } else if (cp >= 0x0460U && cp <= 0x0480U && (cp & 1U) == 0U) {
        mapped = cp + 1U;
    } else if (cp >= 0x048AU && cp <= 0x04BEU && (cp & 1U) == 0U) {
        mapped = cp + 1U;
    } else if (cp >= 0x04C1U && cp <= 0x04CDU && (cp & 1U) == 1U) {
        mapped = cp + 1U;
    } else if (cp >= 0x04D0U && cp <= 0x052EU && (cp & 1U) == 0U) {
        mapped = cp + 1U;
    }

    std::string out;
    appendUtf8(out, mapped);
    return out;
}

void appendChangingFirstChar(std::string& sb,
                             std::string_view text,
                             bool shouldCapitalize,
                             bool toUpper,
                             const metadata::Locale& locale) {
    if (text.empty()) return;
    if (!shouldCapitalize) {
        sb.append(text);
        return;
    }
    std::size_t pos = 0;
    const char32_t firstCp = decodeNextUtf8(text, pos);
    sb.append(toUpper ? uppercaseCodePoint(firstCp, locale)
                      : lowercaseCodePoint(firstCp, locale));
    sb.append(text.substr(pos));
}

// ============================================================================
// Core bracket parsing algorithms (1:1 from TranslationExtensions.kt)
// ============================================================================

constexpr char closerOf(char c) noexcept {
    switch (c) {
        case '[': return ']';
        case '<': return '>';
        case '{': return '}';
        default: return '\0';
    }
}

std::ptrdiff_t findMatchingSameKind(char open, char close, std::string_view text, std::size_t openPos) {
    int depth = 1;
    for (std::size_t pos = openPos + 1; pos < text.size(); ++pos) {
        const char c = text[pos];
        if (c == open) {
            ++depth;
        } else if (c == close && --depth <= 0) {
            return static_cast<std::ptrdiff_t>(pos);
        }
    }
    return -1;
}

std::ptrdiff_t findMatchingAnyKind(std::string_view text, std::size_t openPos) {
    std::array<char, 8> inlineStack{};
    std::vector<char> heapStack;
    std::size_t depth = 0;

    auto push = [&](char ch) {
        if (heapStack.empty() && depth < inlineStack.size()) {
            inlineStack[depth++] = ch;
            return;
        }
        if (heapStack.empty()) {
            heapStack.assign(inlineStack.begin(), inlineStack.begin() + static_cast<std::ptrdiff_t>(depth));
        }
        if (depth == heapStack.size()) {
            heapStack.push_back(ch);
        } else {
            heapStack[depth] = ch;
        }
        ++depth;
    };

    auto at = [&](std::size_t idx) -> char {
        return heapStack.empty() ? inlineStack[idx] : heapStack[idx];
    };

    for (std::size_t pos = openPos; pos < text.size(); ++pos) {
        const char c = text[pos];
        const char closer = closerOf(c);
        if (closer != '\0') {
            push(closer);
        } else if (c == ']' || c == '>' || c == '}') {
            std::ptrdiff_t i = static_cast<std::ptrdiff_t>(depth) - 1;
            while (i >= 0 && at(static_cast<std::size_t>(i)) != c) {
                --i;
            }
            if (i >= 0) {
                depth = static_cast<std::size_t>(i);
                if (depth == 0) {
                    return static_cast<std::ptrdiff_t>(pos);
                }
            }
        }
    }
    return -1;
}

std::ptrdiff_t findNextTopLevel(std::string_view text, std::size_t from, char open) {
    std::size_t pos = from;
    while (pos < text.size()) {
        const char c = text[pos];
        if (c == open) {
            return static_cast<std::ptrdiff_t>(pos);
        }
        if (closerOf(c) != '\0') {
            const std::ptrdiff_t end = findMatchingAnyKind(text, pos);
            if (end >= 0) {
                pos = static_cast<std::size_t>(end);
            }
        }
        ++pos;
    }
    return -1;
}

template <typename EmitInside, typename EmitOutside>
void parsePairs(std::string_view text,
                char open,
                char close,
                std::ptrdiff_t firstPos,
                bool supportNesting,
                EmitInside&& emitInside,
                EmitOutside&& emitOutside) {
    std::size_t pos = 0;
    std::ptrdiff_t openPos = -1;
    if (firstPos != kNoFirstPos) {
        openPos = firstPos;
    } else if (supportNesting) {
        openPos = findNextTopLevel(text, 0, open);
    } else {
        const std::size_t found = text.find(open);
        openPos = found == std::string_view::npos ? -1 : static_cast<std::ptrdiff_t>(found);
    }

    while (openPos >= 0) {
        const std::size_t openIdx = static_cast<std::size_t>(openPos);
        std::ptrdiff_t closePos = -1;
        if (supportNesting) {
            closePos = findMatchingAnyKind(text, openIdx);
        } else {
            const std::size_t found = text.find(close, openIdx + 1);
            closePos = found == std::string_view::npos ? -1 : static_cast<std::ptrdiff_t>(found);
        }
        if (closePos < 0) break;

        const std::size_t closeIdx = static_cast<std::size_t>(closePos);
        emitOutside(pos, openIdx);
        emitInside(openIdx + 1, closeIdx);
        pos = closeIdx + 1;

        if (supportNesting) {
            openPos = findNextTopLevel(text, pos, open);
        } else {
            const std::size_t found = text.find(open, pos);
            openPos = found == std::string_view::npos ? -1 : static_cast<std::ptrdiff_t>(found);
        }
    }
    emitOutside(pos, text.size());
}

void appendTrimming(std::string& sb, std::string_view input, std::size_t start, std::size_t end) {
    if (start >= end || start >= input.size()) return;
    if (start > 0) {
        while (start < end && input[start] == ' ') {
            ++start;
        }
    }
    sb.append(input.data() + start, end - start);
}

// ============================================================================
// Runtime provider resolution
// ============================================================================

const Translations& resolveActiveTranslations() {
    TranslationsProvider provider;
    {
        auto& state = hooksState();
        std::lock_guard<std::mutex> lock(state.mutex);
        provider = state.translationsProvider;
    }
    if (provider) {
        if (const Translations* ptr = provider()) {
            return *ptr;
        }
    }
    return Translations::current();
}

std::string resolveCurrentLanguage() {
    LanguageProvider provider;
    {
        auto& state = hooksState();
        std::lock_guard<std::mutex> lock(state.mutex);
        provider = state.languageProvider;
    }
    if (provider) {
        std::string lang = provider();
        if (!lang.empty()) return lang;
    }
    return TranslationCache::language();
}

std::unordered_set<std::string> resolveActiveMods() {
    ActiveModsProvider provider;
    {
        auto& state = hooksState();
        std::lock_guard<std::mutex> lock(state.mutex);
        provider = state.activeModsProvider;
    }
    if (provider) {
        return provider();
    }
    return TranslationCache::activeModsSet();
}

std::optional<std::string> lookupRulesetIcon(std::string_view objectName) {
    RulesetIconLookup lookup;
    {
        auto& state = hooksState();
        std::lock_guard<std::mutex> lock(state.mutex);
        lookup = state.rulesetIconLookup;
    }
    if (!lookup) return std::nullopt;
    return lookup(objectName);
}

// ============================================================================
// Recursive translation engine (1:1 from TranslationExtensions.kt)
// ============================================================================

struct TranslationContext {
    const Translations* translations = nullptr;
    std::string language;
    std::unordered_set<std::string> activeMods;
    bool useGlobalCache = true;
};

std::string trImpl(std::string_view text, const TranslationContext& ctx, bool hideIcons, bool hideStats);
std::string trNoConditionalsImpl(std::string_view text, const TranslationContext& ctx, bool hideIcons, bool hideStats);
std::string translatePartialImpl(std::string_view text, const TranslationContext& ctx, bool hideIcons, std::size_t firstPos);
std::string translatePlaceholdersImpl(std::string_view text, const TranslationContext& ctx, bool hideIcons, std::size_t firstPos);
std::string translateConditionalsImpl(std::string_view text, const TranslationContext& ctx, bool hideIcons, std::size_t firstPos);
std::string translateIndividualWordImpl(std::string_view text, const TranslationContext& ctx, bool hideIcons, bool hideStatIcons);

std::shared_ptr<const TranslationCache::LanguageCache> resolveLangData(const TranslationContext& ctx) {
    if (ctx.useGlobalCache && ctx.translations == &Translations::current()) {
        auto cached = TranslationCache::getLangDataShared();
        if (cached && cached->language == ctx.language) {
            return cached;
        }
    }
    if (ctx.translations != nullptr) {
        return std::make_shared<TranslationCache::LanguageCache>(
            TranslationCache::LanguageCache::of(ctx.language, *ctx.translations));
    }
    return std::make_shared<TranslationCache::LanguageCache>(
        TranslationCache::LanguageCache::of(ctx.language));
}

std::string trImpl(std::string_view text, const TranslationContext& ctx, bool hideIcons, bool hideStats) {
    // '<' and '>' checks for quick 'no' answer.
    if constexpr (kSupportNestingPointy) {
        const std::ptrdiff_t ltIndex = findNextTopLevel(text, 0, '<');
        if (ltIndex >= 0) {
            return translateConditionalsImpl(text, ctx, hideIcons, static_cast<std::size_t>(ltIndex));
        }
    } else {
        const std::size_t ltIndex = text.find('<');
        if (ltIndex != std::string_view::npos && text.find('>', ltIndex + 1) != std::string_view::npos) {
            return translateConditionalsImpl(text, ctx, hideIcons, ltIndex);
        }
    }
    return trNoConditionalsImpl(text, ctx, hideIcons, hideStats);
}

std::string trNoConditionalsImpl(std::string_view text, const TranslationContext& ctx, bool hideIcons, bool hideStats) {
    // '<' and '>' checks for quick 'no' answer.
    if constexpr (kSupportNestingPointy) {
        const std::ptrdiff_t ltIndex = findNextTopLevel(text, 0, '<');
        if (ltIndex >= 0 && findMatchingAnyKind(text, static_cast<std::size_t>(ltIndex)) >= 0) {
            return translateConditionalsImpl(text, ctx, hideIcons, static_cast<std::size_t>(ltIndex));
        }
    } else {
        const std::size_t ltIndex = text.find('<');
        if (ltIndex != std::string_view::npos && text.find('>', ltIndex + 1) != std::string_view::npos) {
            return translateConditionalsImpl(text, ctx, hideIcons, ltIndex);
        }
    }

    // Curly and square brackets can be nested inside each other, so find the leftmost
    // curly/square bracket and process that first.
    const std::size_t splitIndex = text.find_first_of("[{");
    if (splitIndex == std::string_view::npos) {
        return translateIndividualWordImpl(text, ctx, hideIcons, hideStats);
    }

    if (text[splitIndex] == '[') {
        // Translate placeholders and placeholder-container separately then reassemble.
        return translatePlaceholdersImpl(text, ctx, hideIcons, splitIndex);
    }

    // Translating partial sentences inside {}.
    return translatePartialImpl(text, ctx, hideIcons, splitIndex);
}

std::string translatePartialImpl(std::string_view text,
                                 const TranslationContext& ctx,
                                 bool hideIcons,
                                 std::size_t firstPos) {
    std::string sb;
    sb.reserve(text.size() + 16);
    parsePairs(
        text, '{', '}', static_cast<std::ptrdiff_t>(firstPos), kSupportNestingCurly,
        [&](std::size_t start, std::size_t end) {
            sb.append(trImpl(text.substr(start, end - start), ctx, hideIcons, false));
        },
        [&](std::size_t start, std::size_t end) {
            sb.append(text.data() + start, end - start);
        });
    return sb;
}

std::string translatePlaceholdersImpl(std::string_view text,
                                      const TranslationContext& ctx,
                                      bool hideIcons,
                                      std::size_t firstPos) {
    // Collect the message without placeholder content (only "[]") and the raw terms inside [].
    std::string key;
    key.reserve(text.size());
    std::vector<std::string> termsInMessage;
    parsePairs(
        text, '[', ']', static_cast<std::ptrdiff_t>(firstPos), kSupportNestingSquare,
        [&](std::size_t start, std::size_t end) {
            termsInMessage.emplace_back(text.substr(start, end - start));
            key.append("[]");
        },
        [&](std::size_t start, std::size_t end) {
            key.append(text.data() + start, end - start);
        });

    // Look up the key in the active Translations map.
    const TranslationEntry* translationEntry =
        ctx.translations != nullptr
            ? ctx.translations->get(key, ctx.language, ctx.activeMods)
            : nullptr;

    std::string translatedWithPlaceholders;
    std::string originalWithPlaceholders;
    const std::string* languageEntry =
        translationEntry != nullptr ? translationEntry->getPtr(ctx.language) : nullptr;
    if (languageEntry != nullptr) {
        translatedWithPlaceholders = *languageEntry;
        originalWithPlaceholders = translationEntry->entry;
    } else {
        translatedWithPlaceholders = std::string(text);
        originalWithPlaceholders = std::string(text);
    }

    // Take placeholder parameter names from the template entry.
    std::vector<std::string> termsInTranslationPlaceholder;
    parsePairs(
        originalWithPlaceholders, '[', ']', kNoFirstPos, kSupportNestingSquare,
        [&](std::size_t start, std::size_t end) {
            termsInTranslationPlaceholder.emplace_back(
                originalWithPlaceholders.substr(start, end - start));
        },
        [](std::size_t, std::size_t) {});

    if (termsInMessage.size() != termsInTranslationPlaceholder.size()) {
        throw std::runtime_error(
            "Message " + std::string(text) +
            " has a different number of terms than the placeholder " +
            (translationEntry != nullptr ? translationEntry->toString() : originalWithPlaceholders) +
            "!");
    }

    if constexpr (kSupportNestingSquareReplacement) {
        std::unordered_map<std::string, std::string> substitutions;
        substitutions.reserve(termsInMessage.size());
        for (std::size_t i = 0; i < termsInMessage.size(); ++i) {
            std::string translated = trImpl(termsInMessage[i], ctx, hideIcons, false);
            substitutions.try_emplace(termsInTranslationPlaceholder[i], std::move(translated));
        }

        std::string sb;
        sb.reserve(translatedWithPlaceholders.size() + 16);
        parsePairs(
            translatedWithPlaceholders, '[', ']', kNoFirstPos, true,
            [&](std::size_t start, std::size_t end) {
                const std::string paramName =
                    translatedWithPlaceholders.substr(start, end - start);
                const auto it = substitutions.find(paramName);
                if (it != substitutions.end()) {
                    sb.append(it->second);
                } else {
                    sb.append(paramName);
                }
            },
            [&](std::size_t start, std::size_t end) {
                sb.append(translatedWithPlaceholders.data() + start, end - start);
            });
        return sb;
    } else {
        std::string languageSpecificPlaceholder = translatedWithPlaceholders;
        for (std::size_t i = 0; i < termsInMessage.size(); ++i) {
            const std::string target = "[" + termsInTranslationPlaceholder[i] + "]";
            const std::string replacement = trImpl(termsInMessage[i], ctx, hideIcons, false);
            languageSpecificPlaceholder =
                gdx::str::replaceAll(languageSpecificPlaceholder, target, replacement);
        }
        return languageSpecificPlaceholder;
    }
}

std::string translateConditionalsImpl(std::string_view text,
                                      const TranslationContext& ctx,
                                      bool hideIcons,
                                      std::size_t firstPos) {
    const auto langData = resolveLangData(ctx);
    const metadata::Locale& locale = langData->locale;
    const bool conditionalsAfterUnique = langData->conditionalsAfterUnique;
    const bool shouldCapitalize = langData->shouldCapitalize;
    const std::string& spaceEquivalent = langData->spaceEquivalent;
    const std::unordered_map<std::string, int>& sortPriorities = langData->sortPriorities;

    // Parse text into base and conditional modifiers.
    std::vector<std::string> conditionalContents;
    std::string base;
    base.reserve(text.size());
    parsePairs(
        text, '<', '>', static_cast<std::ptrdiff_t>(firstPos), kSupportNestingPointy,
        [&](std::size_t start, std::size_t end) {
            conditionalContents.emplace_back(text.substr(start, end - start));
        },
        [&](std::size_t start, std::size_t end) {
            appendTrimming(base, text, start, end);
        });
    trimEndUnicodeInPlace(base);

    // Stable-sort conditionals by priority lookup (entries without priority keep original relative order).
    auto sortPriority = [&](const std::string& modifierText) -> int {
        const std::string placeholderKey = getPlaceholderText(modifierText);
        const auto it = sortPriorities.find(placeholderKey);
        return it != sortPriorities.end() ? it->second : std::numeric_limits<int>::max();
    };
    std::stable_sort(
        conditionalContents.begin(), conditionalContents.end(),
        [&](const std::string& a, const std::string& b) {
            return sortPriority(a) < sortPriority(b);
        });

    std::vector<std::string> translatedConditionals;
    translatedConditionals.reserve(conditionalContents.size());
    for (const auto& conditional : conditionalContents) {
        translatedConditionals.push_back(trImpl(conditional, ctx, hideIcons, false));
    }

    const std::string translatedBaseUnique = trNoConditionalsImpl(base, ctx, hideIcons, false);

    std::string sb;
    sb.reserve(text.size() + 16);

    if (conditionalsAfterUnique) {
        appendChangingFirstChar(sb, translatedBaseUnique, shouldCapitalize, true, locale);
    }

    bool capitalizeOnce = !conditionalsAfterUnique;
    for (const auto& translatedConditional : translatedConditionals) {
        if (capitalizeOnce) {
            appendChangingFirstChar(sb, translatedConditional, shouldCapitalize, true, locale);
            capitalizeOnce = false;
        } else {
            sb.append(spaceEquivalent);
            sb.append(translatedConditional);
        }
    }

    if (!conditionalsAfterUnique) {
        sb.append(spaceEquivalent);
        appendChangingFirstChar(sb, translatedBaseUnique, shouldCapitalize, false, locale);
    }

    return sb;
}

std::string translateIndividualWordImpl(std::string_view text,
                                        const TranslationContext& ctx,
                                        bool hideIcons,
                                        bool hideStatIcons) {
    if (stats::Stats::isStats(text)) {
        const stats::Stats parsedStats = stats::Stats::parse(text);
        return hideStatIcons ? parsedStats.toStringWithoutIcons() : parsedStats.toString();
    }

    const std::string wordStr(text);
    const std::string translationBeforeNumberScan =
        ctx.translations != nullptr
            ? ctx.translations->getText(wordStr, ctx.language, ctx.activeMods)
            : wordStr;

    std::string translation;
    if (!containsAnyUnicodeDigit(translationBeforeNumberScan)) {
        translation = translationBeforeNumberScan;
    } else {
        const auto langData = resolveLangData(ctx);
        translation = langData->reformatNumbersInText(translationBeforeNumberScan);
    }

    const std::optional<stats::Stat> stat = stats::StatUtil::safeValueOf(text);
    if (!hideStatIcons && stat.has_value()) {
        return stats::StatUtil::character(*stat) + translation;
    }

    if (hideIcons) {
        return translation;
    }

    if (auto iconChar = lookupRulesetIcon(text)) {
        return *iconChar + translation;
    }
    return translation;
}

std::optional<std::string> validateConditionalsImpl(std::string_view text, int recursionDepth) {
    if (text.find('<') == std::string_view::npos) {
        return std::nullopt;
    }
    const std::string base = removeConditionals(text);
    if (base.find('<') != std::string::npos || base.find('>') != std::string::npos) {
        return std::string("mismatched conditional braces");
    }
    if (!gdx::str::startsWith(trimStartUnicode(text), trimStartUnicode(base))) {
        return std::string("text between or after conditionals");
    }
    if (recursionDepth >= MAX_CONDITIONAL_NESTING) {
        return std::string("excessive nesting of conditionals");
    }
    const std::vector<std::string> modifiers = getModifierTexts(text);
    for (const auto& modifier : modifiers) {
        if (auto problem = validateConditionalsImpl(modifier, recursionDepth + 1)) {
            return problem;
        }
    }
    return std::nullopt;
}

} // namespace

// ============================================================================
// Public Hook Management
// ============================================================================

void setTranslationsProvider(TranslationsProvider provider) {
    auto& state = hooksState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.translationsProvider = std::move(provider);
}

void setActiveTranslations(const Translations* translations) {
    if (translations == nullptr) {
        setTranslationsProvider(nullptr);
    } else {
        setTranslationsProvider([translations]() -> const Translations* { return translations; });
    }
}

void setLanguageProvider(LanguageProvider provider) {
    auto& state = hooksState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.languageProvider = std::move(provider);
}

void setActiveModsProvider(ActiveModsProvider provider) {
    auto& state = hooksState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.activeModsProvider = std::move(provider);
}

void setRulesetIconLookup(RulesetIconLookup lookup) {
    auto& state = hooksState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.rulesetIconLookup = std::move(lookup);
}

void clearTranslationExtensionHooks() {
    auto& state = hooksState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.translationsProvider = nullptr;
    state.languageProvider = nullptr;
    state.activeModsProvider = nullptr;
    state.rulesetIconLookup = nullptr;
}

void registerStatsAndScreenReaderHooks() {
    stats::Stats::setTranslationHooks(
        [](const std::string& statName, bool hideStats) {
            return tr(statName, false, hideStats);
        },
        [](int value) {
            return tr(value);
        });
    screenreader::SpokenText::setTranslator(
        [](const std::string& text, bool hideIcons, bool hideStats) {
            return tr(text, hideIcons, hideStats);
        });
    screenreader::SpokenText::setNumberFormatter(
        [](float value) {
            return tr(value);
        });
}

// ============================================================================
// Public Translation Entry Points
// ============================================================================

std::string tr(std::string_view text, bool hideIcons, bool hideStats) {
    return tr(text, std::string_view(resolveCurrentLanguage()), hideIcons, hideStats);
}

std::string tr(std::string_view text, std::string_view language, bool hideIcons, bool hideStats) {
    TranslationContext ctx;
    ctx.translations = &resolveActiveTranslations();
    ctx.language = std::string(language);
    ctx.activeMods = resolveActiveMods();
    ctx.useGlobalCache = true;
    return trImpl(text, ctx, hideIcons, hideStats);
}

std::string tr(std::string_view text, const char* language, bool hideIcons, bool hideStats) {
    return tr(text, language != nullptr ? std::string_view(language) : std::string_view{},
              hideIcons, hideStats);
}

std::string trWithTranslations(std::string_view text,
                               const Translations& translations,
                               std::string_view language,
                               const std::unordered_set<std::string>& activeMods,
                               bool hideIcons,
                               bool hideStats) {
    TranslationContext ctx;
    ctx.translations = &translations;
    ctx.language = std::string(language);
    ctx.activeMods = activeMods;
    ctx.useGlobalCache = false;
    return trImpl(text, ctx, hideIcons, hideStats);
}

// ============================================================================
// Public Number Translation Functions
// ============================================================================

std::string trNumber(std::int64_t value) {
    const std::string lang = resolveCurrentLanguage();
    const auto cached = TranslationCache::getLangDataShared();
    if (cached && cached->language == lang) {
        return cached->format(value);
    }
    return TranslationCache::getNumberFormatForLanguage(lang).format(value);
}

std::string trNumber(std::uint64_t value) {
    const std::string lang = resolveCurrentLanguage();
    const auto cached = TranslationCache::getLangDataShared();
    if (value <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        const auto signedVal = static_cast<std::int64_t>(value);
        if (cached && cached->language == lang) {
            return cached->format(signedVal);
        }
        return TranslationCache::getNumberFormatForLanguage(lang).format(signedVal);
    }
    const double doubleVal = static_cast<double>(value);
    if (cached && cached->language == lang) {
        return cached->format(doubleVal);
    }
    return TranslationCache::getNumberFormatForLanguage(lang).format(doubleVal);
}

std::string trNumber(double value) {
    const std::string lang = resolveCurrentLanguage();
    const auto cached = TranslationCache::getLangDataShared();
    if (cached && cached->language == lang) {
        return cached->format(value);
    }
    return TranslationCache::getNumberFormatForLanguage(lang).format(value);
}

std::string trNumber(std::int64_t value, std::string_view language) {
    return TranslationCache::getNumberFormatForLanguage(std::string(language)).format(value);
}

std::string trNumber(std::uint64_t value, std::string_view language) {
    const DecimalFormat formatter = TranslationCache::getNumberFormatForLanguage(std::string(language));
    if (value <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return formatter.format(static_cast<std::int64_t>(value));
    }
    return formatter.format(static_cast<double>(value));
}

std::string trNumber(double value, std::string_view language) {
    return TranslationCache::getNumberFormatForLanguage(std::string(language)).format(value);
}

// ============================================================================
// Public Placeholder / Curly / Conditional / Bracket Helpers
// ============================================================================

std::vector<std::string> getPlaceholderParameters(std::string_view text) {
    const std::string stringToParse = removeConditionals(text);
    const std::size_t firstPos = stringToParse.find('[');
    if (firstPos == std::string::npos) {
        return {};
    }

    std::vector<std::string> parameters;
    parsePairs(
        stringToParse, '[', ']', static_cast<std::ptrdiff_t>(firstPos), kSupportNestingSquare,
        [&](std::size_t start, std::size_t end) {
            parameters.emplace_back(stringToParse.substr(start, end - start));
        },
        [](std::size_t, std::size_t) {});
    return parameters;
}

std::string getPlaceholderText(std::string_view text) {
    const std::string stringToParse = removeConditionals(text);
    const std::size_t firstPos = stringToParse.find('[');
    if (firstPos == std::string::npos) {
        return stringToParse;
    }

    std::string key;
    key.reserve(text.size());
    parsePairs(
        stringToParse, '[', ']', kNoFirstPos, kSupportNestingSquare,
        [&](std::size_t, std::size_t) {
            key.append("[]");
        },
        [&](std::size_t start, std::size_t end) {
            key.append(stringToParse.data() + start, end - start);
        });
    return key;
}

bool equalsPlaceholderText(std::string_view text, std::string_view str) {
    if (text.empty()) return str.empty();
    if (str.empty()) return false;
    if (text.front() != str.front()) return false; // Quick negative return ~95% of the time.
    return getPlaceholderText(text) == str;
}

bool hasPlaceholderParameters(std::string_view text) {
    if (text.find('[') == std::string_view::npos) return false;
    const std::string cleaned = removeConditionals(text);
    const std::size_t openPos = cleaned.find('[');
    return openPos != std::string::npos &&
           findMatchingSameKind('[', ']', cleaned, openPos) >= 0;
}

std::string fillPlaceholders(std::string_view text) {
    return fillPlaceholders(text, std::vector<std::string>{});
}

std::string fillPlaceholders(std::string_view text, const std::vector<std::string>& strings) {
    std::string sb;
    sb.reserve(text.size() + 16);
    std::size_t index = 0;

    auto substituteNext = [&]() {
        if (index < strings.size()) {
            sb.push_back('[');
            sb.append(strings[index]);
            sb.push_back(']');
        } else {
            sb.append("[]");
        }
        ++index;
    };

    parsePairs(
        text, '[', ']', kNoFirstPos, kSupportNestingHelpers,
        [&](std::size_t, std::size_t) { substituteNext(); },
        [&](std::size_t start, std::size_t end) {
            sb.append(text.data() + start, end - start);
        });

    if (index > strings.size()) {
        throw std::invalid_argument(
            "String " + std::string(text) + " has a different number of placeholders (" +
            std::to_string(index) + ") than the substitutive strings " +
            gdx::str::join(strings, ", ") + " (" + std::to_string(strings.size()) + ")!");
    }
    return sb;
}

std::vector<std::string> getPartsInsideCurlies(std::string_view text) {
    std::vector<std::string> result;
    parsePairs(
        text, '{', '}', kNoFirstPos, kSupportNestingCurly,
        [&](std::size_t start, std::size_t end) {
            result.emplace_back(text.substr(start, end - start));
        },
        [](std::size_t, std::size_t) {});
    return result;
}

std::vector<std::string> getModifierTexts(std::string_view text) {
    std::vector<std::string> result;
    parsePairs(
        text, '<', '>', kNoFirstPos, kSupportNestingPointy,
        [&](std::size_t start, std::size_t end) {
            result.emplace_back(text.substr(start, end - start));
        },
        [](std::size_t, std::size_t) {});
    return result;
}

std::vector<std::string> getConditionals(std::string_view text) {
    return getModifierTexts(text);
}

std::string removeConditionals(std::string_view text) {
    std::ptrdiff_t firstPos = -1;
    if constexpr (kSupportNestingPointy) {
        firstPos = findNextTopLevel(text, 0, '<');
    } else {
        const std::size_t found = text.find('<');
        firstPos = found == std::string_view::npos ? -1 : static_cast<std::ptrdiff_t>(found);
    }
    if (firstPos < 0) {
        return std::string(text);
    }

    std::string sb;
    sb.reserve(text.size());
    parsePairs(
        text, '<', '>', firstPos, kSupportNestingPointy,
        [](std::size_t, std::size_t) {},
        [&](std::size_t start, std::size_t end) {
            appendTrimming(sb, text, start, end);
        });
    trimEndUnicodeInPlace(sb);
    return sb;
}

std::optional<std::string> validateConditionals(std::string_view text) {
    return validateConditionalsImpl(text, 0);
}

std::string stripSquareBrackets(std::string_view text) {
    if (text.find('[') == std::string_view::npos) {
        return std::string(text);
    }
    std::string sb;
    sb.reserve(text.size());
    parsePairs(
        text, '[', ']', kNoFirstPos, kSupportNestingSquare,
        [&](std::size_t start, std::size_t end) {
            sb.append(stripSquareBrackets(text.substr(start, end - start)));
        },
        [&](std::size_t start, std::size_t end) {
            sb.append(text.data() + start, end - start);
        });
    return sb;
}

} // namespace unciv::models::translations
