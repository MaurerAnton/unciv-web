#include "game/Building.hpp"
#include <nlohmann/json.hpp>

namespace unciv {
namespace game {

Building::Building(BuildingType type) : type(type) {}

BuildingStats Building::getStats() const {
    return getBuildingStats(type);
}

BuildingStats getBuildingStats(BuildingType type) {
    BuildingStats stats;
    
    switch (type) {
        // Ancient
        case BuildingType::MONUMENT:
            stats = {"Monument", 40, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, "", {"Writing"}, {}, false, false, false, {}, "Provides +2 Culture.", 0};
            break;
        case BuildingType::GRANARY:
            stats = {"Granary", 60, 0, 1, 0, 2, 0, 0, 0, 0, 0, 0, "", {"Pottery"}, {}, false, false, false, {}, "Provides +2 Food. Stores 15% of Food after growth.", 0};
            break;
        case BuildingType::WATER_MILL:
            stats = {"Water Mill", 100, 0, 2, 2, 0, 0, 0, 0, 0, 0, 0, "", {"Construction"}, {"City must be adjacent to River"}, false, false, false, {}, "Provides +2 Production. Requires River.", 0};
            break;
        case BuildingType::SHRINE:
            stats = {"Shrine", 60, 0, 1, 0, 0, 0, 0, 0, 2, 0, 0, "", {"Pottery"}, {}, false, false, false, {}, "Provides +2 Faith.", 0};
            break;
        case BuildingType::TEMPLE:
            stats = {"Temple", 150, 0, 2, 0, 0, 0, 0, 0, 3, 1, 0, "", {"Calendar"}, {"Shrine"}, false, false, false, {}, "Provides +3 Faith and +1 Happiness.", 0};
            break;
        case BuildingType::BARRACKS:
            stats = {"Barracks", 75, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, "", {"Bronze Working"}, {}, false, false, false, {"unit_xp_15"}, "Provides +15 XP to new units.", 0};
            break;
        case BuildingType::WALLS:
            stats = {"Walls", 100, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, "", {"Masonry"}, {}, false, false, false, {"city_defense"}, "Increases City Defense Strength.", 0};
            break;
        case BuildingType::LIBRARY:
            stats = {"Library", 85, 0, 1, 0, 0, 0, 2, 0, 0, 0, 1, "Scientist", {"Writing"}, {}, false, false, false, {}, "Provides +2 Science. 1 Scientist slot.", 0};
            break;
        case BuildingType::MARKET:
            stats = {"Market", 120, 0, 2, 0, 0, 3, 0, 0, 0, 0, 1, "Merchant", {"Currency"}, {}, false, false, false, {}, "Provides +3 Gold. 1 Merchant slot.", 0};
            break;
        case BuildingType::COURTHOUSE:
            stats = {"Courthouse", 150, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, "", {"Mathematics"}, {}, false, false, false, {"no_occupation_unhappiness"}, "Removes Unhappiness from occupation. Only in captured cities.", 1};
            break;
        case BuildingType::STONE_WORKS:
            stats = {"Stone Works", 100, 0, 2, 2, 0, 0, 0, 0, 0, 0, 0, "", {"Construction"}, {"City must have Stone or Marble"}, false, false, false, {}, "Provides +2 Production. Requires Stone or Marble.", 0};
            break;
        case BuildingType::CIRCUS:
            stats = {"Circus", 100, 0, 2, 0, 0, 0, 0, 0, 0, 2, 0, "", {"Animal Husbandry"}, {"City must have Horses or Ivory"}, false, false, false, {}, "Provides +2 Happiness. Requires Horses or Ivory.", 0};
            break;
            
        // Classical Wonders
        case BuildingType::STONEHENGE:
            stats = {"Stonehenge", 185, 0, 0, 0, 0, 0, 0, 4, 6, 0, 0, "", {"Calendar"}, {}, true, false, false, {"faith_pantheon"}, "Provides +4 Culture, +6 Faith. Free Pantheon.", 0};
            break;
        case BuildingType::ORACLE:
            stats = {"Oracle", 185, 0, 0, 0, 0, 0, 2, 0, 2, 0, 0, "", {"Philosophy"}, {}, true, false, false, {"free_social_policy"}, "Provides +2 Science, +2 Faith. Free Social Policy.", 0};
            break;
        case BuildingType::GREAT_LIBRARY:
            stats = {"Great Library", 185, 0, 2, 0, 0, 0, 3, 2, 0, 0, 2, "Scientist", {"Writing"}, {}, true, false, false, {"free_tech"}, "Provides +3 Science, +2 Culture. 2 Scientist slots. Free Technology.", 0};
            break;
        case BuildingType::GREAT_LIGHTHOUSE:
            stats = {"Great Lighthouse", 185, 0, 1, 0, 0, 2, 0, 0, 0, 0, 1, "Merchant", {"Optics"}, {"City must be coastal"}, true, false, false, {"naval_movement_1"}, "Provides +2 Gold. +1 Movement for naval units. 1 Merchant slot.", 0};
            break;
        case BuildingType::COLOSSUS:
            stats = {"Colossus", 185, 0, 2, 0, 0, 5, 0, 0, 0, 0, 1, "Merchant", {"Currency"}, {"City must be coastal"}, true, false, false, {}, "Provides +5 Gold. 1 Merchant slot.", 0};
            break;
        case BuildingType::TEMPLE_OF_ARTEMIS:
            stats = {"Temple of Artemis", 185, 0, 1, 0, 2, 0, 0, 0, 0, 0, 0, "", {"Calendar"}, {}, true, false, false, {"growth_10_percent"}, "Provides +2 Food. +10% Growth in all cities.", 0};
            break;
        case BuildingType::HANGING_GARDENS:
            stats = {"Hanging Gardens", 185, 0, 1, 0, 3, 0, 0, 0, 0, 0, 0, "", {"Mathematics"}, {}, true, false, false, {"growth_15_percent"}, "Provides +3 Food. +15% Growth in all cities.", 0};
            break;
        case BuildingType::STATUE_OF_ZEUS:
            stats = {"Statue of Zeus", 185, 0, 2, 0, 0, 0, 0, 2, 0, 0, 0, "", {"Bronze Working"}, {}, true, false, false, {"unit_combat_bonus_15"}, "Provides +2 Culture. +15% Combat vs Mounted.", 0};
            break;
        case BuildingType::MAUSOLEUM_OF_HALICARNASSUS:
            stats = {"Mausoleum of Halicarnassus", 185, 0, 0, 0, 0, 2, 0, 2, 0, 0, 1, "Engineer", {"Masonry"}, {}, true, false, false, {"great_person_improvement_duration"}, "Provides +2 Gold, +2 Culture. 1 Engineer slot. Great Person improvements last longer.", 0};
            break;
        case BuildingType::PETRA:
            stats = {"Petra", 185, 0, 1, 0, 0, 2, 0, 0, 0, 0, 1, "Engineer", {"Currency"}, {"City must be on Desert"}, true, false, false, {"desert_yield_bonus"}, "Provides +2 Gold. Desert tiles yield +1 Food, +1 Production. 1 Engineer slot.", 0};
            break;
        case BuildingType::PYRAMIDS:
            stats = {"Pyramids", 185, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, "Engineer", {"Masonry"}, {}, true, false, false, {"free_worker", "improvement_speed_25"}, "Free Worker. Workers work 25% faster. 1 Engineer slot.", 0};
            break;
            
        // Classical
        case BuildingType::AQUEDUCT:
            stats = {"Aqueduct", 150, 0, 2, 0, 2, 0, 0, 0, 0, 0, 0, "", {"Engineering"}, {}, false, false, false, {}, "Provides +2 Food. 40% of Food kept after growth.", 1};
            break;
        case BuildingType::WORKSHOP:
            stats = {"Workshop", 150, 0, 3, 3, 0, 0, 0, 0, 0, 0, 0, "", {"Construction", "Mathematics"}, {}, false, false, false, {}, "Provides +3 Production. +1 Production from each Mine/Quarry.", 1};
            break;
        case BuildingType::AMPHITHEATER:
            stats = {"Amphitheater", 150, 0, 2, 0, 0, 0, 0, 3, 0, 0, 1, "Writer", {"Drama"}, {}, false, false, false, {}, "Provides +3 Culture. 1 Writer slot.", 1};
            break;
            
        // Medieval
        case BuildingType::UNIVERSITY:
            stats = {"University", 250, 0, 4, 0, 0, 0, 5, 0, 0, 0, 2, "Scientist", {"Education"}, {"Library"}, false, false, false, {"jungle_science_2"}, "Provides +5 Science. +2 Science from Jungle. 2 Scientist slots.", 2};
            break;
        case BuildingType::CASTLE:
            stats = {"Castle", 250, 0, 4, 0, 0, 0, 0, 0, 0, 3, 0, "", {"Chivalry"}, {"Walls"}, false, false, false, {"city_defense", "xp_15"}, "Increases City Defense. +15 XP to new units.", 2};
            break;
        case BuildingType::MONASTERY:
            stats = {"Monastery", 150, 0, 2, 0, 0, 0, 0, 0, 4, 1, 0, "", {"Theology"}, {"Temple"}, false, false, false, {}, "Provides +4 Faith, +1 Happiness.", 2};
            break;
        case BuildingType::GARDEN:
            stats = {"Garden", 150, 0, 2, 0, 0, 0, 2, 0, 0, 0, 1, "Scientist", {"Education"}, {"City must be adjacent to River/Lake"}, false, false, false, {}, "Provides +2 Science. 1 Scientist slot. Requires River/Lake.", 2};
            break;
            
        // Renaissance
        case BuildingType::BANK:
            stats = {"Bank", 300, 0, 4, 0, 0, 6, 0, 0, 0, 0, 1, "Merchant", {"Banking"}, {"Market"}, false, false, false, {"gold_25_percent"}, "Provides +6 Gold. +25% Gold in this city. 1 Merchant slot.", 3};
            break;
        case BuildingType::OBSERVATORY:
            stats = {"Observatory", 250, 0, 3, 0, 0, 0, 5, 0, 0, 0, 1, "Scientist", {"Physics"}, {"University"}, false, false, false, {}, "Provides +5 Science. 1 Scientist slot. Requires City adjacent to Mountain.", 3};
            break;
            
        // Industrial
        case BuildingType::FACTORY:
            stats = {"Factory", 400, 0, 5, 5, 0, 0, 0, 0, 0, 0, 1, "Engineer", {"Industrialization"}, {"Workshop"}, false, false, false, {"production_25_percent", "coal_plant"}, "Provides +5 Production. +25% Production. Allows Coal Plant.", 4};
            break;
        case BuildingType::HOSPITAL:
            stats = {"Hospital", 400, 0, 4, 0, 3, 0, 0, 0, 0, 0, 0, "", {"Biology"}, {}, false, false, false, {"food_kept_50"}, "Provides +3 Food. 50% Food kept after growth.", 4};
            break;
        case BuildingType::HYDRO_PLANT:
            stats = {"Hydro Plant", 400, 0, 3, 5, 0, 0, 0, 0, 0, 0, 0, "", {"Electricity"}, {"Factory", "City must be adjacent to River"}, false, false, false, {}, "Provides +5 Production. Requires River. No Coal needed.", 4};
            break;
        case BuildingType::NUCLEAR_PLANT:
            stats = {"Nuclear Plant", 500, 0, 4, 7, 0, 0, 0, 0, 0, 0, 0, "", {"Nuclear Fission"}, {"Factory"}, false, false, false, {}, "Provides +7 Production. Requires Uranium.", 4};
            break;
            
        // Modern
        case BuildingType::BROADCAST_CENTER:
            stats = {"Broadcast Center", 500, 0, 5, 0, 0, 0, 0, 6, 0, 0, 1, "Musician", {"Mass Media"}, {"Opera House"}, false, false, false, {}, "Provides +6 Culture. 1 Musician slot.", 5};
            break;
        case BuildingType::MILITARY_BASE:
            stats = {"Military Base", 500, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, "", {"Mobile Tactics"}, {"Armory"}, false, false, false, {"xp_15", "air_unit_capacity"}, "Provides +15 XP to new units. +2 Air unit capacity.", 5};
            break;
            
        // Atomic
        case BuildingType::SPACESHIP_FACTORY:
            stats = {"Spaceship Factory", 800, 0, 6, 10, 0, 0, 0, 0, 0, 0, 0, "", {"Nanotechnology", "Robotics"}, {"Factory"}, false, false, false, {"spaceship_parts"}, "Allows construction of Spaceship parts.", 6};
            break;
            
        // Information
        case BuildingType::HUBBLE_TELESCOPE:
            stats = {"Hubble Telescope", 1000, 0, 6, 0, 0, 0, 10, 0, 0, 0, 0, "", {"Satellites", "Particle Physics"}, {}, true, false, false, {"spaceship_parts_2", "free_tech_2"}, "Provides +10 Science. +2 Free Techs. Speeds Spaceship parts.", 7};
            break;
            
        // Projects
        case BuildingType::MANHATTAN_PROJECT:
            stats = {"Manhattan Project", 600, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "", {"Nuclear Fission"}, {}, false, false, true, {"allows_nuclear_weapons"}, "Allows building Nuclear Weapons. All players can build them.", 5};
            break;
        case BuildingType::APOLLO_PROGRAM:
            stats = {"Apollo Program", 800, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "", {"Rocketry", "Satellites"}, {}, false, false, true, {"spaceship_parts_visible"}, "Allows building Spaceship parts. All players can build them.", 5};
            break;
            
        default:
            stats = {"Unknown Building", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "", {}, {}, false, false, false, {}, "", 0};
            break;
    }
    
    return stats;
}

nlohmann::json Building::toJson() const {
    nlohmann::json j;
    j["type"] = static_cast<int>(type);
    j["built"] = built;
    j["cityId"] = cityId;
    return j;
}

std::unique_ptr<Building> Building::fromJson(const nlohmann::json& j) {
    auto building = std::make_unique<Building>(static_cast<BuildingType>(j["type"]));
    building->built = j["built"];
    building->cityId = j["cityId"];
    return building;
}

} // namespace game
} // namespace unciv
