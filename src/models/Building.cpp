#include <cmath>
#include <sstream>
#include "models/Building.hpp"
#include "models/DisplayName.hpp"
#include "models/CityBuildings.hpp"
#include "models/CityInfo.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/GameBasics.hpp"
#include "models/TileInfo.hpp"
#include "models/TileResource.hpp"
#include "game/UnCivGame.hpp"

namespace unciv {

namespace {
// Upstream asks CivilizationInfo.current() wherever it needs the policies the
// player has adopted - the port keeps the running game in UnCivGame::Current.
const CivilizationInfo* currentCivilization() {
    const game::UnCivGame* game = game::UnCivGame::Current;
    return game ? game->civInfo : nullptr;
}
} // namespace

Building::Building(const std::string& type) : type(type) {}

// 8d2edfefc: upstream builds this text from the stats and the policies every
// time it is asked for, and used to hand that list around as a sequence - the
// commit turned those into sets and left the text itself alone. What the port
// shows is what BasicHelp read out of the jsons, which is the finished sentence.
std::string Building::getCivilopediaText() const {
    return civilopedia;
}

std::string Building::getDescription() const {
    return description;
}

int Building::getGoldCost() const {
    // Upstream rounds the cost down to a multiple of ten so that the price a
    // player sees looks like a price and not like a formula.
    double price = std::pow(30.0 * getProductionCost(), 0.75) * (1 + hurryCostModifier / 100.0);
    // f7e7506b7: Mercantilism and Patronage make buying outright cheaper.
    const CivilizationInfo* civ = currentCivilization();
    if (civ && civ->hasPolicy("Mercantilism")) price *= 0.75;
    if (civ && civ->hasPolicy("Patronage")) price *= 0.5;
    return (int)std::floor(price / 10.0) * 10;
}

int Building::getProductionCost() const {
    // f7e7506b7: Piety makes culture buildings cheaper to build.
    const CivilizationInfo* civ = currentCivilization();
    if (!isWonder() && culture != 0 && civ && civ->hasPolicy("Piety"))
        return (int)(cost * 0.85);
    return cost;
}

bool Building::isBuildable(CityBuildings* constructions) const {
    if (!constructions) return false;
    CityInfo* city = constructions->GetCity();
    CivilizationInfo* civInfo = city ? city->civInfo : nullptr;
    CityBuildings* thisConstructions = constructions;
    if (constructions->IsBuilt(name)) return false;

    // 561b1b5fd: a stable needs a pasture with horses, sheep or cattle in the
    // city's range - the resource has to be worked, not merely be there.
    if (!requiredNearbyImprovedResources.empty() ||
        resourceBoostingBuilding || resourceRequired) {
        bool containsResourceWithImprovement = false;
        if (city) {
            for (const TileInfo* tile : city->GetTilesInRange()) {
                if (!tile) continue;
                TileResource* tileResource = tile->GetTileResource();
                if (!tileResource) continue;
                bool wanted = name == tileResource->building;
                for (const auto& required : requiredNearbyImprovedResources)
                    if (TileHasRequiredResource(tile, required)) { wanted = true; break; }
                if (wanted && tileResource->improvement == tile->improvement) {
                    containsResourceWithImprovement = true;
                    break;
                }
            }
        }
        if (!containsResourceWithImprovement) return false;
    }

    if (!requiredTech.empty() && !(civInfo && civInfo->Tech.IsResearched(requiredTech)))
        return false;

    // 4d10e1148: a wonder may only be raised once in the world, so upstream looks
    // across every civilization's cities now, not only this one's. A game in the
    // port holds a single civilization, whose cities are all there is to ask.
    // cd5a3b474: except a national wonder, which is every nation's own to raise -
    // China building its Heroic Epic does not stop anybody else raising theirs,
    // and word of it does not travel the world as a wonder's word does.
    if (isWonder() && !isNationalWonder && civInfo) {
        // Upstream (c8dd59843): also refuse when another city is *building* it.
        for (const auto& civCity : civInfo->Cities) {
            if (!civCity) continue;
            // Upstream asks what each city has in hand, which never includes the
            // work this very city has not begun yet; the port's IsBuilding is the
            // construction the city is on, so asking it of itself would keep
            // every wonder from ever being started.
            if (civCity.get() == city) continue;
            if (civCity->cityBuildings.IsBuilding(name) ||
                civCity->cityBuildings.IsBuilt(name)) return false;
        }
    }

    // f07521b84: what a wonder asks for may also be answered by a building that
    // stands in for it - upstream keeps such a one as a building "replaces"-ing
    // the one demanded (a Paper Maker counts as a Library), and asked both for
    // the city itself and for every city a national wonder demands it in. None
    // of the port's 48 buildings stands in for another, so IsBuilt is still the
    // whole answer; the two questions below would ask whether such a one is up.
    if (!requiredBuilding.empty() && !constructions->IsBuilt(requiredBuilding)) return false;
    if (!requiredBuildingInAllCities.empty()) {
        if (!thisConstructions->IsBuilt(requiredBuildingInAllCities)) return false;
        if (civInfo) {
            for (const auto& civCity : civInfo->Cities) {
                if (!civCity->cityBuildings.IsBuilt(requiredBuildingInAllCities)) return false;
            }
        }
    }
    // cd5a3b474: a national wonder is raised once for the whole nation, so only
    // one of his cities may have it - or be at work on it - at a time. Before
    // this a man with three cities could be building three Heroic Epics.
    if (isNationalWonder && civInfo) {
        for (const auto& civCity : civInfo->Cities) {
            if (!civCity) continue;
            if (civCity->cityBuildings.IsBuilding(name) ||
                civCity->cityBuildings.IsBuilt(name)) return false;
        }
    }
    if (!cannotBeBuiltWith.empty() && constructions->IsBuilt(cannotBeBuiltWith)) return false;

    if (unique == "Must be next to desert" && civInfo && civInfo->tileMap) {
        bool nextToDesert = false;
        for (const TileInfo* tile : civInfo->tileMap->getTilesInDistance(
                 constructions->cityLocation, 1)) {
            if (tile && tile->terrain == "TERRAIN_DESERT") { nextToDesert = true; break; }
        }
        if (!nextToDesert) return false;
    }

    // 48f56e2e8: factories and the like need the civilization to own a resource
    // somewhere - only the existence is checked, not the amount (upstream todo).
    // 49603f885: upstream had this backwards, so that whoever owned the resource
    // was refused the building and whoever lacked it was handed it; the commit
    // turns it round again. The port has always asked whether the resource is
    // owned, so nothing changes here.
    if (!requiredResource.empty()) {
        if (!civInfo) return false;
        bool civHasResource = false;
        for (const auto& [resource, amount] : civInfo->GetCivResources()) {
            if (resource && resource->name == requiredResource) { civHasResource = true; break; }
        }
        if (!civHasResource) return false;
    }

    // Spaceship parts may only be built once the Apollo Program is done, and
    // only for as long as the spaceship still misses them (d6a521968).
    if (unique == "Spaceship part") {
        if (!civInfo || !civInfo->HasBuildingUnique("Allows the building of spaceship parts")) return false;
        // 6c035c79b: parts already in the spaceship are not offered again.
        if (civInfo->scienceVictory.unconstructedParts().get(name) <= 0) return false;
    }

    return true;
}

void Building::postBuildEvent(CityBuildings* constructions) const {
    if (!constructions) return;
    CityInfo* city = constructions->GetCity();
    CivilizationInfo* civInfo = city ? city->civInfo : nullptr;

    // ede3a92c4: a finished spaceship part leaves the city for the spaceship in
    // the capital - finishing all of them wins the game (d6a521968).
    if (unique == "Spaceship part") {
        if (!civInfo) return;
        civInfo->scienceVictory.currentParts.add(name, 1);
        civInfo->addNotification(name + " has been added to the spaceship!");
        if (civInfo->scienceVictory.unconstructedParts().empty())
            civInfo->addNotification("You have won a scientific victory!");
        return;
    }

    constructions->BuiltBuildings.push_back(name);
    if (!providesFreeBuilding.empty() && !constructions->IsBuilt(providesFreeBuilding))
        constructions->BuiltBuildings.push_back(providesFreeBuilding);
    if (freeTechs != 0 && civInfo) civInfo->Tech.FreeTechs += freeTechs;
    // 2d12f1fa8: some wonders (Taj Mahal) start a golden age right away.
    if (unique == "EmpireEntersGoldenAge" && civInfo) civInfo->EnterGoldenAge();
    // d81cb8cda: the Louvre comes with a great artist of its own.
    if (unique == "FreeGreatArtistAppears" && civInfo) civInfo->AddGreatPerson("Great Artist");
    // c0927cf49: a wonder that hands out a social policy pays for it too - all
    // that is left for the player is choosing which one to take.
    // a0f5e190f: upstream opens the policy screen there and then, and only for
    // the player's own civilization - anybody else finishing the Oracle used to
    // raise a screen that could never be answered. The port has no screens in
    // here at all, it only announces that a policy is waiting.
    if (unique == "FreeSocialPolicy" && civInfo) {
        civInfo->FreePolicies++;
        civInfo->addNotification("A free social policy is waiting to be adopted!");
    }
}

std::string Building::DisplayName(const std::string& typeName) {
    return unciv::DisplayName(typeName);
}

std::string Building::displayName() const { return DisplayName(name); }

FullStats Building::getStats() const {
    // f7e7506b7: a number of policies add a yield to a fixed set of buildings -
    // temples get happier, universities brighter, wonders more cultured.
    CivStats baseStats;
    baseStats.production = production;
    baseStats.food = food;
    baseStats.gold = gold - maintenance;
    baseStats.science = science;
    baseStats.culture = culture;
    baseStats.faith = faith;
    baseStats.happiness = happiness;
    FullStats stats(baseStats);

    const CivilizationInfo* civInfo = currentCivilization();
    if (!civInfo) return stats;

    const std::string readableName = displayName();
    auto isOneOf = [&readableName](const std::vector<std::string>& names) {
        return std::find(names.begin(), names.end(), readableName) != names.end();
    };
    if (civInfo->hasPolicy("Organized Religion") &&
        isOneOf({"Monument", "Temple", "Monastery"})) stats.happiness += 1;
    if (civInfo->hasPolicy("Free Religion") &&
        isOneOf({"Monument", "Temple", "Monastery"})) stats.culture += 1;
    if (civInfo->hasPolicy("Entrepreneurship") &&
        isOneOf({"Mint", "Market", "Bank", "Stock Market"})) stats.science += 1;
    if (civInfo->hasPolicy("Humanism") &&
        isOneOf({"University", "Observatory", "Public School"})) stats.science += 1;
    if (civInfo->hasPolicy("Theocracy") && readableName == "Temple") {
        stats.percentageStats.gold = 10;
    }
    if (civInfo->hasPolicy("Free Thought") && readableName == "University") {
        // 7b0b0b2f3: this used to be "+17", which piled up every time anybody
        // asked the university what it does - the description grew without end.
        stats.percentageStats.science = 50;
    }
    if (civInfo->hasPolicy("Rationalism Complete") && !isWonder() && stats.science > 0)
        stats.gold += 1;
    if (civInfo->hasPolicy("Constitution") && isWonder()) stats.culture += 2;
    return stats;
}

std::string Building::getDescription(bool forBuildingPickerScreen) const {
    FullStats stats = getStats();
    std::ostringstream sb;
    if (!forBuildingPickerScreen) sb << "Cost: " << cost << "\r\n";
    if (wonder) sb << "Wonder\r\n";
    if (!forBuildingPickerScreen && !requiredTech.empty())
        sb << "Requires " << requiredTech << " to be researched\r\n";
    if (!forBuildingPickerScreen && !requiredBuilding.empty())
        sb << "Requires a " << requiredBuilding << " to be built in this city\r\n";
    if (!forBuildingPickerScreen && !requiredBuildingInAllCities.empty())
        sb << "Requires a " << requiredBuildingInAllCities << " to be built in all cities\r\n";
    if (!providesFreeBuilding.empty())
        sb << "Provides a free " << providesFreeBuilding << " in this city\r\n";
    if (!description.empty()) sb << description << "\r\n";
    const std::string statsText = stats.toString();
    if (!statsText.empty()) sb << statsText << "\r\n";
    // f30ade602: the percentage bonuses are part of what the building does, so
    // they belong in its text as well.
    if (percentStatBonus.production != 0) sb << "+" << (int)percentStatBonus.production << "% production\r\n";
    if (percentStatBonus.gold != 0) sb << "+" << (int)percentStatBonus.gold << "% gold\r\n";
    if (percentStatBonus.science != 0) sb << "+" << (int)percentStatBonus.science << "% science\r\n";
    if (percentStatBonus.food != 0) sb << "+" << (int)percentStatBonus.food << "% food\r\n";
    if (percentStatBonus.culture != 0) sb << "+" << (int)percentStatBonus.culture << "% culture\r\n";
    // ad94866ab: a building that improves resources says which ones - that is
    // what a player really buys a granary or a stable for.
    if (resourceBonusStats.production != 0 || resourceBonusStats.gold != 0 ||
        resourceBonusStats.food != 0 || resourceBonusStats.science != 0 ||
        resourceBonusStats.culture != 0 || resourceBonusStats.faith != 0) {
        std::string resources;
        for (const auto& [resourceName, resource] : GameBasics::instance().resources) {
            if (!resource || resource->building != name) continue;
            if (!resources.empty()) resources += ", ";
            resources += resource->name.empty() ? resourceName : resource->name;
        }
        if (!resources.empty())
            sb << resources << " provide " << resourceBonusStats.toString() << " \r\n";
    }
    // 7b0b0b2f3: a wonder that gathers great people says so - it is often the
    // only reason anybody builds it.
    if (greatPersonPoints != 0) {
        std::string kind = greatPersonType;
        if (kind.empty()) kind = "Person";
        else if (kind.rfind("Great ", 0) != 0) kind = "Great " + kind;
        else kind = DisplayName(kind);
        sb << "+" << greatPersonPoints << " " << kind << " points\r\n";
    }
    // fe31e4121: and that every man raised here marches out the readier for it.
    if (xpForNewUnits != 0) sb << "+" << xpForNewUnits << " XP for new units\r\n";
    // 5fa9ad064: walls say plainly how much they are worth.
    if (cityStrength != 0) sb << "City strength +" << cityStrength << "\r\n";
    if (cityHealth != 0) sb << "City health +" << cityHealth << "\r\n";
    if (maintenance != 0) sb << "Maintainance cost: " << maintenance << " gold\r\n";
    return sb.str();
}

std::string Building::getName() const {
    return name;
}

std::string Building::getType() const {
    return type;
}

int Building::getEra() const {
    return era;
}

bool Building::isWonder() const {
    return wonder;
}

nlohmann::json Building::toJson() const {
    nlohmann::json j;
    j["type"] = type;
    j["name"] = name;
    j["description"] = description;
    j["civilopedia"] = civilopedia;
    j["cost"] = cost;
    j["faithCost"] = faithCost;
    j["maintenance"] = maintenance;
    j["production"] = production;
    j["food"] = food;
    j["gold"] = gold;
    j["science"] = science;
    j["culture"] = culture;
    j["faith"] = faith;
    j["happiness"] = happiness;
    j["greatPersonPoints"] = greatPersonPoints;
    j["greatPersonType"] = greatPersonType;
    j["requiredTech"] = requiredTech;
    j["requiredBuildings"] = requiredBuildings;
    j["isWonder"] = wonder;
    j["newTileCostReduction"] = newTileCostReduction;
    j["unique"] = unique;
    j["resourceBoostingBuilding"] = resourceBoostingBuilding;
    j["requiredResource"] = requiredResource;
    j["requiredNearbyImprovedResources"] = requiredNearbyImprovedResources;
    j["specialistSlots"] = specialistSlots.toJson();
    j["cannotBeBuiltWith"] = cannotBeBuiltWith;
    j["hurryCostModifier"] = hurryCostModifier;
    j["isNationalWonder"] = isNationalWonder;
    j["isProject"] = isProject;
    j["abilities"] = abilities;
    j["era"] = era;
    return j;
}

std::unique_ptr<Building> Building::fromJson(const nlohmann::json& j) {
    auto building = std::make_unique<Building>(j["type"]);
    building->name = j["name"];
    building->description = j["description"];
    building->civilopedia = j["civilopedia"];
    building->cost = j["cost"];
    building->faithCost = j["faithCost"];
    building->maintenance = j["maintenance"];
    building->production = j["production"];
    building->food = j["food"];
    building->gold = j["gold"];
    building->science = j["science"];
    building->culture = j["culture"];
    building->faith = j["faith"];
    building->happiness = j["happiness"];
    building->greatPersonPoints = j["greatPersonPoints"];
    building->greatPersonType = j["greatPersonType"];
    building->requiredTech = j["requiredTech"];
    building->requiredBuildings = j["requiredBuildings"].get<std::vector<std::string>>();
    building->wonder = j["isWonder"];
    building->newTileCostReduction = j.value("newTileCostReduction", 0);
    building->unique = j.value("unique", "");
    building->resourceBoostingBuilding = j.value("resourceBoostingBuilding", false);
    building->requiredResource = j.value("requiredResource", "");
    building->requiredNearbyImprovedResources =
        j.value("requiredNearbyImprovedResources", std::vector<std::string>());
    if (j.contains("specialistSlots")) building->specialistSlots = FullStats::fromJson(j["specialistSlots"]);
    building->cannotBeBuiltWith = j.value("cannotBeBuiltWith", "");
    building->hurryCostModifier = j.value("hurryCostModifier", 0);
    building->isNationalWonder = j["isNationalWonder"];
    building->isProject = j["isProject"];
    building->abilities = j["abilities"].get<std::vector<std::string>>();
    building->era = j["era"];
    return building;
}

} // namespace unciv