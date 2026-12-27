#include "unciv/models/metadata/LocaleCode.hpp"

#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <mutex>
#include <utility>

#include "gdx/KotlinCompat.hpp"

namespace unciv::models::metadata {

namespace {

bool isAllAlpha(std::string_view s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (!std::isalpha(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

bool isAllDigit(std::string_view s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

std::string canonicalizeLanguageForSoftCompare(std::string_view lang) {
    std::string lower = gdx::str::toLower(lang);
    // Java/BCP 47 legacy alias equivalence (Indonesian "in" <-> "id", Hebrew "iw" <-> "he", Yiddish "ji" <-> "yi").
    if (lower == "in") return "id";
    if (lower == "iw") return "he";
    if (lower == "ji") return "yi";
    return lower;
}

std::mutex& defaultLocaleMutex() {
    static std::mutex mtx;
    return mtx;
}

DefaultLocaleProvider& defaultLocaleProviderSlot() {
    static DefaultLocaleProvider provider;
    return provider;
}

std::string readEnvVar(const char* name) {
    const char* val = std::getenv(name);
    return val ? std::string(val) : std::string();
}

const std::array<LocaleCodeEntry, 54>& localeCodeTable() {
    static const std::array<LocaleCodeEntry, 54> kTable = {{
        {LocaleCode::Afrikaans, "Afrikaans", "af-ZA", "Afrikaans", std::nullopt, std::nullopt, false},
        {LocaleCode::Arabic, "Arabic", "ar-IQ", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9", std::nullopt, std::nullopt, true},
        {LocaleCode::Bangla, "Bangla", "bn-BD", "\xE0\xA6\xAC\xE0\xA6\xBE\xE0\xA6\x82\xE0\xA6\xB2\xE0\xA6\xBE", std::nullopt, std::nullopt, false},
        {LocaleCode::Belarusian, "Belarusian", "be-BY", "\xD0\x91\xD0\xB5\xD0\xBB\xD0\xB0\xD1\x80\xD1\x83\xD1\x81\xD0\xBA\xD0\xB0\xD1\x8F", std::nullopt, std::nullopt, false},
        {LocaleCode::Bosnian, "Bosnian", "bs-BA", "Bosanski", std::nullopt, std::nullopt, false},
        {LocaleCode::BrazilianPortuguese, "BrazilianPortuguese", "pt-BR", "Portugu\xC3\xAAs (Brasil)", std::nullopt, std::string("Brazilian_Portuguese"), false},
        {LocaleCode::Bulgarian, "Bulgarian", "bg-BG", "\xD0\x91\xD1\x8A\xD0\xBB\xD0\xB3\xD0\xB0\xD1\x80\xD1\x81\xD0\xBA\xD0\xB8", std::nullopt, std::nullopt, false},
        {LocaleCode::Catalan, "Catalan", "ca-ES", "Catal\xC3\xA0", std::nullopt, std::nullopt, false},
        {LocaleCode::Croatian, "Croatian", "hr-HR", "Hrvatski", std::nullopt, std::nullopt, false},
        {LocaleCode::Czech, "Czech", "cs-CZ", "\xC4\x8C" "e\xC5\xA1tina", std::nullopt, std::nullopt, false},
        {LocaleCode::Danish, "Danish", "da-DK", "Dansk", std::nullopt, std::nullopt, true},
        {LocaleCode::Dutch, "Dutch", "nl-NL", "Nederlands", std::nullopt, std::nullopt, false},
        {LocaleCode::English, "English", "en-US", "English", std::nullopt, std::nullopt, false},
        {LocaleCode::Esperanto, "Esperanto", "eo", "Esperanto", std::nullopt, std::nullopt, false},
        {LocaleCode::Estonian, "Estonian", "et-EE", "Eesti", std::nullopt, std::nullopt, true},
        {LocaleCode::Filipino, "Filipino", "fil-PH-u-co-search", "Filipino", std::nullopt, std::nullopt, false},
        {LocaleCode::Finnish, "Finnish", "fi-FI", "Suomi", std::nullopt, std::nullopt, false},
        {LocaleCode::French, "French", "fr-FR", "Fran\xC3\xA7" "ais", std::nullopt, std::nullopt, false},
        {LocaleCode::Galician, "Galician", "gl-ES", "Galego", std::nullopt, std::nullopt, false},
        {LocaleCode::German, "German", "de-DE", "Deutsch", std::nullopt, std::nullopt, false},
        {LocaleCode::Greek, "Greek", "el-GR", "\xCE\x95\xCE\xBB\xCE\xBB\xCE\xB7\xCE\xBD\xCE\xB9\xCE\xBA\xCE\xAC", std::nullopt, std::nullopt, false},
        {LocaleCode::Hindi, "Hindi", "hi-IN", "\xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80", std::nullopt, std::nullopt, false},
        {LocaleCode::Hungarian, "Hungarian", "hu-HU", "Magyar", std::nullopt, std::nullopt, false},
        {LocaleCode::Indonesian, "Indonesian", "in-ID", "Bahasa Indonesia", std::nullopt, std::nullopt, false},
        {LocaleCode::Italian, "Italian", "it-IT", "Italiano", std::nullopt, std::nullopt, false},
        {LocaleCode::Japanese, "Japanese", "ja-JP", "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", std::nullopt, std::nullopt, false},
        {LocaleCode::Korean, "Korean", "ko-KR", "\xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4", std::nullopt, std::nullopt, false},
        {LocaleCode::Latin, "Latin", "la-IT", "Latina", std::nullopt, std::nullopt, false},
        {LocaleCode::Latvian, "Latvian", "lv-LV", "Latvie\xC5\xA1u", std::nullopt, std::nullopt, true},
        {LocaleCode::Lithuanian, "Lithuanian", "lt-LT", "Lietuvi\xC5\xB3", std::nullopt, std::nullopt, false},
        {LocaleCode::Malay, "Malay", "ms-MY", "Bahasa Melayu", std::nullopt, std::nullopt, false},
        {LocaleCode::Maltese, "Maltese", "mt-MT", "Malti", std::nullopt, std::nullopt, false},
        {LocaleCode::Navajo, "Navajo", "nv-US", "Din\xC3\xA9 bizaad", std::nullopt, std::nullopt, false},
        {LocaleCode::Norwegian, "Norwegian", "no-NO", "Norsk", std::nullopt, std::nullopt, false},
        {LocaleCode::NorwegianNynorsk, "NorwegianNynorsk", "nn-NO", "Norsk nynorsk", std::nullopt, std::nullopt, true},
        {LocaleCode::PersianPinglishDIN, "PersianPinglishDIN", "fa-IR", "F\xC4\x81rsi (Pinglish-DIN)", std::nullopt, std::string("Persian_(Pinglish-DIN)"), false},
        {LocaleCode::PersianPinglishUN, "PersianPinglishUN", "fa-IR", "F\xC4\x81rsi (Pinglish-UN)", std::nullopt, std::string("Persian_(Pinglish-UN)"), false},
        {LocaleCode::Polish, "Polish", "pl-PL", "Polski", std::nullopt, std::nullopt, false},
        {LocaleCode::Portuguese, "Portuguese", "pt-PT", "Portugu\xC3\xAAs (Portugal)", std::nullopt, std::nullopt, false},
        {LocaleCode::Romanian, "Romanian", "ro-RO", "Rom\xC3\xA2n\xC4\x83", std::nullopt, std::nullopt, false},
        {LocaleCode::Russian, "Russian", "ru-RU", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9", std::nullopt, std::nullopt, false},
        {LocaleCode::Rusyn, "Rusyn", "rue-SK-u-kr-cyrl-latn-digit", "\xD0\xA0\xD1\x83\xD1\x81\xD0\xB8\xD0\xBD\xD1\x8C\xD1\x81\xD0\xBA\xD1\x8B\xD0\xB9", std::string("rue"), std::nullopt, false},
        {LocaleCode::Serbian, "Serbian", "sr-RS", "\xD0\xA1\xD1\x80\xD0\xBF\xD1\x81\xD0\xBA\xD0\xB8", std::nullopt, std::nullopt, true},
        {LocaleCode::SimplifiedChinese, "SimplifiedChinese", "zh-CN", "\xE7\xAE\x80\xE4\xBD\x93\xE4\xB8\xAD\xE6\x96\x87", std::nullopt, std::string("Simplified_Chinese"), false},
        {LocaleCode::Slovak, "Slovak", "sk-SK", "Sloven\xC4\x8Dina", std::nullopt, std::nullopt, true},
        {LocaleCode::Spanish, "Spanish", "es-ES", "Espa\xC3\xB1ol", std::nullopt, std::nullopt, false},
        {LocaleCode::Swedish, "Swedish", "sv-SE", "Svenska", std::nullopt, std::nullopt, false},
        {LocaleCode::Thai, "Thai", "th-TH", "\xE0\xB9\x84\xE0\xB8\x97\xE0\xB8\xA2", std::nullopt, std::nullopt, false},
        {LocaleCode::TokiPona, "TokiPona", "tok", "Toki Pona", std::nullopt, std::string("Toki_Pona"), false},
        {LocaleCode::TraditionalChinese, "TraditionalChinese", "zh-TW", "\xE7\xB9\x81\xE9\xAB\x94\xE4\xB8\xAD\xE6\x96\x87", std::nullopt, std::string("Traditional_Chinese"), false},
        {LocaleCode::Turkish, "Turkish", "tr-TR", "T\xC3\xBCrk\xC3\xA7" "e", std::nullopt, std::nullopt, false},
        {LocaleCode::Ukrainian, "Ukrainian", "uk-UA", "\xD0\xA3\xD0\xBA\xD1\x80\xD0\xB0\xD1\x97\xD0\xBD\xD1\x81\xD1\x8C\xD0\xBA\xD0\xB0", std::nullopt, std::nullopt, false},
        {LocaleCode::Vietnamese, "Vietnamese", "vi-VN", "Ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t", std::nullopt, std::nullopt, false},
        {LocaleCode::Zulu, "Zulu", "zu-ZA", "isiZulu", std::nullopt, std::nullopt, false}
    }};
    return kTable;
}

} // namespace

Locale Locale::forLanguageTag(std::string_view tag) {
    Locale result;
    std::string cleaned = gdx::str::trim(tag);
    if (cleaned.empty()) {
        return result;
    }

    // Strip POSIX encoding/modifier suffix such as ".UTF-8" or "@euro".
    cleaned = gdx::str::substringBefore(cleaned, ".");
    cleaned = gdx::str::substringBefore(cleaned, "@");
    if (cleaned == "C" || cleaned == "POSIX") {
        return Locale::forLanguageTag("en-US");
    }

    // Normalize underscore separators to hyphen for BCP 47 parsing.
    std::string normalized = gdx::str::replaceAll(cleaned, "_", "-");
    result.languageTag = normalized;

    std::vector<std::string> parts = gdx::str::split(normalized, '-');
    if (parts.empty()) {
        return result;
    }

    std::size_t idx = 0;
    // Primary language subtag (2-3 letters, or 5-8 letters for registered subtags).
    if (!parts[idx].empty() && isAllAlpha(parts[idx])) {
        result.language = gdx::str::toLower(parts[idx]);
        ++idx;
    }

    // Optional script subtag (4 letters).
    if (idx < parts.size() && parts[idx].size() == 4 && isAllAlpha(parts[idx])) {
        std::string sc = gdx::str::toLower(parts[idx]);
        sc[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(sc[0])));
        result.script = std::move(sc);
        ++idx;
    }

    // Optional region/country subtag (2 letters or 3 digits).
    if (idx < parts.size() &&
        ((parts[idx].size() == 2 && isAllAlpha(parts[idx])) ||
         (parts[idx].size() == 3 && isAllDigit(parts[idx])))) {
        result.country = gdx::str::toUpper(parts[idx]);
        ++idx;
    }

    // Remaining subtags: variant subtags before single-char extension introducers ("u", "t", "x").
    std::vector<std::string> variantParts;
    std::vector<std::string> extParts;
    bool inExtensions = false;
    for (; idx < parts.size(); ++idx) {
        if (!inExtensions && parts[idx].size() == 1) {
            inExtensions = true;
        }
        if (inExtensions) {
            extParts.push_back(parts[idx]);
        } else {
            variantParts.push_back(parts[idx]);
        }
    }
    if (!variantParts.empty()) {
        result.variant = gdx::str::join(variantParts, "-");
    }
    if (!extParts.empty()) {
        result.extensions = gdx::str::join(extParts, "-");
    }

    return result;
}

Locale Locale::getDefault() {
    for (const char* varName : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        std::string val = readEnvVar(varName);
        if (!val.empty()) {
            Locale parsed = forLanguageTag(val);
            if (!parsed.language.empty()) {
                return parsed;
            }
        }
    }
    return forLanguageTag("en-US");
}

bool Locale::softEquals(const Locale& other) const {
    return canonicalizeLanguageForSoftCompare(language) ==
               canonicalizeLanguageForSoftCompare(other.language) &&
           gdx::str::equalsIgnoreCase(country, other.country);
}

std::string Locale::toPosixName() const {
    if (language.empty()) {
        return "C";
    }
    std::string lang = canonicalizeLanguageForSoftCompare(language);
    if (country.empty()) {
        return lang + ".UTF-8";
    }
    return lang + "_" + country + ".UTF-8";
}

bool Locale::operator==(const Locale& other) const {
    return languageTag == other.languageTag &&
           language == other.language &&
           script == other.script &&
           country == other.country &&
           variant == other.variant &&
           extensions == other.extensions;
}

nlohmann::json Locale::toJson() const {
    return languageTag;
}

Locale Locale::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return forLanguageTag(j.get<std::string>());
    }
    return getDefault();
}

const LocaleCodeEntry& localeCodeEntry(LocaleCode code) {
    const auto index = static_cast<std::size_t>(code);
    const auto& table = localeCodeTable();
    if (index < table.size()) {
        return table[index];
    }
    return table[static_cast<std::size_t>(LocaleCode::English)];
}

const std::array<LocaleCode, 54>& allLocaleCodes() {
    static const std::array<LocaleCode, 54> kCodes = {
        LocaleCode::Afrikaans,
        LocaleCode::Arabic,
        LocaleCode::Bangla,
        LocaleCode::Belarusian,
        LocaleCode::Bosnian,
        LocaleCode::BrazilianPortuguese,
        LocaleCode::Bulgarian,
        LocaleCode::Catalan,
        LocaleCode::Croatian,
        LocaleCode::Czech,
        LocaleCode::Danish,
        LocaleCode::Dutch,
        LocaleCode::English,
        LocaleCode::Esperanto,
        LocaleCode::Estonian,
        LocaleCode::Filipino,
        LocaleCode::Finnish,
        LocaleCode::French,
        LocaleCode::Galician,
        LocaleCode::German,
        LocaleCode::Greek,
        LocaleCode::Hindi,
        LocaleCode::Hungarian,
        LocaleCode::Indonesian,
        LocaleCode::Italian,
        LocaleCode::Japanese,
        LocaleCode::Korean,
        LocaleCode::Latin,
        LocaleCode::Latvian,
        LocaleCode::Lithuanian,
        LocaleCode::Malay,
        LocaleCode::Maltese,
        LocaleCode::Navajo,
        LocaleCode::Norwegian,
        LocaleCode::NorwegianNynorsk,
        LocaleCode::PersianPinglishDIN,
        LocaleCode::PersianPinglishUN,
        LocaleCode::Polish,
        LocaleCode::Portuguese,
        LocaleCode::Romanian,
        LocaleCode::Russian,
        LocaleCode::Rusyn,
        LocaleCode::Serbian,
        LocaleCode::SimplifiedChinese,
        LocaleCode::Slovak,
        LocaleCode::Spanish,
        LocaleCode::Swedish,
        LocaleCode::Thai,
        LocaleCode::TokiPona,
        LocaleCode::TraditionalChinese,
        LocaleCode::Turkish,
        LocaleCode::Ukrainian,
        LocaleCode::Vietnamese,
        LocaleCode::Zulu
    };
    return kCodes;
}

const std::string& localeCodeName(LocaleCode code) {
    return localeCodeEntry(code).name;
}

const std::string& localeCodeLanguageTag(LocaleCode code) {
    return localeCodeEntry(code).languageTag;
}

const std::string& localeCodeEndonym(LocaleCode code) {
    return localeCodeEntry(code).endonym;
}

bool localeCodeUnused(LocaleCode code) {
    return localeCodeEntry(code).unused;
}

Locale localeCodeLocale(LocaleCode code) {
    return Locale::forLanguageTag(localeCodeEntry(code).languageTag);
}

std::string localeCodeFastlaneFolder(LocaleCode code) {
    const auto& entry = localeCodeEntry(code);
    if (entry.fastlaneFolderOverride.has_value()) {
        return *entry.fastlaneFolderOverride;
    }
    return localeCodeLocale(code).language;
}

std::string localeCodeLanguageName(LocaleCode code) {
    const auto& entry = localeCodeEntry(code);
    if (entry.languageNameOverride.has_value()) {
        return *entry.languageNameOverride;
    }
    return entry.name;
}

std::optional<LocaleCode> findLocaleCode(std::string_view language) {
    for (LocaleCode code : allLocaleCodes()) {
        if (localeCodeLanguageName(code) == language) {
            return code;
        }
    }
    return std::nullopt;
}

std::optional<LocaleCode> findLocaleCode(const Locale& locale) {
    for (LocaleCode code : allLocaleCodes()) {
        if (!localeCodeUnused(code) && localeCodeLocale(code).softEquals(locale)) {
            return code;
        }
    }
    return std::nullopt;
}

void setDefaultLocaleProvider(DefaultLocaleProvider provider) {
    std::lock_guard<std::mutex> lock(defaultLocaleMutex());
    defaultLocaleProviderSlot() = std::move(provider);
}

std::string getSystemLanguage() {
    Locale defaultLoc;
    {
        std::lock_guard<std::mutex> lock(defaultLocaleMutex());
        if (defaultLocaleProviderSlot()) {
            defaultLoc = defaultLocaleProviderSlot()();
        } else {
            defaultLoc = Locale::getDefault();
        }
    }
    auto found = findLocaleCode(defaultLoc);
    if (!found.has_value() || localeCodeUnused(*found)) {
        return "";
    }
    return localeCodeLanguageName(*found);
}

Locale getLocale(std::string_view language) {
    if (auto found = findLocaleCode(language)) {
        return localeCodeLocale(*found);
    }
    return Locale::getDefault();
}

std::vector<std::string> getSupportedLanguages() {
    std::vector<std::string> result;
    result.reserve(allLocaleCodes().size());
    for (LocaleCode code : allLocaleCodes()) {
        if (!localeCodeUnused(code)) {
            result.push_back(localeCodeLanguageName(code));
        }
    }
    return result;
}

std::string fastlaneFolderForLanguage(std::string_view language) {
    if (auto found = findLocaleCode(language)) {
        return localeCodeFastlaneFolder(*found);
    }
    return "en";
}

nlohmann::json toJson(LocaleCode code) {
    return localeCodeName(code);
}

std::optional<LocaleCode> localeCodeFromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        return std::nullopt;
    }
    const std::string s = j.get<std::string>();
    for (LocaleCode code : allLocaleCodes()) {
        if (localeCodeName(code) == s || localeCodeLanguageName(code) == s) {
            return code;
        }
    }
    return std::nullopt;
}

void to_json(nlohmann::json& j, LocaleCode code) {
    j = toJson(code);
}

void from_json(const nlohmann::json& j, LocaleCode& code) {
    if (auto parsed = localeCodeFromJson(j)) {
        code = *parsed;
    } else {
        code = LocaleCode::English;
    }
}

void to_json(nlohmann::json& j, const Locale& locale) {
    j = locale.toJson();
}

void from_json(const nlohmann::json& j, Locale& locale) {
    locale = Locale::fromJson(j);
}

} // namespace unciv::models::metadata
