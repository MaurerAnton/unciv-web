#include "unciv/models/ruleset/tile/ResourceType.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::models::ruleset::tile {

namespace {

std::size_t resourceTypeIndex(ResourceType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(RESOURCE_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid ResourceType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<ResourceTypeMetadata, RESOURCE_TYPE_COUNT>& metadataTable() {
    static const std::array<ResourceTypeMetadata, RESOURCE_TYPE_COUNT> kTable = {{
        {ResourceType::Luxury, "Luxury", "#ffd800"},
        {ResourceType::Strategic, "Strategic", "#c14d00"},
        {ResourceType::Bonus, "Bonus", "#a8c3c9"}
    }};
    return kTable;
}

const std::unordered_map<std::string, ResourceType>& valuesAsMap() {
    static const std::unordered_map<std::string, ResourceType> kMap = [] {
        std::unordered_map<std::string, ResourceType> map;
        map.reserve(RESOURCE_TYPE_COUNT);
        for (const auto& meta : metadataTable()) {
            map.emplace(meta.name, meta.type);
        }
        return map;
    }();
    return kMap;
}

} // namespace

const std::array<ResourceType, RESOURCE_TYPE_COUNT>& ResourceTypeUtil::entries() {
    static const std::array<ResourceType, RESOURCE_TYPE_COUNT> kEntries = {
        ResourceType::Luxury,
        ResourceType::Strategic,
        ResourceType::Bonus
    };
    return kEntries;
}

const std::array<ResourceType, RESOURCE_TYPE_COUNT>& ResourceTypeUtil::values() {
    return entries();
}

const ResourceTypeMetadata& ResourceTypeUtil::metadata(ResourceType type) {
    return metadataTable()[resourceTypeIndex(type)];
}

const std::string& ResourceTypeUtil::name(ResourceType type) {
    return metadata(type).name;
}

const std::string& ResourceTypeUtil::color(ResourceType type) {
    return metadata(type).color;
}

gdx::Color ResourceTypeUtil::getColor(ResourceType type) {
    return gdx::Color::valueOf(color(type));
}

int ResourceTypeUtil::ordinal(ResourceType type) {
    return static_cast<int>(resourceTypeIndex(type));
}

ResourceType ResourceTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::tile::ResourceType." +
            std::string(typeName));
    }
    return *parsed;
}

std::optional<ResourceType> ResourceTypeUtil::safeValueOf(std::string_view typeName) {
    const auto& map = valuesAsMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool ResourceTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& ResourceTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : metadataTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json ResourceTypeUtil::toJson(ResourceType type) {
    return nlohmann::json(name(type));
}

ResourceType ResourceTypeUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for ResourceType");
    }
    return valueOf(j.get<std::string>());
}

const ResourceTypeMetadata& resourceTypeMetadata(ResourceType type) {
    return ResourceTypeUtil::metadata(type);
}

const std::string& resourceTypeName(ResourceType type) {
    return ResourceTypeUtil::name(type);
}

const std::string& resourceTypeColor(ResourceType type) {
    return ResourceTypeUtil::color(type);
}

gdx::Color getColor(ResourceType type) {
    return ResourceTypeUtil::getColor(type);
}

ResourceType resourceTypeValueOf(std::string_view typeName) {
    return ResourceTypeUtil::valueOf(typeName);
}

std::optional<ResourceType> resourceTypeSafeValueOf(std::string_view typeName) {
    return ResourceTypeUtil::safeValueOf(typeName);
}

std::ostream& operator<<(std::ostream& os, ResourceType type) {
    return os << ResourceTypeUtil::name(type);
}

void to_json(nlohmann::json& j, ResourceType type) {
    j = ResourceTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, ResourceType& type) {
    type = ResourceTypeUtil::fromJson(j);
}

} // namespace unciv::models::ruleset::tile
