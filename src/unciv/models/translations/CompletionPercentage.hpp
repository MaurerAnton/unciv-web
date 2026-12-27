#pragma once

#include <compare>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::models::translations {

/**
 * A completion percentage with exactly one fraction digit (0.0 .. 100.0), stored as tenths.
 * File format is always "99.9" / "98.0" / "33.7".
 * The display form rounds fractions down except when >= 99%, which are displayed with
 * the fraction as translator incentive.
 * A single missing translation will always be "99.9" as rounding up would be a lie.
 *
 * Mirrors com.unciv.models.translations.CompletionPercentage 1:1.
 */
class CompletionPercentage {
public:
    /** Default-constructs to ZERO (0.0%) so value can be stored directly in maps. */
    constexpr CompletionPercentage() noexcept = default;

    /** Raw value in tenths of a percent (0..1000). */
    constexpr int tenths() const noexcept { return tenths_; }

    /** The whole-percent part, for code that still wants the old integer behavior. */
    constexpr int toWholeInt() const noexcept { return tenths_ / 10; }

    /** For the percentages file: always one fraction digit, e.g. "100.0", "99.9", "98.0". */
    std::string toFileString() const;

    /** For the UI: "100", "99.9", "98". */
    std::string toDisplayString() const;

    /** Three-way comparison mirroring Kotlin Comparable<CompletionPercentage>.compareTo. */
    constexpr int compareTo(const CompletionPercentage& other) const noexcept {
        return (tenths_ > other.tenths_) - (tenths_ < other.tenths_);
    }

    std::string toString() const { return toFileString(); }

    constexpr bool operator==(const CompletionPercentage& other) const noexcept = default;
    constexpr std::strong_ordering operator<=>(const CompletionPercentage& other) const noexcept = default;

    static const CompletionPercentage ZERO;
    static const CompletionPercentage COMPLETE;

    /** Static-init-safe constexpr equivalents of ZERO and COMPLETE. */
    static constexpr CompletionPercentage zero() noexcept { return CompletionPercentage(0); }
    static constexpr CompletionPercentage complete() noexcept { return CompletionPercentage(1000); }

    /** Truncates (never rounds up), so 100.0 means exactly nothing missing. */
    static CompletionPercentage of(int translated, int total) noexcept;

    /**
     * Accepts "99.9", "98.0" and the legacy integer form "98". Extra fraction digits are truncated.
     * @return std::nullopt if malformed or out of range.
     */
    static std::optional<CompletionPercentage> parse(std::string_view text);

    nlohmann::json toJson() const;
    static CompletionPercentage fromJson(const nlohmann::json& j);

private:
    explicit constexpr CompletionPercentage(int tenths) noexcept : tenths_(tenths) {}

    int tenths_ = 0;
};

std::ostream& operator<<(std::ostream& os, const CompletionPercentage& percentage);

void to_json(nlohmann::json& j, const CompletionPercentage& percentage);
void from_json(const nlohmann::json& j, CompletionPercentage& percentage);

} // namespace unciv::models::translations

namespace std {

template <>
struct hash<unciv::models::translations::CompletionPercentage> {
    std::size_t operator()(const unciv::models::translations::CompletionPercentage& p) const noexcept {
        return std::hash<int>{}(p.tenths());
    }
};

} // namespace std
