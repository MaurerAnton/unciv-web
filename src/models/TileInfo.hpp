#pragma once

#include <string>
#include <vector>
#include <memory>
#include <nlohmann/json.hpp>

#include "models/FullStats.hpp"
#include "models/Enums.hpp"

namespace unciv {

class CivilizationInfo;
class CityInfo;
class TileResource;
class TileImprovement;

// TileInfo - matches original project's TileInfo class
class TileInfo {
public:
    TileInfo() = default;
    TileInfo(int x, int y);
    
    int x = 0, y = 0;
    std::string terrain = "TERRAIN_OCEAN";
    std::string feature = "FEATURE_NONE";
    std::string resource = "RESOURCE_NONE";
    bool resourceRevealed = false;
    std::string improvement = "IMPROVEMENT_NONE";
    std::string improvementInProgress;
    int turnsToImprovement = 0;
    // Owning civilization name (upstream TileInfo.Owner). Empty means unowned.
    std::string owner;
    // Name of the city working this tile (upstream TileInfo.WorkingCity);
    // empty means no citizen is assigned here, which is what IsWorked used to be.
    std::string workingCity;
    // The civilization whose map this tile belongs to (transient, like upstream's
    // UnCivGame.Current.civInfo lookup the original performs).
    CivilizationInfo* civInfo = nullptr;
    std::vector<int> unitIds;
    bool hasRiver = false;
    // Upstream TileInfo.roadStatus (2f9d6af69)
    RoadStatus roadStatus = RoadStatus::None;
    bool hasRoad() const { return roadStatus >= RoadStatus::Road; }
    bool hasRailroad() const { return roadStatus == RoadStatus::Railroad; }
    
    // Methods
    // upstream TileInfo lookups
    class Terrain* GetBaseTerrain() const;
    class Terrain* GetTerrainFeature() const;
    class Terrain* GetLastTerrain() const;
    // 7ff9f1794: the ground itself helps whoever is being attacked - hills and
    // woods a quarter again, marshes and flood plains rather less. Added to
    // whatever the base terrain gives.
    float getDefensiveBonus() const;
    TileResource* GetTileResource() const;
    TileImprovement* GetTileImprovement() const;
    CityInfo* GetCity() const;
    bool IsCityCenter() const;
    // effe3b55d: whether something is standing here that still has a turn in it
    // - a worker busy with an improvement is not idle.
    // a72c1c7d9: idle units of one owner only - "select next idle unit" used to
    // stop on the barbarians' as well. 0 is the player, see kPlayerOwner in
    // Unit.hpp, which this header may not pull in.
    bool HasIdleUnit(int owner = 0) const;
    // 3f20e9b82: a worker standing here is what makes the improvement progress.
    bool HasWorker() const;
    // Whether a citizen of the working city is assigned to this tile.
    bool IsWorked() const { return !workingCity.empty(); }
    // 9d3fd22d1: a tile nobody has laid eyes on yet stays black - it is drawn as
    // nothing but darkness until somebody sees it (63f24db67 says who sees what).
    // cb381ec82 made the explored tiles of a civilization a set, since asking a
    // list whether it holds a tile takes as long as the list is long; the port's
    // tiles carry the answer on themselves (9816cd57d also moved that record onto
    // the civilization, see below), so one look-up is all it costs either way.
    // 9816cd57d moved the record of what has been seen onto the civilization
    // (CivilizationInfo.exploredTiles); the port keeps it on the tile, which is
    // the same answer for a game with one player, and the render layer reads it
    // from here.
    // fdd948153: the fog stopped being a dark veil laid over ground nobody has
    // seen and became crosshatching instead - another way of saying "not looked
    // at yet", and nothing the model ever needs to be told about.
    bool explored = false;
    bool HasViewableResource() const;

    FullStats GetTileStats() const;
    // 86d837802: the stats depend on who asks - a jungle tile only pays science
    // to a city that owns a university, so a tile may be rated for a city it is
    // not worked by yet.
    FullStats GetTileStats(const CityInfo* city) const;
    bool CanBuildImprovement(TileImprovement* improvement) const;
    // 561fd417e: asked by name, for a worker that only knows what it wants to
    // build and not the improvement itself.
    bool CanBuildImprovement(const std::string& improvementName) const;
    // befb0561b: a tile that already carries an improvement needs no worker -
    // asked by the automated worker before it sets off (upstream's "improvement
    // is null", which the port spells IMPROVEMENT_NONE).
    bool IsImproved() const;
    void StartWorkingOnImprovement(TileImprovement* improvement);
    // Start a synthetic feature removal action ("Remove Forest", "Remove Jungle", "Remove Marsh").
    void StartRemovingFeature(const std::string& actionName, const CivilizationInfo* civ);
    // Check whether a specific civilization can build an improvement (or remove a feature) here.
    bool CanBuildImprovementFor(const std::string& improvementName, const CivilizationInfo* civ) const;
    // b6d235a4d: one turn of work spent here - what used to be part of
    // NextTurn, now done by the worker standing on the tile (Unit's post-turn
    // action), so that only units actually on the tile make it progress.
    void workOnImprovement();
    void StopWorkingOnImprovement();
    void NextTurn();
    std::string toString() const;

    float getMovementCost() const;
    bool isPassable() const;
    bool isWater() const;
    bool canFoundCity() const;
    std::vector<std::pair<int, int>> getNeighbors() const;
    // e9c69eed6: the same ring around this very tile - everything within
    // 'distance' steps of it. Upstream asks TileMap for it with this tile's own
    // position; asking the tile reads better where the tile is what is at hand.
    // e9c69eed6 (and 23bd52fc6 for every other caller): distance is asked around
    // a tile rather than around the whole map, which is what upstream settled on.
    std::vector<TileInfo*> getTilesInDistance(int distance) const;
    
    // Upstream DecimalFormat("0.#") for movement numbers (d47d59146)
    static std::string formatMovement(float value);

    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<TileInfo> fromJson(const nlohmann::json& j);
};

} // namespace unciv