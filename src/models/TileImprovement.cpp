#include <cmath>
#include "models/TileImprovement.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/GameBasics.hpp"
#include "models/TileResource.hpp"
#include "models/FullStats.hpp"
#include "models/StringUtils.hpp"

#include <map>
#include <sstream>

namespace unciv {

TileImprovement::TileImprovement(const std::string& type) : type(type) {}

int TileImprovement::GetTurnsToBuild(const CivilizationInfo* civInfo) const {
    // f7e7506b7: Citizenship (and the Pyramids' unique before it) cuts a
    // quarter off every improvement.
    float turnsToBuild = time;
    if (civInfo && civInfo->HasBuildingUnique("Worker construction increased 25%, provides 2 free workers"))
        turnsToBuild *= 0.75f;
    if (civInfo && civInfo->hasPolicy("Citizenship")) turnsToBuild *= 0.75f;
    return (int)std::lround(turnsToBuild);
}

std::string TileImprovement::GetDescription() const {
    std::ostringstream stringBuilder;
    FullStats stats;
    stats.food += food;
    stats.production += production;
    stats.gold += gold;
    stats.science += science;
    stats.culture += culture;
    stats.faith += faith;
    const std::string statsString = stats.toString();
    // 2b8fefe67: only show a stats line when this improvement actually has any.
    if (!statsString.empty()) stringBuilder << statsString << "\r\n";
    if (!terrains.empty())
        stringBuilder << "Can be built on " << StringUtils::join(terrains, ", ");

    // Which resources gain what from this improvement
    std::map<std::string, std::vector<std::string>> statsToResourceNames;
    for (const auto& [name, tileResource] : GameBasics::instance().resources) {
        if (tileResource->improvement != name) continue;
        const std::string resourceStats = tileResource->improvementStats.toString();
        statsToResourceNames[resourceStats].push_back(tileResource->name);
    }
    for (const auto& [resourceStats, resourceNames] : statsToResourceNames) {
        stringBuilder << "\r\n" << resourceStats << " for " << StringUtils::join(resourceNames, ", ");
    }

    if (!requiredTech.empty()) stringBuilder << "\r\nTech required: " << requiredTech;
    return stringBuilder.str();
}

nlohmann::json TileImprovement::toJson() const {
    nlohmann::json j;
    j["type"] = type;
    j["name"] = name;
    j["description"] = description;
    j["civilopedia"] = civilopedia;
    j["food"] = food;
    j["production"] = production;
    j["gold"] = gold;
    j["science"] = science;
    j["culture"] = culture;
    j["faith"] = faith;
    j["terrains"] = terrains;
    j["features"] = features;
    j["resources"] = resources;
    j["requiredTech"] = requiredTech;
    j["improvingTech"] = improvingTech;
    j["improvingTechStats"] = improvingTechStats.toJson();
    j["removesFeature"] = removesFeature;
    j["time"] = time;
    j["maintenance"] = maintenance;
    j["abilities"] = abilities;
    return j;
}

std::unique_ptr<TileImprovement> TileImprovement::fromJson(const nlohmann::json& j) {
    auto improvement = std::make_unique<TileImprovement>(j["type"]);
    improvement->name = j["name"];
    improvement->description = j["description"];
    improvement->civilopedia = j["civilopedia"];
    improvement->food = j["food"];
    improvement->production = j["production"];
    improvement->gold = j["gold"];
    improvement->science = j["science"];
    improvement->culture = j["culture"];
    improvement->faith = j["faith"];
    improvement->terrains = j["terrains"].get<std::vector<std::string>>();
    improvement->features = j["features"].get<std::vector<std::string>>();
    improvement->resources = j["resources"].get<std::vector<std::string>>();
    improvement->requiredTech = j["requiredTech"];
    improvement->removesFeature = j["removesFeature"];
    improvement->time = j["time"];
    improvement->maintenance = j["maintenance"];
    improvement->abilities = j["abilities"].get<std::vector<std::string>>();
    return improvement;
}

} // namespace unciv