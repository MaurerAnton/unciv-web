#include "unciv/logic/map/mapgenerator/MapResourceSetting.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::logic::map::mapgenerator {

namespace {

std::size_t settingIndex(MapResourceSetting setting) {
    const int raw = static_cast<int>(setting);
    if (raw < 0 || raw >= static_cast<int>(MAP_RESOURCE_SETTING_COUNT)) {
        throw std::invalid_argument("Invalid MapResourceSetting enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<MapResourceSettingMetadata, MAP_RESOURCE_SETTING_COUNT>& metadataTable() {
    static const std::array<MapResourceSettingMetadata, MAP_RESOURCE_SETTING_COUNT> kTable = {{
        {MapResourceSetting::Sparse, "sparse", "Sparse", 80, -1, 0.5f, 1.5f, false},
        {MapResourceSetting::Default, "default", "Default", 100, 0, 0.75f, 1.0f, false},
        {MapResourceSetting::Abundant, "abundant", "Abundant", 133, 1, 0.9f, 0.6667f, false},
        {MapResourceSetting::StrategicBalance, "strategicBalance", "Strategic Balance", 100, 0, 0.75f, 1.0f, true},
        {MapResourceSetting::LegendaryStart, "legendaryStart", "Legendary Start", 100, 0, 0.75f, 1.0f, true}
    }};
    return kTable;
}

const std::unordered_map<std::string, MapResourceSetting>& nameMap() {
    static const std::unordered_map<std::string, MapResourceSetting> kMap = [] {
        std::unordered_map<std::string, MapResourceSetting> map;
        map.reserve(MAP_RESOURCE_SETTING_COUNT);
        for (const auto& meta : metadataTable()) {
            map.emplace(meta.name, meta.setting);
        }
        return map;
    }();
    return kMap;
}

const std::unordered_map<std::string, MapResourceSetting>& labelMap() {
    static const std::unordered_map<std::string, MapResourceSetting> kMap = [] {
        std::unordered_map<std::string, MapResourceSetting> map;
        map.reserve(MAP_RESOURCE_SETTING_COUNT);
        for (const auto& meta : metadataTable()) {
            map.emplace(meta.label, meta.setting);
        }
        return map;
    }();
    return kMap;
}

} // namespace

const std::array<MapResourceSetting, MAP_RESOURCE_SETTING_COUNT>& MapResourceSettingUtil::entries() {
    static const std::array<MapResourceSetting, MAP_RESOURCE_SETTING_COUNT> kEntries = {
        MapResourceSetting::Sparse,
        MapResourceSetting::Default,
        MapResourceSetting::Abundant,
        MapResourceSetting::StrategicBalance,
        MapResourceSetting::LegendaryStart
    };
    return kEntries;
}

const std::array<MapResourceSetting, MAP_RESOURCE_SETTING_COUNT>& MapResourceSettingUtil::values() {
    return entries();
}

const MapResourceSettingMetadata& MapResourceSettingUtil::metadata(MapResourceSetting setting) {
    return metadataTable()[settingIndex(setting)];
}

const std::string& MapResourceSettingUtil::name(MapResourceSetting setting) {
    return metadata(setting).name;
}

const std::string& MapResourceSettingUtil::label(MapResourceSetting setting) {
    return metadata(setting).label;
}

int MapResourceSettingUtil::randomLuxuriesPercent(MapResourceSetting setting) {
    return metadata(setting).randomLuxuriesPercent;
}

int MapResourceSettingUtil::regionalLuxuriesDelta(MapResourceSetting setting) {
    return metadata(setting).regionalLuxuriesDelta;
}

float MapResourceSettingUtil::specialLuxuriesTargetFactor(MapResourceSetting setting) {
    return metadata(setting).specialLuxuriesTargetFactor;
}

float MapResourceSettingUtil::bonusFrequencyMultiplier(MapResourceSetting setting) {
    return metadata(setting).bonusFrequencyMultiplier;
}

bool MapResourceSettingUtil::isActive(MapResourceSetting setting) {
    return !metadata(setting).deprecated;
}

bool MapResourceSettingUtil::isDeprecated(MapResourceSetting setting) {
    return metadata(setting).deprecated;
}

int MapResourceSettingUtil::ordinal(MapResourceSetting setting) {
    return static_cast<int>(settingIndex(setting));
}

std::vector<std::string> MapResourceSettingUtil::activeLabels() {
    std::vector<std::string> out;
    out.reserve(MAP_RESOURCE_SETTING_COUNT);
    for (const auto& meta : metadataTable()) {
        if (!meta.deprecated) {
            out.push_back(meta.label);
        }
    }
    return out;
}

MapResourceSetting MapResourceSettingUtil::safeValueOf(std::string_view labelValue) {
    const auto& map = labelMap();
    const auto it = map.find(std::string(labelValue));
    if (it != map.end()) {
        return it->second;
    }
    return MapResourceSetting::Default;
}

MapResourceSetting MapResourceSettingUtil::valueOf(std::string_view enumName) {
    const auto parsed = safeValueOfName(enumName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::map::mapgenerator::MapResourceSetting." +
            std::string(enumName));
    }
    return *parsed;
}

std::optional<MapResourceSetting> MapResourceSettingUtil::safeValueOfName(std::string_view enumName) {
    const auto& map = nameMap();
    const auto it = map.find(std::string(enumName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool MapResourceSettingUtil::isValid(std::string_view enumName) {
    return safeValueOfName(enumName).has_value();
}

bool MapResourceSettingUtil::isValidLabel(std::string_view labelValue) {
    const auto& map = labelMap();
    return map.find(std::string(labelValue)) != map.end();
}

const gdx::OrderedSet<std::string>& MapResourceSettingUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : metadataTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json MapResourceSettingUtil::toJson(MapResourceSetting setting) {
    return nlohmann::json(name(setting));
}

MapResourceSetting MapResourceSettingUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for MapResourceSetting");
    }
    const std::string raw = j.get<std::string>();
    if (const auto byName = safeValueOfName(raw); byName.has_value()) {
        return *byName;
    }
    if (isValidLabel(raw)) {
        return safeValueOf(raw);
    }
    throw std::invalid_argument(
        "No enum constant or label for unciv::logic::map::mapgenerator::MapResourceSetting: " + raw);
}

const MapResourceSettingMetadata& mapResourceSettingMetadata(MapResourceSetting setting) {
    return MapResourceSettingUtil::metadata(setting);
}

const std::string& mapResourceSettingName(MapResourceSetting setting) {
    return MapResourceSettingUtil::name(setting);
}

const std::string& mapResourceSettingLabel(MapResourceSetting setting) {
    return MapResourceSettingUtil::label(setting);
}

std::vector<std::string> mapResourceSettingActiveLabels() {
    return MapResourceSettingUtil::activeLabels();
}

MapResourceSetting mapResourceSettingSafeValueOf(std::string_view labelValue) {
    return MapResourceSettingUtil::safeValueOf(labelValue);
}

std::ostream& operator<<(std::ostream& os, MapResourceSetting setting) {
    return os << MapResourceSettingUtil::name(setting);
}

void to_json(nlohmann::json& j, MapResourceSetting setting) {
    j = MapResourceSettingUtil::name(setting);
}

void from_json(const nlohmann::json& j, MapResourceSetting& setting) {
    setting = MapResourceSettingUtil::fromJson(j);
}

} // namespace unciv::logic::map::mapgenerator
