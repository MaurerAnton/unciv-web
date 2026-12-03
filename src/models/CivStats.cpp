#include "models/CivStats.hpp"

namespace unciv {

CivStats::CivStats(float food, float production, float gold, float science, float culture, float faith, float happiness, float defense)
    : food(food), production(production), gold(gold), science(science), culture(culture), faith(faith), happiness(happiness), defense(defense) {}

CivStats& CivStats::operator+=(const CivStats& other) {
    food += other.food;
    production += other.production;
    gold += other.gold;
    science += other.science;
    culture += other.culture;
    faith += other.faith;
    happiness += other.happiness;
    defense += other.defense;
    return *this;
}

CivStats CivStats::operator+(const CivStats& other) const {
    CivStats result = *this;
    result += other;
    return result;
}

CivStats CivStats::operator*(float scalar) const {
    CivStats result;
    result.food = static_cast<int>(food * scalar);
    result.production = static_cast<int>(production * scalar);
    result.gold = static_cast<int>(gold * scalar);
    result.science = static_cast<int>(science * scalar);
    result.culture = static_cast<int>(culture * scalar);
    result.faith = static_cast<int>(faith * scalar);
    result.happiness = static_cast<int>(happiness * scalar);
    result.defense = static_cast<int>(defense * scalar);
    return result;
}

bool CivStats::operator==(const CivStats& other) const {
    return food == other.food && production == other.production && gold == other.gold &&
           science == other.science && culture == other.culture && faith == other.faith &&
           happiness == other.happiness && defense == other.defense;
}

nlohmann::json CivStats::toJson() const {
    nlohmann::json j;
    j["food"] = food;
    j["production"] = production;
    j["gold"] = gold;
    j["science"] = science;
    j["culture"] = culture;
    j["faith"] = faith;
    j["happiness"] = happiness;
    j["defense"] = defense;
    return j;
}

CivStats CivStats::fromJson(const nlohmann::json& j) {
    CivStats stats;
    stats.food = j["food"];
    stats.production = j["production"];
    stats.gold = j["gold"];
    stats.science = j["science"];
    stats.culture = j["culture"];
    stats.faith = j["faith"];
    stats.happiness = j["happiness"];
    stats.defense = j["defense"];
    return stats;
}

} // namespace unciv