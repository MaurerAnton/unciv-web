#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "models/ICivilopedia.hpp"
#include "models/IConstruction.hpp"
#include "models/FullStats.hpp"

namespace unciv {

// Building model - matches original project's Building class
// A construction is anything a city can spend its production on. Buildings
// answer the questions themselves (f30ade602): whether they may be built here,
// what they cost, and what happens the moment they are finished.
class CityBuildings;

class Building : public ICivilopedia, public IConstruction {
public:
    Building() = default;
    Building(const std::string& type);
    
    std::string type;
    std::string name;
    std::string description;
    std::string civilopedia;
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
    // Upstream RequiredTech is a single tech name
    std::string requiredTech;
    std::vector<std::string> requiredBuildings;
    bool wonder = false;

    // Upstream fields (ResourceRequired / RequiredBuilding / uniques)
    bool resourceRequired = false;
    // 561b1b5fd: the city may only build this once one of these resources is
    // actually being worked nearby, and improved (Stable needs a pasture).
    std::vector<std::string> requiredNearbyImprovedResources;
    // 48f56e2e8: "resourceBoostingBuilding" is what resourceRequired became -
    // the building improves tiles with a resource, so it may only be built where
    // that resource is worked. requiredResource is a civilization-wide resource
    // the building needs (a factory needs coal).
    bool resourceBoostingBuilding = false;
    std::string requiredResource;
    // ede3a92c4: a building that cannot stand next to another one (Nuclear Plant
    // vs. Solar Plant), and what it costs to buy outright for gold.
    std::string cannotBeBuiltWith;
    int hurryCostModifier = 0;
    std::string requiredBuilding;
    std::string requiredBuildingInAllCities;
    std::string providesFreeBuilding;
    int freeTechs = 0;
    // Upstream Building.NewTileCostReduction - percentage off the next tile cost
    int newTileCostReduction = 0;
    // Upstream Building.unique - the named special ability (ec5a20185)
    std::string unique;
    // fe31e4121: experience every unit built in this city starts with - fifteen
    // from a barracks, and the same again from each building after it.
    int xpForNewUnits = 0;
    // 5fa9ad064: what its own walls are worth - how much harder the city is to
    // take, and how much more hurt it can swallow before it falls.
    int cityStrength = 0;
    int cityHealth = 0;

    // f30ade602: how many specialists may work here (d81cb8cda uses it).
    FullStats specialistSlots;
    // Percentage / resource bonuses, upstream PercentStatBonus + ResourceBonusStats
    FullStats percentStatBonus;
    FullStats resourceBonusStats;
    bool isNationalWonder = false;
    bool isProject = false;
    std::vector<std::string> abilities;
    int era = 0;
    
    // ICivilopedia interface
    std::string getCivilopediaText() const override;
    std::string getDescription() const override;
    // ede3a92c4: buying a building outright costs this much gold.
    int getGoldCost() const override;
    // f7e7506b7: what the building really gives - its own yields plus whatever a
    // social policy adds on top of them.
    FullStats getStats() const;

    // Upstream names a building the way the player reads it ("Stock Market"),
    // the files this port reads spell it BUILDING_STOCK_MARKET, so anything that
    // compares against a readable name asks for one here.
    std::string displayName() const;
    static std::string DisplayName(const std::string& typeName);
    // f30ade602: production cost and gold cost are what a construction is asked
    // for - a building simply costs its production cost to build.
    int getProductionCost() const override;
    // f30ade602: everything that decides whether this may be built moved here
    // from CityBuildings::CanBuild.
    bool isBuildable(CityBuildings* constructions) const override;
    // f30ade602: what finishing this building does - free buildings, free techs,
    // golden ages, or adding a part to the spaceship.
    void postBuildEvent(CityBuildings* constructions) const override;
    // 6a73c3f37: the picker screen shows what the building does, not what it
    // costs and requires - the player picked it from a list of buildable ones.
    std::string getDescription(bool forBuildingPickerScreen) const;
    std::string getName() const override;
    std::string getType() const override;
    int getEra() const override;
    bool isWonder() const override;
    nlohmann::json toJson() const override;
    
    // Serialization
    static std::unique_ptr<Building> fromJson(const nlohmann::json& j);
};

} // namespace unciv