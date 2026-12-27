#include "unciv/logic/city/CityFocus.hpp"

#include "unciv/json/UncivJson.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::logic::city {

namespace {

using models::stats::Stat;
using models::stats::StatUtil;

std::size_t cityFocusIndex(CityFocus focus) {
    const int raw = static_cast<int>(focus);
    if (raw < 0 || raw >= static_cast<int>(CITY_FOCUS_COUNT)) {
        throw std::invalid_argument("Invalid CityFocus enum value");
    }
    return static_cast<std::size_t>(raw);
}

std::vector<Stat> computeStatValuesForFocus(CityFocus focus) {
    std::vector<Stat> result;
    for (const Stat s : StatUtil::entries()) {
        if (CityFocusUtil::getStatMultiplier(focus, s) != 1.0f) {
            result.push_back(s);
        }
    }
    return result;
}

CityFocusMetadata makeMeta(CityFocus focus,
                           std::string name,
                           std::string label,
                           bool tableEnabled,
                           std::optional<Stat> stat,
                           std::string bindingName) {
    CityFocusMetadata meta{};
    meta.focus = focus;
    meta.name = std::move(name);
    meta.label = std::move(label);
    meta.tableEnabled = tableEnabled;
    meta.stat = stat;
    meta.bindingName = std::move(bindingName);
    meta.statValuesForFocus = computeStatValuesForFocus(focus);
    return meta;
}

const std::array<CityFocusMetadata, CITY_FOCUS_COUNT>& metadataTable() {
    static const std::array<CityFocusMetadata, CITY_FOCUS_COUNT> kTable = {{
        makeMeta(CityFocus::NoFocus,
                 "NoFocus",
                 "Default",
                 true,
                 std::nullopt,
                 "NoFocus"),
        makeMeta(CityFocus::Manual,
                 "Manual",
                 "Manual",
                 true,
                 std::nullopt,
                 "None"),
        makeMeta(CityFocus::FoodFocus,
                 "FoodFocus",
                 StatUtil::character(Stat::Food),
                 true,
                 Stat::Food,
                 "FoodFocus"),
        makeMeta(CityFocus::ProductionFocus,
                 "ProductionFocus",
                 StatUtil::character(Stat::Production),
                 true,
                 Stat::Production,
                 "ProductionFocus"),
        makeMeta(CityFocus::GoldFocus,
                 "GoldFocus",
                 StatUtil::character(Stat::Gold),
                 true,
                 Stat::Gold,
                 "GoldFocus"),
        makeMeta(CityFocus::ScienceFocus,
                 "ScienceFocus",
                 StatUtil::character(Stat::Science),
                 true,
                 Stat::Science,
                 "ScienceFocus"),
        makeMeta(CityFocus::CultureFocus,
                 "CultureFocus",
                 StatUtil::character(Stat::Culture),
                 true,
                 Stat::Culture,
                 "CultureFocus"),
        makeMeta(CityFocus::HappinessFocus,
                 "HappinessFocus",
                 StatUtil::character(Stat::Happiness),
                 false,
                 Stat::Happiness,
                 "None"),
        makeMeta(CityFocus::FaithFocus,
                 "FaithFocus",
                 StatUtil::character(Stat::Faith),
                 true,
                 Stat::Faith,
                 "FaithFocus"),
        makeMeta(CityFocus::GoldGrowthFocus,
                 "GoldGrowthFocus",
                 StatUtil::character(Stat::Gold) + " " + StatUtil::character(Stat::Food),
                 true,
                 std::nullopt,
                 "None"),
        makeMeta(CityFocus::ProductionGrowthFocus,
                 "ProductionGrowthFocus",
                 StatUtil::character(Stat::Production) + " " + StatUtil::character(Stat::Food),
                 true,
                 std::nullopt,
                 "None")
    }};
    return kTable;
}

const std::unordered_map<std::string, CityFocus>& valuesAsMap() {
    static const std::unordered_map<std::string, CityFocus> kMap = [] {
        std::unordered_map<std::string, CityFocus> map;
        map.reserve(CITY_FOCUS_COUNT);
        for (const auto& meta : metadataTable()) {
            map.emplace(meta.name, meta.focus);
        }
        return map;
    }();
    return kMap;
}

} // namespace

const std::array<CityFocus, CITY_FOCUS_COUNT>& CityFocusUtil::entries() {
    static const std::array<CityFocus, CITY_FOCUS_COUNT> kEntries = {
        CityFocus::NoFocus,
        CityFocus::Manual,
        CityFocus::FoodFocus,
        CityFocus::ProductionFocus,
        CityFocus::GoldFocus,
        CityFocus::ScienceFocus,
        CityFocus::CultureFocus,
        CityFocus::HappinessFocus,
        CityFocus::FaithFocus,
        CityFocus::GoldGrowthFocus,
        CityFocus::ProductionGrowthFocus
    };
    return kEntries;
}

const std::array<CityFocus, CITY_FOCUS_COUNT>& CityFocusUtil::values() {
    return entries();
}

const CityFocusMetadata& CityFocusUtil::metadata(CityFocus focus) {
    return metadataTable()[cityFocusIndex(focus)];
}

const std::string& CityFocusUtil::name(CityFocus focus) {
    return metadata(focus).name;
}

int CityFocusUtil::ordinal(CityFocus focus) {
    return static_cast<int>(cityFocusIndex(focus));
}

const std::string& CityFocusUtil::label(CityFocus focus) {
    return metadata(focus).label;
}

bool CityFocusUtil::tableEnabled(CityFocus focus) {
    return metadata(focus).tableEnabled;
}

std::optional<Stat> CityFocusUtil::stat(CityFocus focus) {
    return metadata(focus).stat;
}

const std::string& CityFocusUtil::bindingName(CityFocus focus) {
    return metadata(focus).bindingName;
}

float CityFocusUtil::getStatMultiplier(CityFocus focus, Stat targetStat) {
    switch (focus) {
        case CityFocus::NoFocus:
        case CityFocus::Manual:
            return 1.0f;
        case CityFocus::FoodFocus:
            return targetStat == Stat::Food ? 3.05f : 1.0f;
        case CityFocus::ProductionFocus:
            return targetStat == Stat::Production ? 3.05f : 1.0f;
        case CityFocus::GoldFocus:
            return targetStat == Stat::Gold ? 3.05f : 1.0f;
        case CityFocus::ScienceFocus:
            return targetStat == Stat::Science ? 3.05f : 1.0f;
        case CityFocus::CultureFocus:
            return targetStat == Stat::Culture ? 3.05f : 1.0f;
        case CityFocus::HappinessFocus:
            return targetStat == Stat::Happiness ? 3.05f : 1.0f;
        case CityFocus::FaithFocus:
            return targetStat == Stat::Faith ? 3.05f : 1.0f;
        case CityFocus::GoldGrowthFocus:
            if (targetStat == Stat::Gold) {
                return 2.0f;
            }
            if (targetStat == Stat::Food) {
                return 1.5f;
            }
            return 1.0f;
        case CityFocus::ProductionGrowthFocus:
            if (targetStat == Stat::Production) {
                return 2.0f;
            }
            if (targetStat == Stat::Food) {
                return 1.5f;
            }
            return 1.0f;
    }
    throw std::invalid_argument("Invalid CityFocus enum value");
}

const std::vector<Stat>& CityFocusUtil::statValuesForFocus(CityFocus focus) {
    return metadata(focus).statValuesForFocus;
}

CityFocus CityFocusUtil::safeValueOf(Stat targetStat) {
    for (const auto& meta : metadataTable()) {
        if (meta.stat.has_value() && *meta.stat == targetStat) {
            return meta.focus;
        }
    }
    return CityFocus::NoFocus;
}

CityFocus CityFocusUtil::valueOf(std::string_view focusName) {
    const auto parsed = safeValueOf(focusName);
    if (!parsed.has_value()) {
        throw std::invalid_argument("No enum constant unciv::logic::city::CityFocus." +
                                    std::string(focusName));
    }
    return *parsed;
}

std::optional<CityFocus> CityFocusUtil::safeValueOf(std::string_view focusName) {
    const auto& map = valuesAsMap();
    const auto it = map.find(std::string(focusName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool CityFocusUtil::isValid(std::string_view focusName) {
    return safeValueOf(focusName).has_value();
}

const gdx::OrderedSet<std::string>& CityFocusUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : metadataTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

const gdx::OrderedSet<CityFocus>& CityFocusUtil::zeroFoodFocuses() {
    static const gdx::OrderedSet<CityFocus> kZeroFoodFocuses = {
        CityFocus::CultureFocus,
        CityFocus::FaithFocus,
        CityFocus::GoldFocus,
        CityFocus::HappinessFocus,
        CityFocus::ProductionFocus,
        CityFocus::ScienceFocus
    };
    return kZeroFoodFocuses;
}

bool CityFocusUtil::isZeroFoodFocus(CityFocus focus) {
    return zeroFoodFocuses().contains(focus);
}

nlohmann::json CityFocusUtil::toJson(CityFocus focus) {
    return nlohmann::json(name(focus));
}

CityFocus CityFocusUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(j);
    if (!val.is_string()) {
        throw std::invalid_argument("Expected JSON string for CityFocus");
    }
    return valueOf(val.get_ref<const std::string&>());
}

const CityFocusMetadata& cityFocusMetadata(CityFocus focus) {
    return CityFocusUtil::metadata(focus);
}

const std::string& cityFocusName(CityFocus focus) {
    return CityFocusUtil::name(focus);
}

const std::string& cityFocusLabel(CityFocus focus) {
    return CityFocusUtil::label(focus);
}

bool cityFocusTableEnabled(CityFocus focus) {
    return CityFocusUtil::tableEnabled(focus);
}

std::optional<Stat> cityFocusStat(CityFocus focus) {
    return CityFocusUtil::stat(focus);
}

const std::string& cityFocusBindingName(CityFocus focus) {
    return CityFocusUtil::bindingName(focus);
}

float cityFocusStatMultiplier(CityFocus focus, Stat stat) {
    return CityFocusUtil::getStatMultiplier(focus, stat);
}

const std::vector<Stat>& cityFocusStatValuesForFocus(CityFocus focus) {
    return CityFocusUtil::statValuesForFocus(focus);
}

CityFocus cityFocusValueOf(std::string_view focusName) {
    return CityFocusUtil::valueOf(focusName);
}

std::optional<CityFocus> cityFocusSafeValueOf(std::string_view focusName) {
    return CityFocusUtil::safeValueOf(focusName);
}

CityFocus cityFocusSafeValueOf(Stat stat) {
    return CityFocusUtil::safeValueOf(stat);
}

std::ostream& operator<<(std::ostream& os, CityFocus focus) {
    return os << CityFocusUtil::name(focus);
}

void to_json(nlohmann::json& j, CityFocus focus) {
    j = CityFocusUtil::toJson(focus);
}

void from_json(const nlohmann::json& j, CityFocus& focus) {
    focus = CityFocusUtil::fromJson(j);
}

} // namespace unciv::logic::city
