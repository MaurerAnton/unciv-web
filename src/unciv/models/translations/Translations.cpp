#include "unciv/models/translations/Translations.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/models/metadata/LocaleCode.hpp"
#include "unciv/models/translations/TranslationCache.hpp"
#include "unciv/models/translations/TranslationFileReader.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <exception>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::models::translations {

namespace {

// --- UTF-8 & bracket helpers mirroring TranslationExtensions.kt ---

char32_t decodeUtf8At(std::string_view s, std::size_t& pos) noexcept {
    const unsigned char b0 = static_cast<unsigned char>(s[pos]);
    if (b0 < 0x80U) {
        ++pos;
        return static_cast<char32_t>(b0);
    }
    if ((b0 & 0xE0U) == 0xC0U && pos + 1 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        if ((b1 & 0xC0U) == 0x80U) {
            pos += 2;
            return ((static_cast<char32_t>(b0 & 0x1FU) << 6) | static_cast<char32_t>(b1 & 0x3FU));
        }
    } else if ((b0 & 0xF0U) == 0xE0U && pos + 2 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(s[pos + 2]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U) {
            pos += 3;
            return ((static_cast<char32_t>(b0 & 0x0FU) << 12) |
                    (static_cast<char32_t>(b1 & 0x3FU) << 6) |
                    static_cast<char32_t>(b2 & 0x3FU));
        }
    } else if ((b0 & 0xF8U) == 0xF0U && pos + 3 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(s[pos + 2]);
        const unsigned char b3 = static_cast<unsigned char>(s[pos + 3]);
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

void trimEndUnicode(std::string& s) {
    std::size_t end = s.size();
    while (end > 0) {
        std::size_t charStart = end - 1;
        while (charStart > 0 && (static_cast<unsigned char>(s[charStart]) & 0xC0U) == 0x80U) {
            --charStart;
        }
        std::size_t probe = charStart;
        const char32_t cp = decodeUtf8At(s, probe);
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

// --- Built-in DiacriticSupport fallback mirroring DiacriticSupport.kt ---
// Used when no external UI DiacriticHooks are registered and `diacritics_support = true` is set.

enum class FallbackCharClass {
    None,
    Base,
    LeftJoiner,
    RightJoiner,
    LeftRightJoiner,
    NonBmp
};

struct FallbackDiacriticState {
    static constexpr char32_t kStartCodepoint = 0xF8FFU;
    static constexpr char32_t kMinCodepoint = 0xE000U;

    std::mutex mutex;
    char32_t nextFreeCodepoint = kStartCodepoint;
    std::unordered_map<char32_t, std::string> fakeAlphabet;
    std::unordered_map<std::string, char32_t> inverseMap;

    void reset() {
        std::lock_guard<std::mutex> lock(mutex);
        fakeAlphabet.clear();
        inverseMap.clear();
        nextFreeCodepoint = kStartCodepoint;
    }

    void freeTranslationData() {
        std::lock_guard<std::mutex> lock(mutex);
        inverseMap.clear();
    }

    char32_t getOrCreateReplacement(const std::string& joined) {
        std::lock_guard<std::mutex> lock(mutex);
        auto it = inverseMap.find(joined);
        if (it != inverseMap.end()) return it->second;
        const char32_t cp = nextFreeCodepoint;
        --nextFreeCodepoint;
        if (nextFreeCodepoint < kMinCodepoint) {
            throw std::runtime_error("DiacriticSupport has exhausted the Unicode Private Use Area");
        }
        fakeAlphabet[cp] = joined;
        inverseMap[joined] = cp;
        return cp;
    }
};

FallbackDiacriticState& fallbackDiacriticState() {
    static auto* state = new FallbackDiacriticState();
    return *state;
}

// Strips optional surrounding double quotes and trailing `# comment` matching
// DiacriticSupport's `^"?(.*?)"?(?:\s*#.*)?$` and expands `u+XXXX` codepoint tokens.
std::string parseDiacriticEntry(const std::string* rawPtr) {
    if (rawPtr == nullptr || rawPtr->empty()) return "";
    std::string_view sv = *rawPtr;
    // Strip trailing `# ...` comment if present.
    if (const std::size_t hashPos = sv.find('#'); hashPos != std::string_view::npos) {
        sv = sv.substr(0, hashPos);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
            sv.remove_suffix(1);
        }
    }
    if (sv.size() >= 2 && sv.front() == '"' && sv.back() == '"') {
        sv = sv.substr(1, sv.size() - 2);
    } else if (!sv.empty() && sv.front() == '"') {
        sv.remove_prefix(1);
    } else if (!sv.empty() && sv.back() == '"') {
        sv.remove_suffix(1);
    }

    std::vector<std::string> tokens;
    std::size_t i = 0;
    while (i < sv.size()) {
        while (i < sv.size() && sv[i] == ' ') ++i;
        const std::size_t start = i;
        while (i < sv.size() && sv[i] != ' ') ++i;
        if (i > start) {
            tokens.emplace_back(sv.substr(start, i - start));
        }
    }

    std::string out;
    for (std::size_t idx = 0; idx < tokens.size(); ++idx) {
        const std::string& token = tokens[idx];
        std::size_t probe = 0;
        if (!token.empty()) {
            (void)decodeUtf8At(token, probe);
        }
        if (probe == token.size() && !token.empty()) {
            out += token;
        } else if (gdx::str::startsWith(token, "u+", /*ignoreCase=*/true)) {
            const std::string hexPart = token.substr(2);
            std::size_t parsedLen = 0;
            const unsigned long code = std::stoul(hexPart, &parsedLen, 16);
            if (parsedLen != hexPart.size()) {
                throw std::invalid_argument("Invalid unicode codepoint in diacritic definition: \"" +
                                            token + "\"");
            }
            appendUtf8(out, static_cast<char32_t>(code));
        } else if (tokens.size() == 1) {
            out += token;
        } else {
            throw std::invalid_argument("Invalid diacritic definition: \"" + token +
                                        "\" is not a single character or unicode codepoint notation");
        }
    }
    return out;
}

bool isCombiningMarkFallback(char32_t cp) noexcept {
    // Common Unicode combining diacritical and Indic/SE-Asian combining mark blocks.
    return (cp >= 0x0300U && cp <= 0x036FU) ||
           (cp >= 0x0900U && cp <= 0x0903U) || (cp >= 0x093AU && cp <= 0x094FU) ||
           (cp >= 0x0951U && cp <= 0x0957U) || (cp >= 0x0962U && cp <= 0x0963U) ||
           (cp >= 0x0981U && cp <= 0x0983U) || cp == 0x09BCU ||
           (cp >= 0x09BEU && cp <= 0x09CDU) || cp == 0x09D7U ||
           (cp >= 0x09E2U && cp <= 0x09E3U) || cp == 0x09FEU ||
           (cp >= 0x0E31U && cp <= 0x0E3AU) || (cp >= 0x0E47U && cp <= 0x0E4EU) ||
           (cp >= 0x1AB0U && cp <= 0x1AFFU) || (cp >= 0x1DC0U && cp <= 0x1DFFU) ||
           (cp >= 0x20D0U && cp <= 0x20FFU) || (cp >= 0xFE20U && cp <= 0xFE2FU);
}

bool isLetterOrDigitFallback(char32_t cp) noexcept {
    if ((cp >= U'A' && cp <= U'Z') || (cp >= U'a' && cp <= U'z') || (cp >= U'0' && cp <= U'9')) {
        return true;
    }
    // Non-ASCII BMP letters/digits excluding punctuation/symbols/controls/PUA.
    if (cp >= 0x00C0U && cp <= 0x02FFU) return true;
    if (cp >= 0x0370U && cp <= 0x1FFFU && !isCombiningMarkFallback(cp)) return true;
    if (cp >= 0x2C00U && cp <= 0xD7FFU) return true;
    if (cp >= 0xF900U && cp <= 0xFDEEU) return true;
    return false;
}

Translations::DiacriticHooks::RemapFn createFallbackDiacriticRemapper(
    const gdx::OrderedMap<std::string, std::string>& languageTranslations) {
    const std::string enabledStr =
        parseDiacriticEntry(languageTranslations.getPtr("diacritics_support"));
    if (enabledStr != "true") {
        return nullptr;
    }

    const std::string rangeStartStr =
        parseDiacriticEntry(languageTranslations.getPtr("unicode_block_start_character"));
    const std::string rangeEndStr =
        parseDiacriticEntry(languageTranslations.getPtr("unicode_block_end_character"));
    char32_t rangeStart = 0x0021U;
    char32_t rangeEnd = 0xFFEEU;
    if (!rangeStartStr.empty() && !rangeEndStr.empty()) {
        std::size_t pos = 0;
        rangeStart = decodeUtf8At(rangeStartStr, pos);
        while (pos < rangeStartStr.size()) {
            rangeStart = std::min(rangeStart, decodeUtf8At(rangeStartStr, pos));
        }
        pos = 0;
        rangeEnd = decodeUtf8At(rangeEndStr, pos);
        while (pos < rangeEndStr.size()) {
            rangeEnd = std::max(rangeEnd, decodeUtf8At(rangeEndStr, pos));
        }
    }

    const std::string leftStr =
        parseDiacriticEntry(languageTranslations.getPtr("left_joining_diacritics"));
    const std::string rightStr =
        parseDiacriticEntry(languageTranslations.getPtr("right_joining_diacritics"));
    const std::string joinerStr =
        parseDiacriticEntry(languageTranslations.getPtr("left_and_right_joiners"));

    auto overrides = std::make_shared<std::unordered_map<char32_t, FallbackCharClass>>();
    auto addOverrides = [&](const std::string& chars, FallbackCharClass cls) {
        std::size_t pos = 0;
        while (pos < chars.size()) {
            (*overrides)[decodeUtf8At(chars, pos)] = cls;
        }
    };
    addOverrides(leftStr, FallbackCharClass::LeftJoiner);
    addOverrides(rightStr, FallbackCharClass::RightJoiner);
    addOverrides(joinerStr, FallbackCharClass::LeftRightJoiner);

    return [rangeStart, rangeEnd, overrides](const std::string& value) -> std::string {
        auto classify = [&](char32_t cp) -> FallbackCharClass {
            if (cp > 0xFFFFU) return FallbackCharClass::NonBmp;
            if (auto it = overrides->find(cp); it != overrides->end()) {
                return it->second;
            }
            if (cp < rangeStart || cp > rangeEnd) return FallbackCharClass::None;
            if (isCombiningMarkFallback(cp)) return FallbackCharClass::LeftJoiner;
            if (isLetterOrDigitFallback(cp)) return FallbackCharClass::Base;
            return FallbackCharClass::None;
        };

        std::string output;
        output.reserve(value.size());
        std::string accumulator;
        std::size_t accCodepoints = 0;
        bool accHasNonBmp = false;
        FallbackCharClass lastAccClass = FallbackCharClass::None;

        auto expectsJoin = [&]() -> bool {
            return accCodepoints > 0 &&
                   (lastAccClass == FallbackCharClass::RightJoiner ||
                    lastAccClass == FallbackCharClass::LeftRightJoiner);
        };

        auto flush = [&]() {
            if (accCodepoints == 0) return;
            if (accCodepoints == 1 && !accHasNonBmp) {
                output.append(accumulator);
            } else {
                const char32_t repl = fallbackDiacriticState().getOrCreateReplacement(accumulator);
                appendUtf8(output, repl);
            }
            accumulator.clear();
            accCodepoints = 0;
            accHasNonBmp = false;
            lastAccClass = FallbackCharClass::None;
        };

        std::size_t pos = 0;
        while (pos < value.size()) {
            const char32_t cp = decodeUtf8At(value, pos);
            const FallbackCharClass cls = classify(cp);
            switch (cls) {
                case FallbackCharClass::None:
                    flush();
                    appendUtf8(output, cp);
                    break;
                case FallbackCharClass::Base:
                case FallbackCharClass::RightJoiner:
                    if (!expectsJoin()) flush();
                    appendUtf8(accumulator, cp);
                    ++accCodepoints;
                    lastAccClass = cls;
                    break;
                case FallbackCharClass::LeftJoiner:
                case FallbackCharClass::LeftRightJoiner:
                    appendUtf8(accumulator, cp);
                    ++accCodepoints;
                    lastAccClass = cls;
                    break;
                case FallbackCharClass::NonBmp:
                    if (!expectsJoin()) flush();
                    appendUtf8(accumulator, cp);
                    ++accCodepoints;
                    accHasNonBmp = true;
                    lastAccClass = cls;
                    break;
            }
        }
        flush();
        return output;
    };
}

// --- Global hooks and current Translations singleton ---

struct TranslationsGlobalState {
    std::mutex mutex;
    Translations* currentOverride = nullptr;
    Translations::ModFoldersProvider modFoldersProvider;
    Translations::DiacriticHooks diacriticHooks;
    bool hasCustomDiacriticHooks = false;
};

TranslationsGlobalState& globalState() {
    static auto* state = new TranslationsGlobalState();
    return *state;
}

Translations& defaultCurrentTranslations() {
    static Translations instance;
    return instance;
}

} // namespace

//region Translations constructors & static registries

Translations::Translations() {
    // So even if we do not manage to load the percentages, we can still pass the language screen.
    percentCompleteOfLanguages[std::string(ENGLISH)] = CompletionPercentage::complete();
}

Translations::Translations(const Translations& other)
    : Base(other),
      percentCompleteOfLanguages(other.percentCompleteOfLanguages),
      translationActiveMods(other.translationActiveMods) {
    modsWithTranslations.reserve(other.modsWithTranslations.size());
    for (const auto& [modName, modPtr] : other.modsWithTranslations) {
        if (modPtr) {
            modsWithTranslations[modName] = std::make_shared<Translations>(*modPtr);
        }
    }
}

Translations& Translations::operator=(const Translations& other) {
    if (this == &other) return *this;
    Base::operator=(other);
    percentCompleteOfLanguages = other.percentCompleteOfLanguages;
    translationActiveMods = other.translationActiveMods;
    modsWithTranslations.clear();
    modsWithTranslations.reserve(other.modsWithTranslations.size());
    for (const auto& [modName, modPtr] : other.modsWithTranslations) {
        if (modPtr) {
            modsWithTranslations[modName] = std::make_shared<Translations>(*modPtr);
        }
    }
    return *this;
}

Translations& Translations::current() {
    auto& st = globalState();
    std::lock_guard<std::mutex> lock(st.mutex);
    if (st.currentOverride != nullptr) {
        return *st.currentOverride;
    }
    return defaultCurrentTranslations();
}

void Translations::setCurrent(Translations* instance) {
    auto& st = globalState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.currentOverride = instance;
}

void Translations::setModFoldersProvider(ModFoldersProvider provider) {
    auto& st = globalState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.modFoldersProvider = std::move(provider);
}

void Translations::setDiacriticHooks(DiacriticHooks hooks) {
    auto& st = globalState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.diacriticHooks = std::move(hooks);
    st.hasCustomDiacriticHooks = true;
}

void Translations::clearDiacriticHooks() {
    auto& st = globalState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.diacriticHooks = DiacriticHooks{};
    st.hasCustomDiacriticHooks = false;
}

//endregion

//region Lookup methods

const TranslationEntry* Translations::findInMod(const std::string& modName,
                                                const std::string& text,
                                                const std::string& language) const {
    auto modIt = modsWithTranslations.find(modName);
    if (modIt == modsWithTranslations.end() || !modIt->second) return nullptr;
    const TranslationEntry* translationEntry = modIt->second->getPtr(text);
    if (translationEntry != nullptr && translationEntry->containsKey(language)) {
        return translationEntry;
    }
    return nullptr;
}

const TranslationEntry* Translations::get(
    const std::string& text,
    const std::string& language,
    const std::unordered_set<std::string>& activeMods) const {
    for (const std::string& activeMod : activeMods) {
        if (const TranslationEntry* modEntry = findInMod(activeMod, text, language)) {
            return modEntry;
        }
    }
    return getPtr(text);
}

std::string Translations::getText(const std::string& text,
                                  const std::string& language,
                                  const std::unordered_set<std::string>& activeMods) const {
    return getText(text, language, activeMods, text);
}

std::string Translations::getText(const std::string& text,
                                  const std::string& language,
                                  const std::unordered_set<std::string>& activeMods,
                                  const std::string& defaultValue) const {
    const TranslationEntry* entry = get(text, language, activeMods);
    if (entry != nullptr) {
        if (const std::string* translated = entry->getPtr(language)) {
            return *translated;
        }
    }
    return defaultValue;
}

std::vector<std::string> Translations::getLanguages() const {
    std::unordered_set<std::string> seen;
    std::vector<std::string> result;
    for (const auto& [hashKey, entry] : *this) {
        (void)hashKey;
        for (const auto& [languageName, translation] : entry) {
            (void)translation;
            if (seen.insert(languageName).second) {
                result.push_back(languageName);
            }
        }
    }
    return result;
}

std::unordered_set<std::string> Translations::getLanguageSet() const {
    std::unordered_set<std::string> result;
    for (const auto& [hashKey, entry] : *this) {
        (void)hashKey;
        for (const auto& [languageName, translation] : entry) {
            (void)translation;
            result.insert(languageName);
        }
    }
    return result;
}

//endregion

//region Loading & population

std::vector<gdx::FileHandle> Translations::getModFolders() {
    ModFoldersProvider provider;
    {
        auto& st = globalState();
        std::lock_guard<std::mutex> lock(st.mutex);
        provider = st.modFoldersProvider;
    }
    if (provider) {
        return provider();
    }

    // Default fallback mirroring local mods directory when RulesetCache hook is not bound.
    std::vector<gdx::FileHandle> folders;
    const gdx::FileHandle modsRoot = gdx::Gdx::files().local("mods");
    if (!modsRoot.isDirectory()) return folders;
    for (const gdx::FileHandle& candidate : modsRoot.list()) {
        if (candidate.isDirectory() && !gdx::str::startsWith(candidate.name(), ".")) {
            folders.push_back(candidate);
        }
    }
    return folders;
}

void Translations::tryReadTranslationForLanguage(const std::string& language, bool noDiacritics) {
    TranslationCache::invalidateLanguage();
    const std::int64_t translationStart = gdx::currentTimeMillis();

    const std::string translationFileName = "jsons/translations/" + language + ".properties";
    const gdx::FileHandle internalFile = gdx::Gdx::files().internal(translationFileName);
    if (!internalFile.exists()) return;

    gdx::OrderedMap<std::string, std::string> languageTranslations;
    try {
        languageTranslations = TranslationFileReader::read(internalFile);
    } catch (const std::exception& ex) {
        unciv::utils::Log::error("Exception reading translations for " + language, ex);
        return;
    }

    // Try to load translations from installed mods.
    for (const gdx::FileHandle& modFolder : getModFolders()) {
        const gdx::FileHandle modTranslationFile = modFolder.child(translationFileName);
        if (!modTranslationFile.exists()) continue;

        const std::string modName = modFolder.name();
        auto& translationsForMod = modsWithTranslations[modName];
        if (!translationsForMod) {
            translationsForMod = std::make_shared<Translations>();
        }
        try {
            translationsForMod->createTranslations(
                language, TranslationFileReader::read(modTranslationFile), noDiacritics);
        } catch (const std::exception& ex) {
            unciv::utils::Log::error("Exception reading translations for " + modName + " " + language,
                                     ex);
        }
    }

    createTranslations(language, languageTranslations, noDiacritics);

    unciv::utils::debug("Loading translation file for %s - %sms", language,
                        gdx::currentTimeMillis() - translationStart);
}

void Translations::createTranslations(
    const std::string& language,
    const gdx::OrderedMap<std::string, std::string>& languageTranslations,
    bool noDiacritics) {
    DiacriticHooks::RemapFn remapper;
    if (!noDiacritics) {
        DiacriticHooks hooks;
        bool hasCustom = false;
        {
            auto& st = globalState();
            std::lock_guard<std::mutex> lock(st.mutex);
            hooks = st.diacriticHooks;
            hasCustom = st.hasCustomDiacriticHooks;
        }
        if (hasCustom) {
            if (hooks.createRemapper) {
                remapper = hooks.createRemapper(languageTranslations);
            }
        } else {
            remapper = createFallbackDiacriticRemapper(languageTranslations);
        }
    }

    for (const auto& [key, value] : languageTranslations) {
        const std::string hashKey =
            (key.find('[') != std::string::npos && key.find('<') == std::string::npos)
                ? getPlaceholderTextInternal(key)
                : key;

        TranslationEntry* entry = getPtr(hashKey);
        if (entry == nullptr) {
            insertOrAssign(hashKey, TranslationEntry(key));
            entry = getPtr(hashKey);
        }
        (*entry)[language] = remapper ? remapper(value) : value;
    }
}

void Translations::createTranslations(
    const std::string& language,
    const std::unordered_map<std::string, std::string>& languageTranslations,
    bool noDiacritics) {
    gdx::OrderedMap<std::string, std::string> ordered;
    for (const auto& [key, value] : languageTranslations) {
        ordered.insertOrAssign(key, value);
    }
    createTranslations(language, ordered, noDiacritics);
}

void Translations::tryReadTranslationForCurrentLanguage() {
    DiacriticHooks hooks;
    bool hasCustom = false;
    {
        auto& st = globalState();
        std::lock_guard<std::mutex> lock(st.mutex);
        hooks = st.diacriticHooks;
        hasCustom = st.hasCustomDiacriticHooks;
    }

    if (hasCustom) {
        if (hooks.reset) hooks.reset();
    } else {
        fallbackDiacriticState().reset();
    }

    tryReadTranslationForLanguage(TranslationCache::getConfiguredLanguage());

    if (hasCustom) {
        if (hooks.freeTranslationData) hooks.freeTranslationData();
    } else {
        fallbackDiacriticState().freeTranslationData();
    }
}

std::vector<std::string> Translations::getLanguagesWithTranslationFile() const {
    const std::vector<std::string> languages = metadata::getSupportedLanguages();
    std::vector<std::string> result;
    result.reserve(languages.size());
    for (const std::string& lang : languages) {
        if (gdx::Gdx::files().internal("jsons/translations/" + lang + ".properties").exists()) {
            result.push_back(lang);
        }
    }
    return result;
}

void Translations::readAllLanguagesTranslation() {
    const std::int64_t translationStart = gdx::currentTimeMillis();

    for (const std::string& language : getLanguagesWithTranslationFile()) {
        tryReadTranslationForLanguage(language, /*noDiacritics=*/true);
    }

    unciv::utils::debug("Loading translation files - %sms",
                        gdx::currentTimeMillis() - translationStart);
}

void Translations::loadPercentageCompleteOfLanguages() {
    const std::int64_t startTime = gdx::currentTimeMillis();

    percentCompleteOfLanguages = TranslationFileReader::readLanguagePercentages();

    unciv::utils::debug("Loading percent complete of languages - %sms",
                        gdx::currentTimeMillis() - startTime);
}

//endregion

//region Language metadata queries

std::string Translations::getConditionalOrder(const std::string& language) const {
    return getText(std::string(conditionalOrderingKey), language, nullptr,
                   std::string(defaultConditionalOrderingString));
}

bool Translations::placeConditionalsAfterUnique(const std::string& language) const {
    return getText(std::string(conditionalPlacementKey), language, nullptr, std::string()) !=
           "before";
}

std::string Translations::getSpaceEquivalent(const std::string& language) const {
    const std::string raw = getText("\" \"", language, nullptr);
    if (raw.size() >= 2 && raw.front() == '"' && raw.back() == '"') {
        return raw.substr(1, raw.size() - 2);
    }
    return raw;
}

bool Translations::shouldCapitalize(const std::string& language) const {
    return gdx::str::equalsIgnoreCase(
        getText(std::string(shouldCapitalizeKey), language, nullptr, "true"), "true");
}

bool Translations::triggerNotificationEffectBeforeCause(const std::string& language) const {
    return gdx::str::equalsIgnoreCase(
        getText(std::string(effectBeforeCauseKey), language, nullptr, "true"), "true");
}

//endregion

//region JSON serialization

nlohmann::json Translations::toJson() const {
    nlohmann::json entriesObj = nlohmann::json::object();
    for (const auto& [hashKey, entry] : *this) {
        entriesObj[hashKey] = entry.toJson();
    }

    nlohmann::json percentagesObj = nlohmann::json::object();
    for (const auto& [lang, pct] : percentCompleteOfLanguages) {
        percentagesObj[lang] = pct.toJson();
    }

    nlohmann::json activeModsArr = nlohmann::json::array();
    for (const std::string& mod : translationActiveMods) {
        activeModsArr.push_back(mod);
    }

    nlohmann::json modsObj = nlohmann::json::object();
    for (const auto& [modName, modPtr] : modsWithTranslations) {
        if (modPtr) {
            modsObj[modName] = modPtr->toJson();
        }
    }

    nlohmann::json j = nlohmann::json::object();
    j["entries"] = std::move(entriesObj);
    j["percentCompleteOfLanguages"] = std::move(percentagesObj);
    j["translationActiveMods"] = std::move(activeModsArr);
    j["modsWithTranslations"] = std::move(modsObj);
    return j;
}

Translations Translations::fromJson(const nlohmann::json& j) {
    Translations result;
    if (!j.is_object()) return result;

    if (j.contains("entries") && j.at("entries").is_object()) {
        for (auto it = j.at("entries").begin(); it != j.at("entries").end(); ++it) {
            result.insertOrAssign(it.key(), TranslationEntry::fromJson(it.value()));
        }
    }
    if (j.contains("percentCompleteOfLanguages") &&
        j.at("percentCompleteOfLanguages").is_object()) {
        result.percentCompleteOfLanguages.clear();
        for (auto it = j.at("percentCompleteOfLanguages").begin();
             it != j.at("percentCompleteOfLanguages").end(); ++it) {
            result.percentCompleteOfLanguages[it.key()] =
                CompletionPercentage::fromJson(it.value());
        }
    }
    if (j.contains("translationActiveMods") && j.at("translationActiveMods").is_array()) {
        result.translationActiveMods.clear();
        for (const auto& item : j.at("translationActiveMods")) {
            if (item.is_string()) {
                result.translationActiveMods.add(item.get<std::string>());
            }
        }
    }
    if (j.contains("modsWithTranslations") && j.at("modsWithTranslations").is_object()) {
        result.modsWithTranslations.clear();
        for (auto it = j.at("modsWithTranslations").begin();
             it != j.at("modsWithTranslations").end(); ++it) {
            result.modsWithTranslations[it.key()] =
                std::make_shared<Translations>(Translations::fromJson(it.value()));
        }
    }
    return result;
}

void to_json(nlohmann::json& j, const Translations& translations) {
    j = translations.toJson();
}

void from_json(const nlohmann::json& j, Translations& translations) {
    translations = Translations::fromJson(j);
}

//endregion

} // namespace unciv::models::translations
