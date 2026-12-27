#include "models/TileMap.hpp"
#include "models/DisplayName.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/Diplomacy.hpp"
#include "models/Unit.hpp"
#include "models/HexMath.hpp"
#include "models/GameBasics.hpp"
#include "models/Battle.hpp"
#include "models/Building.hpp"
#include "models/MapGenerator.hpp"
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <cmath>

namespace unciv {

namespace {
// Whose name a side fights under - defined further down, next to the other
// helpers for everyone else's turn.
std::string civNameOf(TileMap* tileMap, int owner);
} // namespace

TileMap::TileMap(int width, int height) : width(width), height(height) {
    tiles.reserve(width * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            tiles.push_back(std::make_unique<TileInfo>(x, y));
        }
    }
}

TileInfo* TileMap::getTile(int x, int y) {
    if (x < 0 || x >= width || y < 0 || y >= height) return nullptr;
    return tiles[y * width + x].get();
}

const TileInfo* TileMap::getTile(int x, int y) const {
    if (x < 0 || x >= width || y < 0 || y >= height) return nullptr;
    return tiles[y * width + x].get();
}

TileInfo* TileMap::getTileWrap(int x, int y) {
    x = ((x % width) + width) % width;
    if (y < 0 || y >= height) return nullptr;
    return tiles[y * width + x].get();
}

int TileMap::hexDistance(int x1, int y1, int x2, int y2) {
    // Odd-q flat-top cube conversion matching HexMath and the web hex renderer.
    const int q1 = x1;
    const int r1 = y1 - (x1 - (x1 & 1)) / 2;
    const int q2 = x2;
    const int r2 = y2 - (x2 - (x2 & 1)) / 2;
    const int dq = std::abs(q1 - q2);
    const int dr = std::abs(r1 - r2);
    const int ds = std::abs((-q1 - r1) - (-q2 - r2));
    return std::max({dq, dr, ds});
}

std::vector<std::pair<int, int>> TileMap::getNeighbors(int x, int y) {
    std::vector<std::pair<int, int>> neighbors;
    neighbors.reserve(6);

    static const int evenQ_dx[6] = {+1, +1,  0, -1, -1,  0};
    static const int evenQ_dy[6] = { 0, -1, -1, -1,  0, +1};
    static const int oddQ_dx[6]  = {+1, +1,  0, -1, -1,  0};
    static const int oddQ_dy[6]  = {+1,  0, -1,  0, +1, +1};

    const int* dx = ((x & 1) == 0) ? evenQ_dx : oddQ_dx;
    const int* dy = ((x & 1) == 0) ? evenQ_dy : oddQ_dy;

    for (int i = 0; i < 6; ++i) {
        const int nx = x + dx[i];
        const int ny = y + dy[i];
        if (nx >= 0 && nx < width && ny >= 0 && ny < height) {
            neighbors.push_back({nx, ny});
        }
    }

    return neighbors;
}

std::vector<TileInfo*> TileMap::getTilesInRange(int x, int y, int range) {
    std::vector<TileInfo*> result;
    for (int dy = -range; dy <= range; ++dy) {
        for (int dx = -range; dx <= range; ++dx) {
            if (hexDistance(x, y, x + dx, y + dy) <= range) {
                TileInfo* t = getTile(x + dx, y + dy);
                if (t) result.push_back(t);
            }
        }
    }
    return result;
}

std::vector<TileInfo*> TileMap::getTilesInDistance(Vector2 origin, int distance) const {
    std::vector<TileInfo*> result;
    for (const Vector2& vector : HexMath::GetVectorsInDistance(origin, distance)) {
        TileInfo* tile = const_cast<TileMap*>(this)->getTile((int)vector.x, (int)vector.y);
        if (tile) result.push_back(tile);
    }
    return result;
}

std::vector<TileInfo*> TileMap::getTilesAtDistance(Vector2 origin, int distance) const {
    std::vector<TileInfo*> result;
    const int originX = (int)origin.x;
    const int originY = (int)origin.y;
    for (const auto& tile : tiles) {
        if (!tile) continue;
        if (hexDistance(originX, originY, tile->x, tile->y) == distance) result.push_back(tile.get());
    }
    return result;
}

int TileMap::getTileHeight(const TileInfo* tile) const {
    if (!tile) return 0;
    // 63f24db67: woods are as tall as a man is high over the plains, and a hill
    // lifts whoever stands on it above everything around.
    int height = 0;
    if (NameEquals(tile->feature, "Forest") || NameEquals(tile->feature, "Jungle"))
        height += 1;
    const std::string baseTerrain = DisplayName(tile->terrain);
    if (baseTerrain.rfind("Hill", 0) == 0) height += 2;
    return height;
}

std::vector<TileInfo*> TileMap::getViewableTiles(Vector2 position, int sightDistance) const {
    // 63f24db67: everything nobody can see from here stays black. Standing on a
    // hill lets you look over the next hill, which is why it adds a tile of
    // sight; after that every ring of tiles is only visible when something in
    // the ring before it is either flat or lower than the tile being looked at.
    std::vector<TileInfo*> viewableTiles = getTilesInDistance(position, 1);
    auto alreadyViewable = [&viewableTiles](const TileInfo* tile) {
        return std::find(viewableTiles.begin(), viewableTiles.end(), tile) != viewableTiles.end();
    };

    TileInfo* origin = const_cast<TileMap*>(this)->getTile((int)position.x, (int)position.y);
    if (origin && DisplayName(origin->terrain).rfind("Hill", 0) == 0) sightDistance += 1;

    for (int i = 0; i <= sightDistance; i++) {
        std::vector<TileInfo*> seenInThisRing;
        for (TileInfo* tile : getTilesAtDistance(position, i)) {
            if (alreadyViewable(tile)) continue;
            for (TileInfo* neighbour : getTilesAtDistance(Vector2((float)tile->x, (float)tile->y), 1)) {
                if (!alreadyViewable(neighbour)) continue;
                const int neighbourHeight = getTileHeight(neighbour);
                if (neighbourHeight == 0 || getTileHeight(tile) > neighbourHeight) {
                    seenInThisRing.push_back(tile);
                    break;
                }
            }
        }
        for (TileInfo* tile : seenInThisRing) viewableTiles.push_back(tile);
    }
    return viewableTiles;
}

// 8b748384a: how far a unit gets is asked of the tile here, which is right for
// everything that walks; a unit with an ability of its own - one that ignores
// the ground, or one that finds rough going slow - asks the tile itself through
// Unit::movementCostTo, which is what the walkers below do.
std::unordered_map<TileInfo*, float> TileMap::getDistanceToTiles(Vector2 origin, float maximumMovement) const {
    std::unordered_map<TileInfo*, float> distanceToTiles;
    TileMap* self = const_cast<TileMap*>(this);
    TileInfo* originTile = self->getTile((int)origin.x, (int)origin.y);
    if (!originTile) return distanceToTiles;

    distanceToTiles[originTile] = 0.0f;
    std::vector<TileInfo*> tilesToCheck{originTile};
    while (!tilesToCheck.empty()) {
        std::vector<TileInfo*> updatedTiles;
        for (TileInfo* tileToCheck : tilesToCheck) {
            for (TileInfo* maybeUpdatedTile :
                 getTilesInDistance(Vector2((float)tileToCheck->x, (float)tileToCheck->y), 1)) {
                float distanceBetweenTiles = maybeUpdatedTile->getMovementCost();
                if (tileToCheck->roadStatus != RoadStatus::None &&
                    maybeUpdatedTile->roadStatus != RoadStatus::None) {
                    // 635e8ce08: roads just take some of the sting out of the
                    // movement cost until Machinery is researched.
                    const bool machinery = tileToCheck->civInfo &&
                                           tileToCheck->civInfo->Tech.IsResearched("Machinery");
                    distanceBetweenTiles = machinery ? 1.0f / 3.0f : 1.0f / 2.0f;
                }
                if (tileToCheck->roadStatus == RoadStatus::Railroad &&
                    maybeUpdatedTile->roadStatus == RoadStatus::Railroad)
                    distanceBetweenTiles = 1.0f / 10.0f;

                float totalDistanceToTile = distanceToTiles[tileToCheck] + distanceBetweenTiles;
                auto known = distanceToTiles.find(maybeUpdatedTile);
                if (known == distanceToTiles.end() || known->second > totalDistanceToTile) {
                    if (totalDistanceToTile < maximumMovement) updatedTiles.push_back(maybeUpdatedTile);
                    else totalDistanceToTile = maximumMovement;
                    distanceToTiles[maybeUpdatedTile] = totalDistanceToTile;
                }
            }
        }
        tilesToCheck = std::move(updatedTiles);
    }
    return distanceToTiles;
}

bool TileMap::contains(Vector2 position) const {
    return const_cast<TileMap*>(this)->getTile((int)position.x, (int)position.y) != nullptr;
}

Unit* TileMap::placeUnitNearTile(Vector2 position, const std::string& unitName, int owner) {
    // d81cb8cda: a great person may appear even when the ring right around the
    // city is full, so two rings are searched.
    // ce00fd43e: upstream made the unit and gave it to its civilization before
    // going looking for a tile, so a unit that found nowhere to stand stayed in
    // that civilization's list all the same - the bug that commit fixed. The
    // unit here is only made once a tile for it has been found, so there is
    // nothing to take back.
    // 9e5208dd8: and upstream found that knowing its owner was not enough to ask
    // whether a unit may stand on a tile - knowing the civilization was. One
    // number is this port's whole answer to who a unit belongs to, and it is
    // given to the unit as it is made.
    for (TileInfo* tile : getTilesInDistance(position, 2)) {
        if (!tile || !tile->unitIds.empty()) continue;
        // c274367ab: upstream simply takes the first free tile, and if there is
        // none then the unit is lost - the port prefers a tile it can stand on.
        if (!tile->isPassable()) continue;

        auto unit = std::make_unique<Unit>(unitName, owner, tile->x, tile->y);
        // 5d00adb7f: upstream keeps the definition of a unit (its strengths, how
        // far it walks) apart from the unit standing on the map, and asks
        // getBaseUnit() whenever it wants them. The port has one Unit for both,
        // so a unit put on the map simply takes its numbers from the one read
        // out of Units.json - without this every unit in play would be a
        // strength-1 civilian.
        const auto& baseUnits = GameBasics::instance().units;
        const auto base = baseUnits.find(unitName);
        if (base != baseUnits.end() && base->second) {
            unit->strength = base->second->strength;
            unit->rangedStrength = base->second->rangedStrength;
            unit->unitType = base->second->unitType;
            unit->movement = base->second->movement;
            unit->maxMoves = base->second->maxMoves;
            // b59e235df: and how far it can shoot.
            unit->range = base->second->range;
            unit->movesLeft = (float)base->second->maxMoves;
            unit->cost = base->second->cost;
            unit->unbuildable = base->second->unbuildable;
            // 8b748384a/2d302ea2d: the abilities written on the unit travel with
            // it too, so that whoever moves it and whoever fights it can ask.
            unit->uniques = base->second->uniques;
            unit->requiredResource = base->second->requiredResource;
            unit->requiredTech = base->second->requiredTech;
            unit->obsoleteTech = base->second->obsoleteTech;
            unit->upgradesTo = base->second->upgradesTo;
            unit->sight = base->second->sight;
            unit->unitDescription = base->second->unitDescription;
            unit->buildCharges = base->second->buildCharges;
            unit->spreadCharges = base->second->spreadCharges;
            unit->promotions = base->second->promotions;
            unit->updateUniques();
            unit->maxMoves = unit->GetMaxMovement();
            unit->movesLeft = static_cast<float>(unit->maxMoves);
            unit->attacksLeft = unit->getMaxAttacks();
        }
        Unit* placed = unit.get();
        units.push_back(std::move(unit));
        UnitRegistry::instance().addUnit(placed);
        tile->unitIds.push_back(placed->id);
        return placed;
    }
    return nullptr;
}

// 541c73a9a: barbarians appear out of the dark, on ground the player has never
// seen, so that he cannot simply watch them gather (upstream
// GameInfo.placeBarbarianUnit). Nothing is placed when every tile is either
// visible or taken.
CivilizationInfo* TileMap::getCivByOwner(int owner) const {
    if (owner == kBarbarianOwner) return nullptr;
    for (CivilizationInfo* civ : civilizations) {
        if (civ && civ->ownerId == owner) return civ;
    }
    for (const auto& tile : tiles) {
        if (tile && tile->civInfo && tile->civInfo->ownerId == owner) return tile->civInfo;
    }
    return nullptr;
}

CivilizationInfo* TileMap::getCivByName(const std::string& name) const {
    if (name.empty()) return nullptr;
    for (CivilizationInfo* civ : civilizations) {
        if (civ && civ->civName == name) return civ;
    }
    for (const auto& tile : tiles) {
        if (tile && tile->civInfo && tile->civInfo->civName == name) return tile->civInfo;
    }
    return nullptr;
}

bool TileMap::areAtWar(int ownerA, int ownerB) const {
    if (ownerA == ownerB) return false;
    if (ownerA == kBarbarianOwner || ownerB == kBarbarianOwner) return true;
    const CivilizationInfo* civA = getCivByOwner(ownerA);
    const CivilizationInfo* civB = getCivByOwner(ownerB);
    if (!civA || !civB) return true;
    if (!diplomacy) return true;
    return diplomacy->areAtWar(civA->civName, civB->civName);
}

bool TileMap::canEnterTerritory(int unitOwner, const std::string& tileOwnerCivName) const {
    if (tileOwnerCivName.empty()) return true;
    if (unitOwner == kBarbarianOwner) return true;
    const CivilizationInfo* unitCiv = getCivByOwner(unitOwner);
    if (!unitCiv) return true;
    if (unitCiv->civName == tileOwnerCivName) return true;
    if (!diplomacy) return true;
    if (diplomacy->areAtWar(unitCiv->civName, tileOwnerCivName)) return true;
    return diplomacy->hasOpenBorders(unitCiv->civName, tileOwnerCivName);
}

std::unordered_map<TileInfo*, float> TileMap::getReachableTilesForUnit(const Unit* unit) const {
    std::unordered_map<TileInfo*, float> dist;
    if (!unit || unit->movesLeft <= 0.0f) return dist;
    TileMap* self = const_cast<TileMap*>(this);
    TileInfo* start = self->getTile(unit->x, unit->y);
    if (!start) return dist;

    using Node = std::pair<float, TileInfo*>;
    auto cmp = [](const Node& a, const Node& b) { return a.first > b.first; };
    std::priority_queue<Node, std::vector<Node>, decltype(cmp)> pq(cmp);
    dist[start] = 0.0f;
    pq.push({0.0f, start});

    const CivilizationInfo* unitCiv = getCivByOwner(unit->owner);
    const bool hasMachinery = unitCiv && unitCiv->Tech.IsResearched("TECH_MACHINERY");

    while (!pq.empty()) {
        auto [d, cur] = pq.top();
        pq.pop();
        if (d > dist[cur] + 1e-4f) continue;
        if (d >= unit->movesLeft - 1e-4f && cur != start) continue;

        for (const auto& nb : self->getNeighbors(cur->x, cur->y)) {
            TileInfo* next = self->getTile(nb.first, nb.second);
            if (!next || !next->isPassable() || !unitMayEnter(unit, next)) continue;
            float step = unit->movementCostTo(next);
            if (cur->roadStatus != RoadStatus::None && next->roadStatus != RoadStatus::None) {
                step = (cur->roadStatus == RoadStatus::Railroad &&
                        next->roadStatus == RoadStatus::Railroad)
                           ? 0.1f
                           : (hasMachinery ? (1.0f / 3.0f) : 0.5f);
            }
            float nextDist = d + step;
            if (nextDist > unit->movesLeft) {
                if (d < unit->movesLeft - 1e-4f) nextDist = unit->movesLeft;
                else continue;
            }
            auto it = dist.find(next);
            if (it == dist.end() || nextDist < it->second - 1e-4f) {
                dist[next] = nextDist;
                if (nextDist < unit->movesLeft - 1e-4f) pq.push({nextDist, next});
            }
        }
    }
    dist.erase(start);
    return dist;
}

std::vector<TileInfo*> TileMap::getTilesViewableTo(int owner) const {
    std::unordered_set<TileInfo*> seenSet;
    const CivilizationInfo* civ = getCivByOwner(owner);
    const std::string ownCivName = civ ? civ->civName : std::string();

    for (const auto& ownedTile : tiles) {
        TileInfo* tile = ownedTile.get();
        if (!tile) continue;
        for (int unitId : tile->unitIds) {
            Unit* unit = UnitRegistry::instance().findById(unitId);
            if (unit && unit->owner == owner) {
                const int sightDistance = unit->getVisibilityRange();
                for (TileInfo* seen : getViewableTiles(Vector2((float)tile->x, (float)tile->y), sightDistance))
                    if (seen) seenSet.insert(seen);
            }
        }
        if (!ownCivName.empty() && tile->owner == ownCivName) {
            seenSet.insert(tile);
            for (TileInfo* nb : getTilesInDistance(Vector2((float)tile->x, (float)tile->y), 1))
                if (nb) seenSet.insert(nb);
        }
    }
    if (civ) {
        for (const auto& city : civ->Cities) {
            if (!city) continue;
            for (TileInfo* seen : getViewableTiles(city->cityLocation, 2))
                if (seen) seenSet.insert(seen);
        }
    }
    return std::vector<TileInfo*>(seenSet.begin(), seenSet.end());
}

std::vector<TileInfo*> TileMap::tilesWithIdleUnits(int owner) const {
    std::vector<TileInfo*> idleTiles;
    for (const auto& tile : tiles) {
        if (tile && tile->HasIdleUnit(owner)) idleTiles.push_back(tile.get());
    }
    return idleTiles;
}

bool TileMap::isVisibleTo(int owner, const TileInfo* tile) const {
    if (!tile) return false;
    for (TileInfo* seen : getTilesViewableTo(owner))
        if (seen == tile) return true;
    return false;
}

Unit* TileMap::placeBarbarianUnit() {
    // Everything within sight of a unit that is not itself a barbarian, plus the
    // ground around our cities - upstream CivilizationInfo.getViewableTiles.
    std::vector<TileInfo*> visibleToPlayer;
    for (const auto& owned : tiles) {
        TileInfo* tile = owned.get();
        if (!tile) continue;
        bool ours = tile->IsCityCenter() && !tile->owner.empty();
        for (int unitId : tile->unitIds) {
            Unit* unit = UnitRegistry::instance().findById(unitId);
            if (unit && unit->owner != kBarbarianOwner) ours = true;
        }
        if (!ours) continue;
        for (TileInfo* seen : getViewableTiles(Vector2((float)tile->x, (float)tile->y), 2))
            visibleToPlayer.push_back(seen);
        if (tile->IsCityCenter())
            for (const auto& neighbour : getTilesAtDistance(
                     Vector2((float)tile->x, (float)tile->y), 1))
                visibleToPlayer.push_back(neighbour);
    }

    std::vector<TileInfo*> hidden;
    for (auto& owned : tiles) {
        TileInfo* tile = owned.get();
        if (!tile || !tile->isPassable() || !tile->unitIds.empty()) continue;
        if (std::find(visibleToPlayer.begin(), visibleToPlayer.end(), tile) !=
            visibleToPlayer.end()) continue;
        hidden.push_back(tile);
    }
    if (hidden.empty()) return nullptr;
    TileInfo* chosen = hidden[std::rand() % (int)hidden.size()];
    return placeUnitNearTile(Vector2((float)chosen->x, (float)chosen->y), "Warrior", kBarbarianOwner);
}

TileMap::~TileMap() {
    if (!UnitRegistry::isAlive()) return;
    for (const auto& unit : units)
        if (unit) UnitRegistry::instance().removeUnit(unit.get());
}

void TileMap::removeUnit(Unit* unit) {
    if (!unit) return;
    // e8b827760: when a unit goes - a settler who has founded his city above all
    // - the arrow that showed where he was being sent must go with him, or it
    // hangs over an empty tile pointing at nobody. The port keeps no overlay of
    // its own; the tile simply forgets the unit, as below.
    for (auto& tile : tiles)
        tile->unitIds.erase(std::remove(tile->unitIds.begin(), tile->unitIds.end(), unit->id),
                            tile->unitIds.end());
    UnitRegistry::instance().removeUnit(unit);
    units.erase(std::remove_if(units.begin(), units.end(),
                               [unit](const std::unique_ptr<Unit>& owned) {
                                   return owned.get() == unit;
                               }),
                units.end());
}

bool TileMap::moveUnitToTile(Unit* unit, TileInfo* destination, float movementCost) {
    if (!unit || !destination) return false;
    // 90baebc63: upstream throws when a unit is walked onto a tile that already
    // holds one - two units to a tile is a mistake, not a move. The port refuses
    // the move instead, and leaves whoever is standing there alone.
    // e1018371b: and a city centre that belongs to somebody else is closed as
    // well - upstream throws there too ("This is an enemy city, you can't go
    // here!"). Taking a city is the only way in.
    if (!unitMayEnter(unit, destination)) return false;
    // 6143b5315: walking became a matter of clicking the tile you want gone to
    // instead of picking a direction, and a unit on its way somewhere shows a
    // line of its own to say so. Upstream's unit also learned to refuse the walk
    // with its own named complaints ("You can't get there from here!"); the port
    // says no with a false, which is all its callers ever ask of it.
    TileInfo* from = getTile(unit->x, unit->y);
    if (from) {
        // Whatever else stands on the old tile keeps standing there.
        from->unitIds.erase(std::remove(from->unitIds.begin(), from->unitIds.end(), unit->id),
                            from->unitIds.end());
    }
    unit->x = destination->x;
    unit->y = destination->y;
    destination->unitIds.push_back(unit->id);
    // d47d59146: entering the tile is what costs movement, and a unit may not
    // spend more than it has left.
    unit->movesLeft = std::max(0.f, unit->movesLeft - movementCost);
    // c71f32073: moving wakes a sleeping, fortified, or set-up unit.
    if (unit->action == "sleep" || unit->action == "fortify" || unit->action == "fortify_heal")
        unit->action.clear();
    unit->fortified = false;
    unit->turnsFortified = 0;
    unit->isSetUpForRangedAttack = false;
    return true;
}

bool TileMap::unitMayEnter(const Unit* unit, const TileInfo* tile) const {
    if (!unit || !tile) return false;
    if (!tile->isPassable() || tile->isWater()) return false;
    if (!tile->unitIds.empty()) return false;
    if (!tile->owner.empty() && !canEnterTerritory(unit->owner, tile->owner)) return false;
    if (!tile->IsCityCenter() || tile->owner.empty()) return true;
    // Barbarians hold no ground of their own, so every city is somebody else's.
    if (unit->owner == kBarbarianOwner) return false;
    return tile->owner == civNameOf(const_cast<TileMap*>(this), unit->owner);
}

nlohmann::json TileMap::toJson() const {
    nlohmann::json j;
    j["width"] = width;
    j["height"] = height;
    j["tiles"] = nlohmann::json::array();
    for (const auto& tile : tiles) {
        j["tiles"].push_back(tile->toJson());
    }
    j["units"] = nlohmann::json::array();
    for (const auto& unit : units) {
        if (unit) j["units"].push_back(unit->toJson());
    }
    return j;
}

std::unique_ptr<TileMap> TileMap::fromJson(const nlohmann::json& j) {
    int width = j["width"];
    int height = j["height"];
    auto map = std::make_unique<TileMap>(width, height);
    
    for (const auto& tileJson : j["tiles"]) {
        int x = tileJson["x"];
        int y = tileJson["y"];
        auto tile = TileInfo::fromJson(tileJson);
        map->tiles[y * width + x] = std::move(tile);
    }

    if (j.contains("units")) {
        for (const auto& unitJson : j["units"]) {
            auto unit = Unit::fromJson(unitJson);
            Unit* placed = unit.get();
            map->units.push_back(std::move(unit));
            UnitRegistry::instance().addUnit(placed);
        }
    }

    return map;
}


// ---------------------------------------------------------------- battle

// 5d00adb7f: whether this unit gets to attack that tile at all. A unit that has
// already used up its movement cannot; nor can a melee unit that would have to
// walk further than the tile next door (upstream asks the map which tiles are
// within reach, which for a single step is the same thing).
bool Battle::canReach(const Unit* attacker, TileInfo* defenderTile) {
    if (!attacker || !defenderTile) return false;
    if (attacker->isCivilian()) return false;
    if (attacker->movesLeft <= 0.0f || attacker->attacksLeft <= 0) return false;
    if (attacker->hasUnique("Must set up to ranged attack") && !attacker->isSetUpForRangedAttack)
        return false;
    const int distance = TileMap::hexDistance(attacker->x, attacker->y, defenderTile->x, defenderTile->y);
    if (attacker->isRanged())
        return distance <= attacker->getAttackRange();
    return distance <= 1;
}

Battle::ModifierMap Battle::getAttackModifiers(const Unit* attacker, const Unit* defender,
                                               const TileInfo* defenderTile,
                                               bool defenderIsCity) {
    ModifierMap modifiers = getGeneralModifiers(attacker, defender, defenderIsCity, defenderTile);
    if (!attacker || !defenderTile) return modifiers;
    if (!defenderIsCity) {
        const bool rough = isRoughTerrain(defenderTile);
        float terrainPromo = 0.0f;
        for (const std::string& unique : attacker->getUniques()) {
            if (rough && unique == "+15% Strength in Rough terrain") terrainPromo += 0.15f;
            if (!rough && unique == "+15% Strength in Open terrain") terrainPromo += 0.15f;
        }
        if (terrainPromo > 0.0f)
            modifiers[rough ? "Rough terrain promo" : "Open terrain promo"] = terrainPromo;
    }
    if (!attacker->isMelee()) return modifiers;
    TileMap* tileMap = defenderTile->civInfo ? defenderTile->civInfo->tileMap : nullptr;
    if (!tileMap) return modifiers;

    int surrounding = 0;
    for (const auto& neighbour : defenderTile->getNeighbors()) {
        TileInfo* tile = tileMap->getTile(neighbour.first, neighbour.second);
        if (!tile) continue;
        for (int unitId : tile->unitIds) {
            const Unit* unit = UnitRegistry::instance().findById(unitId);
            if (!unit || unit->owner != attacker->owner) continue;
            if (!unit->isMelee()) continue;
            surrounding++;
            break;
        }
    }
    if (surrounding > 1) modifiers["Flanking"] = 0.15f;

    if (const CivilizationInfo* ownCiv = civilizationOf(attacker, defenderTile);
        ownCiv && ownCiv->hasPolicy("Dicipline")) {
        TileInfo* attackerTile = tileMap->getTile(attacker->x, attacker->y);
        if (attackerTile) {
            bool hasAllyAdjacent = false;
            for (const auto& nb : attackerTile->getNeighbors()) {
                TileInfo* nearTile = tileMap->getTile(nb.first, nb.second);
                if (!nearTile) continue;
                for (int unitId : nearTile->unitIds) {
                    const Unit* ally = UnitRegistry::instance().findById(unitId);
                    if (ally && ally != attacker && ally->owner == attacker->owner &&
                        !ally->isCivilian()) {
                        hasAllyAdjacent = true;
                        break;
                    }
                }
                if (hasAllyAdjacent) break;
            }
            if (hasAllyAdjacent) modifiers["Discipline"] = 0.15f;
        }
    }
    return modifiers;
}

float Battle::getDefendingStrength(const CityInfo* city, const TileInfo* cityTile) {
    if (!city) return 0.0f;
    // 5fa9ad064: a city is not a man standing somewhere - it has no ground to
    // shelter in, no fortification to count, and nobody "No defensive terrain
    // bonus" to worry about, so it gets none of the modifiers a unit gets and
    // fights at exactly what its walls and people are worth. Upstream says the
    // same by only asking for defence modifiers when the defender is a unit.
    //
    // A city always fights at full strength - which upstream says by counting
    // its strength in hundredths ("*100 because a city is always at 100%
    // strength"), because there every unit's strength is a hundred times what
    // it should be. The port keeps a unit's strength as it is written in
    // Units.json and takes its wounds into account separately
    // (getHealthDependantDamageRatio above), so the hundred is left out here -
    // otherwise a wall would be a hundred times stronger than the men at it and
    // nobody could ever take a city.
    (void)cityTile;
    return static_cast<float>(city->getStrengthForCombat());
}

int Battle::calculateDamageToCity(const Unit* attacker, const CityInfo* city,
                                  const TileInfo* cityTile) {
    if (!attacker || !city || attacker->health <= 0) return 0;
    // 2d302ea2d: the wall is its own kind of enemy, so whatever this unit carries
    // against a city - a catapult's 200%, an archer's penalty - is counted here.
    const float attacking = getAttackingStrength(attacker, nullptr, cityTile, true);
    const float defending = getDefendingStrength(city, cityTile);
    if (attacking <= 0.0f || defending <= 0.0f) return 0;
    // 9625a12ba: the same thirty points as a fight between two men, and walls
    // always deal and take everything their strength says.
    return static_cast<int>(attacking / defending * 30.0f *
                            getHealthDependantDamageRatio(attacker));
}

int Battle::calculateDamageFromCity(const Unit* attacker, const CityInfo* city,
                                    const TileInfo* cityTile) {
    // abaf39a15: an archer shoots the walls and is not hurt by them - and a
    // catapult does not get hurt back either (2d302ea2d).
    if (!attacker || !city || attacker->health <= 0) return 0;
    if (attacker->isRanged()) return 0;
    const float attacking = getAttackingStrength(attacker, nullptr, cityTile, true);
    const float defending = getDefendingStrength(city, cityTile);
    if (attacking <= 0.0f || defending <= 0.0f) return 0;
    // 9625a12ba: likewise - the city's stones do not tire.
    return static_cast<int>(defending / attacking * 30.0f *
                            getHealthDependantDamageRatio(city));
}

BattlePreview Battle::previewAgainstCity(const Unit* attacker, const CityInfo* city,
                                         const TileInfo* attackerTile, const TileInfo* cityTile) {
    BattlePreview result;
    if (!attacker || !city) return result;
    result.valid = true;
    result.attackerName = attacker->getName();
    result.defenderName = city->Name;
    result.attackerHealth = attacker->health;
    result.defenderHealth = city->health;
    result.attackerModifiers = getAttackModifiers(attacker, nullptr, cityTile, true);
    result.attackerStrength = getAttackingStrength(attacker, nullptr, cityTile, true);
    result.defenderStrength = getDefendingStrength(city, cityTile);
    result.damageToDefender = calculateDamageToCity(attacker, city, cityTile);
    result.damageToAttacker = calculateDamageFromCity(attacker, city, cityTile);
    (void)attackerTile; // the city's own ground is the one that matters
    if (result.damageToAttacker > attacker->health) result.damageToAttacker = attacker->health;
    // A city never falls to nothing: one last point of health is what it holds
    // out on until somebody walks in and takes it.
    result.defenderHealthAfter = city->health - result.damageToDefender;
    if (result.defenderHealthAfter < 1) result.defenderHealthAfter = 1;
    result.attackerHealthAfter = attacker->health - result.damageToAttacker;
    return result;
}

CivilizationInfo* civInfoOf(TileMap* tileMap, int owner) {
    if (!tileMap || owner == kBarbarianOwner) return nullptr;
    return tileMap->getCivByOwner(owner);
}

static void awardCombatXp(Unit* unit, int baseXp, int enemyOwner, TileMap* tileMap) {
    if (!unit || unit->isCivilian() || baseXp <= 0) return;
    if (enemyOwner == kBarbarianOwner && unit->experience >= 30) return;
    int gained = baseXp;
    if (tileMap) {
        if (CivilizationInfo* civ = tileMap->getCivByOwner(unit->owner);
            civ && civ->hasPolicy("Military Tradition")) {
            gained = static_cast<int>(std::lround(gained * 1.5f));
        }
    }
    if (enemyOwner == kBarbarianOwner)
        unit->experience = std::min(30, unit->experience + gained);
    else
        unit->experience += gained;
}

void conquerCity(Unit* attacker, CityInfo* city, TileMap* tileMap) {
    CivilizationInfo* taker = civInfoOf(tileMap, attacker->owner);
    CivilizationInfo* loser = city->civInfo;
    if (!taker || !loser || taker == loser) return;

    const bool wasLoserCapital = city->IsCapital();
    std::unique_ptr<CityInfo> taken;
    for (auto it = loser->Cities.begin(); it != loser->Cities.end(); ++it) {
        if (it->get() != city) continue;
        taken = std::move(*it);
        loser->Cities.erase(it);
        break;
    }
    if (!taken) return;

    if (wasLoserCapital) {
        city->cityBuildings.removeBuilding("Palace");
        if (!loser->Cities.empty() && loser->Cities[0]) {
            loser->Cities[0]->cityBuildings.addBuilding("Palace");
            loser->Cities[0]->updateCityStats();
        }
    }

    city->unassignExtraPopulation();
    if (city->population > 1) {
        city->population = std::max(1, city->population / 2);
        city->unassignExtraPopulation();
    }

    for (TileInfo* tile : tileMap->getTilesInDistance(city->cityLocation, 1)) {
        if (!tile) continue;
        tile->owner = taker->civName;
        tile->civInfo = taker;
    }
    city->civInfo = taker;
    city->cultureStored = 0;
    city->tilesClaimed = 0;
    city->health = city->getMaxHealth() / 2;

    auto& builtBuildings = city->cityBuildings.BuiltBuildings;
    for (auto it = builtBuildings.begin(); it != builtBuildings.end();) {
        Building* standing = city->cityBuildings.GetGameBuilding(*it);
        if (standing &&
            (!standing->requiredBuildingInAllCities.empty() || standing->isNationalWonder))
            it = builtBuildings.erase(it);
        else
            ++it;
    }

    taker->Cities.push_back(std::move(taken));
    taker->hasEverHadCity = true;

    for (const auto& tile : tileMap->tiles) {
        if (!tile || tile->workingCity != city->Name) continue;
        if (TileMap::hexDistance(tile->x, tile->y, (int)city->cityLocation.x,
                                 (int)city->cityLocation.y) <= 1)
            continue;
        tile->workingCity.clear();
        city->AutoAssignWorker();
    }

    TileInfo* cityTile = tileMap->getTile(static_cast<int>(city->cityLocation.x),
                                          static_cast<int>(city->cityLocation.y));
    if (cityTile) {
        std::vector<int> toRemove = cityTile->unitIds;
        for (int unitId : toRemove) {
            Unit* standing = UnitRegistry::instance().findById(unitId);
            if (standing && standing != attacker) tileMap->removeUnit(standing);
        }
        tileMap->moveUnitToTile(attacker, cityTile, static_cast<float>(attacker->movesLeft));
    }

    city->updateCityStats();

    if (tileMap->diplomacy)
        tileMap->diplomacy->recordCasualty(loser->civName, taker->civName, 25);

    taker->addNotification("We have conquered the city of " + city->Name + "!",
                           city->cityLocation);
    loser->addNotification(taker->civName + " has conquered our city of " + city->Name + "!",
                           city->cityLocation);
    if (loser->IsDefeated()) {
        taker->addNotification("The " + loser->civName + " civilization has been destroyed!");
    }
}

void Battle::attackCity(Unit* attacker, CityInfo* city, TileMap* tileMapIn) {
    if (!attacker || !city || !tileMapIn || !city->civInfo) return;
    TileInfo* cityTile = tileMapIn->getTile(static_cast<int>(city->cityLocation.x),
                                            static_cast<int>(city->cityLocation.y));
    if (!cityTile || !canReach(attacker, cityTile)) return;
    if (!tileMapIn->areAtWar(attacker->owner, city->civInfo->ownerId)) return;

    const std::string attackerName = attacker->getName();
    const std::string cityName = city->Name;
    const int attackerOwner = attacker->owner;
    const bool attackerWasRanged = attacker->isRanged();
    const bool attackerWasMelee = attacker->isMelee();
    const bool canMoveAfter = attacker->hasUnique("Can move after attacking");
    CivilizationInfo* held = city->civInfo;
    const int defenderOwner = held->ownerId;

    int damageToCity = calculateDamageToCity(attacker, city, cityTile);
    int damageToAttacker = calculateDamageFromCity(attacker, city, cityTile);
    bool attackerDestroyed = false;

    while (damageToCity + damageToAttacker > 0) {
        if (std::rand() % (damageToCity + damageToAttacker) < damageToCity) {
            --damageToCity;
            city->health -= 1;
            if (city->health < 1) { city->health = 1; break; }
        } else {
            --damageToAttacker;
            attacker->health -= 1;
            if (attacker->health <= 0) {
                attackerDestroyed = true;
                tileMapIn->removeUnit(attacker);
                break;
            }
        }
    }

    const bool cityFell = !attackerDestroyed && city->health <= 1 && attackerWasMelee;
    if (cityFell) conquerCity(attacker, city, tileMapIn);
    const bool cityTaken = cityFell && city->civInfo != held;

    if (held && held->isPlayer) {
        const std::string whatHappened = attackerDestroyed ? " was destroyed while attacking"
                                       : cityTaken        ? " has conquered"
                                                          : " has attacked";
        held->addNotification("An enemy " + attackerName + whatHappened + " " + cityName,
                              city->cityLocation);
    }

    if (!attackerDestroyed) {
        awardCombatXp(attacker, attackerWasRanged ? 3 : 5, defenderOwner, tileMapIn);
        attacker->attacksLeft = std::max(0, attacker->attacksLeft - 1);
        attacker->fortified = false;
        attacker->turnsFortified = 0;
        if (attacker->attacksLeft > 0 || canMoveAfter)
            attacker->movesLeft = std::max(0.0f, attacker->movesLeft - 1.0f);
        else
            attacker->movesLeft = 0.0f;
        attacker->action.clear();
    } else if (tileMapIn->diplomacy) {
        if (CivilizationInfo* attCiv = tileMapIn->getCivByOwner(attackerOwner))
            tileMapIn->diplomacy->recordCasualty(attCiv->civName, held->civName, 8);
    }
}

BattlePreview Battle::previewCityBombard(const CityInfo* city, const Unit* defender,
                                         const TileInfo* defenderTile) {
    BattlePreview result;
    if (!city || !defender) return result;
    result.valid = true;
    result.attackerName = city->Name;
    result.defenderName = defender->getName();
    result.attackerHealth = city->health;
    result.defenderHealth = defender->health;
    const float attackStr = static_cast<float>(city->getRangedStrength());
    ModifierMap defMods = getDefenceModifiers(defender, defenderTile, nullptr);
    float cover = 0.0f;
    for (const std::string& unique : defender->getUniques())
        if (unique == "+33% Defense vs Ranged") cover += 0.33f;
    if (cover > 0.0f) defMods["Cover"] = cover;
    const float defStr = static_cast<float>(defender->strength) *
                         modifiersToMultiplicationBonus(defMods);
    result.attackerStrength = attackStr;
    result.defenderStrength = defStr;
    result.defenderModifiers = defMods;
    int dmg = (defStr > 0.0f) ? static_cast<int>((attackStr / defStr) * 30.0f) : 0;
    dmg = std::max(1, std::min(defender->health, dmg));
    result.damageToDefender = dmg;
    result.damageToAttacker = 0;
    result.attackerHealthAfter = city->health;
    result.defenderHealthAfter = defender->health - dmg;
    return result;
}

bool Battle::cityAttackUnit(CityInfo* city, Unit* defender, TileMap* tileMapIn) {
    if (!city || !defender || !tileMapIn || !city->civInfo) return false;
    if (city->hasAttackedThisTurn) return false;
    if (!tileMapIn->areAtWar(city->civInfo->ownerId, defender->owner)) return false;
    const int dist = TileMap::hexDistance((int)city->cityLocation.x, (int)city->cityLocation.y,
                                          defender->x, defender->y);
    if (dist > 2) return false;
    TileInfo* defTile = tileMapIn->getTile(defender->x, defender->y);
    if (!defTile) return false;

    const BattlePreview odds = previewCityBombard(city, defender, defTile);
    const int defenderOwner = defender->owner;
    const int defenderStrength = defender->strength;
    const std::string defName = defender->getName();
    defender->health -= odds.damageToDefender;
    city->hasAttackedThisTurn = true;

    const bool destroyed = defender->health <= 0;
    if (destroyed) {
        if (city->civInfo->hasPolicy("Honor Complete"))
            city->civInfo->civStats.gold += static_cast<float>(defenderStrength);
        if (tileMapIn->diplomacy) {
            if (CivilizationInfo* defCiv = tileMapIn->getCivByOwner(defenderOwner))
                tileMapIn->diplomacy->recordCasualty(defCiv->civName, city->civInfo->civName, 8);
        }
        tileMapIn->removeUnit(defender);
    } else {
        awardCombatXp(defender, 2, city->civInfo->ownerId, tileMapIn);
    }

    if (CivilizationInfo* defCiv = tileMapIn->getCivByOwner(defenderOwner);
        defCiv && defCiv->isPlayer) {
        defCiv->addNotification(city->Name + (destroyed ? " has destroyed our " : " has bombarded our ") +
                                defName, city->cityLocation);
    }
    return true;
}

void Battle::attack(Unit* attacker, Unit* defender, TileMap* tileMapIn) {
    if (!attacker || !defender || !tileMapIn || attacker == defender) return;
    TileInfo* attackerTile = tileMapIn->getTile(attacker->x, attacker->y);
    TileInfo* defenderTile = tileMapIn->getTile(defender->x, defender->y);
    if (!attackerTile || !defenderTile) return;
    if (!canReach(attacker, defenderTile)) return;
    if (!tileMapIn->areAtWar(attacker->owner, defender->owner)) return;

    const std::string attackerName = attacker->getName();
    const std::string defenderName = defender->getName();
    const int attackerOwner = attacker->owner;
    const int defenderOwner = defender->owner;
    const int attackerBaseStrength = std::max(attacker->strength, attacker->rangedStrength);
    const int defenderBaseStrength = std::max(defender->strength, defender->rangedStrength);
    const bool attackerIsRanged = attacker->isRanged();
    const bool canMoveAfter = attacker->hasUnique("Can move after attacking");
    const bool defenderIsCivilian = defender->isCivilian();
    const Vector2 defLoc((float)defenderTile->x, (float)defenderTile->y);

    if (defenderIsCivilian && !attackerIsRanged) {
        const bool wasSettler = NameEquals(defenderName, "Settler");
        tileMapIn->removeUnit(defender);
        tileMapIn->moveUnitToTile(attacker, defenderTile, attacker->movesLeft);
        attacker->attacksLeft = std::max(0, attacker->attacksLeft - 1);
        attacker->movesLeft = canMoveAfter ? std::max(0.0f, attacker->movesLeft - 1.0f) : 0.0f;
        attacker->action.clear();
        if (attackerOwner != kBarbarianOwner) {
            tileMapIn->placeUnitNearTile(defLoc, wasSettler ? "Worker" : defenderName, attackerOwner);
            if (CivilizationInfo* attCiv = tileMapIn->getCivByOwner(attackerOwner); attCiv && attCiv->isPlayer)
                attCiv->addNotification("Our " + attackerName + " captured an enemy " + defenderName + "!", defLoc);
        }
        if (CivilizationInfo* defCiv = tileMapIn->getCivByOwner(defenderOwner); defCiv && defCiv->isPlayer)
            defCiv->addNotification("Our " + defenderName + " was captured by an enemy " + attackerName + "!", defLoc);
        return;
    }

    int damageToDefender = calculateDamageToDefender(attacker, defender, defenderTile);
    int damageToAttacker = calculateDamageToAttacker(attacker, defender, attackerTile);
    bool attackerDestroyed = false;
    bool defenderDestroyed = false;

    if (attackerIsRanged) {
        defender->health -= damageToDefender;
        if (defender->health <= 0) {
            defenderDestroyed = true;
            tileMapIn->removeUnit(defender);
        }
    } else {
        while (damageToDefender + damageToAttacker > 0) {
            if (std::rand() % (damageToDefender + damageToAttacker) < damageToDefender) {
                --damageToDefender;
                defender->health -= 1;
                if (defender->health <= 0) {
                    defenderDestroyed = true;
                    tileMapIn->removeUnit(defender);
                    tileMapIn->moveUnitToTile(attacker, defenderTile, attacker->movesLeft);
                    break;
                }
            } else {
                --damageToAttacker;
                attacker->health -= 1;
                if (attacker->health <= 0) {
                    attackerDestroyed = true;
                    tileMapIn->removeUnit(attacker);
                    break;
                }
            }
        }
    }

    if (!attackerDestroyed) {
        awardCombatXp(attacker, attackerIsRanged ? 2 : 5, defenderOwner, tileMapIn);
        attacker->attacksLeft = std::max(0, attacker->attacksLeft - 1);
        attacker->fortified = false;
        attacker->turnsFortified = 0;
        if (attacker->attacksLeft > 0 || canMoveAfter)
            attacker->movesLeft = std::max(0.0f, attacker->movesLeft - 1.0f);
        else
            attacker->movesLeft = 0.0f;
        attacker->action.clear();
    }
    if (!defenderDestroyed) {
        awardCombatXp(defender, attackerIsRanged ? 2 : 4, attackerOwner, tileMapIn);
    }

    if (defenderDestroyed) {
        if (CivilizationInfo* attCiv = tileMapIn->getCivByOwner(attackerOwner)) {
            if (attCiv->hasPolicy("Honor Complete"))
                attCiv->civStats.gold += static_cast<float>(defenderBaseStrength);
            if (tileMapIn->diplomacy) {
                if (CivilizationInfo* defCiv = tileMapIn->getCivByOwner(defenderOwner))
                    tileMapIn->diplomacy->recordCasualty(defCiv->civName, attCiv->civName, 8);
            }
        }
    }
    if (attackerDestroyed) {
        if (CivilizationInfo* defCiv = tileMapIn->getCivByOwner(defenderOwner)) {
            if (defCiv->hasPolicy("Honor Complete"))
                defCiv->civStats.gold += static_cast<float>(attackerBaseStrength);
            if (tileMapIn->diplomacy) {
                if (CivilizationInfo* attCiv = tileMapIn->getCivByOwner(attackerOwner))
                    tileMapIn->diplomacy->recordCasualty(attCiv->civName, defCiv->civName, 8);
            }
        }
    }

    if (CivilizationInfo* defCiv = tileMapIn->getCivByOwner(defenderOwner);
        defCiv && defCiv->isPlayer) {
        const std::string whatHappened = attackerDestroyed ? " was destroyed while attacking"
                                       : defenderDestroyed ? " has destroyed"
                                                           : " has attacked";
        defCiv->addNotification("An enemy " + attackerName + whatHappened +
                                " our " + defenderName, defLoc);
    }
}

// ------------------------------------------------- everyone else's turn

namespace {

Unit* unitOfOtherOwnerOn(TileMap* tileMap, TileInfo* tile, int owner) {
    if (!tile || !tileMap) return nullptr;
    for (int unitId : tile->unitIds) {
        Unit* unit = UnitRegistry::instance().findById(unitId);
        if (unit && unit->owner != owner && tileMap->areAtWar(owner, unit->owner)) return unit;
    }
    return nullptr;
}

bool isFriendlyTo(const Unit* unit, const TileInfo* tile, const std::string& civName) {
    if (!unit || !tile) return false;
    if (unit->owner == kBarbarianOwner) return tile->owner.empty();
    return !civName.empty() && tile->owner == civName;
}

std::string civNameOf(TileMap* tileMap, int owner) {
    if (!tileMap || owner == kBarbarianOwner) return std::string();
    if (CivilizationInfo* civ = tileMap->getCivByOwner(owner)) return civ->civName;
    return std::string();
}

} // namespace

void Battle::automateMoves(TileMap* tileMapIn, int owner) {
    if (!tileMapIn) return;
    const std::string civName = civNameOf(tileMapIn, owner);
    // fe09351db: a city that is being shot at stops whatever else it was making
    // and raises soldiers - "Archer" for now, since that is the ranged unit the
    // port has. Upstream asks an Automation object to choose; here it is one
    // line in the same place in the turn.
    if (CivilizationInfo* automated = civInfoOf(tileMapIn, owner)) {
        for (const auto& city : automated->Cities) {
            if (!city) continue;
            auto targets = city->getBombardTargets();
            if (!targets.empty()) {
                Unit* best = targets[0];
                for (Unit* candidate : targets)
                    if (candidate && candidate->health < best->health) best = candidate;
                cityAttackUnit(city.get(), best, tileMapIn);
            }
            if (city->health < city->getMaxHealth())
                city->cityBuildings.CurrentBuilding = "Archer";
        }
    }

    // Whoever moves may well not survive it, so the turn is worked through from
    // a list of numbers rather than from the units themselves.
    std::vector<int> ids;
    for (const auto& owned : tileMapIn->units)
        if (owned && owned->owner == owner) ids.push_back(owned->id);

    for (int id : ids) {
        Unit* unit = UnitRegistry::instance().findById(id);
        if (!unit || unit->movesLeft <= 0.0f) continue; // gone, or spent already
        TileInfo* tile = tileMapIn->getTile(unit->x, unit->y);
        if (!tile) continue;


        const Vector2 here((float)unit->x, (float)unit->y);
        // 36c2afd02: what our people can see is the only thing worth falling on.
        // 4e36aa0d5: and of those, only tiles with somebody else standing on them
        // that are not a city centre.
        const std::vector<TileInfo*> viewable = tileMapIn->getTilesViewableTo(owner);
        const auto canBeSeen = [&viewable](TileInfo* candidate) {
            return std::find(viewable.begin(), viewable.end(), candidate) != viewable.end();
        };

        const auto reachable = tileMapIn->getDistanceToTiles(here, unit->movesLeft);
        // 461bea0cb: a hurt unit mends - and rather than standing where it is it
        // looks for ground of its own to do it on, or at least gets off ground
        // that belongs to somebody else.
        auto healUnit = [&](Unit* unit, TileInfo* standingOn) {
            if (!isFriendlyTo(unit, standingOn, civName)) {
                for (const auto& entry : reachable) {
                    TileInfo* candidate = entry.first;
                    if (!candidate || !candidate->unitIds.empty()) continue;
                    if (!isFriendlyTo(unit, candidate, civName)) continue;
                    tileMapIn->moveUnitToTile(unit, candidate, unit->movesLeft);
                    return;
                }
                // Nobody of ours in reach: at least leave ground that is not ours.
                if (!standingOn->owner.empty())
                    for (const auto& entry : reachable) {
                        TileInfo* candidate = entry.first;
                        if (!candidate || !candidate->unitIds.empty()) continue;
                        if (!candidate->owner.empty()) continue;
                        tileMapIn->moveUnitToTile(unit, candidate, unit->movesLeft);
                        return;
                    }
            }
        };

        if (unit->canPromote()) {
            auto promos = unit->availablePromotions();
            if (!promos.empty()) {
                if (unit->health < 60 && std::find(promos.begin(), promos.end(), "Heal Instantly") != promos.end())
                    unit->addPromotion("Heal Instantly");
                else {
                    for (const std::string& p : promos) {
                        if (p != "Heal Instantly") { unit->addPromotion(p); break; }
                    }
                }
            }
        }
        if (unit->hasUnique("Must set up to ranged attack") && !unit->isSetUpForRangedAttack &&
            unit->movesLeft >= 1.0f) {
            unit->isSetUpForRangedAttack = true;
            unit->movesLeft = std::max(0.0f, unit->movesLeft - 1.0f);
            if (unit->movesLeft <= 0.0f) continue;
        }
        if (unit->health < 45 && !unit->isCivilian()) { healUnit(unit, tile); continue; }

        if (unit->isCivilian()) {
            CivilizationInfo* civInfo = civInfoOf(tileMapIn, owner);
            if (!civInfo) continue;
            if (NameEquals(unit->getName(), "Settler")) {
                if (civInfo->canFoundCityAt(here) && tile->canFoundCity()) {
                    civInfo->addCity(here);
                    tileMapIn->removeUnit(unit);
                } else {
                    TileInfo* bestSpot = nullptr;
                    double bestScore = -1.0;
                    for (TileInfo* candidate : tileMapIn->getTilesInDistance(here, 6)) {
                        if (!candidate || !candidate->canFoundCity() || !candidate->unitIds.empty()) continue;
                        if (!civInfo->canFoundCityAt(Vector2((float)candidate->x, (float)candidate->y))) continue;
                        double score = 0.0;
                        for (TileInfo* ring : tileMapIn->getTilesInDistance(Vector2((float)candidate->x, (float)candidate->y), 2)) {
                            if (!ring || !ring->isPassable()) continue;
                            FullStats st = ring->GetTileStats(nullptr);
                            score += st.food * 1.5 + st.production + st.gold * 0.5;
                            if (ring->GetTileResource()) score += 2.0;
                        }
                        if (score > bestScore) { bestScore = score; bestSpot = candidate; }
                    }
                    if (bestSpot)
                        unit->headTowards(tileMapIn, tile, Vector2((float)bestSpot->x, (float)bestSpot->y));
                }
                continue;
            }
            if (NameEquals(unit->getName(), "Worker")) {
                unit->doAutomatedAction(tile);
                continue;
            }
            if (unit->isGreatPerson()) {
                if (NameEquals(unit->getName(), "Great Scientist"))
                    unit->doUnitAction(tile, civInfo, "Discover Technology");
                else if (NameEquals(unit->getName(), "Great Artist"))
                    unit->doUnitAction(tile, civInfo, "Start Golden Age");
                else if (NameEquals(unit->getName(), "Great Merchant"))
                    unit->doUnitAction(tile, civInfo, "Conduct Trade Mission");
                continue;
            }
            continue;
        }

        bool acted = false;
        std::vector<TileInfo*> attackScan;
        if (unit->isRanged()) {
            attackScan = tileMapIn->getTilesInDistance(here, unit->getAttackRange());
        } else {
            for (const auto& entry : reachable) attackScan.push_back(entry.first);
            for (TileInfo* adj : tileMapIn->getTilesInDistance(here, 1)) attackScan.push_back(adj);
        }
        for (TileInfo* target : attackScan) {
            if (!target || target == tile) continue;
            if (!canBeSeen(target)) continue;
            if (target->IsCityCenter()) {
                CityInfo* city = target->GetCity();
                if (!city || !city->civInfo || city->civInfo->civName == civName) continue;
                if (!tileMapIn->areAtWar(owner, city->civInfo->ownerId)) continue;
                if (calculateDamageFromCity(unit, city, target) >= unit->health) continue;
                if (unit->isRanged()) {
                    if (!canReach(unit, target)) continue;
                } else if (TileMap::hexDistance(unit->x, unit->y, target->x, target->y) > 1) {
                    continue;
                }
                attackCity(unit, city, tileMapIn);
                acted = true;
                break;
            }
            Unit* enemy = unitOfOtherOwnerOn(tileMapIn, target, owner);
            if (!enemy) continue;

            if (enemy->isCivilian()) {
                if (TileMap::hexDistance(unit->x, unit->y, target->x, target->y) == 1 && !unit->isRanged()) {
                    attack(unit, enemy, tileMapIn);
                    acted = true;
                    break;
                }
                if (TileMap::hexDistance(unit->x, unit->y, target->x, target->y) > 1) {
                    unit->headTowards(tileMapIn, tile, Vector2((float)target->x, (float)target->y));
                    acted = true;
                    break;
                }
            }

            if (!unit->isRanged() && calculateDamage(enemy, unit, tile) >= unit->health) continue;
            if (!unit->isRanged() &&
                TileMap::hexDistance(unit->x, unit->y, target->x, target->y) > 1) {
                unit->headTowards(tileMapIn, tile, Vector2((float)target->x, (float)target->y));
                if (!UnitRegistry::instance().findById(id)) { acted = true; break; }
                if (!canReach(unit, target)) { acted = true; break; }
            } else if (!canReach(unit, target)) {
                continue;
            }
            attack(unit, enemy, tileMapIn);
            acted = true;
            break;
        }
        if (acted) continue;

        // 4cfbf1817: a soldier with nothing to kill is better standing in one of
        // our cities than wandering, so he makes for whichever one is empty and
        // he can still reach - upstream takes the one with the shortest way there.
        // 4c4abb452: and having set off he does nothing else this turn, which is
        // also what stopped upstream crashing on it.
        if (!tile->IsCityCenter()) {
            if (CivilizationInfo* home = civInfoOf(tileMapIn, owner)) {
                TileInfo* ungarrisoned = nullptr;
                int bestDistance = 0;
                for (const auto& city : home->Cities) {
                    if (!city) continue;
                    TileInfo* centre = tileMapIn->getTile((int)city->cityLocation.x,
                                                          (int)city->cityLocation.y);
                    if (!centre || centre == tile || !centre->unitIds.empty()) continue;
                    if (!reachable.count(centre)) continue; // further than a turn away
                    const int distance = TileMap::hexDistance(unit->x, unit->y, centre->x, centre->y);
                    if (!ungarrisoned || distance < bestDistance) {
                        ungarrisoned = centre;
                        bestDistance = distance;
                    }
                }
                if (ungarrisoned) {
                    unit->headTowards(tileMapIn, tile,
                                      Vector2((float)ungarrisoned->x, (float)ungarrisoned->y));
                    continue;
                }
            }
        }

        // 461bea0cb: a unit still feeling the last fight sits still and mends
        // somewhere better - af47880f4: and not until he is whole again does he
        // go looking for trouble once more.
        if (unit->health < 100) { healUnit(unit, tile); continue; }

        // 889072c72: nothing to hand, so make for the nearest enemy we know of
        // within five tiles and hope to catch him next turn.
        // e1018371b: and a city of somebody else's is worth advancing on as much
        // as a man in the field - upstream asks the one question of both. Walking
        // towards it stops at its walls now that nobody steps into a city that is
        // not theirs, so he arrives beside it and falls on it next turn.
        TileInfo* closest = nullptr;
        for (TileInfo* nearby : tileMapIn->getTilesInDistance(here, 7)) {
            if (!nearby || nearby == tile || !canBeSeen(nearby)) continue;
            if (unitOfOtherOwnerOn(tileMapIn, nearby, owner)) { closest = nearby; break; }
            if (nearby->IsCityCenter()) {
                CityInfo* city = nearby->GetCity();
                if (city && city->civInfo && city->civInfo->civName != civName &&
                    tileMapIn->areAtWar(owner, city->civInfo->ownerId)) {
                    closest = nearby; break;
                }
            }
        }
        if (closest) {
            unit->headTowards(tileMapIn, tile, Vector2((float)closest->x, (float)closest->y));
            continue;
        }

        // 889072c72: and failing that, wander to somewhere it can reach.
        // af47880f4: empty ground only - upstream used to walk onto tiles that
        // already had somebody on them, and lose the unit standing there. This
        // is also why the choices below are filtered before one is picked.
        // e1018371b: upstream now wanders to the very edge of what he can walk
        // rather than anywhere he can reach, so a unit put on the move covers
        // ground instead of shuffling about where it stands; the port keeps the
        // furthest ring it can get to and picks from that.
        std::vector<TileInfo*> choices;
        float furthest = 0.0f;
        for (const auto& entry : reachable) {
            TileInfo* candidate = entry.first;
            if (candidate && candidate != tile && tileMapIn->unitMayEnter(unit, candidate))
                choices.push_back(candidate);
        }
        for (TileInfo* candidate : choices) {
            const auto it = reachable.find(candidate);
            if (it != reachable.end()) furthest = std::max(furthest, it->second);
        }
        for (auto it = choices.begin(); it != choices.end();) {
            const auto found = reachable.find(*it);
            if (found != reachable.end() && found->second < furthest - 0.001f)
                it = choices.erase(it);
            else ++it;
        }
        if (choices.empty()) continue;
        TileInfo* wander = choices[std::rand() % (int)choices.size()];
        tileMapIn->moveUnitToTile(
            unit, wander, std::min(unit->movementCostTo(wander), unit->movesLeft));
    }
}

} // namespace unciv
