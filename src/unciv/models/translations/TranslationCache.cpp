#include "unciv/models/translations/TranslationCache.hpp"

#include "unciv/models/translations/Translations.hpp"
#include "unciv/utils/Randomness.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <mutex>
#include <sstream>
#include <system_error>
#include <vector>

namespace unciv::models::translations {

namespace {

// Encodes one Unicode codepoint to UTF-8.
void appendUtf8Codepoint(std::string& out, char32_t cp) {
    if (cp <= 0x7FU) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | ((cp >> 6) & 0x1FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | ((cp >> 12) & 0x0FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0x10FFFFU) {
        out.push_back(static_cast<char>(0xF0U | ((cp >> 18) & 0x07U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
}

std::string encodeUtf8Codepoint(char32_t cp) {
    std::string out;
    appendUtf8Codepoint(out, cp);
    return out;
}

// Decodes one UTF-8 codepoint at `pos` without advancing `pos`, returning byte length in `byteLen`.
char32_t peekUtf8Codepoint(std::string_view text, std::size_t pos, std::size_t& byteLen) noexcept {
    if (pos >= text.size()) {
        byteLen = 0;
        return 0;
    }
    const unsigned char b0 = static_cast<unsigned char>(text[pos]);
    if (b0 < 0x80U) {
        byteLen = 1;
        return static_cast<char32_t>(b0);
    }
    if ((b0 & 0xE0U) == 0xC0U && pos + 1 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        if ((b1 & 0xC0U) == 0x80U) {
            byteLen = 2;
            return ((static_cast<char32_t>(b0 & 0x1FU) << 6) | static_cast<char32_t>(b1 & 0x3FU));
        }
    } else if ((b0 & 0xF0U) == 0xE0U && pos + 2 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U) {
            byteLen = 3;
            return ((static_cast<char32_t>(b0 & 0x0FU) << 12) |
                    (static_cast<char32_t>(b1 & 0x3FU) << 6) |
                    static_cast<char32_t>(b2 & 0x3FU));
        }
    } else if ((b0 & 0xF8U) == 0xF0U && pos + 3 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        const unsigned char b3 = static_cast<unsigned char>(text[pos + 3]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U && (b3 & 0xC0U) == 0x80U) {
            byteLen = 4;
            return ((static_cast<char32_t>(b0 & 0x07U) << 18) |
                    (static_cast<char32_t>(b1 & 0x3FU) << 12) |
                    (static_cast<char32_t>(b2 & 0x3FU) << 6) |
                    static_cast<char32_t>(b3 & 0x3FU));
        }
    }
    byteLen = 1;
    return static_cast<char32_t>(b0);
}

bool isAsciiWordChar(char c) noexcept {
    const unsigned char u = static_cast<unsigned char>(c);
    return (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9') || u == '_';
}

// Returns digit value 0..9 if codepoint is ASCII '0'..'9' or in [zeroDigit, zeroDigit + 9], else -1.
int decodeLocaleOrAsciiDigit(char32_t cp, char32_t zeroDigit) noexcept {
    if (cp >= U'0' && cp <= U'9') {
        return static_cast<int>(cp - U'0');
    }
    if (zeroDigit != U'0' && cp >= zeroDigit && cp <= zeroDigit + 9) {
        return static_cast<int>(cp - zeroDigit);
    }
    return -1;
}

bool matchesAt(std::string_view text, std::size_t pos, std::string_view needle) noexcept {
    if (needle.empty()) return true;
    return pos + needle.size() <= text.size() &&
           text.substr(pos, needle.size()) == needle;
}

// Mirrors java.util.regex.Pattern.quote(String).
void appendPatternQuoted(std::string& sb, std::string_view str) {
    if (str.empty()) return;
    sb.append("\\Q");
    std::size_t pos = 0;
    while (pos < str.size()) {
        const std::size_t endSeq = str.find("\\E", pos);
        if (endSeq == std::string_view::npos) {
            sb.append(str.substr(pos));
            break;
        }
        sb.append(str.substr(pos, endSeq - pos));
        sb.append("\\E\\\\E\\Q");
        pos = endSeq + 2;
    }
    sb.append("\\E");
}

void appendPatternOptional(std::string& sb, std::string_view str) {
    if (str.empty()) return;
    // Count UTF-8 codepoints to mirror Kotlin `str.length == 1`.
    std::size_t firstLen = 0;
    (void)peekUtf8Codepoint(str, 0, firstLen);
    if (firstLen == str.size()) {
        appendPatternQuoted(sb, str);
        sb.push_back('?');
    } else {
        sb.append("(?:");
        appendPatternQuoted(sb, str);
        sb.append(")?");
    }
}

// --- Bracket / conditional / placeholder helpers mirroring TranslationExtensions.kt ---
// Kept internal to avoid circular header/link dependencies with TranslationExtensions.

char closerOfBracket(char c) noexcept {
    switch (c) {
        case '[': return ']';
        case '<': return '>';
        case '{': return '}';
        default: return '\0';
    }
}

int findMatchingAnyKind(std::string_view text, std::size_t openPos) {
    std::vector<char> stack;
    stack.reserve(8);
    for (std::size_t pos = openPos; pos < text.size(); ++pos) {
        const char c = text[pos];
        const char closer = closerOfBracket(c);
        if (closer != '\0') {
            stack.push_back(closer);
        } else if (c == ']' || c == '>' || c == '}') {
            for (std::size_t i = stack.size(); i > 0; --i) {
                if (stack[i - 1] == c) {
                    stack.resize(i - 1);
                    if (stack.empty()) return static_cast<int>(pos);
                    break;
                }
            }
        }
    }
    return -1;
}

int findNextTopLevel(std::string_view text, std::size_t from, char open) {
    std::size_t pos = from;
    while (pos < text.size()) {
        const char c = text[pos];
        if (c == open) return static_cast<int>(pos);
        if (closerOfBracket(c) != '\0') {
            const int end = findMatchingAnyKind(text, pos);
            if (end >= 0) pos = static_cast<std::size_t>(end);
        }
        ++pos;
    }
    return -1;
}

template <typename EmitInside, typename EmitOutside>
void parsePairs(std::string_view text,
                char open,
                char close,
                int firstPos,
                bool supportNesting,
                EmitInside&& emitInside,
                EmitOutside&& emitOutside) {
    std::size_t pos = 0;
    int openPos = 0;
    if (firstPos != std::numeric_limits<int>::min()) {
        openPos = firstPos;
    } else if (supportNesting) {
        openPos = findNextTopLevel(text, 0, open);
    } else {
        const std::size_t found = text.find(open);
        openPos = (found == std::string_view::npos) ? -1 : static_cast<int>(found);
    }

    while (openPos >= 0) {
        const std::size_t openIdx = static_cast<std::size_t>(openPos);
        int closePos = -1;
        if (supportNesting) {
            closePos = findMatchingAnyKind(text, openIdx);
        } else {
            const std::size_t found = text.find(close, openIdx + 1);
            closePos = (found == std::string_view::npos) ? -1 : static_cast<int>(found);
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
            openPos = (found == std::string_view::npos) ? -1 : static_cast<int>(found);
        }
    }
    emitOutside(pos, text.size());
}

void appendTrimming(std::string& sb, std::string_view input, std::size_t start, std::size_t end) {
    if (start >= end || start >= input.size()) return;
    if (start > 0) {
        while (start < end && input[start] == ' ') ++start;
    }
    sb.append(input.data() + start, end - start);
}

bool isUnicodeWhitespaceCp(char32_t cp) noexcept {
    if (cp <= 0x20U) {
        return cp == 0x09U || cp == 0x0AU || cp == 0x0BU || cp == 0x0CU || cp == 0x0DU ||
               cp == 0x1CU || cp == 0x1DU || cp == 0x1EU || cp == 0x1FU || cp == 0x20U;
    }
    if (cp == 0x85U || cp == 0xA0U || cp == 0x1680U || cp == 0x2028U || cp == 0x2029U ||
        cp == 0x202FU || cp == 0x205FU || cp == 0x3000U) {
        return true;
    }
    return cp >= 0x2000U && cp <= 0x200AU;
}

void trimEndUnicode(std::string& s) {
    std::size_t end = s.size();
    while (end > 0) {
        std::size_t charStart = end - 1;
        while (charStart > 0 && (static_cast<unsigned char>(s[charStart]) & 0xC0U) == 0x80U) {
            --charStart;
        }
        std::size_t byteLen = 0;
        const char32_t cp = peekUtf8Codepoint(s, charStart, byteLen);
        if (!isUnicodeWhitespaceCp(cp)) break;
        end = charStart;
    }
    s.resize(end);
}

std::string removeConditionalsInternal(std::string_view text) {
    const int firstPos = findNextTopLevel(text, 0, '<');
    if (firstPos < 0) return std::string(text);
    std::string sb;
    sb.reserve(text.size());
    parsePairs(
        text, '<', '>', firstPos, true,
        [](std::size_t, std::size_t) {},
        [&](std::size_t start, std::size_t end) { appendTrimming(sb, text, start, end); });
    trimEndUnicode(sb);
    return sb;
}

std::string getPlaceholderTextInternal(std::string_view text) {
    std::string stringToParse = removeConditionalsInternal(text);
    if (stringToParse.find('[') == std::string::npos) return stringToParse;
    std::string key;
    key.reserve(stringToParse.size());
    parsePairs(
        stringToParse, '[', ']', std::numeric_limits<int>::min(), true,
        [&](std::size_t, std::size_t) { key.append("[]"); },
        [&](std::size_t start, std::size_t end) {
            key.append(stringToParse.data() + start, end - start);
        });
    return key;
}

std::vector<std::string> getModifierTextsInternal(std::string_view text) {
    std::vector<std::string> result;
    parsePairs(
        text, '<', '>', std::numeric_limits<int>::min(), true,
        [&](std::size_t start, std::size_t end) {
            result.emplace_back(text.substr(start, end - start));
        },
        [](std::size_t, std::size_t) {});
    return result;
}

// Java-compatible 32-bit String hashCode and AbstractSet hashCode (order-independent sum).
std::int32_t javaStringHashCode(std::string_view s) noexcept {
    std::uint32_t h = 0;
    for (unsigned char c : s) {
        h = h * 31U + static_cast<std::uint32_t>(c);
    }
    return static_cast<std::int32_t>(h);
}

std::int32_t javaSetHashCode(const gdx::OrderedSet<std::string>& set) noexcept {
    std::uint32_t sum = 0;
    for (const std::string& item : set) {
        sum += static_cast<std::uint32_t>(javaStringHashCode(item));
    }
    return static_cast<std::int32_t>(sum);
}

} // namespace

// --- Shared global state for TranslationCache ---

struct TranslationCache::CacheState {
    std::mutex mutex;
    std::string fallbackLanguage = std::string(Translations::ENGLISH);
    TranslationCache::LanguageProvider languageProvider;
    TranslationCache::TranslationsProvider translationsProvider;
    TranslationCache::ActiveGameModsProvider activeGameModsProvider;
    std::shared_ptr<const TranslationCache::LanguageCache> langData;
    std::shared_ptr<const TranslationCache::ActiveModsCache> modsCache;
};

TranslationCache::CacheState& TranslationCache::cacheState() {
    static auto* state = new CacheState();
    return *state;
}

const Translations& TranslationCache::resolveTranslations() {
    TranslationsProvider provider;
    {
        auto& st = cacheState();
        std::lock_guard<std::mutex> lock(st.mutex);
        provider = st.translationsProvider;
    }
    if (provider) {
        if (const Translations* ptr = provider()) {
            return *ptr;
        }
    }
    return Translations::current();
}

TranslationCache::ActiveGameModsSnapshot TranslationCache::resolveActiveGameMods() {
    ActiveGameModsProvider provider;
    {
        auto& st = cacheState();
        std::lock_guard<std::mutex> lock(st.mutex);
        provider = st.activeGameModsProvider;
    }
    if (provider) {
        return provider();
    }
    return ActiveGameModsSnapshot{};
}

//region DecimalFormatSymbols

std::string DecimalFormatSymbols::zeroDigitUtf8() const {
    return encodeUtf8Codepoint(zeroDigit);
}

std::string DecimalFormatSymbols::decimalSeparatorUtf8() const {
    return encodeUtf8Codepoint(decimalSeparator);
}

std::string DecimalFormatSymbols::groupingSeparatorUtf8() const {
    return encodeUtf8Codepoint(groupingSeparator);
}

std::string DecimalFormatSymbols::minusSignUtf8() const {
    return encodeUtf8Codepoint(minusSign);
}

DecimalFormatSymbols DecimalFormatSymbols::getInstance(const metadata::Locale& locale) {
    DecimalFormatSymbols sym;
    const std::string lang = gdx::str::toLower(locale.language);
    const std::string country = gdx::str::toUpper(locale.country);

    // Zero digit (CLDR / Java 21 NumberFormat defaults)
    if (lang == "bn") {
        sym.zeroDigit = U'\u09E6'; // Bengali digits ০-৯
    } else if (lang == "fa") {
        sym.zeroDigit = U'\u06F0'; // Extended Arabic-Indic digits ۰-۹
    } else if (lang == "ar") {
        sym.zeroDigit = U'\u0660'; // Arabic-Indic digits ٠-٩
    } else {
        sym.zeroDigit = U'0';
    }

    // Decimal and grouping separators (CLDR / Java 21)
    if (lang == "fa" || lang == "ar") {
        sym.decimalSeparator = U'\u066B';
        sym.groupingSeparator = U'\u066C';
    } else if (lang == "fr") {
        sym.decimalSeparator = U',';
        sym.groupingSeparator = U'\u202F'; // Narrow no-break space
    } else if (lang == "ru" || lang == "uk" || lang == "be" || lang == "bg" ||
               lang == "cs" || lang == "sk" || lang == "fi" || lang == "sv" ||
               lang == "no" || lang == "nb" || lang == "nn" || lang == "pl" ||
               lang == "et" || lang == "lv" || lang == "lt" || lang == "af" ||
               lang == "eo" || lang == "hu" || lang == "rue" ||
               (lang == "pt" && country == "PT")) {
        sym.decimalSeparator = U',';
        sym.groupingSeparator = U'\u00A0'; // No-break space
    } else if (lang == "de" || lang == "es" || lang == "it" || lang == "nl" ||
               lang == "da" || lang == "el" || lang == "hr" || lang == "bs" ||
               lang == "sr" || lang == "ro" || lang == "tr" || lang == "vi" ||
               lang == "ca" || lang == "gl" || lang == "id" || lang == "in" ||
               lang == "pt") {
        sym.decimalSeparator = U',';
        sym.groupingSeparator = U'.';
    } else {
        sym.decimalSeparator = U'.';
        sym.groupingSeparator = U',';
    }

    // Minus sign (CLDR / Java 21 uses Unicode U+2212 for Finnish, Swedish, Lithuanian, Norwegian Nynorsk)
    if (lang == "fi" || lang == "sv" || lang == "lt" || lang == "nn") {
        sym.minusSign = U'\u2212';
    } else {
        sym.minusSign = U'-';
    }

    return sym;
}

//endregion

//region DecimalFormat

DecimalFormat::DecimalFormat(std::string_view pattern, DecimalFormatSymbols symbols)
    : decimalFormatSymbols(std::move(symbols)) {
    negativePrefix = decimalFormatSymbols.minusSignUtf8();
    applyPattern(pattern);
}

DecimalFormat DecimalFormat::getInstance(const metadata::Locale& locale) {
    return DecimalFormat("#,##0.###", DecimalFormatSymbols::getInstance(locale));
}

DecimalFormat DecimalFormat::fallback(const metadata::Locale& locale) {
    return DecimalFormat("#,##0.###", DecimalFormatSymbols::getInstance(locale));
}

void DecimalFormat::applyPattern(std::string_view pattern) {
    const std::size_t firstNum = pattern.find_first_of("0#,.");
    if (firstNum == std::string_view::npos) return;
    const std::size_t lastNum = pattern.find_last_of("0#,.");

    positivePrefix = std::string(pattern.substr(0, firstNum));
    positiveSuffix = std::string(pattern.substr(lastNum + 1));
    negativePrefix = decimalFormatSymbols.minusSignUtf8() + positivePrefix;
    negativeSuffix = positiveSuffix;

    if (positiveSuffix.find('%') != std::string::npos ||
        positivePrefix.find('%') != std::string::npos) {
        multiplier = 100;
    } else {
        multiplier = 1;
    }

    const std::string_view body = pattern.substr(firstNum, lastNum - firstNum + 1);
    const std::size_t dotPos = body.find('.');
    const std::string_view intTemplate =
        (dotPos == std::string_view::npos) ? body : body.substr(0, dotPos);
    const std::string_view fracTemplate =
        (dotPos == std::string_view::npos) ? std::string_view() : body.substr(dotPos + 1);

    const std::size_t commaPos = intTemplate.rfind(',');
    isGroupingUsed = (commaPos != std::string_view::npos);
    if (isGroupingUsed) {
        groupingSize = static_cast<int>(intTemplate.size() - commaPos - 1);
    }

    int minInt = 0;
    for (char c : intTemplate) {
        if (c == '0') ++minInt;
    }
    minimumIntegerDigits = std::max(0, minInt);

    int minFrac = 0;
    int maxFrac = 0;
    for (char c : fracTemplate) {
        if (c == '0') {
            ++minFrac;
            ++maxFrac;
        } else if (c == '#') {
            ++maxFrac;
        }
    }
    minimumFractionDigits = minFrac;
    maximumFractionDigits = maxFrac;
}

std::string DecimalFormat::localizeDigits(std::string_view asciiDigits) const {
    if (decimalFormatSymbols.zeroDigit == U'0') {
        return std::string(asciiDigits);
    }
    std::string out;
    out.reserve(asciiDigits.size() * 3);
    for (char c : asciiDigits) {
        if (c >= '0' && c <= '9') {
            appendUtf8Codepoint(out, decimalFormatSymbols.zeroDigit + static_cast<char32_t>(c - '0'));
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string DecimalFormat::formatUnsignedIntegerDigits(std::string_view asciiIntDigits,
                                                       std::string_view asciiFracDigits,
                                                       bool negative) const {
    std::string intPart(asciiIntDigits);
    if (minimumIntegerDigits > 0 &&
        intPart.size() < static_cast<std::size_t>(minimumIntegerDigits)) {
        intPart.insert(0, static_cast<std::size_t>(minimumIntegerDigits) - intPart.size(), '0');
    }

    const std::string groupSep = decimalFormatSymbols.groupingSeparatorUtf8();
    std::string groupedInt;
    if (isGroupingUsed && groupingSize > 0 && static_cast<int>(intPart.size()) > groupingSize) {
        const std::size_t len = intPart.size();
        groupedInt.reserve(len * 3 + (len / static_cast<std::size_t>(groupingSize)) * groupSep.size());
        for (std::size_t i = 0; i < len; ++i) {
            if (i > 0 && ((len - i) % static_cast<std::size_t>(groupingSize)) == 0) {
                groupedInt.append(groupSep);
            }
            const char c = intPart[i];
            if (decimalFormatSymbols.zeroDigit == U'0') {
                groupedInt.push_back(c);
            } else {
                appendUtf8Codepoint(groupedInt,
                                    decimalFormatSymbols.zeroDigit + static_cast<char32_t>(c - '0'));
            }
        }
    } else {
        groupedInt = localizeDigits(intPart);
    }

    std::string out;
    out += negative ? negativePrefix : positivePrefix;
    out += groupedInt;
    if (!asciiFracDigits.empty()) {
        out += decimalFormatSymbols.decimalSeparatorUtf8();
        out += localizeDigits(asciiFracDigits);
    }
    out += negative ? negativeSuffix : positiveSuffix;
    return out;
}

std::string DecimalFormat::format(std::int64_t value) const {
    if (multiplier != 1) {
        return format(static_cast<double>(value));
    }
    const bool negative = value < 0;
    const std::uint64_t absVal =
        negative ? (static_cast<std::uint64_t>(-(value + 1)) + 1ULL)
                 : static_cast<std::uint64_t>(value);
    const std::string intDigits = std::to_string(absVal);
    std::string fracDigits;
    if (minimumFractionDigits > 0) {
        fracDigits.assign(static_cast<std::size_t>(minimumFractionDigits), '0');
    }
    return formatUnsignedIntegerDigits(intDigits, fracDigits, negative);
}

std::string DecimalFormat::format(std::uint64_t value) const {
    if (multiplier != 1) {
        return format(static_cast<double>(value));
    }
    const std::string intDigits = std::to_string(value);
    std::string fracDigits;
    if (minimumFractionDigits > 0) {
        fracDigits.assign(static_cast<std::size_t>(minimumFractionDigits), '0');
    }
    return formatUnsignedIntegerDigits(intDigits, fracDigits, false);
}

std::string DecimalFormat::format(double value) const {
    if (std::isnan(value)) return decimalFormatSymbols.nan;
    if (std::isinf(value)) {
        const bool neg = std::signbit(value);
        return (neg ? negativePrefix : positivePrefix) + decimalFormatSymbols.infinity +
               (neg ? negativeSuffix : positiveSuffix);
    }

    const double scaled = value * static_cast<double>(multiplier);
    const bool negative = std::signbit(scaled);
    const double absVal = std::fabs(scaled);

    const int maxFrac = std::max(0, maximumFractionDigits);
    const int minFrac = std::clamp(minimumFractionDigits, 0, maxFrac);

    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(maxFrac) << absVal;
    const std::string raw = oss.str();

    std::string intPart = raw;
    std::string fracPart;
    if (const std::size_t dotPos = raw.find('.'); dotPos != std::string::npos) {
        intPart = raw.substr(0, dotPos);
        fracPart = raw.substr(dotPos + 1);
    }

    // Trim trailing zeroes down to minimumFractionDigits.
    while (static_cast<int>(fracPart.size()) > minFrac && !fracPart.empty() &&
           fracPart.back() == '0') {
        fracPart.pop_back();
    }

    return formatUnsignedIntegerDigits(intPart, fracPart, negative);
}

std::string DecimalFormat::format(const ParsedNumber& value) const {
    if (value.isInteger) {
        return format(value.longValue);
    }
    return format(value.doubleValue);
}

std::optional<ParsedNumber> DecimalFormat::parse(std::string_view text, ParsePosition& pos) const {
    if (pos.index < 0 || static_cast<std::size_t>(pos.index) >= text.size()) {
        pos.errorIndex = pos.index;
        return std::nullopt;
    }

    const std::string groupSep = decimalFormatSymbols.groupingSeparatorUtf8();
    const std::string decSep = decimalFormatSymbols.decimalSeparatorUtf8();
    const char32_t zeroDigit = decimalFormatSymbols.zeroDigit;

    auto tryParseWithSign = [&](bool negative) -> std::optional<std::pair<ParsedNumber, std::size_t>> {
        std::size_t cur = static_cast<std::size_t>(pos.index);
        const std::string& prefix = negative ? negativePrefix : positivePrefix;
        const std::string& suffix = negative ? negativeSuffix : positiveSuffix;

        if (!matchesAt(text, cur, prefix)) return std::nullopt;
        cur += prefix.size();

        std::string asciiIntDigits;
        std::string asciiFracDigits;
        bool hasDigits = false;

        // Parse integer digits (allowing grouping separators between digits when enabled).
        while (cur < text.size()) {
            std::size_t byteLen = 0;
            const char32_t cp = peekUtf8Codepoint(text, cur, byteLen);
            const int digit = decodeLocaleOrAsciiDigit(cp, zeroDigit);
            if (digit >= 0) {
                asciiIntDigits.push_back(static_cast<char>('0' + digit));
                hasDigits = true;
                cur += byteLen;
                continue;
            }
            if (isGroupingUsed && !groupSep.empty() && hasDigits && matchesAt(text, cur, groupSep)) {
                // Only consume groupingSeparator if another digit follows it.
                const std::size_t afterSep = cur + groupSep.size();
                if (afterSep < text.size()) {
                    std::size_t nextLen = 0;
                    const char32_t nextCp = peekUtf8Codepoint(text, afterSep, nextLen);
                    if (decodeLocaleOrAsciiDigit(nextCp, zeroDigit) >= 0) {
                        cur = afterSep;
                        continue;
                    }
                }
            }
            break;
        }

        // Parse fractional digits if not integer-only.
        bool sawDecimal = false;
        if (!isParseIntegerOnly && !decSep.empty() && matchesAt(text, cur, decSep)) {
            sawDecimal = true;
            cur += decSep.size();
            while (cur < text.size()) {
                std::size_t byteLen = 0;
                const char32_t cp = peekUtf8Codepoint(text, cur, byteLen);
                const int digit = decodeLocaleOrAsciiDigit(cp, zeroDigit);
                if (digit < 0) break;
                asciiFracDigits.push_back(static_cast<char>('0' + digit));
                hasDigits = true;
                cur += byteLen;
            }
        }

        if (!hasDigits) return std::nullopt;

        if (!matchesAt(text, cur, suffix)) return std::nullopt;
        cur += suffix.size();

        const bool fracAllZero = std::all_of(asciiFracDigits.begin(), asciiFracDigits.end(),
                                             [](char c) { return c == '0'; });
        const bool intAllZero = std::all_of(asciiIntDigits.begin(), asciiIntDigits.end(),
                                            [](char c) { return c == '0'; });

        if (multiplier == 1 && fracAllZero && !(negative && intAllZero)) {
            std::string intStr = (negative ? "-" : "") +
                                 (asciiIntDigits.empty() ? std::string("0") : asciiIntDigits);
            std::int64_t longVal = 0;
            const auto [ptr, ec] =
                std::from_chars(intStr.data(), intStr.data() + intStr.size(), longVal);
            if (ec == std::errc{} && ptr == intStr.data() + intStr.size()) {
                return std::make_pair(ParsedNumber::fromLong(longVal), cur);
            }
        }

        std::string numStr;
        if (negative) numStr.push_back('-');
        numStr += asciiIntDigits.empty() ? "0" : asciiIntDigits;
        if (sawDecimal && !asciiFracDigits.empty()) {
            numStr.push_back('.');
            numStr += asciiFracDigits;
        }
        // Parse with classic C locale so '.' is always the decimal point regardless of host LC_NUMERIC.
        std::istringstream iss(numStr);
        iss.imbue(std::locale::classic());
        double dval = 0.0;
        if (!(iss >> dval) || !iss.eof()) return std::nullopt;
        if (multiplier != 1) {
            dval /= static_cast<double>(multiplier);
        }
        if (negative && dval == 0.0) {
            dval = -0.0;
        }
        return std::make_pair(ParsedNumber::fromDouble(dval), cur);
    };

    // Match negative first when negativePrefix is non-empty and longer/equal to positivePrefix
    // (standard case: positivePrefix == "", negativePrefix == "-").
    const bool tryNegativeFirst =
        !negativePrefix.empty() && negativePrefix.size() >= positivePrefix.size();

    if (tryNegativeFirst) {
        if (auto res = tryParseWithSign(true)) {
            pos.index = static_cast<int>(res->second);
            return res->first;
        }
        if (auto res = tryParseWithSign(false)) {
            pos.index = static_cast<int>(res->second);
            return res->first;
        }
    } else {
        if (auto res = tryParseWithSign(false)) {
            pos.index = static_cast<int>(res->second);
            return res->first;
        }
        if (auto res = tryParseWithSign(true)) {
            pos.index = static_cast<int>(res->second);
            return res->first;
        }
    }

    pos.errorIndex = pos.index;
    return std::nullopt;
}

std::optional<ParsedNumber> DecimalFormat::parse(std::string_view text) const {
    ParsePosition pos(0);
    return parse(text, pos);
}

//endregion

//region TranslationCache::ActiveModsCache

TranslationCache::ActiveModsCache::ActiveModsCache(gdx::OrderedSet<std::string> mods,
                                                   std::int32_t hash)
    : activeMods(std::move(mods)), cachedHash_(hash) {}

bool TranslationCache::ActiveModsCache::isValid() const {
    const ActiveGameModsSnapshot snapshot = TranslationCache::resolveActiveGameMods();
    const Translations& tr = TranslationCache::resolveTranslations();
    return cachedHash_ == getCurrentHash(snapshot, tr.translationActiveMods);
}

std::shared_ptr<TranslationCache::ActiveModsCache> TranslationCache::ActiveModsCache::create() {
    const ActiveGameModsSnapshot snapshot = TranslationCache::resolveActiveGameMods();
    const Translations& tr = TranslationCache::resolveTranslations();
    const std::int32_t hash = getCurrentHash(snapshot, tr.translationActiveMods);
    gdx::OrderedSet<std::string> mods = getCurrentSet(snapshot, tr.translationActiveMods);
    return std::make_shared<ActiveModsCache>(std::move(mods), hash);
}

std::int32_t TranslationCache::ActiveModsCache::getCurrentHash(
    const ActiveGameModsSnapshot& snapshot,
    const gdx::OrderedSet<std::string>& fallbackMods) {
    if (snapshot.hasGameInfo) {
        return unciv::utils::hashOf(javaSetHashCode(snapshot.mods),
                                    javaStringHashCode(snapshot.baseRuleset));
    }
    return javaSetHashCode(fallbackMods);
}

gdx::OrderedSet<std::string> TranslationCache::ActiveModsCache::getCurrentSet(
    const ActiveGameModsSnapshot& snapshot,
    const gdx::OrderedSet<std::string>& fallbackMods) {
    if (!snapshot.hasGameInfo) {
        return fallbackMods;
    }
    gdx::OrderedSet<std::string> result;
    for (const std::string& mod : snapshot.mods) {
        result.add(mod);
    }
    result.add(snapshot.baseRuleset);
    return result;
}

//endregion

//region TranslationCache::LanguageCache

TranslationCache::LanguageCache::LanguageCache(std::string lang,
                                               metadata::Locale loc,
                                               bool conditionalsAfter,
                                               bool capitalize,
                                               std::string spaceEquiv,
                                               std::unordered_map<std::string, int> priorities,
                                               std::string numberPattern,
                                               DecimalFormat formatterPrototype)
    : language(std::move(lang)),
      locale(std::move(loc)),
      conditionalsAfterUnique(conditionalsAfter),
      shouldCapitalize(capitalize),
      spaceEquivalent(std::move(spaceEquiv)),
      sortPriorities(std::move(priorities)),
      numberRegexPattern(std::move(numberPattern)),
      formatterPrototype_(std::move(formatterPrototype)) {}

std::string TranslationCache::LanguageCache::format(std::int64_t value) const {
    return formatterPrototype_.format(value);
}

std::string TranslationCache::LanguageCache::format(std::uint64_t value) const {
    return formatterPrototype_.format(value);
}

std::string TranslationCache::LanguageCache::format(double value) const {
    return formatterPrototype_.format(value);
}

std::string TranslationCache::LanguageCache::format(const ParsedNumber& value) const {
    return formatterPrototype_.format(value);
}

std::optional<ParsedNumber> TranslationCache::LanguageCache::parse(std::string_view text,
                                                                   ParsePosition& pos) const {
    return formatterPrototype_.parse(text, pos);
}

std::optional<std::string> TranslationCache::LanguageCache::reformat(
    std::string_view numericString) const {
    ParsePosition pos(0);
    const auto number = formatterPrototype_.parse(numericString, pos);
    if (!number.has_value()) return std::nullopt;
    if (pos.index == static_cast<int>(numericString.size())) {
        return formatterPrototype_.format(*number);
    }
    return std::nullopt;
}

std::optional<std::pair<std::size_t, std::size_t>>
TranslationCache::LanguageCache::findNextNumber(std::string_view text, std::size_t fromPos) const {
    const char32_t zeroDigit = formatterPrototype_.decimalFormatSymbols.zeroDigit;
    const std::string& negPrefix = formatterPrototype_.negativePrefix;
    const std::string& negSuffix = formatterPrototype_.negativeSuffix;
    const std::string groupSep = formatterPrototype_.decimalFormatSymbols.groupingSeparatorUtf8();
    const bool useGrouping = formatterPrototype_.isGroupingUsed &&
                             formatterPrototype_.groupingSize > 0 &&
                             !groupSep.empty();
    const int groupSize = formatterPrototype_.groupingSize;

    // Attempts to match `$digit+ (?: groupSep $digit{groupSize} )* negSuffix? (?![A-Za-z0-9_])`
    // starting at `bodyStart` with exact regex backtracking across grouping repetitions and suffix.
    auto matchBodyFrom = [&](std::size_t bodyStart) -> std::optional<std::size_t> {
        std::size_t cur = bodyStart;
        std::size_t digitCount = 0;
        while (cur < text.size()) {
            std::size_t byteLen = 0;
            const char32_t cp = peekUtf8Codepoint(text, cur, byteLen);
            if (decodeLocaleOrAsciiDigit(cp, zeroDigit) < 0) break;
            cur += byteLen;
            ++digitCount;
        }
        if (digitCount == 0) return std::nullopt;

        // Collect all valid endpoints after 0, 1, 2, ... grouping repetitions.
        std::vector<std::size_t> groupEnds;
        groupEnds.push_back(cur);
        if (useGrouping) {
            std::size_t gCur = cur;
            while (matchesAt(text, gCur, groupSep)) {
                std::size_t probe = gCur + groupSep.size();
                int count = 0;
                while (count < groupSize && probe < text.size()) {
                    std::size_t byteLen = 0;
                    const char32_t cp = peekUtf8Codepoint(text, probe, byteLen);
                    if (decodeLocaleOrAsciiDigit(cp, zeroDigit) < 0) break;
                    probe += byteLen;
                    ++count;
                }
                if (count != groupSize) break;
                gCur = probe;
                groupEnds.push_back(gCur);
            }
        }

        // Try longest grouping match first, then backtrack down to 0 groups.
        for (std::size_t idx = groupEnds.size(); idx > 0; --idx) {
            const std::size_t gEnd = groupEnds[idx - 1];
            if (!negSuffix.empty() && matchesAt(text, gEnd, negSuffix)) {
                const std::size_t withSuffixEnd = gEnd + negSuffix.size();
                if (withSuffixEnd >= text.size() || !isAsciiWordChar(text[withSuffixEnd])) {
                    return withSuffixEnd;
                }
            }
            if (gEnd >= text.size() || !isAsciiWordChar(text[gEnd])) {
                return gEnd;
            }
        }
        return std::nullopt;
    };

    std::size_t pos = fromPos;
    while (pos < text.size()) {
        std::size_t charLen = 0;
        const char32_t cp = peekUtf8Codepoint(text, pos, charLen);
        if (charLen == 0) break;

        const bool startsWithDigit = decodeLocaleOrAsciiDigit(cp, zeroDigit) >= 0;
        const bool startsWithNegPrefix = !negPrefix.empty() && matchesAt(text, pos, negPrefix);

        if (startsWithDigit || startsWithNegPrefix) {
            // Lookbehind `(?<![A-Za-z0-9_])`.
            const bool precededByWordChar = (pos > 0 && isAsciiWordChar(text[pos - 1]));
            if (!precededByWordChar) {
                if (startsWithNegPrefix) {
                    if (auto end = matchBodyFrom(pos + negPrefix.size())) {
                        return std::make_pair(pos, *end);
                    }
                }
                if (startsWithDigit) {
                    if (auto end = matchBodyFrom(pos)) {
                        return std::make_pair(pos, *end);
                    }
                }
            }
        }

        pos += charLen;
    }

    return std::nullopt;
}

std::string TranslationCache::LanguageCache::reformatNumbersInText(std::string_view text) const {
    return replaceNumbers(text, [this](std::string_view numericString) -> std::string {
        if (auto formatted = reformat(numericString)) {
            return *formatted;
        }
        return std::string(numericString);
    });
}

TranslationCache::LanguageCache TranslationCache::LanguageCache::of(const std::string& language) {
    return of(language, TranslationCache::resolveTranslations());
}

TranslationCache::LanguageCache TranslationCache::LanguageCache::of(
    const std::string& language, const Translations& translations) {
    const metadata::Locale locale = metadata::getLocale(language);

    const std::string conditionalOrdering = translations.getConditionalOrder(language);
    const bool conditionalsAfterUnique = translations.placeConditionalsAfterUnique(language);
    const bool shouldCapitalize = translations.shouldCapitalize(language);
    const std::string spaceEquivalent = translations.getSpaceEquivalent(language);

    // Map each conditional's placeholderText to its ordinal sort priority.
    std::unordered_map<std::string, int> sortPriorities;
    const std::vector<std::string> modifiers = getModifierTextsInternal(conditionalOrdering);
    sortPriorities.reserve(modifiers.size());
    for (std::size_t index = 0; index < modifiers.size(); ++index) {
        sortPriorities[getPlaceholderTextInternal(modifiers[index])] = static_cast<int>(index);
    }

    DecimalFormat formatter = TranslationCache::getNumberFormat(locale);
    std::string numberPattern = buildNumberRegexPattern(formatter);

    return LanguageCache(language, locale, conditionalsAfterUnique, shouldCapitalize,
                         spaceEquivalent, std::move(sortPriorities), std::move(numberPattern),
                         std::move(formatter));
}

std::string TranslationCache::LanguageCache::buildNumberRegexPattern(
    const DecimalFormat& formatter) {
    const DecimalFormatSymbols& symbols = formatter.decimalFormatSymbols;
    const char32_t zero = symbols.zeroDigit;
    // ASCII plus the locale's own digits, NOT \p{Nd}, because that would re-format e.g. fullwidth "２".
    const std::string digit =
        (zero == U'0')
            ? std::string("[0-9]")
            : ("[0-9" + encodeUtf8Codepoint(zero) + "-" + encodeUtf8Codepoint(zero + 9) + "]");

    std::string pattern;
    pattern.reserve(128);
    // First, a look-ahead for a (unicode) digit or negativePrefix mitigates look-behind cost.
    pattern.append("(?=");
    pattern.append(digit);
    if (!formatter.negativePrefix.empty()) {
        pattern.push_back('|');
        appendPatternQuoted(pattern, formatter.negativePrefix);
    }
    pattern.push_back(')');
    // Look-behind for "not an ASCII letter, digit, or underscore".
    pattern.append("(?<![A-Za-z0-9_])");
    // Main number pattern.
    appendPatternOptional(pattern, formatter.negativePrefix);
    pattern.append(digit);
    pattern.push_back('+');
    if (formatter.isGroupingUsed) {
        pattern.append("(?:");
        appendPatternQuoted(pattern, symbols.groupingSeparatorUtf8());
        pattern.append(digit);
        pattern.push_back('{');
        pattern.append(std::to_string(formatter.groupingSize));
        pattern.append("})*");
    }
    appendPatternOptional(pattern, formatter.negativeSuffix);
    // Ensure not followed by ASCII letter, digit, or underscore (more portable than "\b").
    pattern.append("(?![A-Za-z0-9_])");
    return pattern;
}

//endregion

//region TranslationCache static facade

const gdx::OrderedSet<std::string>& TranslationCache::activeMods() {
    auto& st = cacheState();
    std::shared_ptr<const ActiveModsCache> cache;
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        cache = st.modsCache;
    }
    if (!cache || !cache->isValid()) {
        auto newCache = ActiveModsCache::create();
        {
            std::lock_guard<std::mutex> lock(st.mutex);
            st.modsCache = newCache;
        }
        cache = std::move(newCache);
    }
    // Keep the returned reference valid on the calling thread even if the global cache rotates.
    thread_local std::shared_ptr<const ActiveModsCache> tlsModsCache;
    tlsModsCache = std::move(cache);
    return tlsModsCache->activeMods;
}

std::unordered_set<std::string> TranslationCache::activeModsSet() {
    const auto& mods = activeMods();
    std::unordered_set<std::string> out;
    out.reserve(mods.size());
    for (const std::string& mod : mods) {
        out.insert(mod);
    }
    return out;
}

std::string TranslationCache::getConfiguredLanguage() {
    auto& st = cacheState();
    LanguageProvider provider;
    std::string fallback;
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        provider = st.languageProvider;
        fallback = st.fallbackLanguage;
    }
    if (provider) {
        return provider();
    }
    return fallback;
}

const std::string& TranslationCache::language() {
    return getLangData().language;
}

std::shared_ptr<const TranslationCache::LanguageCache> TranslationCache::getLangDataShared() {
    const std::string setting = getConfiguredLanguage();
    auto& st = cacheState();
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        if (st.langData && st.langData->language == setting) {
            return st.langData;
        }
    }
    auto newData = std::make_shared<LanguageCache>(LanguageCache::of(setting));
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        st.langData = newData;
    }
    return newData;
}

const TranslationCache::LanguageCache& TranslationCache::getLangData() {
    thread_local std::shared_ptr<const LanguageCache> tlsLangData;
    tlsLangData = getLangDataShared();
    return *tlsLangData;
}

void TranslationCache::invalidateLanguage() {
    auto& st = cacheState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.langData.reset();
}

void TranslationCache::invalidateActiveMods() {
    auto& st = cacheState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.modsCache.reset();
}

DecimalFormat TranslationCache::getNumberFormatter() {
    return getLangData().getMutableFormatter();
}

DecimalFormat TranslationCache::getNumberFormatForLanguage(const std::string& language) {
    const metadata::Locale locale = metadata::getLocale(language);
    return getNumberFormat(locale);
}

DecimalFormat TranslationCache::getNumberFormat(const metadata::Locale& locale) {
    return DecimalFormat::getInstance(locale);
}

DecimalFormat TranslationCache::getFallbackDecimalFormat(const metadata::Locale& locale) {
    return DecimalFormat::fallback(locale);
}

void TranslationCache::setLanguageProvider(LanguageProvider provider) {
    auto& st = cacheState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.languageProvider = std::move(provider);
    st.langData.reset();
}

void TranslationCache::setLanguage(std::string language) {
    auto& st = cacheState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.fallbackLanguage = std::move(language);
    st.langData.reset();
}

void TranslationCache::setTranslationsProvider(TranslationsProvider provider) {
    auto& st = cacheState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.translationsProvider = std::move(provider);
    st.langData.reset();
    st.modsCache.reset();
}

void TranslationCache::setActiveGameModsProvider(ActiveGameModsProvider provider) {
    auto& st = cacheState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.activeGameModsProvider = std::move(provider);
    st.modsCache.reset();
}

void TranslationCache::resetProviders() {
    auto& st = cacheState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.fallbackLanguage = std::string(Translations::ENGLISH);
    st.languageProvider = nullptr;
    st.translationsProvider = nullptr;
    st.activeGameModsProvider = nullptr;
    st.langData.reset();
    st.modsCache.reset();
}

//endregion

} // namespace unciv::models::translations
