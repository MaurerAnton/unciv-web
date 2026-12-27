#pragma once

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::metadata {

// Cross-platform representation of java.util.Locale parsed from IETF BCP 47 language tags.
struct Locale {
    std::string languageTag;
    std::string language;
    std::string script;
    std::string country;
    std::string variant;
    std::string extensions;

    static Locale forLanguageTag(std::string_view tag);
    static Locale getDefault();

    // Mirrors Kotlin's Locale.softEquals(other): compares language and country only,
    // ignoring script, variant, and BCP 47 extensions.
    bool softEquals(const Locale& other) const;

    // Formats a POSIX locale name candidate (e.g., "en_US.UTF-8") for std::locale lookup.
    std::string toPosixName() const;

    bool operator==(const Locale& other) const;
    bool operator!=(const Locale& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static Locale fromJson(const nlohmann::json& j);
};

// Maps Unciv language keys to IETF BCP 47 locales, endonyms, fastlane folder names,
// and translation file names. Mirrors com.unciv.models.metadata.LocaleCode 1:1.
enum class LocaleCode {
    Afrikaans,
    Arabic,
    Bangla,
    Belarusian,
    Bosnian,
    BrazilianPortuguese,
    Bulgarian,
    Catalan,
    Croatian,
    Czech,
    Danish,
    Dutch,
    English,
    Esperanto,
    Estonian,
    Filipino,
    Finnish,
    French,
    Galician,
    German,
    Greek,
    Hindi,
    Hungarian,
    Indonesian,
    Italian,
    Japanese,
    Korean,
    Latin,
    Latvian,
    Lithuanian,
    Malay,
    Maltese,
    Navajo,
    Norwegian,
    NorwegianNynorsk,
    PersianPinglishDIN,
    PersianPinglishUN,
    Polish,
    Portuguese,
    Romanian,
    Russian,
    Rusyn,
    Serbian,
    SimplifiedChinese,
    Slovak,
    Spanish,
    Swedish,
    Thai,
    TokiPona,
    TraditionalChinese,
    Turkish,
    Ukrainian,
    Vietnamese,
    Zulu
};

struct LocaleCodeEntry {
    LocaleCode code;
    std::string name;
    std::string languageTag;
    std::string endonym;
    std::optional<std::string> fastlaneFolderOverride;
    std::optional<std::string> languageNameOverride;
    bool unused = false;
};

// Returns metadata record for a specific LocaleCode.
const LocaleCodeEntry& localeCodeEntry(LocaleCode code);

// All 54 LocaleCode values in exact upstream declaration order.
const std::array<LocaleCode, 54>& allLocaleCodes();

// Instance-property equivalents on LocaleCode.
const std::string& localeCodeName(LocaleCode code);
const std::string& localeCodeLanguageTag(LocaleCode code);
const std::string& localeCodeEndonym(LocaleCode code);
bool localeCodeUnused(LocaleCode code);
Locale localeCodeLocale(LocaleCode code);
std::string localeCodeFastlaneFolder(LocaleCode code);
std::string localeCodeLanguageName(LocaleCode code);

// Companion-object equivalents on LocaleCode.
std::optional<LocaleCode> findLocaleCode(std::string_view language);
std::optional<LocaleCode> findLocaleCode(const Locale& locale);
std::string getSystemLanguage();
Locale getLocale(std::string_view language);
std::vector<std::string> getSupportedLanguages();
std::string fastlaneFolderForLanguage(std::string_view language);

// Optional hook allowing UncivGame to supply a platform-specific default locale
// (mirrors `UncivGame.Current.getDefaultLocale()`). Pass nullptr to restore default detection.
using DefaultLocaleProvider = std::function<Locale()>;
void setDefaultLocaleProvider(DefaultLocaleProvider provider);

// JSON serialization helpers.
nlohmann::json toJson(LocaleCode code);
std::optional<LocaleCode> localeCodeFromJson(const nlohmann::json& j);
void to_json(nlohmann::json& j, LocaleCode code);
void from_json(const nlohmann::json& j, LocaleCode& code);
void to_json(nlohmann::json& j, const Locale& locale);
void from_json(const nlohmann::json& j, Locale& locale);

} // namespace unciv::models::metadata
