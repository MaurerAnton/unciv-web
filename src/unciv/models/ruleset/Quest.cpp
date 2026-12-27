#include "unciv/models/ruleset/Quest.hpp"

#include <cstdint>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models::ruleset {

namespace {

std::mutex& questNameHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

QuestNameUtil::RuntimeHooks& questNameHooksSlot() {
    static QuestNameUtil::RuntimeHooks hooks;
    return hooks;
}

QuestNameUtil::RuntimeHooks currentQuestNameHooks() {
    std::lock_guard<std::mutex> lock(questNameHooksMutex());
    return questNameHooksSlot();
}

std::size_t questNameIndex(QuestName questName) {
    const int raw = static_cast<int>(questName);
    if (raw < 0 || raw >= static_cast<int>(QUEST_NAME_COUNT)) {
        throw std::invalid_argument("Invalid QuestName enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<QuestNameMetadata, QUEST_NAME_COUNT>& questNameMetadataTable() {
    static const std::array<QuestNameMetadata, QUEST_NAME_COUNT> kTable = {{
        {QuestName::None, "None", ""},
        {QuestName::Route, "Route", "Route"},
        {QuestName::ClearBarbarianCamp, "ClearBarbarianCamp", "Clear Barbarian Camp"},
        {QuestName::ConstructWonder, "ConstructWonder", "Construct Wonder"},
        {QuestName::ConnectResource, "ConnectResource", "Connect Resource"},
        {QuestName::GreatPerson, "GreatPerson", "Acquire Great Person"},
        {QuestName::ConquerCityState, "ConquerCityState", "Conquer City State"},
        {QuestName::FindPlayer, "FindPlayer", "Find Player"},
        {QuestName::FindNaturalWonder, "FindNaturalWonder", "Find Natural Wonder"},
        {QuestName::GiveGold, "GiveGold", "Give Gold"},
        {QuestName::PledgeToProtect, "PledgeToProtect", "Pledge to Protect"},
        {QuestName::ContestCulture, "ContestCulture", "Contest Culture"},
        {QuestName::ContestFaith, "ContestFaith", "Contest Faith"},
        {QuestName::ContestTech, "ContestTech", "Contest Technologies"},
        {QuestName::Invest, "Invest", "Invest"},
        {QuestName::BullyCityState, "BullyCityState", "Bully City State"},
        {QuestName::DenounceCiv, "DenounceCiv", "Denounce Civilization"},
        {QuestName::SpreadReligion, "SpreadReligion", "Spread Religion"}
    }};
    return kTable;
}

const std::unordered_map<std::string, QuestName>& questNameByEnumMap() {
    static const std::unordered_map<std::string, QuestName> kMap = [] {
        std::unordered_map<std::string, QuestName> map;
        map.reserve(QUEST_NAME_COUNT);
        for (const auto& meta : questNameMetadataTable()) {
            map.emplace(meta.enumName, meta.questName);
        }
        return map;
    }();
    return kMap;
}

const std::unordered_map<std::string, QuestName>& questNameByValueMap() {
    static const std::unordered_map<std::string, QuestName> kMap = [] {
        std::unordered_map<std::string, QuestName> map;
        map.reserve(QUEST_NAME_COUNT);
        for (const auto& meta : questNameMetadataTable()) {
            map.emplace(meta.value, meta.questName);
        }
        return map;
    }();
    return kMap;
}

std::size_t questTypeIndex(QuestType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(QUEST_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid QuestType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, QUEST_TYPE_COUNT>& questTypeNamesTable() {
    static const std::array<std::string, QUEST_TYPE_COUNT> kNames = {
        "Individual",
        "Global"
    };
    return kNames;
}

const std::unordered_map<std::string, QuestType>& questTypeNameMap() {
    static const std::unordered_map<std::string, QuestType> kMap = {
        {"Individual", QuestType::Individual},
        {"Global", QuestType::Global}
    };
    return kMap;
}

std::optional<float> parseJsonFloat(const nlohmann::json& elem) {
    if (elem.is_number_float()) {
        return static_cast<float>(elem.get<double>());
    }
    if (elem.is_number_integer()) {
        return static_cast<float>(elem.get<std::int64_t>());
    }
    if (elem.is_number_unsigned()) {
        return static_cast<float>(elem.get<std::uint64_t>());
    }
    if (elem.is_string()) {
        return gdx::str::toFloatOrNull(elem.get_ref<const std::string&>());
    }
    if (elem.is_object()) {
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonFloat(*it);
        }
    }
    return std::nullopt;
}

std::optional<int> parseJsonInt(const nlohmann::json& elem) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_unsigned()) {
        return static_cast<int>(elem.get<std::uint64_t>());
    }
    if (elem.is_number_float()) {
        return static_cast<int>(elem.get<double>());
    }
    if (elem.is_string()) {
        return gdx::str::toIntOrNull(elem.get_ref<const std::string&>());
    }
    if (elem.is_object()) {
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonInt(*it);
        }
    }
    return std::nullopt;
}

} // namespace

// ============================================================================
// QuestNameUtil
// ============================================================================

const std::array<QuestName, QUEST_NAME_COUNT>& QuestNameUtil::entries() {
    static const std::array<QuestName, QUEST_NAME_COUNT> kEntries = {
        QuestName::None,
        QuestName::Route,
        QuestName::ClearBarbarianCamp,
        QuestName::ConstructWonder,
        QuestName::ConnectResource,
        QuestName::GreatPerson,
        QuestName::ConquerCityState,
        QuestName::FindPlayer,
        QuestName::FindNaturalWonder,
        QuestName::GiveGold,
        QuestName::PledgeToProtect,
        QuestName::ContestCulture,
        QuestName::ContestFaith,
        QuestName::ContestTech,
        QuestName::Invest,
        QuestName::BullyCityState,
        QuestName::DenounceCiv,
        QuestName::SpreadReligion
    };
    return kEntries;
}

const std::array<QuestName, QUEST_NAME_COUNT>& QuestNameUtil::values() {
    return entries();
}

const QuestNameMetadata& QuestNameUtil::metadata(QuestName questName) {
    return questNameMetadataTable()[questNameIndex(questName)];
}

const std::string& QuestNameUtil::name(QuestName questName) {
    return metadata(questName).enumName;
}

const std::string& QuestNameUtil::value(QuestName questName) {
    return metadata(questName).value;
}

QuestName QuestNameUtil::find(std::string_view questValue) {
    const auto& map = questNameByValueMap();
    const auto it = map.find(std::string(questValue));
    if (it == map.end()) {
        return QuestName::None;
    }
    return it->second;
}

QuestName QuestNameUtil::valueOf(std::string_view enumName) {
    const auto parsed = safeValueOf(enumName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::QuestName." + std::string(enumName));
    }
    return *parsed;
}

std::optional<QuestName> QuestNameUtil::safeValueOf(std::string_view enumName) {
    const auto& map = questNameByEnumMap();
    const auto it = map.find(std::string(enumName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool QuestNameUtil::isValidEnumName(std::string_view enumName) {
    return safeValueOf(enumName).has_value();
}

const gdx::OrderedSet<std::string>& QuestNameUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : questNameMetadataTable()) {
            out.insert(meta.enumName);
        }
        return out;
    }();
    return kNames;
}

const gdx::OrderedSet<std::string>& QuestNameUtil::displayValues() {
    static const gdx::OrderedSet<std::string> kValues = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : questNameMetadataTable()) {
            out.insert(meta.value);
        }
        return out;
    }();
    return kValues;
}

bool QuestNameUtil::isValid(QuestName questName,
                            const logic::civilization::Civilization& civ,
                            const logic::civilization::Civilization& challenger) {
    const auto hooks = currentQuestNameHooks();
    if (hooks.isValid) {
        return hooks.isValid(questName, civ, challenger);
    }
    return questName != QuestName::None;
}

std::pair<std::string, std::string> QuestNameUtil::getAssignedQuestData(
    QuestName questName,
    const logic::civilization::Civilization& civ,
    const Quest& quest,
    const logic::civilization::Civilization& assignee) {
    const auto hooks = currentQuestNameHooks();
    if (hooks.getAssignedQuestData) {
        return hooks.getAssignedQuestData(questName, civ, quest, assignee);
    }
    return {"", ""};
}

std::vector<std::shared_ptr<logic::civilization::NotificationAction>>
QuestNameUtil::getNotificationActions(
    QuestName questName,
    const logic::civilization::Civilization& civ,
    const logic::civilization::managers::quests::AssignedQuest& assignedQuest) {
    const auto hooks = currentQuestNameHooks();
    if (hooks.getNotificationActions) {
        return hooks.getNotificationActions(questName, civ, assignedQuest);
    }
    return {};
}

bool QuestNameUtil::isComplete(
    QuestName questName,
    const logic::civilization::Civilization& civ,
    const logic::civilization::managers::quests::AssignedQuest& assignedQuest) {
    const auto hooks = currentQuestNameHooks();
    if (hooks.isComplete) {
        return hooks.isComplete(questName, civ, assignedQuest);
    }
    return false;
}

bool QuestNameUtil::isObsolete(
    QuestName questName,
    const logic::civilization::Civilization& civ,
    const logic::civilization::managers::quests::AssignedQuest& assignedQuest) {
    const auto hooks = currentQuestNameHooks();
    if (hooks.isObsolete) {
        return hooks.isObsolete(questName, civ, assignedQuest);
    }
    return false;
}

nlohmann::json QuestNameUtil::toJson(QuestName questName) {
    return nlohmann::json(name(questName));
}

QuestName QuestNameUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for QuestName");
    }
    const std::string raw = j.get<std::string>();
    if (const auto byEnum = safeValueOf(raw); byEnum.has_value()) {
        return *byEnum;
    }
    const auto& valueMap = questNameByValueMap();
    if (const auto it = valueMap.find(raw); it != valueMap.end()) {
        return it->second;
    }
    throw std::invalid_argument("Unknown QuestName JSON string: " + raw);
}

void QuestNameUtil::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(questNameHooksMutex());
    questNameHooksSlot() = std::move(hooks);
}

QuestNameUtil::RuntimeHooks QuestNameUtil::getRuntimeHooks() {
    return currentQuestNameHooks();
}

void QuestNameUtil::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(questNameHooksMutex());
    questNameHooksSlot() = RuntimeHooks{};
}

const std::string& questNameEnumName(QuestName questName) {
    return QuestNameUtil::name(questName);
}

const std::string& questNameValue(QuestName questName) {
    return QuestNameUtil::value(questName);
}

QuestName questNameFind(std::string_view questValue) {
    return QuestNameUtil::find(questValue);
}

QuestName questNameValueOf(std::string_view enumName) {
    return QuestNameUtil::valueOf(enumName);
}

std::optional<QuestName> questNameSafeValueOf(std::string_view enumName) {
    return QuestNameUtil::safeValueOf(enumName);
}

std::ostream& operator<<(std::ostream& os, QuestName questName) {
    return os << QuestNameUtil::name(questName);
}

void to_json(nlohmann::json& j, QuestName questName) {
    j = QuestNameUtil::name(questName);
}

void from_json(const nlohmann::json& j, QuestName& questName) {
    questName = QuestNameUtil::fromJson(j);
}

// ============================================================================
// QuestTypeUtil
// ============================================================================

const std::array<QuestType, QUEST_TYPE_COUNT>& QuestTypeUtil::entries() {
    static const std::array<QuestType, QUEST_TYPE_COUNT> kEntries = {
        QuestType::Individual,
        QuestType::Global
    };
    return kEntries;
}

const std::array<QuestType, QUEST_TYPE_COUNT>& QuestTypeUtil::values() {
    return entries();
}

const std::string& QuestTypeUtil::name(QuestType type) {
    return questTypeNamesTable()[questTypeIndex(type)];
}

QuestType QuestTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::QuestType." + std::string(typeName));
    }
    return *parsed;
}

std::optional<QuestType> QuestTypeUtil::safeValueOf(std::string_view typeName) {
    const auto& map = questTypeNameMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool QuestTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& QuestTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = {
        "Individual",
        "Global"
    };
    return kNames;
}

nlohmann::json QuestTypeUtil::toJson(QuestType type) {
    return nlohmann::json(name(type));
}

QuestType QuestTypeUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for QuestType");
    }
    return valueOf(j.get<std::string>());
}

const std::string& questTypeName(QuestType type) {
    return QuestTypeUtil::name(type);
}

QuestType questTypeValueOf(std::string_view typeName) {
    return QuestTypeUtil::valueOf(typeName);
}

std::optional<QuestType> questTypeSafeValueOf(std::string_view typeName) {
    return QuestTypeUtil::safeValueOf(typeName);
}

std::ostream& operator<<(std::ostream& os, QuestType type) {
    return os << QuestTypeUtil::name(type);
}

void to_json(nlohmann::json& j, QuestType type) {
    j = QuestTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, QuestType& type) {
    type = QuestTypeUtil::fromJson(j);
}

// ============================================================================
// Quest
// ============================================================================

Quest::Quest(std::string nameValue) {
    this->name = std::move(nameValue);
}

Quest::Quest(const Quest& other)
    : stats::INamed(other),
      description(other.description),
      type(other.type),
      influence(other.influence),
      duration(other.duration),
      minimumCivs(other.minimumCivs),
      weightForCityStateType(other.weightForCityStateType) {}

Quest& Quest::operator=(const Quest& other) {
    if (this != &other) {
        stats::INamed::operator=(other);
        description = other.description;
        type = other.type;
        influence = other.influence;
        duration = other.duration;
        minimumCivs = other.minimumCivs;
        weightForCityStateType = other.weightForCityStateType;
        invalidateQuestNameCache();
    }
    return *this;
}

Quest::Quest(Quest&& other) noexcept
    : stats::INamed(std::move(other)),
      description(std::move(other.description)),
      type(other.type),
      influence(other.influence),
      duration(other.duration),
      minimumCivs(other.minimumCivs),
      weightForCityStateType(std::move(other.weightForCityStateType)) {
    other.invalidateQuestNameCache();
}

Quest& Quest::operator=(Quest&& other) noexcept {
    if (this != &other) {
        stats::INamed::operator=(std::move(other));
        description = std::move(other.description);
        type = other.type;
        influence = other.influence;
        duration = other.duration;
        minimumCivs = other.minimumCivs;
        weightForCityStateType = std::move(other.weightForCityStateType);
        invalidateQuestNameCache();
        other.invalidateQuestNameCache();
    }
    return *this;
}

QuestName Quest::questNameInstance() const {
    if (!questNameInstanceCache_.has_value() || cachedNameSource_ != name) {
        questNameInstanceCache_ = QuestNameUtil::find(name);
        cachedNameSource_ = name;
    }
    return *questNameInstanceCache_;
}

void Quest::invalidateQuestNameCache() const noexcept {
    questNameInstanceCache_.reset();
    cachedNameSource_.clear();
}

bool Quest::isGlobal() const noexcept {
    return type == QuestType::Global;
}

bool Quest::isIndividual() const noexcept {
    return !isGlobal();
}

Quest Quest::clone() const {
    return Quest(*this);
}

bool Quest::equals(const Quest& other) const {
    return name == other.name &&
           description == other.description &&
           type == other.type &&
           influence == other.influence &&
           duration == other.duration &&
           minimumCivs == other.minimumCivs &&
           weightForCityStateType == other.weightForCityStateType;
}

nlohmann::json Quest::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Quest::writeToJson(nlohmann::json& j) const {
    if (!j.is_object()) {
        j = nlohmann::json::object();
    }
    if (!name.empty()) {
        j["name"] = name;
    }
    if (!description.empty()) {
        j["description"] = description;
    }
    if (type != QuestType::Individual) {
        j["type"] = QuestTypeUtil::name(type);
    }
    if (influence != DEFAULT_INFLUENCE) {
        j["influence"] = influence;
    }
    if (duration != DEFAULT_DURATION) {
        j["duration"] = duration;
    }
    if (minimumCivs != DEFAULT_MINIMUM_CIVS) {
        j["minimumCivs"] = minimumCivs;
    }
    if (!weightForCityStateType.empty()) {
        nlohmann::json weights = nlohmann::json::object();
        for (const auto& [cityStateKey, weight] : weightForCityStateType) {
            weights[cityStateKey] = weight;
        }
        j["weightForCityStateType"] = std::move(weights);
    }
}

void Quest::loadFromJson(const nlohmann::json& j) {
    name.clear();
    description.clear();
    type = QuestType::Individual;
    influence = DEFAULT_INFLUENCE;
    duration = DEFAULT_DURATION;
    minimumCivs = DEFAULT_MINIMUM_CIVS;
    weightForCityStateType.clear();
    invalidateQuestNameCache();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("name"); it != j.end() && it->is_string()) {
        name = it->get<std::string>();
    }
    if (const auto it = j.find("description"); it != j.end() && it->is_string()) {
        description = it->get<std::string>();
    }
    if (const auto it = j.find("type"); it != j.end() && it->is_string()) {
        type = QuestTypeUtil::valueOf(it->get<std::string>());
    }
    if (const auto it = j.find("influence"); it != j.end() && !it->is_null()) {
        if (const auto parsed = parseJsonFloat(*it); parsed.has_value()) {
            influence = *parsed;
        }
    }
    if (const auto it = j.find("duration"); it != j.end() && !it->is_null()) {
        if (const auto parsed = parseJsonInt(*it); parsed.has_value()) {
            duration = *parsed;
        }
    }
    if (const auto it = j.find("minimumCivs"); it != j.end() && !it->is_null()) {
        if (const auto parsed = parseJsonInt(*it); parsed.has_value()) {
            minimumCivs = *parsed;
        }
    }
    if (const auto it = j.find("weightForCityStateType"); it != j.end() && it->is_object()) {
        for (auto entryIt = it->begin(); entryIt != it->end(); ++entryIt) {
            if (const auto parsed = parseJsonFloat(entryIt.value()); parsed.has_value()) {
                weightForCityStateType.put(entryIt.key(), *parsed);
            }
        }
    }
}

Quest Quest::fromJson(const nlohmann::json& j) {
    Quest result;
    result.loadFromJson(j);
    return result;
}

void to_json(nlohmann::json& j, const Quest& quest) {
    j = quest.toJson();
}

void from_json(const nlohmann::json& j, Quest& quest) {
    quest.loadFromJson(j);
}

} // namespace unciv::models::ruleset
