#include "models/Unit.hpp"
#include "models/Battle.hpp"
#include "models/CityBuildings.hpp"
#include "models/CityInfo.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/TileMap.hpp"
#include "models/DisplayName.hpp"
#include "models/GameBasics.hpp"
#include "models/TileImprovement.hpp"
#include "models/TileResource.hpp"
#include "models/Building.hpp"

#include <algorithm>
#include <functional>
#include <cmath>
#include <iomanip>
#include <queue>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace unciv {

namespace {
// Every unit has a number of its own - tiles remember the numbers of whoever
// stands on them, and a unit is found again by that number alone.
int nextUnitId() {
    static int counter = 0;
    return ++counter;
}
} // namespace

Unit::Unit(const std::string& type, int owner, int x, int y)
    : type(type), id(nextUnitId()), owner(owner), x(x), y(y) {}

namespace {
bool g_unitRegistryAlive = false;
} // namespace

UnitRegistry::UnitRegistry() { g_unitRegistryAlive = true; }
UnitRegistry::~UnitRegistry() { g_unitRegistryAlive = false; }

bool UnitRegistry::isAlive() { return g_unitRegistryAlive; }

UnitRegistry& UnitRegistry::instance() {
    static UnitRegistry registry;
    return registry;
}

Unit* UnitRegistry::findById(int id) const {
    for (Unit* unit : units) {
        if (unit && unit->id == id) return unit;
    }
    return nullptr;
}

void UnitRegistry::addUnit(Unit* unit) {
    if (!unit) return;
    if (std::find(units.begin(), units.end(), unit) != units.end()) return;
    units.push_back(unit);
}

void UnitRegistry::removeUnit(Unit* unit) {
    units.erase(std::remove(units.begin(), units.end(), unit), units.end());
}

// befb0561b: what the unit does with its turn (upstream MapUnit.doAction).
// b6d235a4d: this is the "pre-turn" part - it happens once the new turn's
// movement has been handed out, and it is what spends that movement.
// 18ec3eba9 and 41f37f5ee: neither a worker making for his field nor a unit on
// its way somewhere steps out while an enemy stands near enough to walk up to
// him. Upstream asks which civilization each unit belongs to; here two units
// whose owners differ are enemies (see kPlayerOwner / kBarbarianOwner above).
static bool enemyWithinWalkingDistance(const Unit* unit, const TileInfo* here) {
    if (!unit || !here || !here->civInfo || !here->civInfo->tileMap) return false;
    TileMap* tileMap = here->civInfo->tileMap;
    const std::unordered_map<TileInfo*, float> reachable =
        tileMap->getDistanceToTiles(Vector2((float)here->x, (float)here->y), unit->movesLeft);
    for (const auto& entry : reachable) {
        const TileInfo* tile = entry.first;
        if (!tile) continue;
        for (int unitId : tile->unitIds) {
            const Unit* other = UnitRegistry::instance().findById(unitId);
            if (other && other != unit && tileMap->areAtWar(unit->owner, other->owner)) return true;
        }
    }
    return false;
}

void Unit::doPreTurnAction(TileInfo* tile) {
    if (!tile) return;
    // 833760ab3: whatever this unit can do is gathered here, once for the turn,
    // instead of on every question asked of it while the turn is spent (see
    // updateUniques above). Upstream gathers it when the unit is first made
    // ready and whenever it learns a promotion, which nothing here does yet.
    updateUniques();
    // A unit that already used up its movement does nothing more this turn.
    if (movesLeft <= 0) return;
    // 41f37f5ee: and a unit in the middle of an order - walking somewhere, or
    // left to work on its own - does not carry it out with an enemy in reach.
    if (enemyWithinWalkingDistance(this, tile)) return;

    if (action.rfind("moveTo ", 0) == 0) {
        // "moveTo x,y" - walk as far as this turn allows and stop there.
        const std::string destination = action.substr(7);
        const std::size_t comma = destination.find(',');
        if (comma == std::string::npos) { action.clear(); return; }
        Vector2 destinationVector(std::stof(destination.substr(0, comma)),
                                  std::stof(destination.substr(comma + 1)));

        TileInfo* gotTo = headTowards(tile, destinationVector);
        if (!gotTo) return; // something was standing in the way
        if (gotTo->x == (int)destinationVector.x && gotTo->y == (int)destinationVector.y)
            action.clear(); // arrived
        if (movesLeft > 0) doPreTurnAction(gotTo);
        return;
    }

    if (action == "automation") doAutomatedAction(tile);
    // 4bc598dcd: a scout sent out to look for ground nobody has seen keeps at
    // it, one step each turn, until he is told to stop.
    if (action == "exploration") automatedExplore(tile);
    // 3f20e9b82: the improvement itself only moves on while a worker stands on
    // the tile - see doPostTurnAction below.
}

void Unit::doPostTurnAction(TileInfo* tile) {
    if (!tile) return;
    // Upstream asks whether the unit is a worker; an idle unit simply waits.
    if (!NameEquals(getName(), "Worker")) return;
    if (tile->improvementInProgress.empty()) return;
    tile->workOnImprovement();
}

void Unit::heal(TileInfo* tile, const std::string& ownCivName) {
    if (!tile || health <= 0) return;
    // Twenty in a city of ours, fifteen out in our own fields, ten on
    // ground nobody owns and five in the country of an enemy - the further from
    // home, the slower the wounds close. Upstream compares the civilization that
    // owns the tile with the unit's own; the port passes the unit's side in.
    int mended = 5;
    if (tile->IsCityCenter()) mended = 20;
    else if (tile->owner.empty()) mended = 10;
    else if (!ownCivName.empty() && tile->owner == ownCivName) mended = 15;
    health += mended;
    if (health > maxHealth) health = maxHealth;
}

// 602532b72: an order a unit cannot carry out is simply ignored - upstream asks
// for the shortest path first and leaves the unit standing when there is none.
// The port has no path of its own: it steps towards the destination and says
// when it did not get anywhere, which is the same answer for the one asking.
TileInfo* Unit::headTowards(TileInfo* here, Vector2 destination) {
    // Upstream asks CivilizationInfo.current() for the map; the port's tiles
    // know the civilization they belong to.
    if (!here || !here->civInfo || !here->civInfo->tileMap) return nullptr;
    return headTowards(here->civInfo->tileMap, here, destination);
}

// 833760ab3: upstream now leaves out whatever a unit cannot reach before it
// sends anybody anywhere - the wandering above, and the barbarians' own targets,
// are all filtered by "can it get there" in its UnitAutomation. The port keeps
// its share of that here and the barbarians' in TileMap.cpp, and since 5beac5cd0
// the walk itself refuses what cannot be reached, so their lists would only be
// saving a walk nobody takes:
// TODO(833760ab3): needs src/models/TileMap.cpp, owned by the map area.
// 5beac5cd0: whether a unit told to walk to a tile could ever get there. Upstream
// builds the shortest path and asks whether it came back empty (its
// UnitMovementAlgorithms.canReach); the port keeps no path of its own, so it
// walks out from the unit over ground it may stand on until either the tile it
// was sent to turns up or there is no ground left to walk. That tile itself
// counts as reached whoever is standing on it - a city with a garrison in it, an
// enemy in the field - for otherwise nothing could ever set out for one.
static bool canReachTile(TileMap* tileMap, const Unit* unit, TileInfo* here, TileInfo* destination) {
    if (!tileMap || !here || !destination) return false;
    if (here == destination) return true;
    std::vector<TileInfo*> frontier{here};
    std::unordered_set<TileInfo*> reached{here};
    while (!frontier.empty()) {
        std::vector<TileInfo*> next;
        for (TileInfo* standing : frontier) {
            for (const auto& neighbour : standing->getNeighbors()) {
                TileInfo* candidate = tileMap->getTile(neighbour.first, neighbour.second);
                if (!candidate) continue;
                if (candidate == destination) return true;
                if (!candidate->isPassable() || candidate->isWater()) continue;
                if (unit && !candidate->owner.empty() &&
                    !tileMap->canEnterTerritory(unit->owner, candidate->owner))
                    continue;
                if (reached.count(candidate) != 0) continue;
                reached.insert(candidate);
                next.push_back(candidate);
            }
        }
        frontier = std::move(next);
    }
    return false;
}

// Dijkstra shortest-path step towards destination so units navigate cleanly
// around mountains, water, closed borders, and blocking units.
TileInfo* Unit::headTowards(TileMap* tileMap, TileInfo* here, Vector2 destination) {
    if (!tileMap || !here || movesLeft <= 0.0f) return nullptr;
    TileInfo* destinationTile = tileMap->getTile((int)destination.x, (int)destination.y);
    if (!destinationTile || destinationTile == here) return nullptr;

    using Node = std::pair<float, TileInfo*>;
    auto cmp = [](const Node& a, const Node& b) { return a.first > b.first; };
    std::priority_queue<Node, std::vector<Node>, decltype(cmp)> pq(cmp);
    std::unordered_map<TileInfo*, float> dist;
    std::unordered_map<TileInfo*, TileInfo*> parent;

    const CivilizationInfo* unitCiv = tileMap->getCivByOwner(owner);
    const bool hasMachinery = unitCiv && unitCiv->Tech.IsResearched("TECH_MACHINERY");

    dist[here] = 0.0f;
    pq.push({0.0f, here});

    bool found = false;
    while (!pq.empty()) {
        auto [d, cur] = pq.top();
        pq.pop();
        if (cur == destinationTile) { found = true; break; }
        if (d > dist[cur] + 1e-4f) continue;

        for (const auto& neighbour : tileMap->getNeighbors(cur->x, cur->y)) {
            TileInfo* candidate = tileMap->getTile(neighbour.first, neighbour.second);
            if (!candidate) continue;
            const bool isDest = (candidate == destinationTile);
            if (!candidate->isPassable() || candidate->isWater()) continue;
            if (!isDest && !candidate->owner.empty() &&
                !tileMap->canEnterTerritory(owner, candidate->owner))
                continue;
            // First step must be physically enterable right now (no stacked unit or foreign city).
            if (cur == here && !tileMap->unitMayEnter(this, candidate)) continue;
            // Soft penalty on occupied intermediate tiles so paths steer around other units.
            float step = movementCostTo(candidate);
            if (cur->roadStatus != RoadStatus::None && candidate->roadStatus != RoadStatus::None) {
                step = (cur->roadStatus == RoadStatus::Railroad &&
                        candidate->roadStatus == RoadStatus::Railroad)
                           ? 0.1f
                           : (hasMachinery ? (1.0f / 3.0f) : 0.5f);
            }
            if (!isDest && !candidate->unitIds.empty()) step += 4.0f;

            const float nextDist = d + step;
            auto it = dist.find(candidate);
            if (it == dist.end() || nextDist < it->second - 1e-4f) {
                dist[candidate] = nextDist;
                parent[candidate] = cur;
                pq.push({nextDist, candidate});
            }
        }
    }

    if (!found) return nullptr;

    // Walk back from destinationTile to find the immediate next step from here.
    TileInfo* chosen = destinationTile;
    while (parent.count(chosen) && parent[chosen] != here) {
        chosen = parent[chosen];
    }
    if (!chosen || chosen == here || !tileMap->unitMayEnter(this, chosen)) return nullptr;

    float stepCost = movementCostTo(chosen);
    if (here->roadStatus != RoadStatus::None && chosen->roadStatus != RoadStatus::None) {
        stepCost = (here->roadStatus == RoadStatus::Railroad &&
                    chosen->roadStatus == RoadStatus::Railroad)
                       ? 0.1f
                       : (hasMachinery ? (1.0f / 3.0f) : 0.5f);
    }
    // Civ V rule: a unit with >0 movement left can always enter an adjacent passable tile.
    const float spent = std::min(movesLeft, stepCost);
    if (!tileMap->moveUnitToTile(this, chosen, spent)) return nullptr;
    takeAncientRuins(chosen);
    return chosen;
}

// 3f20e9b82: the improvement a worker would build here - the one the resource
// asks for, else whatever suits the ground (upstream MapUnit.chooseImprovement).
std::string Unit::chooseImprovement(TileInfo* tile) const {
    if (!tile) return "";
    if (!tile->improvementInProgress.empty()) return tile->improvementInProgress;

    // 3425c117f: woodland is felled for its timber - unless something worth
    // trapping lives in it, and then the camp goes up in the clearing instead.
    if (tile->feature == "FEATURE_FOREST") {
        TileResource* game = tile->GetTileResource();
        if (!game || game->improvement != "IMPROVEMENT_CAMP") return "IMPROVEMENT_LUMBER_MILL";
    }
    if (tile->feature == "FEATURE_JUNGLE") return "IMPROVEMENT_TRADING_POST";
    if (tile->feature == "FEATURE_MARSH") return "Remove Marsh";

    TileResource* resource = tile->GetTileResource();
    if (tile->HasViewableResource() && resource && !resource->improvement.empty())
        return resource->improvement;

    if (tile->terrain == "TERRAIN_HILLS") return "IMPROVEMENT_MINE";
    if (tile->terrain == "TERRAIN_GRASSLAND" || tile->terrain == "TERRAIN_DESERT" ||
        tile->terrain == "TERRAIN_PLAINS") return "IMPROVEMENT_FARM";
    if (tile->terrain == "TERRAIN_TUNDRA") return "IMPROVEMENT_TRADING_POST";
    return "";
}

// b6d235a4d: how much a tile matters to the civilization - land it owns and
// works first, then resources (especially the ones nobody owns yet), then the
// rest of its own territory. A worker will walk past a worse tile to a better.
int Unit::getPriority(TileInfo* tile) const {
    if (!tile) return 0;
    int priority = 0;
    if (!tile->workingCity.empty()) priority += 2;
    if (tile->HasViewableResource()) priority += 1;
    if (!tile->owner.empty()) priority += 2;
    else if (tile->civInfo && tile->civInfo->tileMap) {
        for (const auto& neighbour : tile->getNeighbors()) {
            TileInfo* near = tile->civInfo->tileMap->getTile(neighbour.first, neighbour.second);
            if (near && !near->owner.empty()) { priority += 1; break; }
        }
    }
    return priority;
}

// f0cf29e6b: upstream broke this out into named steps so that it could be
// read - the tiles worth working, sorted, and then the best one that can
// actually be walked to. The port does the same in one pass, below.
// c6136acbe moved this ranking into an Automation object (later
// WorkerAutomation); the port keeps a worker's own judgement on the unit itself.
// ace5a6efb is the same fix the port carries here already: a tile only rates if
// it is worth more than the one the worker is standing on, so he finishes what
// he started instead of wandering between two equally good tiles.
TileInfo* Unit::findTileToWork(TileInfo* currentTile) {
    if (!currentTile || !currentTile->civInfo || !currentTile->civInfo->tileMap) return nullptr;
    TileMap* tileMap = currentTile->civInfo->tileMap;

    TileInfo* selectedTile = currentTile;
    // 561fd417e: a tile that cannot be worked anyway ranks lowest, so that the
    // worker walks off it instead of pretending to be busy there.
    int tilePriority = !currentTile->IsImproved() &&
                       currentTile->CanBuildImprovement(chooseImprovement(currentTile))
                       ? getPriority(currentTile) : 1; // min rank to get selected is 2
    for (int distance = 1; distance < 5; distance++) {
        for (TileInfo* tile : tileMap->getTilesAtDistance(
                 Vector2((float)currentTile->x, (float)currentTile->y), distance)) {
            if (!tile || !tile->unitIds.empty()) continue;
            if (tile->IsImproved()) continue;
            const int priority = getPriority(tile);
            if (priority <= tilePriority) continue;
            if (!tile->CanBuildImprovement(chooseImprovement(tile))) continue;
            selectedTile = tile;
            tilePriority = priority;
        }
    }
    return selectedTile;
}

// 895331e3f: whoever comes upon the ruins of those who were here before takes
// what is left of them, and leaves bare ground behind. What there is to find is
// one of five things, and only what there can be is offered: folk who join one
// of our cities (there has to be a city), a technology nobody has to work out
// again (there has to be one left to learn), a man who throws in his lot with
// us, the ways of fighting the tribes knew (a soldier only), or a hoard of gold.
// Upstream hands the ruins over wherever a unit's tile is set, which catches
// units put onto the map rather than walking there - the starting party, a great
// person appearing. Here only a unit that steps onto the tile opens them.
void Unit::takeAncientRuins(TileInfo* tile) {
    if (!tile || tile->improvement != kAncientRuinsImprovement) return;
    if (owner == kBarbarianOwner) return;
    CivilizationInfo* civInfo = nullptr;
    if (tile->civInfo && tile->civInfo->tileMap)
        civInfo = tile->civInfo->tileMap->getCivByOwner(owner);
    if (!civInfo) civInfo = tile->civInfo;
    if (!civInfo) return;
    tile->improvement = "IMPROVEMENT_NONE";

    const std::vector<std::string> joinable = {"Settler", "Worker", "Warrior"};
    const std::vector<int> treasures = {25, 60, 100};
    std::vector<std::string> researchableTechs;
    for (const auto& [techName, technology] : GameBasics::instance().technologies)
        // 8c3282ddc: and not one already worked out at home. Upstream offered any
        // technology whose forerunners were known, which included every one the
        // people themselves had discovered - a hoard of tablets in the dust would
        // hand over what the scholars already knew and come to nothing.
        if (technology && !civInfo->Tech.IsResearched(techName) &&
            civInfo->Tech.CanBeResearched(techName))
            researchableTechs.push_back(techName);

    std::vector<std::function<void()>> found;
    if (!civInfo->Cities.empty())
        found.push_back([&]() {
            CityInfo* city = civInfo->Cities[std::rand() % civInfo->Cities.size()].get();
            if (!city) return;
            city->population++;
            // Whoever joined is put to work like any new citizen.
            city->AutoAssignWorker();
            civInfo->addNotification("We have found survivors in the ruins - population added to ["
                                     + city->Name + "]", city->cityLocation);
        });
    if (!researchableTechs.empty())
        found.push_back([&]() {
            const std::string lost = researchableTechs[std::rand() % researchableTechs.size()];
            civInfo->Tech.AddTechnology(lost);
            civInfo->addNotification("We have discovered the lost technology of ["
                                     + DisplayName(lost) + "] in the ruins!");
        });
    found.push_back([&]() {
        const std::string who = joinable[std::rand() % joinable.size()];
        if (civInfo->tileMap)
            civInfo->tileMap->placeUnitNearTile(Vector2((float)tile->x, (float)tile->y), who, owner);
        civInfo->addNotification("A [" + who + "] has joined us!");
    });
    if (!isCivilian())
        found.push_back([&]() {
            experience += 10;
            civInfo->addNotification("An ancient tribe trains our [" + getName()
                                     + "] in their ways of combat!");
        });
    found.push_back([&]() {
        const int amount = treasures[std::rand() % treasures.size()];
        civInfo->civStats.gold += amount;
        civInfo->addNotification("We have found a stash of [" + std::to_string(amount)
                                 + "] gold in the ruins!!");
    });

    // One of them, each as likely as the next.
    found[std::rand() % found.size()]();
}

// 895331e3f: ruins within reach come before whatever else a unit left to itself
// was going to do - even a worker on his way to a field walks over first. Says
// whether it set off, since taking them may well have been the whole turn.
bool Unit::tryGoToRuin(TileInfo* tile) {
    if (!tile || !tile->civInfo || !tile->civInfo->tileMap) return false;
    if (owner == kBarbarianOwner) return false;
    if (movesLeft <= 0) return false;
    TileMap* map = tile->civInfo->tileMap;
    const std::unordered_map<TileInfo*, float> reachable =
        map->getDistanceToTiles(Vector2((float)tile->x, (float)tile->y), movesLeft);
    for (const auto& entry : reachable) {
        TileInfo* candidate = entry.first;
        if (!candidate || candidate->improvement != kAncientRuinsImprovement) continue;
        if (!map->unitMayEnter(this, candidate)) continue;
        // 5beac5cd0: only ruins there is a way to. The distance table counts
        // tiles by the cost of the ground, so it hands out ruins a unit could
        // never set foot on - walled off by mountains, say. Being sent at those
        // every turn kept him tramping back and forth in front of them and
        // seeing nothing else of the map.
        if (!canReachTile(map, this, tile, candidate)) continue;
        TileInfo* before = map->getTile(x, y);
        headTowards(tile, Vector2((float)candidate->x, (float)candidate->y));
        // Whether he came to the ruins or only nearer, the turn was his to spend
        // and is spent - whoever sent him knows there is no more of it to give.
        return map->getTile(x, y) != before;
    }
    return false;
}

// 4bc598dcd: what ground there is left to see. Upstream walks out a ring at a
// time - ten of them - and sends the scout towards whichever unseen tile in the
// first ring that has one may be walked to.
void Unit::automatedExplore(TileInfo* tile) {
    // 8a7719e63: a man of war sent out on his own goes and stands beside a
    // settler who has nobody guarding him, rather than wander - upstream's
    // UnitAutomation.tryAccompanySettler, which this commit stopped arming with a
    // map of distances when the walk began refusing unreachable ground anyway.
    // The port gives its units no escort duty and no settler to keep.
    if (!tile || !tile->civInfo || !tile->civInfo->tileMap) return;
    TileMap* map = tile->civInfo->tileMap;
    // 895331e3f: ruins first, before another patch of unseen ground - and taking
    // what is in them may well have used up the turn.
    if (tryGoToRuin(tile)) {
        if (movesLeft <= 0) return;
        tile = map->getTile(x, y); // whatever ground he came to, which is where the rest begins
        if (!tile) return;
    }
    const Vector2 here((float)tile->x, (float)tile->y);
    // 5beac5cd0 also made the walk refuse a destination it cannot get to, so a
    // scout told to walk at one would simply have wasted his turn.
    // 833760ab3: upstream stopped sending units towards ground they could never
    // stand on - it asks whether a tile can be reached before it picks one.
    for (int distance = 1; distance <= 10; ++distance) {
        std::vector<TileInfo*> unseen;
        for (TileInfo* ring : map->getTilesAtDistance(here, distance)) {
            if (!ring || ring->explored) continue;
            if (!map->unitMayEnter(this, ring)) continue;
            // 833760ab3: and only ground he could actually be sent to is worth
            // asking for. Otherwise a scout may spend every turn being sent to a
            // tile he can never set foot on - behind a wall of mountains, say -
            // and stand still for ever, which is what walking only as far as the
            // ground allows cannot tell him.
            if (!canReachTile(map, this, tile, ring)) continue;
            unseen.push_back(ring);
        }
        if (unseen.empty()) continue;
        // One step towards it is all this turn holds.
        TileInfo* chosen = unseen[std::rand() % (int)unseen.size()];
        headTowards(tile, Vector2((float)chosen->x, (float)chosen->y));
        return;
    }
    // Nothing left unseen within ten tiles - the scout has looked everywhere he
    // was sent to look, and stops rather than walk about for ever.
    action.clear();
}

// 4e699f917: upstream gathers everything a unit decides on its own - fighting,
// wandering, working a tile - into automation classes of their own. The port has
// no such package: what a unit does by itself stays with the unit.
void Unit::doAutomatedAction(TileInfo* tile) {
    if (!tile) return;
    // 833760ab3: upstream only sends a unit to stand in a city whose centre is
    // empty of soldiers, and then to the closest such city rather than whichever
    // came first. Nothing in the port garrisons anything - a unit left to itself
    // here either works a field or goes looking for ground nobody has seen, and
    // the barbarians march on their own orders (see TileMap.cpp) - so who is
    // standing in a city is still whoever walked there.
    // 895331e3f: before anything else it had in mind - ruins within reach are
    // worth the walk whatever a unit was sent out to do, and opening them may
    // take all the movement it had.
    if (tryGoToRuin(tile)) {
        if (movesLeft <= 0) return;
        if (tile->civInfo && tile->civInfo->tileMap) tile = tile->civInfo->tileMap->getTile(x, y);
        if (!tile) return;
    }
    // 18ec3eba9: a worker does not walk out to his field with an enemy in sight.
    if (enemyWithinWalkingDistance(this, tile)) return;
    TileInfo* toWork = findTileToWork(tile);
    if (!toWork) return; // Don't know what to do. Sorry.

    if (toWork != tile) {
        // 80e3d1689: walking there is the whole turn - an improvement must not
        // be finished on the turn the worker only just arrived.
        TileInfo* reached = headTowards(tile, Vector2((float)toWork->x, (float)toWork->y));
        // d22da7363: only when the walk really got him there does he start on the
        // field. A worker who was stopped on the way used to be told to carry on
        // automating from where he stood - which set him walking again into the
        // same ground he could not cross, and automating again, until there was
        // no stack left to do it in.
        if (reached == toWork) doPreTurnAction(reached);
        return;
    }
    if (tile->improvementInProgress.empty()) {
        CivilizationInfo* ownerCiv = (tile->civInfo && tile->civInfo->tileMap)
            ? tile->civInfo->tileMap->getCivByOwner(owner) : tile->civInfo;
        const std::string chosen = chooseImprovement(tile);
        if (tile->CanBuildImprovementFor(chosen, ownerCiv)) {
            startImprovement(tile, ownerCiv, chosen);
        }
    }
    // The turn the work takes is spent in doPostTurnAction.
}

// 064aee2f0: the great people - every one of them spends itself on a single act
// and is gone (upstream decides this by looking at the unit's name).
bool Unit::isGreatPerson() const {
    const std::string& unitName = getName();
    return unitName.rfind("Great ", 0) == 0;
}

// 064aee2f0: the great person each leave a different tile improvement behind.
static std::string greatPersonImprovement(const std::string& unitName) {
    if (NameEquals(unitName, "Great Scientist")) return "IMPROVEMENT_ACADEMY";
    if (NameEquals(unitName, "Great Artist")) return "IMPROVEMENT_LANDMARK";
    if (NameEquals(unitName, "Great Engineer")) return "IMPROVEMENT_MANUFACTORY";
    if (NameEquals(unitName, "Great Merchant")) return "IMPROVEMENT_CUSTOMS_HOUSE";
    return "";
}

// e750207eb: a unit afloat and going nowhere in particular is in no state to be
// fortified, paid to be made over, made ready to shoot or sent to found a city -
// those orders are withheld while it is embarked. No unit in the port embarks:
// there is no water to put to sea on yet, so nothing is withheld here.
// e9bb834ba: the unit chosen has its picture put beside its name in the unit
// table, and the same picture rides along the arrow drawn for its walk, so that
// what is being sent where can be told apart at a glance. The port's unit knows
// its name and nothing of pictures; whoever draws it will find the two together
// here.
std::vector<UnitAction> Unit::getUnitActions(TileInfo* tile, CivilizationInfo* civInfo) const {
    std::vector<UnitAction> actions;
    if (!tile || !civInfo) return actions;
    const std::string unitName = getName();

    if (NameEquals(unitName, "Settler")) {
        // No second city right next to an existing one.
        const bool farEnough = civInfo->canFoundCityAt(Vector2((float)tile->x, (float)tile->y));
        actions.push_back({"Found City", farEnough});
    }

    // eadf7b01d: a unit that is on its way somewhere can always be told to stop,
    // even when it has used up its movement - and one that stands still may be
    // given a destination. Asking for the destination itself is the player's
    // part, so "Move unit" only says that the order may be given.
    // 5beac5cd0: upstream only writes this order once it has asked whether the
    // tile can be reached at all - the world screen asks before handing a unit its
    // "moveTo". Nothing in the port writes one: there is no screen to click on,
    // and CivilizationInfo.cpp never sets it either, so the asking lives here
    // instead - whoever does set one may well be told there is no way, and the
    // walk itself refuses now rather than take a step towards nowhere.
    if (action.rfind("moveTo ", 0) == 0) actions.push_back({"Stop movement", true});
    else actions.push_back({"Move unit", true});

    if (action == "sleep" || fortified) actions.push_back({"Wake up", true});
    else actions.push_back({"Sleep", movesLeft > 0});

    if (!isCivilian()) {
        if (!fortified) {
            actions.push_back({"Fortify", movesLeft > 0});
            if (health < maxHealth) actions.push_back({"Fortify until healed", movesLeft > 0});
        }
        if (hasUnique("Must set up to ranged attack") && !isSetUpForRangedAttack) {
            actions.push_back({"Set up to ranged attack", movesLeft >= 1.0f});
        }
        if (!upgradesTo.empty() && tile->owner == civInfo->civName) {
            const int upgCost = getUpgradeCost(civInfo);
            const std::string label = "Upgrade to " + upgradesTo + " (" + std::to_string(upgCost) + "g)";
            actions.push_back({label, canUpgrade(tile, civInfo)});
        }
    }

    // 4bc598dcd: a scout may be sent to find ground nobody has seen, and he keeps
    // going until he is told to stop - a player who has seen enough says so.
    if (NameEquals(unitName, "Scout")) {
        if (action == "exploration") actions.push_back({"Stop exploration", true});
        else actions.push_back({"Explore", movesLeft > 0});
    }

    if (NameEquals(unitName, "Worker")) {
        const auto available = getAvailableImprovements(tile, civInfo);
        const bool canImprove = !tile->improvementInProgress.empty() || !available.empty();
        const std::string text = tile->improvementInProgress.empty()
                               ? "Construct improvement"
                               : DisplayName(tile->improvementInProgress) + " (" +
                                     std::to_string(tile->turnsToImprovement) + "t)";
        actions.push_back({text, canImprove});
        actions.push_back({action == "automation" ? "Stop automation" : "Automate", true});
    }

    if (NameEquals(unitName, "Great Scientist")) {
        actions.push_back({"Discover Technology", true});
        actions.push_back({"Construct Academy", true});
    }
    if (NameEquals(unitName, "Great Artist")) {
        actions.push_back({"Start Golden Age", true});
        actions.push_back({"Construct Landmark", true});
    }
    if (NameEquals(unitName, "Great Engineer")) {
        // Hurrying only works on a wonder actually being built in this city.
        CityInfo* city = tile->GetCity();
        Building* current = city ? city->cityBuildings.GetCurrentBuilding() : nullptr;
        actions.push_back({"Hurry Wonder", current != nullptr && current->isWonder()});
        actions.push_back({"Construct Manufactory", true});
    }
    if (NameEquals(unitName, "Great Merchant")) {
        actions.push_back({"Conduct Trade Mission", true});
        actions.push_back({"Construct Customs house", true});
    }
    actions.push_back({"Disband", true});
    return actions;
}

bool Unit::doUnitAction(TileInfo* tile, CivilizationInfo* civInfo, const std::string& actionName) {
    if (!tile || !civInfo) return false;
    const std::string unitName = getName();
    TileMap* map = civInfo->tileMap;

    // Everything here uses the unit up, so it leaves the map - and with it this
    // object goes away, which is why it always happens last.
    auto spendUnit = [&]() {
        if (map) map->removeUnit(this);
    };

    if (actionName == "Automate") {
        action = "automation";
        doAutomatedAction(tile);
        return true;
    }
    if (actionName == "Stop automation") {
        action.clear();
        return true;
    }
    // eadf7b01d: a unit already out of movement can still be told to give up on
    // the walk it was sent on.
    if (actionName == "Stop movement") {
        action.clear();
        return true;
    }
    // c1e6c8e89: sleep is an order like any other - it keeps a unit from being
    // picked when something wants doing, and a sleeping unit is woken rather
    // than given another order.
    if (actionName == "Sleep") {
        action = "sleep";
        return true;
    }
    if (actionName == "Wake up") {
        action.clear();
        fortified = false;
        turnsFortified = 0;
        return true;
    }
    if (actionName == "Fortify" && !isCivilian() && movesLeft > 0) {
        fortified = true;
        turnsFortified = std::max(1, turnsFortified);
        action = "fortify";
        return true;
    }
    if (actionName == "Fortify until healed" && !isCivilian() && movesLeft > 0) {
        fortified = true;
        turnsFortified = std::max(1, turnsFortified);
        action = "fortify_heal";
        return true;
    }
    if (actionName == "Set up to ranged attack" && hasUnique("Must set up to ranged attack")) {
        if (movesLeft < 1.0f || isSetUpForRangedAttack) return false;
        isSetUpForRangedAttack = true;
        movesLeft = std::max(0.0f, movesLeft - 1.0f);
        return true;
    }
    if (actionName.rfind("Upgrade to ", 0) == 0) {
        return upgrade(tile, civInfo);
    }
    if (actionName == "Construct improvement" && NameEquals(unitName, "Worker")) {
        const std::string best = chooseImprovement(tile);
        if (!best.empty() && startImprovement(tile, civInfo, best)) return true;
        const auto avail = getAvailableImprovements(tile, civInfo);
        if (!avail.empty()) return startImprovement(tile, civInfo, avail[0]);
        return false;
    }
    if (actionName == "Disband") {
        spendUnit();
        return true;
    }
    // 4bc598dcd: exploration is given as an order and carried out at once, so
    // that the scout is on his way before the turn is over.
    if (actionName == "Explore") {
        action = "exploration";
        automatedExplore(tile);
        return true;
    }
    if (actionName == "Stop exploration") {
        action.clear();
        return true;
    }

    if (actionName == "Found City" && NameEquals(unitName, "Settler")) {
        const Vector2 here((float)tile->x, (float)tile->y);
        if (!civInfo->canFoundCityAt(here)) return false;
        civInfo->addCity(here);
        spendUnit();
        return true;
    }

    if (actionName == "Discover Technology" && NameEquals(unitName, "Great Scientist")) {
        // A free tech is a tech the player gets to choose.
        civInfo->Tech.FreeTechs += 1;
        spendUnit();
        return true;
    }
    if (actionName == "Start Golden Age" && NameEquals(unitName, "Great Artist")) {
        civInfo->EnterGoldenAge();
        spendUnit();
        return true;
    }
    if (actionName == "Hurry Wonder" && NameEquals(unitName, "Great Engineer")) {
        CityInfo* city = tile->GetCity();
        Building* current = city ? city->cityBuildings.GetCurrentBuilding() : nullptr;
        if (!current || !current->isWonder()) return false;
        // http://civilization.wikia.com/wiki/Great_engineer_(Civ5)
        city->cityBuildings.AddConstruction(300 + 30 * city->population);
        spendUnit();
        return true;
    }
    if (actionName == "Conduct Trade Mission" && NameEquals(unitName, "Great Merchant")) {
        // 350 gold now, and more in later eras. The port keeps gold with the
        // other civilization stats rather than as a field of its own.
        civInfo->civStats.gold += 350;
        spendUnit();
        return true;
    }
    if (actionName.rfind("Construct ", 0) == 0 && isGreatPerson()) {
        const std::string improvement = greatPersonImprovement(unitName);
        if (improvement.empty()) return false;
        tile->improvement = improvement;
        tile->StopWorkingOnImprovement();
        spendUnit();
        return true;
    }
    return false;
}

// bd1a191b1: upstream writes the movement of a selected unit as
// DecimalFormat("0.#").format - movement left over movement of the unit, with
// fractions only when there are any (a road costs 1/3, a railroad 1/10). The
// port already has that formatting, for the tile description, so it is shared.
std::string Unit::getMovementString() const {
    return TileInfo::formatMovement(movesLeft) + "/" + std::to_string(maxMoves);
}

BattlePreview Unit::simulateBattle(const Unit* defender) const {
    return Battle::preview(this, defender);
}

std::string Unit::getCivilopediaText() const {
    return "Unit: " + type;
}

// c3a51460b: a unit tells everything worth knowing about itself - what it does,
// what it costs, whether it may be had at all, and every ability it carries.
// Upstream leaves out the cost again wherever the list of things a city may
// build is drawn; the port has no such list yet, so this is the whole of it.
std::string Unit::getDescription() const {
    std::ostringstream text;
    if (!unitDescription.empty()) text << unitDescription << "\n";
    if (unbuildable) text << "Unbuildable\n";
    else text << "Cost: " << cost << "\n";
    if (!requiredResource.empty()) text << "Required resource: " << requiredResource << "\n";
    if (strength != 0) {
        text << "Strength: " << strength;
        if (rangedStrength != 0) text << ",  Ranged strength: " << rangedStrength;
        text << "\n";
    }
    for (const std::string& unique : uniques) text << unique << "\n";
    text << "Movement: " << movement << "\n";
    return text.str();
}

std::string Unit::getName() const {
    return type;
}

std::string Unit::getType() const {
    return type;
}

int Unit::getEra() const {
    return 0;
}

bool Unit::isWonder() const {
    return false;
}

int Unit::getProductionCost() const { return cost; }

int Unit::getGoldCost() const {
    // The same rounding a building gets (ede3a92c4), so that a price looks
    // like a price and not like a formula.
    const double raw = std::pow(30.0 * cost, 0.75) * (1 + hurryCostModifier / 100.0);
    return (int)(std::floor(raw) / 10) * 10;
}

// 2d302ea2d: upstream spells these abilities in capitals first ("Rough Terrain
// Penalty") and plain words later ("Rough terrain penalty"); both answer yes.
static std::string sameLetters(const std::string& text) {
    std::string lowered;
    for (char c : text) lowered += (char)std::tolower((unsigned char)c);
    return lowered;
}

// 833760ab3: everything a unit can do, gathered once into what upstream calls
// MapUnit.tempUniques. Upstream gathers it when a unit is made ready (which the
// port has no single moment for, since its units are put together from
// Units.json by whoever makes them) and again when the unit learns a promotion;
// the port gathers it once for each turn instead - see doPreTurnAction - which
// is still once rather than on every question anybody asks.
void Unit::updateUniques() {
    tempUniques = uniques;
    const auto& allPromos = GameBasics::instance().promotions;
    for (const std::string& promoName : promotions) {
        const auto it = allPromos.find(promoName);
        if (it == allPromos.end()) continue;
        for (const std::string& u : it->second.uniques)
            tempUniques.push_back(u);
    }
}

const std::vector<std::string>& Unit::getUniques() const {
    return tempUniques.empty() ? uniques : tempUniques;
}

bool Unit::hasUnique(const std::string& unique) const {
    const std::string wanted = sameLetters(unique);
    for (const std::string& own : getUniques())
        if (sameLetters(own) == wanted) return true;
    return false;
}

int Unit::getVisibilityRange() const {
    int visibilityRange = sight > 0 ? sight : 2;
    if (hasUnique("Limited Visibility")) visibilityRange = std::max(1, visibilityRange - 1);
    return visibilityRange;
}

int Unit::getAttackRange() const {
    if (!isRanged()) return 1;
    int r = range > 0 ? range : 2;
    for (const std::string& own : getUniques())
        if (sameLetters(own) == sameLetters("+1 Range")) r += 1;
    return r;
}

int Unit::getMaxAttacks() const {
    int count = 1;
    for (const std::string& own : getUniques())
        if (sameLetters(own) == sameLetters("1 additional attack per turn")) count += 1;
    return count;
}

int Unit::xpForNextLevel() const {
    return 10 * level * (level + 1) / 2;
}

bool Unit::canPromote() const {
    return !isCivilian() && experience >= xpForNextLevel();
}

std::vector<std::string> Unit::availablePromotions() const {
    std::vector<std::string> result;
    if (!canPromote()) return result;

    const std::string cat =
        unitType == UnitCategory::Melee   ? "Melee"   :
        unitType == UnitCategory::Ranged  ? "Ranged"  :
        unitType == UnitCategory::Mounted ? "Mounted" :
        unitType == UnitCategory::Siege   ? "Siege"   : "Civilian";

    auto hasPromo = [&](const std::string& name) {
        return std::find(promotions.begin(), promotions.end(), name) != promotions.end();
    };

    for (const auto& [name, promo] : GameBasics::instance().promotions) {
        if (name != "Heal Instantly" && hasPromo(name)) continue;
        if (!promo.unitTypes.empty() &&
            std::find(promo.unitTypes.begin(), promo.unitTypes.end(), cat) == promo.unitTypes.end())
            continue;
        if (!promo.prerequisites.empty()) {
            bool anyMet = false;
            for (const std::string& req : promo.prerequisites) {
                if (hasPromo(req)) { anyMet = true; break; }
            }
            if (!anyMet) continue;
        }
        result.push_back(name);
    }
    std::sort(result.begin(), result.end(), [](const std::string& a, const std::string& b) {
        if (a == "Heal Instantly") return true;
        if (b == "Heal Instantly") return false;
        return a < b;
    });
    return result;
}

bool Unit::addPromotion(const std::string& promotionName) {
    if (!canPromote()) return false;
    const auto avail = availablePromotions();
    if (std::find(avail.begin(), avail.end(), promotionName) == avail.end()) return false;
    if (promotionName == "Heal Instantly") {
        health = std::min(maxHealth, health + 50);
    } else {
        promotions.push_back(promotionName);
    }
    level += 1;
    updateUniques();
    maxMoves = GetMaxMovement();
    return true;
}

int Unit::getUpgradeCost(const CivilizationInfo* civInfo) const {
    if (upgradesTo.empty()) return 0;
    const auto& unitsMap = GameBasics::instance().units;
    const auto it = unitsMap.find(upgradesTo);
    if (it == unitsMap.end() || !it->second) return 0;
    int gold = std::max(10, 10 + 2 * (it->second->cost - cost));
    if (civInfo && civInfo->hasPolicy("Professional Army")) gold /= 2;
    return gold;
}

bool Unit::canUpgrade(const TileInfo* tile, const CivilizationInfo* civInfo) const {
    if (!tile || !civInfo || upgradesTo.empty() || movesLeft <= 0.0f) return false;
    if (tile->owner != civInfo->civName) return false;
    const auto& unitsMap = GameBasics::instance().units;
    const auto it = unitsMap.find(upgradesTo);
    if (it == unitsMap.end() || !it->second) return false;
    const Unit* target = it->second.get();
    for (const std::string& tech : target->requiredTech)
        if (!tech.empty() && !civInfo->Tech.IsResearched(tech)) return false;
    if (!target->requiredResource.empty() && !Battle::civHasResource(civInfo, target->requiredResource))
        return false;
    return civInfo->civStats.gold >= getUpgradeCost(civInfo);
}

bool Unit::upgrade(TileInfo* tile, CivilizationInfo* civInfo) {
    if (!canUpgrade(tile, civInfo)) return false;
    const auto& unitsMap = GameBasics::instance().units;
    const Unit* target = unitsMap.at(upgradesTo).get();
    const int goldCost = getUpgradeCost(civInfo);
    civInfo->civStats.gold -= goldCost;

    type = target->type;
    cost = target->cost;
    strength = target->strength;
    rangedStrength = target->rangedStrength;
    range = target->range;
    unitType = target->unitType;
    movement = target->movement;
    sight = target->sight;
    uniques = target->uniques;
    requiredResource = target->requiredResource;
    requiredTech = target->requiredTech;
    obsoleteTech = target->obsoleteTech;
    upgradesTo = target->upgradesTo;
    unitDescription = target->unitDescription;
    updateUniques();
    maxMoves = GetMaxMovement();
    movesLeft = 0.0f;
    attacksLeft = 0;
    fortified = false;
    turnsFortified = 0;
    isSetUpForRangedAttack = false;
    action.clear();
    return true;
}

std::vector<std::string> Unit::getAvailableImprovements(const TileInfo* tile,
                                                        const CivilizationInfo* civInfo) const {
    std::vector<std::string> result;
    if (!tile || !civInfo || !NameEquals(getName(), "Worker")) return result;
    for (const auto& [name, imp] : GameBasics::instance().improvements) {
        if (!imp) continue;
        if (tile->CanBuildImprovementFor(name, civInfo)) result.push_back(name);
    }
    for (const char* removal : {"Remove Forest", "Remove Jungle", "Remove Marsh"}) {
        if (tile->CanBuildImprovementFor(removal, civInfo)) result.push_back(removal);
    }
    std::sort(result.begin(), result.end());
    return result;
}

bool Unit::startImprovement(TileInfo* tile, CivilizationInfo* civInfo,
                            const std::string& improvementName) {
    if (!tile || !civInfo || !NameEquals(getName(), "Worker")) return false;
    if (!tile->CanBuildImprovementFor(improvementName, civInfo)) return false;
    if (improvementName.rfind("Remove ", 0) == 0) {
        tile->StartRemovingFeature(improvementName, civInfo);
    } else {
        const auto& improvements = GameBasics::instance().improvements;
        const auto it = improvements.find(improvementName);
        if (it == improvements.end() || !it->second) return false;
        CivilizationInfo* prevCiv = tile->civInfo;
        tile->civInfo = civInfo;
        tile->StartWorkingOnImprovement(it->second.get());
        if (prevCiv) tile->civInfo = prevCiv;
    }
    movesLeft = 0.0f;
    if (action == "sleep") action.clear();
    return true;
}

int Unit::GetMaxMovement() const {
    int allowed = movement;
    const std::string wanted = sameLetters("+1 Movement");
    // 833760ab3: asked of the gathered abilities, like everything else that
    // wants to know what a unit can do.
    for (const std::string& own : getUniques())
        if (sameLetters(own) == wanted) allowed += 1;
    return allowed;
}

UnitCategory unitCategoryFromName(const std::string& name) {
    const std::string kind = sameLetters(name);
    // The port has always called upstream's Archery "Ranged".
    if (kind == "melee") return UnitCategory::Melee;
    if (kind == "archery" || kind == "ranged") return UnitCategory::Ranged;
    if (kind == "mounted") return UnitCategory::Mounted;
    if (kind == "siege") return UnitCategory::Siege;
    return UnitCategory::Civilian;
}

// Upstream writes the resource a unit needs the way the player reads it
// ("Horses"); the port's own files spell resources RESOURCE_HORSE, so both are
// accepted, the same way TileHasRequiredResource does it for buildings.
static bool civOwnsResource(const CivilizationInfo* civ, const std::string& required) {
    if (!civ || required.empty()) return false;
    std::string wanted;
    for (char c : required) wanted += (char)std::toupper((unsigned char)c);
    while (!wanted.empty() && wanted.back() == 'S') wanted.pop_back();
    const std::string prefix = "RESOURCE_";
    for (const auto& [resource, amount] : civ->GetCivResources()) {
        if (!resource || amount <= 0) continue;
        if (resource->name == required || resource->type == required) return true;
        std::string type = resource->type;
        if (type.rfind(prefix, 0) == 0) type = type.substr(prefix.size());
        if (type == wanted) return true;
    }
    return false;
}

bool Unit::isBuildable(CityBuildings* constructions) const {
    if (unbuildable) return false;
    CityInfo* city = constructions ? constructions->GetCity() : nullptr;
    // Require prerequisite technology before a unit can be trained.
    for (const std::string& tech : requiredTech) {
        if (!tech.empty() && !(city && city->civInfo && city->civInfo->Tech.IsResearched(tech)))
            return false;
    }
    if (!requiredResource.empty()) {
        if (!city || !city->civInfo) return false;
        if (!civOwnsResource(city->civInfo, requiredResource)) return false;
    }
    if (!obsoleteTech.empty() && city && city->civInfo &&
        city->civInfo->Tech.IsResearched(obsoleteTech))
        return false;
    return true;
}

float Unit::movementCostTo(const TileInfo* tile) const {
    if (!tile) return 0.0f;
    const float cost = tile->getMovementCost();
    // 8b748384a: a unit that ignores the ground walks everywhere for the same
    // price, whatever is growing on it and however the tile is shaped.
    if (hasUnique("Ignores terrain cost")) return std::min(cost, 1.0f);
    // 8b748384a: wheels and rough going do not agree - hills, woods and jungle
    // cost a mounted unit four rather than whatever the terrain asks.
    if (hasUnique("Rough Terrain Penalty") &&
        (tile->terrain == "TERRAIN_HILLS" || tile->feature == "FEATURE_FOREST" ||
         tile->feature == "FEATURE_JUNGLE"))
        return 4.0f;
    return cost;
}

void Unit::postBuildEvent(CityBuildings* constructions) const {
    if (!constructions) return;
    CityInfo* city = constructions->GetCity();
    if (!city || !city->civInfo || !city->civInfo->tileMap) return;
    // c274367ab: the finished unit appears next to the city that built it,
    // belonging to that city's civilization.
    Unit* unit = city->civInfo->tileMap->placeUnitNearTile(city->cityLocation, type,
                                                           city->civInfo->ownerId);
    if (!unit) return;
    int experienceForNewUnits = 0;
    for (const Building* built : constructions->GetBuiltBuildings())
        if (built) experienceForNewUnits += built->xpForNewUnits;
    unit->experience += experienceForNewUnits;
    if (city->civInfo->hasPolicy("Total War")) unit->experience += 15;
}

nlohmann::json Unit::toJson() const {
    nlohmann::json j;
    j["type"] = type;
    j["id"] = id;
    j["owner"] = owner;
    j["x"] = x;
    j["y"] = y;
    j["health"] = health;
    j["maxHealth"] = maxHealth;
    j["level"] = level;
    j["experience"] = experience;
    j["movesLeft"] = movesLeft;
    j["maxMoves"] = maxMoves;
    j["attacksLeft"] = attacksLeft;
    j["turnsFortified"] = turnsFortified;
    j["isSetUpForRangedAttack"] = isSetUpForRangedAttack;
    j["canAttack"] = canAttack;
    j["canMove"] = canMove;
    j["fortified"] = fortified;
    j["embarked"] = embarked;
    j["action"] = action;
    j["promotions"] = promotions;
    j["buildCharges"] = buildCharges;
    j["spreadCharges"] = spreadCharges;
    return j;
}

std::unique_ptr<Unit> Unit::fromJson(const nlohmann::json& j) {
    auto unit = std::make_unique<Unit>(j["type"], j["owner"], j["x"], j["y"]);
    unit->id = j["id"];
    // Re-hydrate template stats from GameBasics before applying instance fields.
    const auto& baseUnits = GameBasics::instance().units;
    const auto base = baseUnits.find(unit->type);
    if (base != baseUnits.end() && base->second) {
        unit->strength = base->second->strength;
        unit->rangedStrength = base->second->rangedStrength;
        unit->range = base->second->range;
        unit->unitType = base->second->unitType;
        unit->movement = base->second->movement;
        unit->sight = base->second->sight;
        unit->cost = base->second->cost;
        unit->unbuildable = base->second->unbuildable;
        unit->uniques = base->second->uniques;
        unit->requiredResource = base->second->requiredResource;
        unit->requiredTech = base->second->requiredTech;
        unit->obsoleteTech = base->second->obsoleteTech;
        unit->upgradesTo = base->second->upgradesTo;
        unit->unitDescription = base->second->unitDescription;
    }
    unit->health = j.value("health", 100);
    unit->maxHealth = j.value("maxHealth", 100);
    unit->level = j.value("level", 1);
    unit->experience = j.value("experience", 0);
    unit->movesLeft = j.value("movesLeft", 2.0f);
    unit->maxMoves = j.value("maxMoves", 2);
    unit->attacksLeft = j.value("attacksLeft", 1);
    unit->turnsFortified = j.value("turnsFortified", 0);
    unit->isSetUpForRangedAttack = j.value("isSetUpForRangedAttack", false);
    unit->canAttack = j.value("canAttack", true);
    unit->canMove = j.value("canMove", true);
    unit->fortified = j.value("fortified", false);
    unit->embarked = j.value("embarked", false);
    if (j.contains("promotions"))
        unit->promotions = j["promotions"].get<std::vector<std::string>>();
    unit->buildCharges = j.value("buildCharges", 0);
    unit->spreadCharges = j.value("spreadCharges", 0);
    unit->action = j.value("action", "");
    unit->updateUniques();
    unit->maxMoves = unit->GetMaxMovement();
    return unit;
}

} // namespace unciv