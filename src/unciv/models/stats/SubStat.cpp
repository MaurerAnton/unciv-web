#include "unciv/models/stats/SubStat.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::models::stats {

namespace {

std::size_t subStatIndex(SubStat subStat) {
    const int raw = static_cast<int>(subStat);
    if (raw < 0 || raw >= static_cast<int>(SUBSTAT_COUNT)) {
        throw std::invalid_argument("Invalid SubStat enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<SubStatMetadata, SUBSTAT_COUNT>& metadataTable() {
    static const std::array<SubStatMetadata, SUBSTAT_COUNT> kTable = {{
        {
            SubStat::GoldenAgePoints,
            "GoldenAgePoints",
            "Golden Age points",
            "StatIcons/Happiness"
        },
        {
            SubStat::StoredFood,
            "StoredFood",
            "Stored Food",
            "StatIcons/Food"
        }
    }};
    return kTable;
}

const std::unordered_map<std::string, SubStat>& valuesByTextMap() {
    static const std::unordered_map<std::string, SubStat> kMap = [] {
        std::unordered_map<std::string, SubStat> map;
        map.reserve(SUBSTAT_COUNT);
        for (const auto& meta : metadataTable()) {
            map.emplace(meta.text, meta.subStat);
        }
        return map;
    }();
    return kMap;
}

const std::unordered_map<std::string, SubStat>& valuesByEnumNameMap() {
    static const std::unordered_map<std::string, SubStat> kMap = [] {
        std::unordered_map<std::string, SubStat> map;
        map.reserve(SUBSTAT_COUNT);
        for (const auto& meta : metadataTable()) {
            map.emplace(meta.name, meta.subStat);
        }
        return map;
    }();
    return kMap;
}

const std::array<SubStatGameResource, SUBSTAT_COUNT>& gameResourceAdapters() {
    static const std::array<SubStatGameResource, SUBSTAT_COUNT> kAdapters = {{
        SubStatGameResource(SubStat::GoldenAgePoints),
        SubStatGameResource(SubStat::StoredFood)
    }};
    return kAdapters;
}

} // namespace

SubStatGameResource::SubStatGameResource(SubStat subStat) : subStat_(subStat) {}

const std::string& SubStatGameResource::getName() const {
    return SubStatUtil::name(subStat_);
}

const std::array<SubStat, SUBSTAT_COUNT>& SubStatUtil::entries() {
    static const std::array<SubStat, SUBSTAT_COUNT> kEntries = {
        SubStat::GoldenAgePoints,
        SubStat::StoredFood
    };
    return kEntries;
}

const std::array<SubStat, SUBSTAT_COUNT>& SubStatUtil::values() {
    return entries();
}

const SubStatMetadata& SubStatUtil::metadata(SubStat subStat) {
    return metadataTable()[subStatIndex(subStat)];
}

const std::string& SubStatUtil::name(SubStat subStat) {
    return metadata(subStat).name;
}

const std::string& SubStatUtil::text(SubStat subStat) {
    return metadata(subStat).text;
}

const std::string& SubStatUtil::icon(SubStat subStat) {
    return metadata(subStat).icon;
}

std::optional<SubStat> SubStatUtil::safeValueOf(std::string_view textKey) {
    const auto& map = valuesByTextMap();
    const auto it = map.find(std::string(textKey));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool SubStatUtil::isValid(std::string_view textKey) {
    return safeValueOf(textKey).has_value();
}

const gdx::OrderedSet<std::string>& SubStatUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : metadataTable()) {
            out.insert(meta.text);
        }
        return out;
    }();
    return kNames;
}

SubStat SubStatUtil::valueOf(std::string_view enumName) {
    const auto parsed = safeValueOfByEnumName(enumName);
    if (!parsed.has_value()) {
        throw std::invalid_argument("No enum constant unciv::models::stats::SubStat." +
                                    std::string(enumName));
    }
    return *parsed;
}

std::optional<SubStat> SubStatUtil::safeValueOfByEnumName(std::string_view enumName) {
    const auto& map = valuesByEnumNameMap();
    const auto it = map.find(std::string(enumName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

const GameResource& SubStatUtil::asGameResource(SubStat subStat) {
    return gameResourceAdapters()[subStatIndex(subStat)];
}

nlohmann::json SubStatUtil::toJson(SubStat subStat) {
    return nlohmann::json(name(subStat));
}

SubStat SubStatUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for SubStat");
    }
    const std::string raw = j.get<std::string>();
    if (const auto byEnum = safeValueOfByEnumName(raw); byEnum.has_value()) {
        return *byEnum;
    }
    if (const auto byText = safeValueOf(raw); byText.has_value()) {
        return *byText;
    }
    throw std::invalid_argument("No SubStat matching '" + raw + "'");
}

const SubStatMetadata& subStatMetadata(SubStat subStat) {
    return SubStatUtil::metadata(subStat);
}

const std::string& subStatName(SubStat subStat) {
    return SubStatUtil::name(subStat);
}

const std::string& subStatText(SubStat subStat) {
    return SubStatUtil::text(subStat);
}

const std::string& subStatIcon(SubStat subStat) {
    return SubStatUtil::icon(subStat);
}

SubStat subStatValueOf(std::string_view enumName) {
    return SubStatUtil::valueOf(enumName);
}

std::optional<SubStat> subStatSafeValueOf(std::string_view textKey) {
    return SubStatUtil::safeValueOf(textKey);
}

const GameResource& asGameResource(SubStat subStat) {
    return SubStatUtil::asGameResource(subStat);
}

std::ostream& operator<<(std::ostream& os, SubStat subStat) {
    return os << SubStatUtil::name(subStat);
}

void to_json(nlohmann::json& j, SubStat subStat) {
    j = SubStatUtil::name(subStat);
}

void from_json(const nlohmann::json& j, SubStat& subStat) {
    subStat = SubStatUtil::fromJson(j);
}

} // namespace unciv::models::stats
