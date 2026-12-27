#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::json {

/**
 * Serializer for gdx::Duration (mirroring java.time.Duration ISO-8601 format).
 *
 * Mirrors com.unciv.json.DurationSerializer:
 * - Writes durations as ISO-8601 strings matching java.time.Duration.toString()
 *   (e.g. "PT0S", "PT5M", "PT1H30M15.25S", "PT-0.5S").
 * - Parses ISO-8601 duration strings matching java.time.Duration.parse()
 *   (supporting optional sign, days 'D', hours 'H', minutes 'M', seconds 'S',
 *   and up to 9 fractional second digits with '.' or ',').
 */
class DurationSerializer : public JsonSerializer<gdx::Duration> {
public:
    nlohmann::json write(const UncivJson& json, const gdx::Duration& duration) const override;
    gdx::Duration read(const UncivJson& json, const nlohmann::json& jsonData) const override;

    /** Imperative LibGDX-style write overload. */
    void write(UncivJson& json, gdx::Duration duration) const;

    /** Formats a millisecond duration into java.time.Duration ISO-8601 text. */
    static std::string formatDuration(gdx::Duration duration);

    /** Formats a nanosecond duration into java.time.Duration ISO-8601 text. */
    static std::string formatDurationNanos(std::chrono::nanoseconds duration);

    /**
     * Parses a java.time.Duration ISO-8601 string into gdx::Duration (milliseconds).
     * @throws SerializationException if the input is not a valid ISO-8601 duration.
     */
    static gdx::Duration parseDuration(std::string_view text);

    /**
     * Parses a java.time.Duration ISO-8601 string into std::chrono::nanoseconds.
     * @throws SerializationException if the input is not a valid ISO-8601 duration or overflows.
     */
    static std::chrono::nanoseconds parseDurationNanos(std::string_view text);

    static nlohmann::json toJson(gdx::Duration duration);
    static gdx::Duration fromJson(const nlohmann::json& jsonData);
};

} // namespace unciv::json
