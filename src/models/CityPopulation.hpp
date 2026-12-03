#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

// CityPopulation - matches original project's CityPopulation class
class CityPopulation {
public:
    CityPopulation() = default;
    explicit CityPopulation(int cityId);
    
    int cityId = -1;
    int population = 1;
    int food = 0;
    int foodNeeded = 15;
    int growthProgress = 0;
    int specialistFood = 0;
    int specialistProduction = 0;
    int specialistGold = 0;
    int specialistScience = 0;
    int specialistCulture = 0;
    int specialistFaith = 0;
    int happiness = 0;
    int localHappy = 0;
    int globalHappy = 0;
    int unhappyPopulation = 0;
    int health = 0;
    int literacy = 0;
    int freePopulation = 0;
    int employedPopulation = 0;
    int totalPopulation = 0;
    
    void grow();
    void updatePopulation();

    // civ v math, civilization.wikia
    int FoodToNextPopulation() const;

    /// @param foodProduced how much food the city made this turn
    /// @return whether a growth occurred
    bool NextTurn(int foodProduced);

    int getFoodToGrowth() const;
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<CityPopulation> fromJson(const nlohmann::json& j);
};

} // namespace unciv