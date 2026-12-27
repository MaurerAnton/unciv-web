#include "unciv/logic/civilization/diplomacy/CityStatePersonality.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::logic::civilization::diplomacy {

namespace {

std::size_t cityStatePersonalityIndex(CityStatePersonality personality) {
    const int raw = static_cast<int>(personality);
    if (raw < 0 || raw >= static_cast<int>(CITY_STATE_PERSONALITY_COUNT)) {
        throw std::invalid_argument("Invalid CityStatePersonality enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, CITY_STATE_PERSONALITY_COUNT>& nameTable() {
    static const std::array<std::string, CITY_STATE_PERSONALITY_COUNT> kNames = {
        "Friendly",
        "Neutral",
        "Hostile",
        "Irrational"
    };
    return kNames;
}

const std::unordered_map<std::string, CityStatePersonality>& valuesAsMap() {
    static const std::unordered_map<std::string, CityStatePersonality> kMap = {
        {"Friendly", CityStatePersonality::Friendly},
        {"Neutral", CityStatePersonality::Neutral},
        {"Hostile", CityStatePersonality::Hostile},
        {"Irrational", CityStatePersonality::Irrational}
    };
    return kMap;
}

} // namespace

const std::array<CityStatePersonality, CITY_STATE_PERSONALITY_COUNT>&
CityStatePersonalityUtil::entries() {
    static const std::array<CityStatePersonality, CITY_STATE_PERSONALITY_COUNT> kEntries = {
        CityStatePersonality::Friendly,
        CityStatePersonality::Neutral,
        CityStatePersonality::Hostile,
        CityStatePersonality::Irrational
    };
    return kEntries;
}

const std::array<CityStatePersonality, CITY_STATE_PERSONALITY_COUNT>&
CityStatePersonalityUtil::values() {
    return entries();
}

const std::string& CityStatePersonalityUtil::name(CityStatePersonality personality) {
    return nameTable()[cityStatePersonalityIndex(personality)];
}

int CityStatePersonalityUtil::ordinal(CityStatePersonality personality) {
    return static_cast<int>(cityStatePersonalityIndex(personality));
}

CityStatePersonality CityStatePersonalityUtil::valueOf(std::string_view personalityName) {
    const auto parsed = safeValueOf(personalityName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::diplomacy::CityStatePersonality." +
            std::string(personalityName));
    }
    return *parsed;
}

std::optional<CityStatePersonality> CityStatePersonalityUtil::safeValueOf(
    std::string_view personalityName) {
    const auto& map = valuesAsMap();
    const auto it = map.find(std::string(personalityName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<CityStatePersonality> CityStatePersonalityUtil::safeValueOf(
    const char* personalityName) {
    if (personalityName == nullptr) {
        return std::nullopt;
    }
    return safeValueOf(std::string_view(personalityName));
}

bool CityStatePersonalityUtil::isValid(std::string_view personalityName) {
    return safeValueOf(personalityName).has_value();
}

const gdx::OrderedSet<std::string>& CityStatePersonalityUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : nameTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json CityStatePersonalityUtil::toJson(CityStatePersonality personality) {
    return nlohmann::json(name(personality));
}

CityStatePersonality CityStatePersonalityUtil::fromJson(const nlohmann::json& j) {
    if (j.is_object() && j.contains("value") &&
        (j.size() == 1 || (j.size() == 2 && j.contains("class")))) {
        return fromJson(j.at("value"));
    }
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for CityStatePersonality");
    }
    return valueOf(j.get_ref<const std::string&>());
}

const std::string& cityStatePersonalityName(CityStatePersonality personality) {
    return CityStatePersonalityUtil::name(personality);
}

int cityStatePersonalityOrdinal(CityStatePersonality personality) {
    return CityStatePersonalityUtil::ordinal(personality);
}

CityStatePersonality cityStatePersonalityValueOf(std::string_view personalityName) {
    return CityStatePersonalityUtil::valueOf(personalityName);
}

std::optional<CityStatePersonality> cityStatePersonalitySafeValueOf(
    std::string_view personalityName) {
    return CityStatePersonalityUtil::safeValueOf(personalityName);
}

std::optional<CityStatePersonality> cityStatePersonalitySafeValueOf(
    const char* personalityName) {
    return CityStatePersonalityUtil::safeValueOf(personalityName);
}

std::ostream& operator<<(std::ostream& os, CityStatePersonality personality) {
    return os << CityStatePersonalityUtil::name(personality);
}

void to_json(nlohmann::json& j, CityStatePersonality personality) {
    j = CityStatePersonalityUtil::name(personality);
}

void from_json(const nlohmann::json& j, CityStatePersonality& personality) {
    personality = CityStatePersonalityUtil::fromJson(j);
}

} // namespace unciv::logic::civilization::diplomacy
