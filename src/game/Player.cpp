#include "game/Player.hpp"
#include "game/Map.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>

namespace unciv {
namespace game {

Player::Player(int id, const std::string& name, const std::string& civ, PlayerType type)
    : id(id), name(name), civilization(civ), type(type) {
    // Initialize all technologies as not researched
    for (int i = 0; i <= static_cast<int>(TechnologyType::FUTURE_TECH); ++i) {
        technologies[static_cast<TechnologyType>(i)] = std::make_unique<Technology>(static_cast<TechnologyType>(i));
    }
}

void Player::processTurn() {
    // Update per-turn yields
    goldPerTurn = 0;
    sciencePerTurn = 0;
    culturePerTurn = 0;
    faithPerTurn = 0;
    tourismPerTurn = 0;
    
    for (auto& city : cities) {
        goldPerTurn += city->goldPerTurn;
        sciencePerTurn += city->sciencePerTurn;
        culturePerTurn += city->culturePerTurn;
        faithPerTurn += city->faithPerTurn;
        tourismPerTurn += city->tourismPerTurn;
    }
    
    // Apply gold/faith/culture
    gold += goldPerTurn;
    faith += faithPerTurn;
    culture += culturePerTurn;
    tourism += tourismPerTurn;
    
    // Research
    if (currentResearch != TechnologyType::FUTURE_TECH) {
        addResearchProgress(sciencePerTurn);
    }
    
    // Golden Age
    if (goldenAgeTurns > 0) {
        goldenAgeTurns--;
    } else if (goldenAgeProgress >= goldenAgeThreshold) {
        goldenAgeTurns = 10; // 10 turns of Golden Age
        goldenAgeProgress = 0;
        goldenAgeThreshold *= 1.5;
    }
    
    // Process cities
    for (auto& city : cities) {
        city->processTurn();
    }
    
    // Process units
    for (auto& unit : units) {
        unit->resetMoves();
        unit->heal(10); // Passive healing
    }
    
    updateStats();
}

void Player::updateStats() {
    stats.cities = cities.size();
    stats.population = 0;
    stats.landTiles = 0;
    stats.militaryStrength = 0;
    stats.wonders = 0;
    stats.policies = policies.size();
    stats.technologies = 0;
    stats.gold = gold;
    stats.goldPerTurn = goldPerTurn;
    stats.science = 0;
    stats.sciencePerTurn = sciencePerTurn;
    stats.culture = culture;
    stats.culturePerTurn = culturePerTurn;
    stats.faith = faith;
    stats.faithPerTurn = faithPerTurn;
    stats.tourism = tourism;
    stats.tourismPerTurn = tourismPerTurn;
    stats.happiness = happiness;
    stats.goldenAgeTurns = goldenAgeTurns;
    
    for (auto& city : cities) {
        stats.population += city->population;
        // Count buildings/wonders
        for (auto b : city->buildings) {
            auto buildingStats = getBuildingStats(b);
            if (buildingStats.isWonder) stats.wonders++;
        }
    }
    
    for (auto& [techType, tech] : technologies) {
        if (tech->researched) stats.technologies++;
    }
    
    for (auto& unit : units) {
        stats.militaryStrength += unit->getStats().combatStrength + unit->getStats().rangedCombatStrength;
    }
    
    // Score calculation (simplified)
    stats.score = stats.population * 4 + stats.landTiles * 2 + stats.wonders * 50 + stats.policies * 10 + stats.technologies * 5;
}

Unit* Player::getUnit(int unitId) {
    for (auto& unit : units) {
        if (unit->id == unitId) return unit.get();
    }
    return nullptr;
}

City* Player::getCity(int cityId) {
    for (auto& city : cities) {
        if (city->id == cityId) return city.get();
    }
    return nullptr;
}

City* Player::getCapital() const {
    for (auto& city : cities) {
        // First city is capital
        return city.get();
    }
    return nullptr;
}

bool Player::canAfford(int goldCost, int faithCost) const {
    return gold >= goldCost && faith >= faithCost;
}

void Player::spendGold(int amount) {
    gold = std::max(0, gold - amount);
}

void Player::spendFaith(int amount) {
    faith = std::max(0, faith - amount);
}

void Player::addGold(int amount) {
    gold += amount;
}

void Player::addFaith(int amount) {
    faith += amount;
}

void Player::addCulture(int amount) {
    culture += amount;
    goldenAgeProgress += amount;
}

void Player::addNotification(const std::string& message) {
    notifications.push_back(message);
}

bool Player::hasTechnology(TechnologyType tech) const {
    auto it = technologies.find(tech);
    return it != technologies.end() && it->second->researched;
}

bool Player::canResearch(TechnologyType tech) const {
    if (hasTechnology(tech)) return false;
    
    auto techPtr = technologies.find(tech);
    if (techPtr == technologies.end()) return false;
    
    auto stats = techPtr->second->getStats();
    for (const auto& prereq : stats.prerequisites) {
        // Check if prerequisite is researched
        // This would need mapping from string to TechnologyType
        // Simplified for now
    }
    return true;
}

void Player::setResearch(TechnologyType tech) {
    if (canResearch(tech)) {
        currentResearch = tech;
        researchProgress = 0;
    }
}

void Player::addResearchProgress(int amount) {
    if (currentResearch == TechnologyType::FUTURE_TECH) return;
    
    researchProgress += amount;
    auto techPtr = technologies.find(currentResearch);
    if (techPtr != technologies.end()) {
        auto stats = techPtr->second->getStats();
        if (researchProgress >= stats.cost) {
            techPtr->second->researched = true;
            techPtr->second->researchProgress = stats.cost;
            researchProgress = 0;
            addNotification("Research complete: " + stats.name);
            // Auto-select next tech
            // TODO: Implement tech tree logic
        } else {
            techPtr->second->researchProgress = researchProgress;
        }
    }
}

bool Player::canAdoptPolicy(const std::string& policy) const {
    return culture >= policyCost && std::find(policies.begin(), policies.end(), policy) == policies.end();
}

void Player::adoptPolicy(const std::string& policy) {
    if (canAdoptPolicy(policy)) {
        culture -= policyCost;
        policies.push_back(policy);
        policyCost = static_cast<int>(policyCost * 1.3); // Increasing cost
        addNotification("Adopted policy: " + policy);
    }
}

Unit* Player::createUnit(UnitType type, int x, int y) {
    auto unit = std::make_unique<Unit>(nextUnitId++, type, id, x, y);
    Unit* ptr = unit.get();
    units.push_back(std::move(unit));
    return ptr;
}

City* Player::createCity(const std::string& name, int x, int y) {
    auto city = std::make_unique<City>(nextCityId++, name, id, x, y);
    City* ptr = city.get();
    cities.push_back(std::move(city));
    return ptr;
}

void Player::deleteUnit(int unitId) {
    units.erase(std::remove_if(units.begin(), units.end(),
        [unitId](const std::unique_ptr<Unit>& u) { return u->id == unitId; }), units.end());
}

void Player::deleteCity(int cityId) {
    cities.erase(std::remove_if(cities.begin(), cities.end(),
        [cityId](const std::unique_ptr<City>& c) { return c->id == cityId; }), cities.end());
}

nlohmann::json Player::toJson() const {
    nlohmann::json j;
    j["id"] = id;
    j["name"] = name;
    j["civilization"] = civilization;
    j["type"] = static_cast<int>(type);
    j["team"] = team;
    j["gold"] = gold;
    j["faith"] = faith;
    j["culture"] = culture;
    j["tourism"] = tourism;
    j["happiness"] = happiness;
    j["goldenAgeProgress"] = goldenAgeProgress;
    j["goldenAgeThreshold"] = goldenAgeThreshold;
    j["goldenAgeTurns"] = goldenAgeTurns;
    j["nextUnitId"] = nextUnitId;
    j["nextCityId"] = nextCityId;
    j["currentResearch"] = static_cast<int>(currentResearch);
    j["researchProgress"] = researchProgress;
    j["policies"] = policies;
    j["ideologies"] = ideologies;
    j["culturePerTurn"] = culturePerTurn;
    j["policyCost"] = policyCost;
    j["relations"] = relations;
    j["wars"] = wars;
    j["allies"] = allies;
    j["notifications"] = notifications;
    
    j["units"] = nlohmann::json::array();
    for (const auto& unit : units) {
        j["units"].push_back(unit->toJson());
    }
    
    j["cities"] = nlohmann::json::array();
    for (const auto& city : cities) {
        j["cities"].push_back(city->toJson());
    }
    
    j["technologies"] = nlohmann::json::array();
    for (const auto& [type, tech] : technologies) {
        j["technologies"].push_back(tech->toJson());
    }
    
    return j;
}

std::unique_ptr<Player> Player::fromJson(const nlohmann::json& j) {
    auto player = std::make_unique<Player>(j["id"], j["name"], j["civilization"], static_cast<PlayerType>(j["type"]));
    player->team = j["team"];
    player->gold = j["gold"];
    player->faith = j["faith"];
    player->culture = j["culture"];
    player->tourism = j["tourism"];
    player->happiness = j["happiness"];
    player->goldenAgeProgress = j["goldenAgeProgress"];
    player->goldenAgeThreshold = j["goldenAgeThreshold"];
    player->goldenAgeTurns = j["goldenAgeTurns"];
    player->nextUnitId = j["nextUnitId"];
    player->nextCityId = j["nextCityId"];
    player->currentResearch = static_cast<TechnologyType>(j["currentResearch"]);
    player->researchProgress = j["researchProgress"];
    player->policies = j["policies"].get<std::vector<std::string>>();
    player->ideologies = j["ideologies"].get<std::vector<std::string>>();
    player->culturePerTurn = j["culturePerTurn"];
    player->policyCost = j["policyCost"];
    player->relations = j["relations"].get<std::unordered_map<int, int>>();
    player->wars = j["wars"].get<std::vector<int>>();
    player->allies = j["allies"].get<std::vector<int>>();
    player->notifications = j["notifications"].get<std::vector<std::string>>();
    
    for (const auto& unitJson : j["units"]) {
        player->units.push_back(Unit::fromJson(unitJson));
    }
    
    for (const auto& cityJson : j["cities"]) {
        player->cities.push_back(City::fromJson(cityJson));
    }
    
    for (const auto& techJson : j["technologies"]) {
        auto tech = Technology::fromJson(techJson);
        player->technologies[tech->type] = std::move(tech);
    }
    
    return player;
}

} // namespace game
} // namespace unciv
