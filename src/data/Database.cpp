#include "data/Database.hpp"
#include "data/JsonLoader.hpp"
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>

namespace unciv {

// JsonLoader implementation
JsonLoader::JsonLoader() {}

bool JsonLoader::load(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "Failed to open JSON file: " << path << std::endl;
        return false;
    }
    
    try {
        file >> json;
        return true;
    } catch (const nlohmann::json::parse_error& e) {
        std::cerr << "JSON parse error in " << path << ": " << e.what() << std::endl;
        return false;
    }
}

bool JsonLoader::loadFromDirectory(const std::string& dir) {
    bool success = true;
    success &= load(dir + "/Buildings.json");
    success &= load(dir + "/Techs.json");
    success &= load(dir + "/Terrains.json");
    success &= load(dir + "/TileImprovements.json");
    success &= load(dir + "/TileResources.json");
    // 53e332e9e: the lessons taught at the start of the game.
    success &= load(dir + "/Tutorials.json");
    return success;
}

nlohmann::json JsonLoader::get(const std::string& key) const {
    auto it = json.find(key);
    if (it != json.end()) return *it;
    return nlohmann::json();
}

nlohmann::json JsonLoader::getAll() const {
    return json;
}

bool JsonLoader::has(const std::string& key) const {
    return json.contains(key);
}

void JsonLoader::clear() {
    json.clear();
}

// Database implementation
bool Database::loadFromDirectory(const std::string& path) {
    bool success = true;
    
    // Load terrain data
    JsonLoader terrainLoader;
    if (terrainLoader.load(path + "/Terrains.json")) {
        for (const auto& item : terrainLoader.getAll()) {
            if (item.is_object()) {
                TerrainData data;
                data.name = item.value("Type", "");
                if (data.name.empty()) continue;
                
                auto yield = item.value("Yield", nlohmann::json::object());
                data.food = yield.value("Food", 0);
                data.production = yield.value("Production", 0);
                data.gold = yield.value("Gold", 0);
                data.movementCost = item.value("Movement", 1);
                data.passable = !item.value("Impassable", false);
                data.water = item.value("Water", false);
                data.defenceBonus = item.value("DefenceBonus", 0.0f);
                data.validFeatures = item.value("Features", std::vector<std::string>());
                data.validResources = item.value("Resources", std::vector<std::string>());
                data.validImprovements = item.value("Improvements", std::vector<std::string>());
                terrains[data.name] = data;
            }
        }
    } else {
        std::cerr << "Failed to load Terrains.json" << std::endl;
        success = false;
    }
    
    // Load feature data
    JsonLoader featureLoader;
    if (featureLoader.load(path + "/Features.json")) {
        for (const auto& item : featureLoader.getAll()) {
            if (item.is_object()) {
                FeatureData data;
                data.name = item.value("Type", "");
                if (data.name.empty()) continue;
                
                auto yield = item.value("Yield", nlohmann::json::object());
                data.food = yield.value("Food", 0);
                data.production = yield.value("Production", 0);
                data.gold = yield.value("Gold", 0);
                data.science = yield.value("Science", 0);
                data.culture = yield.value("Culture", 0);
                data.faith = yield.value("Faith", 0);
                data.movementCost = item.value("Movement", 0);
                data.passable = !item.value("Impassable", false);
                data.defenceBonus = item.value("DefenceBonus", 0.0f);
                data.validTerrains = item.value("Terrains", std::vector<std::string>());
                data.removeTech = item.value("RemoveTech", "");
                data.removeTime = item.value("RemoveTime", 0);
                if (item.contains("RemoveYield") && item["RemoveYield"].is_object()) {
                    data.removeProduction = item["RemoveYield"].value("Production", 0);
                }
                features[data.name] = data;
            }
        }
    } else {
        std::cerr << "Failed to load Features.json" << std::endl;
        success = false;
    }
    
    // Load resource data
    JsonLoader resourceLoader;
    if (resourceLoader.load(path + "/TileResources.json")) {
        for (const auto& item : resourceLoader.getAll()) {
            if (item.is_object()) {
                ResourceData data;
                data.name = item.value("Type", "");
                if (data.name.empty()) continue;
                
                auto yield = item.value("Yield", nlohmann::json::object());
                data.food = yield.value("Food", 0);
                data.production = yield.value("Production", 0);
                data.gold = yield.value("Gold", 0);
                data.science = yield.value("Science", 0);
                data.culture = yield.value("Culture", 0);
                data.faith = yield.value("Faith", 0);
                data.happiness = item.value("Happiness", 0);
                data.validTerrains = item.value("Terrains", std::vector<std::string>());
                data.validFeatures = item.value("Features", std::vector<std::string>());
                data.requiredTech = item.value("TechReveal", "");
                data.improvement = item.value("Improvement", "");
                // The class decides whether a resource feeds everybody (Bonus),
                // pleases them (Luxury) or builds an army (Strategic). Civ5 spells
                // it RESOURCECLASS_LUXURY and so on.
                const std::string resourceClass = item.value("ResourceClass", "");
                if (resourceClass == "RESOURCECLASS_BONUS") data.type = "Bonus";
                else if (resourceClass == "RESOURCECLASS_LUXURY") data.type = "Luxury";
                else if (resourceClass == "RESOURCECLASS_STRATEGIC") data.type = "Strategic";
                else data.type = item.value("type", data.type);
                data.building = item.value("Building", item.value("building", ""));
                data.quantity = item.value("Quantity", 1);
                resources[data.name] = data;
            }
        }
    } else {
        std::cerr << "Failed to load TileResources.json" << std::endl;
        success = false;
    }
    
    // Load improvement data
    JsonLoader improvementLoader;
    if (improvementLoader.load(path + "/TileImprovements.json")) {
        for (const auto& item : improvementLoader.getAll()) {
            if (item.is_object()) {
                ImprovementData data;
                data.name = item.value("Type", "");
                if (data.name.empty()) continue;
                
                auto yield = item.value("Yield", nlohmann::json::object());
                data.food = yield.value("Food", 0);
                data.production = yield.value("Production", 0);
                data.gold = yield.value("Gold", 0);
                data.science = yield.value("Science", 0);
                data.culture = yield.value("Culture", 0);
                data.faith = yield.value("Faith", 0);
                data.validTerrains = item.value("Terrains", std::vector<std::string>());
                data.validFeatures = item.value("Features", std::vector<std::string>());
                data.validResources = item.value("Resources", std::vector<std::string>());
                data.requiredTech = item.value("Tech", "");
                data.removesFeature = item.value("RemoveFeature", false);
                data.buildTime = item.value("Time", 3);
                data.maintenance = item.value("Maintenance", 0);
                data.abilities = item.value("Abilities", std::vector<std::string>());
                improvements[data.name] = data;
            }
        }
    } else {
        std::cerr << "Failed to load TileImprovements.json" << std::endl;
        success = false;
    }
    
    // Load building data
    JsonLoader buildingLoader;
    if (buildingLoader.load(path + "/Buildings.json")) {
        for (const auto& item : buildingLoader.getAll()) {
            if (item.is_object()) {
                BuildingData data;
                data.name = item.value("Type", "");
                if (data.name.empty()) continue;
                
                data.cost = item.value("Cost", 0);
                data.faithCost = item.value("FaithCost", 0);
                data.maintenance = item.value("Maintenance", 0);
                
                auto yield = item.value("Yield", nlohmann::json::object());
                data.production = yield.value("Production", 0);
                data.food = yield.value("Food", 0);
                data.gold = yield.value("Gold", 0);
                data.science = yield.value("Science", 0);
                data.culture = yield.value("Culture", 0);
                data.faith = yield.value("Faith", 0);
                data.happiness = item.value("Happiness", 0);
                data.greatPersonPoints = item.value("GreatPersonPoints", 0);
                data.greatPersonType = item.value("GreatPersonType", "");
                
                // Upstream Buildings.json spells these RequiredTech/RequiredBuilding
                // (single strings); the Civ5 derived files use PrereqTech lists.
                if (item.contains("RequiredTech")) data.requiredTech = item["RequiredTech"];
                else {
                    auto pre = item.value("PrereqTech", nlohmann::json::array());
                    if (pre.is_array()) {
                        if (!pre.empty()) data.requiredTech = pre[0];
                    } else data.requiredTech = pre;
                }
                if (item.contains("RequiredBuilding")) data.requiredBuilding = item["RequiredBuilding"];
                else {
                    auto pre = item.value("PrereqBuilding", nlohmann::json::array());
                    if (pre.is_array()) { if (!pre.empty()) data.requiredBuilding = pre[0]; }
                    else data.requiredBuilding = pre;
                }
                // A building may list several prerequisites; a single name (or the
                // empty Civ5 spelling) is just a list of one.
                {
                    auto pre = item.value("PrereqBuilding", nlohmann::json::array());
                    if (pre.is_array()) {
                        for (const auto& entry : pre)
                            if (entry.is_string()) data.requiredBuildings.push_back(entry.get<std::string>());
                    } else if (pre.is_string()) {
                        const std::string single = pre.get<std::string>();
                        if (!single.empty()) data.requiredBuildings.push_back(single);
                    }
                }
                data.requiredBuildingInAllCities = item.value("RequiredBuildingInAllCities", "");
                // Every wonder comes with a picture of itself for the day it is
                // finished; the key is written into every entry of the file,
                // empty for the buildings that are no wonder at all - so it is
                // the picture being there, not the key, that makes one.
                const std::string splash = item.value("WonderSplashImage", "");
                data.isWonder = item.value("IsWonder", !splash.empty());
                data.isNationalWonder = item.value("NationalWonder", false);
                data.isProject = item.value("Project", false);
                data.abilities = item.value("Abilities", std::vector<std::string>());
                data.description = item.value("Description", "");
                data.era = item.value("Era", 0);

                if (item.contains("ResourceRequired") && item["ResourceRequired"].is_boolean()) {
                    data.resourceRequired = item["ResourceRequired"].get<bool>();
                } else {
                    data.resourceRequired = false;
                }
                data.resourceBoostingBuilding =
                    item.value("ResourceBoostingBuilding", data.resourceRequired);
                if (item.contains("ResourceRequired") && item["ResourceRequired"].is_string()) {
                    data.requiredResource = item["ResourceRequired"].get<std::string>();
                } else {
                    data.requiredResource = item.value("RequiredResource", "");
                }
                data.requiredNearbyImprovedResources = item.value(
                    "RequiredNearbyImprovedResources", std::vector<std::string>());
                if (data.requiredNearbyImprovedResources.empty())
                    data.requiredNearbyImprovedResources =
                        item.value("requiredNearbyImprovedResources", std::vector<std::string>());
                data.cannotBeBuiltWith = item.value("CannotBeBuiltWith", "");
                data.hurryCostModifier = item.value("HurryCostModifier", 0);
                data.providesFreeBuilding = item.value("ProvidesFreeBuilding", "");
                data.freeTechs = item.value("FreeTechs", 0);
                data.unique = item.value("Unique", item.value("unique", ""));
                data.newTileCostReduction = item.value("NewTileCostReduction", 0);
                // fe31e4121: written either the way the upstream file spells it
                // or the way every other key here is spelled.
                data.xpForNewUnits =
                    item.value("XpForNewUnits", item.value("xpForNewUnits", 0));
                // 5fa9ad064: written either the way the upstream file spells it
                // or the way every other key here is spelled.
                data.cityStrength = item.value("CityStrength", item.value("cityStrength", 0));
                data.cityHealth = item.value("CityHealth", item.value("cityHealth", 0));
                if (item.contains("SpecialistSlots")) {
                    const auto& slots = item["SpecialistSlots"];
                    data.specialistSlots.food = slots.value("Food", 0);
                    data.specialistSlots.production = slots.value("Production", 0);
                    data.specialistSlots.gold = slots.value("Gold", 0);
                    data.specialistSlots.science = slots.value("Science", 0);
                    data.specialistSlots.culture = slots.value("Culture", 0);
                    data.specialistSlots.faith = slots.value("Faith", 0);
                    data.specialistSlots.happiness = slots.value("Happiness", 0);
                }
                if (item.contains("PercentStatBonus")) {
                    const auto& bonus = item["PercentStatBonus"];
                    data.percentStatBonus.food = bonus.value("Food", 0);
                    data.percentStatBonus.production = bonus.value("Production", 0);
                    data.percentStatBonus.gold = bonus.value("Gold", 0);
                    data.percentStatBonus.science = bonus.value("Science", 0);
                    data.percentStatBonus.culture = bonus.value("Culture", 0);
                    data.percentStatBonus.faith = bonus.value("Faith", 0);
                    data.percentStatBonus.happiness = bonus.value("Happiness", 0);
                }
                if (item.contains("ResourceBonusStats")) {
                    const auto& bonus = item["ResourceBonusStats"];
                    data.resourceBonusStats.food = bonus.value("Food", 0);
                    data.resourceBonusStats.production = bonus.value("Production", 0);
                    data.resourceBonusStats.gold = bonus.value("Gold", 0);
                    data.resourceBonusStats.science = bonus.value("Science", 0);
                    data.resourceBonusStats.culture = bonus.value("Culture", 0);
                    data.resourceBonusStats.faith = bonus.value("Faith", 0);
                    data.resourceBonusStats.happiness = bonus.value("Happiness", 0);
                }
                
                buildings[data.name] = data;
            }
        }
    } else {
        std::cerr << "Failed to load Buildings.json" << std::endl;
        success = false;
    }
    
    // Load unit data
    JsonLoader unitLoader;
    if (unitLoader.load(path + "/Units.json")) {
        for (const auto& item : unitLoader.getAll()) {
            if (item.is_object()) {
                UnitData data;
                // Upstream's Units.json has no Type, it names a unit by what the
                // player calls it; the Civ5 derived files keep both.
                data.name = item.value("Name", item.value("Type", ""));
                if (data.name.empty()) continue;
                
                data.domain = UnitDomain::LAND;
                data.combatClass = UnitCombatClass::MELEE;
                data.movement = item.value("Moves", 2);
                data.combatStrength = item.value("Combat", 0);
                data.rangedCombatStrength = item.value("RangedCombat", 0);
                data.range = item.value("Range", 0);
                data.sight = item.value("Visibility", 2);
                data.cost = item.value("Cost", 0);
                data.faithCost = item.value("FaithCost", 0);
                data.strategicResource = item.value("StrategicResource", -1);
                // 8b748384a: the abilities a unit carries, and the resource the
                // civilization has to own to build it.
                data.requiredResource = item.value("RequiredResource", "");
                // 2d302ea2d: the kind of unit this is, which decides who it
                // fights well against and who it fights badly.
                data.unitCategory = item.value("UnitType", "");
                data.strategicResourceQuantity = item.value("StrategicResourceQuantity", 0);
                // Upstream's own json files spell the prerequisite as a single
                // name ("PrereqTech":"TECH_ARCHERY"), the Civ5 derived ones use
                // a list - both are accepted (see the buildings above).
                auto readList = [&item](const char* key) {
                    std::vector<std::string> result;
                    if (!item.contains(key)) return result;
                    const auto& value = item[key];
                    if (value.is_array()) {
                        for (const auto& entry : value)
                            if (entry.is_string()) result.push_back(entry.get<std::string>());
                    } else if (value.is_string()) {
                        const std::string single = value.get<std::string>();
                        if (!single.empty()) result.push_back(single);
                    }
                    return result;
                };
                data.requiredTech = readList("PrereqTech");
                data.requiredBuildings = readList("PrereqBuilding");
                data.abilities = item.value("Abilities", std::vector<std::string>());
                data.uniques = readList("Uniques");
                data.promotions = item.value("Promotions", std::vector<std::string>());
                data.isCivilian = data.combatStrength == 0 && data.rangedCombatStrength == 0;
                data.hurryCostModifier = item.value("HurryCostModifier", 0);
                data.unbuildable = item.value("Unbuildable", false);
                data.buildCharges = item.value("BuildCharges", 0);
                data.spreadCharges = item.value("SpreadCharges", 0);
                data.digCharges = item.value("DigCharges", 0);
                data.description = item.value("Description", "");
                data.era = item.value("Era", 0);
                // 1b2fa7317: what retires this unit, and what replaces it.
                data.obsoleteTech = item.value("ObsoleteTech", "");
                data.upgradesTo = item.value("UpgradesTo", "");
                
                units[data.name] = data;
            }
        }
    } else {
        std::cerr << "Failed to load Units.json" << std::endl;
        success = false;
    }
    
    // Load technology data
    JsonLoader techLoader;
    if (techLoader.load(path + "/Techs.json")) {
        for (const auto& item : techLoader.getAll()) {
            if (item.is_object()) {
                TechnologyData data;
                data.name = item.value("Type", "");
                if (data.name.empty()) continue;
                
                data.cost = item.value("Cost", 0);
                data.era = item.value("Era", 0);
                data.prerequisites = item.value("PrereqTechs", std::vector<std::string>());
                data.enablesUnits = item.value("Units", std::vector<std::string>());
                data.enablesBuildings = item.value("Buildings", std::vector<std::string>());
                data.enablesImprovements = item.value("Improvements", std::vector<std::string>());
                data.abilities = item.value("Abilities", std::vector<std::string>());
                data.description = item.value("Description", "");
                technologies[data.name] = data;
            }
        }
    } else {
        std::cerr << "Failed to load Techs.json" << std::endl;
        success = false;
    }
    
    // Load social policies (f7e7506b7). Upstream's Policies.json is a list of
    // branches, each holding the policies inside it.
    JsonLoader policyLoader;
    if (policyLoader.load(path + "/Policies.json")) {
        auto readPolicy = [](const nlohmann::json& item, PolicyData& data) {
            data.name = item.value("name", item.value("Name", ""));
            data.description = item.value("description", item.value("Description", ""));
            data.row = item.value("row", 0);
            data.column = item.value("column", 0);
            if (item.contains("requires")) data.requiredPolicies = item["requires"].get<std::vector<std::string>>();
            else if (item.contains("Requires")) data.requiredPolicies = item["Requires"].get<std::vector<std::string>>();
        };
        for (const auto& branchItem : policyLoader.getAll()) {
            if (!branchItem.is_object()) continue;
            PolicyBranchData branch;
            readPolicy(branchItem, branch);
            if (branch.name.empty()) continue;
            const auto children = branchItem.value("policies", nlohmann::json::array());
            for (const auto& item : children) {
                if (!item.is_object()) continue;
                PolicyData policy;
                readPolicy(item, policy);
                policy.branch = branch.name;
                if (policy.name.empty()) continue;
                branch.policies.push_back(policy);
            }
            policyBranches[branch.name] = branch;
        }
    } else {
        std::cerr << "Failed to load Policies.json" << std::endl;
        success = false;
    }

    // Load civilization data
    JsonLoader civilizationLoader;
    if (civilizationLoader.load(path + "/Civilizations.json")) {
        for (const auto& item : civilizationLoader.getAll()) {
            if (item.is_object()) {
                std::string type = item.value("Type", "");
                if (type.empty()) continue;
                std::string leader = item.value("Leader", "");
                civilizations[type] = leader;
                leaders[leader] = type;
                // c6ebb733a: the list of city names travels with the
                // civilization. It is kept under both its name and its type, so
                // whoever looks it up - by "Babylon" or by CIVILIZATION_BABYLON
                // - finds the same list.
                if (item.contains("Cities") && item["Cities"].is_array()) {
                    std::vector<std::string> cityNames;
                    for (const auto& city : item["Cities"])
                        if (city.is_string()) cityNames.push_back(city.get<std::string>());
                    std::string civName = item.value("Description", type);
                    civilizationCities[type] = cityNames;
                    civilizationCities[civName] = cityNames;
                }
            }
        }
    } else {
        std::cerr << "Failed to load Civilizations.json" << std::endl;
        success = false;
    }

    // 53e332e9e: the tutorials are kept in their own file. Upstream joins the
    // lines of a paragraph with "\r\n" - the port does the same, so that the
    // texts here read the way they do in the original json.
    JsonLoader tutorialLoader;
    if (tutorialLoader.load(path + "/Tutorials.json")) {
        // The file itself is kept alive here - iterating items() of a json that
        // goes away at the end of the line would leave the iterators dangling.
        const nlohmann::json tutorialFile = tutorialLoader.getAll();
        for (const auto& [name, paragraphs] : tutorialFile.items()) {
            std::vector<std::string> texts;
            for (const auto& paragraph : paragraphs) {
                std::string joined;
                if (paragraph.is_array())
                    for (const auto& line : paragraph)
                        joined += (joined.empty() ? "" : "\r\n") + line.get<std::string>();
                else
                    joined = paragraph.get<std::string>();
                texts.push_back(joined);
            }
            tutorials[name] = std::move(texts);
        }
    } else {
        std::cerr << "Failed to load Tutorials.json" << std::endl;
        success = false;
    }

    // 06c68302c: the difficulties, each of them a row of numbers keyed by the
    // name the player knows it by, out of Difficulties.json.
    JsonLoader difficultyLoader;
    if (difficultyLoader.load(path + "/Difficulties.json")) {
        for (const auto& item : difficultyLoader.getAll()) {
            if (!item.is_object()) continue;
            DifficultyData data;
            data.name = item.value("Name", "");
            if (data.name.empty()) continue;
            data.baseHappiness = item.value("BaseHappiness", 0);
            data.researchCostModifier = item.value("ResearchCostModifier", 1.0f);
            data.unhappinessModifier = item.value("UnhappinessModifier", 1.0f);
            data.aiUnhappinessModifier = item.value("AiUnhappinessModifier", 1.0f);
            data.aiCityGrowthModifier = item.value("AiCityGrowthModifier", 1.0f);
            data.aiUnitMaintainanceModifier = item.value("AiUnitMaintainanceModifier", 1.0f);
            data.aiConstructionModifier = item.value("AiConstructionModifier", 1.0f);
            data.aiFreeTechs = item.value("AiFreeTechs", std::vector<std::string>());
            difficulties[data.name] = std::move(data);
        }
    } else {
        std::cerr << "Failed to load Difficulties.json" << std::endl;
        success = false;
    }

    // Unit promotions (optional file so older data directories keep working).
    JsonLoader promotionLoader;
    if (promotionLoader.load(path + "/UnitPromotions.json")) {
        for (const auto& item : promotionLoader.getAll()) {
            if (!item.is_object()) continue;
            PromotionData data;
            data.name = item.value("name", item.value("Name", ""));
            if (data.name.empty()) continue;
            data.effect = item.value("effect", item.value("Effect", ""));
            data.prerequisites = item.value("prerequisites", std::vector<std::string>());
            data.unitTypes = item.value("unitTypes", std::vector<std::string>());
            data.uniques = item.value("uniques", std::vector<std::string>());
            promotions[data.name] = std::move(data);
        }
    }

    return success;
}

// Getters
const Database::TerrainData* Database::getTerrain(const std::string& name) const {
    auto it = terrains.find(name);
    return it != terrains.end() ? &it->second : nullptr;
}

const Database::FeatureData* Database::getFeature(const std::string& name) const {
    auto it = features.find(name);
    return it != features.end() ? &it->second : nullptr;
}

const Database::ResourceData* Database::getResource(const std::string& name) const {
    auto it = resources.find(name);
    return it != resources.end() ? &it->second : nullptr;
}

const Database::ImprovementData* Database::getImprovement(const std::string& name) const {
    auto it = improvements.find(name);
    return it != improvements.end() ? &it->second : nullptr;
}

const Database::BuildingData* Database::getBuilding(const std::string& name) const {
    auto it = buildings.find(name);
    return it != buildings.end() ? &it->second : nullptr;
}

const Database::UnitData* Database::getUnit(const std::string& name) const {
    auto it = units.find(name);
    return it != units.end() ? &it->second : nullptr;
}

const Database::TechnologyData* Database::getTechnology(const std::string& name) const {
    auto it = technologies.find(name);
    return it != technologies.end() ? &it->second : nullptr;
}

const Database::DifficultyData* Database::getDifficulty(const std::string& name) const {
    auto it = difficulties.find(name);
    return it != difficulties.end() ? &it->second : nullptr;
}

} // namespace unciv