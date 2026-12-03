#include "game/City.hpp"
#include "game/Map.hpp"
#include "game/Tile.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>

namespace unciv {
namespace game {

City::City(int id, const std::string& name, int owner, int x, int y)
    : id(id), name(name), owner(owner), x(x), y(y) {}

void City::recalculateYields(const Map* map) {
    if (!map) return;
    
    // Reset yields
    goldPerTurn = 0;
    sciencePerTurn = 0;
    culturePerTurn = 0;
    faithPerTurn = 0;
    
    // Base city yield (city center)
    goldPerTurn += 2;
    sciencePerTurn += 1;
    culturePerTurn += 1;
    faithPerTurn += 1;
    
    // Population yields (each citizen generates base yields)
    sciencePerTurn += population;
    
    // Worked tiles
    for (auto [wx, wy] : workedTiles) {
        const Tile* tile = map->getTile(wx, wy);
        if (tile && tile->owner == owner) {
            auto yield = tile->calculateYield();
            food += yield.food;
            production += yield.production;
            goldPerTurn += yield.gold;
            sciencePerTurn += yield.science;
            culturePerTurn += yield.culture;
            faithPerTurn += yield.faith;
        }
    }
    
    // Building yields
    for (BuildingType b : buildings) {
        auto stats = getBuildingStats(b);
        production += stats.production;
        food += stats.food;
        goldPerTurn += stats.gold;
        sciencePerTurn += stats.science;
        culturePerTurn += stats.culture;
        faithPerTurn += stats.faith;
    }
    
    // Specialists
    // TODO: Add specialist yields
}

void City::processTurn() {
    // Food growth
    food += food; // This should be per-turn food from tiles
    if (food >= foodNeeded) {
        grow();
    }
    
    // Production
    if (!producing.empty()) {
        productionProgress += production;
        if (productionProgress >= productionNeeded) {
            // Complete production
            producing.clear();
            productionProgress = 0;
            productionNeeded = 0;
            productionIsUnit = false;
        }
    }
    
    // Culture/border growth
    culture += culturePerTurn;
    if (culture >= cultureNeeded && borderGrowthTurns > 0) {
        borderGrowthTurns--;
        // Expand borders
        culture = 0;
        // Calculate next culture needed
    }
    
    // Heal
    if (currentHealth < maxHealth) {
        currentHealth = std::min(maxHealth, currentHealth + 10);
    }
}

void City::grow() {
    population++;
    food -= foodNeeded;
    foodNeeded = 15 + (population * 8) + (population * population * 2); // Civ V formula approximation
    // Add new citizen - could auto-assign to best tile
}

void City::changeProduction(const std::string& itemName, bool isUnit) {
    producing = itemName;
    productionIsUnit = isUnit;
    productionProgress = 0;
    // TODO: Look up production cost from database
    productionNeeded = 100; // placeholder
}

void City::addBuilding(BuildingType building) {
    if (!hasBuilding(building)) {
        buildings.push_back(building);
    }
}

bool City::hasBuilding(BuildingType building) const {
    return std::find(buildings.begin(), buildings.end(), building) != buildings.end();
}

int City::getBuildingCount(BuildingType building) const {
    return std::count(buildings.begin(), buildings.end(), building);
}

bool City::canWorkTile(int tileX, int tileY, const Map* map) const {
    if (!map) return false;
    const Tile* tile = map->getTile(tileX, tileY);
    if (!tile) return false;
    
    // Must be within 3 tiles of city
    if (Map::hexDistance(x, y, tileX, tileY) > 3) return false;
    
    // Must be owned by this city's owner or unowned
    if (tile->owner != -1 && tile->owner != owner) return false;
    
    // Can't be worked by another city
    if (tile->workedBy != -1 && tile->workedBy != id) return false;
    
    return true;
}

void City::setWorkedTile(int tileX, int tileY, bool worked) {
    auto it = std::find(workedTiles.begin(), workedTiles.end(), std::make_pair(tileX, tileY));
    
    if (worked && it == workedTiles.end()) {
        workedTiles.push_back({tileX, tileY});
    } else if (!worked && it != workedTiles.end()) {
        workedTiles.erase(it);
    }
}

bool City::canPurchaseUnit(UnitType unitType, int& goldCost, int& faithCost) const {
    // TODO: Check prerequisites, gold/faith costs
    goldCost = 0;
    faithCost = 0;
    return false;
}

bool City::canPurchaseBuilding(BuildingType building, int& goldCost, int& faithCost) const {
    // TODO: Check prerequisites, gold/faith costs
    goldCost = 0;
    faithCost = 0;
    return false;
}

// getBuildingStats lives in game/Building.cpp, next to the building table it
// reads - City.cpp only consumes it (see City::updateStats).

nlohmann::json City::toJson() const {
    nlohmann::json j;
    j["id"] = id;
    j["name"] = name;
    j["owner"] = owner;
    j["x"] = x;
    j["y"] = y;
    j["population"] = population;
    j["food"] = food;
    j["foodNeeded"] = foodNeeded;
    j["producing"] = producing;
    j["productionProgress"] = productionProgress;
    j["productionNeeded"] = productionNeeded;
    j["productionIsUnit"] = productionIsUnit;
    j["goldPerTurn"] = goldPerTurn;
    j["sciencePerTurn"] = sciencePerTurn;
    j["culturePerTurn"] = culturePerTurn;
    j["faithPerTurn"] = faithPerTurn;
    j["tourismPerTurn"] = tourismPerTurn;
    j["buildings"] = nlohmann::json::array();
    for (auto b : buildings) j["buildings"].push_back(static_cast<int>(b));
    j["workedTiles"] = nlohmann::json::array();
    for (auto [wx, wy] : workedTiles) {
        j["workedTiles"].push_back({{"x", wx}, {"y", wy}});
    }
    j["specialists"] = specialists;
    j["garrisonUnitId"] = garrisonUnitId;
    j["defenseStrength"] = defenseStrength;
    j["maxHealth"] = maxHealth;
    j["currentHealth"] = currentHealth;
    j["majorityReligion"] = majorityReligion;
    j["localHappiness"] = localHappiness;
    j["culture"] = culture;
    j["cultureNeeded"] = cultureNeeded;
    j["borderGrowthTurns"] = borderGrowthTurns;
    return j;
}

std::unique_ptr<City> City::fromJson(const nlohmann::json& j) {
    auto city = std::make_unique<City>(j["id"], j["name"], j["owner"], j["x"], j["y"]);
    city->population = j["population"];
    city->food = j["food"];
    city->foodNeeded = j["foodNeeded"];
    city->producing = j["producing"];
    city->productionProgress = j["productionProgress"];
    city->productionNeeded = j["productionNeeded"];
    city->productionIsUnit = j["productionIsUnit"];
    city->goldPerTurn = j["goldPerTurn"];
    city->sciencePerTurn = j["sciencePerTurn"];
    city->culturePerTurn = j["culturePerTurn"];
    city->faithPerTurn = j["faithPerTurn"];
    city->tourismPerTurn = j["tourismPerTurn"];
    
    for (auto b : j["buildings"]) {
        city->buildings.push_back(static_cast<BuildingType>(b));
    }
    
    for (auto wt : j["workedTiles"]) {
        city->workedTiles.push_back({wt["x"], wt["y"]});
    }
    
    city->specialists = j["specialists"];
    city->garrisonUnitId = j["garrisonUnitId"];
    city->defenseStrength = j["defenseStrength"];
    city->maxHealth = j["maxHealth"];
    city->currentHealth = j["currentHealth"];
    city->majorityReligion = j["majorityReligion"];
    city->localHappiness = j["localHappiness"];
    city->culture = j["culture"];
    city->cultureNeeded = j["cultureNeeded"];
    city->borderGrowthTurns = j["borderGrowthTurns"];
    
    return city;
}

} // namespace game
} // namespace unciv
