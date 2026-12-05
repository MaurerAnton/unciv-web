#include "models/TileMap.hpp"
#include "models/DisplayName.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/Unit.hpp"
#include "models/HexMath.hpp"
#include "models/GameBasics.hpp"
#include "models/Battle.hpp"
// 5fa9ad064 / 8116a72fd: what the buildings standing in a city are worth, and
// which of them go when the city falls - asked of Building itself here.
#include "models/Building.hpp"
// c4736f046: the map maker itself is header-only - it is included here so that
// building TileMap.cpp type-checks it (see MapGenerator.hpp).
#include "models/MapGenerator.hpp"
#include <queue>
#include <unordered_map>
#include <algorithm>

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
    int q1 = x1 - (y1 - (y1 & 1)) / 2;
    int r1 = y1;
    int q2 = x2 - (y2 - (y2 & 1)) / 2;
    int r2 = y2;
    
    int dq = std::abs(q1 - q2);
    int dr = std::abs(r1 - r2);
    int ds = std::abs((-q1 - r1) - (-q2 - r2));
    
    return std::max({dq, dr, ds});
}

std::vector<std::pair<int, int>> TileMap::getNeighbors(int x, int y) {
    std::vector<std::pair<int, int>> neighbors;
    
    const int evenQ_dx[6] = {+1, 0, -1, -1, 0, +1};
    const int evenQ_dy[6] = {0, +1, +1, 0, -1, -1};
    const int oddQ_dx[6] = {+1, +1, 0, -1, -1, 0};
    const int oddQ_dy[6] = {0, +1, +1, 0, -1, -1};
    
    const int* dx = (x % 2 == 0) ? evenQ_dx : oddQ_dx;
    const int* dy = (x % 2 == 0) ? evenQ_dy : oddQ_dy;
    
    for (int i = 0; i < 6; ++i) {
        int nx = x + dx[i];
        int ny = y + dy[i];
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
            unit->unitDescription = base->second->unitDescription;
            unit->buildCharges = base->second->buildCharges;
            unit->spreadCharges = base->second->spreadCharges;
            unit->promotions = base->second->promotions;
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
std::vector<TileInfo*> TileMap::getTilesViewableTo(int owner) const {
    std::vector<TileInfo*> viewable;
    for (const auto& ownedTile : tiles) {
        TileInfo* tile = ownedTile.get();
        if (!tile) continue;
        bool seenByOwner = false;
        // 398b612d8: how far the tile sees is how far the unit standing on it
        // can make out - two tiles as a rule, and one less for a siege engine.
        int sightDistance = 2;
        for (int unitId : tile->unitIds) {
            Unit* unit = UnitRegistry::instance().findById(unitId);
            if (unit && unit->owner == owner) {
                seenByOwner = true;
                sightDistance = unit->getVisibilityRange();
                break;
            }
        }
        if (!seenByOwner) continue;
        for (TileInfo* seen : getViewableTiles(Vector2((float)tile->x, (float)tile->y), sightDistance))
            viewable.push_back(seen);
    }
    return viewable;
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
    // c71f32073: a unit told to sleep wakes as soon as it moves - sleep kept it
    // from being picked whenever something wanted doing, and it has plainly
    // been doing something since. Upstream clears the same order for a unit that
    // dug in or set itself up to shoot; nothing in the port digs in yet.
    if (unit->action == "sleep") unit->action.clear();
    return true;
}

bool TileMap::unitMayEnter(const Unit* unit, const TileInfo* tile) const {
    if (!unit || !tile) return false;
    if (!tile->unitIds.empty()) return false;
    // 9c8e173f4: no unit walks on water. Upstream asks whether the ground is of
    // the water kind and whether the unit is one of those that go on land - and
    // every unit there is, is. Ships and the ability to carry them come later.
    if (tile->isWater()) return false;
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
    if (!attacker || !defenderTile || attacker->movesLeft <= 0.0f) return false;
    const int distance = TileMap::hexDistance(attacker->x, attacker->y, defenderTile->x, defenderTile->y);
    // b59e235df: a bow reaches as far as it shoots, not as far as its owner could
    // walk this turn - two tiles for everything in Units.json that carries one.
    // 2d302ea2d: a catapult shoots from afar as well.
    if (attacker->isRanged())
        return distance <= (attacker->range > 0 ? attacker->range : 2);
    return distance <= 1;
}

Battle::ModifierMap Battle::getAttackModifiers(const Unit* attacker, const Unit* defender,
                                               const TileInfo* defenderTile,
                                               bool defenderIsCity) {
    // 2d302ea2d: whatever the attacker carries against the kind of enemy he is
    // facing counts first - a spear against a horse, a catapult against a wall.
    ModifierMap modifiers = getGeneralModifiers(attacker, defender, defenderIsCity);
    if (!attacker || !defenderTile) return modifiers;
    // 9978ec526: only men going in with swords get the better of numbers - and a
    // man on a horse is one of them (2d302ea2d).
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
            if (!unit->isMelee()) continue; // 2d302ea2d
            surrounding++;
            break; // one man to a tile is enough
        }
    }
    if (surrounding > 1) modifiers["Flanking"] = 0.15f;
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

// 17307f16f: the civilization that owns these units. A game in the port has one,
// so every unit of kPlayerOwner belongs to that one; the Barbarians own nothing
// and cannot take a city for anybody.
CivilizationInfo* civInfoOf(TileMap* tileMap, int owner) {
    if (owner == kBarbarianOwner) return nullptr;
    for (const auto& tile : tileMap->tiles)
        if (tile && tile->civInfo) return tile->civInfo;
    return nullptr;
}

// 17307f16f: taking a city - the prize changes hands at half its health, its
// culture is spent and whoever was standing on its tile has gone. Upstream also
// moves the palace out of a captured capital; the port's cities carry no palace
// yet (IsCapital answers for a different reason), so that part waits.
void conquerCity(Unit* attacker, CityInfo* city, TileMap* tileMap) {
    CivilizationInfo* taker = civInfoOf(tileMap, attacker->owner);
    CivilizationInfo* loser = city->civInfo;
    if (!taker || !loser || taker == loser) return;

    std::unique_ptr<CityInfo> taken;
    for (auto it = loser->Cities.begin(); it != loser->Cities.end(); ++it) {
        if (it->get() != city) continue;
        taken = std::move(*it);
        loser->Cities.erase(it);
        break;
    }
    if (!taken) return;

    // b5adf08db: a city taken by force used to arrive with more people placed
    // than it has souls, and began its new life earning yields for men who were
    // not there. It puts off the surplus before it changes hands - specialists
    // first, then the worst-worked field (44be2b6d6).
    // 6934ed0b0: it has to be here, while the fields still answer to the city.
    // Said after the hand-over, the asking found nobody to send home and came
    // to nothing, which is why upstream moved the call up.
    city->unassignExtraPopulation();

    // Its tiles go with it - the ring it first claimed is the new owner's.
    for (TileInfo* tile : tileMap->getTilesInDistance(city->cityLocation, 1)) {
        if (!tile) continue;
        tile->owner = taker->civName;
        tile->civInfo = taker;
    }
    city->civInfo = taker;
    city->cultureStored = 0;
    city->tilesClaimed = 0;
    city->health = city->getMaxHealth() / 2; // cities recover to half health

    // 8116a72fd: a national wonder belongs to a nation, not to its walls, and
    // cannot be made to serve another - whatever of that kind stood in the city
    // goes when it changes hands. Upstream asks which buildings must be standing
    // in every city before one may be built anywhere, which is what a national
    // wonder is; the port's own files say so with a flag instead, so both are
    // asked after and the wonder is torn down either way.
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

    // af8b30778: the borders it had earned before are gone with the conquest, so
    // whatever its citizens were working out there is no longer theirs - each of
    // them is put back to work inside the new walls.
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
        for (int unitId : cityTile->unitIds) {
            Unit* standing = UnitRegistry::instance().findById(unitId);
            if (standing && standing != attacker) tileMap->removeUnit(standing);
        }
        // 7ff81ac90: whoever took the city walks in and stands in it - the same
        // move a man makes onto ground he has just cleared of its defender, only
        // onto the city centre itself.
        tileMap->moveUnitToTile(attacker, cityTile, static_cast<float>(attacker->movesLeft));
    }

    taker->addNotification("We have conquered the city of " + city->Name + "!",
                           city->cityLocation);
    // 3eaf1afef: taking somebody's last city is not always the end of them - a
    // settler abroad can start again, and then there is nothing to announce.
    if (loser->IsDefeated())
        taker->addNotification("The " + loser->civName + " civilization has been destroyed!");
}

void Battle::attackCity(Unit* attacker, CityInfo* city, TileMap* tileMapIn) {
    if (!attacker || !city || !tileMapIn || !city->civInfo || attacker == nullptr) return;
    TileInfo* cityTile = tileMapIn->getTile(static_cast<int>(city->cityLocation.x),
                                            static_cast<int>(city->cityLocation.y));
    if (!cityTile) return;
    // e1018371b: a city is somebody's as much as a unit is, so whoever owns it
    // hears what became of it - and a city is named on its own in the message
    // rather than as though it were a unit of theirs (" Babylon", not "our
    // Babylon"), which is what this commit put right upstream.
    const std::string attackerName = attacker->getName();
    const std::string cityName = city->Name;
    CivilizationInfo* held = city->civInfo;

    int damageToCity = calculateDamageToCity(attacker, city, cityTile);
    int damageToAttacker = calculateDamageFromCity(attacker, city, cityTile);

    // Close quarters again: a point lands on one side or the other until one of
    // them cannot take any more. Upstream wrote the same loop for two units and
    // simply substituted the city for the defender.
    while (damageToCity + damageToAttacker > 0) {
        if (std::rand() % (damageToCity + damageToAttacker) < damageToCity) {
            --damageToCity;
            city->health -= 1;
            if (city->health < 1) { city->health = 1; break; }
        } else {
            --damageToAttacker;
            attacker->health -= 1;
            if (attacker->health <= 0) { tileMapIn->removeUnit(attacker); break; }
        }
    }

    // 17307f16f: a city holding on by its last point, and a foot soldier at its
    // gate, changes hands.
    // 2d302ea2d: whoever rides in may take a city as well as whoever walks in.
    const bool cityFell = city->health <= 1 && attacker->health > 0 && attacker->isMelee();
    if (cityFell) conquerCity(attacker, city, tileMapIn);
    // Somebody has to be there to take it: upstream's barbarians hold no cities
    // of their own either, so a wall they bring down stays down rather than
    // changing hands.
    const bool cityTaken = cityFell && city->civInfo != held;

    if (held && held == civInfoOf(tileMapIn, kPlayerOwner)) {
        const std::string whatHappened = attacker->health <= 0 ? " was destroyed while attacking"
                                       : cityTaken            ? " has destroyed"
                                                              : " has attacked";
        held->addNotification("An enemy " + attackerName + whatHappened + " " + cityName,
                              city->cityLocation);
    }

    // The attacker moves onto the ground it fought for, and the fight was his
    // whole turn - afa647874: unless he rode in on a horse, in which case he has
    // a step of his turn left of it.
    if (attacker->health > 0)
        attacker->movesLeft = attacker->hasUnique("Can move after attacking")
                                  ? std::max(0.0f, attacker->movesLeft - 1.0f)
                                  : 0.0f;
    attacker->action.clear();
}

void Battle::attack(Unit* attacker, Unit* defender, TileMap* tileMapIn) {
    if (!attacker || !defender || !tileMapIn || attacker == defender) return;
    TileInfo* attackerTile = tileMapIn->getTile(attacker->x, attacker->y);
    TileInfo* defenderTile = tileMapIn->getTile(defender->x, defender->y);
    if (!attackerTile || !defenderTile) return;
    // 889072c72: whoever was attacked hears about it, by the name of the unit
    // that hit him - read now, while both sides are still around to be named.
    const std::string attackerName = attacker->getName();
    const std::string defenderName = defender->getName();

    // 7ff9f1794: whoever is being attacked gets the help of his own ground.
    int damageToDefender = calculateDamageToDefender(attacker, defender, defenderTile);
    // abaf39a15: whoever only shoots from afar is not hurt by it.
    int damageToAttacker = calculateDamageToAttacker(attacker, defender, attackerTile);

    // 2d302ea2d: a catapult shoots and is not shot back at either.
    if (attacker->isRanged()) {
        // An archer shoots and is not shot back at - the defender's own damage
        // only counts in a fight at close quarters.
        defender->health -= damageToDefender;
        if (defender->health <= 0) {
            tileMapIn->removeUnit(defender);
            tileMapIn->moveUnitToTile(attacker, defenderTile, attacker->movesLeft);
        }
    } else {
        // Close quarters: a point of damage lands on one side or the other until
        // one of them has none left. Upstream asks for the tile again every
        // round; here the tile of each unit is the one it stood on.
        if (attackerTile != defenderTile)
            attackerTile = attacker->headTowards(tileMapIn, attackerTile,
                                                 Vector2((float)defenderTile->x, (float)defenderTile->y));
        while (damageToDefender + damageToAttacker > 0) {
            if (std::rand() % (damageToDefender + damageToAttacker) < damageToDefender) {
                --damageToDefender;
                defender->health -= 1;
                if (defender->health <= 0) {
                    tileMapIn->removeUnit(defender);
                    // The ground the dead unit stood on is taken by the winner.
                    tileMapIn->moveUnitToTile(attacker, defenderTile, attacker->movesLeft);
                    break;
                }
            } else {
                --damageToAttacker;
                attacker->health -= 1;
                if (attacker->health <= 0) {
                    tileMapIn->removeUnit(attacker);
                    break;
                }
            }
        }
    }

    // 889072c72: once the dust has settled, whoever owned the unit that was
    // attacked is told what became of it.
    const bool attackerDestroyed = attacker->health <= 0;
    const bool defenderDestroyed = defender->health <= 0;
    if (defenderTile->civInfo && defender->owner == kPlayerOwner) {
        const std::string whatHappened = attackerDestroyed ? " was destroyed while attacking"
                                       : defenderDestroyed ? " has destroyed"
                                       : " has attacked";
        defenderTile->civInfo->addNotification("An enemy " + attackerName + whatHappened +
                                               " our " + defenderName);
    }

    // Fighting costs the turn, win or lose - afa647874: except for a man on a
    // horse, who rides on after the charge and keeps whatever he still has left
    // of his turn less the one step the fight itself took.
    attacker->movesLeft = attacker->hasUnique("Can move after attacking")
                              ? std::max(0.0f, attacker->movesLeft - 1.0f)
                              : 0.0f;
    attacker->action.clear();
}

// ------------------------------------------------- everyone else's turn

namespace {

// The first unit standing on a tile that belongs to somebody other than 'owner'.
Unit* unitOfOtherOwnerOn(TileInfo* tile, int owner) {
    if (!tile) return nullptr;
    for (int unitId : tile->unitIds) {
        Unit* unit = UnitRegistry::instance().findById(unitId);
        if (unit && unit->owner != owner) return unit;
    }
    return nullptr;
}

// 461bea0cb: ground a hurt unit would rather mend on. Upstream compares the name
// of the civilization the tile belongs to with the one the unit belongs to; the
// port's units know their owner as a number, so the barbarians - who hold no
// ground anywhere - treat anything unclaimed as home.
bool isFriendlyTo(const Unit* unit, const TileInfo* tile, const std::string& civName) {
    if (!unit || !tile) return false;
    if (unit->owner == kBarbarianOwner) return tile->owner.empty();
    return !civName.empty() && tile->owner == civName;
}

// Whoever plays against the barbarians - their name is what the tiles around the
// capital are marked with.
std::string civNameOf(TileMap* tileMap, int owner) {
    if (owner == kBarbarianOwner) return std::string();
    for (const auto& owned : tileMap->tiles)
        if (owned && owned->civInfo) return owned->civInfo->civName;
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
    if (CivilizationInfo* automated = civInfoOf(tileMapIn, owner))
        for (const auto& city : automated->Cities)
            if (city && city->health < city->getMaxHealth())
                city->cityBuildings.CurrentBuilding = "Archer";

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

        // 541c73a9a: a unit too hurt to be of use does nothing else.
        if (unit->health < 50) { healUnit(unit, tile); continue; }

        // 8268c0c56: upstream's settlers used to ask every tile within five for
        // its worth before moving one step, and spent most of a turn doing it.
        // The port's settler founds where it stands if it may, which is the shape
        // of the same decision without the search.
        // bfe43b67c: civilians have their own work to do, and a turn spent
        // founding a city or building an improvement is not spent charging at
        // whoever is nearest. The port only ever automates the barbarians, who
        // raise neither, so this is the shape of the rule rather than something
        // that happens in a game today.
        // ec760e660 and 3cd21c4b8: upstream's settler looked no further than five
        // tiles for somewhere to build, and crashed when every one of them was
        // spoken for - it now widens the search to everything the civilization
        // can see, and gives up quietly when there is nothing even there. The
        // port's settler founds where it stands, so neither fix has anywhere to
        // go. d3799a0c6: and when there is nowhere to build within five tiles he
        // walks to the edge of what he can reach and tries again from there,
        // which the port has no room for either.
        if (unit->isCivilian() && tile->civInfo) {
            CivilizationInfo* civInfo = tile->civInfo;
            if (NameEquals(unit->getName(), "Settler")) {
                if (civInfo->canFoundCityAt(here)) {
                    civInfo->addCity(here);
                    tileMapIn->removeUnit(unit); // the settler is spent founding
                }
                continue;
            }
            if (NameEquals(unit->getName(), "Worker")) {
                unit->doAutomatedAction(tile);
                continue;
            }
        }

        bool acted = false;
        for (const auto& entry : reachable) {
            TileInfo* target = entry.first;
            if (!target || target == tile) continue;
            if (!canBeSeen(target)) continue;
            // e1018371b: a city centre counts as an enemy standing there -
            // upstream's "attackable enemy" is anything on the tile that is not
            // ours, a unit of another side or a city of another side, and this
            // commit is the one that let automated units take cities instead of
            // walking round them. Ours are not ours to fall on.
            if (target->IsCityCenter()) {
                CityInfo* city = target->GetCity();
                if (!city || !city->civInfo || city->civInfo->civName == civName) continue;
                // 541c73a9a: there is no glory in an attack that would be the
                // death of the one making it.
                if (calculateDamageFromCity(unit, city, target) >= unit->health) continue;
                if (unit->isRanged()) {
                    if (!canReach(unit, target)) continue; // too far to shoot at
                } else if (TileMap::hexDistance(unit->x, unit->y, target->x, target->y) > 1)
                    continue; // a man on foot has to stand beside the wall first
                attackCity(unit, city, tileMapIn);
                acted = true;
                break;
            }
            Unit* enemy = unitOfOtherOwnerOn(target, owner);
            if (!enemy) continue;

            // 541c73a9a: civilians are run over rather than fought.
            if (enemy->isCivilian()) {
                if (enemy->owner == kPlayerOwner && target->civInfo)
                    target->civInfo->addNotification("Our " + enemy->getName() +
                                                     " was destroyed by an enemy " +
                                                     unit->getName() + "!");
                tileMapIn->removeUnit(enemy);
                if (TileMap::hexDistance(unit->x, unit->y, target->x, target->y) > 1)
                    unit->headTowards(tileMapIn, tile, Vector2((float)target->x, (float)target->y));
                acted = true;
                break;
            }

            // 541c73a9a: there is no glory in an attack that would be the death
            // of the one making it.
            if (calculateDamage(enemy, unit, tile) >= unit->health) continue;
            // fe09351db: a man with a bow stands where he is and shoots what he
            // can reach - closing in is what a man with a spear does.
            if (!unit->isRanged() && // 2d302ea2d
                TileMap::hexDistance(unit->x, unit->y, target->x, target->y) > 1)
                unit->headTowards(tileMapIn, tile, Vector2((float)target->x, (float)target->y));
            else if (unit->isRanged() && !canReach(unit, target))
                continue; // too far to shoot at from here, and he will not walk
            if (!UnitRegistry::instance().findById(id)) break;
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
        for (TileInfo* nearby : tileMapIn->getTilesInDistance(here, 5)) {
            if (!nearby || nearby == tile || !canBeSeen(nearby)) continue;
            if (unitOfOtherOwnerOn(nearby, owner)) { closest = nearby; break; }
            if (nearby->IsCityCenter()) {
                CityInfo* city = nearby->GetCity();
                if (city && city->civInfo && city->civInfo->civName != civName) {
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
            if (candidate && candidate != tile && candidate->unitIds.empty() &&
                candidate->isPassable())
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
