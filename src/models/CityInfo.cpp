#include "models/CityInfo.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/GameBasics.hpp"
#include "models/TileInfo.hpp"
#include "models/TileResource.hpp"
#include "models/Building.hpp"
#include "models/HexMath.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace unciv {

const std::vector<std::string> CityInfo::CityNames = {"Assur", "Ninveh", "Nimrud", "Kar-Tukuli-Ninurta", "Dur-Sharrukin"};

int CityInfo::getMaxHealth() const {
    // 17307f16f: what a city is whole at. 5fa9ad064: walls and every fortification
    // after them raise it, so a city that has been walled can swallow more hurt
    // before it falls than one standing open.
    int health = 200;
    for (const Building* built : cityBuildings.GetBuiltBuildings())
        if (built) health += built->cityHealth;
    return health;
}

int CityInfo::getStrengthForCombat() const {
    // 5fa9ad064: the strength of a city is reckoned the way the original game
    // reckons it, from a modder who went through that code: every city has some
    // strength for being a city at all, a capital rather more, two for every
    // five citizens, and five for standing on a hill.
    float strength = 8.0f;
    if (IsCapital()) strength += 2.5f;
    strength += (population / 5) * 2.0f;
    TileInfo* cityTile = GetTile();
    if (cityTile && cityTile->terrain == "TERRAIN_HILLS") strength += 5.0f;
    // as tech progresses so does city strength - the more of the tree the
    // civilization knows, the harder its cities are to take. Upstream's first
    // guess gave a late city fifteen and made it unassailable, and this is the
    // curve he replaced it with: barely half a point for the ancient world,
    // and a city that knows everything worth a hundred and eighteen more.
    float techsPercentKnown = 0.0f;
    if (civInfo) {
        const std::size_t total = GameBasics::instance().technologies.size();
        if (total != 0)
            techsPercentKnown = static_cast<float>(civInfo->Tech.TechsResearched.size()) /
                                static_cast<float>(total);
    }
    strength += std::pow(techsPercentKnown * 5.5f, 2.8f);
    // Whoever is standing in the city lends it his own strength, and only so
    // much of it as he still has left in him.
    if (cityTile && civInfo) {
        for (int unitId : cityTile->unitIds) {
            Unit* garrison = UnitRegistry::instance().findById(unitId);
            if (!garrison || garrison->owner != civInfo->ownerId) continue;
            if (garrison->isCivilian() || garrison->strength <= 0) continue;
            strength += garrison->strength * (garrison->health / 100.0f) * 0.2f;
            break;
        }
    }
    // 5fa9ad064: and whatever has been built into the walls themselves - which
    // is what this commit added Walls and a Castle for.
    for (const Building* built : cityBuildings.GetBuiltBuildings())
        if (built) strength += built->cityStrength;
    return static_cast<int>(strength);
}

int CityInfo::getRangedStrength() const {
    return std::max(1, static_cast<int>(std::round(getStrengthForCombat() * 0.75f)));
}

std::vector<Unit*> CityInfo::getBombardTargets() const {
    std::vector<Unit*> targets;
    if (hasAttackedThisTurn || !civInfo || !civInfo->tileMap) return targets;
    TileMap* tileMap = civInfo->tileMap;
    for (Unit* unit : UnitRegistry::instance().allUnits()) {
        if (!unit || unit->owner == civInfo->ownerId) continue;
        if (!tileMap->areAtWar(civInfo->ownerId, unit->owner)) continue;
        const int dist = TileMap::hexDistance((int)cityLocation.x, (int)cityLocation.y,
                                              unit->x, unit->y);
        if (dist <= 2) {
            TileInfo* t = tileMap->getTile(unit->x, unit->y);
            if (t && tileMap->isVisibleTo(civInfo->ownerId, t))
                targets.push_back(unit);
        }
    }
    return targets;
}

CityInfo::CityInfo() {
    cityLocation = Vector2::Zero();
}

CityInfo::CityInfo(CivilizationInfo* civInfo, Vector2 cityLocation)
    : cityLocation(cityLocation), civInfo(civInfo) {
    // c6ebb733a: the names come from the list the civilization itself carries in
    // Civilizations.json, the nth city taking the nth name. Only civilizations
    // without a list of their own fall back to the built-in one.
    const auto& civCityNames = GameBasics::instance().civilizationCities;
    const auto own = civCityNames.find(civInfo->civName);
    // d12b665e8: check city name uniqueness across every civilization in play.
    auto nameInUse = [&](const std::string& candidate) {
        if (civInfo->tileMap && !civInfo->tileMap->civilizations.empty()) {
            for (const CivilizationInfo* other : civInfo->tileMap->civilizations) {
                if (!other) continue;
                for (const auto& city : other->Cities)
                    if (city && city->Name == candidate) return true;
            }
            return false;
        }
        for (const auto& city : civInfo->Cities)
            if (city && city->Name == candidate) return true;
        return false;
    };
    const std::vector<std::string>& wanted =
        (own != civCityNames.end() && !own->second.empty()) ? own->second : CityNames;
    Name.clear();
    for (const std::string& candidate : wanted)
        if (!nameInUse(candidate)) { Name = candidate; break; }
    // 75b6a59ef: and when the list runs out, the next city is a New one - "New
    // Thebes". 64f8b3fef: of the New names, again the first not spoken for.
    if (Name.empty())
        for (const std::string& candidate : wanted)
            if (!nameInUse("New " + candidate)) { Name = "New " + candidate; break; }
    // 3db82c240: somebody indefatigable founded a fifteenth city, and every
    // "New" name was spoken for as well, so two cities ended up answering to
    // the same one. There is a third pass now - "Newer Thebes" - for whoever
    // runs even that list out.
    if (Name.empty())
        for (const std::string& candidate : wanted)
            if (!nameInUse("Newer " + candidate)) { Name = "Newer " + candidate; break; }
    if (Name.empty()) // even every Newer name spoken for: count, and let it be
        Name = "Newer " + wanted[civInfo->Cities.size() % wanted.size()];

    cityBuildings = CityBuildings(this);
    cityPopulation = CityPopulation();

    // 5b2884094: founding a city is worth telling the player about - and the
    // notification can point at the new city.
    civInfo->addNotification(Name + " has been founded!", cityLocation);

    // 214f64eff: a new city takes unowned tiles in ring 1, and its center tile.
    originalOwner = civInfo->civName;
    if (civInfo->tileMap) {
        for (TileInfo* tile : civInfo->tileMap->getTilesInDistance(cityLocation, 1)) {
            if (!tile) continue;
            if (tile->owner.empty()) {
                tile->owner = civInfo->civName;
                tile->civInfo = civInfo;
            }
        }
        TileInfo* center = civInfo->tileMap->getTile((int)cityLocation.x, (int)cityLocation.y);
        if (center) {
            center->owner = civInfo->civName;
            center->civInfo = civInfo;
            center->workingCity = Name;
            // 7a4b0232a: a city counts as a railroad stop for trade routes.
            center->roadStatus = RoadStatus::Railroad;
            // 060be89e5: founding a city clears the forest, jungle or marsh it
            // was built on - a city works the land, it does not keep the trees.
            if (center->feature == "FEATURE_FOREST" || center->feature == "FEATURE_JUNGLE" ||
                center->feature == "FEATURE_MARSH")
                center->feature = "FEATURE_NONE";
        }
    }

    AutoAssignWorker();
    // ede3a92c4: a freshly founded city already has stats to show.
    updateCityStats();
}

// 75f430100: a city only knows tiles it owns. Upstream put that check in here,
// moved it out again in 5d4003ecb and left it to the buildings that ask about
// nearby resources; the port keeps it on the ring, which answers both.
std::vector<TileInfo*> CityInfo::GetTilesInRange() const {
    std::vector<TileInfo*> tiles;
    if (!civInfo || !civInfo->tileMap) return tiles;
    for (TileInfo* tile : civInfo->tileMap->getTilesInDistance(cityLocation, 3)) {
        if (tile->owner == civInfo->civName) tiles.push_back(tile);
    }
    return tiles;
}

std::vector<TileInfo*> CityInfo::GetCityTiles() const {
    std::vector<TileInfo*> tiles = GetTilesInRange();
    if (tiles.empty()) {
        if (!civInfo || !civInfo->tileMap) return tiles;
        for (const Vector2& location : CityTileLocations) {
            TileInfo* tile = civInfo->tileMap->getTile((int)location.x, (int)location.y);
            if (tile) tiles.push_back(tile);
        }
    }
    return tiles;
}

bool CityInfo::HasTileLocation(const Vector2& location) const {
    for (const Vector2& owned : CityTileLocations) {
        if ((int)owned.x == (int)location.x && (int)owned.y == (int)location.y) return true;
    }
    return false;
}

int CityInfo::GetCityHappiness() const {
    // c50a919e2: every entry of the reckoning is named as it is made - see
    // happinessList above.
    // 94e9098ac: upstream used to fill in the very list it handed out, so that a
    // player reading a city's reckoning could catch it half-written from another
    // thread; it is now built apart and only then handed over. Here there is one
    // thread and one breath, and the finished table is what goes out.
    happinessList.clear();
    // 06c68302c: how much of a city's grumbling actually counts is written in
    // the difficulty - a Settler's crowded cities are barely heard, a Prince's
    // are heard in full. Both the toll of the city itself and that of every
    // soul in it are taken at that measure.
    // 8b259a3db: another fellow's cities are spared part of it besides, by a
    // second number in the difficulty - the harder the game the more he gets
    // away with. Nobody but the player has a city here to spare it to.
    float unhappinessModifier = civInfo ? civInfo->GetUnhappinessModifier() : 1.0f;
    if (civInfo && !civInfo->isPlayer) {
        if (const auto* diff = civInfo->GetDifficulty())
            unhappinessModifier = diff->aiUnhappinessModifier;
    }
    float happiness = -3.0f * unhappinessModifier; // -3 happiness per city
    happinessList["Cities"] = happiness;
    // -1 happiness per citizen, less once the civilization has learned how to
    // keep them happy (f7e7506b7: Democracy and Aristocracy).
    float unhappinessFromCitizens = population;
    if (civInfo && civInfo->hasPolicy("Democracy"))
        unhappinessFromCitizens -= GetSpecialistCount() * 0.5f;
    // 398b612d8: abilities are spelled the way they read in the civilopedia
    // now, so the wonder that keeps the people quiet is named by what it does.
    if (civInfo && civInfo->HasBuildingUnique("Unhappiness from population decreased by 10%"))
        unhappinessFromCitizens *= 0.9f;
    // 805fc5c73: it is Meritocracy that eases the grumbling of the people, not
    // Aristocracy - upstream had the two names crossed, and this was the commit
    // that put it right. Aristocracy keeps the people quiet another way below.
    if (civInfo && civInfo->hasPolicy("Meritocracy")) unhappinessFromCitizens *= 0.95f;
    happiness -= unhappinessFromCitizens * unhappinessModifier;
    happinessList["Population"] = -unhappinessFromCitizens * unhappinessModifier;

    float happinessFromPolicies = 0;
    if (civInfo && civInfo->hasPolicy("Aristocracy")) happinessFromPolicies += population / 10;
    // 68b64ca66: Military Caste - a city that keeps a garrison is a city whose
    // people sleep soundly, one happiness for each such city in the empire.
    if (civInfo && civInfo->hasPolicy("Military Caste") && HasGarrison())
        happinessFromPolicies += 1;
    if (civInfo && civInfo->hasPolicy("Monarchy") && IsCapital())
        happinessFromPolicies += population / 2;
    if (civInfo && civInfo->hasPolicy("Meritocracy") && IsConnectedToCapital(RoadStatus::Road))
        happinessFromPolicies += 1;
    happinessList["Policies"] = happinessFromPolicies;
    happiness += happinessFromPolicies;

    const float happinessFromBuildings = cityBuildings.GetStats().happiness;
    happinessList["Buildings"] = happinessFromBuildings;
    happiness += happinessFromBuildings;

    return (int)happiness;
}

std::unordered_map<const TileResource*, int> CityInfo::GetCityResources() const {
    std::unordered_map<const TileResource*, int> cityResources;
    for (const TileInfo* tile : GetTilesInRange()) {
        const TileResource* resource = tile->GetTileResource();
        if (!resource) continue;
        // A resource counts when it is improved, or when it lies under the city.
        if (resource->improvement != tile->improvement && !tile->IsCityCenter()) continue;
        // a23067632: iron and horses and the like are worth twice what a luxury
        // or a bonus is - a civilization does not trade in them, it builds with
        // them, and one mine feeds more than one foundry. Upstream counts two
        // for every tile that has one.
        cityResources[resource] += (resource->resourceClass == "Strategic") ? 2 : 1;
    }
    // b6f31af5a: resources that a standing building consumes (a factory burns
    // coal) are not available to the civilization any more.
    for (const Building* building : cityBuildings.GetBuiltBuildings()) {
        if (!building || building->requiredResource.empty()) continue;
        for (auto& [resource, amount] : cityResources) {
            if (resource && (resource->name == building->requiredResource ||
                             resource->type == building->requiredResource))
                amount--;
        }
    }
    return cityResources;
}

std::vector<std::string> CityInfo::GetLuxuryResources() const {
    std::vector<std::string> luxuryResources;
    for (const TileInfo* tile : GetTilesInRange()) {
        const TileResource* resource = tile->GetTileResource();
        if (!resource) continue;
        if (resource->resourceClass != "Luxury") continue;
        // 060be89e5: whatever lies under the city itself is always worked.
        const bool hasImprovement = resource->improvement == tile->improvement || tile->IsCityCenter();
        if (!hasImprovement) continue;
        if (std::find(luxuryResources.begin(), luxuryResources.end(), tile->resource) ==
            luxuryResources.end())
            luxuryResources.push_back(tile->resource); // upstream unique()
    }
    return luxuryResources;
}

int CityInfo::GetWorkingPopulation() const {
    int working = 0;
    for (const TileInfo* tile : GetTilesInRange()) {
        if (tile->workingCity == Name) working++;
    }
    return working - 1; // 1 is the city center
}

FullStats CityInfo::GetSpecialists() const {
    // 7b0b0b2f3: everybody slotted into a building plus whoever is unattached.
    FullStats allSpecialists = specialists;
    for (const auto& [buildingName, slotted] : buildingsSpecialists)
        allSpecialists += slotted;
    return allSpecialists;
}

int CityInfo::GetSpecialistCount() const {
    // d81cb8cda: a specialist is a citizen that is neither working a tile nor
    // idle, so the city knows how many people it still has to place.
    const FullStats specialists = GetSpecialists();
    return (int)(specialists.science + specialists.production +
                 specialists.culture + specialists.gold);
}

int CityInfo::GetFreePopulation() const {
    return population - GetWorkingPopulation() - GetSpecialistCount();
}

FullStats CityInfo::GetGreatPersonPoints() const {
    // 42e6ab1c6: what a city gathered this turn goes into the pool the whole
    // people draw from the moment its own turn comes to an end, before that turn
    // changes the count - before another citizen is born into it, and before a
    // city put to the torch stops being a city at all. Upstream gathered the
    // points after all of that, so the gathering came to nothing; a city asks
    // nothing of what it has already handed over.
    if (civInfo && greatPersonPointsHandedOverOnTurn == civInfo->turns) return FullStats();
    // d81cb8cda: specialists gather great person points for the whole
    // civilization, and some buildings gather some of their own.
    const FullStats specialists = GetSpecialists();
    FullStats points;
    points.gold = specialists.gold * 3;
    points.production = specialists.production * 3;
    points.culture = specialists.culture * 3;
    points.science = specialists.science * 3;
    for (const Building* building : cityBuildings.GetBuiltBuildings())
        if (building->greatPersonPoints != 0) {
            // The building names the kind of great person it gathers points for.
            FullStats buildingPoints;
            // Upstream names the whole great person, the Civ5 files we read
            // only the kind of him, so both spellings are understood.
            const std::string& kind = building->greatPersonType;
            auto isKind = [&kind](const char* suffix) {
                if (kind.size() < std::strlen(suffix)) return false;
                return kind.compare(kind.size() - std::strlen(suffix), std::strlen(suffix), suffix) == 0;
            };
            if (isKind("Artist")) buildingPoints.culture = building->greatPersonPoints;
            else if (isKind("Scientist")) buildingPoints.science = building->greatPersonPoints;
            else if (isKind("Merchant")) buildingPoints.gold = building->greatPersonPoints;
            else if (isKind("Engineer")) buildingPoints.production = building->greatPersonPoints;
            points.add(buildingPoints);
        }
    if (!civInfo) return points;
    // f7e7506b7: Hagia Sophia, Entrepreneurship and Freedom make them come
    // faster still (1.33 is upstream's Hagia Sophia multiplier).
    if (civInfo->HasBuildingUnique("+33% great person generation in all cities")) points = points * 1.33f;
    if (civInfo->hasPolicy("Entrepreneurship")) points.gold *= 1.25f;
    if (civInfo->hasPolicy("Freedom")) points = points * 1.25f;
    return points;
}

int CityInfo::FoodToNextPopulation() const {
    // civ v math, civilization.wikia
    double base = 15 + 6 * (population - 1) + std::floor(std::pow(population - 1, 1.8));
    if (civInfo && !civInfo->isPlayer) {
        if (const auto* diff = civInfo->GetDifficulty())
            base *= diff->aiCityGrowthModifier;
    }
    return std::max(1, (int)std::round(base));
}

std::vector<std::string> CityInfo::GetBuildingUniques() const {
    std::vector<std::string> uniques;
    for (const Building* building : cityBuildings.GetBuiltBuildings()) {
        if (!building || building->unique.empty()) continue;
        if (std::find(uniques.begin(), uniques.end(), building->unique) == uniques.end())
            uniques.push_back(building->unique);
    }
    return uniques;
}

bool CityInfo::HasBuildingUnique(const std::string& unique) const {
    const std::vector<std::string> uniques = GetBuildingUniques();
    return std::find(uniques.begin(), uniques.end(), unique) != uniques.end();
}

TileInfo* CityInfo::GetTile() const {
    if (!civInfo || !civInfo->tileMap) return nullptr;
    return civInfo->tileMap->getTile((int)cityLocation.x, (int)cityLocation.y);
}

bool CityInfo::IsCapital() const {
    return civInfo && civInfo->GetCapital() == this;
}

bool CityInfo::HasGarrison() const {
    TileInfo* centre = GetTile();
    return centre && !centre->unitIds.empty();
}

bool CityInfo::IsConnectedToCapital() const {
    return IsConnectedToCapital(RoadStatus::Road);
}

bool CityInfo::IsConnectedToCapital(RoadStatus roadType) const {
    if (!civInfo) return false;
    const CityInfo* capital = civInfo->GetCapital();
    if (!capital || capital == this) return false;
    TileInfo* capitalTile = capital->GetTile();
    TileInfo* cityTile = GetTile();
    if (!capitalTile || !cityTile) return false;

    // Flood fill outwards from the city until we run into the capital, exactly
    // upstream: reached tiles are never checked twice.
    std::vector<TileInfo*> tilesReached;
    std::vector<TileInfo*> tilesToCheck{cityTile};
    auto contains = [](const std::vector<TileInfo*>& list, const TileInfo* tile) {
        return std::find(list.begin(), list.end(), tile) != list.end();
    };

    while (!tilesToCheck.empty()) {
        std::vector<TileInfo*> newTiles;
        for (TileInfo* tile : tilesToCheck) {
            for (TileInfo* maybeNewTile : civInfo->tileMap->getTilesInDistance(
                     Vector2((float)tile->x, (float)tile->y), 1)) {
                if (contains(tilesReached, maybeNewTile)) continue;
                if (contains(tilesToCheck, maybeNewTile)) continue;
                if (contains(newTiles, maybeNewTile)) continue;
                // A road connection may hop over any tile that has a road, a
                // railroad connection only runs along railroads.
                if (roadType == RoadStatus::Road && maybeNewTile->roadStatus == RoadStatus::None)
                    continue;
                if (roadType == RoadStatus::Railroad && maybeNewTile->roadStatus != roadType)
                    continue;
                newTiles.push_back(maybeNewTile);
            }
        }
        if (contains(newTiles, capitalTile)) return true;
        tilesReached.insert(tilesReached.end(), tilesToCheck.begin(), tilesToCheck.end());
        tilesToCheck = std::move(newTiles);
    }
    return false;
}

bool CityInfo::HasNonWorkingPopulation() const {
    return GetFreePopulation() > 0;
}

void CityInfo::updateCityStats() {
    FullStats stats;
    // e07859093: every entry is reckoned into a fresh table before the old one
    // is replaced - upstream did this because another thread could be reading
    // the old reckoning while the new one was being made. One thread here, so
    // the whole city is reckoned before anybody asks to see it.
    // b6f31af5a: happiness moved into GetCityHappiness so that the civilization
    // can add it up before deciding how much food its cities may keep.
    stats.science = population;

    // Working ppl
    for (const TileInfo* tile : GetTilesInRange()) {
        // 86d837802: the tile is asked what it would give *this* city, so that
        // buildings like the university show up in the numbers right away.
        if (tile->workingCity == Name) stats.add(tile->GetTileStats(this));
    }
    // d81cb8cda: specialists give more than their tile-bound counterparts -
    // 7b0b0b2f3: counted over every building's specialists, so they have to be
    // gathered before anything else uses them.
    const FullStats specialists = GetSpecialists();

    // culture and science 3 each, production and gold 2 each.
    stats.culture += specialists.culture * 3;
    stats.production += specialists.production * 2;
    stats.science += specialists.science * 3;
    stats.gold += specialists.gold * 2;
    // f7e7506b7: Commerce and Rationalism give every specialist another point
    // of gold or science on top.
    if (civInfo && civInfo->hasPolicy("Commerce Complete"))
        stats.gold += GetSpecialistCount();
    if (civInfo && civInfo->hasPolicy("Secularism"))
        stats.science += GetSpecialistCount() * 2;

    // idle ppl
    stats.production += GetFreePopulation();
    stats.food -= population * 2;

    // 7a4b0232a: a city linked to the capital earns trade route gold
    // (http://civilization.wikia.com/wiki/Trade_route_(Civ5)).
    if (!IsCapital() && IsConnectedToCapital(RoadStatus::Road)) {
        const CityInfo* capital = civInfo->GetCapital();
        if (capital) {
            double goldFromTradeRoute = capital->population * 0.15 + population * 1.1 - 1;
            // Machu Pichu speciality - 398b612d8: named by its effect.
            if (civInfo && civInfo->hasPolicy("Trade Unions")) goldFromTradeRoute += 2;
            if (civInfo && civInfo->HasBuildingUnique("Gold from all trade routes +25%"))
                goldFromTradeRoute *= 1.25;
            stats.gold += (float)goldFromTradeRoute;
        }
    }

    stats.add(cityBuildings.GetStats());

    // f7e7506b7: most policies are a small bonus to every city - or to the
    // capital only - and are added once the city's own buildings are counted.
    if (civInfo) {
        if (civInfo->hasPolicy("Tradition") && IsCapital()) stats.culture += 3;
        if (civInfo->hasPolicy("Landed Elite") && IsCapital()) stats.food += 2;
        if (civInfo->hasPolicy("Tradition Complete")) stats.food += 2;
        if (civInfo->hasPolicy("Monarchy") && IsCapital()) stats.gold += population / 2;
        if (civInfo->hasPolicy("Liberty")) stats.culture += 1;
        // 68b64ca66: and a garrisoned city under Military Caste is a city with a
        // garrison to keep - two culture besides, for the soldiers' own keeping.
        if (civInfo->hasPolicy("Military Caste") && HasGarrison()) stats.culture += 2;
        if (civInfo->hasPolicy("Republic")) stats.production += 1;
        if (civInfo->hasPolicy("Universal Suffrage")) stats.production += population / 5;
        if (civInfo->hasPolicy("Free Speech")) stats.culture += population / 2;
    }

    // 45a791d18: percentage bonuses first, maintenance is subtracted afterwards
    // so that it is not multiplied by the bonuses.
    FullStats statPercentBonuses = cityBuildings.GetStatPercentBonuses();
    // 45869c5a0: a railroad to the capital is worth +25% production. The
    // capital itself always counts as connected (ede3a92c4).
    if (IsCapital() || IsConnectedToCapital(RoadStatus::Railroad))
        statPercentBonuses.production += 25;
    // 2d12f1fa8: everyone works harder in a golden age.
    if (civInfo && civInfo->IsGoldenAge()) statPercentBonuses.production += 20;
    const Building* buildingBeingBuilt = cityBuildings.GetGameBuilding(cityBuildings.CurrentBuilding);
    const bool buildingWonder = buildingBeingBuilt && buildingBeingBuilt->isWonder();
    // Marble in the empire speeds wonders up - and so does Aristocracy.
    if (civInfo && buildingWonder) {
        for (const auto& [resource, amount] : civInfo->GetCivResources())
            if (resource && resource->name == "Marble") { statPercentBonuses.production += 15; break; }
        if (civInfo->hasPolicy("Aristocracy")) statPercentBonuses.production += 15;
    }
    // Computers: every city runs a little more smoothly.
    if (civInfo && civInfo->Tech.IsResearched("Computers")) {
        statPercentBonuses.production += 10;
        statPercentBonuses.science += 10;
    }
    // f7e7506b7: most of the later policies are percentage bonuses, and they are
    // the reason the civilization adopted them in the first place.
    if (civInfo) {
        if (civInfo->hasPolicy("Collective Rule") && IsCapital() &&
            cityBuildings.CurrentBuilding == "Settler")
            statPercentBonuses.production += 50;
        if (civInfo->hasPolicy("Republic") && buildingBeingBuilt)
            statPercentBonuses.production += 5;
        // 68b64ca66: Warrior Code - melee units are drilled faster than the rest
        // of the army, a fifth more production towards each of them.
        if (civInfo->hasPolicy("Warrior Code")) {
            const Unit* unitBeingBuilt = cityBuildings.GetGameUnit(cityBuildings.CurrentBuilding);
            if (unitBeingBuilt && unitBeingBuilt->isMelee())
                statPercentBonuses.production += 20;
        }
        // 040866609: Total War puts the whole city behind whoever is being
        // raised for the army - a sixth more production for any man who fights,
        // and none of it for the settler or the worker.
        if (civInfo->hasPolicy("Total War")) {
            const Unit* unitBeingBuilt = cityBuildings.GetGameUnit(cityBuildings.CurrentBuilding);
            if (unitBeingBuilt && !unitBeingBuilt->isCivilian())
                statPercentBonuses.production += 15;
        }
        if (civInfo->hasPolicy("Reformation"))
            for (const Building* built : cityBuildings.GetBuiltBuildings())
                if (built->isWonder()) { statPercentBonuses.culture += 33; break; }
        if (civInfo->hasPolicy("Commerce") && IsCapital()) statPercentBonuses.gold += 25;
        if (civInfo->hasPolicy("Sovereignty") && civInfo->GetHappinessForNextTurn() >= 0)
            statPercentBonuses.science += 15;
    }
    // b6f31af5a: an unhappy civilization loses the food bonus altogether.
    const bool isUnhappy = civInfo && civInfo->GetHappinessForNextTurn() < 0;
    if (!isUnhappy) stats.food *= 1 + statPercentBonuses.food / 100;
    stats.gold *= 1 + statPercentBonuses.gold / 100;
    // 4a6a6d912: production is multiplied first, so that "Produce Gold" and
    // "Produce Science" below turn the boosted production into gold or science.
    stats.production *= 1 + statPercentBonuses.production / 100;
    if (cityBuildings.CurrentBuilding == CityBuildings::Gold)
        stats.gold += stats.production / 4;
    if (cityBuildings.CurrentBuilding == CityBuildings::Science) {
        float scienceProduced = stats.production / 4;
        // Building-unique and Rationalism both make producing science pay more.
        if (civInfo && civInfo->HasBuildingUnique("ScienceConversionIncrease"))
            scienceProduced = stats.production / 3;
        if (civInfo && civInfo->hasPolicy("Rationalism")) scienceProduced *= 1.33f;
        stats.science += scienceProduced;
    }
    stats.science *= 1 + statPercentBonuses.science / 100;
    stats.culture *= 1 + statPercentBonuses.culture / 100;

    stats.gold -= cityBuildings.GetMaintainanceCosts();

    // f7e7506b7: specialists eat less under Civil Society, and the Tradition
    // policies keep the whole city better fed.
    if (civInfo) {
        if (civInfo->hasPolicy("Civil Society")) stats.food += GetSpecialistCount();
        if (civInfo->hasPolicy("Landed Elite") && IsCapital()) stats.food *= 1.1f;
        if (civInfo->hasPolicy("Tradition Complete")) stats.food *= 1.15f;
        // An unhappy civilization only keeps a quarter of its surplus food.
        if (civInfo->GetHappinessForNextTurn() < 0) stats.food /= 4;
    }

    // 895b4b55e: a city is never wholly idle - however little there is for it to
    // work with, it still turns out one hammer a turn. Before this the first
    // turns of a brand new city could come to nothing at all.
    if (stats.production < 1) stats.production = 1;

    cityStats = stats;
}

// 414025dbb: upstream fixed a crash at the start of a new game by turning every
// lazily-evaluated statistic in CityStats into a plain function call. The port
// has no lazy properties, so they were functions from the start - what is worth
// keeping from that commit is the habit of working out each bonus in order and
// only then folding it into the total, which is what this does.
FullStats CityInfo::getCityStats() const {
    return cityStats;
}

int CityInfo::getCultureToNextTile() const {
    // http://civilization.wikia.com/wiki/Mathematics_of_Civilization_V says 20+(10(t-1))^1.1,
    // https://www.reddit.com/r/civ/comments/58rxkk/ has it (per game XML files) at 6*(t+0.4813)^1.3.
    // The second seems to be more based, so we go with that.
    double a = 6 * std::pow(tilesClaimed + 1.4813, 1.3);
    // Angkor Wat speciality
    if (civInfo && civInfo->HasBuildingUnique("Cost of acquiring new tiles reduced by 25%")) a *= 0.75;
    // c0927cf49: Tradition speeds up border growth as well.
    if (civInfo && civInfo->hasPolicy("Tradition")) a *= 0.75;
    return (int)std::round(a);
}

FullStats CityInfo::NextTurn() {
    FullStats stats = cityStats;

    // See GetGreatPersonPoints - the points are handed over before any of the
    // turn's own business below can change how many there were.
    if (civInfo) {
        civInfo->greatPeople.greatPersonPoints.add(GetGreatPersonPoints());
        greatPersonPointsHandedOverOnTurn = civInfo->turns;
    }

    // 5fa9ad064: a city mends itself a little every turn and readies its ranged defense.
    health = std::min(getMaxHealth(), health + 20);
    hasAttackedThisTurn = false;

    if (cityBuildings.CurrentBuilding == CityBuildings::Settler && stats.food > 0) {
        stats.production += stats.food;
        stats.food = 0;
    }

    // Stats are floats now, so they are rounded where the original rounds them.
    // Food into the store: starvation shrinks the city, a full store grows it.
    // efef41541: except while it is burning - a city being razed neither grows
    // nor starves, it only empties, so its food is left out of the reckoning
    // altogether for these turns.
    if (!isBeingRazed) {
        // e40bc9115: what a turn is worth is rounded to the nearest loaf rather
        // than always to the one below it, and a turn that eats more than it
        // grows is complained about there and then - before, the news only came
        // once the store itself had run dry.
        const int foodThisTurn = (int)std::round(stats.food);
        foodStored += foodThisTurn;
        if (foodThisTurn < 0 && civInfo)
            civInfo->addNotification(Name + " is starving!", cityLocation);
        if (foodStored < 0) { // starvation!
            // e40bc9115: and a city starves down to its last man and no further -
            // a place with nobody left in it is not a city that is hungry.
            if (population > 1) population--;
            foodStored = 0;
            // c6e344b16: dead men work no tiles - whoever starved to death leaves his
            // field, and the worst of them goes first. Upstream also tries to take the
            // tile away from whoever is standing on it, which the port expresses as
            // the tile no longer belonging to this city.
            unassignExtraPopulation();
        }
        if (foodStored >= FoodToNextPopulation()) { // growth!
            foodStored -= FoodToNextPopulation();
            // Aqueduct special: part of the food carries over. 398b612d8: the
            // ability is spelled out ("40% of food is carried over ...") instead
            // of being a machine name.
            if (HasBuildingUnique("40% of food is carried over after a new citizen is born"))
                foodStored += (int)(0.4f * FoodToNextPopulation());
            // edc3e730b and f90f2026e: the Medical Lab's gift used to ride in the
            // words written under its name, so it was said but never done; it is
            // spelled out as a named ability now, and a city that has it keeps a
            // quarter of what it takes a new citizen to make.
            if (HasBuildingUnique("25% of food carried over after a new citizen is born"))
                foodStored += (int)(0.25f * FoodToNextPopulation());
            population++;
            AutoAssignWorker();
            if (civInfo) civInfo->addNotification(Name + " has grown!", cityLocation);
        }
    }

    cityBuildings.NextTurn(stats);

    // 2f9d6af69: tile upkeep runs over the whole map in
    // CivilizationInfo::NextTurn now, not per city.
    cultureStored += stats.culture;
    if (cultureStored >= getCultureToNextTile()) {
        addNewTile();
        if (civInfo) civInfo->addNotification(Name + " has expanded its borders!", cityLocation);
    }

    // 0959cc3b6: and for a city that is being put to the torch the turn is a
    // grimmer one - another soul gone, another field abandoned, and once there
    // is nobody left in it the city is struck from the civilization's list,
    // which is to say it stops existing at all. The removal itself is left to
    // whoever walked the cities this turn, since a city cannot well take itself
    // out of the list it is standing in.
    if (isBeingRazed) {
        population--;
        unassignExtraPopulation();
        // c5e4a7550: a burning city sometimes counted one soul fewer than it
        // had - by roads of arithmetic the original did not foresee - and then
        // never quite reached the empty it was waiting for, so a city with no
        // one left in it went on burning for ever. Anything at or below empty
        // is taken as empty now.
        if (population <= 0) {
            population = 0;
            razedToTheGround = true;
            if (civInfo)
                civInfo->addNotification(Name + " has been razed to the ground!", cityLocation);
        }
    }

    return stats;
}

// 0959cc3b6: the fields a city works cannot outnumber the men in it, so the
// worst of them is given up first - the same letting-go starvation used to do
// on its own, which upstream pulled out here so that a burning city could share
// it. c6e344b16 is the commit that first made the dead stop working.
// b5adf08db: a city taken by force used to arrive with more people placed than it
// has souls - every man still standing on a field and every specialist still in a
// slot came along with it - so it began its new life with negative free
// population and earned yields for people who were not there. Upstream's answer
// is a call to this function at the moment the city changes hands.
// 6934ed0b0: and it must come before the city is handed over rather than after:
// once another civilization holds the ground, no field answers to this city any
// more, so the asking found nobody left to send home and the call came to
// nothing - the same letting-go, only said too late to be heard. TileMap::
// conquerCity says it at the right moment, before the tiles change hands.
// af8b30778 in that same function sends home everybody working beyond the
// innermost ring once the city has fallen, so the count does not run as far
// wrong here as it did upstream, but the specialists still rode along.
void CityInfo::unassignExtraPopulation() {
    if (population < 0) population = 0;
    // b8d9e432e: an enemy city spreading over ground of ours leaves whoever was
    // working it stuck there, hired out to somebody else for good. Before
    // anything is trimmed to the men there are, every field the city no longer
    // owns is given up, whoever is standing on it.
    if (civInfo && civInfo->tileMap) {
        for (TileInfo* tile : civInfo->tileMap->getTilesInDistance(cityLocation, 3)) {
            if (!tile || tile->workingCity != Name) continue;
            if (tile->owner != civInfo->civName) tile->workingCity.clear();
        }
    }
    // 44be2b6d6: a city that has more people placed than it has souls sends its
    // specialists home before it takes a man off the land - one of whichever kinds
    // still has anybody in it, picked at random, and only once no specialist is
    // left does the worst field go. Upstream counted fields alone, so a city that
    // had slotted every spare soul into a university never touched them and went
    // on starving with fewer people than it had placed: the "negative population"
    // the commit speaks of, which showed as yields nobody was earning.
    while (GetFreePopulation() < 0) {
        if (GetSpecialistCount() > 0) {
            // Every kind still holding somebody is eligible, whether those people
            // are the city's own specialists or slotted into a building
            // (7b0b0b2f3) - upstream drew from a single set, and a building's
            // specialists are that set's successors here.
            std::vector<std::pair<FullStats*, float CivStats::*>> slotted;
            auto collectSlots = [&slotted](FullStats& stats) {
                if (stats.science > 0) slotted.emplace_back(&stats, &CivStats::science);
                if (stats.production > 0) slotted.emplace_back(&stats, &CivStats::production);
                if (stats.gold > 0) slotted.emplace_back(&stats, &CivStats::gold);
                if (stats.culture > 0) slotted.emplace_back(&stats, &CivStats::culture);
            };
            collectSlots(specialists);
            for (auto& slottedInBuilding : buildingsSpecialists)
                collectSlots(slottedInBuilding.second);
            // Upstream asks for whichever field or specialist regardless of
            // whether there is one and comes to grief on the nothing; a city with
            // nothing left to give up simply stops here.
            if (slotted.empty()) break;
            const auto picked = slotted[std::rand() % (int)slotted.size()];
            picked.first->*picked.second -= 1;
            continue;
        }
        TileInfo* worstWorked = nullptr;
        double worstRank = 0;
        for (TileInfo* tile : GetTilesInRange()) {
            if (!tile || tile->workingCity != Name) continue;
            const double rank = rankTile(tile);
            if (!worstWorked || rank < worstRank) { worstWorked = tile; worstRank = rank; }
        }
        // 39b9a6559: a city with fewer fields to work than it has men gives up
        // nothing at all - without this guard a new city, which has not yet
        // spread to any tile beyond its own, tried to cast off a field it had
        // no claim to and fell over.
        if (!worstWorked) break;
        worstWorked->workingCity.clear();
    }
}

TileInfo* CityInfo::getNextTileToExpandTo() const {
    if (!civInfo || !civInfo->tileMap) return nullptr;

    // 214f64eff: tiles are gained in layers - ring 2 first, then ring 3 - and
    // each layer only hands over its single best tile. fd5aaaeee lets the search
    // run out to ring 5, which is what a city hemmed in by its neighbours needs.
    for (int distance = 2; distance < 6; distance++) {
        std::vector<TileInfo*> tiles = civInfo->tileMap->getTilesInDistance(cityLocation, distance);
        std::vector<TileInfo*> unowned;
        for (TileInfo* tile : tiles) {
            if (!tile->owner.empty()) continue;
            // 5df19a9fb: borders grow outwards from what is already theirs, so
            // only a field touching one this civilization owns can be claimed -
            // a city can no longer reach across a neighbour's land for a field
            // it fancies, which is how tiles used to change hands unasked.
            // The map itself is asked, not the tile - a tile nobody owns keeps
            // no pointer to a civilization, and would answer that it has no
            // neighbours at all.
            bool touchesOwn = false;
            for (TileInfo* neighbour :
                 civInfo->tileMap->getTilesInDistance(Vector2((float)tile->x, (float)tile->y), 1))
                if (neighbour && neighbour->owner == civInfo->civName) { touchesOwn = true; break; }
            if (touchesOwn) unowned.push_back(tile);
        }
        if (unowned.empty()) continue;

        TileInfo* tileChosen = nullptr;
        double tileChosenRank = 0;
        for (TileInfo* tile : unowned) {
            double rank = rankTile(tile);
            if (rank > tileChosenRank) {
                tileChosenRank = rank;
                tileChosen = tile;
            }
        }
        return tileChosen;
    }
    return nullptr;
}

// 571000171: this commit was mostly screen work - a button next to each field
// the city covets, and its own small exceptions for a purchase the treasury
// cannot meet and for a unit told to walk where it cannot walk (Unit.cpp is
// another's ground, and refuses a bad move by doing nothing). It also stopped
// the barbarians being offered as an introduction in trade, which wants a
// trading screen the port does not keep. Only the buying itself is ported.
// 7c0179b26: a city may not acquire a field it does not touch - upstream offers
// the Acquire button only for a field with one of this city's own fields beside
// it, so a city cannot reach across ground it does not hold and take what lies
// beyond. The port offers no such button at all, and the borders it grows by
// culture already reach only to fields touching ground the civilization owns
// (5df19a9fb, above), so no field is taken over such a gap here.
// TODO(7c0179b26): needs the city screen's tile table (src/game/CityScreen.cpp),
// owned by another area - the check belongs where the button is offered.
// 26a4a3738: nor a field this very city already holds - upstream's screen would
// hand a city ground that was already its own, which gave it away and took it
// back again in the same breath. A field here belongs to the civilization and is
// worked by one of its cities, and nothing hands one city's field to another, so
// the case this commit closed never arises.
bool CityInfo::canBuyTile(const TileInfo* tile) const {
    if (!tile || !civInfo || !civInfo->tileMap) return false;
    if (!tile->owner.empty()) return false;
    const int dist = TileMap::hexDistance((int)cityLocation.x, (int)cityLocation.y,
                                          tile->x, tile->y);
    if (dist < 1 || dist > 3) return false;
    // 7c0179b26: a city may only buy a tile adjacent to ground it already holds.
    bool touchesOwn = false;
    for (const TileInfo* nb :
         civInfo->tileMap->getTilesInDistance(Vector2((float)tile->x, (float)tile->y), 1)) {
        if (nb && nb != tile && nb->owner == civInfo->civName) {
            touchesOwn = true;
            break;
        }
    }
    if (!touchesOwn) return false;
    return civInfo->civStats.gold >= getGoldCostOfTile(tile);
}

bool CityInfo::buyTile(TileInfo* tile) {
    if (!canBuyTile(tile)) return false;
    const int goldCost = getGoldCostOfTile(tile);
    civInfo->civStats.gold -= goldCost;

    tile->owner = civInfo->civName;
    tile->civInfo = civInfo;
    if (GetFreePopulation() > 0) AutoAssignWorker();
    updateCityStats();
    return true;
}

bool CityInfo::toggleWorkTile(TileInfo* tile) {
    if (!tile || !civInfo) return false;
    if (tile->IsCityCenter()) return false;
    if (tile->owner != civInfo->civName) return false;
    const int dist = TileMap::hexDistance((int)cityLocation.x, (int)cityLocation.y,
                                          tile->x, tile->y);
    if (dist < 1 || dist > 3) return false;

    if (tile->workingCity == Name) {
        tile->workingCity.clear();
        updateCityStats();
        return true;
    }
    if (!tile->workingCity.empty()) return false; // worked by another city
    if (GetFreePopulation() <= 0) {
        // Free up the lowest-ranked worked tile to move a citizen here.
        TileInfo* worst = nullptr;
        double worstRank = 0.0;
        for (TileInfo* candidate : GetTilesInRange()) {
            if (!candidate || candidate == tile || candidate->IsCityCenter()) continue;
            if (candidate->workingCity != Name) continue;
            double rank = rankTile(candidate);
            if (!worst || rank < worstRank) { worst = candidate; worstRank = rank; }
        }
        if (!worst) return false;
        worst->workingCity.clear();
    }
    tile->workingCity = Name;
    updateCityStats();
    return true;
}

bool CityInfo::assignSpecialist(const std::string& buildingName,
                                const std::string& statType, int delta) {
    if (delta == 0 || !civInfo) return false;
    const Building* b = cityBuildings.GetGameBuilding(buildingName);
    if (!b || !cityBuildings.IsBuilt(buildingName)) return false;

    auto slotPtr = [&](FullStats& s) -> float* {
        if (statType == "science") return &s.science;
        if (statType == "production") return &s.production;
        if (statType == "gold") return &s.gold;
        if (statType == "culture") return &s.culture;
        return nullptr;
    };

    FullStats maxSlots = b->specialistSlots;
    float* maxPtr = slotPtr(maxSlots);
    if (!maxPtr || *maxPtr <= 0.0f) return false;

    FullStats& cur = buildingsSpecialists[buildingName];
    float* curPtr = slotPtr(cur);
    if (!curPtr) return false;

    if (delta > 0) {
        if (*curPtr + 1.0f > *maxPtr) return false;
        if (GetFreePopulation() <= 0) {
            // Pull a citizen from the worst worked tile if needed.
            TileInfo* worst = nullptr;
            double worstRank = 0.0;
            for (TileInfo* candidate : GetTilesInRange()) {
                if (!candidate || candidate->IsCityCenter() || candidate->workingCity != Name) continue;
                double rank = rankTile(candidate);
                if (!worst || rank < worstRank) { worst = candidate; worstRank = rank; }
            }
            if (!worst) return false;
            worst->workingCity.clear();
        }
        *curPtr += 1.0f;
    } else {
        if (*curPtr <= 0.0f) return false;
        *curPtr -= 1.0f;
        AutoAssignWorker();
    }
    updateCityStats();
    return true;
}

int CityInfo::getGoldCostOfTile(const TileInfo* tile) const {
    if (!tile) return 0;
    // The distance is upstream's arialDistanceTo - how far apart the two fields
    // are on each axis, added together - which that same commit pinned to a
    // whole number. Our tiles are counted in whole fields already, so it comes
    // to the same thing without saying so.
    // 7e6fa0e89: the first reckoning added the two axes together, which counts a
    // step along one of them twice over on a hex map - the further out you buy,
    // the dearer than it should be. The distance between two hexes is whichever
    // of the three ways of counting is longest, which hexDistance asks for here.
    // 50c2ad457: America, whose ways are written into the game by name alone,
    // pays half for every field it buys, and its soldiers see one field further.
    // The port has no civ picked but its own and reads no such saying out of
    // Civilizations.json - what it does have is America's own list of city
    // names, added that day alongside the two halves that go with them.
    const int distanceFromCenter = TileMap::hexDistance((int)cityLocation.x, (int)cityLocation.y,
                                                        tile->x, tile->y);
    // Seven fields is what a new city is founded with, so the count is what has
    // been claimed beyond those.
    const int numTilesClaimed = (int)GetTilesInRange().size() - 7;
    return 50 * (distanceFromCenter - 1) + numTilesClaimed * 5;
}

// 7b2bf48e0: a razed city leaves "City ruins" where it stood. They do nothing
// at all - no yield, no worker's work - they are only there to be seen, and
// nothing in the port asks after them yet. The improvement is named the way the
// Civ5 files name their improvements. Upstream's own commit carried the icons
// for these ruins and an "Ancient ruins" improvement besides, which needs no
// code of its own until something puts them on the map.
void CityInfo::destroyCity() {
    TileInfo* centre = GetTile();
    if (centre) centre->improvement = "IMPROVEMENT_CITY_RUINS";
}

void CityInfo::addNewTile() {
    cultureStored -= getCultureToNextTile();
    tilesClaimed++;

    // 030ddafce: a city hemmed in on every side asks for a tile that is not
    // there - upstream used to add the nothing to its borders and fall over.
    TileInfo* tileChosen = getNextTileToExpandTo();
    if (!tileChosen) return;
    tileChosen->owner = civInfo->civName;
    tileChosen->civInfo = civInfo;
    // 5d4003ecb: whoever answers "which city works this tile" has to be told
    // now that the ring has changed - upstream keeps a map of tile to city and
    // refreshes it here. The port asks the tile itself (TileInfo::workingCity),
    // and its owner came with the tile, so there is nothing to rebuild.
}

void CityInfo::AutoAssignWorker() {
    double maxValue = 0;
    TileInfo* toWork = nullptr;
    for (TileInfo* tile : GetTilesInRange()) {
        if (!tile->workingCity.empty() || tile->IsCityCenter()) continue;

        const FullStats stats = tile->GetTileStats(this);
        double value = stats.food + stats.production * 0.5;
        if (value > maxValue) {
            maxValue = value;
            toWork = tile;
        }
    }
    // 45a791d18: a city can run out of assignable tiles.
    if (toWork) toWork->workingCity = Name;
}

double CityInfo::rankTile(const TileInfo* tile) const {
    if (!tile) return 0;
    const FullStats stats = tile->GetTileStats(this);
    double rank = 0;
    // 1c1756721: two food is worth full points, food beyond that half a point.
    if (stats.food <= 2) rank += stats.food;
    else rank += 2 + (stats.food - 2) / 2.0; // 1 point for each food up to 2, from there on half a point
    rank += stats.gold / 2.0;
    rank += stats.production;
    rank += stats.science;
    rank += stats.culture;
    if (tile->improvement.empty() || tile->improvement == "IMPROVEMENT_NONE") rank += 0.5; // Improvement potential!
    // 1c1756721: a tile with a resource on it is worth claiming for its own
    // sake, even before whatever it yields is counted.
    if (tile->GetTileResource()) rank += 1;
    return rank;
}

nlohmann::json CityInfo::toJson() const {
    nlohmann::json j;
    j["cityLocation"] = cityLocation.toJson();
    j["name"] = Name;
    j["population"] = population;
    j["foodStored"] = foodStored;
    j["health"] = health;
    j["hasAttackedThisTurn"] = hasAttackedThisTurn;
    j["isOriginalCapital"] = isOriginalCapital;
    j["originalOwner"] = originalOwner;
    j["cityBuildings"] = cityBuildings.toJson();
    j["cityPopulation"] = cityPopulation.toJson();
    j["cultureStored"] = cultureStored;
    j["specialists"] = specialists.toJson();
    // 7b0b0b2f3: which specialists sit in which building.
    if (!buildingsSpecialists.empty()) {
        nlohmann::json slots = nlohmann::json::object();
        for (const auto& [buildingName, slotted] : buildingsSpecialists)
            slots[buildingName] = slotted.toJson();
        j["buildingsSpecialists"] = slots;
    }
    j["tilesClaimed"] = tilesClaimed;
    // 0959cc3b6: a city told to burn stays told - a saved game remembers it.
    j["isBeingRazed"] = isBeingRazed;
    j["cityTileLocations"] = nlohmann::json::array();
    for (const Vector2& location : CityTileLocations) j["cityTileLocations"].push_back(location.toJson());
    return j;
}

std::unique_ptr<CityInfo> CityInfo::fromJson(const nlohmann::json& j) {
    auto city = std::make_unique<CityInfo>();
    city->cityLocation = Vector2::fromJson(j["cityLocation"]);
    city->Name = j["name"];
    city->population = j.value("population", 1);
    city->foodStored = j.value("foodStored", 0);
    city->health = j.value("health", 200);
    city->hasAttackedThisTurn = j.value("hasAttackedThisTurn", false);
    city->isOriginalCapital = j.value("isOriginalCapital", false);
    city->originalOwner = j.value("originalOwner", "");
    city->cityBuildings = *CityBuildings::fromJson(j["cityBuildings"]);
    city->cityBuildings.cityInfo = city.get();
    if (j.contains("cityPopulation"))
        city->cityPopulation = *CityPopulation::fromJson(j["cityPopulation"]);
    city->cultureStored = j.value("cultureStored", 0);
    if (j.contains("specialists")) city->specialists = FullStats::fromJson(j["specialists"]);
    if (j.contains("buildingsSpecialists"))
        for (const auto& [buildingName, slotted] : j["buildingsSpecialists"].items())
            city->buildingsSpecialists[buildingName] = FullStats::fromJson(slotted);
    city->tilesClaimed = j.value("tilesClaimed", 0);
    city->isBeingRazed = j.value("isBeingRazed", false);
    if (j.contains("cityTileLocations"))
        for (const auto& location : j["cityTileLocations"])
            city->CityTileLocations.push_back(Vector2::fromJson(location));
    return city;
}

} // namespace unciv
