#include "models/Terrain.hpp"

namespace unciv {

Terrain::Terrain(const std::string& type) : type(type) {}

nlohmann::json Terrain::toJson() const {
    nlohmann::json j;
    j["type"] = type;
    j["name"] = name;
    j["description"] = description;
    j["civilopedia"] = civilopedia;
    j["strategy"] = strategy;
    j["water"] = water;
    j["impassable"] = impassable;
    j["movement"] = movement;
    j["defenceBonus"] = defenceBonus;
    j["food"] = food;
    j["production"] = production;
    j["gold"] = gold;
    j["science"] = science;
    j["culture"] = culture;
    j["faith"] = faith;
    j["features"] = features;
    j["resources"] = resources;
    j["improvements"] = improvements;
    return j;
}

std::unique_ptr<Terrain> Terrain::fromJson(const nlohmann::json& j) {
    auto terrain = std::make_unique<Terrain>(j["type"]);
    terrain->name = j["name"];
    terrain->description = j["description"];
    terrain->civilopedia = j["civilopedia"];
    terrain->strategy = j["strategy"];
    terrain->water = j["water"];
    terrain->impassable = j["impassable"];
    terrain->movement = j["movement"];
    terrain->defenceBonus = j.value("defenceBonus", 0.0f);
    terrain->food = j["food"];
    terrain->production = j["production"];
    terrain->gold = j["gold"];
    terrain->science = j["science"];
    terrain->culture = j["culture"];
    terrain->faith = j["faith"];
    terrain->features = j["features"].get<std::vector<std::string>>();
    terrain->resources = j["resources"].get<std::vector<std::string>>();
    terrain->improvements = j["improvements"].get<std::vector<std::string>>();
    return terrain;
}

} // namespace unciv