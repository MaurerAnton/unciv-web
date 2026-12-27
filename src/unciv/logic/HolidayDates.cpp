#include "unciv/logic/HolidayDates.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/utils/Randomness.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <iterator>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::logic {

namespace {

// Proleptic Gregorian days-since-epoch (1970-01-01 = 0), Howard Hinnant civil algorithm.
constexpr std::int64_t daysFromCivil(int year, unsigned month, unsigned day) noexcept {
    const std::int64_t y = static_cast<std::int64_t>(year) - (month <= 2U ? 1LL : 0LL);
    const std::int64_t era = (y >= 0 ? y : y - 399LL) / 400LL;
    const unsigned yoe = static_cast<unsigned>(y - era * 400LL);
    const unsigned adjustedMonth = (month > 2U) ? (month - 3U) : (month + 9U);
    const unsigned doy = (153U * adjustedMonth + 2U) / 5U + day - 1U;
    const unsigned doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
    return era * 146097LL + static_cast<std::int64_t>(doe) - 719468LL;
}

struct CivilDate {
    int year = 1970;
    int month = 1;
    int day = 1;
};

constexpr CivilDate civilFromDays(std::int64_t z) noexcept {
    z += 719468LL;
    const std::int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
    const unsigned doe = static_cast<unsigned>(z - era * 146097LL);
    const unsigned yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
    std::int64_t y = static_cast<std::int64_t>(yoe) + era * 400LL;
    const unsigned doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
    const unsigned mp = (5U * doy + 2U) / 153U;
    const unsigned d = doy - (153U * mp + 2U) / 5U + 1U;
    const unsigned m = (mp < 10U) ? (mp + 3U) : (mp - 9U);
    y += (m <= 2U) ? 1LL : 0LL;
    return CivilDate{static_cast<int>(y), static_cast<int>(m), static_cast<int>(d)};
}

bool toLocalTm(std::time_t tt, std::tm& out) noexcept {
#if defined(_WIN32)
    return localtime_s(&out, &tt) == 0;
#else
    return localtime_r(&tt, &out) != nullptr;
#endif
}

bool toUtcTm(std::time_t tt, std::tm& out) noexcept {
#if defined(_WIN32)
    return gmtime_s(&out, &tt) == 0;
#else
    return gmtime_r(&tt, &out) != nullptr;
#endif
}

// Parses strict ISO-8601 UTC instant of the form "YYYY-MM-DDTHH:MM:SSZ" into Unix epoch seconds.
std::int64_t parseUtcInstantSeconds(std::string_view isoInstant) {
    if (isoInstant.size() != 20U ||
        isoInstant[4] != '-' || isoInstant[7] != '-' ||
        isoInstant[10] != 'T' || isoInstant[13] != ':' ||
        isoInstant[16] != ':' || isoInstant[19] != 'Z') {
        throw std::invalid_argument("Invalid UTC instant: " + std::string(isoInstant));
    }

    auto parseDigits = [&](std::size_t pos, std::size_t len) -> int {
        int val = 0;
        for (std::size_t i = 0; i < len; ++i) {
            const char ch = isoInstant[pos + i];
            if (ch < '0' || ch > '9') {
                throw std::invalid_argument("Invalid digit in UTC instant: " + std::string(isoInstant));
            }
            val = val * 10 + (ch - '0');
        }
        return val;
    };

    const int year = parseDigits(0, 4);
    const int month = parseDigits(5, 2);
    const int day = parseDigits(8, 2);
    const int hour = parseDigits(11, 2);
    const int minute = parseDigits(14, 2);
    const int second = parseDigits(17, 2);

    const std::int64_t epochDays = daysFromCivil(year, static_cast<unsigned>(month), static_cast<unsigned>(day));
    return epochDays * 86400LL +
           static_cast<std::int64_t>(hour) * 3600LL +
           static_cast<std::int64_t>(minute) * 60LL +
           static_cast<std::int64_t>(second);
}

std::mutex& propertyMutex() {
    static std::mutex mtx;
    return mtx;
}

std::unordered_map<std::string, std::string>& propertyOverrides() {
    static std::unordered_map<std::string, std::string> map;
    return map;
}

// Lookup tables mirroring private object HolidayDates.Tables 1:1.
// Source: http://www.astropixels.com/ephemeris/soleq2001.html
const std::unordered_map<int, std::int64_t>& equinoxTable() {
    static const std::unordered_map<int, std::int64_t> kTable = []() {
        constexpr std::pair<int, const char*> kEntries[] = {
            {2024, "2024-03-20T03:07:00Z"},
            {2025, "2025-03-20T09:02:00Z"},
            {2026, "2026-03-20T14:46:00Z"},
            {2027, "2027-03-20T20:25:00Z"},
            {2028, "2028-03-20T02:17:00Z"},
            {2029, "2029-03-20T08:01:00Z"},
            {2030, "2030-03-20T13:51:00Z"},
            {2031, "2031-03-20T19:41:00Z"},
            {2032, "2032-03-20T01:23:00Z"},
            {2033, "2033-03-20T07:23:00Z"},
            {2034, "2034-03-20T13:18:00Z"},
            {2035, "2035-03-20T19:03:00Z"},
            {2036, "2036-03-20T01:02:00Z"},
            {2037, "2037-03-20T06:50:00Z"},
            {2038, "2038-03-20T12:40:00Z"},
            {2039, "2039-03-20T18:32:00Z"},
            {2040, "2040-03-20T00:11:00Z"},
            {2041, "2041-03-20T06:07:00Z"},
            {2042, "2042-03-20T11:53:00Z"},
            {2043, "2043-03-20T17:29:00Z"},
            {2044, "2044-03-19T23:20:00Z"},
            {2045, "2045-03-20T05:08:00Z"},
            {2046, "2046-03-20T10:58:00Z"},
            {2047, "2047-03-20T16:52:00Z"},
            {2048, "2048-03-19T22:34:00Z"},
            {2049, "2049-03-20T04:28:00Z"},
            {2050, "2050-03-20T10:20:00Z"},
            {2051, "2051-03-20T15:58:00Z"},
            {2052, "2052-03-19T21:56:00Z"},
            {2053, "2053-03-20T03:46:00Z"},
            {2054, "2054-03-20T09:35:00Z"},
            {2055, "2055-03-20T15:28:00Z"},
            {2056, "2056-03-19T21:11:00Z"},
            {2057, "2057-03-20T03:08:00Z"},
            {2058, "2058-03-20T09:04:00Z"},
            {2059, "2059-03-20T14:44:00Z"},
            {2060, "2060-03-19T20:37:00Z"},
            {2061, "2061-03-20T02:26:00Z"},
            {2062, "2062-03-20T08:07:00Z"},
            {2063, "2063-03-20T13:59:00Z"},
            {2064, "2064-03-19T19:40:00Z"},
            {2065, "2065-03-20T01:27:00Z"},
            {2066, "2066-03-20T07:19:00Z"},
            {2067, "2067-03-20T12:55:00Z"},
            {2068, "2068-03-19T18:51:00Z"},
            {2069, "2069-03-20T00:44:00Z"},
            {2070, "2070-03-20T06:35:00Z"},
            {2071, "2071-03-20T12:36:00Z"},
            {2072, "2072-03-19T18:19:00Z"},
            {2073, "2073-03-20T00:12:00Z"},
            {2074, "2074-03-20T06:09:00Z"},
            {2075, "2075-03-20T11:48:00Z"},
            {2076, "2076-03-19T17:37:00Z"},
            {2077, "2077-03-19T23:30:00Z"},
            {2078, "2078-03-20T05:11:00Z"},
            {2079, "2079-03-20T11:03:00Z"},
            {2080, "2080-03-19T16:43:00Z"},
            {2081, "2081-03-19T22:34:00Z"},
            {2082, "2082-03-20T04:32:00Z"},
            {2083, "2083-03-20T10:08:00Z"},
            {2084, "2084-03-19T15:58:00Z"},
            {2085, "2085-03-19T21:53:00Z"},
            {2086, "2086-03-20T03:36:00Z"},
            {2087, "2087-03-20T09:27:00Z"},
            {2088, "2088-03-19T15:16:00Z"},
            {2089, "2089-03-19T21:07:00Z"},
            {2090, "2090-03-20T03:03:00Z"},
            {2091, "2091-03-20T08:40:00Z"},
            {2092, "2092-03-19T14:33:00Z"},
            {2093, "2093-03-19T20:35:00Z"},
            {2094, "2094-03-20T02:20:00Z"},
            {2095, "2095-03-20T08:14:00Z"},
            {2096, "2096-03-19T14:03:00Z"},
            {2097, "2097-03-19T19:49:00Z"},
            {2098, "2098-03-20T01:38:00Z"},
            {2099, "2099-03-20T07:17:00Z"},
            {2100, "2100-03-20T13:04:00Z"}
        };
        std::unordered_map<int, std::int64_t> result;
        result.reserve(std::size(kEntries));
        for (const auto& [year, iso] : kEntries) {
            result.emplace(year, parseUtcInstantSeconds(iso));
        }
        return result;
    }();
    return kTable;
}

// Source: https://jaysage.org/Passover_Dates.pdf
const std::unordered_map<int, LocalDate>& passoverTable() {
    static const std::unordered_map<int, LocalDate> kTable = []() {
        constexpr std::pair<int, int> kEntries[] = {
            {2023, 5},
            {2024, 22},
            {2025, 12},
            {2026, 1},
            {2027, 21},
            {2028, 10},
            {2029, -2},
            {2030, 17},
            {2031, 7},
            {2032, -6},
            {2033, 13},
            {2034, 3},
            {2035, 23},
            {2036, 11},
            {2037, -2},
            {2038, 19},
            {2039, 8},
            {2040, -4},
            {2041, 15},
            {2042, 4},
            {2043, 24},
            {2044, 11},
            {2045, 1},
            {2046, 20},
            {2047, 10},
            {2048, -4},
            {2049, 16},
            {2050, 6}
        };
        std::unordered_map<int, LocalDate> result;
        result.reserve(std::size(kEntries));
        for (const auto& [year, offset] : kEntries) {
            result.emplace(year, LocalDate::of(year, 4, 1).plusDays(static_cast<std::int64_t>(offset)));
        }
        return result;
    }();
    return kTable;
}

// Source: https://www.theholidayspot.com/diwali/calendar.htm
const std::unordered_map<int, LocalDate>& diwaliTable() {
    static const std::unordered_map<int, LocalDate> kTable = []() {
        constexpr std::pair<int, const char*> kEntries[] = {
            {2024, "2024-11-01"},
            {2025, "2025-10-21"},
            {2026, "2026-11-08"},
            {2027, "2027-10-29"},
            {2028, "2028-10-17"},
            {2029, "2029-11-05"},
            {2030, "2030-10-26"},
            {2031, "2031-11-14"},
            {2032, "2032-11-02"},
            {2033, "2033-10-22"},
            {2034, "2034-11-10"},
            {2035, "2035-10-20"},
            {2036, "2036-10-19"},
            {2037, "2037-11-07"},
            {2038, "2038-10-27"},
            {2039, "2039-10-17"},
            {2040, "2040-11-04"}
        };
        std::unordered_map<int, LocalDate> result;
        result.reserve(std::size(kEntries));
        for (const auto& [year, iso] : kEntries) {
            result.emplace(year, LocalDate::parse(iso));
        }
        return result;
    }();
    return kTable;
}

// Source: Shattered Pixel Dungeon Holiday.java
const std::unordered_map<int, LocalDate>& lunarNewYearTable() {
    static const std::unordered_map<int, LocalDate> kTable = []() {
        constexpr std::pair<int, int> kEntries[] = {
            {2024, 31 + 10}, // February 10th
            {2025, 29},      // January 29th
            {2026, 31 + 17}, // February 17th
            {2027, 31 + 6},  // February 6th
            {2028, 26},      // January 26th
            {2029, 31 + 13}, // February 13th
            {2030, 31 + 3},  // February 3rd
            {2031, 23},      // January 23rd
            {2032, 31 + 11}, // February 11th
            {2033, 31},      // January 31st
            {2034, 31 + 19}, // February 19th
            {2035, 31 + 8},  // February 8th
            {2036, 28},      // January 28th
            {2037, 31 + 15}, // February 15th
            {2038, 31 + 4},  // February 4th
            {2039, 24},      // January 24th
            {2040, 31 + 12}, // February 12th
            {2041, 31 + 1},  // February 1st
            {2042, 22},      // January 22nd
            {2043, 31 + 10}, // February 10th
            {2044, 30},      // January 30th
            {2045, 31 + 17}, // February 17th
            {2046, 31 + 6},  // February 6th
            {2047, 26},      // January 26th
            {2048, 31 + 14}, // February 14th
            {2049, 31 + 2},  // February 2nd
            {2050, 23},      // January 23rd
            {2051, 31 + 11}, // February 11th
            {2052, 31 + 1},  // February 1st
            {2053, 31 + 19}, // February 19th
            {2054, 31 + 8},  // February 8th
            {2055, 28},      // January 28th
            {2056, 31 + 15}, // February 15th
            {2057, 31 + 4},  // February 4th
            {2058, 24},      // January 24th
            {2059, 31 + 12}, // February 12th
            {2060, 31 + 2},  // February 2nd
            {2061, 21},      // January 21st
            {2062, 31 + 9},  // February 9th
            {2063, 29},      // January 29th
            {2064, 31 + 17}, // February 17th
            {2065, 31 + 5},  // February 5th
            {2066, 26},      // January 26th
            {2067, 31 + 14}, // February 14th
            {2068, 31 + 3},  // February 3rd
            {2069, 23},      // January 23rd
            {2070, 31 + 11}, // February 11th
            {2071, 31},      // January 31st
            {2072, 31 + 19}, // February 19th
            {2073, 31 + 7},  // February 7th
            {2074, 27},      // January 27th
            {2075, 31 + 15}, // February 15th
            {2076, 31 + 5},  // February 5th
            {2077, 24},      // January 24th
            {2078, 31 + 12}, // February 12th
            {2079, 31 + 2},  // February 2nd
            {2080, 22},      // January 22nd
            {2081, 31 + 9},  // February 9th
            {2082, 29},      // January 29th
            {2083, 31 + 17}, // February 17th
            {2084, 31 + 6},  // February 6th
            {2085, 26},      // January 26th
            {2086, 31 + 14}, // February 14th
            {2087, 31 + 3},  // February 3rd
            {2088, 24},      // January 24th
            {2089, 31 + 10}, // February 10th
            {2090, 30},      // January 30th
            {2091, 31 + 18}, // February 18th
            {2092, 31 + 7},  // February 7th
            {2093, 27},      // January 27th
            {2094, 31 + 15}, // February 15th
            {2095, 31 + 5},  // February 5th
            {2096, 25},      // January 25th
            {2097, 31 + 12}, // February 12th
            {2098, 31 + 1},  // February 1st
            {2099, 21},      // January 21st
            {2100, 31 + 9}   // February 9th
        };
        std::unordered_map<int, LocalDate> result;
        result.reserve(std::size(kEntries));
        for (const auto& [year, dayOfYear] : kEntries) {
            result.emplace(year, LocalDate::of(year, 1, 1).plusDays(static_cast<std::int64_t>(dayOfYear - 1)));
        }
        return result;
    }();
    return kTable;
}

const std::array<std::string, HolidayDates::kHolidayCount>& holidayNameTable() {
    static const std::array<std::string, HolidayDates::kHolidayCount> kNames = {
        "Easter",
        "Samhain",
        "Xmas",
        "DiaDeLosMuertos",
        "YuleGoat",
        "Qingming",
        "Diwali",
        "LunarNewYear",
        "AprilFoolsDay",
        "PrideDay",
        "TowelDay",
        "UncivBirthday",
        "Friday13th",
        "StarWarsDay",
        "Passover"
    };
    return kNames;
}

} // namespace

// ============================================================================
// Month helpers
// ============================================================================

Month monthOf(int monthNumber) {
    if (monthNumber < 1 || monthNumber > 12) {
        throw std::invalid_argument("Invalid value for MonthOfYear: " + std::to_string(monthNumber));
    }
    return static_cast<Month>(monthNumber);
}

const std::string& monthName(Month month) {
    static const std::array<std::string, 12> kMonthNames = {
        "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
        "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"
    };
    const int idx = static_cast<int>(month) - 1;
    if (idx < 0 || idx >= 12) {
        throw std::invalid_argument("Invalid Month enum value");
    }
    return kMonthNames[static_cast<std::size_t>(idx)];
}

// ============================================================================
// LocalDate implementation
// ============================================================================

LocalDate LocalDate::of(int year, int month, int day) {
    if (month < 1 || month > 12) {
        throw std::invalid_argument("Invalid month: " + std::to_string(month));
    }
    const int maxDay = daysInMonth(year, month);
    if (day < 1 || day > maxDay) {
        throw std::invalid_argument("Invalid day " + std::to_string(day) + " for " +
                                    std::to_string(year) + "-" + std::to_string(month));
    }
    return LocalDate(year, month, day);
}

LocalDate LocalDate::of(int year, Month month, int day) {
    return of(year, unciv::logic::monthValue(month), day);
}

LocalDate LocalDate::ofEpochDay(std::int64_t epochDay) noexcept {
    const CivilDate civil = civilFromDays(epochDay);
    return LocalDate(civil.year, civil.month, civil.day);
}

LocalDate LocalDate::parse(std::string_view isoDate) {
    std::string_view view = isoDate;
    bool negativeYear = false;
    if (!view.empty() && (view.front() == '-' || view.front() == '+')) {
        negativeYear = (view.front() == '-');
        view.remove_prefix(1);
    }

    const std::size_t firstDash = view.find('-');
    if (firstDash == std::string_view::npos) {
        throw std::invalid_argument("Invalid ISO LocalDate: " + std::string(isoDate));
    }
    const std::size_t secondDash = view.find('-', firstDash + 1);
    if (secondDash == std::string_view::npos || view.find('-', secondDash + 1) != std::string_view::npos) {
        throw std::invalid_argument("Invalid ISO LocalDate: " + std::string(isoDate));
    }

    const auto yearOpt = gdx::str::toIntOrNull(view.substr(0, firstDash));
    const auto monthOpt = gdx::str::toIntOrNull(view.substr(firstDash + 1, secondDash - firstDash - 1));
    const auto dayOpt = gdx::str::toIntOrNull(view.substr(secondDash + 1));
    if (!yearOpt.has_value() || !monthOpt.has_value() || !dayOpt.has_value()) {
        throw std::invalid_argument("Invalid ISO LocalDate: " + std::string(isoDate));
    }

    const int year = negativeYear ? -(*yearOpt) : *yearOpt;
    return of(year, *monthOpt, *dayOpt);
}

LocalDate LocalDate::now() {
    const auto nowTime = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(nowTime);
    std::tm localTm{};
    if (toLocalTm(tt, localTm)) {
        return of(localTm.tm_year + 1900, localTm.tm_mon + 1, localTm.tm_mday);
    }
    const auto secs = std::chrono::duration_cast<std::chrono::seconds>(nowTime.time_since_epoch()).count();
    const std::int64_t epochDay = secs >= 0 ? (secs / 86400LL) : ((secs - 86399LL) / 86400LL);
    return ofEpochDay(epochDay);
}

LocalDate LocalDate::fromUtcEpochSecondsInSystemZone(std::int64_t utcEpochSeconds) {
    const bool fitsTimeT =
        utcEpochSeconds >= static_cast<std::int64_t>(std::numeric_limits<std::time_t>::min()) &&
        utcEpochSeconds <= static_cast<std::int64_t>(std::numeric_limits<std::time_t>::max());

    if (fitsTimeT) {
        const std::time_t tt = static_cast<std::time_t>(utcEpochSeconds);
        std::tm localTm{};
        if (toLocalTm(tt, localTm)) {
            return of(localTm.tm_year + 1900, localTm.tm_mon + 1, localTm.tm_mday);
        }
    }

    // Fallback for narrow 32-bit time_t targets beyond Y2038: apply current system UTC offset.
    std::int64_t offsetSeconds = 0;
    const std::time_t nowTt = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm localNow{};
    std::tm utcNow{};
    if (toLocalTm(nowTt, localNow) && toUtcTm(nowTt, utcNow)) {
        const std::int64_t localDays = daysFromCivil(
            localNow.tm_year + 1900,
            static_cast<unsigned>(localNow.tm_mon + 1),
            static_cast<unsigned>(localNow.tm_mday));
        const std::int64_t utcDays = daysFromCivil(
            utcNow.tm_year + 1900,
            static_cast<unsigned>(utcNow.tm_mon + 1),
            static_cast<unsigned>(utcNow.tm_mday));
        const std::int64_t localSec = localDays * 86400LL +
            localNow.tm_hour * 3600LL + localNow.tm_min * 60LL + localNow.tm_sec;
        const std::int64_t utcSec = utcDays * 86400LL +
            utcNow.tm_hour * 3600LL + utcNow.tm_min * 60LL + utcNow.tm_sec;
        offsetSeconds = localSec - utcSec;
    }

    const std::int64_t shifted = utcEpochSeconds + offsetSeconds;
    const std::int64_t epochDay = shifted >= 0 ? (shifted / 86400LL) : ((shifted - 86399LL) / 86400LL);
    return ofEpochDay(epochDay);
}

DayOfWeek LocalDate::dayOfWeek() const noexcept {
    // 1970-01-01 was Thursday (ordinal 3 in Monday=0..Sunday=6).
    const std::int64_t epochDay = toEpochDay();
    const int dow = static_cast<int>(((epochDay + 3LL) % 7LL + 7LL) % 7LL);
    return static_cast<DayOfWeek>(dow);
}

std::int64_t LocalDate::toEpochDay() const noexcept {
    return daysFromCivil(year_, static_cast<unsigned>(month_), static_cast<unsigned>(day_));
}

LocalDate LocalDate::plusDays(std::int64_t daysToAdd) const noexcept {
    if (daysToAdd == 0) return *this;
    return ofEpochDay(toEpochDay() + daysToAdd);
}

LocalDate LocalDate::minusDays(std::int64_t daysToSubtract) const noexcept {
    if (daysToSubtract == 0) return *this;
    return ofEpochDay(toEpochDay() - daysToSubtract);
}

std::int64_t LocalDate::untilDays(const LocalDate& endExclusive) const noexcept {
    return endExclusive.toEpochDay() - toEpochDay();
}

std::string LocalDate::toString() const {
    char buf[32];
    if (year_ >= 0 && year_ <= 9999) {
        std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", year_, month_, day_);
    } else if (year_ < 0) {
        std::snprintf(buf, sizeof(buf), "-%04d-%02d-%02d", -year_, month_, day_);
    } else {
        std::snprintf(buf, sizeof(buf), "+%d-%02d-%02d", year_, month_, day_);
    }
    return std::string(buf);
}

std::int32_t LocalDate::hashCode() const noexcept {
    const auto y = static_cast<std::uint32_t>(year_);
    const auto m = static_cast<std::uint32_t>(month_);
    const auto d = static_cast<std::uint32_t>(day_);
    return static_cast<std::int32_t>((y & 0xFFFFF800U) ^ ((y << 11U) + (m << 6U) + d));
}

// ============================================================================
// HolidayDates::DateRange implementation
// ============================================================================

int HolidayDates::DateRange::length() const noexcept {
    const std::int64_t diff = start.untilDays(endInclusive);
    if (diff <= 0) return 0;
    if (diff > static_cast<std::int64_t>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    return static_cast<int>(diff);
}

std::string HolidayDates::DateRange::toString() const {
    return start.toString() + ".." + endInclusive.toString();
}

bool HolidayDates::DateRange::operator==(const DateRange& other) const noexcept {
    return start == other.start && endInclusive == other.endInclusive;
}

bool HolidayDates::DateRange::operator!=(const DateRange& other) const noexcept {
    return !(*this == other);
}

std::int32_t HolidayDates::DateRange::hashCode() const noexcept {
    return utils::hashOf(start.hashCode(), endInclusive.hashCode());
}

HolidayDates::DateRange HolidayDates::DateRange::of(const LocalDate& date) noexcept {
    return DateRange(date, date);
}

HolidayDates::DateRange HolidayDates::DateRange::of(int year, int month, int day) {
    return of(LocalDate::of(year, month, day));
}

HolidayDates::DateRange HolidayDates::DateRange::of(const LocalDate& date, int duration) noexcept {
    return DateRange(date, date.plusDays(static_cast<std::int64_t>(duration) - 1LL));
}

HolidayDates::DateRange HolidayDates::DateRange::of(int year, int month, int day, int duration) {
    return of(LocalDate::of(year, month, day), duration);
}

const HolidayDates::DateRange& HolidayDates::DateRange::never() {
    static const DateRange kNever = []() {
        const LocalDate today = LocalDate::now();
        return DateRange(today, today.plusDays(-1LL));
    }();
    return kNever;
}

// ============================================================================
// HolidayDates implementation
// ============================================================================

const std::array<HolidayDates::Holidays, HolidayDates::kHolidayCount>&
HolidayDates::allHolidays() noexcept {
    static constexpr std::array<Holidays, kHolidayCount> kAll = {
        Holidays::Easter,
        Holidays::Samhain,
        Holidays::Xmas,
        Holidays::DiaDeLosMuertos,
        Holidays::YuleGoat,
        Holidays::Qingming,
        Holidays::Diwali,
        Holidays::LunarNewYear,
        Holidays::AprilFoolsDay,
        Holidays::PrideDay,
        Holidays::TowelDay,
        Holidays::UncivBirthday,
        Holidays::Friday13th,
        Holidays::StarWarsDay,
        Holidays::Passover
    };
    return kAll;
}

float HolidayDates::holidayChance(Holidays holiday) noexcept {
    switch (holiday) {
        case Holidays::DiaDeLosMuertos:
            return 0.5f;
        case Holidays::Diwali:
            return 0.2f;
        case Holidays::PrideDay:
            return 0.333f;
        case Holidays::Passover:
            return 0.2f;
        default:
            return 1.0f;
    }
}

const std::string& HolidayDates::holidayName(Holidays holiday) {
    const int idx = static_cast<int>(holiday);
    if (idx < 0 || idx >= static_cast<int>(kHolidayCount)) {
        throw std::invalid_argument("Invalid HolidayDates::Holidays enum value");
    }
    return holidayNameTable()[static_cast<std::size_t>(idx)];
}

std::optional<HolidayDates::Holidays> HolidayDates::safeValueOf(std::string_view name) {
    const auto& names = holidayNameTable();
    for (std::size_t i = 0; i < kHolidayCount; ++i) {
        if (names[i] == name) {
            return static_cast<Holidays>(i);
        }
    }
    return std::nullopt;
}

LocalDate HolidayDates::closestWeekday(const LocalDate& date, DayOfWeek day) noexcept {
    // Exact upstream formula from HolidayDates.kt:
    //   val delta = (7 + dayOfWeek.ordinal - day.ordinal) % 7
    //   return if (delta < 4) plusDays(delta.toLong()) else minusDays((7 - delta).toLong())
    const int delta = (7 + static_cast<int>(date.dayOfWeek()) - static_cast<int>(day)) % 7;
    return delta < 4
        ? date.plusDays(static_cast<std::int64_t>(delta))
        : date.minusDays(static_cast<std::int64_t>(7 - delta));
}

HolidayDates::DateRange HolidayDates::getHolidayByYear(Holidays holiday, int year) {
    switch (holiday) {
        case Holidays::Easter: {
            // Anonymous Gregorian Easter algorithm (https://en.wikipedia.org/wiki/Date_of_Easter)
            const int a = year % 19;
            const int b = year / 100;
            const int c = year % 100;
            const int d = b / 4;
            const int e = b % 4;
            const int g = (8 * b + 13) / 25;
            const int h = (19 * a + b - d - g + 15) % 30;
            const int i = c / 4;
            const int k = c % 4;
            const int l = (32 + 2 * e + 2 * i - h - k) % 7;
            const int m = (a + 11 * h + 19 * l) / 433;
            const int n = (h + l - 7 * m + 90) / 25;
            const int p = (h + l - 7 * m + 33 * n + 19) % 32;
            const LocalDate sunday = LocalDate::of(year, n, p);
            return DateRange::of(sunday.minusDays(2), 4);
        }
        case Holidays::Samhain:
            return DateRange::of(year, 10, 31);
        case Holidays::Xmas:
            return DateRange::of(year, 12, 24, 4);
        case Holidays::DiaDeLosMuertos:
            return DateRange::of(year, 11, 1, 2);
        case Holidays::YuleGoat:
            return DateRange::of(closestWeekday(LocalDate::of(year, 11, 30), DayOfWeek::Sunday));
        case Holidays::Qingming: {
            const auto& table = equinoxTable();
            const auto it = table.find(year);
            if (it == table.end()) return DateRange::never();
            const LocalDate springEquinox = LocalDate::fromUtcEpochSecondsInSystemZone(it->second);
            return DateRange::of(springEquinox.plusDays(15));
        }
        case Holidays::Diwali: {
            const auto& table = diwaliTable();
            const auto it = table.find(year);
            if (it == table.end()) return DateRange::never();
            return DateRange::of(it->second.plusDays(-2), 5);
        }
        case Holidays::LunarNewYear: {
            const auto& table = lunarNewYearTable();
            const auto it = table.find(year);
            if (it == table.end()) return DateRange::never();
            return DateRange::of(it->second);
        }
        case Holidays::AprilFoolsDay:
            return DateRange::of(year, 4, 1);
        case Holidays::PrideDay:
            return DateRange::of(year, 6, 28, 3);
        case Holidays::TowelDay:
            return DateRange::of(year, 5, 25);
        case Holidays::UncivBirthday:
            // First commit according to GitHub
            return DateRange::of(year, 11, 21);
        case Holidays::Friday13th: {
            // Several a year are possible, choose one deterministically using Random(year).
            std::vector<LocalDate> fridays;
            fridays.reserve(3);
            for (int month = 1; month <= 12; ++month) {
                const LocalDate candidate = LocalDate::of(year, month, 13);
                if (candidate.dayOfWeek() == DayOfWeek::Friday) {
                    fridays.push_back(candidate);
                }
            }
            if (fridays.empty()) return DateRange::never();
            gdx::Random rng(static_cast<std::int64_t>(year));
            const int chosenIdx = rng.nextInt(static_cast<std::int32_t>(fridays.size()));
            return DateRange::of(fridays[static_cast<std::size_t>(chosenIdx)]);
        }
        case Holidays::StarWarsDay:
            return DateRange::of(year, 5, 4);
        case Holidays::Passover: {
            // Passover (Pesach): simplified to start two days before table entry for a 5-day window.
            const auto& table = passoverTable();
            const auto it = table.find(year);
            if (it == table.end()) return DateRange::never();
            return DateRange::of(it->second.plusDays(-2), 5);
        }
    }
    return DateRange::never();
}

std::optional<HolidayDates::Holidays> HolidayDates::getHolidayByDate(const LocalDate& date) {
    gdx::Random rng(static_cast<std::int64_t>(date.hashCode()));
    if (const auto prop = getSystemProperty("easterEgg"); prop.has_value()) {
        if (const auto forced = safeValueOf(*prop); forced.has_value()) {
            return forced;
        }
    }
    for (const Holidays holiday : allHolidays()) {
        const DateRange range = getHolidayByYear(holiday, date.year());
        if (range.contains(date) && rng.nextFloat() <= holidayChance(holiday)) {
            return holiday;
        }
    }
    return std::nullopt;
}

std::optional<HolidayDates::Holidays> HolidayDates::getHolidayByDate() {
    return getHolidayByDate(LocalDate::now());
}

Month HolidayDates::getMonth() {
    if (const auto prop = getSystemProperty("month"); prop.has_value()) {
        if (const auto monthNum = gdx::str::toIntOrNull(*prop); monthNum.has_value()) {
            return monthOf(*monthNum);
        }
    }
    return LocalDate::now().month();
}

void HolidayDates::setSystemProperty(std::string_view key, std::optional<std::string> value) {
    std::lock_guard<std::mutex> lock(propertyMutex());
    if (value.has_value()) {
        propertyOverrides()[std::string(key)] = std::move(*value);
    } else {
        propertyOverrides().erase(std::string(key));
    }
}

std::optional<std::string> HolidayDates::getSystemProperty(std::string_view key) {
    {
        std::lock_guard<std::mutex> lock(propertyMutex());
        const auto& overrides = propertyOverrides();
        const auto it = overrides.find(std::string(key));
        if (it != overrides.end()) {
            return it->second;
        }
    }
    const std::string keyStr(key);
    if (const char* envVal = std::getenv(keyStr.c_str()); envVal != nullptr) {
        return std::string(envVal);
    }
    return std::nullopt;
}

void HolidayDates::clearSystemProperties() {
    std::lock_guard<std::mutex> lock(propertyMutex());
    propertyOverrides().clear();
}

} // namespace unciv::logic
