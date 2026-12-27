#include "unciv/models/metadata/GameSettings.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <exception>
#include <iomanip>
#include <locale>
#include <mutex>
#include <sstream>

#include "gdx/FilesAndNet.hpp"
#include "gdx/Gdx.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"

namespace unciv::models::metadata {

namespace {

std::mutex& settingsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

GameSettings::SaveCallback& saveCallbackSlot() {
    static GameSettings::SaveCallback cb;
    return cb;
}

GameSettings::HasUserSelectableSizeCallback& hasUserSelectableSizeSlot() {
    static GameSettings::HasUserSelectableSizeCallback cb;
    return cb;
}

GameSettings::TutorialTaskCompletedCallback& tutorialTaskCompletedSlot() {
    static GameSettings::TutorialTaskCompletedCallback cb;
    return cb;
}

GameSettings::GpuRendererProvider& gpuRendererSlot() {
    static GameSettings::GpuRendererProvider cb;
    return cb;
}

GameSettings::AndroidSdkVersionProvider& androidSdkVersionSlot() {
    static GameSettings::AndroidSdkVersionProvider cb;
    return cb;
}

GameSettings::DisplayPpiProvider& displayPpiSlot() {
    static GameSettings::DisplayPpiProvider cb;
    return cb;
}

GameSettings::GameSettingsMultiplayer::ChatRestartCallback& chatRestartSlot() {
    static GameSettings::GameSettingsMultiplayer::ChatRestartCallback cb;
    return cb;
}

void triggerChatWebSocketRestart(bool force) {
    GameSettings::GameSettingsMultiplayer::ChatRestartCallback cb;
    {
        std::lock_guard<std::mutex> lock(settingsHooksMutex());
        cb = chatRestartSlot();
    }
    if (cb) {
        cb(force);
    }
}

bool readBool(const nlohmann::json& j, const char* key, bool fallback) {
    if (j.contains(key) && j.at(key).is_boolean()) {
        return j.at(key).get<bool>();
    }
    return fallback;
}

int readInt(const nlohmann::json& j, const char* key, int fallback) {
    if (!j.contains(key)) return fallback;
    const auto& v = j.at(key);
    if (v.is_number_integer()) return v.get<int>();
    if (v.is_number()) return static_cast<int>(v.get<double>());
    return fallback;
}

float readFloat(const nlohmann::json& j, const char* key, float fallback) {
    if (j.contains(key) && j.at(key).is_number()) {
        return j.at(key).get<float>();
    }
    return fallback;
}

std::string readString(const nlohmann::json& j, const char* key, const std::string& fallback) {
    if (j.contains(key) && j.at(key).is_string()) {
        return j.at(key).get<std::string>();
    }
    return fallback;
}

gdx::Duration readDuration(const nlohmann::json& j, const char* key, gdx::Duration fallback) {
    if (!j.contains(key)) return fallback;
    const auto& v = j.at(key);
    if (v.is_string()) {
        if (auto parsed = parseIsoDuration(v.get<std::string>())) {
            return *parsed;
        }
    } else if (v.is_number_integer()) {
        return gdx::Duration(v.get<std::int64_t>());
    } else if (v.is_number()) {
        return gdx::Duration(static_cast<std::int64_t>(v.get<double>()));
    }
    return fallback;
}

bool usesCommaDecimalSeparator(const Locale& loc) {
    const std::string& lang = loc.language;
    return lang == "af" || lang == "be" || lang == "bg" || lang == "bs" ||
           lang == "ca" || lang == "cs" || lang == "da" || lang == "de" ||
           lang == "el" || lang == "eo" || lang == "es" || lang == "et" ||
           lang == "fi" || lang == "fr" || lang == "gl" || lang == "hr" ||
           lang == "hu" || lang == "id" || lang == "in" || lang == "it" ||
           lang == "lt" || lang == "lv" || lang == "nb" || lang == "nl" ||
           lang == "nn" || lang == "no" || lang == "pl" || lang == "pt" ||
           lang == "ro" || lang == "ru" || lang == "rue" || lang == "sk" ||
           lang == "sr" || lang == "sv" || lang == "tr" || lang == "uk" ||
           lang == "vi";
}

bool usesSpacePercentSeparator(const Locale& loc) {
    const std::string& lang = loc.language;
    return lang == "bg" || lang == "cs" || lang == "da" || lang == "de" ||
           lang == "fi" || lang == "fr" || lang == "nb" || lang == "nn" ||
           lang == "no" || lang == "sk" || lang == "sv";
}

} // namespace

//region ScreenOrientation

const std::string& screenOrientationName(ScreenOrientation orientation) {
    static const std::string kLandscape = "Landscape";
    static const std::string kPortrait = "Portrait";
    static const std::string kAuto = "Auto";
    switch (orientation) {
        case ScreenOrientation::Landscape: return kLandscape;
        case ScreenOrientation::Portrait: return kPortrait;
        case ScreenOrientation::Auto: return kAuto;
    }
    return kLandscape;
}

const std::string& screenOrientationDescription(ScreenOrientation orientation) {
    static const std::string kLandscape = "Landscape (fixed)";
    static const std::string kPortrait = "Portrait (fixed)";
    static const std::string kAuto = "Auto (sensor adjusted)";
    switch (orientation) {
        case ScreenOrientation::Landscape: return kLandscape;
        case ScreenOrientation::Portrait: return kPortrait;
        case ScreenOrientation::Auto: return kAuto;
    }
    return kLandscape;
}

std::optional<ScreenOrientation> screenOrientationFromName(std::string_view name) {
    if (name == "Landscape") return ScreenOrientation::Landscape;
    if (name == "Portrait") return ScreenOrientation::Portrait;
    if (name == "Auto") return ScreenOrientation::Auto;
    return std::nullopt;
}

//endregion

//region FontFamilyData

FontFamilyData::FontFamilyData()
    : localName(defaultFont().localName),
      invariantName(defaultFont().invariantName),
      filePath(std::nullopt) {}

FontFamilyData::FontFamilyData(std::string localNameValue)
    : localName(localNameValue),
      invariantName(std::move(localNameValue)),
      filePath(std::nullopt) {}

FontFamilyData::FontFamilyData(std::string localNameValue,
                               std::string invariantNameValue,
                               std::optional<std::string> filePathValue)
    : localName(std::move(localNameValue)),
      invariantName(std::move(invariantNameValue)),
      filePath(std::move(filePathValue)) {}

const FontFamilyData& FontFamilyData::defaultFont() {
    static const FontFamilyData kDefault("Default Font", "", std::nullopt);
    return kDefault;
}

std::size_t FontFamilyData::hashCode() const {
    return std::hash<std::string>{}(invariantName);
}

nlohmann::json FontFamilyData::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["localName"] = localName;
    j["invariantName"] = invariantName;
    if (filePath.has_value()) {
        j["filePath"] = *filePath;
    }
    return j;
}

FontFamilyData FontFamilyData::fromJson(const nlohmann::json& j) {
    if (!j.is_object()) {
        return defaultFont();
    }
    FontFamilyData font;
    if (j.contains("localName") && j.at("localName").is_string()) {
        font.localName = j.at("localName").get<std::string>();
    }
    if (j.contains("invariantName") && j.at("invariantName").is_string()) {
        font.invariantName = j.at("invariantName").get<std::string>();
    }
    if (j.contains("filePath") && j.at("filePath").is_string()) {
        font.filePath = j.at("filePath").get<std::string>();
    }
    return font;
}

//endregion

//region KeyboardBindings

void KeyboardBindings::put(const std::string& bindingName, const std::string& keySpec) {
    if (keySpec.empty()) {
        bindings_.erase(bindingName);
    } else {
        bindings_.insertOrAssign(bindingName, keySpec);
    }
}

std::optional<std::string> KeyboardBindings::get(const std::string& bindingName) const {
    if (const auto* ptr = bindings_.getPtr(bindingName)) {
        return *ptr;
    }
    return std::nullopt;
}

std::string KeyboardBindings::getOrDefault(const std::string& bindingName,
                                           const std::string& defaultKey) const {
    return bindings_.getOrDefault(bindingName, defaultKey);
}

bool KeyboardBindings::remove(const std::string& bindingName) {
    return bindings_.erase(bindingName);
}

nlohmann::json KeyboardBindings::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    for (const auto& [binding, key] : bindings_) {
        j[binding] = key;
    }
    return j;
}

KeyboardBindings KeyboardBindings::fromJson(const nlohmann::json& j) {
    KeyboardBindings result;
    if (!j.is_object()) {
        return result;
    }
    for (auto it = j.begin(); it != j.end(); ++it) {
        const auto& val = it.value();
        if (val.is_string()) {
            result.put(it.key(), val.get<std::string>());
        } else if (val.is_object() && val.contains("value") && val.at("value").is_string()) {
            // Mirrors KeyboardBindings.kt line 17: (element["value"] ?: element).asString()
            result.put(it.key(), val.at("value").get<std::string>());
        }
    }
    return result;
}

//endregion

//region LocaleCollator and DecimalFormat

LocaleCollator::LocaleCollator(Locale locale) : locale_(std::move(locale)) {}

int LocaleCollator::compare(std::string_view a, std::string_view b) const {
    try {
        std::locale sysLoc(locale_.toPosixName());
        const auto& facet = std::use_facet<std::collate<char>>(sysLoc);
        const int cmp = facet.compare(a.data(), a.data() + a.size(),
                                      b.data(), b.data() + b.size());
        if (cmp != 0) {
            return cmp < 0 ? -1 : 1;
        }
        return 0;
    } catch (const std::exception&) {
        // Fallback: case-insensitive primary comparison with case-sensitive tie-breaker.
        const std::string la = gdx::str::toLower(a);
        const std::string lb = gdx::str::toLower(b);
        if (la != lb) {
            return la < lb ? -1 : 1;
        }
        if (a == b) return 0;
        return a < b ? -1 : 1;
    }
}

DecimalFormat DecimalFormat::forLocale(const Locale& locale) {
    DecimalFormat fmt;
    if (usesCommaDecimalSeparator(locale)) {
        fmt.decimalSeparator = ',';
        fmt.groupingSeparator = (locale.language == "fr" || locale.language == "ru" ||
                                 locale.language == "uk" || locale.language == "be" ||
                                 locale.language == "cs" || locale.language == "fi" ||
                                 locale.language == "pl" || locale.language == "sv")
                                    ? ' '
                                    : '.';
    } else {
        fmt.decimalSeparator = '.';
        fmt.groupingSeparator = ',';
    }
    return fmt;
}

DecimalFormat DecimalFormat::percentInstance(const Locale& locale) {
    DecimalFormat fmt = forLocale(locale);
    fmt.multiplier = 100;
    fmt.maximumFractionDigits = 0;
    fmt.minimumFractionDigits = 0;
    if (locale.language == "tr") {
        fmt.positivePrefix = "%";
        fmt.negativePrefix = "-%";
        fmt.positiveSuffix.clear();
        fmt.negativeSuffix.clear();
    } else if (usesSpacePercentSeparator(locale)) {
        fmt.positiveSuffix = " %";
        fmt.negativeSuffix = " %";
    } else {
        fmt.positiveSuffix = "%";
        fmt.negativeSuffix = "%";
    }
    return fmt;
}

std::string DecimalFormat::format(double value) const {
    if (std::isnan(value)) return "NaN";
    if (std::isinf(value)) return value < 0 ? "-Infinity" : "Infinity";

    double scaled = value * static_cast<double>(multiplier);
    const bool negative = std::signbit(scaled) && scaled != 0.0;
    double absVal = std::fabs(scaled);

    const int maxFrac = std::max(0, maximumFractionDigits);
    const int minFrac = std::clamp(minimumFractionDigits, 0, maxFrac);

    std::ostringstream oss;
    oss << std::fixed << std::setprecision(maxFrac) << absVal;
    std::string raw = oss.str();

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

    // Pad integer digits up to minimumIntegerDigits.
    if (minimumIntegerDigits > 0 &&
        intPart.size() < static_cast<std::size_t>(minimumIntegerDigits)) {
        intPart.insert(0, static_cast<std::size_t>(minimumIntegerDigits) - intPart.size(), '0');
    }

    // Apply thousands grouping.
    std::string groupedInt;
    if (groupingUsed && groupingSize > 0 && static_cast<int>(intPart.size()) > groupingSize) {
        const std::size_t len = intPart.size();
        for (std::size_t i = 0; i < len; ++i) {
            if (i > 0 && ((len - i) % static_cast<std::size_t>(groupingSize)) == 0) {
                groupedInt.push_back(groupingSeparator);
            }
            groupedInt.push_back(intPart[i]);
        }
    } else {
        groupedInt = intPart;
    }

    std::string out;
    out += negative ? negativePrefix : positivePrefix;
    out += groupedInt;
    if (!fracPart.empty()) {
        out.push_back(decimalSeparator);
        out += fracPart;
    }
    out += negative ? negativeSuffix : positiveSuffix;
    return out;
}

std::string DecimalFormat::format(std::int64_t value) const {
    return format(static_cast<double>(value));
}

std::string DecimalFormat::toPattern() const {
    std::string pattern = positivePrefix;
    if (groupingUsed && groupingSize > 0) {
        pattern += "#,";
        const int hashCount = std::max(0, groupingSize - std::max(1, minimumIntegerDigits));
        pattern.append(static_cast<std::size_t>(hashCount), '#');
        pattern.append(static_cast<std::size_t>(std::max(1, minimumIntegerDigits)), '0');
    } else {
        pattern.append(static_cast<std::size_t>(std::max(1, minimumIntegerDigits)), '0');
    }
    if (maximumFractionDigits > 0) {
        pattern.push_back('.');
        pattern.append(static_cast<std::size_t>(std::max(0, minimumFractionDigits)), '0');
        const int optionalFrac = std::max(0, maximumFractionDigits - std::max(0, minimumFractionDigits));
        pattern.append(static_cast<std::size_t>(optionalFrac), '#');
    }
    pattern += positiveSuffix;
    return pattern;
}

void DecimalFormat::applyPattern(std::string_view pattern) {
    // Parse prefix, integer/fraction digit template, and suffix (using standard DecimalFormat syntax).
    std::size_t firstNum = pattern.find_first_of("0#,.");
    if (firstNum == std::string_view::npos) {
        return;
    }
    std::size_t lastNum = pattern.find_last_of("0#,.");
    positivePrefix = std::string(pattern.substr(0, firstNum));
    positiveSuffix = std::string(pattern.substr(lastNum + 1));
    negativePrefix = "-" + positivePrefix;
    negativeSuffix = positiveSuffix;

    if (positiveSuffix.find('%') != std::string::npos ||
        positivePrefix.find('%') != std::string::npos) {
        multiplier = 100;
    } else {
        multiplier = 1;
    }

    std::string_view body = pattern.substr(firstNum, lastNum - firstNum + 1);
    std::size_t dotPos = body.find('.');
    std::string_view intTemplate = (dotPos == std::string_view::npos) ? body : body.substr(0, dotPos);
    std::string_view fracTemplate =
        (dotPos == std::string_view::npos) ? std::string_view() : body.substr(dotPos + 1);

    std::size_t commaPos = intTemplate.rfind(',');
    groupingUsed = (commaPos != std::string_view::npos);
    if (groupingUsed) {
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

//endregion

//region ISO-8601 Duration and Base64 utilities

std::string formatIsoDuration(gdx::Duration duration) {
    const std::int64_t totalMillis = duration.count();
    if (totalMillis == 0) {
        return "PT0S";
    }

    const bool negative = totalMillis < 0;
    // Use uint64_t magnitude safely even for INT64_MIN.
    const std::uint64_t absMillis =
        negative ? (static_cast<std::uint64_t>(-(totalMillis + 1)) + 1ULL)
                 : static_cast<std::uint64_t>(totalMillis);

    const std::uint64_t totalSeconds = absMillis / 1000ULL;
    const std::uint64_t millis = absMillis % 1000ULL;
    const std::uint64_t hours = totalSeconds / 3600ULL;
    const std::uint64_t minutes = (totalSeconds % 3600ULL) / 60ULL;
    const std::uint64_t seconds = totalSeconds % 60ULL;

    std::ostringstream oss;
    oss << (negative ? "-PT" : "PT");
    if (hours > 0) {
        oss << hours << 'H';
    }
    if (minutes > 0) {
        oss << minutes << 'M';
    }
    if (seconds > 0 || millis > 0 || (hours == 0 && minutes == 0)) {
        oss << seconds;
        if (millis > 0) {
            std::ostringstream frac;
            frac << std::setw(3) << std::setfill('0') << millis;
            std::string fracStr = frac.str();
            while (!fracStr.empty() && fracStr.back() == '0') {
                fracStr.pop_back();
            }
            oss << '.' << fracStr;
        }
        oss << 'S';
    }
    return oss.str();
}

std::optional<gdx::Duration> parseIsoDuration(std::string_view text) {
    std::string s = gdx::str::trim(text);
    if (s.empty()) {
        return std::nullopt;
    }

    std::size_t pos = 0;
    std::int64_t globalSign = 1;
    if (s[pos] == '+' || s[pos] == '-') {
        if (s[pos] == '-') globalSign = -1;
        ++pos;
    }
    if (pos >= s.size() || (s[pos] != 'P' && s[pos] != 'p')) {
        return std::nullopt;
    }
    ++pos;

    bool inTime = false;
    bool parsedAny = false;
    std::int64_t totalMillis = 0;

    while (pos < s.size()) {
        if (s[pos] == 'T' || s[pos] == 't') {
            if (inTime) return std::nullopt;
            inTime = true;
            ++pos;
            continue;
        }

        std::int64_t partSign = 1;
        if (s[pos] == '+' || s[pos] == '-') {
            if (s[pos] == '-') partSign = -1;
            ++pos;
        }

        const std::size_t numStart = pos;
        while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
            ++pos;
        }
        if (pos == numStart) {
            return std::nullopt;
        }

        auto intPartOpt = gdx::str::toLongOrNull(std::string_view(s).substr(numStart, pos - numStart));
        if (!intPartOpt.has_value()) {
            return std::nullopt;
        }
        std::int64_t intPart = *intPartOpt;
        std::int64_t fracMillis = 0;
        bool hasFraction = false;

        if (pos < s.size() && (s[pos] == '.' || s[pos] == ',')) {
            hasFraction = true;
            ++pos;
            const std::size_t fracStart = pos;
            while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
                ++pos;
            }
            if (pos == fracStart) {
                return std::nullopt;
            }
            std::string fracStr = s.substr(fracStart, pos - fracStart);
            if (fracStr.size() > 3) {
                fracStr.resize(3);
            }
            while (fracStr.size() < 3) {
                fracStr.push_back('0');
            }
            auto fracOpt = gdx::str::toLongOrNull(fracStr);
            if (!fracOpt.has_value()) {
                return std::nullopt;
            }
            fracMillis = *fracOpt;
        }

        if (pos >= s.size()) {
            return std::nullopt;
        }
        const char unit = static_cast<char>(std::toupper(static_cast<unsigned char>(s[pos])));
        ++pos;

        if (!inTime && unit == 'D') {
            if (hasFraction) return std::nullopt;
            totalMillis += partSign * intPart * 86400000LL;
            parsedAny = true;
        } else if (inTime && unit == 'H') {
            if (hasFraction) return std::nullopt;
            totalMillis += partSign * intPart * 3600000LL;
            parsedAny = true;
        } else if (inTime && unit == 'M') {
            if (hasFraction) return std::nullopt;
            totalMillis += partSign * intPart * 60000LL;
            parsedAny = true;
        } else if (inTime && unit == 'S') {
            totalMillis += partSign * (intPart * 1000LL + fracMillis);
            parsedAny = true;
        } else {
            return std::nullopt;
        }
    }

    if (!parsedAny) {
        return std::nullopt;
    }
    return gdx::Duration(globalSign * totalMillis);
}

std::string base64Encode(std::string_view input) {
    static constexpr char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    std::string out;
    out.reserve(((input.size() + 2) / 3) * 4);

    std::size_t i = 0;
    while (i + 3 <= input.size()) {
        const std::uint32_t triple =
            (static_cast<std::uint32_t>(static_cast<unsigned char>(input[i])) << 16) |
            (static_cast<std::uint32_t>(static_cast<unsigned char>(input[i + 1])) << 8) |
            static_cast<std::uint32_t>(static_cast<unsigned char>(input[i + 2]));
        out.push_back(kAlphabet[(triple >> 18) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 6) & 0x3FU]);
        out.push_back(kAlphabet[triple & 0x3FU]);
        i += 3;
    }

    const std::size_t rem = input.size() - i;
    if (rem == 1) {
        const std::uint32_t b0 = static_cast<unsigned char>(input[i]);
        out.push_back(kAlphabet[(b0 >> 2) & 0x3FU]);
        out.push_back(kAlphabet[(b0 << 4) & 0x3FU]);
        out.push_back('=');
        out.push_back('=');
    } else if (rem == 2) {
        const std::uint32_t b0 = static_cast<unsigned char>(input[i]);
        const std::uint32_t b1 = static_cast<unsigned char>(input[i + 1]);
        out.push_back(kAlphabet[(b0 >> 2) & 0x3FU]);
        out.push_back(kAlphabet[((b0 << 4) | (b1 >> 4)) & 0x3FU]);
        out.push_back(kAlphabet[(b1 << 2) & 0x3FU]);
        out.push_back('=');
    }
    return out;
}

//endregion

//region GameSettings::WindowState

GameSettings::WindowState GameSettings::WindowState::current() {
    return WindowState(gdx::Gdx::graphics().getWidth(), gdx::Gdx::graphics().getHeight());
}

GameSettings::WindowState GameSettings::WindowState::coerceIn(int maximumWidth,
                                                              int maximumHeight) const {
    const int effMaxW = std::max(minimumWidth, maximumWidth);
    const int effMaxH = std::max(minimumHeight, maximumHeight);
    if (width >= minimumWidth && width <= effMaxW &&
        height >= minimumHeight && height <= effMaxH) {
        return *this;
    }
    return WindowState(std::clamp(width, minimumWidth, effMaxW),
                       std::clamp(height, minimumHeight, effMaxH));
}

nlohmann::json GameSettings::WindowState::toJson() const {
    return nlohmann::json{{"width", width}, {"height", height}};
}

GameSettings::WindowState GameSettings::WindowState::fromJson(const nlohmann::json& j) {
    WindowState state;
    if (!j.is_object()) return state;
    state.width = readInt(j, "width", state.width);
    state.height = readInt(j, "height", state.height);
    return state;
}

//endregion

//region GameSettings::GameSettingsAutoPlay

bool GameSettings::GameSettingsAutoPlay::operator==(const GameSettingsAutoPlay& other) const {
    return showAutoPlayButton == other.showAutoPlayButton &&
           autoPlayUntilEnd == other.autoPlayUntilEnd &&
           autoPlayMaxTurns == other.autoPlayMaxTurns &&
           fullAutoPlayAI == other.fullAutoPlayAI &&
           autoPlayMilitary == other.autoPlayMilitary &&
           autoPlayCivilian == other.autoPlayCivilian &&
           autoPlayEconomy == other.autoPlayEconomy &&
           autoPlayTechnology == other.autoPlayTechnology &&
           autoPlayPolicies == other.autoPlayPolicies &&
           autoPlayReligion == other.autoPlayReligion &&
           autoPlayDiplomacy == other.autoPlayDiplomacy;
}

nlohmann::json GameSettings::GameSettingsAutoPlay::toJson() const {
    return nlohmann::json{
        {"showAutoPlayButton", showAutoPlayButton},
        {"autoPlayUntilEnd", autoPlayUntilEnd},
        {"autoPlayMaxTurns", autoPlayMaxTurns},
        {"fullAutoPlayAI", fullAutoPlayAI},
        {"autoPlayMilitary", autoPlayMilitary},
        {"autoPlayCivilian", autoPlayCivilian},
        {"autoPlayEconomy", autoPlayEconomy},
        {"autoPlayTechnology", autoPlayTechnology},
        {"autoPlayPolicies", autoPlayPolicies},
        {"autoPlayReligion", autoPlayReligion},
        {"autoPlayDiplomacy", autoPlayDiplomacy}
    };
}

GameSettings::GameSettingsAutoPlay GameSettings::GameSettingsAutoPlay::fromJson(
    const nlohmann::json& j) {
    GameSettingsAutoPlay ap;
    if (!j.is_object()) return ap;
    ap.showAutoPlayButton = readBool(j, "showAutoPlayButton", ap.showAutoPlayButton);
    ap.autoPlayUntilEnd = readBool(j, "autoPlayUntilEnd", ap.autoPlayUntilEnd);
    ap.autoPlayMaxTurns = readInt(j, "autoPlayMaxTurns", ap.autoPlayMaxTurns);
    ap.fullAutoPlayAI = readBool(j, "fullAutoPlayAI", ap.fullAutoPlayAI);
    ap.autoPlayMilitary = readBool(j, "autoPlayMilitary", ap.autoPlayMilitary);
    ap.autoPlayCivilian = readBool(j, "autoPlayCivilian", ap.autoPlayCivilian);
    ap.autoPlayEconomy = readBool(j, "autoPlayEconomy", ap.autoPlayEconomy);
    ap.autoPlayTechnology = readBool(j, "autoPlayTechnology", ap.autoPlayTechnology);
    ap.autoPlayPolicies = readBool(j, "autoPlayPolicies", ap.autoPlayPolicies);
    ap.autoPlayReligion = readBool(j, "autoPlayReligion", ap.autoPlayReligion);
    ap.autoPlayDiplomacy = readBool(j, "autoPlayDiplomacy", ap.autoPlayDiplomacy);
    return ap;
}

//endregion

//region GameSettings::GameSettingsMultiplayer

nlohmann::json GameSettings::GameSettingsMultiplayer::Friend::toJson() const {
    return nlohmann::json{{"name", name}, {"playerID", playerID}};
}

GameSettings::GameSettingsMultiplayer::Friend
GameSettings::GameSettingsMultiplayer::Friend::fromJson(const nlohmann::json& j) {
    Friend f;
    if (!j.is_object()) return f;
    f.name = readString(j, "name", "");
    f.playerID = readString(j, "playerID", "");
    return f;
}

nlohmann::json GameSettings::GameSettingsMultiplayer::SoundSetting::toJson() const {
    return nlohmann::json{{"fileName", fileName}};
}

GameSettings::GameSettingsMultiplayer::SoundSetting
GameSettings::GameSettingsMultiplayer::SoundSetting::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return SoundSetting(j.get<std::string>());
    }
    if (j.is_object() && j.contains("fileName") && j.at("fileName").is_string()) {
        return SoundSetting(j.at("fileName").get<std::string>());
    }
    return Silent();
}

void GameSettings::GameSettingsMultiplayer::setUserId(const std::string& value) {
    if (!userId_.empty() && userId_ != value) {
        triggerChatWebSocketRestart(true);
    }
    userId_ = value;
}

std::optional<std::string> GameSettings::GameSettingsMultiplayer::getPassword(
    const std::string& serverUrl) const {
    if (const auto* ptr = passwords_.getPtr(serverUrl)) {
        return *ptr;
    }
    return std::nullopt;
}

std::optional<std::string>
GameSettings::GameSettingsMultiplayer::getCurrentServerPassword() const {
    return getPassword(server_);
}

void GameSettings::GameSettingsMultiplayer::setCurrentServerPassword(const std::string& password) {
    const auto* oldPassword = passwords_.getPtr(server_);
    if (oldPassword != nullptr && *oldPassword != password) {
        triggerChatWebSocketRestart(true);
    }
    passwords_.insertOrAssign(server_, password);
}

void GameSettings::GameSettingsMultiplayer::setServer(const std::string& value) {
    if (server_ != value) {
        server_ = value;
        triggerChatWebSocketRestart(true);
    }
}

std::string GameSettings::GameSettingsMultiplayer::getAuthHeader() const {
    const std::string serverPassword = getCurrentServerPassword().value_or("");
    const std::string preEncodedAuthValue = userId_ + ":" + serverPassword;
    return "Basic " + base64Encode(preEncodedAuthValue);
}

void GameSettings::GameSettingsMultiplayer::setChatWebSocketRestartCallback(
    ChatRestartCallback callback) {
    std::lock_guard<std::mutex> lock(settingsHooksMutex());
    chatRestartSlot() = std::move(callback);
}

bool GameSettings::GameSettingsMultiplayer::operator==(
    const GameSettingsMultiplayer& other) const {
    return userId_ == other.userId_ &&
           passwords_ == other.passwords_ &&
           userName == other.userName &&
           server_ == other.server_ &&
           friendList == other.friendList &&
           turnCheckerEnabled == other.turnCheckerEnabled &&
           turnCheckerPersistentNotificationEnabled ==
               other.turnCheckerPersistentNotificationEnabled &&
           turnCheckerDelay == other.turnCheckerDelay &&
           statusButtonInSinglePlayer == other.statusButtonInSinglePlayer &&
           currentGameRefreshDelay == other.currentGameRefreshDelay &&
           allGameRefreshDelay == other.allGameRefreshDelay &&
           currentGameTurnNotificationSound == other.currentGameTurnNotificationSound &&
           otherGameTurnNotificationSound == other.otherGameTurnNotificationSound &&
           hideDropboxWarning == other.hideDropboxWarning;
}

nlohmann::json GameSettings::GameSettingsMultiplayer::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["userId"] = userId_;

    nlohmann::json pwObj = nlohmann::json::object();
    for (const auto& [url, pw] : passwords_) {
        pwObj[url] = pw;
    }
    j["passwords"] = std::move(pwObj);

    j["userName"] = userName;
    j["server"] = server_;

    nlohmann::json friendsArr = nlohmann::json::array();
    for (const auto& f : friendList) {
        friendsArr.push_back(f.toJson());
    }
    j["friendList"] = std::move(friendsArr);

    j["turnCheckerEnabled"] = turnCheckerEnabled;
    j["turnCheckerPersistentNotificationEnabled"] = turnCheckerPersistentNotificationEnabled;
    j["turnCheckerDelay"] = formatIsoDuration(turnCheckerDelay);
    j["statusButtonInSinglePlayer"] = statusButtonInSinglePlayer;
    j["currentGameRefreshDelay"] = formatIsoDuration(currentGameRefreshDelay);
    j["allGameRefreshDelay"] = formatIsoDuration(allGameRefreshDelay);
    j["currentGameTurnNotificationSound"] = currentGameTurnNotificationSound.toJson();
    j["otherGameTurnNotificationSound"] = otherGameTurnNotificationSound.toJson();
    j["hideDropboxWarning"] = hideDropboxWarning;
    return j;
}

GameSettings::GameSettingsMultiplayer GameSettings::GameSettingsMultiplayer::fromJson(
    const nlohmann::json& j) {
    GameSettingsMultiplayer mp;
    if (!j.is_object()) return mp;

    if (j.contains("userId") && j.at("userId").is_string()) {
        mp.userId_ = j.at("userId").get<std::string>();
    }
    if (j.contains("passwords") && j.at("passwords").is_object()) {
        const auto& pwObj = j.at("passwords");
        for (auto it = pwObj.begin(); it != pwObj.end(); ++it) {
            if (it.value().is_string()) {
                mp.passwords_.insertOrAssign(it.key(), it.value().get<std::string>());
            }
        }
    }
    mp.userName = readString(j, "userName", mp.userName);
    if (j.contains("server") && j.at("server").is_string()) {
        mp.server_ = j.at("server").get<std::string>();
    }
    if (j.contains("friendList") && j.at("friendList").is_array()) {
        mp.friendList.clear();
        for (const auto& elem : j.at("friendList")) {
            mp.friendList.push_back(Friend::fromJson(elem));
        }
    }
    mp.turnCheckerEnabled = readBool(j, "turnCheckerEnabled", mp.turnCheckerEnabled);
    mp.turnCheckerPersistentNotificationEnabled = readBool(
        j, "turnCheckerPersistentNotificationEnabled", mp.turnCheckerPersistentNotificationEnabled);
    mp.turnCheckerDelay = readDuration(j, "turnCheckerDelay", mp.turnCheckerDelay);
    mp.statusButtonInSinglePlayer =
        readBool(j, "statusButtonInSinglePlayer", mp.statusButtonInSinglePlayer);
    mp.currentGameRefreshDelay =
        readDuration(j, "currentGameRefreshDelay", mp.currentGameRefreshDelay);
    mp.allGameRefreshDelay = readDuration(j, "allGameRefreshDelay", mp.allGameRefreshDelay);
    if (j.contains("currentGameTurnNotificationSound")) {
        mp.currentGameTurnNotificationSound =
            SoundSetting::fromJson(j.at("currentGameTurnNotificationSound"));
    }
    if (j.contains("otherGameTurnNotificationSound")) {
        mp.otherGameTurnNotificationSound =
            SoundSetting::fromJson(j.at("otherGameTurnNotificationSound"));
    }
    mp.hideDropboxWarning = readBool(j, "hideDropboxWarning", mp.hideDropboxWarning);
    return mp;
}

//endregion

//region GameSettings enum helpers

const std::string& GameSettings::automaticPromotionsName(AutomaticPromotions value) {
    static const std::string kAll = "ForAllUnits";
    static const std::string kAuto = "ForAutomatedUnits";
    static const std::string kOff = "Off";
    switch (value) {
        case AutomaticPromotions::ForAllUnits: return kAll;
        case AutomaticPromotions::ForAutomatedUnits: return kAuto;
        case AutomaticPromotions::Off: return kOff;
    }
    return kOff;
}

const std::string& GameSettings::automaticPromotionsLabel(AutomaticPromotions value) {
    static const std::string kAll = "For all units";
    static const std::string kAuto = "For automated units";
    static const std::string kOff = "Off";
    switch (value) {
        case AutomaticPromotions::ForAllUnits: return kAll;
        case AutomaticPromotions::ForAutomatedUnits: return kAuto;
        case AutomaticPromotions::Off: return kOff;
    }
    return kOff;
}

std::optional<GameSettings::AutomaticPromotions> GameSettings::automaticPromotionsFromName(
    std::string_view name) {
    if (name == "ForAllUnits") return AutomaticPromotions::ForAllUnits;
    if (name == "ForAutomatedUnits") return AutomaticPromotions::ForAutomatedUnits;
    if (name == "Off") return AutomaticPromotions::Off;
    return std::nullopt;
}

const std::string& GameSettings::longPressIndicatorName(LongPressIndicatorSetting value) {
    static const std::string kDefault = "Default";
    static const std::string kOff = "Off";
    static const std::string kOn = "On";
    static const std::string kDebug = "Debug";
    switch (value) {
        case LongPressIndicatorSetting::Default: return kDefault;
        case LongPressIndicatorSetting::Off: return kOff;
        case LongPressIndicatorSetting::On: return kOn;
        case LongPressIndicatorSetting::Debug: return kDebug;
    }
    return kDefault;
}

std::optional<GameSettings::LongPressIndicatorSetting> GameSettings::longPressIndicatorFromName(
    std::string_view name) {
    if (name == "Default") return LongPressIndicatorSetting::Default;
    if (name == "Off") return LongPressIndicatorSetting::Off;
    if (name == "On") return LongPressIndicatorSetting::On;
    if (name == "Debug") return LongPressIndicatorSetting::Debug;
    return std::nullopt;
}

bool GameSettings::longPressIndicatorToBoolean(LongPressIndicatorSetting value) {
    return value == LongPressIndicatorSetting::On ||
           (gdx::Gdx::app().getType() == gdx::ApplicationType::Desktop &&
            value == LongPressIndicatorSetting::Default);
}

GameSettings::LongPressIndicatorSetting GameSettings::longPressIndicatorOf(bool enabled) {
    return enabled ? LongPressIndicatorSetting::On : LongPressIndicatorSetting::Off;
}

const std::string& GameSettings::widgetPositionName(WidgetPosition value) {
    static const std::string kRight = "Right";
    static const std::string kBottom = "Bottom";
    switch (value) {
        case WidgetPosition::Right: return kRight;
        case WidgetPosition::Bottom: return kBottom;
    }
    return kRight;
}

const std::string& GameSettings::widgetPositionLabel(WidgetPosition value) {
    static const std::string kRight = "Right, above minimap";
    static const std::string kBottom = "Bottom, left of minimap";
    switch (value) {
        case WidgetPosition::Right: return kRight;
        case WidgetPosition::Bottom: return kBottom;
    }
    return kRight;
}

std::optional<GameSettings::WidgetPosition> GameSettings::widgetPositionFromName(
    std::string_view name) {
    if (name == "Right") return WidgetPosition::Right;
    if (name == "Bottom") return WidgetPosition::Bottom;
    return std::nullopt;
}

const std::string& GameSettings::pathfindingAlgorithmName(PathfindingAlgorithm value) {
    static const std::string kClassic = "ClassicPathfinding";
    static const std::string kAStar = "AStarPathfinding";
    switch (value) {
        case PathfindingAlgorithm::ClassicPathfinding: return kClassic;
        case PathfindingAlgorithm::AStarPathfinding: return kAStar;
    }
    return kClassic;
}

std::optional<GameSettings::PathfindingAlgorithm> GameSettings::pathfindingAlgorithmFromName(
    std::string_view name) {
    if (name == "ClassicPathfinding") return PathfindingAlgorithm::ClassicPathfinding;
    if (name == "AStarPathfinding") return PathfindingAlgorithm::AStarPathfinding;
    return std::nullopt;
}

const std::string& GameSettings::nationPickerListModeName(NationPickerListMode value) {
    static const std::string kIcons = "Icons";
    static const std::string kList = "List";
    switch (value) {
        case NationPickerListMode::Icons: return kIcons;
        case NationPickerListMode::List: return kList;
    }
    return kList;
}

std::optional<GameSettings::NationPickerListMode> GameSettings::nationPickerListModeFromName(
    std::string_view name) {
    if (name == "Icons") return NationPickerListMode::Icons;
    if (name == "List") return NationPickerListMode::List;
    return std::nullopt;
}

const std::string& GameSettings::screenSizeName(ScreenSize value) {
    static const std::string kAuto = "Auto";
    static const std::string kMicro = "Micro";
    static const std::string kTiny = "Tiny";
    static const std::string kSmall = "Small";
    static const std::string kMedium = "Medium";
    static const std::string kLarge = "Large";
    static const std::string kHuge = "Huge";
    static const std::string kFullHD = "FullHD";
    static const std::string kQuadHD = "QuadHD";
    switch (value) {
        case ScreenSize::Auto: return kAuto;
        case ScreenSize::Micro: return kMicro;
        case ScreenSize::Tiny: return kTiny;
        case ScreenSize::Small: return kSmall;
        case ScreenSize::Medium: return kMedium;
        case ScreenSize::Large: return kLarge;
        case ScreenSize::Huge: return kHuge;
        case ScreenSize::FullHD: return kFullHD;
        case ScreenSize::QuadHD: return kQuadHD;
    }
    return kSmall;
}

std::optional<GameSettings::ScreenSize> GameSettings::screenSizeFromName(std::string_view name) {
    for (ScreenSize sz : allScreenSizes()) {
        if (screenSizeName(sz) == name) {
            return sz;
        }
    }
    return std::nullopt;
}

const std::array<GameSettings::ScreenSize, 9>& GameSettings::allScreenSizes() {
    static const std::array<ScreenSize, 9> kSizes = {
        ScreenSize::Auto,
        ScreenSize::Micro,
        ScreenSize::Tiny,
        ScreenSize::Small,
        ScreenSize::Medium,
        ScreenSize::Large,
        ScreenSize::Huge,
        ScreenSize::FullHD,
        ScreenSize::QuadHD
    };
    return kSizes;
}

float GameSettings::screenSizeVirtualWidth(ScreenSize value) {
    switch (value) {
        case ScreenSize::Auto: return 0.0f;
        case ScreenSize::Micro: return 630.0f;
        case ScreenSize::Tiny: return 750.0f;
        case ScreenSize::Small: return 900.0f;
        case ScreenSize::Medium: return 1050.0f;
        case ScreenSize::Large: return 1200.0f;
        case ScreenSize::Huge: return 1500.0f;
        case ScreenSize::FullHD: return 1920.0f;
        case ScreenSize::QuadHD: return 2560.0f;
    }
    return 900.0f;
}

float GameSettings::screenSizeVirtualHeight(ScreenSize value) {
    switch (value) {
        case ScreenSize::Auto: return 0.0f;
        case ScreenSize::Micro: return 420.0f;
        case ScreenSize::Tiny: return 500.0f;
        case ScreenSize::Small: return 600.0f;
        case ScreenSize::Medium: return 700.0f;
        case ScreenSize::Large: return 800.0f;
        case ScreenSize::Huge: return 1000.0f;
        case ScreenSize::FullHD: return 1280.0f;
        case ScreenSize::QuadHD: return 1707.0f;
    }
    return 600.0f;
}

float GameSettings::screenSizeGetWidth(ScreenSize value) {
    if (value == ScreenSize::Auto) {
        return screenSizeVirtualWidth(guessScreenSize());
    }
    return screenSizeVirtualWidth(value);
}

float GameSettings::screenSizeGetHeight(ScreenSize value) {
    if (value == ScreenSize::Auto) {
        return screenSizeVirtualHeight(guessScreenSize());
    }
    return screenSizeVirtualHeight(value);
}

GameSettings::ScreenSize GameSettings::guessScreenSize() {
    const auto mode = gdx::Gdx::graphics().getDisplayMode();
    const auto appType = gdx::Gdx::app().getType();

    float ppiX = 96.0f;
    float ppiY = 96.0f;
    DisplayPpiProvider ppiProvider;
    {
        std::lock_guard<std::mutex> lock(settingsHooksMutex());
        ppiProvider = displayPpiSlot();
    }
    if (ppiProvider) {
        auto [x, y] = ppiProvider();
        if (x > 0.0f) ppiX = x;
        if (y > 0.0f) ppiY = y;
    } else {
        const float density = gdx::Gdx::graphics().getDensity();
        const float basePpi = (appType != gdx::ApplicationType::Desktop) ? 160.0f : 96.0f;
        if (density > 0.0f) {
            ppiX = density * basePpi;
            ppiY = density * basePpi;
        }
    }

    const float shorterSideInches = std::min(static_cast<float>(mode.width) / ppiX,
                                             static_cast<float>(mode.height) / ppiY);
    const float unitsPerInch = (appType != gdx::ApplicationType::Desktop) ? 230.0f : 100.0f;
    const float targetVirtualHeight = shorterSideInches * unitsPerInch;

    ScreenSize best = ScreenSize::Small;
    float bestDiff = std::numeric_limits<float>::infinity();
    for (ScreenSize candidate : allScreenSizes()) {
        if (candidate == ScreenSize::Auto) continue;
        const float diff = std::fabs(screenSizeVirtualHeight(candidate) - targetVirtualHeight);
        if (diff < bestDiff) {
            bestDiff = diff;
            best = candidate;
        }
    }
    return best;
}

//endregion

//region GameSettings lifecycle and methods

GameSettings::GameSettings() {
    // 26 = Android Oreo. Older Android versions may display a permanent icon in the notification bar.
    if (gdx::Gdx::isInitialized() &&
        gdx::Gdx::app().getType() == gdx::ApplicationType::Android) {
        AndroidSdkVersionProvider sdkProvider;
        {
            std::lock_guard<std::mutex> lock(settingsHooksMutex());
            sdkProvider = androidSdkVersionSlot();
        }
        if (sdkProvider) {
            const int sdkVersion = sdkProvider();
            if (sdkVersion > 0 && sdkVersion < 26) {
                multiplayer.turnCheckerPersistentNotificationEnabled = false;
            }
        }
    }
}

GameSettings::GameSettings(const GameSettings& other) = default;
GameSettings& GameSettings::operator=(const GameSettings& other) = default;
GameSettings::GameSettings(GameSettings&& other) noexcept = default;
GameSettings& GameSettings::operator=(GameSettings&& other) noexcept = default;
GameSettings::~GameSettings() = default;

bool GameSettings::isAlternativeRenderingEnabled() const {
    if (alternativeRendering.has_value()) {
        return *alternativeRendering;
    }
    GpuRendererProvider provider;
    {
        std::lock_guard<std::mutex> lock(settingsHooksMutex());
        provider = gpuRendererSlot();
    }
    if (provider) {
        return provider() == "Mali-G68";
    }
    return false;
}

void GameSettings::save() {
    if (!gdx::Gdx::isInitialized() ||
        gdx::Gdx::app().getType() == gdx::ApplicationType::HeadlessDesktop) {
        return;
    }
    refreshWindowSize();

    SaveCallback saveCb;
    {
        std::lock_guard<std::mutex> lock(settingsHooksMutex());
        saveCb = saveCallbackSlot();
    }
    if (saveCb) {
        saveCb(*this);
    } else {
        gdx::Gdx::files().local(kSettingsFileName).writeString(
            gdx::JsonParser::prettyPrint(toJson()), false, "UTF-8");
    }
}

void GameSettings::refreshWindowSize() {
    if (isFreshlyCreated || !gdx::Gdx::isInitialized() ||
        gdx::Gdx::app().getType() != gdx::ApplicationType::Desktop) {
        return;
    }
    HasUserSelectableSizeCallback selectableCb;
    {
        std::lock_guard<std::mutex> lock(settingsHooksMutex());
        selectableCb = hasUserSelectableSizeSlot();
    }
    const bool userSelectable = selectableCb ? selectableCb(screenMode) : (screenMode == 0);
    if (!userSelectable) {
        return;
    }
    windowState = WindowState::current();
}

bool GameSettings::addCompletedTutorialTask(const std::string& tutorialTask) {
    if (!tutorialTasksCompleted.add(tutorialTask)) {
        return false;
    }
    TutorialTaskCompletedCallback completedCb;
    {
        std::lock_guard<std::mutex> lock(settingsHooksMutex());
        completedCb = tutorialTaskCompletedSlot();
    }
    if (completedCb) {
        completedCb();
    }
    save();
    return true;
}

void GameSettings::updateLocaleFromLanguage() {
    locale = getLocale(language);
}

int GameSettings::getFontSize() const {
    return static_cast<int>(kOriginalFontSize * fontSizeMultiplier);
}

const Locale& GameSettings::getCurrentLocale() {
    if (!locale.has_value()) {
        updateLocaleFromLanguage();
    }
    return *locale;
}

LocaleCollator GameSettings::getCollatorFromLocale() {
    return LocaleCollator(getCurrentLocale());
}

DecimalFormat GameSettings::getAndModifyCurrentNumberFormat(
    const std::function<void(DecimalFormat&)>& block) {
    DecimalFormat formatter = DecimalFormat::forLocale(getCurrentLocale());
    if (block) {
        block(formatter);
    }
    return formatter;
}

std::string GameSettings::getCurrentPercentPattern() {
    const std::string pattern = DecimalFormat::percentInstance(getCurrentLocale()).toPattern();
    return pattern.empty() ? std::string("0%") : pattern;
}

void GameSettings::setSaveCallback(SaveCallback callback) {
    std::lock_guard<std::mutex> lock(settingsHooksMutex());
    saveCallbackSlot() = std::move(callback);
}

void GameSettings::setHasUserSelectableSizeCallback(HasUserSelectableSizeCallback callback) {
    std::lock_guard<std::mutex> lock(settingsHooksMutex());
    hasUserSelectableSizeSlot() = std::move(callback);
}

void GameSettings::setOnTutorialTaskCompletedCallback(TutorialTaskCompletedCallback callback) {
    std::lock_guard<std::mutex> lock(settingsHooksMutex());
    tutorialTaskCompletedSlot() = std::move(callback);
}

void GameSettings::setGpuRendererProvider(GpuRendererProvider provider) {
    std::lock_guard<std::mutex> lock(settingsHooksMutex());
    gpuRendererSlot() = std::move(provider);
}

void GameSettings::setAndroidSdkVersionProvider(AndroidSdkVersionProvider provider) {
    std::lock_guard<std::mutex> lock(settingsHooksMutex());
    androidSdkVersionSlot() = std::move(provider);
}

void GameSettings::setDisplayPpiProvider(DisplayPpiProvider provider) {
    std::lock_guard<std::mutex> lock(settingsHooksMutex());
    displayPpiSlot() = std::move(provider);
}

bool GameSettings::operator==(const GameSettings& other) const {
    const bool setupsEqual =
        (!lastGameSetup && !other.lastGameSetup) ||
        (lastGameSetup && other.lastGameSetup && *lastGameSetup == *other.lastGameSetup);

    return screenSize == other.screenSize &&
           displayOrientation == other.displayOrientation &&
           screenMode == other.screenMode &&
           mapAutoScroll == other.mapAutoScroll &&
           mapPanningSpeed == other.mapPanningSpeed &&
           tileSet == other.tileSet &&
           unitSet == other.unitSet &&
           skin == other.skin &&
           notificationScroll == other.notificationScroll &&
           showMinimap == other.showMinimap &&
           showTutorials == other.showTutorials &&
           tutorialsShown == other.tutorialsShown &&
           tutorialTasksCompleted == other.tutorialTasksCompleted &&
           showLongPressIndicators == other.showLongPressIndicators &&
           showZoomButtons == other.showZoomButtons &&
           forbidPopupClickBehindToClose == other.forbidPopupClickBehindToClose &&
           useCirclesToIndicateMovableTiles == other.useCirclesToIndicateMovableTiles &&
           pediaUnitArtSize == other.pediaUnitArtSize &&
           tileInfoPosition == other.tileInfoPosition &&
           showUnitMovements == other.showUnitMovements &&
           showSettlersSuggestedCityLocations == other.showSettlersSuggestedCityLocations &&
           showTileYields == other.showTileYields &&
           showWorkedTiles == other.showWorkedTiles &&
           showResourcesAndImprovements == other.showResourcesAndImprovements &&
           showPixelImprovements == other.showPixelImprovements &&
           unitIconOpacity == other.unitIconOpacity &&
           continuousRendering == other.continuousRendering &&
           alternativeRendering == other.alternativeRendering &&
           unitMovementButtonAnimation == other.unitMovementButtonAnimation &&
           unitActionsTableAnimation == other.unitActionsTableAnimation &&
           checkForDueUnits == other.checkForDueUnits &&
           checkForDueUnitsCycles == other.checkForDueUnitsCycles &&
           smallUnitButton == other.smallUnitButton &&
           autoUnitCycle == other.autoUnitCycle &&
           alternateUnitCycleOrder == other.alternateUnitCycleOrder &&
           singleTapMove == other.singleTapMove &&
           longTapMove == other.longTapMove &&
           orderTradeOffersByAmount == other.orderTradeOffersByAmount &&
           confirmNextTurn == other.confirmNextTurn &&
           notificationsLogMaxTurns == other.notificationsLogMaxTurns &&
           autoAssignCityProduction == other.autoAssignCityProduction &&
           autoBuildingRoads == other.autoBuildingRoads &&
           automatedWorkersReplaceImprovements == other.automatedWorkersReplaceImprovements &&
           stopAutomatedWorkersRemoveVegetation == other.stopAutomatedWorkersRemoveVegetation &&
           automatedUnitsMoveOnTurnStart == other.automatedUnitsMoveOnTurnStart &&
           automatedUnitsCanUpgrade == other.automatedUnitsCanUpgrade &&
           automatedUnitsChoosePromotions == other.automatedUnitsChoosePromotions &&
           automaticPromotions == other.automaticPromotions &&
           citiesAutoBombardAtEndOfTurn == other.citiesAutoBombardAtEndOfTurn &&
           autoAssignSpecialistsInNewCities == other.autoAssignSpecialistsInNewCities &&
           autoPlay == other.autoPlay &&
           language == other.language &&
           soundEffectsVolume == other.soundEffectsVolume &&
           citySoundsVolume == other.citySoundsVolume &&
           musicVolume == other.musicVolume &&
           voicesVolume == other.voicesVolume &&
           pauseBetweenTracks == other.pauseBetweenTracks &&
           multiplayer == other.multiplayer &&
           keyBindings == other.keyBindings &&
           maxAutosavesStored == other.maxAutosavesStored &&
           turnsBetweenAutosaves == other.turnsBetweenAutosaves &&
           androidCutout == other.androidCutout &&
           androidHideSystemUi == other.androidHideSystemUi &&
           fontFamilyData == other.fontFamilyData &&
           fontSizeMultiplier == other.fontSizeMultiplier &&
           longPressDelay == other.longPressDelay &&
           multiTapInterval == other.multiTapInterval &&
           maxWorldZoomOut == other.maxWorldZoomOut &&
           enableEasterEggs == other.enableEasterEggs &&
           enlargeSelectedNotification == other.enlargeSelectedNotification &&
           useAStarPathfinding == other.useAStarPathfinding &&
           minimapSize == other.minimapSize &&
           windowState == other.windowState &&
           isFreshlyCreated == other.isFreshlyCreated &&
           visualMods == other.visualMods &&
           showAutosaves == other.showAutosaves &&
           overview == other.overview &&
           setupsEqual &&
           nationPickerListMode == other.nationPickerListMode &&
           keepConsoleOpen == other.keepConsoleOpen &&
           consoleCommandHistory == other.consoleCommandHistory &&
           version == other.version;
}

nlohmann::json GameSettings::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    // Display
    j["screenSize"] = screenSizeName(screenSize);
    j["displayOrientation"] = screenOrientationName(displayOrientation);
    j["screenMode"] = screenMode;
    j["mapAutoScroll"] = mapAutoScroll;
    j["mapPanningSpeed"] = mapPanningSpeed;

    j["tileSet"] = tileSet;
    if (unitSet.has_value()) {
        j["unitSet"] = *unitSet;
    } else {
        j["unitSet"] = nullptr;
    }
    j["skin"] = skin;

    j["notificationScroll"] = notificationScroll;
    j["showMinimap"] = showMinimap;
    j["showTutorials"] = showTutorials;
    j["tutorialsShown"] = tutorialsShown.toVector();
    j["tutorialTasksCompleted"] = tutorialTasksCompleted.toVector();

    j["showLongPressIndicators"] = longPressIndicatorName(showLongPressIndicators);
    j["showZoomButtons"] = showZoomButtons;
    j["forbidPopupClickBehindToClose"] = forbidPopupClickBehindToClose;
    j["useCirclesToIndicateMovableTiles"] = useCirclesToIndicateMovableTiles;
    j["pediaUnitArtSize"] = pediaUnitArtSize;
    j["tileInfoPosition"] = widgetPositionName(tileInfoPosition);

    j["showUnitMovements"] = showUnitMovements;
    j["showSettlersSuggestedCityLocations"] = showSettlersSuggestedCityLocations;
    j["showTileYields"] = showTileYields;
    j["showWorkedTiles"] = showWorkedTiles;
    j["showResourcesAndImprovements"] = showResourcesAndImprovements;
    j["showPixelImprovements"] = showPixelImprovements;
    j["unitIconOpacity"] = unitIconOpacity;

    j["continuousRendering"] = continuousRendering;
    if (alternativeRendering.has_value()) {
        j["alternativeRendering"] = *alternativeRendering;
    }

    j["unitMovementButtonAnimation"] = unitMovementButtonAnimation;
    j["unitActionsTableAnimation"] = unitActionsTableAnimation;

    // Gameplay
    j["checkForDueUnits"] = checkForDueUnits;
    j["checkForDueUnitsCycles"] = checkForDueUnitsCycles;
    j["smallUnitButton"] = smallUnitButton;
    j["autoUnitCycle"] = autoUnitCycle;
    j["alternateUnitCycleOrder"] = alternateUnitCycleOrder;
    j["singleTapMove"] = singleTapMove;
    j["longTapMove"] = longTapMove;
    j["orderTradeOffersByAmount"] = orderTradeOffersByAmount;
    j["confirmNextTurn"] = confirmNextTurn;
    j["notificationsLogMaxTurns"] = notificationsLogMaxTurns;

    // Automation
    j["autoAssignCityProduction"] = autoAssignCityProduction;
    j["autoBuildingRoads"] = autoBuildingRoads;
    j["automatedWorkersReplaceImprovements"] = automatedWorkersReplaceImprovements;
    j["stopAutomatedWorkersRemoveVegetation"] = stopAutomatedWorkersRemoveVegetation;
    j["automatedUnitsMoveOnTurnStart"] = automatedUnitsMoveOnTurnStart;
    j["automatedUnitsCanUpgrade"] = automatedUnitsCanUpgrade;
    j["automatedUnitsChoosePromotions"] = automatedUnitsChoosePromotions;
    j["automaticPromotions"] = automaticPromotionsName(automaticPromotions);
    j["citiesAutoBombardAtEndOfTurn"] = citiesAutoBombardAtEndOfTurn;
    j["autoAssignSpecialistsInNewCities"] = autoAssignSpecialistsInNewCities;
    j["autoPlay"] = autoPlay.toJson();

    // Language (locale is transient and excluded)
    j["language"] = language;

    // Sound
    j["soundEffectsVolume"] = soundEffectsVolume;
    j["citySoundsVolume"] = citySoundsVolume;
    j["musicVolume"] = musicVolume;
    j["voicesVolume"] = voicesVolume;
    j["pauseBetweenTracks"] = pauseBetweenTracks;

    // Multiplayer
    j["multiplayer"] = multiplayer.toJson();

    // Keyboard
    j["keyBindings"] = keyBindings.toJson();

    // Advanced
    j["maxAutosavesStored"] = maxAutosavesStored;
    j["turnsBetweenAutosaves"] = turnsBetweenAutosaves;
    j["androidCutout"] = androidCutout;
    j["androidHideSystemUi"] = androidHideSystemUi;
    j["fontFamilyData"] = fontFamilyData.toJson();
    j["fontSizeMultiplier"] = fontSizeMultiplier;
    j["longPressDelay"] = longPressDelay;
    j["multiTapInterval"] = multiTapInterval;
    j["maxWorldZoomOut"] = maxWorldZoomOut;
    j["enableEasterEggs"] = enableEasterEggs;
    j["enlargeSelectedNotification"] = enlargeSelectedNotification;
    j["useAStarPathfinding"] = useAStarPathfinding;

    // Not in OptionsPopup
    j["minimapSize"] = minimapSize;
    j["windowState"] = windowState.toJson();
    j["isFreshlyCreated"] = isFreshlyCreated;
    j["visualMods"] = visualMods.toVector();
    j["showAutosaves"] = showAutosaves;
    j["overview"] = overview.toJson();
    if (lastGameSetup) {
        j["lastGameSetup"] = lastGameSetup->toJson();
    }
    j["nationPickerListMode"] = nationPickerListModeName(nationPickerListMode);
    j["keepConsoleOpen"] = keepConsoleOpen;
    j["consoleCommandHistory"] = consoleCommandHistory;

    if (version.has_value()) {
        j["version"] = *version;
    }

    return j;
}

GameSettings GameSettings::fromJson(const nlohmann::json& j) {
    GameSettings s;
    if (!j.is_object()) {
        return s;
    }

    // Display
    if (j.contains("screenSize") && j.at("screenSize").is_string()) {
        if (auto parsed = screenSizeFromName(j.at("screenSize").get<std::string>())) {
            s.screenSize = *parsed;
        }
    }
    if (j.contains("displayOrientation") && j.at("displayOrientation").is_string()) {
        if (auto parsed =
                screenOrientationFromName(j.at("displayOrientation").get<std::string>())) {
            s.displayOrientation = *parsed;
        }
    }
    s.screenMode = readInt(j, "screenMode", s.screenMode);
    s.mapAutoScroll = readBool(j, "mapAutoScroll", s.mapAutoScroll);
    s.mapPanningSpeed = readFloat(j, "mapPanningSpeed", s.mapPanningSpeed);

    s.tileSet = readString(j, "tileSet", s.tileSet);
    if (j.contains("unitSet")) {
        const auto& us = j.at("unitSet");
        if (us.is_null()) {
            s.unitSet = std::nullopt;
        } else if (us.is_string()) {
            s.unitSet = us.get<std::string>();
        }
    }
    s.skin = readString(j, "skin", s.skin);

    s.notificationScroll = readString(j, "notificationScroll", s.notificationScroll);
    s.showMinimap = readBool(j, "showMinimap", s.showMinimap);
    s.showTutorials = readBool(j, "showTutorials", s.showTutorials);
    if (j.contains("tutorialsShown") && j.at("tutorialsShown").is_array()) {
        s.tutorialsShown.clear();
        for (const auto& elem : j.at("tutorialsShown")) {
            if (elem.is_string()) s.tutorialsShown.add(elem.get<std::string>());
        }
    }
    if (j.contains("tutorialTasksCompleted") && j.at("tutorialTasksCompleted").is_array()) {
        s.tutorialTasksCompleted.clear();
        for (const auto& elem : j.at("tutorialTasksCompleted")) {
            if (elem.is_string()) s.tutorialTasksCompleted.add(elem.get<std::string>());
        }
    }

    if (j.contains("showLongPressIndicators") && j.at("showLongPressIndicators").is_string()) {
        if (auto parsed =
                longPressIndicatorFromName(j.at("showLongPressIndicators").get<std::string>())) {
            s.showLongPressIndicators = *parsed;
        }
    }
    s.showZoomButtons = readBool(j, "showZoomButtons", s.showZoomButtons);
    s.forbidPopupClickBehindToClose =
        readBool(j, "forbidPopupClickBehindToClose", s.forbidPopupClickBehindToClose);
    s.useCirclesToIndicateMovableTiles =
        readBool(j, "useCirclesToIndicateMovableTiles", s.useCirclesToIndicateMovableTiles);
    s.pediaUnitArtSize = readFloat(j, "pediaUnitArtSize", s.pediaUnitArtSize);
    if (j.contains("tileInfoPosition") && j.at("tileInfoPosition").is_string()) {
        if (auto parsed = widgetPositionFromName(j.at("tileInfoPosition").get<std::string>())) {
            s.tileInfoPosition = *parsed;
        }
    }

    s.showUnitMovements = readBool(j, "showUnitMovements", s.showUnitMovements);
    s.showSettlersSuggestedCityLocations =
        readBool(j, "showSettlersSuggestedCityLocations", s.showSettlersSuggestedCityLocations);
    s.showTileYields = readBool(j, "showTileYields", s.showTileYields);
    s.showWorkedTiles = readBool(j, "showWorkedTiles", s.showWorkedTiles);
    s.showResourcesAndImprovements =
        readBool(j, "showResourcesAndImprovements", s.showResourcesAndImprovements);
    s.showPixelImprovements = readBool(j, "showPixelImprovements", s.showPixelImprovements);
    s.unitIconOpacity = readFloat(j, "unitIconOpacity", s.unitIconOpacity);

    s.continuousRendering = readBool(j, "continuousRendering", s.continuousRendering);
    if (j.contains("alternativeRendering")) {
        const auto& ar = j.at("alternativeRendering");
        if (ar.is_boolean()) {
            s.alternativeRendering = ar.get<bool>();
        } else if (ar.is_null()) {
            s.alternativeRendering = std::nullopt;
        }
    }
    s.unitMovementButtonAnimation =
        readBool(j, "unitMovementButtonAnimation", s.unitMovementButtonAnimation);
    s.unitActionsTableAnimation =
        readBool(j, "unitActionsTableAnimation", s.unitActionsTableAnimation);

    // Gameplay
    s.checkForDueUnits = readBool(j, "checkForDueUnits", s.checkForDueUnits);
    s.checkForDueUnitsCycles = readBool(j, "checkForDueUnitsCycles", s.checkForDueUnitsCycles);
    s.smallUnitButton = readBool(j, "smallUnitButton", s.smallUnitButton);
    s.autoUnitCycle = readBool(j, "autoUnitCycle", s.autoUnitCycle);
    s.alternateUnitCycleOrder = readBool(j, "alternateUnitCycleOrder", s.alternateUnitCycleOrder);
    s.singleTapMove = readBool(j, "singleTapMove", s.singleTapMove);
    s.longTapMove = readBool(j, "longTapMove", s.longTapMove);
    s.orderTradeOffersByAmount =
        readBool(j, "orderTradeOffersByAmount", s.orderTradeOffersByAmount);
    s.confirmNextTurn = readBool(j, "confirmNextTurn", s.confirmNextTurn);
    s.notificationsLogMaxTurns = readInt(j, "notificationsLogMaxTurns", s.notificationsLogMaxTurns);

    // Automation
    s.autoAssignCityProduction =
        readBool(j, "autoAssignCityProduction", s.autoAssignCityProduction);
    s.autoBuildingRoads = readBool(j, "autoBuildingRoads", s.autoBuildingRoads);
    s.automatedWorkersReplaceImprovements =
        readBool(j, "automatedWorkersReplaceImprovements", s.automatedWorkersReplaceImprovements);
    s.stopAutomatedWorkersRemoveVegetation =
        readBool(j, "stopAutomatedWorkersRemoveVegetation", s.stopAutomatedWorkersRemoveVegetation);
    s.automatedUnitsMoveOnTurnStart =
        readBool(j, "automatedUnitsMoveOnTurnStart", s.automatedUnitsMoveOnTurnStart);
    s.automatedUnitsCanUpgrade =
        readBool(j, "automatedUnitsCanUpgrade", s.automatedUnitsCanUpgrade);
    s.automatedUnitsChoosePromotions =
        readBool(j, "automatedUnitsChoosePromotions", s.automatedUnitsChoosePromotions);
    if (j.contains("automaticPromotions") && j.at("automaticPromotions").is_string()) {
        if (auto parsed =
                automaticPromotionsFromName(j.at("automaticPromotions").get<std::string>())) {
            s.automaticPromotions = *parsed;
        }
    }
    s.citiesAutoBombardAtEndOfTurn =
        readBool(j, "citiesAutoBombardAtEndOfTurn", s.citiesAutoBombardAtEndOfTurn);
    s.autoAssignSpecialistsInNewCities =
        readBool(j, "autoAssignSpecialistsInNewCities", s.autoAssignSpecialistsInNewCities);
    if (j.contains("autoPlay") && j.at("autoPlay").is_object()) {
        s.autoPlay = GameSettingsAutoPlay::fromJson(j.at("autoPlay"));
    }

    // Language
    s.language = readString(j, "language", s.language);

    // Sound
    s.soundEffectsVolume = readFloat(j, "soundEffectsVolume", s.soundEffectsVolume);
    s.citySoundsVolume = readFloat(j, "citySoundsVolume", s.citySoundsVolume);
    s.musicVolume = readFloat(j, "musicVolume", s.musicVolume);
    s.voicesVolume = readFloat(j, "voicesVolume", s.voicesVolume);
    s.pauseBetweenTracks = readInt(j, "pauseBetweenTracks", s.pauseBetweenTracks);

    // Multiplayer
    if (j.contains("multiplayer") && j.at("multiplayer").is_object()) {
        s.multiplayer = GameSettingsMultiplayer::fromJson(j.at("multiplayer"));
    }

    // Keyboard
    if (j.contains("keyBindings") && j.at("keyBindings").is_object()) {
        s.keyBindings = KeyboardBindings::fromJson(j.at("keyBindings"));
    }

    // Advanced
    s.maxAutosavesStored = readInt(j, "maxAutosavesStored", s.maxAutosavesStored);
    s.turnsBetweenAutosaves = readInt(j, "turnsBetweenAutosaves", s.turnsBetweenAutosaves);
    s.androidCutout = readBool(j, "androidCutout", s.androidCutout);
    s.androidHideSystemUi = readBool(j, "androidHideSystemUi", s.androidHideSystemUi);
    if (j.contains("fontFamilyData") && j.at("fontFamilyData").is_object()) {
        s.fontFamilyData = FontFamilyData::fromJson(j.at("fontFamilyData"));
    }
    s.fontSizeMultiplier = readFloat(j, "fontSizeMultiplier", s.fontSizeMultiplier);
    s.longPressDelay = readFloat(j, "longPressDelay", s.longPressDelay);
    s.multiTapInterval = readFloat(j, "multiTapInterval", s.multiTapInterval);
    s.maxWorldZoomOut = readFloat(j, "maxWorldZoomOut", s.maxWorldZoomOut);
    s.enableEasterEggs = readBool(j, "enableEasterEggs", s.enableEasterEggs);
    s.enlargeSelectedNotification =
        readBool(j, "enlargeSelectedNotification", s.enlargeSelectedNotification);
    s.useAStarPathfinding = readBool(j, "useAStarPathfinding", s.useAStarPathfinding);

    // Not in OptionsPopup
    s.minimapSize = readInt(j, "minimapSize", s.minimapSize);
    if (j.contains("windowState") && j.at("windowState").is_object()) {
        s.windowState = WindowState::fromJson(j.at("windowState"));
    }
    s.isFreshlyCreated = readBool(j, "isFreshlyCreated", s.isFreshlyCreated);
    if (j.contains("visualMods") && j.at("visualMods").is_array()) {
        s.visualMods.clear();
        for (const auto& elem : j.at("visualMods")) {
            if (elem.is_string()) s.visualMods.add(elem.get<std::string>());
        }
    }
    s.showAutosaves = readBool(j, "showAutosaves", s.showAutosaves);
    if (j.contains("overview") && j.at("overview").is_object()) {
        s.overview = OverviewPersistableData::fromJson(j.at("overview"));
    }
    if (j.contains("lastGameSetup") && j.at("lastGameSetup").is_object()) {
        s.lastGameSetup =
            std::make_shared<GameSetupInfo>(GameSetupInfo::fromJson(j.at("lastGameSetup")));
    }
    if (j.contains("nationPickerListMode") && j.at("nationPickerListMode").is_string()) {
        if (auto parsed =
                nationPickerListModeFromName(j.at("nationPickerListMode").get<std::string>())) {
            s.nationPickerListMode = *parsed;
        }
    }
    s.keepConsoleOpen = readBool(j, "keepConsoleOpen", s.keepConsoleOpen);
    if (j.contains("consoleCommandHistory") && j.at("consoleCommandHistory").is_array()) {
        s.consoleCommandHistory.clear();
        for (const auto& elem : j.at("consoleCommandHistory")) {
            if (elem.is_string()) s.consoleCommandHistory.push_back(elem.get<std::string>());
        }
    }

    if (j.contains("version")) {
        const auto& v = j.at("version");
        if (v.is_number_integer()) {
            s.version = v.get<int>();
        } else if (v.is_number()) {
            s.version = static_cast<int>(v.get<double>());
        } else if (v.is_null()) {
            s.version = std::nullopt;
        }
    }

    return s;
}

//endregion

void to_json(nlohmann::json& j, const GameSettings& settings) {
    j = settings.toJson();
}

void from_json(const nlohmann::json& j, GameSettings& settings) {
    settings = GameSettings::fromJson(j);
}

void to_json(nlohmann::json& j, const GameSettings::WindowState& state) {
    j = state.toJson();
}

void from_json(const nlohmann::json& j, GameSettings::WindowState& state) {
    state = GameSettings::WindowState::fromJson(j);
}

void to_json(nlohmann::json& j, const GameSettings::GameSettingsAutoPlay& autoPlay) {
    j = autoPlay.toJson();
}

void from_json(const nlohmann::json& j, GameSettings::GameSettingsAutoPlay& autoPlay) {
    autoPlay = GameSettings::GameSettingsAutoPlay::fromJson(j);
}

void to_json(nlohmann::json& j, const GameSettings::GameSettingsMultiplayer& multiplayer) {
    j = multiplayer.toJson();
}

void from_json(const nlohmann::json& j, GameSettings::GameSettingsMultiplayer& multiplayer) {
    multiplayer = GameSettings::GameSettingsMultiplayer::fromJson(j);
}

void to_json(nlohmann::json& j, const FontFamilyData& font) {
    j = font.toJson();
}

void from_json(const nlohmann::json& j, FontFamilyData& font) {
    font = FontFamilyData::fromJson(j);
}

void to_json(nlohmann::json& j, const KeyboardBindings& bindings) {
    j = bindings.toJson();
}

void from_json(const nlohmann::json& j, KeyboardBindings& bindings) {
    bindings = KeyboardBindings::fromJson(j);
}

} // namespace unciv::models::metadata
