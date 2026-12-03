#include "models/TileResource.hpp"

namespace unciv {

TileResource::TileResource(const std::string& type) : type(type) {}

nlohmann::json TileResource::toJson() const {
    nlohmann::json j;
    j["type"] = type;
    j["name"] = name;
    j["description"] = description;
    j["civilopedia"] = civilopedia;
    j["resourceClass"] = resourceClass;
    j["food"] = food;
    j["production"] = production;
    j["gold"] = gold;
    j["science"] = science;
    j["culture"] = culture;
    j["faith"] = faith;
    j["happiness"] = happiness;
    j["terrains"] = terrains;
    j["features"] = features;
    j["requiredTech"] = requiredTech;
    j["improvement"] = improvement;
    j["building"] = building;
    j["revealedBy"] = revealedBy;
    j["improvementStats"] = improvementStats.toJson();
    j["quantity"] = quantity;
    return j;
}

std::unique_ptr<TileResource> TileResource::fromJson(const nlohmann::json& j) {
    auto resource = std::make_unique<TileResource>(j["type"]);
    resource->name = j["name"];
    resource->description = j["description"];
    resource->civilopedia = j["civilopedia"];
    resource->resourceClass = j["resourceClass"];
    resource->food = j["food"];
    resource->production = j["production"];
    resource->gold = j["gold"];
    resource->science = j["science"];
    resource->culture = j["culture"];
    resource->faith = j["faith"];
    resource->happiness = j["happiness"];
    resource->terrains = j["terrains"].get<std::vector<std::string>>();
    resource->features = j["features"].get<std::vector<std::string>>();
    resource->requiredTech = j["requiredTech"];
    resource->improvement = j["improvement"];
    if (j.contains("building")) resource->building = j["building"];
    if (j.contains("revealedBy")) resource->revealedBy = j["revealedBy"];
    if (j.contains("improvementStats")) resource->improvementStats = FullStats::fromJson(j["improvementStats"]);
    resource->quantity = j["quantity"];
    return resource;
}

} // namespace unciv