#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace unciv::logic {

/**
 * Day of the week mirroring `java.time.DayOfWeek` (Monday = ordinal 0 through Sunday = ordinal 6).
 */
enum class DayOfWeek : int {
    Monday = 0,
    Tuesday = 1,
    Wednesday = 2,
    Thursday = 3,
    Friday = 4,
    Saturday = 5,
    Sunday = 6
};

/**
 * Month of the year mirroring `java.time.Month` (January = 1 through December = 12).
 */
enum class Month : int {
    January = 1,
    February = 2,
    March = 3,
    April = 4,
    May = 5,
    June = 6,
    July = 7,
    August = 8,
    September = 9,
    October = 10,
    November = 11,
    December = 12
};

/** Converts a 1-based month number [1..12] to [Month], throwing std::invalid_argument if out of range. */
Month monthOf(int monthNumber);

/** Returns the 1-based integer value [1..12] of [month]. */
constexpr int monthValue(Month month) noexcept {
    return static_cast<int>(month);
}

/** Returns the uppercase English month name matching `java.time.Month.name`. */
const std::string& monthName(Month month);

/**
 * Proleptic Gregorian calendar date without time-of-day or timezone,
 * mirroring `java.time.LocalDate`.
 */
class LocalDate {
public:
    constexpr LocalDate() noexcept = default;

    /** Constructs a validated date; throws std::invalid_argument if month or day is invalid. */
    static LocalDate of(int year, int month, int day);
    static LocalDate of(int year, Month month, int day);

    /** Constructs a date from days since the Unix epoch (1970-01-01 = 0). */
    static LocalDate ofEpochDay(std::int64_t epochDay) noexcept;

    /** Parses an ISO-8601 date string (`YYYY-MM-DD`); throws std::invalid_argument on failure. */
    static LocalDate parse(std::string_view isoDate);

    /** Returns the current local calendar date from the system clock. */
    static LocalDate now();

    /** Converts a UTC Unix timestamp (seconds since 1970-01-01T00:00:00Z) into a local date. */
    static LocalDate fromUtcEpochSecondsInSystemZone(std::int64_t utcEpochSeconds);

    /** Returns true if [year] is a leap year in the proleptic Gregorian calendar. */
    static constexpr bool isLeapYear(int year) noexcept {
        return (year % 4 == 0) && ((year % 100 != 0) || (year % 400 == 0));
    }

    /** Returns the number of days in [month] (1..12) of [year]. */
    static constexpr int daysInMonth(int year, int month) noexcept {
        switch (month) {
            case 1: case 3: case 5: case 7: case 8: case 10: case 12:
                return 31;
            case 4: case 6: case 9: case 11:
                return 30;
            case 2:
                return isLeapYear(year) ? 29 : 28;
            default:
                return 0;
        }
    }

    constexpr int year() const noexcept { return year_; }
    constexpr Month month() const noexcept { return static_cast<Month>(month_); }
    constexpr int monthValue() const noexcept { return month_; }
    constexpr int dayOfMonth() const noexcept { return day_; }

    DayOfWeek dayOfWeek() const noexcept;
    std::int64_t toEpochDay() const noexcept;

    LocalDate plusDays(std::int64_t daysToAdd) const noexcept;
    LocalDate minusDays(std::int64_t daysToSubtract) const noexcept;

    /** Signed number of days from this date until [endExclusive] (`ChronoUnit.DAYS`). */
    std::int64_t untilDays(const LocalDate& endExclusive) const noexcept;

    /** Formats as ISO-8601 `YYYY-MM-DD`. */
    std::string toString() const;

    /** Exact `java.time.LocalDate.hashCode()` algorithm. */
    std::int32_t hashCode() const noexcept;

    constexpr bool operator==(const LocalDate& other) const noexcept {
        return year_ == other.year_ && month_ == other.month_ && day_ == other.day_;
    }
    constexpr bool operator!=(const LocalDate& other) const noexcept {
        return !(*this == other);
    }
    constexpr bool operator<(const LocalDate& other) const noexcept {
        if (year_ != other.year_) return year_ < other.year_;
        if (month_ != other.month_) return month_ < other.month_;
        return day_ < other.day_;
    }
    constexpr bool operator<=(const LocalDate& other) const noexcept {
        return !(other < *this);
    }
    constexpr bool operator>(const LocalDate& other) const noexcept {
        return other < *this;
    }
    constexpr bool operator>=(const LocalDate& other) const noexcept {
        return !(*this < other);
    }

private:
    constexpr LocalDate(int year, int month, int day) noexcept
        : year_(year), month_(month), day_(day) {}

    int year_ = 1970;
    int month_ = 1;
    int day_ = 1;
};

/**
 * Holiday calendar calculations and date ranges used for seasonal easter eggs.
 *
 * Mirrors `com.unciv.logic.HolidayDates` 1:1.
 */
class HolidayDates {
public:
    /**
     * Known holidays for easter egg presentation.
     * Enumerator order matches upstream `HolidayDates.Holidays` 1:1.
     */
    enum class Holidays : int {
        Easter = 0,
        Samhain = 1,
        Xmas = 2,
        DiaDeLosMuertos = 3,
        YuleGoat = 4,
        Qingming = 5,
        Diwali = 6,
        LunarNewYear = 7,
        AprilFoolsDay = 8,
        PrideDay = 9,
        TowelDay = 10,
        UncivBirthday = 11,
        Friday13th = 12,
        StarWarsDay = 13,
        Passover = 14
    };

    static constexpr std::size_t kHolidayCount = 15;

    /**
     * Closed inclusive range of [LocalDate] mirroring `HolidayDates.DateRange : ClosedRange<LocalDate>`.
     */
    class DateRange {
    public:
        LocalDate start;
        LocalDate endInclusive;

        constexpr DateRange() noexcept = default;
        constexpr DateRange(LocalDate rangeStart, LocalDate rangeEndInclusive) noexcept
            : start(rangeStart), endInclusive(rangeEndInclusive) {}
        virtual ~DateRange() = default;

        /** Returns true when `start <= date && date <= endInclusive`. */
        constexpr bool contains(const LocalDate& date) const noexcept {
            return start <= date && date <= endInclusive;
        }

        /** Returns true when the range contains no dates (`start > endInclusive`). */
        constexpr bool isEmpty() const noexcept {
            return start > endInclusive;
        }

        /** Mirrors `start.until(endInclusive, ChronoUnit.DAYS).toInt().coerceAtLeast(0)`. */
        int length() const noexcept;

        /** Formats as `"$start..$endInclusive"`. */
        std::string toString() const;

        bool operator==(const DateRange& other) const noexcept;
        bool operator!=(const DateRange& other) const noexcept;

        /** Mirrors `hashOf(start.hashCode(), endInclusive.hashCode())`. */
        std::int32_t hashCode() const noexcept;

        static DateRange of(const LocalDate& date) noexcept;
        static DateRange of(int year, int month, int day);
        static DateRange of(const LocalDate& date, int duration) noexcept;
        static DateRange of(int year, int month, int day, int duration);

        /** Empty sentinel range (`DateRange(LocalDate.now(), LocalDate.now().plusDays(-1))`). */
        static const DateRange& never();
    };

    /** Returns all 15 [Holidays] enumerators in exact declaration order. */
    static const std::array<Holidays, kHolidayCount>& allHolidays() noexcept;

    /** Returns the activation probability `chance` for [holiday]. */
    static float holidayChance(Holidays holiday) noexcept;

    /** Returns the exact upstream Kotlin enum name for [holiday] (e.g. `"Easter"`, `"Xmas"`). */
    static const std::string& holidayName(Holidays holiday);

    /** Mirrors `Holidays.safeValueOf(name)` returning std::nullopt when unrecognized. */
    static std::optional<Holidays> safeValueOf(std::string_view name);

    /** Determines the [DateRange] when [holiday] occurs in [year]. */
    static DateRange getHolidayByYear(Holidays holiday, int year);

    /**
     * Returns the active holiday for [date] (or `LocalDate::now()`), honoring any
     * `"easterEgg"` property override and deterministic per-date RNG chance roll.
     */
    static std::optional<Holidays> getHolidayByDate(const LocalDate& date);
    static std::optional<Holidays> getHolidayByDate();

    /**
     * Returns the current [Month], honoring any numeric `"month"` property override
     * (`1..12`) before falling back to `LocalDate::now().month()`.
     */
    static Month getMonth();

    /**
     * Thread-safe runtime overrides mirroring JVM `-DeasterEgg=...` / `-Dmonth=...`
     * system properties (falling back to environment variables when unset).
     */
    static void setSystemProperty(std::string_view key, std::optional<std::string> value);
    static std::optional<std::string> getSystemProperty(std::string_view key);
    static void clearSystemProperties();

private:
    static LocalDate closestWeekday(const LocalDate& date, DayOfWeek day) noexcept;
};

} // namespace unciv::logic

namespace std {

template <>
struct hash<unciv::logic::LocalDate> {
    std::size_t operator()(const unciv::logic::LocalDate& date) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(date.hashCode()));
    }
};

template <>
struct hash<unciv::logic::HolidayDates::DateRange> {
    std::size_t operator()(const unciv::logic::HolidayDates::DateRange& range) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(range.hashCode()));
    }
};

} // namespace std
