#include <cmath>

#include "models/CityBuildings.hpp"
#include "models/CityInfo.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/Building.hpp"
#include "models/Unit.hpp"
#include "models/GameBasics.hpp"
#include "models/TileResource.hpp"

#include <algorithm>
#include <cmath>

namespace unciv {

const std::string CityBuildings::Worker = "Worker";
const std::string CityBuildings::Settler = "Settler";
const std::string CityBuildings::Gold = "Gold";
const std::string CityBuildings::Science = "Science";
// fa14b6eeb: a city may also be told to make nothing at all - the hands stand
// idle and no production is spent. Upstream keeps its two conversions and this
// in one list of "special constructions"; the port names them here and asks
// after them wherever it matters.
const std::string CityBuildings::Nothing = "Nothing";

bool CityBuildings::IsSpecialConstruction(const std::string& name) {
    // fa14b6eeb: gold, science and idling are all asked about in the same
    // breath, which is why upstream moved them into one list.
    return name == Gold || name == Science || name == Nothing;
}

CityBuildings::CityBuildings(CityInfo* cityInfo)
    : cityInfo(cityInfo) {
    if (cityInfo) cityLocation = cityInfo->cityLocation;
}

CityInfo* CityBuildings::GetCity() const {
    return cityInfo;
}

bool CityBuildings::IsBuilt(const std::string& buildingName) const {
    return std::find(BuiltBuildings.begin(), BuiltBuildings.end(), buildingName) != BuiltBuildings.end();
}

bool CityBuildings::IsBuilding(const std::string& buildingName) const {
    return CurrentBuilding == buildingName;
}

Building* CityBuildings::GetGameBuilding(const std::string& buildingName) const {
    auto& buildings = GameBasics::instance().buildings;
    auto it = buildings.find(buildingName);
    return it == buildings.end() ? nullptr : it->second.get();
}

Unit* CityBuildings::GetGameUnit(const std::string& unitName) const {
    auto& units = GameBasics::instance().units;
    auto it = units.find(unitName);
    return it == units.end() ? nullptr : it->second.get();
}

IConstruction* CityBuildings::GetConstruction(const std::string& constructionName) const {
    // a1995a3e3: "Gold" and "Science" are neither a building nor a unit - they
    // are the two things a city can pour its production straight into, once
    // Currency or Education has been learned (see the picker that offers them).
    // Upstream hands back a construction of its own for them and then skips the
    // turn's work when one of them is being made; here nothing is found, which
    // is the same answer - no production is spent on it, the conversion happens
    // in the city's own stats instead. fa14b6eeb: "Nothing" lands here too, so
    // that a city told to idle spends nothing at all.
    // b99d6c67b: an empty name asks for the idle construction outright rather
    // than falling through to be looked up among the wonders that may not
    // exist. Upstream had been fooling the same question with the made-up name
    // "lie" when it wanted to know whether something else could still be built;
    // an empty name is the honest way of asking, and this answers "Nothing".
    if (Building* building = GetGameBuilding(constructionName)) return building;
    auto& units = GameBasics::instance().units;
    auto it = units.find(constructionName);
    return it == units.end() ? nullptr : it->second.get();
}

IConstruction* CityBuildings::GetCurrentConstruction() const {
    return GetConstruction(CurrentBuilding);
}

Building* CityBuildings::GetCurrentBuilding() const {
    return GetGameBuilding(CurrentBuilding);
}

int CityBuildings::WorkDone(const std::string& buildingName) const {
    auto it = InProgressBuildings.find(buildingName);
    return it == InProgressBuildings.end() ? 0 : it->second;
}

void CityBuildings::PurchaseBuilding(const std::string& buildingName) {
    CityInfo* city = GetCity();
    const IConstruction* construction = GetConstruction(buildingName);
    if (!city || !construction || !city->civInfo) return;
    // f30ade602: every construction knows what buying it costs, whether it is a
    // building or a unit.
    int goldCost = construction->getGoldCost();
    // 040866609: Militarism buys men cheaply - a third off whatever the unit
    // would have cost, which is what a civilization that has taken it is
    // buying soldiers for rather than raising them.
    if (GetGameUnit(buildingName) && city->civInfo->hasPolicy("Militarism"))
        goldCost = (int)(goldCost * 2.0f / 3.0f);
    // Check affordability before spending gold.
    if (city->civInfo->civStats.gold < goldCost) return;
    city->civInfo->civStats.gold -= goldCost;
    if (GetGameBuilding(buildingName)) BuiltBuildings.push_back(buildingName);
    else construction->postBuildEvent(this);
    // 97bb4e05b: the city lets go of what it was working on before another is
    // chosen for it. While the old name still stood, the chooser could hand back
    // the very building that had just been paid for, and it could be bought
    // twice over for two purses of gold.
    if (CurrentBuilding == buildingName) ChooseNextBuilding();
    // d81cb8cda: what was bought changes the city right away - a new building
    // has to show up in the numbers the player sees this very turn.
    if (city) city->updateCityStats();
}

void CityBuildings::ChooseNextBuilding() {
    // e267a7a6b: upstream's automation puts a city to raising soldiers, and used
    // to count the settler and the worker in with them - so a civilization whose
    // cities were undefended kept choosing settlers it could not feed. Only units
    // that can fight are looked at now. e1018371b: and rather than always raising
    // the dearest soldier it can, upstream picks one kind of soldier at random
    // and the dearest of that kind, so its armies are not all of a piece. This
    // city picks from its buildings, and skips settler and worker outright (see
    // below), so neither thing happens here.
    CurrentBuilding.clear();
    for (const auto& name : GetBuildableBuildings()) {
        if (name == Settler || name == Worker) continue;
        // ede3a92c4: wonders are never picked automatically - they cost too much
        // to have a city decide on one by itself.
        const Building* candidate = GetGameBuilding(name);
        if (candidate && candidate->isWonder()) continue;
        if (IsBuilt(name)) continue;
        CurrentBuilding = name;
        break;
    }
    if (CurrentBuilding.empty()) CurrentBuilding = Worker;

    CityInfo* city = GetCity();
    if (city && city->civInfo)
        city->civInfo->addNotification("Work has started on " + CurrentBuilding, cityLocation);
}

std::vector<const Building*> CityBuildings::GetBuiltBuildings() const {
    std::vector<const Building*> built;
    for (const auto& buildingName : BuiltBuildings) {
        const Building* gameBuilding = GetGameBuilding(buildingName);
        if (gameBuilding) built.push_back(gameBuilding);
    }
    return built;
}

void CityBuildings::AddConstruction(int constructionToAdd) {
    if (CurrentBuilding.empty()) return;
    auto it = InProgressBuildings.find(CurrentBuilding);
    if (it == InProgressBuildings.end()) InProgressBuildings[CurrentBuilding] = 0;
    InProgressBuildings[CurrentBuilding] += constructionToAdd;
}

void CityBuildings::NextTurn(FullStats& cityStats) {
    if (CurrentBuilding.empty()) return;

    // f30ade602: what the city works on may be a building or a unit - both are
    // asked the same questions, so nothing here needs to know which it is.
    IConstruction* construction = GetCurrentConstruction();
    if (!construction) return;

    // d6a521968: a wonder may have been built elsewhere, or the resource the
    // building needs may have run out - in that case the work cannot continue.
    if (!construction->isBuildable(this)) {
        CityInfo* city = GetCity();
        if (city && city->civInfo)
            city->civInfo->addNotification("Cannot continue work on " + CurrentBuilding, cityLocation);
        ChooseNextBuilding();
        construction = GetCurrentConstruction();
        if (!construction) return;
    }

    // 98dbe3b84: adding production to the current construction is its own step.
    // 06c68302c: AI civilizations build faster/slower based on difficulty.
    float prodToAdd = cityStats.production;
    if (CityInfo* city = GetCity(); city && city->civInfo && !city->civInfo->isPlayer) {
        if (const auto* diff = city->civInfo->GetDifficulty())
            prodToAdd *= diff->aiConstructionModifier;
    }
    AddConstruction(std::max(1, (int)std::lround(prodToAdd)));

    if (WorkDone(CurrentBuilding) < construction->getProductionCost()) return;

    // f30ade602: the construction itself knows what finishing it does - a
    // building joins the city, a unit steps out next to it (c274367ab).
    construction->postBuildEvent(this);

    InProgressBuildings.erase(CurrentBuilding);

    CityInfo* city = GetCity();
    if (city && city->civInfo) {
        std::string where = city->Name;
        // e99bf8004: a wonder going up in a city nobody has ever laid eyes on is
        // only spoken of as built "in a faraway land" - the news travels, the
        // whereabouts do not. Upstream asks the player's explored tiles; the port
        // keeps whether a tile has been seen on the tile itself (TileInfo.explored).
        // Anything else is still named with the city that made it.
        if (Building* built = GetGameBuilding(CurrentBuilding)) {
            // cd5a3b474: a national wonder is not news to the world - every
            // nation raises its own, and where this city put it is spoken of
            // plainly like any other building.
            if (built->isWonder() && !built->isNationalWonder) {
                TileInfo* centre = city->civInfo->tileMap
                    ? city->civInfo->tileMap->getTile((int)cityLocation.x, (int)cityLocation.y)
                    : nullptr;
                if (!centre || !centre->explored) where = "a faraway land";
            }
        }
        city->civInfo->addNotification(CurrentBuilding + " has been built in " + where, cityLocation);
    }

    ChooseNextBuilding();
}

// Upstream writes the resources a building needs the way the player reads them
// ("Horses"), the port's own data files spell them RESOURCE_HORSE, so both are
// accepted here (561b1b5fd).
bool TileHasRequiredResource(const TileInfo* tile, const std::string& required) {
    if (!tile || required.empty()) return false;
    if (tile->resource == required) return true;
    TileResource* tileResource = tile->GetTileResource();
    if (tileResource && tileResource->name == required) return true;

    std::string wanted;
    for (char c : required) wanted += (char)std::toupper((unsigned char)c);
    while (!wanted.empty() && wanted.back() == 'S') wanted.pop_back();
    std::string type = tile->resource;
    const std::string prefix = "RESOURCE_";
    if (type.rfind(prefix, 0) == 0) type = type.substr(prefix.size());
    return type == wanted;
}

bool CityBuildings::CanBuild(const Building* building) const {
    // f30ade602: everything that decides whether something may be built lives in
    // the construction itself now, CityBuildings only holds the city's state.
    return building && building->isBuildable(const_cast<CityBuildings*>(this));
}


std::vector<std::string> CityBuildings::GetBuildableBuildings() const {
    std::vector<std::string> result;
    for (const auto& [name, building] : GameBasics::instance().buildings) {
        if (CanBuild(building.get())) result.push_back(building->name);
    }
    // f30ade602: units are constructions too - Worker and Settler are always
    // offered, everything else needs its own json entry to say it is buildable.
    // 16ae62a29: what the picker offers is not simply "not a great person" - it
    // is whatever the unit itself answers when asked, so the same question is
    // asked here as when the city is told to raise it.
    for (const auto& [name, unit] : GameBasics::instance().units) {
        if (unit && unit->isBuildable(const_cast<CityBuildings*>(this))) result.push_back(name);
    }
    return result;
}

FullStats CityBuildings::GetStats() const {
    FullStats stats;
    for (const Building* gameBuilding : GetBuiltBuildings()) {
        // f7e7506b7: a building is asked what it gives, because the policies
        // the civilization adopted change that answer.
        FullStats buildingStats = gameBuilding->getStats();
        stats.food += buildingStats.food;
        stats.production += buildingStats.production;
        stats.gold += buildingStats.gold;
        stats.science += buildingStats.science;
        stats.culture += buildingStats.culture;
        stats.faith += buildingStats.faith;
        stats.happiness += buildingStats.happiness;
    }
    // 65bff0790: the Library's (and later the Public School's) "+1 science for
    // every 2 population" ability - one copy per building that has it.
    // 398b612d8: upstream spells its building abilities the way the player
    // reads them now rather than as machine names, so the check names prose.
    const CityInfo* city = GetCity();
    if (city) {
        int sciencePer2Pop = 0;
        for (const std::string& unique : city->GetBuildingUniques())
            if (unique == "Science Per 2 Population") sciencePer2Pop++;
        stats.science += sciencePer2Pop * (city->population / 2);
    }
    return stats;
}

int CityBuildings::GetMaintainanceCosts() const {
    int maintainanceTotal = 0;
    for (const Building* building : GetBuiltBuildings()) maintainanceTotal += building->maintenance;
    return maintainanceTotal;
}

FullStats CityBuildings::GetStatPercentBonuses() const {
    FullStats stats;
    for (const Building* building : GetBuiltBuildings()) {
        if (building->percentStatBonus.toString().empty()) continue;
        stats.add(building->percentStatBonus);
    }
    // 398b612d8: a wonder stands in one city and helps all of them, so these
    // are the civilization's abilities rather than this city's buildings -
    // upstream keeps them apart in getStatPercentBonusesFromWonders. There is
    // one so far, and it is read off the buildings the civilization owns.
    const CityInfo* city = GetCity();
    if (city) {
        for (const std::string& unique : city->GetBuildingUniques()) {
            if (unique == "Culture in all cities increased by 25%")
                stats.percentageStats.culture += 25.0f;
        }
    }
    return stats;
}

void CityBuildings::AddCultureBuilding() {
    // 439efd7a4: the culture buildings in the order the game hands them out -
    // the first one this city lacks is the one Legalism pays for.
    static const std::vector<std::string> cultureBuildings = {
        "BUILDING_MONUMENT", "BUILDING_TEMPLE", "BUILDING_OPERA_HOUSE", "BUILDING_MUSEUM"
    };
    for (const std::string& buildingName : cultureBuildings) {
        if (IsBuilt(buildingName)) continue;
        BuiltBuildings.push_back(buildingName);
        // A free building is finished, so whatever the city was working towards
        // has to be picked again.
        if (CurrentBuilding == buildingName) ChooseNextBuilding();
        break;
    }
}

std::string CityBuildings::GetAmountConstructedText() const {
    // 4a6a6d912: "(40/100)" under the construction - meaningless for gold and
    // science, which are bought with production rather than accumulated.
    // fa14b6eeb: idling has no progress to show either.
    if (IsSpecialConstruction(CurrentBuilding)) return "";
    const IConstruction* construction = GetCurrentConstruction();
    if (!construction) return "";
    return " (" + std::to_string(WorkDone(CurrentBuilding)) + "/" +
           std::to_string(construction->getProductionCost()) + ")";
}

std::string CityBuildings::GetCityProductionText() const {
    if (CurrentBuilding.empty()) return "";
    // Converting production into gold or science never finishes, so it has no
    // "N turns" line.
    // fa14b6eeb: nor does a city that has been told to make nothing.
    // bb25616b6: which special construction it is has to be asked of the name
    // itself, not of the words the name was turned into for the player - in a
    // translated game "Produce Gold" and "Gold" are no longer the same string,
    // and every city then claimed it was "N turns" from finishing nothing.
    if (IsSpecialConstruction(CurrentBuilding)) return CurrentBuilding;
    return CurrentBuilding + "\r\n" + std::to_string(TurnsToBuilding(CurrentBuilding)) + " turns";
}

int CityBuildings::TurnsToBuilding(const std::string& buildingName) const {
    const IConstruction* construction = GetConstruction(buildingName);
    if (!construction) return 0;

    const float workLeft = (float)(construction->getProductionCost() - WorkDone(buildingName)); // float so the ceiling works

    const CityInfo* city = GetCity();
    int production = 0;
    if (city) {
        const FullStats cityStats = city->getCityStats();
        production = std::lround(cityStats.production);
        if (buildingName == Settler) production += std::lround(cityStats.food);
    }
    if (production <= 0) return 0;
    return (int)std::ceil(workLeft / production);
}

void CityBuildings::addBuilding(const std::string& building) {
    if (!IsBuilt(building)) BuiltBuildings.push_back(building);
}

void CityBuildings::removeBuilding(const std::string& building) {
    BuiltBuildings.erase(std::remove(BuiltBuildings.begin(), BuiltBuildings.end(), building),
                         BuiltBuildings.end());
}

bool CityBuildings::hasBuilding(const std::string& building) const {
    return IsBuilt(building);
}

int CityBuildings::getBuildingCount(const std::string& building) const {
    return (int)std::count(BuiltBuildings.begin(), BuiltBuildings.end(), building);
}

const std::vector<std::string>& CityBuildings::getBuildings() const {
    return BuiltBuildings;
}

nlohmann::json CityBuildings::toJson() const {
    nlohmann::json j;
    j["cityLocation"] = cityLocation.toJson();
    j["builtBuildings"] = BuiltBuildings;
    j["inProgressBuildings"] = InProgressBuildings;
    j["currentBuilding"] = CurrentBuilding;
    return j;
}

std::unique_ptr<CityBuildings> CityBuildings::fromJson(const nlohmann::json& j) {
    auto cb = std::make_unique<CityBuildings>();
    cb->cityLocation = Vector2::fromJson(j["cityLocation"]);
    cb->BuiltBuildings = j["builtBuildings"].get<std::vector<std::string>>();
    cb->InProgressBuildings = j["inProgressBuildings"].get<std::unordered_map<std::string, int>>();
    cb->CurrentBuilding = j["currentBuilding"];
    return cb;
}

} // namespace unciv
