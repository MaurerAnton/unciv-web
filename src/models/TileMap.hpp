#pragma once

#include <vector>
#include <memory>
#include <unordered_map>
#include <nlohmann/json.hpp>

#include "models/TileInfo.hpp"
#include "models/Unit.hpp"
#include "models/Vector2.hpp"

namespace unciv {

class CivilizationInfo;
class DiplomacyManager;

// TileMap - matches original project's TileMap class
// 6a2f4a07f: upstream turned the CivilizationInfo.current() static lookups into
// transient pointers from every tile and unit to its owners, so that several
// civilizations could be simulated at once. The port hands CivilizationInfo* and
// TileMap* along as arguments instead, which is why the map, the units and the
// cities take them rather than asking anybody.
class TileMap {
public:
    TileMap() = default;
    TileMap(int width, int height);
    // Units placed by the map are known to the registry by raw pointer, so they
    // have to be taken out of it when the map goes - otherwise it keeps handing
    // out units that no longer exist.
    ~TileMap();
    
    int width = 0;
    int height = 0;
    std::vector<std::unique_ptr<TileInfo>> tiles;
    
    TileInfo* getTile(int x, int y);
    const TileInfo* getTile(int x, int y) const;
    TileInfo* getTileWrap(int x, int y);
    
    static int hexDistance(int x1, int y1, int x2, int y2);
    std::vector<std::pair<int, int>> getNeighbors(int x, int y);
    std::vector<TileInfo*> getTilesInRange(int x, int y, int range);

    // Upstream TileMap.getTilesInDistance - hex ring around a world position.
    std::vector<TileInfo*> getTilesInDistance(Vector2 origin, int distance) const;
    // c274367ab: settlers, workers and starting units are put next to the tile
    // rather than on it, so that nothing ends up stacked on a city centre.
    // Returns the new unit, or null when every neighbouring tile is taken.
    // 541c73a9a: placed for whoever asks - the player by default, the barbarians
    // when kBarbarianOwner is handed over.
    class Unit* placeUnitNearTile(Vector2 position, const std::string& unitName,
                                  int owner = kPlayerOwner);
    // 541c73a9a: a barbarian warrior somewhere nobody can see him gather
    // (upstream GameInfo.placeBarbarianUnit). What can be seen is worked out
    // here, from whoever on the map is not a barbarian himself.
    class Unit* placeBarbarianUnit();
    // Units placed by the map are owned by it.
    std::vector<std::unique_ptr<class Unit>> units;
    // Registered civilizations sharing this map (non-owning; GameInfo owns them).
    std::vector<CivilizationInfo*> civilizations;
    DiplomacyManager* diplomacy = nullptr;

    CivilizationInfo* getCivByOwner(int owner) const;
    CivilizationInfo* getCivByName(const std::string& name) const;
    bool areAtWar(int ownerA, int ownerB) const;
    bool canEnterTerritory(int unitOwner, const std::string& tileOwnerCivName) const;
    // Tiles a specific unit can reach in the current turn with its remaining movement.
    std::unordered_map<TileInfo*, float> getReachableTilesForUnit(const class Unit* unit) const;
    // 064aee2f0: a unit that has spent itself - a settler that founded a city,
    // a great person who has done their work - leaves the map for good.
    void removeUnit(class Unit* unit);
    bool contains(Vector2 position) const;

    // d47d59146: Dijkstra-ish flood from origin. The result maps every tile
    // reached to its distance, capped at maximumMovement.
    std::unordered_map<TileInfo*, float> getDistanceToTiles(Vector2 origin, float maximumMovement) const;

    // 63f24db67: line of sight. Tiles exactly 'distance' away form a ring, and
    // who can be seen from where depends on how high the ground is, so hills and
    // woods decide what a unit standing here actually sees.
    std::vector<TileInfo*> getTilesAtDistance(Vector2 origin, int distance) const;
    // befb0561b: the unit steps from its own tile onto another one; the way there
    // costs it movement (upstream TileInfo.moveUnitToTile).
    bool moveUnitToTile(class Unit* unit, TileInfo* destination, float movementCost);
    // e1018371b: whether this tile is ground this unit may simply step onto. A
    // tile with somebody standing on it is closed, and so is a city that belongs
    // to somebody else - a city has to be taken before anybody walks into it.
    // Upstream asks the unit itself (MapUnit.canMove); the port's units know
    // their side as a number, so the map, which knows what every tile is marked
    // with, answers for them.
    bool unitMayEnter(const class Unit* unit, const TileInfo* tile) const;
    int getTileHeight(const TileInfo* tile) const;
    std::vector<TileInfo*> getViewableTiles(Vector2 position, int sightDistance) const;
    // 36c2afd02: everything the units of one owner can see between them - a civ
    // advances on an enemy only when one of its own can actually see him (upstream
    // CivilizationInfo.getViewableTiles).
    std::vector<TileInfo*> getTilesViewableTo(int owner) const;
    // c56a67211: whether one owner can see a tile at all. Upstream sets
    // TileInfo.explored and dims everything else in WorldTileGroup; whoever draws
    // the map asks this first, since a tile nobody has seen yet holds nothing to
    // draw either.
    bool isVisibleTo(int owner, const TileInfo* tile) const;
    // 8798f0221: which tiles hold a unit of ours with its turn left to spend.
    // The "select next idle unit" button asks this twice - once to pick where to
    // jump, and once to know whether to light itself up at all. Before this the
    // button woke up for the barbarians' idle units as well (a72c1c7d9).
    std::vector<TileInfo*> tilesWithIdleUnits(int owner) const;
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<TileMap> fromJson(const nlohmann::json& j);
};

} // namespace unciv