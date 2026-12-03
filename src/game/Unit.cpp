#include "game/Unit.hpp"
#include "game/Map.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>

namespace unciv {
namespace game {

Unit::Unit(int id, UnitType type, int owner, int x, int y)
    : id(id), type(type), owner(owner), x(x), y(y) {
    UnitStats stats = getStats();
    maxMoves = stats.movement;
    movesLeft = maxMoves;
    maxHealth = 100;
    health = 100;
}

UnitStats Unit::getStats() const {
    UnitStats stats;
    
    switch (type) {
        // Civilian
        case UnitType::SETTLER:
            stats.movement = 2; stats.cost = 80; stats.combatStrength = 0;
            stats.abilities = {"found_city"};
            break;
        case UnitType::WORKER:
            stats.movement = 2; stats.cost = 60; stats.combatStrength = 0;
            stats.buildCharges = 3; stats.abilities = {"build_improvements"};
            break;
        case UnitType::WORK_BOAT:
            stats.movement = 2; stats.cost = 40; stats.combatStrength = 0;
            stats.buildCharges = 1; stats.abilities = {"build_fishing_boats"};
            break;
        case UnitType::GREAT_GENERAL:
            stats.movement = 2; stats.cost = 0; stats.combatStrength = 0;
            stats.abilities = {"combat_bonus", "citadel"};
            break;
        case UnitType::GREAT_ADMIRAL:
            stats.movement = 4; stats.cost = 0; stats.combatStrength = 0;
            stats.abilities = {"naval_combat_bonus"};
            break;
        case UnitType::GREAT_SCIENTIST:
            stats.movement = 2; stats.cost = 0; stats.combatStrength = 0;
            stats.abilities = {"boost_science", "academy"};
            break;
        case UnitType::GREAT_ENGINEER:
            stats.movement = 2; stats.cost = 0; stats.combatStrength = 0;
            stats.abilities = {"boost_production", "manufactory"};
            break;
        case UnitType::GREAT_MERCHANT:
            stats.movement = 2; stats.cost = 0; stats.combatStrength = 0;
            stats.abilities = {"trade_mission", "customs_house"};
            break;
        case UnitType::GREAT_ARTIST:
            stats.movement = 2; stats.cost = 0; stats.combatStrength = 0;
            stats.abilities = {"great_work", "landmark"};
            break;
        case UnitType::GREAT_PROPHET:
            stats.movement = 2; stats.cost = 0; stats.combatStrength = 0;
            stats.spreadCharges = 4; stats.abilities = {"found_religion", "spread_religion"};
            break;
        case UnitType::GREAT_MUSICIAN:
            stats.movement = 2; stats.cost = 0; stats.combatStrength = 0;
            stats.abilities = {"great_work", "concert_tour"};
            break;
        case UnitType::GREAT_WRITER:
            stats.movement = 2; stats.cost = 0; stats.combatStrength = 0;
            stats.abilities = {"great_work", "political_treatise"};
            break;
        case UnitType::MISSIONARY:
            stats.movement = 2; stats.cost = 0; stats.combatStrength = 0;
            stats.spreadCharges = 2; stats.abilities = {"spread_religion"};
            break;
        case UnitType::INQUISITOR:
            stats.movement = 2; stats.cost = 0; stats.combatStrength = 0;
            stats.abilities = {"remove_heresy"};
            break;
        case UnitType::ARCHAEOLOGIST:
            stats.movement = 2; stats.cost = 200; stats.combatStrength = 0;
            stats.digCharges = 3; stats.abilities = {"excavate"};
            break;
        case UnitType::CARAVAN:
            stats.movement = 2; stats.cost = 80; stats.combatStrength = 0;
            stats.abilities = {"trade_route"};
            break;
        case UnitType::CARGO_SHIP:
            stats.movement = 4; stats.cost = 120; stats.combatStrength = 0;
            stats.abilities = {"trade_route_sea"};
            break;
            
        // Military - Ancient
        case UnitType::WARRIOR:
            stats.movement = 2; stats.combatStrength = 6; stats.cost = 40;
            break;
        case UnitType::SPEARMAN:
            stats.movement = 2; stats.combatStrength = 7; stats.cost = 50;
            stats.abilities = {"anti_mounted"};
            break;
        case UnitType::ARCHER:
            stats.movement = 2; stats.rangedCombatStrength = 7; stats.range = 2; stats.cost = 50;
            break;
        case UnitType::SCOUT:
            stats.movement = 2; stats.combatStrength = 0; stats.cost = 30;
            stats.sight = 3; stats.abilities = {"ignore_terrain_cost"};
            break;
        case UnitType::CHARIOT_ARCHER:
            stats.movement = 3; stats.rangedCombatStrength = 7; stats.range = 2; stats.cost = 60;
            stats.abilities = {"no_terrain_penalty"};
            break;
        case UnitType::HOPLITE:
            stats.movement = 2; stats.combatStrength = 8; stats.cost = 50;
            stats.abilities = {"anti_mounted"};
            break;
        case UnitType::IMMORTAL:
            stats.movement = 2; stats.combatStrength = 7; stats.cost = 50;
            stats.abilities = {"heals_faster"};
            break;
        case UnitType::LEGION:
            stats.movement = 2; stats.combatStrength = 9; stats.cost = 55;
            stats.buildCharges = 1; stats.abilities = {"build_roads", "build_fort"};
            break;
        case UnitType::COMPOSITE_BOWMAN:
            stats.movement = 2; stats.rangedCombatStrength = 11; stats.range = 2; stats.cost = 80;
            break;
        case UnitType::PICTISH_WARRIOR:
            stats.movement = 2; stats.combatStrength = 6; stats.cost = 40;
            stats.abilities = {"faith_from_kills"};
            break;
        case UnitType::MAORI_WARRIOR:
            stats.movement = 2; stats.combatStrength = 6; stats.cost = 40;
            stats.abilities = {"ignores_terrain_cost", "combat_bonus_near_capital"};
            break;
            
        // Classical
        case UnitType::SWORDSMAN:
            stats.movement = 2; stats.combatStrength = 11; stats.cost = 80;
            stats.strategicResource = 0; // Iron
            break;
        case UnitType::CATAPULT:
            stats.movement = 2; stats.rangedCombatStrength = 14; stats.range = 2; stats.cost = 80;
            stats.abilities = {"must_set_up", "city_bonus"};
            break;
        case UnitType::HORSEMAN:
            stats.movement = 4; stats.combatStrength = 12; stats.cost = 80;
            stats.strategicResource = 0; // Horses
            stats.abilities = {"withdraw_before_melee"};
            break;
        case UnitType::COMPANION_CAVALRY:
            stats.movement = 5; stats.combatStrength = 14; stats.cost = 85;
            stats.strategicResource = 0; // Horses
            stats.abilities = {"great_generals_faster"};
            break;
        case UnitType::BALLISTA:
            stats.movement = 2; stats.rangedCombatStrength = 14; stats.range = 2; stats.cost = 80;
            stats.abilities = {"must_set_up", "city_bonus", "no_terrain_penalty"};
            break;
        case UnitType::AFRICAN_FOREST_ELEPHANT:
            stats.movement = 2; stats.combatStrength = 14; stats.cost = 85;
            stats.abilities = {"terror", "city_bonus"};
            break;
        case UnitType::CATAPHRACT:
            stats.movement = 3; stats.combatStrength = 15; stats.cost = 90;
            stats.strategicResource = 0; // Horses
            stats.abilities = {"anti_mounted"};
            break;
            
        // Medieval
        case UnitType::LONGSWORDSMAN:
            stats.movement = 2; stats.combatStrength = 15; stats.cost = 120;
            stats.strategicResource = 0; // Iron
            break;
        case UnitType::CROSSBOWMAN:
            stats.movement = 2; stats.rangedCombatStrength = 16; stats.range = 2; stats.cost = 120;
            break;
        case UnitType::PIKEMAN:
            stats.movement = 2; stats.combatStrength = 16; stats.cost = 120;
            stats.abilities = {"anti_mounted"};
            break;
        case UnitType::KNIGHT:
            stats.movement = 3; stats.combatStrength = 18; stats.cost = 140;
            stats.strategicResource = 0; // Horses
            break;
        case UnitType::TREBUCHET:
            stats.movement = 2; stats.rangedCombatStrength = 20; stats.range = 2; stats.cost = 140;
            stats.abilities = {"must_set_up", "city_bonus"};
            break;
        case UnitType::GALLEASS:
            stats.movement = 3; stats.combatStrength = 14; stats.rangedCombatStrength = 12; stats.range = 2; stats.cost = 120;
            break;
        case UnitType::MONGOLIAN_KESHIK:
            stats.movement = 4; stats.rangedCombatStrength = 14; stats.range = 2; stats.cost = 120;
            stats.abilities = {"move_after_attack", "generals_faster"};
            break;
        case UnitType::ARABIAN_MAMLUK:
            stats.movement = 3; stats.combatStrength = 18; stats.cost = 140;
            stats.abilities = {"heals_every_turn"};
            break;
            
        // Renaissance
        case UnitType::MUSKETMAN:
            stats.movement = 2; stats.combatStrength = 20; stats.cost = 180;
            break;
        case UnitType::CANNON:
            stats.movement = 2; stats.rangedCombatStrength = 24; stats.range = 2; stats.cost = 200;
            stats.abilities = {"must_set_up", "city_bonus"};
            break;
        case UnitType::LANCER:
            stats.movement = 4; stats.combatStrength = 22; stats.cost = 200;
            stats.strategicResource = 0; // Horses
            break;
        case UnitType::CAVALRY:
            stats.movement = 4; stats.combatStrength = 25; stats.cost = 220;
            stats.strategicResource = 0; // Horses
            break;
        case UnitType::FRIGATE:
            stats.movement = 4; stats.combatStrength = 20; stats.rangedCombatStrength = 24; stats.range = 2; stats.cost = 200;
            break;
        case UnitType::PRIVATEER:
            stats.movement = 4; stats.combatStrength = 18; stats.rangedCombatStrength = 18; stats.range = 2; stats.cost = 200;
            stats.abilities = {"prize_ships", "hidden_nationality"};
            break;
        case UnitType::SHIP_OF_THE_LINE:
            stats.movement = 3; stats.combatStrength = 30; stats.rangedCombatStrength = 28; stats.range = 2; stats.cost = 240;
            break;
            
        // Industrial
        case UnitType::RIFLEMAN:
            stats.movement = 2; stats.combatStrength = 30; stats.cost = 280;
            break;
        case UnitType::ARTILLERY:
            stats.movement = 2; stats.rangedCombatStrength = 36; stats.range = 3; stats.cost = 300;
            stats.abilities = {"must_set_up", "city_bonus", "indirect_fire"};
            break;
        case UnitType::CAVALRY_INDUSTRIAL:
            stats.movement = 4; stats.combatStrength = 34; stats.cost = 320;
            stats.strategicResource = 0; // Horses
            break;
        case UnitType::IRONCLAD:
            stats.movement = 3; stats.combatStrength = 30; stats.rangedCombatStrength = 28; stats.range = 2; stats.cost = 280;
            stats.strategicResource = 1; // Coal
            break;
        case UnitType::BATTLESHIP:
            stats.movement = 3; stats.combatStrength = 40; stats.rangedCombatStrength = 40; stats.range = 2; stats.cost = 350;
            stats.strategicResource = 1; // Coal
            break;
        case UnitType::GREAT_WAR_INFANTRY:
            stats.movement = 2; stats.combatStrength = 40; stats.cost = 350;
            break;
            
        // Modern
        case UnitType::INFANTRY:
            stats.movement = 2; stats.combatStrength = 50; stats.cost = 400;
            break;
        case UnitType::TANK:
            stats.movement = 4; stats.combatStrength = 60; stats.cost = 500;
            stats.strategicResource = 2; // Oil
            break;
        case UnitType::FIGHTER:
            stats.movement = 8; stats.combatStrength = 40; stats.rangedCombatStrength = 45; stats.range = 4; stats.cost = 500;
            stats.abilities = {"air_unit", "intercept", "air_sweep"};
            break;
        case UnitType::BOMBER:
            stats.movement = 10; stats.rangedCombatStrength = 70; stats.range = 6; stats.cost = 550;
            stats.abilities = {"air_unit", "city_bonus"};
            break;
        case UnitType::DESTROYER:
            stats.movement = 5; stats.combatStrength = 50; stats.rangedCombatStrength = 45; stats.range = 2; stats.cost = 500;
            stats.abilities = {"submarine_hunter"};
            break;
        case UnitType::SUBMARINE:
            stats.movement = 3; stats.combatStrength = 40; stats.rangedCombatStrength = 50; stats.range = 2; stats.cost = 500;
            stats.abilities = {"submarine", "invisible"};
            break;
        case UnitType::AIRCRAFT_CARRIER:
            stats.movement = 3; stats.combatStrength = 20; stats.cost = 600;
            stats.abilities = {"carrier", "carries_aircraft"};
            break;
            
        // Atomic
        case UnitType::MECHANIZED_INFANTRY:
            stats.movement = 4; stats.combatStrength = 70; stats.cost = 650;
            stats.strategicResource = 2; // Oil
            break;
        case UnitType::MODERN_ARMOR:
            stats.movement = 5; stats.combatStrength = 80; stats.cost = 750;
            stats.strategicResource = 2; // Oil
            break;
        case UnitType::JET_FIGHTER:
            stats.movement = 10; stats.combatStrength = 70; stats.rangedCombatStrength = 80; stats.range = 8; stats.cost = 700;
            stats.abilities = {"air_unit", "intercept", "air_sweep", "stealth"};
            break;
        case UnitType::STEALTH_BOMBER:
            stats.movement = 12; stats.rangedCombatStrength = 100; stats.range = 10; stats.cost = 800;
            stats.abilities = {"air_unit", "stealth", "city_bonus", "nuclear_capable"};
            break;
        case UnitType::MISSILE_CRUISER:
            stats.movement = 5; stats.combatStrength = 60; stats.rangedCombatStrength = 70; stats.range = 2; stats.cost = 750;
            stats.abilities = {"carries_nuclear", "air_defense"};
            break;
        case UnitType::NUCLEAR_SUBMARINE:
            stats.movement = 4; stats.combatStrength = 50; stats.rangedCombatStrength = 60; stats.range = 2; stats.cost = 750;
            stats.abilities = {"submarine", "invisible", "carries_nuclear"};
            break;
            
        // Information
        case UnitType::XCOM_SQUAD:
            stats.movement = 4; stats.combatStrength = 100; stats.cost = 900;
            stats.abilities = {"paradrop", "no_terrain_penalty"};
            break;
        case UnitType::GIANT_DEATH_ROBOT:
            stats.movement = 3; stats.combatStrength = 150; stats.cost = 1200;
            stats.strategicResource = 3; // Uranium
            stats.abilities = {"melee", "ranged", "air_defense"};
            break;
            
        // Nuclear
        case UnitType::ATOMIC_BOMB:
            stats.movement = 10; stats.combatStrength = 0; stats.rangedCombatStrength = 9999; stats.range = 10; stats.cost = 800;
            stats.abilities = {"nuclear", "one_time_use", "air_unit"};
            break;
        case UnitType::NUCLEAR_MISSILE:
            stats.movement = 12; stats.combatStrength = 0; stats.rangedCombatStrength = 9999; stats.range = 12; stats.cost = 1200;
            stats.abilities = {"nuclear", "one_time_use", "air_unit"};
            break;
    }
    
    return stats;
}

UnitDomain Unit::getDomain() const {
    switch (type) {
        case UnitType::FIGHTER:
        case UnitType::BOMBER:
        case UnitType::JET_FIGHTER:
        case UnitType::STEALTH_BOMBER:
        case UnitType::ATOMIC_BOMB:
        case UnitType::NUCLEAR_MISSILE:
            return UnitDomain::AIR;
        case UnitType::WORK_BOAT:
        case UnitType::GALLEASS:
        case UnitType::FRIGATE:
        case UnitType::PRIVATEER:
        case UnitType::SHIP_OF_THE_LINE:
        case UnitType::IRONCLAD:
        case UnitType::BATTLESHIP:
        case UnitType::DESTROYER:
        case UnitType::SUBMARINE:
        case UnitType::AIRCRAFT_CARRIER:
        case UnitType::MISSILE_CRUISER:
        case UnitType::NUCLEAR_SUBMARINE:
        case UnitType::CARGO_SHIP:
            return UnitDomain::SEA;
        default:
            return UnitDomain::LAND;
    }
}

UnitCombatClass Unit::getCombatClass() const {
    UnitStats stats = getStats();
    
    if (stats.combatStrength == 0 && stats.rangedCombatStrength == 0) {
        return UnitCombatClass::CIVILIAN;
    }
    
    switch (getDomain()) {
        case UnitDomain::AIR:
            return UnitCombatClass::AIR;
        case UnitDomain::SEA:
            return stats.rangedCombatStrength > 0 ? UnitCombatClass::NAVAL_RANGED : UnitCombatClass::NAVAL_MELEE;
        case UnitDomain::LAND:
            if (stats.rangedCombatStrength > 0) {
                if (std::any_of(stats.abilities.begin(), stats.abilities.end(),
                    [](const std::string& a) { return a == "must_set_up" || a == "indirect_fire"; }))
                    return UnitCombatClass::SIEGE;
                return UnitCombatClass::RANGED;
            }
            if (std::any_of(stats.abilities.begin(), stats.abilities.end(),
                [](const std::string& a) { return a == "anti_mounted" || a == "withdraw_before_melee"; }))
                return UnitCombatClass::MOUNTED;
            return UnitCombatClass::MELEE;
    }
    return UnitCombatClass::MELEE;
}

std::string Unit::getName() const {
    switch (type) {
        case UnitType::SETTLER: return "Settler";
        case UnitType::WORKER: return "Worker";
        case UnitType::WORK_BOAT: return "Work Boat";
        case UnitType::GREAT_GENERAL: return "Great General";
        case UnitType::GREAT_ADMIRAL: return "Great Admiral";
        case UnitType::GREAT_SCIENTIST: return "Great Scientist";
        case UnitType::GREAT_ENGINEER: return "Great Engineer";
        case UnitType::GREAT_MERCHANT: return "Great Merchant";
        case UnitType::GREAT_ARTIST: return "Great Artist";
        case UnitType::GREAT_PROPHET: return "Great Prophet";
        case UnitType::GREAT_MUSICIAN: return "Great Musician";
        case UnitType::GREAT_WRITER: return "Great Writer";
        case UnitType::MISSIONARY: return "Missionary";
        case UnitType::INQUISITOR: return "Inquisitor";
        case UnitType::ARCHAEOLOGIST: return "Archaeologist";
        case UnitType::CARAVAN: return "Caravan";
        case UnitType::CARGO_SHIP: return "Cargo Ship";
        case UnitType::WARRIOR: return "Warrior";
        case UnitType::SPEARMAN: return "Spearman";
        case UnitType::ARCHER: return "Archer";
        case UnitType::SCOUT: return "Scout";
        case UnitType::CHARIOT_ARCHER: return "Chariot Archer";
        case UnitType::HOPLITE: return "Hoplite";
        case UnitType::IMMORTAL: return "Immortal";
        case UnitType::LEGION: return "Legion";
        case UnitType::COMPOSITE_BOWMAN: return "Composite Bowman";
        case UnitType::PICTISH_WARRIOR: return "Pictish Warrior";
        case UnitType::MAORI_WARRIOR: return "Maori Warrior";
        case UnitType::SWORDSMAN: return "Swordsman";
        case UnitType::CATAPULT: return "Catapult";
        case UnitType::HORSEMAN: return "Horseman";
        case UnitType::COMPANION_CAVALRY: return "Companion Cavalry";
        case UnitType::BALLISTA: return "Ballista";
        case UnitType::AFRICAN_FOREST_ELEPHANT: return "African Forest Elephant";
        case UnitType::CATAPHRACT: return "Cataphract";
        case UnitType::LONGSWORDSMAN: return "Longswordsman";
        // 4267d5b1b: upstream added the crossbowman here, a medieval archer of 13
        // strength (18 at range) who comes with Machinery. The port's Units.json
        // - the original game's own data, where he is a little weaker and is
        // outmoded by gunpowder - already lists him, so nothing was to add.
        case UnitType::CROSSBOWMAN: return "Crossbowman";
        case UnitType::PIKEMAN: return "Pikeman";
        case UnitType::KNIGHT: return "Knight";
        case UnitType::TREBUCHET: return "Trebuchet";
        case UnitType::GALLEASS: return "Galleass";
        case UnitType::MONGOLIAN_KESHIK: return "Keshik";
        case UnitType::ARABIAN_MAMLUK: return "Mamluk";
        case UnitType::MUSKETMAN: return "Musketman";
        case UnitType::CANNON: return "Cannon";
        case UnitType::LANCER: return "Lancer";
        case UnitType::CAVALRY: return "Cavalry";
        case UnitType::FRIGATE: return "Frigate";
        case UnitType::PRIVATEER: return "Privateer";
        case UnitType::SHIP_OF_THE_LINE: return "Ship of the Line";
        case UnitType::RIFLEMAN: return "Rifleman";
        case UnitType::ARTILLERY: return "Artillery";
        case UnitType::CAVALRY_INDUSTRIAL: return "Cavalry";
        case UnitType::IRONCLAD: return "Ironclad";
        case UnitType::BATTLESHIP: return "Battleship";
        case UnitType::GREAT_WAR_INFANTRY: return "Great War Infantry";
        case UnitType::INFANTRY: return "Infantry";
        case UnitType::TANK: return "Tank";
        case UnitType::FIGHTER: return "Fighter";
        case UnitType::BOMBER: return "Bomber";
        case UnitType::DESTROYER: return "Destroyer";
        case UnitType::SUBMARINE: return "Submarine";
        case UnitType::AIRCRAFT_CARRIER: return "Aircraft Carrier";
        case UnitType::MECHANIZED_INFANTRY: return "Mechanized Infantry";
        case UnitType::MODERN_ARMOR: return "Modern Armor";
        case UnitType::JET_FIGHTER: return "Jet Fighter";
        case UnitType::STEALTH_BOMBER: return "Stealth Bomber";
        case UnitType::MISSILE_CRUISER: return "Missile Cruiser";
        case UnitType::NUCLEAR_SUBMARINE: return "Nuclear Submarine";
        case UnitType::XCOM_SQUAD: return "XCOM Squad";
        case UnitType::GIANT_DEATH_ROBOT: return "Giant Death Robot";
        case UnitType::ATOMIC_BOMB: return "Atomic Bomb";
        case UnitType::NUCLEAR_MISSILE: return "Nuclear Missile";
    }
    return "Unknown";
}

std::string Unit::getDescription() const {
    // Simplified - could be expanded
    return getName();
}

bool Unit::canMoveTo(const Map* map, int targetX, int targetY) const {
    if (!map) return false;
    const Tile* tile = map->getTile(targetX, targetY);
    if (!tile) return false;
    
    if (getDomain() == UnitDomain::AIR) return true; // Air units can move anywhere
    if (getDomain() == UnitDomain::SEA) return tile->isWater(); // Sea units only on water
    return tile->isPassable() && !tile->isWater(); // Land units on land
}

bool Unit::canAttackAt(const Map* map, int targetX, int targetY) const {
    if (!map) return false;
    const Tile* tile = map->getTile(targetX, targetY);
    if (!tile) return false;
    
    UnitStats stats = getStats();
    if (stats.rangedCombatStrength > 0) {
        // Ranged attack
        int dist = Map::hexDistance(x, y, targetX, targetY);
        return dist <= stats.range && dist > 0;
    }
    
    // Melee attack - must be adjacent
    return Map::hexDistance(x, y, targetX, targetY) == 1;
}

void Unit::heal(int amount) {
    health = std::min(maxHealth, health + amount);
}

void Unit::takeDamage(int damage) {
    health = std::max(0, health - damage);
}

void Unit::gainExperience(int xp) {
    experience += xp;
    while (experience >= experienceNeeded) {
        levelUp();
    }
}

void Unit::levelUp() {
    experience -= experienceNeeded;
    level++;
    experienceNeeded = level * 10;
    maxHealth += 10;
    health = maxHealth;
    // Could add promotion selection here
}

void Unit::resetMoves() {
    movesLeft = maxMoves;
}

void Unit::setMoves(int moves) {
    movesLeft = moves;
}

nlohmann::json Unit::toJson() const {
    nlohmann::json j;
    j["id"] = id;
    j["type"] = static_cast<int>(type);
    j["owner"] = owner;
    j["x"] = x;
    j["y"] = y;
    j["health"] = health;
    j["maxHealth"] = maxHealth;
    j["level"] = level;
    j["experience"] = experience;
    j["experienceNeeded"] = experienceNeeded;
    j["movesLeft"] = movesLeft;
    j["maxMoves"] = maxMoves;
    j["canAttack"] = canAttack;
    j["canMove"] = canMove;
    j["fortified"] = fortified;
    j["embarked"] = embarked;
    j["sleeping"] = sleeping;
    j["alert"] = alert;
    j["promotions"] = promotions;
    j["buildCharges"] = buildCharges;
    j["spreadCharges"] = spreadCharges;
    j["digCharges"] = digCharges;
    return j;
}

std::unique_ptr<Unit> Unit::fromJson(const nlohmann::json& j) {
    auto unit = std::make_unique<Unit>(
        j["id"], 
        static_cast<UnitType>(j["type"]), 
        j["owner"], 
        j["x"], 
        j["y"]
    );
    unit->health = j["health"];
    unit->maxHealth = j["maxHealth"];
    unit->level = j["level"];
    unit->experience = j["experience"];
    unit->experienceNeeded = j["experienceNeeded"];
    unit->movesLeft = j["movesLeft"];
    unit->maxMoves = j["maxMoves"];
    unit->canAttack = j["canAttack"];
    unit->canMove = j["canMove"];
    unit->fortified = j["fortified"];
    unit->embarked = j["embarked"];
    unit->sleeping = j["sleeping"];
    unit->alert = j["alert"];
    unit->promotions = j["promotions"].get<std::vector<std::string>>();
    unit->buildCharges = j["buildCharges"];
    unit->spreadCharges = j["spreadCharges"];
    unit->digCharges = j["digCharges"];
    return unit;
}

} // namespace game
} // namespace unciv
