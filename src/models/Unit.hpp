#pragma once

#include <map>
#include <string>
#include <vector>
#include <memory>
#include <nlohmann/json.hpp>

#include "models/ICivilopedia.hpp"
#include "models/IConstruction.hpp"
#include "models/Vector2.hpp"

namespace unciv {

class TileInfo;

// 064aee2f0: one thing a unit can be told to do where it stands. Upstream hands
// these out as buttons (UnitActions); the port keeps the two halves - whether it
// can be done here, and doing it - so that any front end can ask.
struct UnitAction {
    std::string name;
    bool enabled = true;
};

// bd1a191b1: upstream sorts every unit into one of these - whether it can fight
// at all, and whether it does so from afar. The port already uses UnitType for
// something else (settler, worker, great scientist), so this is its own thing.
enum class UnitCategory {
    Civilian,
    Melee,
    Ranged,
    // 2d302ea2d: "shoots from afar" stops being enough of a description once
    // horse and catapult arrive - upstream splits its UnitType into Melee,
    // Archery (which the port has always called Ranged), Mounted and Siege. What
    // they all mean for a fight is answered by Unit::isMelee and Unit::isRanged.
    Mounted,
    Siege
};

// 2d302ea2d: the sort a unit belongs to is written in Units.json the way
// upstream spells it, and read back here.
UnitCategory unitCategoryFromName(const std::string& name);

// bd1a191b1: the outcome of a fight worked out before it is fought, which is
// what upstream's battle table shows. Health here is 0-100 where upstream keeps
// it at 0-10, so all of these numbers are ten times the original ones.
struct BattlePreview {
    // false when there is no fight to show - no unit picked, or nothing standing
    // on the tile that could be fought.
    bool valid = false;
    // e5e0c5daa: the battle table names both sides, and it used to name the
    // attacker twice - so who is defending is kept here too.
    std::string attackerName;
    std::string defenderName;
    int attackerHealth = 100;
    int attackerHealthAfter = 100;
    int damageToAttacker = 0;
    int defenderHealth = 100;
    int defenderHealthAfter = 100;
    int damageToDefender = 0;
    float attackerStrength = 0.0f;
    float defenderStrength = 0.0f;
    std::map<std::string, float> attackerModifiers;
    std::map<std::string, float> defenderModifiers;
};

// 541c73a9a: upstream adds a second civilization - the Barbarians - whose units
// roam the map and fall on whatever they find. A game in the port has one
// civilization, so who a unit belongs to is a number instead: the player's units
// are kPlayerOwner, and anything raised by placeBarbarianUnit is kBarbarianOwner.
// 42ed4e574: upstream keeps the civilizations in a list where the first is the
// player and the second the Barbarians, with everyone else after them - which is
// exactly this numbering.
constexpr int kPlayerOwner = 0;
constexpr int kBarbarianOwner = 1;

// 895331e3f: the remains of whoever came before lie on the ground rather than in
// anything anybody built, so TileImprovements.json carries them like any other
// improvement - under this name.
constexpr const char* kAncientRuinsImprovement = "IMPROVEMENT_ANCIENT_RUINS";

// Unit model - matches original project's Unit class
class Unit : public ICivilopedia, public IConstruction {
public:
    Unit() = default;
    Unit(const std::string& type, int owner, int x, int y);
    
    std::string type;
    int id = -1;
    // 541c73a9a: see kPlayerOwner / kBarbarianOwner above. Two units whose
    // numbers differ are enemies, whether or not either of them is the player's.
    int owner = -1;
    int x = 0, y = 0;
    int health = 100;
    int maxHealth = 100;
    // 6e2eaa20a: upstream drew the wounded red over the unit itself, a bar of how
    // much life is left in him. There are no units drawn in the port, so the
    // number above is all there is to look at.
    int level = 1;
    // 2605ce6b7: upstream stops experience from barbarians once a unit has earned
    // thirty of it, so that the camp outside the border cannot be farmed for
    // promotions. Nothing here hands out experience for a fight yet - the numbers
    // a building gives a new unit (xpForNewUnits in Buildings.json) are all a
    // unit in the port ever earns - so the rule waits for that:
    // TODO(2605ce6b7): needs experience to be awarded in Battle.hpp.
    int experience = 0;
    // d47d59146: remaining movement is fractional (roads cost 1/3, rails 1/10).
    float movesLeft = 2;
    // 8b748384a: what it costs this unit to step onto a tile. It is the tile
    // that decides, except for what the unit does about it.
    float movementCostTo(const TileInfo* tile) const;
    int maxMoves = 2;
    bool canAttack = true;
    bool canMove = true;
    bool fortified = false;
    bool embarked = false;
    // Remaining attacks this turn (1 normally, 2 with Blitz / Logistics).
    int attacksLeft = 1;
    // Consecutive turns spent fortified (max 2: +20% / +40% defense).
    int turnsFortified = 0;
    // Siege units with "Must set up to ranged attack" must spend 1 move setting up.
    bool isSetUpForRangedAttack = false;
    int sight = 2;
    std::vector<std::string> requiredTech;
    // f30ade602: a unit is something a city builds, so it carries the same
    // numbers a building does - what it costs to build and to buy.
    int cost = 0;
    int faithCost = 0;
    int hurryCostModifier = 0;
    // Upstream movement is how far the unit can go each turn.
    int movement = 2;
    // befb0561b: what the unit has been told to do - "moveTo x,y" while it is on
    // its way somewhere, "automation" for a worker that picks its own work.
    // The port keeps this on the unit itself, where upstream's MapUnit has it.
    std::string action;
    // Special units - great people - cannot be built in a city at all.
    bool unbuildable = false;
    // 8b748384a: abilities written on the unit itself - a scout walks through
    // hills as if they were flat ground, a chariot archer both gives up the
    // shelter of the ground and finds rough going slow.
    std::vector<std::string> uniques;
    // 833760ab3: everything a unit can do - what its kind was born to, and what
    // the promotions it carries taught it - used to be gathered afresh every time
    // anybody asked, and upstream found that gathering was most of what a turn
    // cost. It is gathered once now and kept on the unit (upstream calls it
    // MapUnit.tempUniques), and gathered again whenever what feeds it changes.
    std::vector<std::string> tempUniques;
    void updateUniques();
    // The gathered list is what the unit is asked about. Before anything has been
    // gathered - while its numbers are still being read out of Units.json - what
    // is written on it is the same answer, so nothing asks in vain.
    const std::vector<std::string>& getUniques() const;
    bool hasUnique(const std::string& unique) const;
    // 398b612d8: how many tiles the unit can make out around it - two for most,
    // and one fewer for those whose eyes are on the road ahead only.
    int getVisibilityRange() const;
    int getAttackRange() const;
    int getMaxAttacks() const;
    int GetMaxMovement() const;
    // Experience and promotions (2605ce6b7, 833760ab3).
    int xpForNextLevel() const;
    bool canPromote() const;
    std::vector<std::string> availablePromotions() const;
    bool addPromotion(const std::string& promotionName);
    // Unit upgrades (1b2fa7317).
    int getUpgradeCost(const class CivilizationInfo* civInfo) const;
    bool canUpgrade(const TileInfo* tile, const class CivilizationInfo* civInfo) const;
    bool upgrade(TileInfo* tile, class CivilizationInfo* civInfo);
    // Worker improvement list and manual build start.
    std::vector<std::string> getAvailableImprovements(const TileInfo* tile,
                                                      const class CivilizationInfo* civInfo) const;
    bool startImprovement(TileInfo* tile, class CivilizationInfo* civInfo,
                          const std::string& improvementName);
    // 8b748384a: some units need a resource the whole civilization has to own -
    // there are no horses, there is no chariot archer to be had.
    std::string requiredResource;
    // 1b2fa7317: every unit's day passes - the technology that leaves it behind,
    // and the unit a city makes instead once that has been learned. Both are
    // spelled the way Units.json spells a technology and a unit.
    std::string obsoleteTech;
    std::string upgradesTo;
    // bd1a191b1: how hard a unit hits, and how hard it hits from afar. Units
    // that cannot fight at all - settlers, workers, great people - stay at 1.
    int strength = 1;
    int rangedStrength = 0;
    // b59e235df: how far a bow carries. An archer may shoot at anything within
    // this many tiles whether or not he could walk that far this turn, so this
    // is his reach, not his movement.
    int range = 0;
    UnitCategory unitType = UnitCategory::Civilian;
    // af88d287c: upstream gave every unit the kind it is as its own property
    // rather than asking its description for it each time anybody wondered; the
    // port's unit carries its own category for the same reason.
    std::string unitDescription;
    // 40db822a7: upstream finished off promotions here - Formation, Blitz,
    // Logistics, Mobility and Volley. The port keeps a unit's promotions as names
    // only (Units.json may list them), and what they do reaches the unit as an
    // ability: Mobility's "+1 Movement" is counted in GetMaxMovement. Blitz's
    // "1 additional attack per turn" would need a man to be counted as he
    // attacks, which nothing in the port does yet.
    // 833760ab3: whoever gives a unit one of these gathers its abilities again -
    // upstream does it where the promotion is added (UnitPromotions.addPromotion),
    // and nothing in the port hands a promotion out yet, so updateUniques above
    // waits for whoever does. What a promotion even does would have to be read
    // out of the promotions upstream keeps in GameBasics, which the port has not:
    // TODO(833760ab3): needs a promotions table in src/models/GameBasics.cpp,
    // owned by the data area.
    std::vector<std::string> promotions;
    int buildCharges = 0;
    int spreadCharges = 0;
    
    // ICivilopedia interface
    std::string getCivilopediaText() const override;
    std::string getDescription() const override;
    std::string getName() const override;
    std::string getType() const override;
    int getEra() const override;
    bool isWonder() const override;
    nlohmann::json toJson() const override;
    
    // f30ade602: a unit answers the same questions a building does.
    int getProductionCost() const override;
    int getGoldCost() const override;
    bool isBuildable(CityBuildings* constructions) const override;
    void postBuildEvent(CityBuildings* constructions) const override;

    // befb0561b: a unit spends its turn on whatever it was told to do - walking
    // on if it has a destination, working if it is a worker with work here.
    // b6d235a4d: this is what happens *before* the turn's movement is used.
    void doPreTurnAction(TileInfo* tile);
    // b6d235a4d: once the movement of the new turn is handed out, whatever the
    // unit was already busy with moves on - a worker's improvement gets the
    // turn it has been waiting for.
    void doPostTurnAction(TileInfo* tile);
    // a3730a348: a unit that never moved all turn mends while it waits - most in
    // a city of ours, least on ground belonging to somebody else. Whoever holds
    // the tile decides how much; the unit's own side is the name it is given.
    void heal(TileInfo* tile, const std::string& ownCivName);
    // 80e3d1689: an automated worker looks for the tile most worth working,
    // walks towards it and only starts working once it stands there, so nothing
    // is finished the same turn it was begun.
    void doAutomatedAction(TileInfo* tile);
    // 4bc598dcd: and a scout sent to look for unseen ground walks a step towards
    // it, whichever it is he has not seen (see automatedExplore in Unit.cpp).
    void automatedExplore(TileInfo* tile);
    // 895331e3f: whatever is left in the ruins a unit walks onto is taken there
    // and then, one thing out of the five it might be, and the ground is left
    // bare (see takeAncientRuins in Unit.cpp).
    void takeAncientRuins(TileInfo* tile);
    // 895331e3f: ruins are worth going out of the way for - a unit left to its
    // own devices walks at any within reach before whatever else it had in mind.
    // Says whether it set off, which is also whether the walk may be over.
    bool tryGoToRuin(TileInfo* tile);
    // b6d235a4d: the best tile around, weighed by how much it matters to us -
    // land we own and work first, resources next, then whatever neighbours us.
    int getPriority(TileInfo* tile) const;
    TileInfo* findTileToWork(TileInfo* currentTile);
    // 064aee2f0: settlers found cities, workers build improvements, and the
    // great people each spend themselves on one act - these are all of them.
    // 1a4a9d416: upstream keeps the selected unit and the buttons for these in
    // UnitTable rather than in the tile itself; the port answers the question
    // here and lets whichever front end asks draw the buttons.
    bool isGreatPerson() const;
    // bd1a191b1: a unit that may fight and a unit that may not - settlers and
    // workers are civilians and can never be the ones doing the attacking.
    bool isCivilian() const { return unitType == UnitCategory::Civilian; }
    // 833760ab3: upstream drew the line between units that walk on land and the
    // ships that do not (UnitType.isLandUnit), and counted the scout among those
    // who fight at close quarters. The port has no ships - every unit there is
    // would be a land unit, so nothing separates the two yet - and Units.json
    // names the scout for what he is, "Melee", so he already counts here. The
    // one thing there is no room for is a sort of unit of his own: the port's
    // four sorts above are the only ones Units.json ever asks for.
    // 2d302ea2d: a fight is carried into close quarters by whoever rides in,
    // with a sword or on a horse, and fought from afar by whoever has a bow or
    // an engine. Upstream asks the same thing of the combatant, and a catapult
    // shooting at a wall takes nothing back for it either.
    bool isMelee() const { return unitType == UnitCategory::Melee ||
                                  unitType == UnitCategory::Mounted; }
    bool isRanged() const { return unitType == UnitCategory::Ranged ||
                                   unitType == UnitCategory::Siege; }
    // bd1a191b1: "2/2", or "0.5/2" for a unit part of the way through a road.
    std::string getMovementString() const;
    // bd1a191b1: what a fight between these two would look like - see Battle.
    BattlePreview simulateBattle(const Unit* defender) const;
    std::vector<UnitAction> getUnitActions(TileInfo* tile, class CivilizationInfo* civInfo) const;
    bool doUnitAction(TileInfo* tile, CivilizationInfo* civInfo, const std::string& actionName);
    std::string chooseImprovement(TileInfo* tile) const;
    // One step towards a destination - the tile reached this turn, or nothing
    // when the way is blocked (upstream MapUnit.headTowards).
    TileInfo* headTowards(TileInfo* here, Vector2 destination);
    // 889072c72: same walk, for a map that is handed over rather than looked up
    // from the tile's civilization - barbarian units roam ground nobody owns.
    TileInfo* headTowards(class TileMap* tileMap, TileInfo* here, Vector2 destination);

    // Serialization
    static std::unique_ptr<Unit> fromJson(const nlohmann::json& j);
};

// Units are owned by whoever created them (the game state or the map), while
// tiles only remember their ids. This lets TileInfo::unitIds be resolved back to
// the units, which CivilizationInfo::NextTurn needs to refill their movement
// (upstream does this through TileInfo.unit, which the port keeps out of the
// serializable model).
class UnitRegistry {
public:
    static UnitRegistry& instance();
    static bool isAlive();

    UnitRegistry();
    ~UnitRegistry();

    // 833760ab3: upstream found TileInfo.getUnits() - which every movement sum
    // asked for - spent its time building a list of two and throwing away what
    // was empty in it; it now fills a list only as far as there are units. The
    // port keeps whichever units stand on a tile as their ids and walks those,
    // which is the same saving taken from the start.
    Unit* findById(int id) const;
    void addUnit(Unit* unit);
    void removeUnit(Unit* unit);
    // 833760ab3: the happiness of the turn to come used to be worked out while
    // everybody waited for it. Upstream copies the whole game and lets a thread
    // work the sum out on the copy, and a copy has to have its own transients
    // before any of it can be asked - which is why GameInfo.clone() stopped
    // handing them out on its own. A turn in the port is one civilization's walk
    // through its own units and has no second thread to give the work to:
    // TODO(833760ab3): needs src/models/CivilizationInfo.cpp, owned by the
    // civilization area.
    const std::vector<Unit*>& allUnits() const { return units; }

private:
    std::vector<Unit*> units;
};

} // namespace unciv