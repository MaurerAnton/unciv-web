#pragma once

#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include <nlohmann/json.hpp>

#include "models/Vector2.hpp"
#include "models/CityBuildings.hpp"
#include "models/CityPopulation.hpp"
#include "models/TileInfo.hpp"
#include "models/FullStats.hpp"

namespace unciv {

class CivilizationInfo;

// CityInfo - matches the original project's CityInfo class
class CityInfo {
public:
    Vector2 cityLocation;
    std::string Name;

    CityBuildings cityBuildings;
    // ec5a20185 folded CityPopulation into CityInfo - the division was arbitrary.
    // CityPopulation is still around for save compatibility and its own screens.
    CityPopulation cityPopulation;
    int population = 1;
    int foodStored = 0;

    int cultureStored = 0;
    int tilesClaimed = 0;

    // 0959cc3b6: a city can be put to the torch by the hand that holds it - a man
    // decides his own city is not worth keeping. While it burns it loses a soul a
    // turn, and when the last of them is gone the city is simply not there.
    bool isBeingRazed = false;
    // Set on the turn the burning finishes; whoever walks the cities this turn
    // strikes it from the list then.
    bool razedToTheGround = false;

    // 17307f16f: a city can be fought over and taken now, so it carries health of
    // its own - 200 of it, which is what getMaxHealth says it is made whole at.
    // A unit is measured in hundredths, a city in these.
    int health = 200;
    // Whether this city has already fired its ranged bombardment this turn.
    bool hasAttackedThisTurn = false;
    // Original capital tracking for Domination victory.
    bool isOriginalCapital = false;
    std::string originalOwner;

    // 453e25ffe: the ring a city owns is remembered here, by the city, rather
    // than by the tiles themselves - upstream used to ask a tile which city was
    // working it (TileInfo.workingCity) and had to keep the two in step. The
    // original keeps them in a LinqCollection<Vector2>; here a plain vector is
    // used since Vector2 is a value type.
    std::vector<Vector2> CityTileLocations;

    static const std::vector<std::string> CityNames;

    // The civilization this city belongs to (upstream: transient civInfo)
    CivilizationInfo* civInfo = nullptr;

    CityInfo();
    CityInfo(CivilizationInfo* civInfo, Vector2 cityLocation);

    // Upstream getTilesInRange - every tile within 3 of the city that this
    // civilization owns (214f64eff replaced the CityTileLocations list with tile
    // ownership).
    std::vector<TileInfo*> GetTilesInRange() const;
    // Older name kept for the callers that still think in owned tile lists.
    std::vector<TileInfo*> GetCityTiles() const;
    // Upstream CityInfo.getTile - the tile the city itself stands on.
    TileInfo* GetTile() const;
    bool IsCapital() const;
    // 68b64ca66: whether anybody is standing in the city - a unit is known by
    // the tile it stands on, so the field under the city itself is asked.
    bool HasGarrison() const;
    // Whether a network of tiles reaches the capital (7a4b0232a). 45869c5a0
    // 2ab4e406a: upstream's cities used to set their own people to work tiles
    // further away than three, which nobody could work at all, and the commit
    // both stops them choosing such ground and sends home anybody already
    // standing on it. Here a tile gives its yields to the city it belongs to and
    // the city never looks beyond three tiles around itself, so there is no such
    // posting to undo.
    // made the kind of connection explicit: a road link earns trade route gold,
    // a railroad link also gives the production bonus.
    bool IsConnectedToCapital(RoadStatus roadType) const;
    bool IsConnectedToCapital() const; // any kind of connection
    bool HasTileLocation(const Vector2& location) const;

    // 17307f16f: the health a repaired city is brought back to.
    int getMaxHealth() const;
    // The strength of its own walls and people.
    int getStrengthForCombat() const;
    int getRangedStrength() const;
    std::vector<class Unit*> getBombardTargets() const;

    std::vector<std::string> GetLuxuryResources() const;
    // 48f56e2e8: every resource the city works and how many of each - the cities
    // of a civilization together make up its resources.
    std::unordered_map<const TileResource*, int> GetCityResources() const;
    int GetWorkingPopulation() const;
    int GetFreePopulation() const;
    int GetSpecialistCount() const;
    // d81cb8cda: great person points this city earned this turn.
    FullStats GetGreatPersonPoints() const;
    // 42e6ab1c6: the turn the city last handed its points over. The pool is fed
    // once a turn and not twice.
    int greatPersonPointsHandedOverOnTurn = -1;
    bool HasNonWorkingPopulation() const;
    FullStats getCityStats() const;

    // d81cb8cda: citizens may be assigned as specialists rather than put to work
    // on a tile - each kind gives a bigger yield than an idle citizen does.
    FullStats specialists;
    // 7b0b0b2f3: specialists belong to the building that slots them - a
    // university's scientists, a bank's merchants - so the city remembers how
    // many each building holds. Specialists nobody has claimed a building for
    // stay in 'specialists' above, which is what older saves carry.
    std::unordered_map<std::string, FullStats> buildingsSpecialists;
    FullStats GetSpecialists() const;

    // Culture needed for the next border growth (civ v math, civilization.wikia)
    int getCultureToNextTile() const;
    // fd5aaaeee: the tile a city is saving up for is worth knowing on its own -
    // upstream marks it on the map - so the choosing answers that question and
    // addNewTile only pays for it.
    TileInfo* getNextTileToExpandTo() const;

    // 571000171: a field may be bought outright instead of waited for - the
    // gold is handed over there and then and the field is ours on the spot.
    // Upstream asks for this from the city screen, which here has no button to
    // press yet, so it waits for a front end to call it.
    bool canBuyTile(const TileInfo* tile) const;
    bool buyTile(TileInfo* tile);
    // 571000171: what a field costs to buy: fifty gold for every ring beyond
    // the city's own, and five more for each field past the seven a new city
    // starts with. Nothing knocks anything off it.
    int getGoldCostOfTile(const TileInfo* tile) const;
    // Toggle whether a citizen works a specific tile in range.
    bool toggleWorkTile(TileInfo* tile);
    // Add or remove a specialist in a building that provides specialist slots.
    bool assignSpecialist(const std::string& buildingName, const std::string& statType, int delta);

    // 7b2bf48e0: a city that is struck from the world leaves its mark on the
    // ground it stood on. Upstream wrote this line into a destroyCity of its
    // own, which also takes the city off the list and hands its fields back;
    // the port takes a city off the list in CivilizationInfo::EndTurn and gives
    // no ground back, so this is that one line, called from there.
    void destroyCity();

    // Food needed to grow to the next citizen (civ v math, civilization.wikia)
    int FoodToNextPopulation() const;
    // b6f31af5a: this city's own contribution to happiness. It has to be asked
    // for separately because the civilization-wide happiness decides how much
    // food a city produces.
    int GetCityHappiness() const;
    // c50a919e2: happiness is reckoned out loud, entry by entry - what the city
    // itself costs, what its people cost, what its policies and its buildings
    // give back - so that the city screen can say where the number comes from
    // instead of only what it is. Reckoned again every time it is asked for.
    mutable std::unordered_map<std::string, float> happinessList;
    // ede3a92c4: the city stats are needed several times per turn (and even
    // more often while drawing the city screen), so they are worked out once
    // and cached here. getCityStats simply hands them out.
    FullStats cityStats;
    void updateCityStats();
    // Named abilities granted by buildings standing in this city.
    std::vector<std::string> GetBuildingUniques() const;
    bool HasBuildingUnique(const std::string& unique) const;

    // Returns the stats the city produced this turn - including any
    // production that was converted into gold or science (65bff0790).
    FullStats NextTurn();
    void AutoAssignWorker();
    // 0959cc3b6: gives up the fields there is nobody left to work.
    // 44be2b6d6: and the specialists too - they go before any field does.
    // b5adf08db: a city changing hands wants this before it changes, not after.
    void unassignExtraPopulation();
    double rankTile(const TileInfo* tile) const;

    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<CityInfo> fromJson(const nlohmann::json& j);

private:
    void addNewTile();
};

} // namespace unciv
