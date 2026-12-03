#include "models/UnitInfo.hpp"

namespace unciv {

UnitInfo::UnitInfo(const std::string& type, int owner, int x, int y)
    : type(type), owner(owner), x(x), y(y) {}

std::string UnitInfo::getCivilopediaText() const {
    return "Unit: " + type;
}

std::string UnitInfo::getDescription() const {
    return type;
}

std::string UnitInfo::getName() const {
    return type;
}

std::string UnitInfo::getType() const {
    return type;
}

int UnitInfo::getEra() const {
    return 0;
}

bool UnitInfo::isWonder() const {
    return false;
}

nlohmann::json UnitInfo::toJson() const {
    nlohmann::json j;
    j["type"] = type;
    j["id"] = id;
    j["owner"] = owner;
    j["x"] = x;
    j["y"] = y;
    j["health"] = health;
    j["maxHealth"] = maxHealth;
    j["level"] = level;
    j["experience"] = experience;
    j["movesLeft"] = movesLeft;
    j["maxMoves"] = maxMoves;
    j["canAttack"] = canAttack;
    j["canMove"] = canMove;
    j["fortified"] = fortified;
    j["embarked"] = embarked;
    j["promotions"] = promotions;
    j["buildCharges"] = buildCharges;
    j["spreadCharges"] = spreadCharges;
    return j;
}

std::unique_ptr<UnitInfo> UnitInfo::fromJson(const nlohmann::json& j) {
    auto unit = std::make_unique<UnitInfo>(j["type"], j["owner"], j["x"], j["y"]);
    unit->id = j["id"];
    unit->health = j["health"];
    unit->maxHealth = j["maxHealth"];
    unit->level = j["level"];
    unit->experience = j["experience"];
    unit->movesLeft = j["movesLeft"];
    unit->maxMoves = j["maxMoves"];
    unit->canAttack = j["canAttack"];
    unit->canMove = j["canMove"];
    unit->fortified = j["fortified"];
    unit->embarked = j["embarked"];
    unit->promotions = j["promotions"].get<std::vector<std::string>>();
    unit->buildCharges = j["buildCharges"];
    unit->spreadCharges = j["spreadCharges"];
    return unit;
}

} // namespace unciv