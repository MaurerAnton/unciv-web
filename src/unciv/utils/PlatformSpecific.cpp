#include "unciv/utils/PlatformSpecific.hpp"

#include "gdx/KotlinCompat.hpp"

#include <cctype>
#include <cstdlib>
#include <locale>
#include <mutex>
#include <utility>
#include <vector>

namespace unciv::utils {

namespace {

bool isAllAlpha(std::string_view s) noexcept {
    if (s.empty()) return false;
    for (char c : s) {
        if (!std::isalpha(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

bool isAllDigits(std::string_view s) noexcept {
    if (s.empty()) return false;
    for (char c : s) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

std::string toTitleCase(std::string_view s) {
    std::string out = gdx::str::toLower(s);
    if (!out.empty()) {
        out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    }
    return out;
}

std::vector<std::string> splitTagSubtags(std::string_view tag) {
    std::vector<std::string> parts;
    std::string current;
    for (char c : tag) {
        if (c == '-' || c == '_') {
            if (!current.empty()) {
                parts.push_back(std::move(current));
                current.clear();
            }
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) {
        parts.push_back(std::move(current));
    }
    return parts;
}

std::optional<PlatformLocale> tryParseSystemLocaleName(std::string_view rawName) {
    std::string trimmed = gdx::str::trim(rawName);
    if (trimmed.empty()) return std::nullopt;

    std::string lower = gdx::str::toLower(trimmed);
    if (lower == "c" || lower == "posix" || lower == "*") {
        return std::nullopt;
    }

    // Ignore Windows non-BCP-47 verbose locale names such as "English_United States.1252"
    // unless the primary subtag looks like a standard 2-3 letter ISO 639 code.
    PlatformLocale parsed = PlatformLocale::forLanguageTag(trimmed);
    if (parsed.language.size() >= 2U && parsed.language.size() <= 3U && isAllAlpha(parsed.language)) {
        return parsed;
    }
    return std::nullopt;
}

std::mutex& platformStateMutex() {
    static std::mutex mtx;
    return mtx;
}

PlatformSpecific*& registeredCurrentPlatform() {
    static PlatformSpecific* currentPtr = nullptr;
    return currentPtr;
}

PlatformSpecific::CurrentProviderFn& registeredCurrentProvider() {
    static PlatformSpecific::CurrentProviderFn provider;
    return provider;
}

} // namespace

PlatformLocale::PlatformLocale(std::string lang, std::string ctry, std::string scr, std::string var)
    : language(std::move(lang)),
      country(std::move(ctry)),
      script(std::move(scr)),
      variant(std::move(var)) {}

std::string PlatformLocale::toLanguageTag() const {
    if (language.empty()) return "und";
    std::string out = language;
    if (!script.empty()) {
        out.push_back('-');
        out.append(script);
    }
    if (!country.empty()) {
        out.push_back('-');
        out.append(country);
    }
    if (!variant.empty()) {
        out.push_back('-');
        out.append(variant);
    }
    return out;
}

bool PlatformLocale::softEquals(const PlatformLocale& other) const noexcept {
    return language == other.language && country == other.country;
}

bool PlatformLocale::operator==(const PlatformLocale& other) const noexcept {
    return language == other.language && country == other.country &&
           script == other.script && variant == other.variant;
}

bool PlatformLocale::operator!=(const PlatformLocale& other) const noexcept {
    return !(*this == other);
}

PlatformLocale PlatformLocale::forLanguageTag(std::string_view tag) {
    std::string cleaned = gdx::str::trim(tag);
    if (cleaned.empty()) return PlatformLocale{};

    // Extract optional POSIX modifier (e.g. "@latin" or "@cyrillic") before stripping encoding.
    std::string modifier;
    const std::size_t atPos = cleaned.find('@');
    if (atPos != std::string::npos) {
        modifier = gdx::str::toLower(cleaned.substr(atPos + 1U));
        cleaned = cleaned.substr(0, atPos);
    }

    // Strip optional POSIX charset suffix (e.g. ".UTF-8").
    const std::size_t dotPos = cleaned.find('.');
    if (dotPos != std::string::npos) {
        cleaned = cleaned.substr(0, dotPos);
    }

    auto subtags = splitTagSubtags(cleaned);
    if (subtags.empty()) return PlatformLocale{};

    PlatformLocale loc;
    loc.language = gdx::str::toLower(subtags[0]);
    if (loc.language == "und") {
        loc.language.clear();
    }

    std::size_t idx = 1U;
    if (idx < subtags.size() && subtags[idx].size() == 4U && isAllAlpha(subtags[idx])) {
        loc.script = toTitleCase(subtags[idx]);
        ++idx;
    }

    if (idx < subtags.size() &&
        ((subtags[idx].size() == 2U && isAllAlpha(subtags[idx])) ||
         (subtags[idx].size() == 3U && isAllDigits(subtags[idx])))) {
        loc.country = gdx::str::toUpper(subtags[idx]);
        ++idx;
    }

    if (idx < subtags.size()) {
        loc.variant = subtags[idx];
    }

    if (loc.script.empty() && !modifier.empty()) {
        if (modifier == "latin") {
            loc.script = "Latn";
        } else if (modifier == "cyrillic") {
            loc.script = "Cyrl";
        }
    }

    return loc;
}

PlatformLocale PlatformLocale::getDefault() {
    static constexpr const char* kEnvVars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    for (const char* varName : kEnvVars) {
        if (const char* value = std::getenv(varName)) {
            if (auto parsed = tryParseSystemLocaleName(value); parsed.has_value()) {
                return *parsed;
            }
        }
    }

    try {
        const std::string sysName = std::locale("").name();
        if (auto parsed = tryParseSystemLocaleName(sysName); parsed.has_value()) {
            return *parsed;
        }
    } catch (...) {
        // Headless or minimal C runtimes may not configure a named system locale.
    }

    return PlatformLocale("en", "US");
}

PlatformSpecific& PlatformSpecific::noPlatform() {
    static NoPlatform instance;
    return instance;
}

PlatformSpecific& PlatformSpecific::current() {
    CurrentProviderFn providerCopy;
    PlatformSpecific* directPtr = nullptr;
    {
        std::lock_guard<std::mutex> lock(platformStateMutex());
        providerCopy = registeredCurrentProvider();
        directPtr = registeredCurrentPlatform();
    }

    if (providerCopy) {
        if (PlatformSpecific* resolved = providerCopy()) {
            return *resolved;
        }
    }
    if (directPtr != nullptr) {
        return *directPtr;
    }
    return noPlatform();
}

void PlatformSpecific::setCurrent(PlatformSpecific* platform) {
    std::lock_guard<std::mutex> lock(platformStateMutex());
    registeredCurrentPlatform() = platform;
}

void PlatformSpecific::clearCurrent() {
    std::lock_guard<std::mutex> lock(platformStateMutex());
    registeredCurrentPlatform() = nullptr;
    registeredCurrentProvider() = nullptr;
}

void PlatformSpecific::setCurrentProvider(CurrentProviderFn provider) {
    std::lock_guard<std::mutex> lock(platformStateMutex());
    registeredCurrentProvider() = std::move(provider);
}

} // namespace unciv::utils
