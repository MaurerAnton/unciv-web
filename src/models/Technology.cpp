#include "models/Technology.hpp"

namespace unciv {

Technology::Technology(const std::string& type) : type(type) {}

nlohmann::json Technology::toJson() const {
    nlohmann::json j;
    j["type"] = type;
    j["researched"] = researched;
    j["researchProgress"] = researchProgress;
    j["turnsToResearch"] = turnsToResearch;
    j["cost"] = cost;
    j["era"] = era;
    j["prerequisites"] = prerequisites;
    j["enablesUnits"] = enablesUnits;
    j["enablesBuildings"] = enablesBuildings;
    j["enablesImprovements"] = enablesImprovements;
    j["abilities"] = abilities;
    j["description"] = description;
    return j;
}

std::unique_ptr<Technology> Technology::fromJson(const nlohmann::json& j) {
    auto tech = std::make_unique<Technology>(j["type"]);
    tech->researched = j["researched"];
    tech->researchProgress = j["researchProgress"];
    tech->turnsToResearch = j["turnsToResearch"];
    tech->cost = j["cost"];
    tech->era = j["era"];
    tech->prerequisites = j["prerequisites"].get<std::vector<std::string>>();
    tech->enablesUnits = j["enablesUnits"].get<std::vector<std::string>>();
    tech->enablesBuildings = j["enablesBuildings"].get<std::vector<std::string>>();
    tech->enablesImprovements = j["enablesImprovements"].get<std::vector<std::string>>();
    tech->abilities = j["abilities"].get<std::vector<std::string>>();
    tech->description = j["description"];
    return tech;
}

} // namespace unciv