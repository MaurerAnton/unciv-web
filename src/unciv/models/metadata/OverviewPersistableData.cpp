#include "unciv/models/metadata/OverviewPersistableData.hpp"

#include <exception>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace unciv::models::metadata {

namespace {

std::mutex& deserializerRegistryMutex() {
    static std::mutex mtx;
    return mtx;
}

std::unordered_map<OverviewCategory, OverviewPersistableData::CategoryDeserializer>&
deserializerRegistry() {
    static std::unordered_map<OverviewCategory, OverviewPersistableData::CategoryDeserializer> reg;
    return reg;
}

bool hasRegisteredDeserializer(OverviewCategory category) {
    std::lock_guard<std::mutex> lock(deserializerRegistryMutex());
    return deserializerRegistry().find(category) != deserializerRegistry().end();
}

OverviewPersistableData::CategoryDeserializer findRegisteredDeserializer(OverviewCategory category) {
    std::lock_guard<std::mutex> lock(deserializerRegistryMutex());
    auto it = deserializerRegistry().find(category);
    if (it != deserializerRegistry().end()) {
        return it->second;
    }
    return nullptr;
}

} // namespace

const std::string& overviewCategoryName(OverviewCategory category) {
    static const std::string kCities = "Cities";
    static const std::string kStats = "Stats";
    static const std::string kTrades = "Trades";
    static const std::string kUnits = "Units";
    static const std::string kPolitics = "Politics";
    static const std::string kResources = "Resources";
    static const std::string kReligion = "Religion";
    static const std::string kWonders = "Wonders";
    static const std::string kProjects = "Projects";
    static const std::string kNotifications = "Notifications";

    switch (category) {
        case OverviewCategory::Cities: return kCities;
        case OverviewCategory::Stats: return kStats;
        case OverviewCategory::Trades: return kTrades;
        case OverviewCategory::Units: return kUnits;
        case OverviewCategory::Politics: return kPolitics;
        case OverviewCategory::Resources: return kResources;
        case OverviewCategory::Religion: return kReligion;
        case OverviewCategory::Wonders: return kWonders;
        case OverviewCategory::Projects: return kProjects;
        case OverviewCategory::Notifications: return kNotifications;
    }
    return kCities;
}

std::optional<OverviewCategory> overviewCategoryFromName(std::string_view name) {
    for (OverviewCategory category : allOverviewCategories()) {
        if (overviewCategoryName(category) == name) {
            return category;
        }
    }
    return std::nullopt;
}

const std::array<OverviewCategory, 10>& allOverviewCategories() {
    static const std::array<OverviewCategory, 10> kCategories = {
        OverviewCategory::Cities,
        OverviewCategory::Stats,
        OverviewCategory::Trades,
        OverviewCategory::Units,
        OverviewCategory::Politics,
        OverviewCategory::Resources,
        OverviewCategory::Religion,
        OverviewCategory::Wonders,
        OverviewCategory::Projects,
        OverviewCategory::Notifications
    };
    return kCategories;
}

bool overviewCategoryHasPersistedData(OverviewCategory category) {
    switch (category) {
        case OverviewCategory::Cities:
        case OverviewCategory::Units:
        case OverviewCategory::Politics:
        case OverviewCategory::Resources:
            return true;
        case OverviewCategory::Stats:
        case OverviewCategory::Trades:
        case OverviewCategory::Religion:
        case OverviewCategory::Wonders:
        case OverviewCategory::Projects:
        case OverviewCategory::Notifications:
            return hasRegisteredDeserializer(category);
    }
    return false;
}

JsonOverviewTabPersistableData::JsonOverviewTabPersistableData(OverviewCategory cat,
                                                               nlohmann::json payload)
    : category(cat),
      data(payload.is_object() ? std::move(payload) : nlohmann::json::object()) {}

bool JsonOverviewTabPersistableData::isEmpty() const {
    if (!data.is_object() || data.empty()) {
        return true;
    }

    switch (category) {
        case OverviewCategory::Cities: {
            const std::string sortedBy =
                (data.contains("sortedBy") && data.at("sortedBy").is_string())
                    ? data.at("sortedBy").get<std::string>()
                    : std::string("CityColumn");
            const std::string direction =
                (data.contains("direction") && data.at("direction").is_string())
                    ? data.at("direction").get<std::string>()
                    : std::string("None");
            return sortedBy == "CityColumn" && direction != "Descending";
        }
        case OverviewCategory::Units: {
            const std::string sortedBy =
                (data.contains("sortedBy") && data.at("sortedBy").is_string())
                    ? data.at("sortedBy").get<std::string>()
                    : std::string("Name");
            const std::string direction =
                (data.contains("direction") && data.at("direction").is_string())
                    ? data.at("direction").get<std::string>()
                    : std::string("None");
            return sortedBy == "Name" && direction != "Descending";
        }
        case OverviewCategory::Politics: {
            const bool showDiagram =
                data.contains("showDiagram") && data.at("showDiagram").is_boolean() &&
                data.at("showDiagram").get<bool>();
            const bool includeCityStates =
                data.contains("includeCityStates") && data.at("includeCityStates").is_boolean() &&
                data.at("includeCityStates").get<bool>();
            return !showDiagram && !includeCityStates;
        }
        case OverviewCategory::Resources: {
            const bool vertical =
                data.contains("vertical") && data.at("vertical").is_boolean() &&
                data.at("vertical").get<bool>();
            return !vertical;
        }
        default:
            return false;
    }
}

nlohmann::json JsonOverviewTabPersistableData::toJson() const {
    return data.is_object() ? data : nlohmann::json::object();
}

void JsonOverviewTabPersistableData::readFromJson(const nlohmann::json& j) {
    if (j.is_object()) {
        data = j;
    } else {
        data = nlohmann::json::object();
    }
}

std::shared_ptr<OverviewTabPersistableData> JsonOverviewTabPersistableData::clone() const {
    return std::make_shared<JsonOverviewTabPersistableData>(category, data);
}

OverviewPersistableData::OverviewPersistableData(MapType initialMap)
    : map_(std::move(initialMap)) {}

OverviewPersistableData::OverviewPersistableData(const OverviewPersistableData& other)
    : last(other.last) {
    for (const auto& [category, data] : other.map_) {
        map_.insertOrAssign(category, data ? data->clone() : nullptr);
    }
}

OverviewPersistableData& OverviewPersistableData::operator=(const OverviewPersistableData& other) {
    if (this == &other) {
        return *this;
    }
    last = other.last;
    map_.clear();
    for (const auto& [category, data] : other.map_) {
        map_.insertOrAssign(category, data ? data->clone() : nullptr);
    }
    return *this;
}

void OverviewPersistableData::update(const MapType& pageData) {
    for (const auto& [category, data] : pageData) {
        map_.insertOrAssign(category, data);
    }
}

std::shared_ptr<OverviewTabPersistableData> OverviewPersistableData::get(
    OverviewCategory category) const {
    const auto* ptr = map_.getPtr(category);
    return ptr ? *ptr : nullptr;
}

void OverviewPersistableData::put(OverviewCategory category,
                                  std::shared_ptr<OverviewTabPersistableData> data) {
    map_.insertOrAssign(category, std::move(data));
}

OverviewPersistableData OverviewPersistableData::clone() const {
    return OverviewPersistableData(*this);
}

nlohmann::json OverviewPersistableData::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (last != OverviewCategory::Cities) {
        j["last"] = overviewCategoryName(last);
    }
    for (const auto& [category, data] : map_) {
        if (!overviewCategoryHasPersistedData(category)) {
            continue;
        }
        if (!data || data->isEmpty()) {
            continue;
        }
        j[overviewCategoryName(category)] = data->toJson();
    }
    return j;
}

void OverviewPersistableData::readFromJson(const nlohmann::json& jsonData) {
    last = OverviewCategory::Cities;
    map_.clear();

    if (!jsonData.is_object() || jsonData.empty()) {
        return;
    }

    if (jsonData.contains("last") && jsonData.at("last").is_string()) {
        if (auto parsedLast = overviewCategoryFromName(jsonData.at("last").get<std::string>())) {
            last = *parsedLast;
        }
    }

    for (auto it = jsonData.begin(); it != jsonData.end(); ++it) {
        readEntry(it.key(), it.value());
    }
}

void OverviewPersistableData::readEntry(const std::string& name, const nlohmann::json& element) {
    auto categoryOpt = overviewCategoryFromName(name);
    if (!categoryOpt.has_value()) {
        // Guards against downgrading to an Unciv missing a category, and also skips "last".
        return;
    }
    const OverviewCategory category = *categoryOpt;
    if (!overviewCategoryHasPersistedData(category)) {
        return;
    }

    try {
        if (auto customDeserializer = findRegisteredDeserializer(category)) {
            auto parsed = customDeserializer(element);
            if (parsed) {
                map_.insertOrAssign(category, std::move(parsed));
            }
            return;
        }
        if (element.is_object()) {
            auto parsed = std::make_shared<JsonOverviewTabPersistableData>(category, element);
            map_.insertOrAssign(category, std::move(parsed));
        }
    } catch (const std::exception&) {
        // Unknown enum values or incompatible schemas inside a tab persistable-data subclass
        // are tolerated and skipped, matching Kotlin's catch(SerializationException).
    }
}

OverviewPersistableData OverviewPersistableData::fromJson(const nlohmann::json& jsonData) {
    OverviewPersistableData result;
    result.readFromJson(jsonData);
    return result;
}

void OverviewPersistableData::registerCategoryDeserializer(OverviewCategory category,
                                                           CategoryDeserializer deserializer) {
    std::lock_guard<std::mutex> lock(deserializerRegistryMutex());
    deserializerRegistry()[category] = std::move(deserializer);
}

void OverviewPersistableData::unregisterCategoryDeserializer(OverviewCategory category) {
    std::lock_guard<std::mutex> lock(deserializerRegistryMutex());
    deserializerRegistry().erase(category);
}

bool OverviewPersistableData::operator==(const OverviewPersistableData& other) const {
    if (last != other.last || map_.size() != other.map_.size()) {
        return false;
    }
    for (const auto& [category, data] : map_) {
        const auto* otherPtr = other.map_.getPtr(category);
        if (!otherPtr) {
            return false;
        }
        const auto& otherData = *otherPtr;
        if (!data && !otherData) {
            continue;
        }
        if (!data || !otherData) {
            return false;
        }
        if (!data->equals(*otherData)) {
            return false;
        }
    }
    return true;
}

void to_json(nlohmann::json& j, const OverviewPersistableData& data) {
    j = data.toJson();
}

void from_json(const nlohmann::json& j, OverviewPersistableData& data) {
    data.readFromJson(j);
}

} // namespace unciv::models::metadata
