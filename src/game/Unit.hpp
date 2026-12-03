#pragma once

#include <string>
#include <vector>
#include <memory>
#include <nlohmann/json.hpp>

#include "core/GameConfig.hpp"

#include "models/Enums.hpp"

namespace unciv {
namespace game {

struct UnitStats {
    int movement = 2;
    int combatStrength = 0;
    int rangedCombatStrength = 0;
    int range = 0;
    int sight = 2;
    int cost = 0;
    int faithCost = 0;
    int strategicResource = -1;
    int strategicResourceQuantity = 0;
    int buildCharges = 0;
    int spreadCharges = 0;
    int digCharges = 0;
    std::vector<std::string> promotions;
    std::vector<std::string> abilities;
};

class Unit {
public:
    Unit(int id, UnitType type, int owner, int x, int y);
    
    int id;
    UnitType type;
    int owner;
    int x, y;
    
    // Status
    int health = 100;
    int maxHealth = 100;
    int level = 1;
    int experience = 0;
    int experienceNeeded = 10;
    int movesLeft = 0;
    int maxMoves = 2;
    
    // Combat
    bool canAttack = true;
    bool canMove = true;
    bool fortified = false;
    bool embarked = false;
    bool sleeping = false;
    bool alert = false;
    
    // Promotions/abilities
    std::vector<std::string> promotions;
    
    // Civilian
    int buildCharges = 0;
    int spreadCharges = 0;
    int digCharges = 0;
    
    // Get stats from type
    UnitStats getStats() const;
    UnitDomain getDomain() const;
    UnitCombatClass getCombatClass() const;
    std::string getName() const;
    std::string getDescription() const;
    
    // Actions
    bool canMoveTo(const class Map* map, int targetX, int targetY) const;
    bool canAttackAt(const class Map* map, int targetX, int targetY) const;
    void heal(int amount);
    void takeDamage(int damage);
    void gainExperience(int xp);
    void levelUp();
    void resetMoves();
    void setMoves(int moves);
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<Unit> fromJson(const nlohmann::json& j);
};

} // namespace game
} // namespace unciv
