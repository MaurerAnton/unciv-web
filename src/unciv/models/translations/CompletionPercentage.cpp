#include "unciv/models/translations/CompletionPercentage.hpp"

#include <charconv>
#include <cctype>
#include <cstdint>
#include <ostream>
#include <system_error>

namespace unciv::models::translations {

namespace {

// Strict Kotlin-style Int.toIntOrNull without internal whitespace trimming.
std::optional<int> parseStrictInt(std::string_view s) noexcept {
    if (s.empty()) return std::nullopt;
    const char* begin = s.data();
    const char* end = s.data() + s.size();
    if (*begin == '+') {
        ++begin;
        if (begin == end || *begin == '-' || *begin == '+') return std::nullopt;
    }
    int value = 0;
    auto [ptr, ec] = std::from_chars(begin, end, value);
    if (ec != std::errc{} || ptr != end) return std::nullopt;
    return value;
}

std::string_view trimAsciiWhitespace(std::string_view text) noexcept {
    std::size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(start, end - start);
}

} // namespace

const CompletionPercentage CompletionPercentage::ZERO(0);
const CompletionPercentage CompletionPercentage::COMPLETE(1000);

std::string CompletionPercentage::toFileString() const {
    return std::to_string(tenths_ / 10) + "." + std::to_string(tenths_ % 10);
}

std::string CompletionPercentage::toDisplayString() const {
    if (tenths_ >= 990 && tenths_ < 1000) {
        return toFileString();
    }
    return std::to_string(tenths_ / 10);
}

CompletionPercentage CompletionPercentage::of(int translated, int total) noexcept {
    if (total <= 0 || translated >= total) return COMPLETE;
    if (translated <= 0) return ZERO;
    const std::int64_t scaled =
        (static_cast<std::int64_t>(translated) * 1000LL) / static_cast<std::int64_t>(total);
    return CompletionPercentage(static_cast<int>(scaled));
}

std::optional<CompletionPercentage> CompletionPercentage::parse(std::string_view text) {
    const std::string_view trimmed = trimAsciiWhitespace(text);
    const std::size_t dot = trimmed.find('.');

    const std::string_view wholeView =
        (dot == std::string_view::npos) ? trimmed : trimmed.substr(0, dot);
    const auto wholeOpt = parseStrictInt(wholeView);
    if (!wholeOpt.has_value()) return std::nullopt;
    const int whole = *wholeOpt;

    int fraction = 0;
    if (dot != std::string_view::npos) {
        const std::string_view afterDot = trimmed.substr(dot + 1);
        if (afterDot.empty()) return std::nullopt;
        const auto fracOpt = parseStrictInt(afterDot.substr(0, 1));
        if (!fracOpt.has_value()) return std::nullopt;
        fraction = *fracOpt;
    }

    if (whole < 0 || fraction < 0 || whole > 100) return std::nullopt;
    const int tenths = whole * 10 + fraction;
    if (tenths > 1000) return std::nullopt;
    return CompletionPercentage(tenths);
}

nlohmann::json CompletionPercentage::toJson() const {
    return toFileString();
}

CompletionPercentage CompletionPercentage::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        if (auto parsed = parse(j.get<std::string>())) {
            return *parsed;
        }
        return ZERO;
    }
    if (j.is_number_integer()) {
        const int whole = j.get<int>();
        if (whole <= 0) return ZERO;
        if (whole >= 100) return COMPLETE;
        return CompletionPercentage(whole * 10);
    }
    if (j.is_number()) {
        const double val = j.get<double>();
        if (val <= 0.0) return ZERO;
        if (val >= 100.0) return COMPLETE;
        const int tenths = static_cast<int>(val * 10.0 + 1e-9);
        return tenths >= 1000 ? COMPLETE : CompletionPercentage(tenths);
    }
    if (j.is_object() && j.contains("tenths") && j.at("tenths").is_number_integer()) {
        const int t = j.at("tenths").get<int>();
        if (t <= 0) return ZERO;
        if (t >= 1000) return COMPLETE;
        return CompletionPercentage(t);
    }
    return ZERO;
}

std::ostream& operator<<(std::ostream& os, const CompletionPercentage& percentage) {
    return os << percentage.toFileString();
}

void to_json(nlohmann::json& j, const CompletionPercentage& percentage) {
    j = percentage.toJson();
}

void from_json(const nlohmann::json& j, CompletionPercentage& percentage) {
    percentage = CompletionPercentage::fromJson(j);
}

} // namespace unciv::models::translations
