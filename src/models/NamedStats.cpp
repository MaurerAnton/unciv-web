#include "models/NamedStats.hpp"

namespace unciv {

NamedStats::NamedStats(const std::string& name, int value)
    : name(name), value(value) {}

const std::string& NamedStats::getName() const {
    return name;
}

bool NamedStats::operator==(const NamedStats& other) const {
    return name == other.name && value == other.value;
}

bool NamedStats::operator!=(const NamedStats& other) const {
    return !(*this == other);
}

std::string NamedStats::toString() const {
    return name;
}

nlohmann::json NamedStats::toJson() const {
    nlohmann::json j;
    j["name"] = name;
    j["value"] = value;
    return j;
}

NamedStats NamedStats::fromJson(const nlohmann::json& j) {
    NamedStats stats;
    stats.name = j["name"];
    stats.value = j["value"];
    return stats;
}

} // namespace unciv
