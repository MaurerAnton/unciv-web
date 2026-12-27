#include "unciv/ui/components/extensions/FormattingExtensions.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <cstdio>
#include <ctime>
#include <functional>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace unciv::ui::components::extensions {

namespace {

// U+23F3 hourglass glyph matching com.unciv.ui.components.fonts.Fonts.turn.
constexpr const char* kFontsTurnGlyph = "\xE2\x8F\xB3";

std::map<ChronoUnit, std::int64_t, std::greater<ChronoUnit>> durationToParts(
    gdx::Duration duration) {
    const std::int64_t totalSeconds =
        std::chrono::duration_cast<std::chrono::seconds>(duration).count();
    const std::int64_t totalMinutes = totalSeconds / 60;
    const std::int64_t totalHours = totalMinutes / 60;
    const std::int64_t totalDays = totalHours / 24;

    const std::int64_t secondsPart = totalSeconds % 60;
    const std::int64_t minutePart = totalMinutes % 60;
    const std::int64_t hourPart = totalHours % 24;

    std::map<ChronoUnit, std::int64_t, std::greater<ChronoUnit>> parts;
    parts[ChronoUnit::Seconds] = secondsPart;
    parts[ChronoUnit::Minutes] = minutePart;
    parts[ChronoUnit::Hours] = hourPart;
    parts[ChronoUnit::Days] = totalDays;
    return parts;
}

bool toLocalTm(std::time_t rawTime, std::tm& out) {
#if defined(_WIN32)
    return localtime_s(&out, &rawTime) == 0;
#else
    return localtime_r(&rawTime, &out) != nullptr;
#endif
}

// Civil date (year, month 1..12, day 1..31) to days since Unix epoch 1970-01-01.
// Howard Hinnant's proleptic Gregorian algorithm - portable across platforms without timegm.
std::int64_t daysFromCivil(std::int64_t y, unsigned m, unsigned d) {
    y -= (m <= 2) ? 1 : 0;
    const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? static_cast<unsigned>(-3) : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

} // namespace

std::string chronoUnitName(ChronoUnit unit) {
    switch (unit) {
        case ChronoUnit::Seconds: return "Seconds";
        case ChronoUnit::Minutes: return "Minutes";
        case ChronoUnit::Hours: return "Hours";
        case ChronoUnit::Days: return "Days";
    }
    return "Seconds";
}

float toPercent(std::string_view value) {
    auto parsed = gdx::str::toFloatOrNull(value);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float string in toPercent: " + std::string(value));
    }
    return toPercent(*parsed);
}

float toPercent(int value) {
    return toPercent(static_cast<float>(value));
}

float toPercent(float value) {
    return 1.0f + value / 100.0f;
}

std::string getConsumesAmountString(std::string_view resourceName,
                                    int amount,
                                    bool isStockpiled,
                                    int available) {
    std::string result = "{Consumes [" + std::to_string(amount) + "] [" +
                         std::string(resourceName) + "]}";
    if (isStockpiled) {
        result += " /";
        result += kFontsTurnGlyph;
    }
    if (available >= 0) {
        result += " ({[" + std::to_string(available) + "] available})";
    }
    return result;
}

std::string getCostsAmountString(std::string_view resourceName, int amount, int available) {
    std::string result = "{Costs [" + std::to_string(amount) + "] [" +
                         std::string(resourceName) + "]}";
    if (available >= 0) {
        result += " ({[" + std::to_string(available) + "] available})";
    }
    return result;
}

std::string getNeedMoreAmountString(std::string_view resourceName, int amount) {
    return "Need [" + std::to_string(amount) + "] more [" + std::string(resourceName) + "]";
}

std::string toStringSigned(int value) {
    if (value > 0) {
        return "+" + models::translations::tr(value);
    }
    return models::translations::tr(value);
}

std::string formatDuration(gdx::Duration duration) {
    std::string sb;
    bool firstPartAlreadyAdded = false;
    for (const auto& [unit, part] : durationToParts(duration)) {
        if (part == 0) continue;
        if (firstPartAlreadyAdded) {
            sb += ", ";
        }
        sb += "[" + models::translations::tr(part) + "] " + chronoUnitName(unit);
        firstPartAlreadyAdded = true;
    }
    return sb;
}

std::string formatDurationShort(gdx::Duration duration) {
    const auto parts = durationToParts(duration);
    for (const auto& [unit, part] : parts) {
        if (part > 0) {
            return models::translations::tr("[" + std::to_string(part) + "] " +
                                            chronoUnitName(unit));
        }
    }
    const auto it = parts.find(ChronoUnit::Seconds);
    const std::int64_t sec = (it != parts.end()) ? it->second : 0;
    return models::translations::tr("[" + std::to_string(sec) + "] " +
                                    chronoUnitName(ChronoUnit::Seconds));
}

std::string UncivDateFormat::formatDate(gdx::Instant date) {
    const std::time_t rawTime = std::chrono::system_clock::to_time_t(date);
    std::tm tmBuf{};
    if (!toLocalTm(rawTime, tmBuf)) {
        return "1970-01-01 00:00";
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d",
                  tmBuf.tm_year + 1900,
                  tmBuf.tm_mon + 1,
                  tmBuf.tm_mday,
                  tmBuf.tm_hour,
                  tmBuf.tm_min);
    return std::string(buf);
}

gdx::Instant UncivDateFormat::parseDate(std::string_view text) {
    // Expected format: "yyyy-MM-dd'T'HH:mm:ss'Z'"
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    char tSep = '\0';
    char zSuffix = '\0';
    const std::string copy(text);
    const int matched = std::sscanf(copy.c_str(), "%d-%d-%d%c%d:%d:%d%c",
                                    &year, &month, &day, &tSep,
                                    &hour, &minute, &second, &zSuffix);
    if (matched != 8 || tSep != 'T' || zSuffix != 'Z' ||
        month < 1 || month > 12 || day < 1 || day > 31 ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 60) {
        throw std::invalid_argument("Invalid UTC date string: " + copy);
    }

    const std::int64_t days = daysFromCivil(year,
                                            static_cast<unsigned>(month),
                                            static_cast<unsigned>(day));
    const std::int64_t totalSeconds =
        days * 86400 +
        static_cast<std::int64_t>(hour) * 3600 +
        static_cast<std::int64_t>(minute) * 60 +
        static_cast<std::int64_t>(second);
    return std::chrono::system_clock::time_point(std::chrono::seconds(totalSeconds));
}

std::string toPrettyString(const gdx::Vector2& vec) {
    return "(" + std::to_string(static_cast<int>(vec.x)) + "," +
           std::to_string(static_cast<int>(vec.y)) + ")";
}

} // namespace unciv::ui::components::extensions
