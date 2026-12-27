#include "models/GameBasics.hpp"
#include "models/Terrain.hpp"
#include "models/TileImprovement.hpp"
#include "models/TileResource.hpp"
#include "models/Building.hpp"
#include "models/Technology.hpp"
#include "models/Unit.hpp"
#include "data/Database.hpp"

namespace unciv {

GameBasics& GameBasics::instance() {
    static GameBasics instance;
    return instance;
}

bool GameBasics::loadFromDirectory(const std::string& path) {
    Database& db = Database::instance();
    if (!db.loadFromDirectory(path)) {
        return false;
    }
    
    // Load terrains
    for (const auto& [name, data] : db.terrains) {
        auto terrain = std::make_unique<Terrain>(name);
        terrain->name = data.name;
        terrain->food = data.food;
        terrain->production = data.production;
        terrain->gold = data.gold;
        terrain->movement = data.movementCost;
        terrain->water = data.water;
        terrain->defenceBonus = data.defenceBonus;
        terrains[name] = std::move(terrain);
    }
    
    // Load terrain features into the same map - upstream keeps them in
    // GameBasics.Terrains as well, and TileInfo.getTerrainFeature() looks them
    // up by name. Forest, Jungle and Marsh cannot be improved until cleared.
    for (const auto& [name, data] : db.features) {
        auto feature = std::make_unique<Terrain>(name);
        feature->name = data.name;
        // c4736f046: and which kinds of ground it will grow on.
        feature->occursOn = data.validTerrains;
        feature->movement = data.movementCost;
        feature->defenceBonus = data.defenceBonus;
        feature->water = !data.passable && data.name.find("FEATURE_ICE") == 0;
        feature->impassable = !data.passable;
        feature->unbuildable = name == "FEATURE_FOREST" || name == "FEATURE_JUNGLE" ||
                               name == "FEATURE_MARSH";
        feature->removeTech = data.removeTech;
        feature->removeTime = data.removeTime;
        feature->removeProduction = data.removeProduction;
        terrains[name] = std::move(feature);
    }

    // Load improvements
    for (const auto& [name, data] : db.improvements) {
        auto improvement = std::make_unique<TileImprovement>(name);
        improvement->name = data.name;
        improvement->food = data.food;
        improvement->production = data.production;
        improvement->gold = data.gold;
        improvement->science = data.science;
        improvement->culture = data.culture;
        improvement->faith = data.faith;
        improvement->time = data.buildTime;
        improvement->maintenance = data.maintenance;
        // befb0561b: without the terrain/feature lists and the required tech an
        // improvement could be built anywhere, which is what CanBuildImprovement
        // asks about - and what the automated worker relies on.
        improvement->terrains = data.validTerrains;
        improvement->features = data.validFeatures;
        improvement->resources = data.validResources;
        improvement->requiredTech = data.requiredTech;
        improvement->removesFeature = data.removesFeature;
        improvement->abilities = data.abilities;
        improvements[name] = std::move(improvement);
    }
    
    // Load resources
    for (const auto& [name, data] : db.resources) {
        auto resource = std::make_unique<TileResource>(name);
        resource->name = data.name;
        resource->resourceClass = data.type;
        // c4736f046: where it is found decides where it may be scattered.
        resource->terrains = data.validTerrains;
        resource->features = data.validFeatures;
        resource->food = data.food;
        resource->production = data.production;
        resource->gold = data.gold;
        resource->science = data.science;
        resource->culture = data.culture;
        resource->faith = data.faith;
        resource->happiness = data.happiness;
        resource->requiredTech = data.requiredTech;
        // 45111d89e: the technology that reveals this resource on the map, so
        // researching it can be announced.
        resource->revealedBy = data.requiredTech;
        resource->improvement = data.improvement;
        resource->building = data.building;
        resource->quantity = data.quantity;
        resources[name] = std::move(resource);
    }
    
    // Load buildings
    for (const auto& [name, data] : db.buildings) {
        auto building = std::make_unique<Building>(name);
        building->name = name;
        building->description = data.description;
        building->cost = data.cost;
        building->faithCost = data.faithCost;
        building->maintenance = data.maintenance;
        building->production = data.production;
        building->food = data.food;
        building->gold = data.gold;
        building->science = data.science;
        building->culture = data.culture;
        building->faith = data.faith;
        building->happiness = data.happiness;
        building->greatPersonPoints = data.greatPersonPoints;
        building->greatPersonType = data.greatPersonType;
        building->requiredTech = data.requiredTech;
        building->requiredBuildings = data.requiredBuildings;
        building->wonder = data.isWonder;
        building->isNationalWonder = data.isNationalWonder;
        building->isProject = data.isProject;
        building->abilities = data.abilities;
        building->era = data.era;

        building->resourceRequired = data.resourceRequired;
        building->resourceBoostingBuilding = data.resourceBoostingBuilding;
        building->requiredNearbyImprovedResources = data.requiredNearbyImprovedResources;
        building->requiredResource = data.requiredResource;
        building->cannotBeBuiltWith = data.cannotBeBuiltWith;
        building->hurryCostModifier = data.hurryCostModifier;
        building->requiredBuilding = data.requiredBuilding;
        building->requiredBuildingInAllCities = data.requiredBuildingInAllCities;
        building->providesFreeBuilding = data.providesFreeBuilding;
        building->freeTechs = data.freeTechs;
        building->newTileCostReduction = data.newTileCostReduction;
        building->unique = data.unique;
        // 17e440d55 and bd4e358bd gave every building an icon of its own, so that
        // a player knows a granary by its picture; e71d40140 went on to put a
        // wonder's own words back in the tech screen where they had been lost.
        // The port draws no pictures and reads its buildings by name, so the
        // icons these commits added travel with them unseen.
        // fe31e4121: men come out of some cities readier than others.
        building->xpForNewUnits = data.xpForNewUnits;
        // 5fa9ad064: and some cities are harder to take than others.
        building->cityStrength = data.cityStrength;
        building->cityHealth = data.cityHealth;
        building->percentStatBonus = data.percentStatBonus;
        building->specialistSlots = data.specialistSlots;
        building->resourceBonusStats = data.resourceBonusStats;
        buildings[name] = std::move(building);
    }
    
    // Load social policies (f7e7506b7)
    for (const auto& [name, data] : db.policyBranches) {
        PolicyBranch branch;
        branch.name = data.name;
        branch.description = data.description;
        branch.row = data.row;
        branch.column = data.column;
        branch.requiredPolicies = data.requiredPolicies;
        // A branch is its own opener (f7e7506b7: branch.branch = branch.name).
        branch.branch = data.name;
        for (const auto& policyData : data.policies) {
            Policy policy;
            policy.name = policyData.name;
            policy.description = policyData.description;
            policy.branch = policyData.branch;
            policy.row = policyData.row;
            policy.column = policyData.column;
            policy.requiredPolicies = policyData.requiredPolicies;
            // f7e7506b7: a policy that names no requirement is opened by the
            // branch itself - nobody adopts Aristocracy before Tradition.
            if (policy.requiredPolicies.empty())
                policy.requiredPolicies.push_back(branch.name);
            branch.policies.push_back(policy);
            Policies[policy.name] = policy;
        }
        PolicyBranches[name] = branch;
        Policies[name] = branch;
    }

    // Load units - a unit is a construction too, so it is keyed by the name the
    // city asks for (f30ade602).
    for (const auto& [name, data] : db.units) {
        auto unit = std::make_unique<Unit>(name, 0, 0, 0);
        unit->cost = data.cost;
        unit->hurryCostModifier = data.hurryCostModifier;
        unit->unbuildable = data.unbuildable;
        unit->movement = data.movement;
        unit->unitDescription = data.description;
        unit->buildCharges = data.buildCharges;
        unit->spreadCharges = data.spreadCharges;
        unit->promotions = data.promotions;
        // bd1a191b1: whether a unit fights, and how, is in the json as well -
        // anything without either strength is a civilian.
        unit->strength = data.combatStrength > 0 ? data.combatStrength : 1;
        unit->rangedStrength = data.rangedCombatStrength;
        // b59e235df: and how far he can shoot.
        // dd3d4b605: the Archer is the first unit that carries a bow, which is
        // what the range above is for. The port's Units.json lists him with the
        // strengths and tech he ended up with rather than the weak ones of that
        // commit, so nothing needs adding here - only the icon it also ships.
        // 4de9ee106: upstream gave the Warrior a strength of 2 here - early days.
        // The port's Units.json carries the finished numbers from the start, so
        // nothing changes; only the padding of the city button in that commit is
        // a drawing matter (see WorldTileGroup::updateCity).
        unit->range = data.range;
        // 2d302ea2d: what sort of unit this is is written in Units.json now -
        // whether it rides, whether it shoots, whether it is a siege engine.
        // Anything without it is sorted by what it can do, the way it always was.
        if (!data.unitCategory.empty())
            unit->unitType = unitCategoryFromName(data.unitCategory);
        else
            unit->unitType = data.isCivilian ? UnitCategory::Civilian
                           : (data.rangedCombatStrength > 0 ? UnitCategory::Ranged
                                                            : UnitCategory::Melee);
        // 8b748384a: the abilities of a unit travel with it, so that whoever
        // moves it and whoever fights it can ask about them.
        unit->uniques = data.uniques;
        // 40db822a7: how far it walks in a turn is how far its kind walks plus
        // every ability that reads "one tile further", which is why this waits
        // for the abilities above.
        unit->maxMoves = unit->GetMaxMovement();
        unit->movesLeft = (float)unit->maxMoves;
        unit->requiredResource = data.requiredResource;
        unit->requiredTech = data.requiredTech;
        unit->sight = data.sight > 0 ? data.sight : 2;
        // 1b2fa7317: and what retires the unit, and what takes its place.
        unit->obsoleteTech = data.obsoleteTech;
        unit->upgradesTo = data.upgradesTo;
        unit->updateUniques();
        units[name] = std::move(unit);
    }

    // Load technologies
    // 4280df329: the last of the pictures arrived, so that from this commit on
    // every technology has one and no button in the tree is left with a name
    // alone. This loader takes only what the rules ask for - the price, the era
    // and what must be known first - and draws nothing.
    for (const auto& [name, data] : db.technologies) {
        auto tech = std::make_unique<Technology>(name);
        tech->cost = data.cost;
        tech->era = data.era;
        tech->prerequisites = data.prerequisites;
        technologies[name] = std::move(tech);
    }

    // 53e332e9e: the tutorials are plain text, so they are taken as they are.
    // 6af4e20d3: they were moved out of the translations into a file of their
    // own, so that a language no longer has to carry them; a2b730a27 then put
    // pictures beside the words for "tile clicked" and "unit selected". The port
    // reads whichever file the database hands it and shows no pictures.
    tutorials = db.tutorials;

    // Load unit promotions (833760ab3).
    promotions.clear();
    for (const auto& [name, data] : db.promotions) {
        Promotion promo;
        promo.name = data.name;
        promo.effect = data.effect;
        promo.prerequisites = data.prerequisites;
        promo.unitTypes = data.unitTypes;
        promo.uniques = data.uniques;
        promotions[name] = std::move(promo);
    }

    // c6ebb733a: which civilization has which leaders, and which names it gives
    // its cities.
    // 056a42837: every civilization gets a primary and secondary colour for
    // borders, city banners, and unit badges.
    civilizations = db.civilizations;
    leaders = db.leaders;
    civilizationCities = db.civilizationCities;
    civilizationLeaders.clear();
    for (const auto& [type, leader] : db.civilizations) {
        if (type == "CIVILIZATION_BARBARIAN") continue;
        std::string display = type;
        const std::string prefix = "CIVILIZATION_";
        if (display.rfind(prefix, 0) == 0) display = display.substr(prefix.size());
        bool cap = true;
        for (char& ch : display) {
            if (ch == '_') { ch = ' '; cap = true; }
            else if (cap) { ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch))); cap = false; }
            else { ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); }
        }
        civilizationLeaders[display] = leader;
    }
    civilizationColors = {
        {"Babylon",  {"#3b82f6", "#dbeafe"}},
        {"Rome",     {"#8b5cf6", "#fde047"}},
        {"Greece",   {"#06b6d4", "#ecfeff"}},
        {"Egypt",    {"#eab308", "#7c2d12"}},
        {"England",  {"#dc2626", "#fef2f2"}},
        {"France",   {"#2563eb", "#fef08a"}},
        {"Germany",  {"#64748b", "#f1f5f9"}},
        {"Russia",   {"#ea580c", "#1c1917"}},
        {"China",    {"#10b981", "#ecfdf5"}},
        {"Japan",    {"#f43f5e", "#ffffff"}},
        {"India",    {"#22c55e", "#fef08a"}},
        {"America",  {"#1d4ed8", "#f8fafc"}},
        {"Arabia",   {"#16a34a", "#fde047"}},
        {"Persia",   {"#d97706", "#fef3c7"}},
        {"Carthage", {"#7c3aed", "#f5f3ff"}},
        {"Aztec",    {"#b91c1c", "#bbf7d0"}},
        {"Songhai",  {"#c2410c", "#fef3c7"}},
        {"Ottoman",  {"#0d9488", "#f0fdfa"}},
        {"Brazil",   {"#15803d", "#fde047"}},
        {"Korea",    {"#0284c7", "#e0f2fe"}},
    };

    return true;
}

std::vector<std::string> GameBasics::tutorialTexts(const std::string& tutorialName) const {
    const auto it = tutorials.find(tutorialName);
    if (it == tutorials.end()) return {};
    return it->second;
}

} // namespace unciv