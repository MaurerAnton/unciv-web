#include "models/TechColumn.hpp"

namespace unciv {

nlohmann::json TechColumn::toJson() const {
    nlohmann::json j;
    j["name"] = name;
    j["x"] = x;
    j["y"] = y;
    j["columnIndex"] = columnIndex;
    j["isStartingTech"] = isStartingTech;
    return j;
}

TechColumn TechColumn::fromJson(const nlohmann::json& j) {
    TechColumn col;
    col.name = j["name"];
    col.x = j["x"];
    col.y = j["y"];
    col.columnIndex = j["columnIndex"];
    col.isStartingTech = j["isStartingTech"];
    return col;
}

} // namespace unciv