#include "unciv/models/ruleset/tile/TerrainType.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::models::ruleset::tile {

namespace {

std::size_t terrainTypeIndex(TerrainType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(TERRAIN_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid TerrainType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<TerrainTypeMetadata, TERRAIN_TYPE_COUNT>& metadataTable() {
    static const std::array<TerrainTypeMetadata, TERRAIN_TYPE_COUNT> kTable = {{
        {TerrainType::Land, "Land", true},
        {TerrainType::Water, "Water", true},
        {TerrainType::TerrainFeature, "TerrainFeature", false},
        {TerrainType::NaturalWonder, "NaturalWonder", false}
    }};
    return kTable;
}

const std::unordered_map<std::string, TerrainType>& valuesAsMap() {
    static const std::unordered_map<std::string, TerrainType> kMap = [] {
        std::unordered_map<std::string, TerrainType> map;
        map.reserve(TERRAIN_TYPE_COUNT);
        for (const auto& meta : metadataTable()) {
            map.emplace(meta.name, meta.type);
        }
        return map;
    }();
    return kMap;
}

} // namespace

const std::array<TerrainType, TERRAIN_TYPE_COUNT>& TerrainTypeUtil::entries() {
    static const std::array<TerrainType, TERRAIN_TYPE_COUNT> kEntries = {
        TerrainType::Land,
        TerrainType::Water,
        TerrainType::TerrainFeature,
        TerrainType::NaturalWonder
    };
    return kEntries;
}

const std::array<TerrainType, TERRAIN_TYPE_COUNT>& TerrainTypeUtil::values() {
    return entries();
}

const TerrainTypeMetadata& TerrainTypeUtil::metadata(TerrainType type) {
    return metadataTable()[terrainTypeIndex(type)];
}

const std::string& TerrainTypeUtil::name(TerrainType type) {
    return metadata(type).name;
}

bool TerrainTypeUtil::isBaseTerrain(TerrainType type) {
    return metadata(type).isBaseTerrain;
}

int TerrainTypeUtil::ordinal(TerrainType type) {
    return static_cast<int>(terrainTypeIndex(type));
}

TerrainType TerrainTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::tile::TerrainType." +
            std::string(typeName));
    }
    return *parsed;
}

std::optional<TerrainType> TerrainTypeUtil::safeValueOf(std::string_view typeName) {
    const auto& map = valuesAsMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool TerrainTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& TerrainTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : metadataTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json TerrainTypeUtil::toJson(TerrainType type) {
    return nlohmann::json(name(type));
}

TerrainType TerrainTypeUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for TerrainType");
    }
    return valueOf(j.get<std::string>());
}

const TerrainTypeMetadata& terrainTypeMetadata(TerrainType type) {
    return TerrainTypeUtil::metadata(type);
}

const std::string& terrainTypeName(TerrainType type) {
    return TerrainTypeUtil::name(type);
}

bool isBaseTerrain(TerrainType type) {
    return TerrainTypeUtil::isBaseTerrain(type);
}

TerrainType terrainTypeValueOf(std::string_view typeName) {
    return TerrainTypeUtil::valueOf(typeName);
}

std::optional<TerrainType> terrainTypeSafeValueOf(std::string_view typeName) {
    return TerrainTypeUtil::safeValueOf(typeName);
}

std::ostream& operator<<(std::ostream& os, TerrainType type) {
    return os << TerrainTypeUtil::name(type);
}

void to_json(nlohmann::json& j, TerrainType type) {
    j = TerrainTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, TerrainType& type) {
    type = TerrainTypeUtil::fromJson(j);
}

} // namespace unciv::models::ruleset::tile
