#include "unciv/models/ruleset/tech/TechColumn.hpp"

#include "gdx/KotlinCompat.hpp"

#include <mutex>
#include <utility>

namespace unciv::models::ruleset::tech {

namespace {

std::mutex& techHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TechColumn::TechnologyJsonHooks& techHooksSlot() {
    static TechColumn::TechnologyJsonHooks hooks;
    return hooks;
}

TechColumn::TechnologyJsonHooks currentTechHooks() {
    std::lock_guard<std::mutex> lock(techHooksMutex());
    return techHooksSlot();
}

int parseJsonInt(const nlohmann::json& elem, int fallback) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_float()) {
        return static_cast<int>(elem.get<double>());
    }
    if (elem.is_string()) {
        if (auto parsed = gdx::str::toIntOrNull(elem.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    if (elem.is_object()) {
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonInt(*it, fallback);
        }
    }
    return fallback;
}

} // namespace

TechColumn::TechColumn() = default;

TechColumn::TechColumn(int columnNumberValue,
                       std::string eraValue,
                       int techCostValue,
                       int buildingCostValue,
                       int wonderCostValue)
    : columnNumber(columnNumberValue),
      era(std::move(eraValue)),
      techCost(techCostValue),
      buildingCost(buildingCostValue),
      wonderCost(wonderCostValue) {}

TechColumn::TechColumn(const TechColumn& other) = default;
TechColumn& TechColumn::operator=(const TechColumn& other) = default;
TechColumn::TechColumn(TechColumn&& other) noexcept = default;
TechColumn& TechColumn::operator=(TechColumn&& other) noexcept = default;
TechColumn::~TechColumn() = default;

TechColumn TechColumn::cloneMetadata() const {
    return TechColumn(columnNumber, era, techCost, buildingCost, wonderCost);
}

void TechColumn::setTechnologyJsonHooks(TechnologyJsonHooks hooks) {
    std::lock_guard<std::mutex> lock(techHooksMutex());
    techHooksSlot() = std::move(hooks);
}

void TechColumn::clearTechnologyJsonHooks() {
    std::lock_guard<std::mutex> lock(techHooksMutex());
    techHooksSlot() = TechnologyJsonHooks{};
}

nlohmann::json TechColumn::toJson() const {
    const auto hooks = currentTechHooks();
    return toJson(hooks.toJson);
}

nlohmann::json TechColumn::toJson(const TechSerializer& techSerializer) const {
    nlohmann::json j = nlohmann::json::object();
    j["columnNumber"] = columnNumber;
    if (!era.empty()) {
        j["era"] = era;
    }
    if (techCost != 0) {
        j["techCost"] = techCost;
    }
    if (buildingCost != -1) {
        j["buildingCost"] = buildingCost;
    }
    if (wonderCost != -1) {
        j["wonderCost"] = wonderCost;
    }

    nlohmann::json techsArr = nlohmann::json::array();
    if (!techs.empty() && techSerializer) {
        for (const auto& techPtr : techs) {
            if (techPtr) {
                techsArr.push_back(techSerializer(*techPtr));
            }
        }
    } else if (!rawTechsJson.empty()) {
        for (const auto& rawTech : rawTechsJson) {
            techsArr.push_back(rawTech);
        }
    }
    if (!techsArr.empty()) {
        j["techs"] = std::move(techsArr);
    }

    return j;
}

void TechColumn::loadFromJson(const nlohmann::json& j) {
    const auto hooks = currentTechHooks();
    loadFromJson(j, hooks.fromJson);
}

void TechColumn::loadFromJson(const nlohmann::json& j, const TechDeserializer& techDeserializer) {
    columnNumber = 0;
    era.clear();
    techs.clear();
    rawTechsJson.clear();
    techCost = 0;
    buildingCost = -1;
    wonderCost = -1;

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("columnNumber"); it != j.end() && !it->is_null()) {
        columnNumber = parseJsonInt(*it, 0);
    }
    if (const auto it = j.find("era"); it != j.end() && it->is_string()) {
        era = it->get<std::string>();
    }
    if (const auto it = j.find("techCost"); it != j.end() && !it->is_null()) {
        techCost = parseJsonInt(*it, 0);
    }
    if (const auto it = j.find("buildingCost"); it != j.end() && !it->is_null()) {
        buildingCost = parseJsonInt(*it, -1);
    }
    if (const auto it = j.find("wonderCost"); it != j.end() && !it->is_null()) {
        wonderCost = parseJsonInt(*it, -1);
    }
    if (const auto it = j.find("techs"); it != j.end() && it->is_array()) {
        rawTechsJson.reserve(it->size());
        if (techDeserializer) {
            techs.reserve(it->size());
        }
        for (const auto& techElem : *it) {
            rawTechsJson.push_back(techElem);
            if (techDeserializer) {
                if (auto techPtr = techDeserializer(techElem)) {
                    techs.push_back(std::move(techPtr));
                }
            }
        }
    }
}

TechColumn TechColumn::fromJson(const nlohmann::json& j) {
    TechColumn column;
    column.loadFromJson(j);
    return column;
}

TechColumn TechColumn::fromJson(const nlohmann::json& j, const TechDeserializer& techDeserializer) {
    TechColumn column;
    column.loadFromJson(j, techDeserializer);
    return column;
}

bool TechColumn::operator==(const TechColumn& other) const {
    return columnNumber == other.columnNumber &&
           era == other.era &&
           techs == other.techs &&
           techCost == other.techCost &&
           buildingCost == other.buildingCost &&
           wonderCost == other.wonderCost &&
           rawTechsJson == other.rawTechsJson;
}

void to_json(nlohmann::json& j, const TechColumn& column) {
    j = column.toJson();
}

void from_json(const nlohmann::json& j, TechColumn& column) {
    column.loadFromJson(j);
}

} // namespace unciv::models::ruleset::tech
