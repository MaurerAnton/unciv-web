#include "models/FullStats.hpp"

#include <cmath>
#include <sstream>

namespace unciv {

FullStats::FullStats(const CivStats& base)
    : CivStats(base) {}

FullStats& FullStats::operator+=(const FullStats& other) {
    CivStats::operator+=(other);
    percentageStats += other.percentageStats;
    return *this;
}

FullStats FullStats::operator+(const FullStats& other) const {
    FullStats result = *this;
    result += other;
    return result;
}

FullStats FullStats::operator*(float scalar) const {
    FullStats result;
    static_cast<CivStats&>(result) = CivStats::operator*(scalar);
    result.percentageStats = percentageStats * scalar;
    return result;
}

void FullStats::add(const FullStats& other) {
    *this += other;
}

CivStats FullStats::total() const {
    // Percentage stats are percent bonuses (50 == +50%) applied to the base value.
    const CivStats& base = static_cast<const CivStats&>(*this);
    CivStats bonus;
    bonus.food = base.food * percentageStats.food / 100.0f;
    bonus.production = base.production * percentageStats.production / 100.0f;
    bonus.gold = base.gold * percentageStats.gold / 100.0f;
    bonus.science = base.science * percentageStats.science / 100.0f;
    bonus.culture = base.culture * percentageStats.culture / 100.0f;
    bonus.faith = base.faith * percentageStats.faith / 100.0f;
    bonus.happiness = base.happiness * percentageStats.happiness / 100.0f;
    bonus.defense = base.defense * percentageStats.defense / 100.0f;
    CivStats result = base;
    result += bonus;
    return result;
}

std::unordered_map<std::string, int> FullStats::toDict() const {
    std::unordered_map<std::string, int> dict;
    dict["Production"] = (int)production;
    dict["Food"] = (int)food;
    dict["Gold"] = (int)gold;
    dict["Science"] = (int)science;
    dict["Culture"] = (int)culture;
    return dict;
}

std::string FullStats::display(float value, const std::string& name) {
    // 7a4b0232a: values are floats now but are still shown as whole numbers.
    return ", " + std::string(value > 0 ? "+" : "") + std::to_string(std::lround(value)) + " " + name;
}

std::string FullStats::toString() const {
    const CivStats stats = total();
    std::ostringstream out;
    bool first = true;

    auto append = [&out, &first](float value, const char* name) {
        if (value == 0) return;
        if (!first) out << ", ";
        // 3ca20951e: a yield is shown as a whole number - upstream used to let
        // the decimals hang off the end of the string.
        const int whole = static_cast<int>(value);
        if (value > 0) out << "+";
        out << whole << " " << name;
        first = false;
    };

    append(stats.production, "Production");
    append(stats.food, "Food");
    append(stats.gold, "Gold");
    append(stats.science, "Science");
    append(stats.happiness, "Happiness");
    append(stats.culture, "Culture");
    append(stats.faith, "Faith");
    append(stats.defense, "Defense");

    return out.str();
}

FullStats FullStats::minus() const {
    FullStats sub;
    sub.gold = -gold;
    sub.science = -science;
    sub.happiness = -happiness;
    sub.culture = -culture;
    sub.food = -food;
    sub.production = -production;
    sub.percentageStats.gold = -percentageStats.gold;
    sub.percentageStats.science = -percentageStats.science;
    sub.percentageStats.happiness = -percentageStats.happiness;
    sub.percentageStats.culture = -percentageStats.culture;
    sub.percentageStats.food = -percentageStats.food;
    sub.percentageStats.production = -percentageStats.production;
    return sub;
}

nlohmann::json FullStats::toJson() const {
    nlohmann::json j = CivStats::toJson();
    j["percentageStats"] = percentageStats.toJson();
    return j;
}

FullStats FullStats::fromJson(const nlohmann::json& j) {
    FullStats stats;
    static_cast<CivStats&>(stats) = CivStats::fromJson(j);
    if (j.contains("percentageStats")) stats.percentageStats = CivStats::fromJson(j["percentageStats"]);
    return stats;
}

} // namespace unciv
