#include "game/Technology.hpp"
#include <nlohmann/json.hpp>

namespace unciv {
namespace game {

Technology::Technology(TechnologyType type) : type(type) {}

TechnologyStats Technology::getStats() const {
    TechnologyStats stats;
    
    switch (type) {
        // Ancient
        case TechnologyType::AGRICULTURE:
            stats = {"Agriculture", 20, 0, {}, {"Worker"}, {"Farm", "Granary"}, {}, {}, "Reveals Wheat and Bananas. Allows Workers to build Farms."};
            break;
        case TechnologyType::ANIMAL_HUSBANDRY:
            stats = {"Animal Husbandry", 20, 0, {}, {"Worker"}, {"Pasture"}, {}, {}, "Reveals Horses, Cattle, Sheep. Allows Workers to build Pastures."};
            break;
        case TechnologyType::ARCHERY:
            stats = {"Archery", 25, 0, {}, {"Archer"}, {"Barracks"}, {}, {}, "Unlocks the Archer unit."};
            break;
        case TechnologyType::MINING:
            stats = {"Mining", 25, 0, {}, {}, {"Mine", "Barracks"}, {}, {}, "Reveals Iron, Gold, Gems. Allows Workers to build Mines."};
            break;
        case TechnologyType::POTTERY:
            stats = {"Pottery", 25, 0, {}, {"Worker", "Settler"}, {"Granary", "Shrine"}, {}, {}, "Unlocks Granary and Shrine. Enables Worker and Settler production."};
            break;
        case TechnologyType::SAILING:
            stats = {"Sailing", 25, 0, {}, {"Work Boat", "Trireme"}, {"Lighthouse"}, {}, {}, "Allows embarkation on coast tiles. Unlocks Work Boat and Trireme."};
            break;
        case TechnologyType::CALENDAR:
            stats = {"Calendar", 35, 0, {"Pottery"}, {}, {"Plantation", "Temple"}, {}, {}, "Reveals Wine, Incense, Cotton. Allows Workers to build Plantations."};
            break;
        case TechnologyType::WRITING:
            stats = {"Writing", 35, 0, {"Pottery"}, {}, {"Library"}, {}, {}, "Unlocks Library. Allows open borders agreements."};
            break;
        case TechnologyType::TRAPPING:
            stats = {"Trapping", 35, 0, {"Animal Husbandry"}, {}, {"Camp"}, {}, {}, "Reveals Deer, Furs, Ivory. Allows Workers to build Camps."};
            break;
        case TechnologyType::THE_WHEEL:
            stats = {"The Wheel", 35, 0, {"Animal Husbandry"}, {}, {"Workshop"}, {}, {}, "Allows Workers to build Roads."};
            break;
        case TechnologyType::MASONRY:
            stats = {"Masonry", 35, 0, {"Mining"}, {}, {"Stone Works", "Walls"}, {}, {}, "Reveals Marble, Stone. Allows Workers to build Quarries."};
            break;
        case TechnologyType::BRONZE_WORKING:
            stats = {"Bronze Working", 45, 0, {"Mining"}, {"Spearman"}, {"Barracks"}, {}, {}, "Reveals Copper. Unlocks Spearman. Allows clearing Forests/Jungles."};
            break;
            
        // Classical
        case TechnologyType::CONSTRUCTION:
            stats = {"Construction", 70, 1, {"Masonry", "The Wheel"}, {"Catapult", "Composite Bowman"}, {"Aqueduct", "Courthouse"}, {}, {}, "Allows Workers to build Roads on hills. Unlocks Catapult."};
            break;
        case TechnologyType::CURRENCY:
            stats = {"Currency", 85, 1, {"Writing"}, {}, {"Market", "Mint"}, {}, {}, "Unlocks Market and Mint. +1 Gold from each city connection."};
            break;
        case TechnologyType::ENGINEERING:
            stats = {"Engineering", 100, 1, {"Construction"}, {"Catapult", "Trebuchet"}, {"Workshop", "Aqueduct"}, {}, {}, "Unlocks Workshop. Allows Workers to build Roads on any terrain."};
            break;
        case TechnologyType::HORSEBACK_RIDING:
            stats = {"Horseback Riding", 85, 1, {"Animal Husbandry"}, {"Horseman"}, {"Stable"}, {}, {}, "Reveals Horses. Unlocks Horseman and Stable."};
            break;
        case TechnologyType::IRON_WORKING:
            stats = {"Iron Working", 100, 1, {"Bronze Working"}, {"Swordsman", "Legion"}, {"Workshop", "Forge"}, {}, {}, "Reveals Iron. Unlocks Swordsman. Allows clearing Forests."};
            break;
        case TechnologyType::MATHEMATICS:
            stats = {"Mathematics", 100, 1, {"Writing", "The Wheel"}, {"Catapult"}, {"Courthouse"}, {}, {}, "Unlocks Courthouse. Allows selling buildings."};
            break;
        case TechnologyType::PHILOSOPHY:
            stats = {"Philosophy", 100, 1, {"Writing"}, {}, {"National College"}, {}, {}, "Unlocks National College. Free Great Person."};
            break;
        case TechnologyType::OPTICS:
            stats = {"Optics", 120, 1, {"Sailing"}, {"Trireme", "Galleass"}, {"Lighthouse", "Harbor"}, {}, {}, "Allows embarkation on Ocean tiles. Unlocks Harbor."};
            break;
            
        // Medieval
        case TechnologyType::CIVIL_SERVICE:
            stats = {"Civil Service", 160, 2, {"Mathematics", "Currency"}, {"Pikeman"}, {"Workshop", "Windmill"}, {}, {}, "Unlocks Pikeman. Allows Workers to build Farms on hills."};
            break;
        case TechnologyType::COMPASS:
            stats = {"Compass", 160, 2, {"Currency", "Optics"}, {}, {"Harbor", "Mint"}, {}, {}, "Unlocks Harbor improvements."};
            break;
        case TechnologyType::CHIVALRY:
            stats = {"Chivalry", 200, 2, {"Horseback Riding", "Iron Working"}, {"Knight", "Longswordsman"}, {"Stable", "Castle"}, {}, {}, "Unlocks Knight and Castle."};
            break;
        case TechnologyType::EDUCATION:
            stats = {"Education", 200, 2, {"Philosophy"}, {"Crossbowman"}, {"University", "Public School"}, {}, {}, "Unlocks University. +2 Science from Jungle tiles with Trading Post."};
            break;
        case TechnologyType::GUILDS:
            stats = {"Guilds", 200, 2, {"Civil Service"}, {}, {"Guildhall", "Workshop"}, {}, {}, "Unlocks Guildhall."};
            break;
        case TechnologyType::MACHINERY:
            stats = {"Machinery", 200, 2, {"Construction", "Engineering"}, {"Crossbowman", "Trebuchet"}, {"Windmill", "Watermill"}, {}, {}, "Unlocks Crossbowman. Allows Workers to build Roads on any terrain at 1/3 movement cost."};
            break;
        case TechnologyType::METAL_CASTING:
            stats = {"Metal Casting", 200, 2, {"Iron Working"}, {"Longswordsman"}, {"Forge", "Workshop"}, {}, {}, "Unlocks Longswordsman. +1 Production from Mines."};
            break;
        case TechnologyType::PHYSICS:
            stats = {"Physics", 220, 2, {"Engineering", "Mathematics"}, {"Trebuchet"}, {"Observatory"}, {}, {}, "Unlocks Observatory."};
            break;
        case TechnologyType::STEEL:
            stats = {"Steel", 220, 2, {"Metal Casting"}, {"Longswordsman", "Cannon"}, {"Forge", "Armory"}, {}, {}, "Unlocks Cannon. +1 Production from Mines."};
            break;
        case TechnologyType::THEOLOGY:
            stats = {"Theology", 160, 2, {"Philosophy"}, {"Missionary", "Inquisitor"}, {"Temple", "Monastery"}, {}, {}, "Unlocks Missionary and Inquisitor. Allows purchasing faith buildings with Faith."};
            break;
            
        // Renaissance
        case TechnologyType::ACOUSTICS:
            stats = {"Acoustics", 300, 3, {"Education"}, {}, {"Opera House", "Broadcast Tower"}, {}, {}, "Unlocks Opera House."};
            break;
        case TechnologyType::ASTRONOMY:
            stats = {"Astronomy", 300, 3, {"Compass", "Physics"}, {"Caravel", "Frigate"}, {"Observatory", "Harbor"}, {}, {}, "Allows Ocean embarkation. Unlocks Caravel and Frigate."};
            break;
        case TechnologyType::BANKING:
            stats = {"Banking", 300, 3, {"Currency", "Civil Service"}, {}, {"Bank", "Stock Exchange"}, {}, {}, "Unlocks Bank. +10% Gold in all cities."};
            break;
        case TechnologyType::ARCHAEOLOGY:
            stats = {"Archaeology", 350, 3, {"Education", "Compass"}, {"Archaeologist"}, {"Museum", "Hermitage"}, {}, {}, "Unlocks Archaeologist. Reveals Antiquity Sites."};
            break;
        case TechnologyType::CHEMISTRY:
            stats = {"Chemistry", 350, 3, {"Education", "Steel"}, {"Cannon", "Musketman"}, {"Armory", "Factory"}, {}, {}, "Unlocks Cannon and Musketman. Allows clearing Jungles."};
            break;
        case TechnologyType::ECONOMICS:
            stats = {"Economics", 350, 3, {"Banking", "Guilds"}, {}, {"Bank", "Mint", "Stock Exchange"}, {}, {}, "Unlocks Stock Exchange. +1 Gold from all Water tiles."};
            break;
        case TechnologyType::GUNPOWDER:
            stats = {"Gunpowder", 350, 3, {"Steel", "Chemistry"}, {"Musketman", "Cannon"}, {"Armory", "Military Academy"}, {}, {}, "Unlocks Musketman and Cannon."};
            break;
        case TechnologyType::METALLURGY:
            stats = {"Metallurgy", 350, 3, {"Steel", "Chemistry"}, {"Cannon"}, {"Forge", "Armory"}, {}, {}, "Unlocks Cannon. +1 Production from Mines."};
            break;
        case TechnologyType::NAVIGATION:
            stats = {"Navigation", 350, 3, {"Astronomy", "Compass"}, {"Frigate", "Privateer"}, {"Harbor", "Seaport"}, {}, {}, "Unlocks Frigate and Privateer."};
            break;
        case TechnologyType::PRINTING_PRESS:
            stats = {"Printing Press", 300, 3, {"Education", "Guilds"}, {}, {"Public School", "Broadcast Tower"}, {}, {}, "Unlocks Public School. +1 Culture from all cities."};
            break;
            
        // Industrial
        case TechnologyType::BIOLOGY:
            stats = {"Biology", 500, 4, {"Education", "Chemistry"}, {}, {"Hospital", "Medical Lab"}, {}, {}, "Unlocks Hospital. +1 Food from Farms."};
            break;
        case TechnologyType::CHEMISTRY_INDUSTRIAL:
            stats = {"Chemistry", 500, 4, {"Chemistry", "Steel"}, {"Artillery"}, {"Factory", "Armory"}, {}, {}, "Unlocks Artillery."};
            break;
        case TechnologyType::COMBUSTION:
            stats = {"Combustion", 600, 4, {"Steam Power", "Chemistry"}, {"Tank", "Fighter", "Bomber"}, {"Oil Well", "Factory"}, {}, {"Reveals Oil"}, "Reveals Oil. Unlocks Tank, Fighter, Bomber."};
            break;
        case TechnologyType::ELECTRICITY:
            stats = {"Electricity", 600, 4, {"Physics", "Steam Power"}, {}, {"Factory", "Hydro Plant", "Solar Plant"}, {}, {}, "Unlocks Hydro Plant and Solar Plant."};
            break;
        case TechnologyType::FERTILIZER:
            stats = {"Fertilizer", 500, 4, {"Biology", "Chemistry"}, {}, {"Farm"}, {}, {}, "Allows Workers to build Farms on Tundra. +1 Food from Farms."};
            break;
        case TechnologyType::INDUSTRIALIZATION:
            stats = {"Industrialization", 500, 4, {"Steam Power", "Economics"}, {}, {"Factory", "Coal Plant"}, {}, {}, "Unlocks Factory. +1 Production from Factories."};
            break;
        case TechnologyType::MILITARY_SCIENCE:
            stats = {"Military Science", 600, 4, {"Gunpowder", "Metallurgy"}, {"Rifleman", "Great War Infantry"}, {"Military Academy", "Arsenal"}, {}, {}, "Unlocks Rifleman and Military Academy."};
            break;
        case TechnologyType::RIFLING:
            stats = {"Rifling", 500, 4, {"Chemistry", "Metallurgy"}, {"Rifleman"}, {"Armory"}, {}, {}, "Unlocks Rifleman."};
            break;
        case TechnologyType::REPLACEABLE_PARTS:
            stats = {"Replaceable Parts", 600, 4, {"Industrialization", "Chemistry"}, {"Machine Gun", "Infantry"}, {"Factory", "Arsenal"}, {}, {}, "Unlocks Machine Gun."};
            break;
        case TechnologyType::SCIENTIFIC_THEORY:
            stats = {"Scientific Theory", 500, 4, {"Education", "Physics"}, {}, {"Public School", "Research Lab"}, {}, {}, "Unlocks Public School. +1 Science from Specialists."};
            break;
        case TechnologyType::STEAM_POWER:
            stats = {"Steam Power", 500, 4, {"Physics", "Chemistry"}, {"Ironclad", "Destroyer"}, {"Factory", "Railroad"}, {}, {}, "Unlocks Ironclad. Allows Workers to build Railroads."};
            break;
            
        // Modern
        case TechnologyType::ADVANCED_BALLISTICS:
            stats = {"Advanced Ballistics", 800, 5, {"Rocketry", "Guidance Systems"}, {"Mobile SAM", "Nuclear Missile"}, {"Missile Silo"}, {}, {}, "Unlocks Mobile SAM and Nuclear Missile."};
            break;
        case TechnologyType::ATOMIC_THEORY:
            stats = {"Atomic Theory", 800, 5, {"Nuclear Fission", "Physics"}, {"Atomic Bomb"}, {"Nuclear Plant"}, {}, {}, "Unlocks Atomic Bomb and Nuclear Plant."};
            break;
        case TechnologyType::COMPUTERS:
            stats = {"Computers", 800, 5, {"Scientific Theory", "Electronics"}, {}, {"Research Lab", "Spaceship Factory"}, {}, {}, "Unlocks Research Lab."};
            break;
        case TechnologyType::ECOLOGY:
            stats = {"Ecology", 800, 5, {"Biology", "Scientific Theory"}, {}, {"Recycling Center", "Solar Plant"}, {}, {}, "Unlocks Recycling Center. Reveals Uranium."};
            break;
        case TechnologyType::FLIGHT:
            stats = {"Flight", 800, 5, {"Combustion", "Physics"}, {"Fighter", "Bomber", "Triplane"}, {"Airport", "Hangar"}, {}, {}, "Unlocks Fighter and Bomber. Allows Air units."};
            break;
        case TechnologyType::LASERS:
            stats = {"Lasers", 900, 5, {"Computers", "Particle Physics"}, {"Stealth Bomber", "Modern Armor"}, {"Research Lab"}, {}, {}, "Unlocks Stealth Bomber and Modern Armor."};
            break;
        case TechnologyType::MASS_MEDIA:
            stats = {"Mass Media", 800, 5, {"Radio", "Computers"}, {}, {"Broadcast Center", "Broadcast Tower"}, {}, {}, "Unlocks Broadcast Center. +1 Culture from all cities."};
            break;
        case TechnologyType::MOBILE_TACTICS:
            stats = {"Mobile Tactics", 800, 5, {"Combustion", "Replaceable Parts"}, {"Mechanized Infantry", "Modern Armor"}, {"Military Base"}, {}, {}, "Unlocks Mechanized Infantry and Modern Armor."};
            break;
        case TechnologyType::NANOTECHNOLOGY:
            stats = {"Nanotechnology", 900, 5, {"Computers", "Particle Physics"}, {"Giant Death Robot"}, {"Spaceship Factory"}, {}, {}, "Unlocks Giant Death Robot."};
            break;
        case TechnologyType::NUCLEAR_FISSION:
            stats = {"Nuclear Fission", 800, 5, {"Atomic Theory", "Physics"}, {"Atomic Bomb", "Nuclear Missile"}, {"Nuclear Plant", "Manhattan Project"}, {}, {"Reveals Uranium"}, "Reveals Uranium. Unlocks Manhattan Project."};
            break;
        case TechnologyType::PARTICLE_PHYSICS:
            stats = {"Particle Physics", 900, 5, {"Computers", "Nuclear Fission"}, {}, {"Research Lab", "Hubble Telescope"}, {}, {}, "Unlocks Hubble Telescope."};
            break;
        case TechnologyType::PLASTICS:
            stats = {"Plastics", 800, 5, {"Chemistry", "Combustion"}, {"Mechanized Infantry", "Modern Armor"}, {"Factory", "Spaceship Factory"}, {}, {}, "Unlocks Mechanized Infantry."};
            break;
        case TechnologyType::RADAR:
            stats = {"Radar", 800, 5, {"Radio", "Physics"}, {"Jet Fighter", "Mobile SAM"}, {"Airport", "Missile Silo"}, {}, {}, "Unlocks Jet Fighter and Mobile SAM."};
            break;
        case TechnologyType::RADIO:
            stats = {"Radio", 800, 5, {"Physics", "Combustion"}, {"Destroyer", "Battleship"}, {"Broadcast Tower", "Broadcast Center"}, {}, {}, "Unlocks Destroyer. +1 Culture from all cities."};
            break;
        case TechnologyType::REFRIGERATION:
            stats = {"Refrigeration", 800, 5, {"Biology", "Electricity"}, {"Submarine", "Nuclear Submarine"}, {"Hospital", "Medical Lab"}, {}, {}, "Unlocks Submarine."};
            break;
        case TechnologyType::ROCKETRY:
            stats = {"Rocketry", 800, 5, {"Combustion", "Atomic Theory"}, {"Nuclear Missile", "Rocket Artillery"}, {"Missile Silo", "Spaceship Factory"}, {}, {}, "Unlocks Nuclear Missile and Rocket Artillery."};
            break;
        case TechnologyType::ROBOTICS:
            stats = {"Robotics", 900, 5, {"Computers", "Advanced Ballistics"}, {"Giant Death Robot"}, {"Spaceship Factory"}, {}, {}, "Unlocks Giant Death Robot."};
            break;
        case TechnologyType::SATELLITES:
            stats = {"Satellites", 900, 5, {"Rocketry", "Computers"}, {}, {"Hubble Telescope", "SDI"}, {}, {}, "Unlocks Hubble Telescope. Reveals entire map."};
            break;
        case TechnologyType::STEALTH:
            stats = {"Stealth", 900, 5, {"Lasers", "Computers"}, {"Stealth Bomber"}, {}, {}, {}, "Unlocks Stealth Bomber."};
            break;
        case TechnologyType::TELECOMMUNICATIONS:
            stats = {"Telecommunications", 900, 5, {"Radio", "Computers"}, {}, {"Broadcast Center", "Spaceship Factory"}, {}, {}, "Unlocks Broadcast Center."};
            break;
            
        // Future
        case TechnologyType::FUTURE_TECH:
            stats = {"Future Tech", 1200, 8, {"Nanotechnology", "Robotics", "Stealth", "Satellites"}, {}, {}, {}, {}, "Repeatable technology. +1 Score each time researched."};
            break;
    }
    
    return stats;
}

nlohmann::json Technology::toJson() const {
    nlohmann::json j;
    j["type"] = static_cast<int>(type);
    j["researched"] = researched;
    j["researchProgress"] = researchProgress;
    j["turnsToResearch"] = turnsToResearch;
    return j;
}

std::unique_ptr<Technology> Technology::fromJson(const nlohmann::json& j) {
    auto tech = std::make_unique<Technology>(static_cast<TechnologyType>(j["type"]));
    tech->researched = j["researched"];
    tech->researchProgress = j["researchProgress"];
    tech->turnsToResearch = j["turnsToResearch"];
    return tech;
}

} // namespace game
} // namespace unciv
