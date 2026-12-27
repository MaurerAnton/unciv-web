#include "unciv/models/stats/NamedStats.hpp"

#include <utility>

namespace unciv::models::stats {

NamedStats::NamedStats(std::string nameValue) : INamed(), Stats() {
    this->name = std::move(nameValue);
}

NamedStats::NamedStats(std::string nameValue,
                       float productionVal,
                       float foodVal,
                       float goldVal,
                       float scienceVal,
                       float cultureVal,
                       float happinessVal,
                       float faithVal)
    : INamed(),
      Stats(productionVal, foodVal, goldVal, scienceVal, cultureVal, happinessVal, faithVal) {
    this->name = std::move(nameValue);
}

NamedStats::NamedStats(std::string nameValue, const Stats& stats)
    : INamed(), Stats(stats) {
    this->name = std::move(nameValue);
}

std::string NamedStats::toString() const {
    return name;
}

Stats NamedStats::cloneStats() const {
    return clone();
}

NamedStats NamedStats::cloneNamedStats() const {
    return NamedStats(name, clone());
}

bool NamedStats::equals(const NamedStats& other) const {
    return name == other.name && Stats::equals(other);
}

nlohmann::json NamedStats::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void NamedStats::writeToJson(nlohmann::json& j) const {
    if (!j.is_object()) {
        j = nlohmann::json::object();
    }
    if (!name.empty()) {
        j["name"] = name;
    }
    Stats::writeToJson(j);
}

void NamedStats::loadFromJson(const nlohmann::json& j) {
    Stats::loadFromJson(j);
    name.clear();
    if (j.is_object()) {
        const auto it = j.find("name");
        if (it != j.end() && it->is_string()) {
            name = it->get<std::string>();
        }
    }
}

NamedStats NamedStats::fromJson(const nlohmann::json& j) {
    NamedStats result;
    result.loadFromJson(j);
    return result;
}

void to_json(nlohmann::json& j, const NamedStats& namedStats) {
    j = namedStats.toJson();
}

void from_json(const nlohmann::json& j, NamedStats& namedStats) {
    namedStats.loadFromJson(j);
}

} // namespace unciv::models::stats
