#include "unciv/json/DurationSerializer.hpp"

#include <cctype>
#include <limits>

namespace unciv::json {

namespace {

constexpr std::int64_t kSecondsPerMinute = 60;
constexpr std::int64_t kSecondsPerHour = 3600;
constexpr std::int64_t kSecondsPerDay = 86400;
constexpr std::int64_t kNanosPerSecond = 1'000'000'000LL;
constexpr std::int64_t kNanosPerMilli = 1'000'000LL;
constexpr std::int64_t kMillisPerSecond = 1'000LL;

std::int64_t checkedAdd(std::int64_t a, std::int64_t b, std::string_view original) {
    if ((b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) ||
        (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b)) {
        throw SerializationException("Duration overflow while parsing: " + std::string(original));
    }
    return a + b;
}

std::int64_t checkedMul(std::int64_t a, std::int64_t b, std::string_view original) {
    if (a == 0 || b == 0) return 0;
    if (a == -1 && b == std::numeric_limits<std::int64_t>::min()) {
        throw SerializationException("Duration overflow while parsing: " + std::string(original));
    }
    if (b == -1 && a == std::numeric_limits<std::int64_t>::min()) {
        throw SerializationException("Duration overflow while parsing: " + std::string(original));
    }
    const std::int64_t maxVal = std::numeric_limits<std::int64_t>::max();
    const std::int64_t minVal = std::numeric_limits<std::int64_t>::min();
    if (a > 0) {
        if ((b > 0 && a > maxVal / b) || (b < 0 && b < minVal / a)) {
            throw SerializationException("Duration overflow while parsing: " +
                                         std::string(original));
        }
    } else {
        if ((b > 0 && a < minVal / b) || (b < 0 && a < maxVal / b)) {
            throw SerializationException("Duration overflow while parsing: " +
                                         std::string(original));
        }
    }
    return a * b;
}

std::int64_t checkedNegate(std::int64_t v, std::string_view original) {
    if (v == std::numeric_limits<std::int64_t>::min()) {
        throw SerializationException("Duration overflow while negating: " + std::string(original));
    }
    return -v;
}

/**
 * Formats a normalized (seconds, nanos) pair with 0 <= nanos < 1'000'000'000
 * identically to java.time.Duration.toString().
 */
std::string formatSecondsAndNanos(std::int64_t seconds, std::int32_t nanos) {
    if (seconds == 0 && nanos == 0) {
        return "PT0S";
    }

    std::int64_t effectiveTotalSecs = seconds;
    if (seconds < 0 && nanos > 0) {
        ++effectiveTotalSecs;
    }

    const std::int64_t hours = effectiveTotalSecs / kSecondsPerHour;
    const std::int32_t minutes =
        static_cast<std::int32_t>((effectiveTotalSecs % kSecondsPerHour) / kSecondsPerMinute);
    const std::int32_t secs = static_cast<std::int32_t>(effectiveTotalSecs % kSecondsPerMinute);

    std::string out;
    out.reserve(24);
    out.append("PT");

    if (hours != 0) {
        out.append(std::to_string(hours));
        out.push_back('H');
    }
    if (minutes != 0) {
        out.append(std::to_string(minutes));
        out.push_back('M');
    }
    if (secs == 0 && nanos == 0 && out.size() > 2) {
        return out;
    }

    if (seconds < 0 && nanos > 0) {
        if (secs == 0) {
            out.append("-0");
        } else {
            out.append(std::to_string(secs));
        }
    } else {
        out.append(std::to_string(secs));
    }

    if (nanos > 0) {
        out.push_back('.');
        const std::int64_t adjusted =
            (seconds < 0) ? (2 * kNanosPerSecond - nanos) : (kNanosPerSecond + nanos);
        std::string frac = std::to_string(adjusted);
        // Strip leading '1' from the 10-digit zero-padded fractional string.
        frac.erase(0, 1);
        while (!frac.empty() && frac.back() == '0') {
            frac.pop_back();
        }
        out.append(frac);
    }

    out.push_back('S');
    return out;
}

struct ParsedDurationParts {
    std::int64_t totalSeconds = 0;
    std::int64_t signedNanos = 0; // Same sign as seconds component; in (-1e9, 1e9).
    bool negateAll = false;
};

struct ParsedIntToken {
    std::int64_t value = 0;
    bool isNegative = false;
};

ParsedIntToken parseSignedIntToken(std::string_view text, std::size_t& pos) {
    if (pos >= text.size()) {
        throw SerializationException("Invalid ISO-8601 duration: " + std::string(text));
    }
    bool negative = false;
    if (text[pos] == '-') {
        negative = true;
        ++pos;
    } else if (text[pos] == '+') {
        ++pos;
    }

    const std::size_t digitsStart = pos;
    std::uint64_t accum = 0;
    const std::uint64_t limit =
        negative ? (static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) + 1ULL)
                 : static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());

    while (pos < text.size() && std::isdigit(static_cast<unsigned char>(text[pos]))) {
        const std::uint64_t digit = static_cast<std::uint64_t>(text[pos] - '0');
        if (accum > (limit - digit) / 10ULL) {
            throw SerializationException("Numeric overflow in ISO-8601 duration: " +
                                         std::string(text));
        }
        accum = accum * 10ULL + digit;
        ++pos;
    }

    if (pos == digitsStart) {
        throw SerializationException("Expected digits in ISO-8601 duration: " + std::string(text));
    }

    std::int64_t signedVal = 0;
    if (negative) {
        if (accum == static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) + 1ULL) {
            signedVal = std::numeric_limits<std::int64_t>::min();
        } else {
            signedVal = -static_cast<std::int64_t>(accum);
        }
    } else {
        signedVal = static_cast<std::int64_t>(accum);
    }

    return ParsedIntToken{signedVal, negative};
}

ParsedDurationParts parseIso8601Parts(std::string_view text) {
    if (text.empty()) {
        throw SerializationException("Cannot parse empty string as Duration");
    }

    std::size_t pos = 0;
    ParsedDurationParts parts;

    if (text[pos] == '-') {
        parts.negateAll = true;
        ++pos;
    } else if (text[pos] == '+') {
        ++pos;
    }

    if (pos >= text.size() || (text[pos] != 'P' && text[pos] != 'p')) {
        throw SerializationException("Duration must begin with 'P': " + std::string(text));
    }
    ++pos;

    bool hasAnyComponent = false;
    std::int64_t days = 0;
    std::int64_t hours = 0;
    std::int64_t minutes = 0;
    std::int64_t seconds = 0;
    std::int64_t nanos = 0;
    bool secondsNegative = false;

    if (pos < text.size() && text[pos] != 'T' && text[pos] != 't') {
        const ParsedIntToken dayTok = parseSignedIntToken(text, pos);
        if (pos >= text.size() || (text[pos] != 'D' && text[pos] != 'd')) {
            throw SerializationException("Expected 'D' designator in Duration: " +
                                         std::string(text));
        }
        ++pos;
        days = dayTok.value;
        hasAnyComponent = true;
    }

    if (pos < text.size()) {
        if (text[pos] != 'T' && text[pos] != 't') {
            throw SerializationException("Expected 'T' designator in Duration: " +
                                         std::string(text));
        }
        ++pos;

        bool hasTimeComponent = false;
        bool seenH = false;
        bool seenM = false;
        bool seenS = false;

        while (pos < text.size()) {
            const ParsedIntToken tok = parseSignedIntToken(text, pos);
            if (pos >= text.size()) {
                throw SerializationException("Missing unit designator in Duration: " +
                                             std::string(text));
            }
            const char unit = text[pos];
            if ((unit == 'H' || unit == 'h') && !seenH && !seenM && !seenS) {
                hours = tok.value;
                seenH = true;
                hasTimeComponent = true;
                ++pos;
            } else if ((unit == 'M' || unit == 'm') && !seenM && !seenS) {
                minutes = tok.value;
                seenM = true;
                hasTimeComponent = true;
                ++pos;
            } else if ((unit == 'S' || unit == 's' || unit == '.' || unit == ',') && !seenS) {
                seconds = tok.value;
                secondsNegative = tok.isNegative;
                if (unit == '.' || unit == ',') {
                    ++pos;
                    std::size_t fracDigits = 0;
                    std::int64_t fracVal = 0;
                    while (pos < text.size() &&
                           std::isdigit(static_cast<unsigned char>(text[pos]))) {
                        if (fracDigits >= 9) {
                            throw SerializationException(
                                "Too many fractional second digits in Duration: " +
                                std::string(text));
                        }
                        fracVal = fracVal * 10 + (text[pos] - '0');
                        ++fracDigits;
                        ++pos;
                    }
                    while (fracDigits < 9) {
                        fracVal *= 10;
                        ++fracDigits;
                    }
                    nanos = fracVal;
                }
                if (pos >= text.size() || (text[pos] != 'S' && text[pos] != 's')) {
                    throw SerializationException("Expected 'S' designator in Duration: " +
                                                 std::string(text));
                }
                ++pos;
                seenS = true;
                hasTimeComponent = true;
            } else {
                throw SerializationException("Unexpected token in Duration: " + std::string(text));
            }
        }

        if (!hasTimeComponent) {
            throw SerializationException("Duration 'T' designator must be followed by time fields: " +
                                         std::string(text));
        }
        hasAnyComponent = true;
    }

    if (!hasAnyComponent || pos != text.size()) {
        throw SerializationException("Invalid ISO-8601 duration: " + std::string(text));
    }

    std::int64_t totalSecs = checkedMul(days, kSecondsPerDay, text);
    totalSecs = checkedAdd(totalSecs, checkedMul(hours, kSecondsPerHour, text), text);
    totalSecs = checkedAdd(totalSecs, checkedMul(minutes, kSecondsPerMinute, text), text);
    totalSecs = checkedAdd(totalSecs, seconds, text);

    parts.totalSeconds = totalSecs;
    parts.signedNanos = secondsNegative ? -nanos : nanos;
    return parts;
}

} // namespace

nlohmann::json DurationSerializer::write(const UncivJson&, const gdx::Duration& duration) const {
    return toJson(duration);
}

gdx::Duration DurationSerializer::read(const UncivJson&, const nlohmann::json& jsonData) const {
    return fromJson(jsonData);
}

void DurationSerializer::write(UncivJson& json, gdx::Duration duration) const {
    json.writeValue(formatDuration(duration));
}

std::string DurationSerializer::formatDuration(gdx::Duration duration) {
    const std::int64_t totalMillis = duration.count();
    std::int64_t secs = totalMillis / kMillisPerSecond;
    std::int64_t remMillis = totalMillis % kMillisPerSecond;
    if (remMillis < 0) {
        --secs;
        remMillis += kMillisPerSecond;
    }
    const std::int32_t nanos = static_cast<std::int32_t>(remMillis * kNanosPerMilli);
    return formatSecondsAndNanos(secs, nanos);
}

std::string DurationSerializer::formatDurationNanos(std::chrono::nanoseconds duration) {
    const std::int64_t totalNanos = duration.count();
    std::int64_t secs = totalNanos / kNanosPerSecond;
    std::int64_t remNanos = totalNanos % kNanosPerSecond;
    if (remNanos < 0) {
        --secs;
        remNanos += kNanosPerSecond;
    }
    return formatSecondsAndNanos(secs, static_cast<std::int32_t>(remNanos));
}

gdx::Duration DurationSerializer::parseDuration(std::string_view text) {
    const ParsedDurationParts parts = parseIso8601Parts(text);
    const std::int64_t secsAsMillis = checkedMul(parts.totalSeconds, kMillisPerSecond, text);
    const std::int64_t fracMillis = parts.signedNanos / kNanosPerMilli;
    std::int64_t totalMillis = checkedAdd(secsAsMillis, fracMillis, text);
    if (parts.negateAll) {
        totalMillis = checkedNegate(totalMillis, text);
    }
    return gdx::Duration(totalMillis);
}

std::chrono::nanoseconds DurationSerializer::parseDurationNanos(std::string_view text) {
    const ParsedDurationParts parts = parseIso8601Parts(text);
    const std::int64_t secsAsNanos = checkedMul(parts.totalSeconds, kNanosPerSecond, text);
    std::int64_t totalNanos = checkedAdd(secsAsNanos, parts.signedNanos, text);
    if (parts.negateAll) {
        totalNanos = checkedNegate(totalNanos, text);
    }
    return std::chrono::nanoseconds(totalNanos);
}

nlohmann::json DurationSerializer::toJson(gdx::Duration duration) {
    return nlohmann::json(formatDuration(duration));
}

gdx::Duration DurationSerializer::fromJson(const nlohmann::json& jsonData) {
    if (jsonData.is_string()) {
        return parseDuration(jsonData.get_ref<const std::string&>());
    }
    const nlohmann::json& unwrapped = detail::unwrapGdxValue(jsonData);
    if (unwrapped.is_string()) {
        return parseDuration(unwrapped.get_ref<const std::string&>());
    }
    throw SerializationException("Expected ISO-8601 duration string in JSON, got: " +
                                 jsonData.dump());
}

} // namespace unciv::json
