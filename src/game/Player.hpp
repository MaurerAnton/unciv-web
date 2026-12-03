#pragma once

#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include <nlohmann/json.hpp>

#include "core/GameConfig.hpp"
#include "game/Unit.hpp"
#include "game/City.hpp"
#include "game/Technology.hpp"
#include "game/Building.hpp"

#include "models/Enums.hpp"

namespace unciv {
namespace game {

struct PlayerStats {
    int score = 0;
    int cities = 0;
    int population = 0;
    int landTiles = 0;
    int militaryStrength = 0;
    int wonders = 0;
    int policies = 0;
    int technologies = 0;
    int gold = 0;
    int goldPerTurn = 0;
    int science = 0;
    int sciencePerTurn = 0;
    int culture = 0;
    int culturePerTurn = 0;
    int faith = 0;
    int faithPerTurn = 0;
    int tourism = 0;
    int tourismPerTurn = 0;
    int happiness = 0;
    int goldenAgeTurns = 0;
};

class Player {
public:
    Player(int id, const std::string& name, const std::string& civ, PlayerType type);
    
    int id;
    std::string name;
    std::string civilization;
    PlayerType type;
    int team = -1;
    
    // Resources
    int gold = 0;
    int faith = 0;
    int culture = 0;
    int tourism = 0;
    int science = 0;
    int goldPerTurn = 0;
    int sciencePerTurn = 0;
    int tourismPerTurn = 0;
    int culturePerTurn = 0;
    int faithPerTurn = 0;
    int happiness = 0;
    int goldenAgeProgress = 0;
    int goldenAgeThreshold = 1000;
    int goldenAgeTurns = 0;
    
    // Units and Cities
    std::vector<std::unique_ptr<Unit>> units;
    std::vector<std::unique_ptr<City>> cities;
    int nextUnitId = 0;
    int nextCityId = 0;
    
    // Technology
    std::unordered_map<TechnologyType, std::unique_ptr<Technology>> technologies;
    TechnologyType currentResearch = TechnologyType::AGRICULTURE;
    int researchProgress = 0;
    
    // Policies/Civics
    std::vector<std::string> policies;
    std::vector<std::string> ideologies;
    int policyCost = 25;
    
    // Diplomacy
    std::unordered_map<int, int> relations; // playerId -> relation value
    std::vector<int> wars; // playerIds at war with
    std::vector<int> allies; // city-state allies
    
    // Notifications
    std::vector<std::string> notifications;
    
    // Stats
    PlayerStats stats;
    
    // Methods
    void processTurn();
    void updateStats();
    Unit* getUnit(int unitId);
    City* getCity(int cityId);
    City* getCapital() const;
    bool canAfford(int goldCost, int faithCost = 0) const;
    void spendGold(int amount);
    void spendFaith(int amount);
    void addGold(int amount);
    void addFaith(int amount);
    void addCulture(int amount);
    void addNotification(const std::string& message);
    
    // Technology
    bool hasTechnology(TechnologyType tech) const;
    bool canResearch(TechnologyType tech) const;
    void setResearch(TechnologyType tech);
    void addResearchProgress(int amount);
    
    // Policy
    bool canAdoptPolicy(const std::string& policy) const;
    void adoptPolicy(const std::string& policy);
    
    // Unit/City management
    Unit* createUnit(UnitType type, int x, int y);
    City* createCity(const std::string& name, int x, int y);
    void deleteUnit(int unitId);
    void deleteCity(int cityId);
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<Player> fromJson(const nlohmann::json& j);
};

} // namespace game
} // namespace unciv
