#include "models/CivilizationInfo.hpp"

#include <unordered_set>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "models/CityInfo.hpp"
#include "models/TileMap.hpp"
#include "models/GameBasics.hpp"
#include "models/Unit.hpp"
#include "models/Battle.hpp"
#include "models/TileResource.hpp"
#include "models/Technology.hpp"

namespace unciv {

CityInfo* CivilizationInfo::GetCurrentCity() {
    if (CurrentCity >= 0 && CurrentCity < (int)Cities.size())
        return Cities[CurrentCity].get();
    return nullptr;
}

int CivilizationInfo::TurnsToTech(const std::string& TechName) {
    auto it = GameBasics::instance().technologies.find(TechName);
    if (it == GameBasics::instance().technologies.end()) return 0;
    // 06c68302c: at the price this difficulty asks for it, not the base price.
    int cost = Tech.CostOfTech(TechName);
    int researched = Tech.ResearchOfTech(TechName);
    int science = GetStatsForNextTurn().science;
    if (science <= 0) return 0;
    return (int)std::ceil((float)(cost - researched) / science);
}

nlohmann::json CivilizationInfo::toJson() const {
    nlohmann::json j;
    j["civStats"] = civStats.toJson();
    j["baseHappiness"] = baseHappiness;
    // 06c68302c: the difficulty goes into the save as the name the player
    // picked, so that a game loaded again is still the same game to play.
    j["difficulty"] = difficulty;
    j["turns"] = turns;
    j["tech"] = Tech.toJson();
    if (!notifications.empty()) {
        nlohmann::json notificationsJson = nlohmann::json::array();
        for (const Notification& notification : notifications)
            notificationsJson.push_back(notification.toJson());
        j["notifications"] = notificationsJson;
    }
    j["scienceVictory"] = scienceVictory.toJson();
    j["policies"] = policies;
    if (greatPersonCanBePicked) j["greatPersonCanBePicked"] = greatPersonCanBePicked;
    if (policiesCanBeAdopted) j["policiesCanBeAdopted"] = policiesCanBeAdopted;
    if (!tutorial.empty()) j["tutorial"] = tutorial;
    j["freePolicies"] = FreePolicies;
    j["greatPeople"] = greatPeople.toJson();
    j["goldenAges"] = goldenAges.toJson();
    // Older saves kept the three numbers side by side, so they are still read
    // back below - writing goes through the managers from now on.
    j["turnsLeftForCurrentGoldenAge"] = goldenAges.turnsLeftForCurrentGoldenAge;
    j["cities"] = nlohmann::json::array();
    for (const auto& city : Cities) j["cities"].push_back(city->toJson());
    if (tileMap) j["tileMap"] = tileMap->toJson();
    return j;
}

Notification::Notification(std::string text) : text(std::move(text)) {}

Notification::Notification(std::string text, Vector2 location)
    : text(std::move(text)), location(location), hasLocation(true) {}

nlohmann::json Notification::toJson() const {
    nlohmann::json j;
    j["text"] = text;
    if (hasLocation) {
        j["location"] = {{"x", location.x}, {"y", location.y}};
    }
    return j;
}

Notification Notification::fromJson(const nlohmann::json& j) {
    Notification notification;
    notification.text = j.value("text", "");
    if (j.contains("location")) {
        notification.location = Vector2(j["location"].value("x", 0.f),
                                        j["location"].value("y", 0.f));
        notification.hasLocation = true;
    } else if (j.is_string()) {
        // Saves written before 5b2884094 kept the bare text.
        notification.text = j.get<std::string>();
    }
    return notification;
}

CivilizationInfo::CivilizationInfo() {
    // 3bb849726: the managers know their civilization - upstream instead calls
    // CivilizationInfo.current() from inside them.
    Tech.civInfo = this;
    goldenAges.civInfo = this;
    greatPeople.civInfo = this;
}

std::unique_ptr<CivilizationInfo> CivilizationInfo::fromJson(const nlohmann::json& j) {
    auto civInfo = std::make_unique<CivilizationInfo>();
    if (j.contains("civStats")) civInfo->civStats = CivStats::fromJson(j["civStats"]);
    civInfo->baseHappiness = j.value("baseHappiness", 15);
    civInfo->difficulty = j.value("difficulty", "Chieftain");
    civInfo->turns = j.value("turns", 0);
    if (j.contains("tech")) civInfo->Tech = *CivilizationTech::fromJson(j["tech"]);
    civInfo->Tech.civInfo = civInfo.get();
    civInfo->goldenAges.civInfo = civInfo.get();
    civInfo->greatPeople.civInfo = civInfo.get();
    if (j.contains("notifications"))
        for (const auto& notificationJson : j["notifications"])
            civInfo->notifications.push_back(Notification::fromJson(notificationJson));
    if (j.contains("tutorial")) civInfo->tutorial = j["tutorial"].get<std::vector<std::string>>();
    if (j.contains("scienceVictory"))
        civInfo->scienceVictory = ScienceVictory::fromJson(j["scienceVictory"]);
    if (j.contains("greatPeople")) civInfo->greatPeople.fromJson(j["greatPeople"]);
    else if (j.contains("greatPersonPoints")) {
        civInfo->greatPeople.greatPersonPoints = FullStats::fromJson(j["greatPersonPoints"]);
        civInfo->greatPeople.pointsForNextGreatPerson = j.value("pointsForNextGreatPerson", 100);
    }
    if (j.contains("goldenAges")) civInfo->goldenAges.fromJson(j["goldenAges"]);
    else civInfo->goldenAges.turnsLeftForCurrentGoldenAge =
        j.value("turnsLeftForCurrentGoldenAge", 0);
    if (j.contains("policies"))
        civInfo->policies = j["policies"].get<std::vector<std::string>>();
    civInfo->FreePolicies = j.value("freePolicies", 0);
    civInfo->greatPersonCanBePicked = j.value("greatPersonCanBePicked", false);
    civInfo->policiesCanBeAdopted = j.value("policiesCanBeAdopted", false);
    if (j.contains("tileMap")) {
        civInfo->tileMap = TileMap::fromJson(j["tileMap"]).release();
        for (auto& tile : civInfo->tileMap->tiles) tile->civInfo = civInfo.get();
    }
    if (j.contains("cities")) {
        for (const auto& cityJson : j["cities"]) {
            auto city = CityInfo::fromJson(cityJson);
            city->civInfo = civInfo.get();
            civInfo->Cities.push_back(std::move(city));
        }
        // 4d6b5c997: the cities work their numbers out only once every one of
        // them belongs to the civilization - a city that looked at itself while
        // the others were still being read saw an empire that did not exist yet.
        for (auto& city : civInfo->Cities)
            if (city) city->updateCityStats();
    }
    return civInfo;
}

void CivilizationInfo::addCity(Vector2 location) {
    auto city = std::make_unique<CityInfo>(this, location);
    // 7a4b0232a: the first city is the capital, which is the one with a Palace.
    if (Cities.empty()) city->cityBuildings.BuiltBuildings.push_back("Palace");
    // 439efd7a4: a city founded while Legalism is in force gets its culture
    // building too, as long as it is one of the first four.
    if (hasPolicy("Legalism") && (int)Cities.size() < 4) city->cityBuildings.AddCultureBuilding();
    Cities.push_back(std::move(city));
    // 39ea64b87: a city only decides what to build once it belongs to somebody -
    // while it is still being founded the capital has no palace yet, so it would
    // happily put one into its own building queue.
    Cities.back()->cityBuildings.ChooseNextBuilding();
}

bool CivilizationInfo::HasBuildingUnique(const std::string& unique) const {
    for (const auto& city : Cities) {
        if (city && city->HasBuildingUnique(unique)) return true;
    }
    return false;
}

ScienceVictory::ScienceVictory() {
    requiredParts.add("SS Booster", 3);
    requiredParts.add("SS Cockpit", 1);
    requiredParts.add("SS Engine", 1);
    requiredParts.add("SS Stasis Chamber", 1);
}

LinqCounter<std::string> ScienceVictory::unconstructedParts() const {
    LinqCounter<std::string> counter = requiredParts.clone();
    counter.remove(currentParts);
    return counter;
}

nlohmann::json ScienceVictory::toJson() const {
    nlohmann::json j;
    j["requiredParts"] = requiredParts.toJson();
    j["currentParts"] = currentParts.toJson();
    return j;
}

ScienceVictory ScienceVictory::fromJson(const nlohmann::json& j) {
    ScienceVictory victory;
    if (j.contains("currentParts")) victory.currentParts = LinqCounter<std::string>::fromJson(j["currentParts"]);
    if (j.contains("requiredParts")) victory.requiredParts = LinqCounter<std::string>::fromJson(j["requiredParts"]);
    return victory;
}

std::unordered_map<const TileResource*, int> CivilizationInfo::GetCivResources() const {
    std::unordered_map<const TileResource*, int> civResources;
    for (const auto& city : Cities) {
        if (!city) continue;
        for (const auto& [resource, amount] : city->GetCityResources())
            civResources[resource] += amount;
    }
    return civResources;
}

CityInfo* CivilizationInfo::GetCapital() const {
    for (const auto& city : Cities) {
        if (city && city->cityBuildings.IsBuilt("Palace")) return city.get();
    }
    return nullptr;
}

// 3e0e1b2a4: the year the game has reached. A turn is not a year: while the
// world is old one turn carries it forty years, and the nearer it comes to the
// present the smaller the step - upstream's own ladder of dates, which starts
// four thousand years before the common era and walks forward turn by turn.
int CivilizationInfo::getYear() const {
    if (turns <= 75)  return -4000 + turns * 40;
    if (turns <= 135) return -1000 + (turns - 75) * 25;
    if (turns <= 160) return 500 + (turns - 135) * 20;
    if (turns <= 210) return 1000 + (turns - 160) * 10;
    if (turns <= 270) return 1500 + (turns - 210) * 5;
    if (turns <= 320) return 1800 + (turns - 270) * 2;
    if (turns <= 440) return 1900 + (turns - 320);
    return 2020 + (turns - 440) / 2;
}

void CivilizationInfo::addNotification(const std::string& text) {
    notifications.emplace_back(text);
}

void CivilizationInfo::addNotification(const std::string& text, Vector2 location) {
    notifications.emplace_back(text, location);
}

bool CivilizationInfo::hasTutorial(const std::string& tutorialName) const {
    return std::find(tutorial.begin(), tutorial.end(), tutorialName) != tutorial.end();
}

bool GoldenAgeManager::isGoldenAge() const { return turnsLeftForCurrentGoldenAge > 0; }

int GoldenAgeManager::happinessRequiredForNextGoldenAge() const {
    if (!civInfo) return 500 + numberOfGoldenAges * 250;
    return (int)((500 + numberOfGoldenAges * 250) * (1 + (int)civInfo->Cities.size() / 100.0));
}

void GoldenAgeManager::enterGoldenAge() {
    if (!civInfo) return;
    // 98dbe3b84: whoever starts the golden age has already paid for it - the
    // happiness is spent by the caller, wonder included.
    int turnsToGoldenAge = 10;
    // Chichen Itza makes golden ages half again as long.
    if (civInfo->HasBuildingUnique("Golden Age length increases +50%"))
        turnsToGoldenAge = (int)(turnsToGoldenAge * 1.5f);
    // f7e7506b7: finishing Freedom makes golden ages half again as long.
    if (civInfo->hasPolicy("Freedom Complete")) turnsToGoldenAge = (int)(turnsToGoldenAge * 1.5f);
    turnsLeftForCurrentGoldenAge += turnsToGoldenAge;
    civInfo->addNotification("You have entered a golden age!");
}

void GoldenAgeManager::nextTurn(int happiness) {
    if (isGoldenAge()) { turnsLeftForCurrentGoldenAge--; return; }
    // 2d12f1fa8: happiness nobody needed this turn is put aside, and once there
    // is enough of it the civilization celebrates.
    if (happiness > 0) storedHappiness += happiness;
    if (storedHappiness > happinessRequiredForNextGoldenAge()) {
        storedHappiness -= happinessRequiredForNextGoldenAge();
        enterGoldenAge();
        numberOfGoldenAges++;
    }
}

nlohmann::json GoldenAgeManager::toJson() const {
    nlohmann::json j;
    j["storedHappiness"] = storedHappiness;
    j["numberOfGoldenAges"] = numberOfGoldenAges;
    j["turnsLeftForCurrentGoldenAge"] = turnsLeftForCurrentGoldenAge;
    return j;
}

void GoldenAgeManager::fromJson(const nlohmann::json& j) {
    storedHappiness = j.value("storedHappiness", 0);
    numberOfGoldenAges = j.value("numberOfGoldenAges", 0);
    turnsLeftForCurrentGoldenAge = j.value("turnsLeftForCurrentGoldenAge", 0);
}

// 3bb849726: CivilizationInfo only keeps the question it is asked all the time.
bool CivilizationInfo::IsGoldenAge() const { return goldenAges.isGoldenAge(); }

int CivilizationInfo::HappinessRequiredForNextGoldenAge() const {
    return goldenAges.happinessRequiredForNextGoldenAge();
}

bool CivilizationInfo::hasPolicy(const std::string& policyName) const {
    return std::find(policies.begin(), policies.end(), policyName) != policies.end();
}

int CivilizationInfo::GetNumberOfPolicies() const {
    // f7e7506b7: a branch completion is not a policy when counting them.
    int count = 0;
    for (const std::string& policy : policies)
        if (policy.size() <= 8 || policy.compare(policy.size() - 8, 8, "Complete") != 0) count++;
    return count;
}

int CivilizationInfo::GetCultureNeededForNextPolicy() const {
    // from https://forums.civfanatics.com/threads/the-number-crunching-thread.389702/
    const double baseCost = 25 + std::pow(GetNumberOfPolicies() * 6, 1.7);
    double cityModifier = 0.3 * ((int)Cities.size() - 1);
    if (hasPolicy("Representation")) cityModifier *= 2.0 / 3.0;
    double cost = std::round(baseCost * (1 + cityModifier));
    if (hasPolicy("Piety Complete")) cost *= 0.9;
    if (HasBuildingUnique("Culture cost of adopting new Policies reduced by 10%")) cost *= 0.9;
    return (int)cost - (int)cost % 5; // round down to nearest 5
}

bool CivilizationInfo::IsDefeated() const {
    if (!Cities.empty()) return false;
    if (!tileMap) return true;
    // 3eaf1afef: a settler still abroad keeps the civilization alive, so long as
    // it is ours - units are found on the tiles we hold, as there is nothing
    // else here that says whose a unit is.
    for (const auto& unit : tileMap->units) {
        if (!unit || unit->type != "Settler") continue;
        TileInfo* tile = tileMap->getTile(unit->x, unit->y);
        if (tile && tile->civInfo == this) return false;
    }
    return true;
}

bool CivilizationInfo::HasWonCulturalVictory() const {
    // Upstream counts the branch finishers, which are the policies named
    // "<branch> Complete" - see GetNumberOfPolicies.
    int branchesFinished = 0;
    for (const std::string& policy : policies)
        if (policy.size() > 8 && policy.compare(policy.size() - 8, 8, "Complete") == 0)
            branchesFinished++;
    return branchesFinished > 3;
}

// 51148ac34: the policy that completes a branch is not one a civilization may
// adopt on its own - upstream refuses it in the picker. There is no policy
// picker screen in the port yet (see the note in WorldScreen::update), so the
// rule waits for one alongside everything else that goes with it.
bool CivilizationInfo::CanAdoptPolicy() const {
    // c0927cf49: a policy that has already been paid for costs nothing.
    if (FreePolicies > 0) return true;
    return civStats.culture >= GetCultureNeededForNextPolicy();
}

void GreatPersonManager::addGreatPerson(const std::string& unitName) {
    if (!civInfo || !civInfo->tileMap || civInfo->Cities.empty()) return;
    // d81cb8cda: a great person appears next to the capital, and the
    // notification points there so the player can find it.
    CityInfo* capital = civInfo->Cities[0].get();
    civInfo->tileMap->placeUnitNearTile(capital->cityLocation, unitName);
    civInfo->addNotification("A " + unitName + " has been born!", capital->cityLocation);
}

nlohmann::json GreatPersonManager::toJson() const {
    nlohmann::json j;
    j["pointsForNextGreatPerson"] = pointsForNextGreatPerson;
    j["greatPersonPoints"] = greatPersonPoints.toJson();
    return j;
}

void GreatPersonManager::fromJson(const nlohmann::json& j) {
    pointsForNextGreatPerson = j.value("pointsForNextGreatPerson", 100);
    if (j.contains("greatPersonPoints"))
        greatPersonPoints = FullStats::fromJson(j["greatPersonPoints"]);
}

// d81cb8cda: a great person appears next to the capital. Wonders and social
// policies call this too, so it lives here rather than in a city.
void CivilizationInfo::AddGreatPerson(const std::string& unitName) {
    greatPeople.addGreatPerson(unitName);
}

bool CivilizationInfo::AdoptPolicy(const std::string& policyName) {
    const Policy* policy = nullptr;
    const GameBasics& basics = GameBasics::instance();
    const auto policyIt = basics.Policies.find(policyName);
    if (policyIt != basics.Policies.end()) policy = &policyIt->second;
    if (!policy || hasPolicy(policyName)) return false;
    // f2c790aec: a branch finisher is never picked by the player - finishing the
    // branch brings it along by itself (see below), so asking for it would only
    // hand out the bonus twice or give it away before its time.
    if (policy->isCompletionPolicy()) return false;
    for (const std::string& required : policy->requiredPolicies)
        if (!hasPolicy(required)) return false;
    if (!CanAdoptPolicy()) return false;

    // c0927cf49: a free policy is spent before any culture is.
    if (FreePolicies > 0) FreePolicies--;
    // 525a26e97: upstream found the pool could be asked for more culture than it
    // held, and made it shout rather than let the count fall below nothing. A
    // policy nobody can pay for is refused before this line (CanAdoptPolicy), so
    // there is nothing to subtract past zero.
    else civStats.culture -= GetCultureNeededForNextPolicy();
    policies.push_back(policyName);

    // Finishing every policy of a branch brings the branch's own bonus, which
    // upstream keeps in the list under "<branch> Complete".
    const auto branchIt = basics.PolicyBranches.find(policy->branch);
    if (branchIt != basics.PolicyBranches.end()) {
        const PolicyBranch& branch = branchIt->second;
        int policiesCompleteInBranch = 0;
        for (const Policy& branchPolicy : branch.policies)
            if (hasPolicy(branchPolicy.name)) policiesCompleteInBranch++;
        if (!branch.policies.empty() &&
            policiesCompleteInBranch == (int)branch.policies.size() - 1)
            policies.push_back(branch.policies.back().name);
    }

    if (policyName == "Collective Rule" && tileMap && GetCapital())
        tileMap->placeUnitNearTile(GetCapital()->cityLocation, "Settler");
    if (policyName == "Citizenship" && tileMap && GetCapital())
        tileMap->placeUnitNearTile(GetCapital()->cityLocation, "Worker");
    if (policyName == "Representation" || policyName == "Reformation") EnterGoldenAge();
    if (policyName == "Scientific Revolution") Tech.FreeTechs += 2;
    if (policyName == "Free Religion") FreePolicies++;
    // 439efd7a4: Legalism pays for a culture building in the first four cities.
    // ce7a7916c: only as many as there actually are - with fewer than four
    // cities asking for four made the game stumble.
    if (policyName == "Legalism") {
        for (int i = 0; i < (int)Cities.size() && i < 4; i++)
            if (Cities[i]) Cities[i]->cityBuildings.AddCultureBuilding();
    }
    // dd6805d17: policies change what a city produces, so every city works its
    // numbers out again right away rather than waiting for the next turn.
    for (const auto& city : Cities)
        if (city) city->updateCityStats();
    policiesCanBeAdopted = false;
    // 85ffcc58e: the reward for finishing Liberty is a great person of the
    // player's choosing.
    if (hasPolicy("Liberty Complete")) greatPersonCanBePicked = true;
    return true;
}

void CivilizationInfo::GreatPersonPointsForTurn() {
    // f7e7506b7: great person points are a civilization thing, so the cities
    // report theirs and then the four counters are checked.
    for (const auto& city : Cities) {
        if (city) greatPeople.greatPersonPoints.add(city->GetGreatPersonPoints());
    }
    CheckGreatPersonGeneration();
}

void CivilizationInfo::CheckGreatPersonGeneration() {
    greatPeople.civInfo = this;
    FullStats& points = greatPeople.greatPersonPoints;
    const int needed = greatPeople.pointsForNextGreatPerson;
    // d81cb8cda: each kind has its own great person, and every one that appears
    // makes the next twice as expensive.
    if (points.science > needed) {
        points.science -= needed;
        greatPeople.pointsForNextGreatPerson *= 2;
        greatPeople.addGreatPerson("Great Scientist");
    }
    if (points.production > needed) {
        points.production -= needed;
        greatPeople.pointsForNextGreatPerson *= 2;
        greatPeople.addGreatPerson("Great Engineer");
    }
    if (points.culture > needed) {
        points.culture -= needed;
        greatPeople.pointsForNextGreatPerson *= 2;
        greatPeople.addGreatPerson("Great Artist");
    }
    if (points.gold > needed) {
        points.gold -= needed;
        greatPeople.pointsForNextGreatPerson *= 2;
        greatPeople.addGreatPerson("Great Merchant");
    }
}

void CivilizationInfo::EnterGoldenAge() { goldenAges.enterGoldenAge(); }

void CivilizationInfo::EndTurn() {
    // 65bff0790: every city reports back what it actually produced, so that
    // production converted into gold or science reaches the treasury. The
    // happiness for the turn is added on its own below (2d12f1fa8), because a
    // golden age is a time of plenty where happiness stops being gathered.
    CivStats statsForTurn;
    // 0959cc3b6: the turn is taken over a copy of the list of cities, because a
    // city burning down takes itself out of that list while the turn is still
    // being walked - upstream says the same thing with toList().
    std::vector<CityInfo*> citiesThisTurn;
    for (auto& city : Cities)
        if (city) citiesThisTurn.push_back(city.get());
    for (CityInfo* city : citiesThisTurn) {
        statsForTurn += city->NextTurn();
        if (!city->razedToTheGround) continue;
        const bool wasCapital = city->IsCapital();
        // 7b2bf48e0: what it leaves behind is asked for before it is struck from
        // the list, since the city needs its own ground to leave a mark on.
        city->destroyCity();
        for (auto it = Cities.begin(); it != Cities.end(); ++it) {
            if (it->get() != city) continue;
            Cities.erase(it);
            // 0c71c39bc: a man may burn his own capital, and some do. Its palace
            // goes up in another of his cities instead - the first of those left
            // to him - which is what makes that one the capital from now on.
            if (wasCapital && !Cities.empty()) {
                auto& built = Cities[0]->cityBuildings.BuiltBuildings;
                if (std::find(built.begin(), built.end(), "Palace") == built.end())
                    built.push_back("Palace");
            }
            break;
        }
    }
    statsForTurn.happiness = 0;

    // f7e7506b7: when the culture of a turn is finally enough for a new policy
    // the player is asked to choose one - see WorldScreen, which still has to
    // grow the PolicyPickerScreen for that.
    const bool couldAdoptPolicyBefore = CanAdoptPolicy();
    civStats += statsForTurn;

    if (!couldAdoptPolicyBefore && CanAdoptPolicy()) policiesCanBeAdopted = true;

    // 3bb849726: happiness goes to the golden age manager, which either counts
    // the turn of an age that is already running or puts the surplus aside.
    goldenAges.nextTurn(GetHappinessForNextTurn());

    // 9d7399dd4: nobody should sit idle because there is nothing queued, so a
    // civilization with an empty research queue takes up the cheapest thing it
    // is still allowed to learn. Upstream does this for the enemy
    // civilizations, who have no player to choose for them; here it is every
    // civilization, since a game in the port has only the one.
    if (Tech.TechsToResearch.empty()) {
        Technology* cheapest = nullptr;
        for (const auto& entry : GameBasics::instance().technologies) {
            Technology* tech = entry.second.get();
            if (!tech) continue;
            if (Tech.IsResearched(tech->type) || !Tech.CanBeResearched(tech->type)) continue;
            if (!cheapest || tech->cost < cheapest->cost) cheapest = tech;
        }
        if (cheapest) Tech.TechsToResearch.push_back(cheapest->type);
    }

    // c932fffc3: whoever can pay for a policy takes one without being asked.
    // Upstream gives this to the enemy civilizations, who have nobody to choose
    // for them; here it is every civilization, there being no policy picker to
    // ask from (see the note at CanAdoptPolicy). One of the policies that are
    // open is taken at random, which is what upstream's Automation does.
    while (CanAdoptPolicy()) {
        std::vector<std::string> adoptable;
        for (const auto& entry : GameBasics::instance().Policies) {
            const Policy& policy = entry.second;
            // f2c790aec: a branch finisher arrives by itself once the branch is
            // full, and the branch itself is not one of the policies inside it.
            if (policy.isCompletionPolicy() || policy.branch.empty()) continue;
            if (hasPolicy(policy.name)) continue;
            bool missingRequirement = false;
            for (const std::string& required : policy.requiredPolicies)
                if (!hasPolicy(required)) missingRequirement = true;
            if (missingRequirement) continue;
            adoptable.push_back(policy.name);
        }
        if (adoptable.empty()) break;
        if (!AdoptPolicy(adoptable[std::rand() % (int)adoptable.size()])) break;
    }

    if (!Cities.empty())
        Tech.NextTurn(std::lround(statsForTurn.science));

    // 2f9d6af69 folded TileInfo.NextTurn - improvements in progress - into the
    // civilization's turn. a3730a348: the turn ends with every unit finishing
    // what it was busy with, and mending if it never stirred; only the start of
    // the next turn (StartTurn below) hands the movement back out.
    if (tileMap) {
        for (auto& tile : tileMap->tiles) {
            for (int unitId : tile->unitIds) {
                Unit* unit = UnitRegistry::instance().findById(unitId);
                if (!unit) continue;
                unit->doPostTurnAction(tile.get());
                if (unit->movesLeft >= (float)unit->maxMoves)
                    unit->heal(tile.get(), unit->owner == kBarbarianOwner ? std::string() : civName);
            }
            tile->NextTurn();
        }
    }
}

void CivilizationInfo::StartTurn() {
    if (!tileMap) return;
    for (auto& tile : tileMap->tiles) {
        if (tile->unitIds.empty()) continue;
        // Reset movement for the units standing on this tile. Units live in the
        // game-side registry keyed by the ids TileInfo keeps.
        for (int unitId : tile->unitIds) {
            Unit* unit = UnitRegistry::instance().findById(unitId);
            if (unit) unit->movesLeft = unit->maxMoves;
        }
    }
    // befb0561b: units with an order - walking somewhere, or automating
    // themselves - carry it out now that their movement is back. Upstream drives
    // this from a click on the unit, the port folds it into the turn.
    for (Unit* unit : UnitRegistry::instance().allUnits()) {
        if (!unit || unit->action.empty()) continue;
        TileInfo* tile = tileMap->getTile(unit->x, unit->y);
        if (tile && tile->x == unit->x && tile->y == unit->y) unit->doPreTurnAction(tile);
    }
}

void CivilizationInfo::NextTurn() {
    notifications.clear();
    // a3730a348: the whole turn in the right order - first every city and every
    // unit has its end of turn, and only when all of that is over does the next
    // turn begin and hand everybody their movement back. Upstream used to mix
    // the two, so that a unit could walk and be fallen on again before anyone
    // had seen who was coming.
    EndTurn();
    StartTurn();

    // 461bea0cb: turning a unit used to hang off the tile it stood on, so a unit
    // on its way somewhere got its turn once from here and once again from the
    // tile it walked onto - which is how it could cover two tiles' worth of
    // ground before the player saw it again. Upstream moved it onto MapUnit so
    // that every unit turns exactly once whoever owns the tile underneath; the
    // port never let TileInfo turn a unit, it only resets what each unit in play
    // has left, and the barbarians below are not given their movement twice.
    // 889072c72: once we are done, everyone else takes his turn - barbarians
    // walk towards whatever they can find and fall on it, which is all worked
    // out in Battle.
    // 541c73a9a: and every ten turns another barbarian warrior appears, out
    // where nobody can see him coming.
    if (tileMap) {
        Battle::automateMoves(tileMap, kBarbarianOwner);
        if (turns % 10 == 0) tileMap->placeBarbarianUnit();
    }

    // d81cb8cda: great people are born after everyone has had their turn.
    GreatPersonPointsForTurn();

    // f7e7506b7: every city is asked for its stats only once the turn is over -
    // a wonder built this turn has to show up in all of them.
    for (auto& city : Cities) {
        if (city) city->updateCityStats();
    }

    turns += 1;
}

bool CivilizationInfo::canFoundCityAt(Vector2 location) const {
    if (!tileMap) return true;
    // d7a08cfc0: two cities may not stand as close together as they used to -
    // no other city centre within three tiles, rather than within two, so that
    // the fields the new city works are not all the old city's already.
    for (const TileInfo* tile : tileMap->getTilesInDistance(location, 3)) {
        if (tile->IsCityCenter()) return false;
    }
    return true;
}

bool CivilizationInfo::canFoundCityAt(Vector2 location, int movesLeft) const {
    if (movesLeft == 0) return false;
    return canFoundCityAt(location);
}

CivStats CivilizationInfo::GetStatsForNextTurn() const {
    CivStats statsForTurn;
    for (const auto& city : Cities) {
        if (city) statsForTurn += city->getCityStats();
    }
    // 2d12f1fa8: happiness is gathered by CivilizationInfo itself, the turn
    // stats only carry what the cities produced.
    statsForTurn.happiness = 0;

    // f7e7506b7: roads and railroads cost gold to keep up, and Trade Unions
    // makes keeping them up a third cheaper.
    float transportationUpkeep = 0;
    if (tileMap) {
        for (auto& tile : tileMap->tiles) {
            // 39ea64b87: a city counts as a railroad stop, not as something the
            // civilization pays maintenance for.
            if (tile->IsCityCenter()) continue;
            if (tile->roadStatus == RoadStatus::Road) transportationUpkeep += 1;
            else if (tile->roadStatus == RoadStatus::Railroad) transportationUpkeep += 2;
        }
    }
    if (hasPolicy("Trade Unions")) transportationUpkeep *= 2.0f / 3.0f;
    statsForTurn.gold -= transportationUpkeep;

    // 8b176f062: and so does every soldier above the first three.
    statsForTurn.gold -= getUnitUpkeep();
    // Mandate Of Heaven turns a happy people into culture.
    // 5df19a9fb: a grumbling people is no mandate at all - the culture came of
    // happiness whether there was any or not, so an unhappy civilization was
    // handed culture for its misery.
    if (hasPolicy("Mandate Of Heaven")) {
        const int happiness = GetHappinessForNextTurn();
        if (happiness > 0) statsForTurn.culture += happiness / 2.0f;
    }
    // b6d235a4d: running at a loss is paid for out of research - science drops
    // by as much as the treasury is in the red.
    if (statsForTurn.gold < 0) statsForTurn.science += statsForTurn.gold;
    return statsForTurn;
}

int CivilizationInfo::getUnitUpkeep() const {
    // Upstream: half a gold for every unit past the first three, growing as the
    // game goes on - turns out of 400, which is how long a game lasts.
    const int freeUnits = 3;
    // 805fc5c73: Oligarchy keeps a man standing in a city for nothing, so his
    // upkeep is not counted and only those out in the field are paid for. A unit
    // is known by the tile it stands on, so whoever is on a city tile is asked
    // for there.
    std::unordered_set<int> garrisoned;
    if (hasPolicy("Oligarchy") && tileMap) {
        for (const auto& city : Cities) {
            if (!city) continue;
            TileInfo* centre = tileMap->getTile((int)city->cityLocation.x, (int)city->cityLocation.y);
            if (centre) for (int id : centre->unitIds) garrisoned.insert(id);
        }
    }
    int unitsInTheField = 0;
    for (const Unit* unit : UnitRegistry::instance().allUnits()) {
        if (!unit || unit->owner != kPlayerOwner) continue;
        if (garrisoned.count(unit->id)) continue;
        unitsInTheField++;
    }
    const int paidUnits = std::max(0, unitsInTheField - freeUnits);
    const float gameProgress = static_cast<float>(turns) / 400.0f;
    const float cost = 0.5f * static_cast<float>(paidUnits) * (1.0f + gameProgress);
    // Upstream raises this to 1+gameProgress/3 - "Why 3? No reason."
    const float finalCost = std::pow(cost, 1.0f + gameProgress / 3.0f);
    // 06c68302c: another fellow pays a share of this named in the difficulty -
    // a Settler's rivals keep their armies dearly, a Deity's cheaply. There is
    // nobody but the player to pay it here.
    return static_cast<int>(finalCost);
}

const Database::DifficultyData* CivilizationInfo::GetDifficulty() const {
    return Database::instance().getDifficulty(difficulty);
}

float CivilizationInfo::GetUnhappinessModifier() const {
    const Database::DifficultyData* difficultyData = GetDifficulty();
    return difficultyData ? difficultyData->unhappinessModifier : 1.0f;
}

float CivilizationInfo::GetResearchCostModifier() const {
    const Database::DifficultyData* difficultyData = GetDifficulty();
    return difficultyData ? difficultyData->researchCostModifier : 1.0f;
}

int CivilizationInfo::GetHappinessForNextTurn() const {
    // fe1b74c19: the reckoning is written down entry by entry as it is made -
    // see happinessBreakdown above.
    happinessBreakdown.clear();
    // 06c68302c: the happiness every civilization starts with is a number of
    // the difficulty now, not the fifteen it always was - a Settler's people
    // begin content and a Prince's begin already grumbling at the edges.
    const Database::DifficultyData* difficultyData = GetDifficulty();
    int happiness = difficultyData ? difficultyData->baseHappiness : baseHappiness;
    happinessBreakdown["Base happiness"] = (float)happiness;

    // 48f56e2e8: happiness comes from every *kind* of luxury the civilization
    // has access to, counted over the resources its cities work.
    int luxuryResources = 0;
    for (const auto& [resource, amount] : GetCivResources()) {
        if (resource && resource->resourceClass == "Luxury") luxuryResources++;
    }
    // f7e7506b7: Protectionism makes every luxury worth one more happiness.
    int happinessPerUniqueLuxury = 5;
    if (hasPolicy("Protectionism")) happinessPerUniqueLuxury += 1;
    happiness += luxuryResources * happinessPerUniqueLuxury; // 5 happiness for each unique luxury in civ
    happinessBreakdown["Luxury resources"] = (float)(luxuryResources * happinessPerUniqueLuxury);

    // fe1b74c19: a city's own reckoning is taken over entry by entry, so that
    // what cities cost and what buildings give back are listed apart.
    for (const auto& city : Cities) {
        if (!city) continue;
        happiness += static_cast<int>(city->GetCityHappiness());
        for (const auto& [source, amount] : city->happinessList)
            happinessBreakdown[source] += amount;
    }
    // Every social policy makes the people a little happier (f7e7506b7).
    // d7a08cfc0: and it is happiness *on top of* whatever the policies already
    // gave the cities below - upstream's Eiffel Tower used to wipe that entry
    // out and put its own count in its place, so a city with happy policies lost
    // them the moment the tower went up. Here one is added to the other.
    if (HasBuildingUnique("Provides 1 happiness per social policy")) {
        happiness += GetNumberOfPolicies();
        happinessBreakdown["Policies"] += (float)GetNumberOfPolicies();
    }
    return happiness;
}

} // namespace unciv