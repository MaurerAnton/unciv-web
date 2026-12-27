#include "unciv/screenreader/SpokenText.hpp"

#include "gdx/KotlinCompat.hpp"

#include <cmath>
#include <cstddef>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace unciv::screenreader {

namespace {

struct SpokenTextHooks {
    std::mutex mutex;
    SpokenText::TranslatorFn translator;
    SpokenText::NumberFormatterFn numberFormatter;
    SpokenText::DiacriticEmptyFn diacriticEmpty;
    SpokenText::DiacriticLookupFn diacriticLookup;
};

SpokenTextHooks& hooks() {
    static SpokenTextHooks instance;
    return instance;
}

const std::unordered_map<char32_t, std::string>& symbolNames() {
    static const std::unordered_map<char32_t, std::string> names = {
        {SpokenText::Symbols::TURN, "turns"},
        {SpokenText::Symbols::STRENGTH, "Strength"},
        {SpokenText::Symbols::RANGED_STRENGTH, "Ranged strength"},
        {SpokenText::Symbols::MOVEMENT, "Movement"},
        {SpokenText::Symbols::RANGE, "Range"},
        {SpokenText::Symbols::HEALTH, "Health"},
        {SpokenText::Symbols::PRODUCTION, "Production"},
        {SpokenText::Symbols::GOLD, "Gold"},
        {SpokenText::Symbols::FOOD, "Food"},
        {SpokenText::Symbols::SCIENCE, "Science"},
        {SpokenText::Symbols::CULTURE, "Culture"},
        {SpokenText::Symbols::HAPPINESS, "Happiness"},
        {SpokenText::Symbols::FAITH, "Faith"},
    };
    return names;
}

const std::unordered_set<char32_t>& separatorSymbols() {
    static const std::unordered_set<char32_t> seps = {
        SpokenText::Symbols::BULLET,
        SpokenText::Symbols::PIPE,
        SpokenText::Symbols::RIGHT_ARROW,
    };
    return seps;
}

const std::unordered_set<char32_t>& decorationSymbols() {
    static const std::unordered_set<char32_t> decos = {
        SpokenText::Symbols::SORT_UP_ARROW,
        SpokenText::Symbols::SORT_DOWN_ARROW,
        SpokenText::Symbols::STATUS,
        SpokenText::Symbols::STAR,
        SpokenText::Symbols::CLOCK,
        SpokenText::Symbols::PENCIL,
        U'[',
        U']',
    };
    return decos;
}

bool isAsciiHexDigit(char c) {
    return (c >= '0' && c <= '9') ||
           (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}

char32_t foldCaseSimple(char32_t cp) {
    if (cp >= U'A' && cp <= U'Z') return cp + (U'a' - U'A');
    if ((cp >= 0x00C0 && cp <= 0x00D6) || (cp >= 0x00D8 && cp <= 0x00DE)) return cp + 0x20;
    if (cp >= 0x0391 && cp <= 0x03A1) return cp + 0x20;
    if (cp >= 0x03A3 && cp <= 0x03AB) return cp + 0x20;
    if (cp >= 0x0410 && cp <= 0x042F) return cp + 0x20;
    if (cp == 0x0401) return 0x0451;
    return cp;
}

bool startsWithIgnoreCase(const std::vector<char32_t>& haystack, std::size_t startIdx,
                          const std::vector<char32_t>& needle) {
    while (startIdx < haystack.size() && SpokenText::isUnicodeSpace(haystack[startIdx])) {
        ++startIdx;
    }
    if (needle.size() > haystack.size() - startIdx) return false;
    for (std::size_t i = 0; i < needle.size(); ++i) {
        if (foldCaseSimple(haystack[startIdx + i]) != foldCaseSimple(needle[i])) {
            return false;
        }
    }
    return true;
}

bool endsWithIgnoreCase(const std::vector<char32_t>& haystack, const std::vector<char32_t>& needle) {
    std::size_t endIdx = haystack.size();
    while (endIdx > 0 && SpokenText::isUnicodeSpace(haystack[endIdx - 1])) {
        --endIdx;
    }
    if (needle.size() > endIdx) return false;
    const std::size_t offset = endIdx - needle.size();
    for (std::size_t i = 0; i < needle.size(); ++i) {
        if (foldCaseSimple(haystack[offset + i]) != foldCaseSimple(needle[i])) {
            return false;
        }
    }
    return true;
}

bool isColorMarkupAt(std::string_view text, std::size_t pos, std::size_t& endPos) {
    if (pos >= text.size() || text[pos] != '[') return false;
    const std::size_t closePos = text.find(']', pos + 1);
    if (closePos == std::string_view::npos) return false;

    const std::size_t innerLen = closePos - (pos + 1);
    if (innerLen == 0) {
        endPos = closePos + 1;
        return true;
    }
    if (text[pos + 1] == '#') {
        const std::size_t hexLen = innerLen - 1;
        if (hexLen >= 6 && hexLen <= 8) {
            bool allHex = true;
            for (std::size_t i = pos + 2; i < closePos; ++i) {
                if (!isAsciiHexDigit(text[i])) {
                    allHex = false;
                    break;
                }
            }
            if (allHex) {
                endPos = closePos + 1;
                return true;
            }
        }
        return false;
    }
    bool allUpperOrUnderscore = true;
    for (std::size_t i = pos + 1; i < closePos; ++i) {
        const char ch = text[i];
        if (!((ch >= 'A' && ch <= 'Z') || ch == '_')) {
            allUpperOrUnderscore = false;
            break;
        }
    }
    if (allUpperOrUnderscore) {
        endPos = closePos + 1;
        return true;
    }
    return false;
}

} // namespace

std::vector<char32_t> SpokenText::decodeUtf8(std::string_view text) {
    std::vector<char32_t> out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char b0 = static_cast<unsigned char>(text[i]);
        if (b0 < 0x80) {
            out.push_back(static_cast<char32_t>(b0));
            ++i;
        } else if ((b0 & 0xE0) == 0xC0 && i + 1 < text.size()) {
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1]);
            if ((b1 & 0xC0) == 0x80) {
                char32_t cp = (static_cast<char32_t>(b0 & 0x1F) << 6) |
                              static_cast<char32_t>(b1 & 0x3F);
                out.push_back(cp);
                i += 2;
            } else {
                out.push_back(static_cast<char32_t>(b0));
                ++i;
            }
        } else if ((b0 & 0xF0) == 0xE0 && i + 2 < text.size()) {
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1]);
            const unsigned char b2 = static_cast<unsigned char>(text[i + 2]);
            if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
                char32_t cp = (static_cast<char32_t>(b0 & 0x0F) << 12) |
                              (static_cast<char32_t>(b1 & 0x3F) << 6) |
                              static_cast<char32_t>(b2 & 0x3F);
                out.push_back(cp);
                i += 3;
            } else {
                out.push_back(static_cast<char32_t>(b0));
                ++i;
            }
        } else if ((b0 & 0xF8) == 0xF0 && i + 3 < text.size()) {
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1]);
            const unsigned char b2 = static_cast<unsigned char>(text[i + 2]);
            const unsigned char b3 = static_cast<unsigned char>(text[i + 3]);
            if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
                char32_t cp = (static_cast<char32_t>(b0 & 0x07) << 18) |
                              (static_cast<char32_t>(b1 & 0x3F) << 12) |
                              (static_cast<char32_t>(b2 & 0x3F) << 6) |
                              static_cast<char32_t>(b3 & 0x3F);
                out.push_back(cp);
                i += 4;
            } else {
                out.push_back(static_cast<char32_t>(b0));
                ++i;
            }
        } else {
            out.push_back(static_cast<char32_t>(b0));
            ++i;
        }
    }
    return out;
}

void SpokenText::appendUtf8(std::string& out, char32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string SpokenText::encodeUtf8(const std::vector<char32_t>& codepoints) {
    std::string out;
    out.reserve(codepoints.size());
    for (char32_t cp : codepoints) {
        appendUtf8(out, cp);
    }
    return out;
}

bool SpokenText::isPrivateUseArea(char32_t cp) {
    return (cp >= 0xE000 && cp <= 0xF8FF) ||
           (cp >= 0xF0000 && cp <= 0xFFFFD) ||
           (cp >= 0x100000 && cp <= 0x10FFFD);
}

bool SpokenText::isUnicodeSpace(char32_t cp) {
    if (cp == U' ' || (cp >= 0x09 && cp <= 0x0D)) return true;
    if (cp == 0x0085 || cp == 0x00A0 || cp == 0x1680) return true;
    if (cp >= 0x2000 && cp <= 0x200A) return true;
    return cp == 0x2028 || cp == 0x2029 || cp == 0x202F || cp == 0x205F || cp == 0x3000;
}

bool SpokenText::isUnicodeDecimalDigit(char32_t cp) {
    return (cp >= 0x0030 && cp <= 0x0039) || // ASCII 0-9
           (cp >= 0x0660 && cp <= 0x0669) || // Arabic-Indic
           (cp >= 0x06F0 && cp <= 0x06F9) || // Extended Arabic-Indic
           (cp >= 0x07C0 && cp <= 0x07C9) || // NKo
           (cp >= 0x0966 && cp <= 0x096F) || // Devanagari
           (cp >= 0x09E6 && cp <= 0x09EF) || // Bengali
           (cp >= 0x0A66 && cp <= 0x0A6F) || // Gurmukhi
           (cp >= 0x0AE6 && cp <= 0x0AEF) || // Gujarati
           (cp >= 0x0B66 && cp <= 0x0B6F) || // Oriya
           (cp >= 0x0BE6 && cp <= 0x0BEF) || // Tamil
           (cp >= 0x0C66 && cp <= 0x0C6F) || // Telugu
           (cp >= 0x0CE6 && cp <= 0x0CEF) || // Kannada
           (cp >= 0x0D66 && cp <= 0x0D6F) || // Malayalam
           (cp >= 0x0DE6 && cp <= 0x0DEF) || // Sinhala
           (cp >= 0x0E50 && cp <= 0x0E59) || // Thai
           (cp >= 0x0ED0 && cp <= 0x0ED9) || // Lao
           (cp >= 0x0F20 && cp <= 0x0F29) || // Tibetan
           (cp >= 0x1040 && cp <= 0x1049) || // Myanmar
           (cp >= 0x17E0 && cp <= 0x17E9) || // Khmer
           (cp >= 0x1810 && cp <= 0x1819) || // Mongolian
           (cp >= 0xFF10 && cp <= 0xFF19);   // Fullwidth
}

bool SpokenText::isUnicodeLetterOrDigit(char32_t cp) {
    if (isUnicodeDecimalDigit(cp)) return true;
    if ((cp >= U'A' && cp <= U'Z') || (cp >= U'a' && cp <= U'z')) return true;
    if (cp < 0x80) return false;
    if (isPrivateUseArea(cp) || isUnicodeSpace(cp)) return false;

    // Latin-1 Supplement letters
    if ((cp >= 0x00C0 && cp <= 0x00D6) || (cp >= 0x00D8 && cp <= 0x00F6) ||
        (cp >= 0x00F8 && cp <= 0x00FF)) {
        return true;
    }
    // Latin Extended, IPA, Greek, Cyrillic, Armenian, Hebrew, Arabic, Indic, SE Asian, Georgian, Hangul Jamo,
    // Ethiopic, Cherokee, UCAS, Khmer, Mongolian, Latin Extended Additional, Greek Extended
    if (cp >= 0x0100 && cp <= 0x1FFF) {
        // Exclude pure punctuation/symbol blocks in 0x02B0..0x036F? Keep modifier letters; exclude combining marks 0x0300..0x036F
        if (cp >= 0x0300 && cp <= 0x036F) return false;
        return true;
    }
    // Hiragana, Katakana, Bopomofo, Hangul Compatibility Jamo, CJK Unified Ideographs, Yi
    if ((cp >= 0x3041 && cp <= 0x3096) || (cp >= 0x30A1 && cp <= 0x30FA) ||
        (cp >= 0x3105 && cp <= 0x312F) || (cp >= 0x3131 && cp <= 0x318E) ||
        (cp >= 0x3400 && cp <= 0x4DBF) || (cp >= 0x4E00 && cp <= 0x9FFF) ||
        (cp >= 0xA000 && cp <= 0xA48C) || (cp >= 0xAC00 && cp <= 0xD7A3) ||
        (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFB00 && cp <= 0xFDFF) ||
        (cp >= 0xFE70 && cp <= 0xFEFF) ||
        (cp >= 0xFF21 && cp <= 0xFF3A) || (cp >= 0xFF41 && cp <= 0xFF5A) ||
        (cp >= 0xFF66 && cp <= 0xFFDC) ||
        (cp >= 0x20000 && cp <= 0x2FA1F)) {
        return true;
    }
    return false;
}

std::string SpokenText::trimUnicode(std::string_view text) {
    auto cps = decodeUtf8(text);
    std::size_t start = 0;
    while (start < cps.size() && isUnicodeSpace(cps[start])) ++start;
    std::size_t end = cps.size();
    while (end > start && isUnicodeSpace(cps[end - 1])) --end;
    if (start == 0 && end == cps.size()) return std::string(text);
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = start; i < end; ++i) {
        appendUtf8(out, cps[i]);
    }
    return out;
}

void SpokenText::setTranslator(TranslatorFn translator) {
    std::lock_guard<std::mutex> lock(hooks().mutex);
    hooks().translator = std::move(translator);
}

void SpokenText::clearTranslator() {
    std::lock_guard<std::mutex> lock(hooks().mutex);
    hooks().translator = nullptr;
}

void SpokenText::setNumberFormatter(NumberFormatterFn formatter) {
    std::lock_guard<std::mutex> lock(hooks().mutex);
    hooks().numberFormatter = std::move(formatter);
}

void SpokenText::clearNumberFormatter() {
    std::lock_guard<std::mutex> lock(hooks().mutex);
    hooks().numberFormatter = nullptr;
}

void SpokenText::setDiacriticSupport(DiacriticEmptyFn isEmptyFn, DiacriticLookupFn getStringForFn) {
    std::lock_guard<std::mutex> lock(hooks().mutex);
    hooks().diacriticEmpty = std::move(isEmptyFn);
    hooks().diacriticLookup = std::move(getStringForFn);
}

void SpokenText::clearDiacriticSupport() {
    std::lock_guard<std::mutex> lock(hooks().mutex);
    hooks().diacriticEmpty = nullptr;
    hooks().diacriticLookup = nullptr;
}

std::string SpokenText::defaultTranslateEnglish(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '[') {
            // Preserve explicit empty closing markup `[]` and hex color tags `[#rrggbb(aa)]`,
            // while unwrapping Unciv placeholder brackets such as `[5]` or `[Main menu]`.
            if (i + 1 < text.size() && text[i + 1] == ']') {
                out.append("[]");
                i += 2;
                continue;
            }
            if (i + 1 < text.size() && text[i + 1] == '#') {
                std::size_t markupEnd = 0;
                if (isColorMarkupAt(text, i, markupEnd)) {
                    out.append(text.data() + i, markupEnd - i);
                    i = markupEnd;
                    continue;
                }
            }
            ++i;
            continue;
        }
        const char ch = text[i];
        if (ch == ']' || ch == '{' || ch == '}') {
            ++i;
            continue;
        }
        out.push_back(ch);
        ++i;
    }
    return out;
}

std::string SpokenText::translate(const std::string& text, bool hideIcons, bool hideStats) {
    TranslatorFn fn;
    {
        std::lock_guard<std::mutex> lock(hooks().mutex);
        fn = hooks().translator;
    }
    if (fn) {
        return fn(text, hideIcons, hideStats);
    }
    return defaultTranslateEnglish(text);
}

std::string SpokenText::formatNumber(float value) {
    NumberFormatterFn fn;
    {
        std::lock_guard<std::mutex> lock(hooks().mutex);
        fn = hooks().numberFormatter;
    }
    if (fn) {
        return fn(value);
    }
    if (std::fabs(value) < 1e-6f) {
        return "0";
    }
    const float rounded = std::round(value);
    if (std::fabs(value - rounded) < 1e-5f) {
        return std::to_string(static_cast<long long>(rounded));
    }
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(3) << value;
    std::string out = oss.str();
    while (!out.empty() && out.back() == '0') out.pop_back();
    if (!out.empty() && out.back() == '.') out.pop_back();
    return out;
}

std::string SpokenText::stripColorMarkup(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        std::size_t endPos = 0;
        if (text[i] == '[' && isColorMarkupAt(text, i, endPos)) {
            i = endPos;
            continue;
        }
        out.push_back(text[i]);
        ++i;
    }
    return out;
}

std::string SpokenText::removeMarkup(const std::string& text) {
    return trimUnicode(stripColorMarkup(text));
}

bool SpokenText::hasWords(const std::string& text) {
    const std::string restored = restoreDiacritics(text);
    const auto cps = decodeUtf8(restored);
    for (char32_t cp : cps) {
        if (isUnicodeLetterOrDigit(cp)) return true;
    }
    return false;
}

std::string SpokenText::restoreDiacritics(const std::string& text) {
    DiacriticEmptyFn isEmptyFn;
    DiacriticLookupFn lookupFn;
    {
        std::lock_guard<std::mutex> lock(hooks().mutex);
        isEmptyFn = hooks().diacriticEmpty;
        lookupFn = hooks().diacriticLookup;
    }
    if (!isEmptyFn || !lookupFn || isEmptyFn()) {
        return text;
    }
    const auto cps = decodeUtf8(text);
    std::string out;
    out.reserve(text.size() * 2);
    for (char32_t cp : cps) {
        out.append(lookupFn(cp));
    }
    return out;
}

std::string SpokenText::removeRulesetIcons(std::string_view text) {
    const auto cps = decodeUtf8(text);
    std::string out;
    out.reserve(text.size());
    for (char32_t cp : cps) {
        if (!isPrivateUseArea(cp)) {
            appendUtf8(out, cp);
        }
    }
    return out;
}

std::string SpokenText::turns(const std::string& count) {
    if (count == "1") {
        return "1 " + translate("turn");
    }
    return translate("[" + count + "] turns");
}

std::string SpokenText::replaceTurnsAfterSymbol(std::string_view text) {
    const auto cps = decodeUtf8(text);
    std::string out;
    out.reserve(text.size() + 16);
    std::size_t i = 0;
    while (i < cps.size()) {
        if (cps[i] == Symbols::TURN) {
            std::size_t j = i + 1;
            while (j < cps.size() && isUnicodeSpace(cps[j])) ++j;
            const std::size_t digitsStart = j;
            while (j < cps.size() && isUnicodeDecimalDigit(cps[j])) ++j;
            if (j > digitsStart) {
                std::string count;
                for (std::size_t k = digitsStart; k < j; ++k) appendUtf8(count, cps[k]);
                out.append(turns(count));
                i = j;
                continue;
            }
        }
        appendUtf8(out, cps[i]);
        ++i;
    }
    return out;
}

std::string SpokenText::replaceTurnsBeforeSymbol(std::string_view text) {
    const auto cps = decodeUtf8(text);
    std::string out;
    out.reserve(text.size() + 16);
    std::size_t i = 0;
    while (i < cps.size()) {
        if (isUnicodeDecimalDigit(cps[i])) {
            std::size_t digitsEnd = i;
            while (digitsEnd < cps.size() && isUnicodeDecimalDigit(cps[digitsEnd])) ++digitsEnd;
            std::size_t j = digitsEnd;
            while (j < cps.size() && isUnicodeSpace(cps[j])) ++j;
            if (j < cps.size() && cps[j] == Symbols::TURN) {
                std::string count;
                for (std::size_t k = i; k < digitsEnd; ++k) appendUtf8(count, cps[k]);
                out.append(turns(count));
                i = j + 1;
                continue;
            }
            for (std::size_t k = i; k < digitsEnd; ++k) appendUtf8(out, cps[k]);
            i = digitsEnd;
            continue;
        }
        appendUtf8(out, cps[i]);
        ++i;
    }
    return out;
}

std::string SpokenText::replaceSymbols(const std::string& text) {
    const auto cps = decodeUtf8(text);
    const auto& names = symbolNames();
    const auto& seps = separatorSymbols();
    const auto& decos = decorationSymbols();

    bool hasAnySpecial = false;
    for (char32_t cp : cps) {
        if (names.count(cp) > 0 || seps.count(cp) > 0 || decos.count(cp) > 0) {
            hasAnySpecial = true;
            break;
        }
    }
    if (!hasAnySpecial) {
        return text;
    }

    std::vector<char32_t> resultCps;
    resultCps.reserve(cps.size() + 20);

    for (std::size_t i = 0; i < cps.size(); ++i) {
        const char32_t cp = cps[i];
        if (seps.count(cp) > 0) {
            resultCps.push_back(U',');
            resultCps.push_back(U' ');
            continue;
        }
        if (decos.count(cp) > 0) {
            resultCps.push_back(U' ');
            continue;
        }
        auto it = names.find(cp);
        if (it == names.end()) {
            resultCps.push_back(cp);
            continue;
        }
        const std::string translatedName = translate(it->second, /*hideIcons=*/true, /*hideStats=*/true);
        const auto nameCps = decodeUtf8(translatedName);
        // Translating "Gold" already puts the symbol before the word, so don't say it twice.
        if (startsWithIgnoreCase(cps, i + 1, nameCps) || endsWithIgnoreCase(resultCps, nameCps)) {
            resultCps.push_back(U' ');
        } else {
            resultCps.push_back(U' ');
            resultCps.insert(resultCps.end(), nameCps.begin(), nameCps.end());
            resultCps.push_back(U' ');
        }
    }
    return encodeUtf8(resultCps);
}

std::string SpokenText::collapseWhitespace(std::string_view text) {
    const auto cps = decodeUtf8(text);
    std::string out;
    out.reserve(text.size());
    bool inSpace = false;
    for (char32_t cp : cps) {
        if (isUnicodeSpace(cp)) {
            if (!inSpace) {
                out.push_back(' ');
                inSpace = true;
            }
        } else {
            inSpace = false;
            appendUtf8(out, cp);
        }
    }
    return out;
}

std::string SpokenText::removeSpaceBeforePunctuation(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == ' ' && i + 1 < text.size() &&
            (text[i + 1] == ',' || text[i + 1] == '.' || text[i + 1] == ')')) {
            continue;
        }
        out.push_back(text[i]);
    }
    return out;
}

std::string SpokenText::collapseRepeatedPunctuation(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const char ch = text[i];
        out.push_back(ch);
        if (ch == ',' || ch == '.' || ch == ':' || ch == ';' || ch == '!' || ch == '?') {
            std::size_t j = i + 1;
            while (j < text.size()) {
                if (text[j] == ',' || text[j] == '.') {
                    ++j;
                } else if (text[j] == ' ' && j + 1 < text.size() &&
                           (text[j + 1] == ',' || text[j + 1] == '.')) {
                    j += 2;
                } else {
                    break;
                }
            }
            i = j;
        } else {
            ++i;
        }
    }
    return out;
}

std::string SpokenText::clean(const std::string& text) {
    std::string result = removeRulesetIcons(restoreDiacritics(stripColorMarkup(text)));
    result = replaceTurnsAfterSymbol(result);
    result = replaceTurnsBeforeSymbol(result);
    result = gdx::str::replaceAll(result, "\xC2\xB1" "0", "0");
    result = replaceSymbols(result);
    result = collapseWhitespace(result);
    result = gdx::str::replaceAll(result, "( ", "(");
    result = removeSpaceBeforePunctuation(result);
    result = collapseRepeatedPunctuation(result);
    return trimUnicode(result);
}

} // namespace unciv::screenreader
