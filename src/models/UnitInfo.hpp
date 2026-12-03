#pragma once

#include <string>
#include <vector>
#include <memory>
#include <nlohmann/json.hpp>

#include "models/ICivilopedia.hpp"

namespace unciv {

// UnitInfo - matches original project's Unit class
class UnitInfo : public ICivilopedia {
public:
    UnitInfo() = default;
    UnitInfo(const std::string& type, int owner, int x, int y);
    
    std::string type;
    int id = -1;
    int owner = -1;
    int x = 0, y = 0;
    int health = 100;
    int maxHealth = 100;
    int level = 1;
    int experience = 0;
    int movesLeft = 2;
    int maxMoves = 2;
    bool canAttack = true;
    bool canMove = true;
    bool fortified = false;
    bool embarked = false;
    std::vector<std::string> promotions;
    int buildCharges = 0;
    int spreadCharges = 0;
    
    // ICivilopedia interface
    std::string getCivilopediaText() const override;
    std::string getDescription() const override;
    std::string getName() const override;
    std::string getType() const override;
    int getEra() const override;
    bool isWonder() const override;
    nlohmann::json toJson() const override;
    
    // Serialization
    static std::unique_ptr<UnitInfo> fromJson(const nlohmann::json& j);
};

} // namespace unciv