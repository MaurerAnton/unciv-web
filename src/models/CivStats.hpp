#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

// CivStats - matches original project's CivStats class
struct CivStats {
    // 7a4b0232a: stats are floats so that fractions (0.15 gold per capital
    // population, percentage bonuses, ...) survive in the background.
    float food = 0;
    float production = 0;
    float gold = 0;
    float science = 0;
    float culture = 0;
    float faith = 0;
    float happiness = 0;
    float defense = 0;
    
    CivStats() = default;
    CivStats(float food, float production, float gold, float science, float culture, float faith, float happiness, float defense);
    
    CivStats& operator+=(const CivStats& other);
    CivStats operator+(const CivStats& other) const;
    CivStats operator*(float scalar) const;
    bool operator==(const CivStats& other) const;
    
    nlohmann::json toJson() const;
    static CivStats fromJson(const nlohmann::json& j);
};

// NOTE: FullStats and NamedStats used to be declared here as well as in
// models/Stats.hpp. They now live in their own translation units
// (models/FullStats.hpp / models/NamedStats.hpp) so that they are defined once.

} // namespace unciv