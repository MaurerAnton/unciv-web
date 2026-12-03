#include "models/CityPopulation.hpp"

#include <cmath>

namespace unciv {

CityPopulation::CityPopulation(int cityId) : cityId(cityId) {}

void CityPopulation::grow() {
    population++;
}

void CityPopulation::updatePopulation() {
    // TODO: Update population based on food
}

int CityPopulation::FoodToNextPopulation() const {
    return 15 + 6 * (population - 1) + (int)std::floor(std::pow(population - 1, 1.8f));
}

bool CityPopulation::NextTurn(int foodProduced) {
    food += foodProduced;
    if (food < 0) { // starvation!
        population--;
        food = 0;
    }
    if (food >= FoodToNextPopulation()) { // growth!
        food -= FoodToNextPopulation();
        population++;
        return true;
    }
    return false;
}

int CityPopulation::getFoodToGrowth() const {
    return FoodToNextPopulation();
    return 15 + (population * 8) + (population * population * 2);
}

nlohmann::json CityPopulation::toJson() const {
    nlohmann::json j;
    j["cityId"] = cityId;
    j["population"] = population;
    j["food"] = food;
    j["foodNeeded"] = foodNeeded;
    j["growthProgress"] = growthProgress;
    j["specialistFood"] = specialistFood;
    j["specialistProduction"] = specialistProduction;
    j["specialistGold"] = specialistGold;
    j["specialistScience"] = specialistScience;
    j["specialistCulture"] = specialistCulture;
    j["specialistFaith"] = specialistFaith;
    j["happiness"] = happiness;
    j["localHappy"] = localHappy;
    j["globalHappy"] = globalHappy;
    j["unhappyPopulation"] = unhappyPopulation;
    j["health"] = health;
    j["literacy"] = literacy;
    j["freePopulation"] = freePopulation;
    j["employedPopulation"] = employedPopulation;
    j["totalPopulation"] = totalPopulation;
    return j;
}

std::unique_ptr<CityPopulation> CityPopulation::fromJson(const nlohmann::json& j) {
    auto cp = std::make_unique<CityPopulation>(j["cityId"]);
    cp->population = j["population"];
    cp->food = j["food"];
    cp->foodNeeded = j["foodNeeded"];
    cp->growthProgress = j["growthProgress"];
    cp->specialistFood = j["specialistFood"];
    cp->specialistProduction = j["specialistProduction"];
    cp->specialistGold = j["specialistGold"];
    cp->specialistScience = j["specialistScience"];
    cp->specialistCulture = j["specialistCulture"];
    cp->specialistFaith = j["specialistFaith"];
    cp->happiness = j["happiness"];
    cp->localHappy = j["localHappy"];
    cp->globalHappy = j["globalHappy"];
    cp->unhappyPopulation = j["unhappyPopulation"];
    cp->health = j["health"];
    cp->literacy = j["literacy"];
    cp->freePopulation = j["freePopulation"];
    cp->employedPopulation = j["employedPopulation"];
    cp->totalPopulation = j["totalPopulation"];
    return cp;
}

} // namespace unciv