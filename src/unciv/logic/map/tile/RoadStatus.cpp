#include "unciv/logic/map/tile/RoadStatus.hpp"

#include "unciv/models/ruleset/Ruleset.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::logic::map::tile {

namespace {

std::size_t roadStatusIndex(RoadStatus status) {
    const int raw = static_cast<int>(status);
    if (raw < 0 || raw >= static_cast<int>(ROAD_STATUS_COUNT)) {
        throw std::invalid_argument("Invalid RoadStatus enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<RoadStatusMetadata, ROAD_STATUS_COUNT>& metadataTable() {
    static const std::array<RoadStatusMetadata, ROAD_STATUS_COUNT> kTable = {{
        {RoadStatus::None, "None", 0, 1.0f, 1.0f, std::nullopt},
        {RoadStatus::Road, "Road", 1, 0.5f, 1.0f / 3.0f, std::string("Remove Road")},
        {RoadStatus::Railroad, "Railroad", 2, 0.1f, 0.1f, std::string("Remove Railroad")}
    }};
    return kTable;
}

const std::unordered_map<std::string, RoadStatus>& valuesAsMap() {
    static const std::unordered_map<std::string, RoadStatus> kMap = [] {
        std::unordered_map<std::string, RoadStatus> map;
        map.reserve(ROAD_STATUS_COUNT);
        for (const auto& meta : metadataTable()) {
            map.emplace(meta.name, meta.status);
        }
        return map;
    }();
    return kMap;
}

} // namespace

const std::array<RoadStatus, ROAD_STATUS_COUNT>& RoadStatusUtil::entries() {
    static const std::array<RoadStatus, ROAD_STATUS_COUNT> kEntries = {
        RoadStatus::None,
        RoadStatus::Road,
        RoadStatus::Railroad
    };
    return kEntries;
}

const std::array<RoadStatus, ROAD_STATUS_COUNT>& RoadStatusUtil::values() {
    return entries();
}

const RoadStatusMetadata& RoadStatusUtil::metadata(RoadStatus status) {
    return metadataTable()[roadStatusIndex(status)];
}

const std::string& RoadStatusUtil::name(RoadStatus status) {
    return metadata(status).name;
}

int RoadStatusUtil::ordinal(RoadStatus status) {
    return static_cast<int>(roadStatusIndex(status));
}

int RoadStatusUtil::upkeep(RoadStatus status) {
    return metadata(status).upkeep;
}

float RoadStatusUtil::movement(RoadStatus status) {
    return metadata(status).movement;
}

float RoadStatusUtil::movementImproved(RoadStatus status) {
    return metadata(status).movementImproved;
}

const std::optional<std::string>& RoadStatusUtil::removeAction(RoadStatus status) {
    return metadata(status).removeAction;
}

const models::ruleset::tile::TileImprovement* RoadStatusUtil::improvement(
    RoadStatus status,
    const models::ruleset::Ruleset& ruleset) {
    return ruleset.tileImprovements.getPtr(name(status));
}

models::ruleset::tile::TileImprovement* RoadStatusUtil::improvement(
    RoadStatus status,
    models::ruleset::Ruleset& ruleset) {
    return ruleset.tileImprovements.getPtr(name(status));
}

RoadStatus RoadStatusUtil::valueOf(std::string_view statusName) {
    const auto parsed = safeValueOf(statusName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::map::tile::RoadStatus." +
            std::string(statusName));
    }
    return *parsed;
}

std::optional<RoadStatus> RoadStatusUtil::safeValueOf(std::string_view statusName) {
    const auto& map = valuesAsMap();
    const auto it = map.find(std::string(statusName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<RoadStatus> RoadStatusUtil::fromRemoveAction(std::string_view actionName) {
    for (const auto& meta : metadataTable()) {
        if (meta.removeAction.has_value() && *meta.removeAction == actionName) {
            return meta.status;
        }
    }
    return std::nullopt;
}

bool RoadStatusUtil::isValid(std::string_view statusName) {
    return safeValueOf(statusName).has_value();
}

const gdx::OrderedSet<std::string>& RoadStatusUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : metadataTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json RoadStatusUtil::toJson(RoadStatus status) {
    return nlohmann::json(name(status));
}

RoadStatus RoadStatusUtil::fromJson(const nlohmann::json& j) {
    if (j.is_object() && j.contains("value") &&
        (j.size() == 1 || (j.size() == 2 && j.contains("class")))) {
        return fromJson(j.at("value"));
    }
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for RoadStatus");
    }
    return valueOf(j.get_ref<const std::string&>());
}

const RoadStatusMetadata& roadStatusMetadata(RoadStatus status) {
    return RoadStatusUtil::metadata(status);
}

const std::string& roadStatusName(RoadStatus status) {
    return RoadStatusUtil::name(status);
}

int roadStatusOrdinal(RoadStatus status) {
    return RoadStatusUtil::ordinal(status);
}

int roadStatusUpkeep(RoadStatus status) {
    return RoadStatusUtil::upkeep(status);
}

float roadStatusMovement(RoadStatus status) {
    return RoadStatusUtil::movement(status);
}

float roadStatusMovementImproved(RoadStatus status) {
    return RoadStatusUtil::movementImproved(status);
}

const std::optional<std::string>& roadStatusRemoveAction(RoadStatus status) {
    return RoadStatusUtil::removeAction(status);
}

const models::ruleset::tile::TileImprovement* roadStatusImprovement(
    RoadStatus status,
    const models::ruleset::Ruleset& ruleset) {
    return RoadStatusUtil::improvement(status, ruleset);
}

models::ruleset::tile::TileImprovement* roadStatusImprovement(
    RoadStatus status,
    models::ruleset::Ruleset& ruleset) {
    return RoadStatusUtil::improvement(status, ruleset);
}

RoadStatus roadStatusValueOf(std::string_view statusName) {
    return RoadStatusUtil::valueOf(statusName);
}

std::optional<RoadStatus> roadStatusSafeValueOf(std::string_view statusName) {
    return RoadStatusUtil::safeValueOf(statusName);
}

std::ostream& operator<<(std::ostream& os, RoadStatus status) {
    return os << RoadStatusUtil::name(status);
}

void to_json(nlohmann::json& j, RoadStatus status) {
    j = RoadStatusUtil::name(status);
}

void from_json(const nlohmann::json& j, RoadStatus& status) {
    status = RoadStatusUtil::fromJson(j);
}

} // namespace unciv::logic::map::tile
