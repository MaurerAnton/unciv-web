#pragma once

// Central place for every Unciv enum.
//
// The original Java project declares these in the classes that use them most,
// which C++ cannot do: models/Database needs BuildingType, UnitType, ... while
// game/ needs the same enums, and a second declaration is a redefinition error.
// They therefore live here, in the models layer, where both sides can see them.

#include <string>

namespace unciv {

// from src/game/Tile.hpp
enum class TerrainType {
    OCEAN,
    COAST,
    GRASSLAND,
    PLAINS,
    DESERT,
    TUNDRA,
    SNOW,
    HILLS,
    MOUNTAINS
};

// from src/game/Tile.hpp
enum class FeatureType {
    NONE,
    FOREST,
    JUNGLE,
    MARSH,
    OASIS,
    FLOOD_PLAINS,
    ICE,
    ATOLL
};

// from src/game/Tile.hpp
enum class ResourceType {
    NONE,
    // Bonus
    WHEAT,
    CATTLE,
    SHEEP,
    DEER,
    BANANAS,
    FISH,
    STONE,
    // Luxury
    SILK,
    COTTON,
    DYES,
    FURS,
    IVORY,
    INCENSE,
    MARBLE,
    GOLD,
    SILVER,
    GEMS,
    SPICES,
    SUGAR,
    WINE,
    PORCELAIN,
    // Strategic
    HORSES,
    IRON,
    COAL,
    OIL,
    ALUMINUM,
    URANIUM
};

// from src/game/Tile.hpp
enum class ImprovementType {
    NONE,
    FARM,
    MINE,
    LUMBER_MILL,
    PASTURE,
    PLANTATION,
    CAMP,
    QUARRY,
    TRADING_POST,
    ROAD,
    RAILROAD,
    FORT,
    CITADEL,
    ACADEMY,
    CUSTOMS_HOUSE,
    MANUFACTORY,
    LANDMARK
};

// from src/game/Unit.hpp
enum class UnitType {
    // Civilian
    SETTLER,
    WORKER,
    WORK_BOAT,
    GREAT_GENERAL,
    GREAT_ADMIRAL,
    GREAT_SCIENTIST,
    GREAT_ENGINEER,
    GREAT_MERCHANT,
    GREAT_ARTIST,
    GREAT_PROPHET,
    GREAT_MUSICIAN,
    GREAT_WRITER,
    MISSIONARY,
    INQUISITOR,
    ARCHAEOLOGIST,
    CARAVAN,
    CARGO_SHIP,
    // Military - Ancient
    WARRIOR,
    SPEARMAN,
    ARCHER,
    SCOUT,
    CHARIOT_ARCHER,
    HOPLITE,
    IMMORTAL,
    LEGION,
    COMPOSITE_BOWMAN,
    PICTISH_WARRIOR,
    MAORI_WARRIOR,
    // Military - Classical
    SWORDSMAN,
    CATAPULT,
    HORSEMAN,
    COMPANION_CAVALRY,
    BALLISTA,
    AFRICAN_FOREST_ELEPHANT,
    CATAPHRACT,
    // Military - Medieval
    LONGSWORDSMAN,
    CROSSBOWMAN,
    PIKEMAN,
    KNIGHT,
    TREBUCHET,
    GALLEASS,
    MONGOLIAN_KESHIK,
    ARABIAN_MAMLUK,
    // Military - Renaissance
    MUSKETMAN,
    CANNON,
    LANCER,
    CAVALRY,
    FRIGATE,
    PRIVATEER,
    SHIP_OF_THE_LINE,
    // Military - Industrial
    RIFLEMAN,
    ARTILLERY,
    CAVALRY_INDUSTRIAL,
    IRONCLAD,
    BATTLESHIP,
    GREAT_WAR_INFANTRY,
    // Military - Modern
    INFANTRY,
    TANK,
    FIGHTER,
    BOMBER,
    DESTROYER,
    SUBMARINE,
    AIRCRAFT_CARRIER,
    // Military - Atomic
    MECHANIZED_INFANTRY,
    MODERN_ARMOR,
    JET_FIGHTER,
    STEALTH_BOMBER,
    MISSILE_CRUISER,
    NUCLEAR_SUBMARINE,
    // Military - Information
    XCOM_SQUAD,
    GIANT_DEATH_ROBOT,
    // Nuclear
    ATOMIC_BOMB,
    NUCLEAR_MISSILE,
};

// from src/game/Unit.hpp
enum class UnitDomain {
    LAND,
    SEA,
    AIR
};

// Road status of a tile - upstream civinfo.RoadStatus (2f9d6af69)
enum class RoadStatus {
    None,
    Road,
    Railroad
};

// from src/game/Unit.hpp
enum class UnitCombatClass {
    MELEE,
    RANGED,
    MOUNTED,
    SIEGE,
    NAVAL_MELEE,
    NAVAL_RANGED,
    AIR,
    SUPPORT,
    CIVILIAN
};

// from src/game/City.hpp
enum class BuildingType {
    // Ancient
    MONUMENT,
    GRANARY,
    WATER_MILL,
    SHRINE,
    TEMPLE,
    BARRACKS,
    WALLS,
    LIBRARY,
    MARKET,
    COURTHOUSE,
    STONE_WORKS,
    CIRCUS,
    STONEHENGE,
    ORACLE,
    GREAT_LIBRARY,
    GREAT_LIGHTHOUSE,
    COLOSSUS,
    TEMPLE_OF_ARTEMIS,
    HANGING_GARDENS,
    STATUE_OF_ZEUS,
    MAUSOLEUM_OF_HALICARNASSUS,
    PETRA,
    PYRAMIDS,
    // Classical
    AQUEDUCT,
    WORKSHOP,
    AMPHITHEATER,
    CIRCUS_MAXIMUS,
    NATIONAL_EPIC,
    HEROIC_EPIC,
    MACHU_PICCHU,
    // Medieval
    UNIVERSITY,
    WATERMILL,
    CASTLE,
    MONASTERY,
    GARDEN,
    OPERA_HOUSE,
    MUSEUM,
    BROADCAST_TOWER,
    // Renaissance
    BANK,
    STOCK_EXCHANGE,
    MINT,
    OBSERVATORY,
    PUBLIC_SCHOOL,
    RESEARCH_LAB,
    // Industrial
    FACTORY,
    HOSPITAL,
    MEDICAL_LAB,
    HYDRO_PLANT,
    NUCLEAR_PLANT,
    SOLAR_PLANT,
    // Modern
    BROADCAST_CENTER,
    MILITARY_BASE,
    BOMB_SHELTER,
    // Atomic
    SPACESHIP_FACTORY,
    // Information
    HUBBLE_TELESCOPE,
    // Wonders
    GREAT_WALL,
    ANGKOR_WAT,
    NOTRE_DAME,
    FORBIDDEN_CITY,
    KREMLIN,
    PORCELAIN_TOWER,
    HIMEJI_CASTLE,
    CRISTO_REDENTOR,
    EIFFEL_TOWER,
    STATUE_OF_LIBERTY,
    CN_TOWER,
    SYDNEY_OPERA_HOUSE,
    BRANDENBURG_GATE,
    // Projects
    MANHATTAN_PROJECT,
    APOLLO_PROGRAM,
    UTOPIA_PROJECT,
};

// from src/game/Technology.hpp
enum class TechnologyType {
    // Ancient
    AGRICULTURE,
    ANIMAL_HUSBANDRY,
    ARCHERY,
    MINING,
    POTTERY,
    SAILING,
    CALENDAR,
    WRITING,
    TRAPPING,
    THE_WHEEL,
    MASONRY,
    BRONZE_WORKING,
    // Classical
    CONSTRUCTION,
    CURRENCY,
    ENGINEERING,
    HORSEBACK_RIDING,
    IRON_WORKING,
    MATHEMATICS,
    PHILOSOPHY,
    OPTICS,
    // Medieval
    CIVIL_SERVICE,
    COMPASS,
    CHIVALRY,
    EDUCATION,
    GUILDS,
    MACHINERY,
    METAL_CASTING,
    PHYSICS,
    STEEL,
    THEOLOGY,
    // Renaissance
    ACOUSTICS,
    ASTRONOMY,
    BANKING,
    ARCHAEOLOGY,
    CHEMISTRY,
    ECONOMICS,
    GUNPOWDER,
    METALLURGY,
    NAVIGATION,
    PRINTING_PRESS,
    // Industrial
    BIOLOGY,
    CHEMISTRY_INDUSTRIAL,
    COMBUSTION,
    ELECTRICITY,
    FERTILIZER,
    INDUSTRIALIZATION,
    MILITARY_SCIENCE,
    RIFLING,
    REPLACEABLE_PARTS,
    SCIENTIFIC_THEORY,
    STEAM_POWER,
    // Modern
    ADVANCED_BALLISTICS,
    ATOMIC_THEORY,
    COMPUTERS,
    ECOLOGY,
    FLIGHT,
    LASERS,
    MASS_MEDIA,
    MOBILE_TACTICS,
    NANOTECHNOLOGY,
    NUCLEAR_FISSION,
    PARTICLE_PHYSICS,
    PLASTICS,
    RADAR,
    RADIO,
    REFRIGERATION,
    ROCKETRY,
    ROBOTICS,
    SATELLITES,
    STEALTH,
    TELECOMMUNICATIONS,
    // Future
    FUTURE_TECH,
};

// from src/game/Player.hpp
enum class PlayerType {
    HUMAN,
    AI_EASY,
    AI_NORMAL,
    AI_HARD,
    AI_DEITY,
    BARBARIAN,
    CITY_STATE,
    SPECTATOR
};

// from src/game/Player.hpp
enum class Era {
    ANCIENT,
    CLASSICAL,
    MEDIEVAL,
    RENAISSANCE,
    INDUSTRIAL,
    MODERN,
    ATOMIC,
    INFORMATION,
    FUTURE
};

// from src/game/GameState.hpp
enum class GamePhase {
    SETUP,
    PLAYING,
    GAME_OVER
};

// from src/game/GameState.hpp
enum class VictoryType {
    NONE,
    DOMINATION,
    SCIENCE,
    CULTURE,
    DIPLOMATIC,
    TIME,
    SCORE
};

// ---------------------------------------------------------------------------
// toString helpers

inline const char* toString(TerrainType value) {
    switch (value) {
        case TerrainType::OCEAN: return "OCEAN";
        case TerrainType::COAST: return "COAST";
        case TerrainType::GRASSLAND: return "GRASSLAND";
        case TerrainType::PLAINS: return "PLAINS";
        case TerrainType::DESERT: return "DESERT";
        case TerrainType::TUNDRA: return "TUNDRA";
        case TerrainType::SNOW: return "SNOW";
        case TerrainType::HILLS: return "HILLS";
        case TerrainType::MOUNTAINS: return "MOUNTAINS";
    }
    return "OCEAN";
}

inline const char* toString(FeatureType value) {
    switch (value) {
        case FeatureType::NONE: return "NONE";
        case FeatureType::FOREST: return "FOREST";
        case FeatureType::JUNGLE: return "JUNGLE";
        case FeatureType::MARSH: return "MARSH";
        case FeatureType::OASIS: return "OASIS";
        case FeatureType::FLOOD_PLAINS: return "FLOOD_PLAINS";
        case FeatureType::ICE: return "ICE";
        case FeatureType::ATOLL: return "ATOLL";
    }
    return "NONE";
}

inline const char* toString(ResourceType value) {
    switch (value) {
        case ResourceType::NONE: return "NONE";
        case ResourceType::WHEAT: return "WHEAT";
        case ResourceType::CATTLE: return "CATTLE";
        case ResourceType::SHEEP: return "SHEEP";
        case ResourceType::DEER: return "DEER";
        case ResourceType::BANANAS: return "BANANAS";
        case ResourceType::FISH: return "FISH";
        case ResourceType::STONE: return "STONE";
        case ResourceType::SILK: return "SILK";
        case ResourceType::COTTON: return "COTTON";
        case ResourceType::DYES: return "DYES";
        case ResourceType::FURS: return "FURS";
        case ResourceType::IVORY: return "IVORY";
        case ResourceType::INCENSE: return "INCENSE";
        case ResourceType::MARBLE: return "MARBLE";
        case ResourceType::GOLD: return "GOLD";
        case ResourceType::SILVER: return "SILVER";
        case ResourceType::GEMS: return "GEMS";
        case ResourceType::SPICES: return "SPICES";
        case ResourceType::SUGAR: return "SUGAR";
        case ResourceType::WINE: return "WINE";
        case ResourceType::PORCELAIN: return "PORCELAIN";
        case ResourceType::HORSES: return "HORSES";
        case ResourceType::IRON: return "IRON";
        case ResourceType::COAL: return "COAL";
        case ResourceType::OIL: return "OIL";
        case ResourceType::ALUMINUM: return "ALUMINUM";
        case ResourceType::URANIUM: return "URANIUM";
    }
    return "NONE";
}

inline const char* toString(ImprovementType value) {
    switch (value) {
        case ImprovementType::NONE: return "NONE";
        case ImprovementType::FARM: return "FARM";
        case ImprovementType::MINE: return "MINE";
        case ImprovementType::LUMBER_MILL: return "LUMBER_MILL";
        case ImprovementType::PASTURE: return "PASTURE";
        case ImprovementType::PLANTATION: return "PLANTATION";
        case ImprovementType::CAMP: return "CAMP";
        case ImprovementType::QUARRY: return "QUARRY";
        case ImprovementType::TRADING_POST: return "TRADING_POST";
        case ImprovementType::ROAD: return "ROAD";
        case ImprovementType::RAILROAD: return "RAILROAD";
        case ImprovementType::FORT: return "FORT";
        case ImprovementType::CITADEL: return "CITADEL";
        case ImprovementType::ACADEMY: return "ACADEMY";
        case ImprovementType::CUSTOMS_HOUSE: return "CUSTOMS_HOUSE";
        case ImprovementType::MANUFACTORY: return "MANUFACTORY";
        case ImprovementType::LANDMARK: return "LANDMARK";
    }
    return "NONE";
}

inline const char* toString(UnitType value) {
    switch (value) {
        case UnitType::SETTLER: return "SETTLER";
        case UnitType::WORKER: return "WORKER";
        case UnitType::WORK_BOAT: return "WORK_BOAT";
        case UnitType::GREAT_GENERAL: return "GREAT_GENERAL";
        case UnitType::GREAT_ADMIRAL: return "GREAT_ADMIRAL";
        case UnitType::GREAT_SCIENTIST: return "GREAT_SCIENTIST";
        case UnitType::GREAT_ENGINEER: return "GREAT_ENGINEER";
        case UnitType::GREAT_MERCHANT: return "GREAT_MERCHANT";
        case UnitType::GREAT_ARTIST: return "GREAT_ARTIST";
        case UnitType::GREAT_PROPHET: return "GREAT_PROPHET";
        case UnitType::GREAT_MUSICIAN: return "GREAT_MUSICIAN";
        case UnitType::GREAT_WRITER: return "GREAT_WRITER";
        case UnitType::MISSIONARY: return "MISSIONARY";
        case UnitType::INQUISITOR: return "INQUISITOR";
        case UnitType::ARCHAEOLOGIST: return "ARCHAEOLOGIST";
        case UnitType::CARAVAN: return "CARAVAN";
        case UnitType::CARGO_SHIP: return "CARGO_SHIP";
        case UnitType::WARRIOR: return "WARRIOR";
        case UnitType::SPEARMAN: return "SPEARMAN";
        case UnitType::ARCHER: return "ARCHER";
        case UnitType::SCOUT: return "SCOUT";
        case UnitType::CHARIOT_ARCHER: return "CHARIOT_ARCHER";
        case UnitType::HOPLITE: return "HOPLITE";
        case UnitType::IMMORTAL: return "IMMORTAL";
        case UnitType::LEGION: return "LEGION";
        case UnitType::COMPOSITE_BOWMAN: return "COMPOSITE_BOWMAN";
        case UnitType::PICTISH_WARRIOR: return "PICTISH_WARRIOR";
        case UnitType::MAORI_WARRIOR: return "MAORI_WARRIOR";
        case UnitType::SWORDSMAN: return "SWORDSMAN";
        case UnitType::CATAPULT: return "CATAPULT";
        case UnitType::HORSEMAN: return "HORSEMAN";
        case UnitType::COMPANION_CAVALRY: return "COMPANION_CAVALRY";
        case UnitType::BALLISTA: return "BALLISTA";
        case UnitType::AFRICAN_FOREST_ELEPHANT: return "AFRICAN_FOREST_ELEPHANT";
        case UnitType::CATAPHRACT: return "CATAPHRACT";
        case UnitType::LONGSWORDSMAN: return "LONGSWORDSMAN";
        case UnitType::CROSSBOWMAN: return "CROSSBOWMAN";
        case UnitType::PIKEMAN: return "PIKEMAN";
        case UnitType::KNIGHT: return "KNIGHT";
        case UnitType::TREBUCHET: return "TREBUCHET";
        case UnitType::GALLEASS: return "GALLEASS";
        case UnitType::MONGOLIAN_KESHIK: return "MONGOLIAN_KESHIK";
        case UnitType::ARABIAN_MAMLUK: return "ARABIAN_MAMLUK";
        case UnitType::MUSKETMAN: return "MUSKETMAN";
        case UnitType::CANNON: return "CANNON";
        case UnitType::LANCER: return "LANCER";
        case UnitType::CAVALRY: return "CAVALRY";
        case UnitType::FRIGATE: return "FRIGATE";
        case UnitType::PRIVATEER: return "PRIVATEER";
        case UnitType::SHIP_OF_THE_LINE: return "SHIP_OF_THE_LINE";
        case UnitType::RIFLEMAN: return "RIFLEMAN";
        case UnitType::ARTILLERY: return "ARTILLERY";
        case UnitType::CAVALRY_INDUSTRIAL: return "CAVALRY_INDUSTRIAL";
        case UnitType::IRONCLAD: return "IRONCLAD";
        case UnitType::BATTLESHIP: return "BATTLESHIP";
        case UnitType::GREAT_WAR_INFANTRY: return "GREAT_WAR_INFANTRY";
        case UnitType::INFANTRY: return "INFANTRY";
        case UnitType::TANK: return "TANK";
        case UnitType::FIGHTER: return "FIGHTER";
        case UnitType::BOMBER: return "BOMBER";
        case UnitType::DESTROYER: return "DESTROYER";
        case UnitType::SUBMARINE: return "SUBMARINE";
        case UnitType::AIRCRAFT_CARRIER: return "AIRCRAFT_CARRIER";
        case UnitType::MECHANIZED_INFANTRY: return "MECHANIZED_INFANTRY";
        case UnitType::MODERN_ARMOR: return "MODERN_ARMOR";
        case UnitType::JET_FIGHTER: return "JET_FIGHTER";
        case UnitType::STEALTH_BOMBER: return "STEALTH_BOMBER";
        case UnitType::MISSILE_CRUISER: return "MISSILE_CRUISER";
        case UnitType::NUCLEAR_SUBMARINE: return "NUCLEAR_SUBMARINE";
        case UnitType::XCOM_SQUAD: return "XCOM_SQUAD";
        case UnitType::GIANT_DEATH_ROBOT: return "GIANT_DEATH_ROBOT";
        case UnitType::ATOMIC_BOMB: return "ATOMIC_BOMB";
        case UnitType::NUCLEAR_MISSILE: return "NUCLEAR_MISSILE";
    }
    return "SETTLER";
}

inline const char* toString(UnitDomain value) {
    switch (value) {
        case UnitDomain::LAND: return "LAND";
        case UnitDomain::SEA: return "SEA";
        case UnitDomain::AIR: return "AIR";
    }
    return "LAND";
}

inline const char* toString(UnitCombatClass value) {
    switch (value) {
        case UnitCombatClass::MELEE: return "MELEE";
        case UnitCombatClass::RANGED: return "RANGED";
        case UnitCombatClass::MOUNTED: return "MOUNTED";
        case UnitCombatClass::SIEGE: return "SIEGE";
        case UnitCombatClass::NAVAL_MELEE: return "NAVAL_MELEE";
        case UnitCombatClass::NAVAL_RANGED: return "NAVAL_RANGED";
        case UnitCombatClass::AIR: return "AIR";
        case UnitCombatClass::SUPPORT: return "SUPPORT";
        case UnitCombatClass::CIVILIAN: return "CIVILIAN";
    }
    return "MELEE";
}

inline const char* toString(BuildingType value) {
    switch (value) {
        case BuildingType::MONUMENT: return "MONUMENT";
        case BuildingType::GRANARY: return "GRANARY";
        case BuildingType::WATER_MILL: return "WATER_MILL";
        case BuildingType::SHRINE: return "SHRINE";
        case BuildingType::TEMPLE: return "TEMPLE";
        case BuildingType::BARRACKS: return "BARRACKS";
        case BuildingType::WALLS: return "WALLS";
        case BuildingType::LIBRARY: return "LIBRARY";
        case BuildingType::MARKET: return "MARKET";
        case BuildingType::COURTHOUSE: return "COURTHOUSE";
        case BuildingType::STONE_WORKS: return "STONE_WORKS";
        case BuildingType::CIRCUS: return "CIRCUS";
        case BuildingType::STONEHENGE: return "STONEHENGE";
        case BuildingType::ORACLE: return "ORACLE";
        case BuildingType::GREAT_LIBRARY: return "GREAT_LIBRARY";
        case BuildingType::GREAT_LIGHTHOUSE: return "GREAT_LIGHTHOUSE";
        case BuildingType::COLOSSUS: return "COLOSSUS";
        case BuildingType::TEMPLE_OF_ARTEMIS: return "TEMPLE_OF_ARTEMIS";
        case BuildingType::HANGING_GARDENS: return "HANGING_GARDENS";
        case BuildingType::STATUE_OF_ZEUS: return "STATUE_OF_ZEUS";
        case BuildingType::MAUSOLEUM_OF_HALICARNASSUS: return "MAUSOLEUM_OF_HALICARNASSUS";
        case BuildingType::PETRA: return "PETRA";
        case BuildingType::PYRAMIDS: return "PYRAMIDS";
        case BuildingType::AQUEDUCT: return "AQUEDUCT";
        case BuildingType::WORKSHOP: return "WORKSHOP";
        case BuildingType::AMPHITHEATER: return "AMPHITHEATER";
        case BuildingType::CIRCUS_MAXIMUS: return "CIRCUS_MAXIMUS";
        case BuildingType::NATIONAL_EPIC: return "NATIONAL_EPIC";
        case BuildingType::HEROIC_EPIC: return "HEROIC_EPIC";
        case BuildingType::MACHU_PICCHU: return "MACHU_PICCHU";
        case BuildingType::UNIVERSITY: return "UNIVERSITY";
        case BuildingType::WATERMILL: return "WATERMILL";
        case BuildingType::CASTLE: return "CASTLE";
        case BuildingType::MONASTERY: return "MONASTERY";
        case BuildingType::GARDEN: return "GARDEN";
        case BuildingType::OPERA_HOUSE: return "OPERA_HOUSE";
        case BuildingType::MUSEUM: return "MUSEUM";
        case BuildingType::BROADCAST_TOWER: return "BROADCAST_TOWER";
        case BuildingType::BANK: return "BANK";
        case BuildingType::STOCK_EXCHANGE: return "STOCK_EXCHANGE";
        case BuildingType::MINT: return "MINT";
        case BuildingType::OBSERVATORY: return "OBSERVATORY";
        case BuildingType::PUBLIC_SCHOOL: return "PUBLIC_SCHOOL";
        case BuildingType::RESEARCH_LAB: return "RESEARCH_LAB";
        case BuildingType::FACTORY: return "FACTORY";
        case BuildingType::HOSPITAL: return "HOSPITAL";
        case BuildingType::MEDICAL_LAB: return "MEDICAL_LAB";
        case BuildingType::HYDRO_PLANT: return "HYDRO_PLANT";
        case BuildingType::NUCLEAR_PLANT: return "NUCLEAR_PLANT";
        case BuildingType::SOLAR_PLANT: return "SOLAR_PLANT";
        case BuildingType::BROADCAST_CENTER: return "BROADCAST_CENTER";
        case BuildingType::MILITARY_BASE: return "MILITARY_BASE";
        case BuildingType::BOMB_SHELTER: return "BOMB_SHELTER";
        case BuildingType::SPACESHIP_FACTORY: return "SPACESHIP_FACTORY";
        case BuildingType::HUBBLE_TELESCOPE: return "HUBBLE_TELESCOPE";
        case BuildingType::GREAT_WALL: return "GREAT_WALL";
        case BuildingType::ANGKOR_WAT: return "ANGKOR_WAT";
        case BuildingType::NOTRE_DAME: return "NOTRE_DAME";
        case BuildingType::FORBIDDEN_CITY: return "FORBIDDEN_CITY";
        case BuildingType::KREMLIN: return "KREMLIN";
        case BuildingType::PORCELAIN_TOWER: return "PORCELAIN_TOWER";
        case BuildingType::HIMEJI_CASTLE: return "HIMEJI_CASTLE";
        case BuildingType::CRISTO_REDENTOR: return "CRISTO_REDENTOR";
        case BuildingType::EIFFEL_TOWER: return "EIFFEL_TOWER";
        case BuildingType::STATUE_OF_LIBERTY: return "STATUE_OF_LIBERTY";
        case BuildingType::CN_TOWER: return "CN_TOWER";
        case BuildingType::SYDNEY_OPERA_HOUSE: return "SYDNEY_OPERA_HOUSE";
        case BuildingType::BRANDENBURG_GATE: return "BRANDENBURG_GATE";
        case BuildingType::MANHATTAN_PROJECT: return "MANHATTAN_PROJECT";
        case BuildingType::APOLLO_PROGRAM: return "APOLLO_PROGRAM";
        case BuildingType::UTOPIA_PROJECT: return "UTOPIA_PROJECT";
    }
    return "MONUMENT";
}

inline const char* toString(TechnologyType value) {
    switch (value) {
        case TechnologyType::AGRICULTURE: return "AGRICULTURE";
        case TechnologyType::ANIMAL_HUSBANDRY: return "ANIMAL_HUSBANDRY";
        case TechnologyType::ARCHERY: return "ARCHERY";
        case TechnologyType::MINING: return "MINING";
        case TechnologyType::POTTERY: return "POTTERY";
        case TechnologyType::SAILING: return "SAILING";
        case TechnologyType::CALENDAR: return "CALENDAR";
        case TechnologyType::WRITING: return "WRITING";
        case TechnologyType::TRAPPING: return "TRAPPING";
        case TechnologyType::THE_WHEEL: return "THE_WHEEL";
        case TechnologyType::MASONRY: return "MASONRY";
        case TechnologyType::BRONZE_WORKING: return "BRONZE_WORKING";
        case TechnologyType::CONSTRUCTION: return "CONSTRUCTION";
        case TechnologyType::CURRENCY: return "CURRENCY";
        case TechnologyType::ENGINEERING: return "ENGINEERING";
        case TechnologyType::HORSEBACK_RIDING: return "HORSEBACK_RIDING";
        case TechnologyType::IRON_WORKING: return "IRON_WORKING";
        case TechnologyType::MATHEMATICS: return "MATHEMATICS";
        case TechnologyType::PHILOSOPHY: return "PHILOSOPHY";
        case TechnologyType::OPTICS: return "OPTICS";
        case TechnologyType::CIVIL_SERVICE: return "CIVIL_SERVICE";
        case TechnologyType::COMPASS: return "COMPASS";
        case TechnologyType::CHIVALRY: return "CHIVALRY";
        case TechnologyType::EDUCATION: return "EDUCATION";
        case TechnologyType::GUILDS: return "GUILDS";
        case TechnologyType::MACHINERY: return "MACHINERY";
        case TechnologyType::METAL_CASTING: return "METAL_CASTING";
        case TechnologyType::PHYSICS: return "PHYSICS";
        case TechnologyType::STEEL: return "STEEL";
        case TechnologyType::THEOLOGY: return "THEOLOGY";
        case TechnologyType::ACOUSTICS: return "ACOUSTICS";
        case TechnologyType::ASTRONOMY: return "ASTRONOMY";
        case TechnologyType::BANKING: return "BANKING";
        case TechnologyType::ARCHAEOLOGY: return "ARCHAEOLOGY";
        case TechnologyType::CHEMISTRY: return "CHEMISTRY";
        case TechnologyType::ECONOMICS: return "ECONOMICS";
        case TechnologyType::GUNPOWDER: return "GUNPOWDER";
        case TechnologyType::METALLURGY: return "METALLURGY";
        case TechnologyType::NAVIGATION: return "NAVIGATION";
        case TechnologyType::PRINTING_PRESS: return "PRINTING_PRESS";
        case TechnologyType::BIOLOGY: return "BIOLOGY";
        case TechnologyType::CHEMISTRY_INDUSTRIAL: return "CHEMISTRY_INDUSTRIAL";
        case TechnologyType::COMBUSTION: return "COMBUSTION";
        case TechnologyType::ELECTRICITY: return "ELECTRICITY";
        case TechnologyType::FERTILIZER: return "FERTILIZER";
        case TechnologyType::INDUSTRIALIZATION: return "INDUSTRIALIZATION";
        case TechnologyType::MILITARY_SCIENCE: return "MILITARY_SCIENCE";
        case TechnologyType::RIFLING: return "RIFLING";
        case TechnologyType::REPLACEABLE_PARTS: return "REPLACEABLE_PARTS";
        case TechnologyType::SCIENTIFIC_THEORY: return "SCIENTIFIC_THEORY";
        case TechnologyType::STEAM_POWER: return "STEAM_POWER";
        case TechnologyType::ADVANCED_BALLISTICS: return "ADVANCED_BALLISTICS";
        case TechnologyType::ATOMIC_THEORY: return "ATOMIC_THEORY";
        case TechnologyType::COMPUTERS: return "COMPUTERS";
        case TechnologyType::ECOLOGY: return "ECOLOGY";
        case TechnologyType::FLIGHT: return "FLIGHT";
        case TechnologyType::LASERS: return "LASERS";
        case TechnologyType::MASS_MEDIA: return "MASS_MEDIA";
        case TechnologyType::MOBILE_TACTICS: return "MOBILE_TACTICS";
        case TechnologyType::NANOTECHNOLOGY: return "NANOTECHNOLOGY";
        case TechnologyType::NUCLEAR_FISSION: return "NUCLEAR_FISSION";
        case TechnologyType::PARTICLE_PHYSICS: return "PARTICLE_PHYSICS";
        case TechnologyType::PLASTICS: return "PLASTICS";
        case TechnologyType::RADAR: return "RADAR";
        case TechnologyType::RADIO: return "RADIO";
        case TechnologyType::REFRIGERATION: return "REFRIGERATION";
        case TechnologyType::ROCKETRY: return "ROCKETRY";
        case TechnologyType::ROBOTICS: return "ROBOTICS";
        case TechnologyType::SATELLITES: return "SATELLITES";
        case TechnologyType::STEALTH: return "STEALTH";
        case TechnologyType::TELECOMMUNICATIONS: return "TELECOMMUNICATIONS";
        case TechnologyType::FUTURE_TECH: return "FUTURE_TECH";
    }
    return "AGRICULTURE";
}

inline const char* toString(PlayerType value) {
    switch (value) {
        case PlayerType::HUMAN: return "HUMAN";
        case PlayerType::AI_EASY: return "AI_EASY";
        case PlayerType::AI_NORMAL: return "AI_NORMAL";
        case PlayerType::AI_HARD: return "AI_HARD";
        case PlayerType::AI_DEITY: return "AI_DEITY";
        case PlayerType::BARBARIAN: return "BARBARIAN";
        case PlayerType::CITY_STATE: return "CITY_STATE";
        case PlayerType::SPECTATOR: return "SPECTATOR";
    }
    return "HUMAN";
}

inline const char* toString(Era value) {
    switch (value) {
        case Era::ANCIENT: return "ANCIENT";
        case Era::CLASSICAL: return "CLASSICAL";
        case Era::MEDIEVAL: return "MEDIEVAL";
        case Era::RENAISSANCE: return "RENAISSANCE";
        case Era::INDUSTRIAL: return "INDUSTRIAL";
        case Era::MODERN: return "MODERN";
        case Era::ATOMIC: return "ATOMIC";
        case Era::INFORMATION: return "INFORMATION";
        case Era::FUTURE: return "FUTURE";
    }
    return "ANCIENT";
}

inline const char* toString(GamePhase value) {
    switch (value) {
        case GamePhase::SETUP: return "SETUP";
        case GamePhase::PLAYING: return "PLAYING";
        case GamePhase::GAME_OVER: return "GAME_OVER";
    }
    return "SETUP";
}

inline const char* toString(VictoryType value) {
    switch (value) {
        case VictoryType::NONE: return "NONE";
        case VictoryType::DOMINATION: return "DOMINATION";
        case VictoryType::SCIENCE: return "SCIENCE";
        case VictoryType::CULTURE: return "CULTURE";
        case VictoryType::DIPLOMATIC: return "DIPLOMATIC";
        case VictoryType::TIME: return "TIME";
        case VictoryType::SCORE: return "SCORE";
    }
    return "NONE";
}

} // namespace unciv
