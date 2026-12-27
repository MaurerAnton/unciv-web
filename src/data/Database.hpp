#pragma once

#include <string>
#include "models/FullStats.hpp"
#include "models/Policy.hpp"
#include <vector>
#include <unordered_map>
#include <memory>
#include <nlohmann/json.hpp>

#include "core/GameConfig.hpp"
#include "models/Enums.hpp"

namespace unciv {

class Database {
public:
    struct TerrainData {
        std::string name;
        int food = 0;
        int production = 0;
        int gold = 0;
        int movementCost = 1;
        bool passable = true;
        bool water = false;
        // 7ff9f1794: read out of Terrains.json and Features.json as
        // "DefenceBonus", and used by Battle to make the ground count.
        float defenceBonus = 0.0f;
        std::vector<std::string> validFeatures;
        std::vector<std::string> validResources;
        std::vector<std::string> validImprovements;
    };
    
    struct FeatureData {
        std::string name;
        int food = 0;
        int production = 0;
        int gold = 0;
        int science = 0;
        int culture = 0;
        int faith = 0;
        int movementCost = 0;
        bool passable = true;
        float defenceBonus = 0.0f;
        std::vector<std::string> validTerrains;
        std::vector<std::string> yields;
        std::string removeTech;
        int removeTime = 0;
        int removeProduction = 0;
    };
    
    struct ResourceData {
        std::string name;
        std::string type; // bonus, luxury, strategic
        int food = 0;
        int production = 0;
        int gold = 0;
        int science = 0;
        int culture = 0;
        int faith = 0;
        int happiness = 0;
        std::vector<std::string> validTerrains;
        std::vector<std::string> validFeatures;
        std::string requiredTech;
        std::string improvement;
        // d81cb8cda: the building the resource itself improves - gold and silver
        // give their mint extra gold, incense and wine their monastery.
        std::string building;
        int quantity = 1;
    };
    
    struct ImprovementData {
        std::string name;
        int food = 0;
        int production = 0;
        int gold = 0;
        int science = 0;
        int culture = 0;
        int faith = 0;
        std::vector<std::string> validTerrains;
        std::vector<std::string> validFeatures;
        std::vector<std::string> validResources;
        std::string requiredTech;
        bool removesFeature = false;
        int buildTime = 3;
        int maintenance = 0;
        std::vector<std::string> abilities;
    };
    
    struct BuildingData {
        std::string name;
        BuildingType type;
        int cost = 0;
        int faithCost = 0;
        int maintenance = 0;
        int production = 0;
        int food = 0;
        int gold = 0;
        int science = 0;
        int culture = 0;
        int faith = 0;
        int happiness = 0;
        int greatPersonPoints = 0;
        std::string greatPersonType;
        std::string requiredTech;
        std::vector<std::string> requiredBuildings;
        bool isWonder = false;
        bool isNationalWonder = false;
        bool isProject = false;
        std::vector<std::string> abilities;
        std::string description;
        int era = 0;

        // Upstream Building fields (Buildings.json in later Unciv versions)
        bool resourceRequired = false;
        // 48f56e2e8 renamed resourceRequired to resourceBoostingBuilding and
        // added buildings that may only be built once the civilization owns a
        // certain resource (factories need coal).
        bool resourceBoostingBuilding = false;
        std::vector<std::string> requiredNearbyImprovedResources;
        std::string cannotBeBuiltWith;
        int hurryCostModifier = 0;
        std::string requiredResource;
        std::string requiredBuilding;
        std::string requiredBuildingInAllCities;
        std::string providesFreeBuilding;
        int freeTechs = 0;
        // Upstream Building.unique (ec5a20185)
        std::string unique;
        int newTileCostReduction = 0;
        // fe31e4121: how much experience a soldier carries out of a city that
        // has trained him - a barracks, an armory, a military base.
        int xpForNewUnits = 0;
        // 5fa9ad064: walls, and every wall after them, add to the strength and
        // the health of the city that raised them.
        int cityStrength = 0;
        int cityHealth = 0;
        FullStats percentStatBonus;
        // f30ade602: how many specialists of each kind the building houses.
        FullStats specialistSlots;
        FullStats resourceBonusStats;
    };
    
    struct UnitData {
        std::string name;
        UnitType type;
        UnitDomain domain;
        UnitCombatClass combatClass;
        int movement = 2;
        int combatStrength = 0;
        int rangedCombatStrength = 0;
        int range = 0;
        int sight = 2;
        int cost = 0;
        int faithCost = 0;
        // f30ade602: what buying the unit outright costs extra, and whether it is
        // only ever gained otherwise (great people).
        int hurryCostModifier = 0;
        bool unbuildable = false;
        int strategicResource = -1;
        int strategicResourceQuantity = 0;
        // 8b748384a: a unit may carry abilities of its own, and it may ask for a
        // resource the civilization has to own before it can be raised - horses
        // before a chariot archer can be built at all.
        std::vector<std::string> uniques;
        std::string requiredResource;
        // 2d302ea2d: the kind of unit this is - melee, archery, mounted or siege -
        // spelled the way Units.json spells it.
        std::string unitCategory;
        std::vector<std::string> requiredTech;
        // 1b2fa7317: the technology that leaves a unit behind, and the unit that
        // takes its place - Units.json spells both out, the first one only now
        // means anything (ObsoleteTech used to sit in the file unused).
        std::string obsoleteTech;
        std::string upgradesTo;
        std::vector<std::string> requiredBuildings;
        std::vector<std::string> abilities;
        std::vector<std::string> promotions;
        bool isCivilian = false;
        int buildCharges = 0;
        int spreadCharges = 0;
        int digCharges = 0;
        std::string description;
        int era = 0;
    };
    
    // f7e7506b7: social policies - a branch is a policy of its own that holds
    // the policies inside it, and every branch ends with a "X Complete" policy.
    struct PolicyData {
        std::string name;
        std::string description;
        std::string branch;
        int row = 0;
        int column = 0;
        std::vector<std::string> requiredPolicies;
    };

    struct PolicyBranchData : PolicyData {
        std::vector<PolicyData> policies;
    };

    // 06c68302c: how hard the game is, is read out of a json of its own - every
    // difficulty has numbers for what a city grumbles about, what research
    // costs, and what the other civilizations get away with. The ai* numbers are
    // read and kept for the day there are other civilizations to apply them to;
    // a game in the port holds one civilization, which is the player's own.
    struct DifficultyData {
        std::string name;
        int baseHappiness = 0;
        float researchCostModifier = 1.0f;
        float unhappinessModifier = 1.0f;
        // 8b259a3db: and how much of that grumbling another fellow's cities are
        // spared - the harder the game, the less his crowded cities trouble him.
        float aiUnhappinessModifier = 1.0f;
        float aiCityGrowthModifier = 1.0f;
        float aiUnitMaintainanceModifier = 1.0f;
        float aiConstructionModifier = 1.0f;
        std::vector<std::string> aiFreeTechs;
    };

    struct TechnologyData {
        std::string name;
        TechnologyType type;
        int cost = 0;
        int era = 0;
        std::vector<std::string> prerequisites;
        std::vector<std::string> enablesUnits;
        std::vector<std::string> enablesBuildings;
        std::vector<std::string> enablesImprovements;
        std::vector<std::string> abilities;
        std::string description;
    };
    
    struct PromotionData {
        std::string name;
        std::string effect;
        std::vector<std::string> prerequisites;
        std::vector<std::string> unitTypes;
        std::vector<std::string> uniques;
    };

    // Data maps
    std::unordered_map<std::string, TerrainData> terrains;
    std::unordered_map<std::string, FeatureData> features;
    std::unordered_map<std::string, ResourceData> resources;
    std::unordered_map<std::string, ImprovementData> improvements;
    std::unordered_map<std::string, BuildingData> buildings;
    std::unordered_map<std::string, UnitData> units;
    std::unordered_map<std::string, TechnologyData> technologies;
    std::unordered_map<std::string, PolicyBranchData> policyBranches;
    std::unordered_map<std::string, PromotionData> promotions;
    std::unordered_map<std::string, std::string> civilizations;
    std::unordered_map<std::string, std::string> leaders;
    // c6ebb733a: the names a civilization calls its cities, in the order they are
    // founded. Kept by civilization name so that each civ founds its own Athens
    // rather than everybody borrowing one list.
    // 94eb7198e: fifteen names were not enough for a player who keeps founding
    // cities - every civilization now carries thirty in its json.
    // 1227a47ea: and Russia, Rome and Arabia join them with lists of their own,
    // so a game begun as one of them names its cities in that tongue too.
    std::unordered_map<std::string, std::vector<std::string>> civilizationCities;
    // 53e332e9e: the tutorials live in Tutorials.json now, one entry per lesson
    // - every lesson is a handful of paragraphs, each of them several lines.
    std::unordered_map<std::string, std::vector<std::string>> tutorials;
    // 06c68302c: the difficulties, by the name the player picks them by -
    // "Chieftain", "King" and so on.
    std::unordered_map<std::string, DifficultyData> difficulties;
    
    // Load from JSON files
    bool loadFromDirectory(const std::string& path);
    bool loadTerrains(const std::string& file);
    bool loadFeatures(const std::string& file);
    bool loadResources(const std::string& file);
    bool loadImprovements(const std::string& file);
    bool loadBuildings(const std::string& file);
    bool loadUnits(const std::string& file);
    bool loadTechnologies(const std::string& file);
    bool loadCivilizations(const std::string& file);
    
    // Getters
    const TerrainData* getTerrain(const std::string& name) const;
    const FeatureData* getFeature(const std::string& name) const;
    const ResourceData* getResource(const std::string& name) const;
    const ImprovementData* getImprovement(const std::string& name) const;
    const BuildingData* getBuilding(const std::string& name) const;
    const UnitData* getUnit(const std::string& name) const;
    const TechnologyData* getTechnology(const std::string& name) const;
    // 06c68302c: which numbers go with a difficulty the player named.
    const DifficultyData* getDifficulty(const std::string& name) const;
    
    // Singleton
    static Database& instance() {
        static Database db;
        return db;
    }
    
private:
    Database() = default;
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
};

} // namespace unciv