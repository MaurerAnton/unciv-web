#include "unciv/models/ruleset/nation/PersonalityValue.hpp"

#include <ostream>
#include <unordered_map>

namespace unciv::models::ruleset::nation {

namespace {

std::size_t personalityValueIndex(PersonalityValue value) {
    const int raw = static_cast<int>(value);
    if (raw < 0 || raw >= static_cast<int>(PERSONALITY_VALUE_COUNT)) {
        throw std::invalid_argument("Invalid PersonalityValue enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<PersonalityValueMetadata, PERSONALITY_VALUE_COUNT>& metadataTable() {
    static const std::array<PersonalityValueMetadata, PERSONALITY_VALUE_COUNT> kTable = {{
        {PersonalityValue::Production, "Production", "Productive", "production", stats::Stat::Production},
        {PersonalityValue::Food, "Food", "Prolific", "food", stats::Stat::Food},
        {PersonalityValue::Gold, "Gold", "Greedy", "gold", stats::Stat::Gold},
        {PersonalityValue::Science, "Science", "Rational", "science", stats::Stat::Science},
        {PersonalityValue::Culture, "Culture", "Cultured", "culture", stats::Stat::Culture},
        {PersonalityValue::Happiness, "Happiness", "Hedonistic", "happiness", stats::Stat::Happiness},
        {PersonalityValue::Faith, "Faith", "Religious", "faith", stats::Stat::Faith},
        {PersonalityValue::Military, "Military", "Militaristic", "military", std::nullopt},
        {PersonalityValue::Aggressive, "Aggressive", "Pushy", "aggressive", std::nullopt},
        {PersonalityValue::DeclareWar, "DeclareWar", "Warmonger", "declareWar", std::nullopt},
        {PersonalityValue::Commerce, "Commerce", "Trader", "commerce", std::nullopt},
        {PersonalityValue::Diplomacy, "Diplomacy", "Negotiator", "diplomacy", std::nullopt},
        {PersonalityValue::Loyal, "Loyal", "Stalwart", "loyal", std::nullopt},
        {PersonalityValue::Expansion, "Expansion", "Expansionistic", "expansion", std::nullopt},
        {PersonalityValue::DenounceWillingness, "DenounceWillingness", "Denouncer", "denounceWillingness", std::nullopt}
    }};
    return kTable;
}

const std::unordered_map<std::string, PersonalityValue>& valuesAsMap() {
    static const std::unordered_map<std::string, PersonalityValue> kMap = [] {
        std::unordered_map<std::string, PersonalityValue> map;
        map.reserve(PERSONALITY_VALUE_COUNT);
        for (const auto& meta : metadataTable()) {
            map.emplace(meta.name, meta.value);
        }
        return map;
    }();
    return kMap;
}

} // namespace

const std::array<PersonalityValue, PERSONALITY_VALUE_COUNT>& PersonalityValueUtil::entries() {
    static const std::array<PersonalityValue, PERSONALITY_VALUE_COUNT> kEntries = {
        PersonalityValue::Production,
        PersonalityValue::Food,
        PersonalityValue::Gold,
        PersonalityValue::Science,
        PersonalityValue::Culture,
        PersonalityValue::Happiness,
        PersonalityValue::Faith,
        PersonalityValue::Military,
        PersonalityValue::Aggressive,
        PersonalityValue::DeclareWar,
        PersonalityValue::Commerce,
        PersonalityValue::Diplomacy,
        PersonalityValue::Loyal,
        PersonalityValue::Expansion,
        PersonalityValue::DenounceWillingness
    };
    return kEntries;
}

const std::array<PersonalityValue, PERSONALITY_VALUE_COUNT>& PersonalityValueUtil::values() {
    return entries();
}

const PersonalityValueMetadata& PersonalityValueUtil::metadata(PersonalityValue value) {
    return metadataTable()[personalityValueIndex(value)];
}

const std::string& PersonalityValueUtil::name(PersonalityValue value) {
    return metadata(value).name;
}

const std::string& PersonalityValueUtil::description(PersonalityValue value) {
    return metadata(value).description;
}

const std::string& PersonalityValueUtil::propertyName(PersonalityValue value) {
    return metadata(value).propertyName;
}

int PersonalityValueUtil::ordinal(PersonalityValue value) {
    return static_cast<int>(personalityValueIndex(value));
}

PersonalityValue PersonalityValueUtil::get(stats::Stat stat) {
    switch (stat) {
        case stats::Stat::Production: return PersonalityValue::Production;
        case stats::Stat::Food: return PersonalityValue::Food;
        case stats::Stat::Gold: return PersonalityValue::Gold;
        case stats::Stat::Science: return PersonalityValue::Science;
        case stats::Stat::Culture: return PersonalityValue::Culture;
        case stats::Stat::Happiness: return PersonalityValue::Happiness;
        case stats::Stat::Faith: return PersonalityValue::Faith;
    }
    throw std::invalid_argument("Invalid Stat enum value for PersonalityValue");
}

std::optional<stats::Stat> PersonalityValueUtil::toStat(PersonalityValue value) {
    return metadata(value).stat;
}

bool PersonalityValueUtil::isStatFocus(PersonalityValue value) {
    return metadata(value).stat.has_value();
}

PersonalityValue PersonalityValueUtil::valueOf(std::string_view valueName) {
    const auto parsed = safeValueOf(valueName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::nation::PersonalityValue." +
            std::string(valueName));
    }
    return *parsed;
}

std::optional<PersonalityValue> PersonalityValueUtil::safeValueOf(std::string_view valueName) {
    const auto& map = valuesAsMap();
    const auto it = map.find(std::string(valueName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool PersonalityValueUtil::isValid(std::string_view valueName) {
    return safeValueOf(valueName).has_value();
}

const gdx::OrderedSet<std::string>& PersonalityValueUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : metadataTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json PersonalityValueUtil::toJson(PersonalityValue value) {
    return nlohmann::json(name(value));
}

PersonalityValue PersonalityValueUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for PersonalityValue");
    }
    return valueOf(j.get<std::string>());
}

const PersonalityValueMetadata& personalityValueMetadata(PersonalityValue value) {
    return PersonalityValueUtil::metadata(value);
}

const std::string& personalityValueName(PersonalityValue value) {
    return PersonalityValueUtil::name(value);
}

const std::string& personalityValueDescription(PersonalityValue value) {
    return PersonalityValueUtil::description(value);
}

PersonalityValue personalityValueFromStat(stats::Stat stat) {
    return PersonalityValueUtil::get(stat);
}

PersonalityValue personalityValueValueOf(std::string_view valueName) {
    return PersonalityValueUtil::valueOf(valueName);
}

std::optional<PersonalityValue> personalityValueSafeValueOf(std::string_view valueName) {
    return PersonalityValueUtil::safeValueOf(valueName);
}

std::ostream& operator<<(std::ostream& os, PersonalityValue value) {
    return os << PersonalityValueUtil::name(value);
}

void to_json(nlohmann::json& j, PersonalityValue value) {
    j = PersonalityValueUtil::name(value);
}

void from_json(const nlohmann::json& j, PersonalityValue& value) {
    value = PersonalityValueUtil::fromJson(j);
}

} // namespace unciv::models::ruleset::nation
