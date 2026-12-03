// The web build's whole front.
//
// Everything below the game's own screens is already there in the port - maps,
// cities, units, technologies, policies and fighting - but there was nothing in
// it that could be asked to play a turn: upstream draws all of this with libGDX,
// and the port's screens borrow that shape. So the game is driven from here
// instead, and the answers are handed over as json for whoever is listening in a
// browser to draw.
//
// Nothing here is a rule of the game. It only asks the model layer questions and
// carries the answers across, so that adding to the port adds to the web game
// without this file having to say so.

#include <cmath>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define WEBAPI_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define WEBAPI_EXPORT
#endif

#include "data/Database.hpp"
#include "game/UnCivGame.hpp"
#include "models/Battle.hpp"
#include "models/Building.hpp"
#include "models/CityBuildings.hpp"
#include "models/CityInfo.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/GameBasics.hpp"
#include "models/MapGenerator.hpp"
#include "models/TileInfo.hpp"
#include "models/Technology.hpp"
#include "models/TileMap.hpp"
#include "models/Unit.hpp"

namespace {

// The one game the web build plays. Upstream keeps a current game of its own
// (UnCivGame.Current) and its screens reach for it; here there is nothing to
// reach through, so the map and the civilization simply live here.
std::unique_ptr<unciv::TileMap> g_tileMap;
std::unique_ptr<unciv::CivilizationInfo> g_civ;
// Upstream the model layer asks CivilizationInfo.current() for whoever the
// policies belong to; the port answers that through UnCivGame::Current, so the
// game is put there too (WebGame.cpp supplies just enough of it to hold one).
std::unique_ptr<unciv::game::UnCivGame> g_game;

// Answers have to outlive the call that made them, and whoever asked gets a
// pointer rather than a copy, so each kind keeps its own string.
std::string g_answer;
const char* g_answerFor(const std::string& json) {
    g_answer = json;
    return g_answer.c_str();
}

bool g_loaded = false;

unciv::Unit* findUnit(int id) { return unciv::UnitRegistry::instance().findById(id); }

unciv::TileInfo* tileOf(const unciv::Unit* unit) {
    return unit && g_tileMap ? g_tileMap->getTile(unit->x, unit->y) : nullptr;
}

unciv::CityInfo* city(int index) {
    if (!g_civ || index < 0 || index >= (int)g_civ->Cities.size()) return nullptr;
    return g_civ->Cities[index].get();
}

// What our own units are looking at right now. Fog is worked out once for the
// whole map rather than once per tile, which is what asking each tile would cost.
std::unordered_set<const unciv::TileInfo*> visibleTiles() {
    std::unordered_set<const unciv::TileInfo*> seen;
    if (g_tileMap)
        for (const unciv::TileInfo* tile : g_tileMap->getTilesViewableTo(unciv::kPlayerOwner))
            seen.insert(tile);
    return seen;
}

// What has been seen stays seen. Upstream marks tiles explored as it draws them,
// which here means whoever asks the way the world looks; without it every tile
// would begin black, even the one our settler is standing on.
void updateExplored() {
    if (!g_tileMap) return;
    for (unciv::TileInfo* tile : g_tileMap->getTilesViewableTo(unciv::kPlayerOwner))
        if (tile) tile->explored = true;
}

nlohmann::json statsJson(const unciv::CivStats& stats, bool rounded = false) {
    nlohmann::json j;
    auto put = [&](const char* name, float value) {
        j[name] = rounded ? (float)std::lround(value) : value;
    };
    put("food", stats.food);
    put("production", stats.production);
    put("gold", stats.gold);
    put("science", stats.science);
    put("culture", stats.culture);
    put("faith", stats.faith);
    put("happiness", stats.happiness);
    return j;
}

// A name the two sides of the water agree on. Upstream's json writes
// "TERRAIN_GRASSLAND" and the game shows "Grassland"; the browser needs the
// player's word for it, which is the same letters without the mark and the
// underscores (561b1b5fd writes them this way too).
std::string spoken(const std::string& name) {
    std::size_t mark = name.find('_');
    std::string word = mark == std::string::npos ? name : name.substr(mark + 1);
    bool capitalise = true;
    for (char& c : word) {
        if (c == '_') { c = ' '; capitalise = true; continue; }
        if (capitalise) { c = (char)std::toupper((unsigned char)c); capitalise = false; }
        else c = (char)std::tolower((unsigned char)c);
    }
    if (word == "None") return "";
    return word;
}

nlohmann::json unitJson(const unciv::Unit* unit, const unciv::TileInfo* tile) {
    nlohmann::json j;
    j["id"] = unit->id;
    j["x"] = unit->x;
    j["y"] = unit->y;
    // Ours to command, or somebody else's. Upstream spells it 0 and 1 (see
    // kPlayerOwner); the browser only ever needs to know which is which.
    j["mine"] = unit->owner == unciv::kPlayerOwner;
    j["name"] = unit->getName();
    j["owner"] = unit->owner;
    j["health"] = unit->health;
    j["strength"] = unit->strength;
    j["rangedStrength"] = unit->rangedStrength;
    j["range"] = unit->range;
    j["movesLeft"] = unit->movesLeft;
    j["maxMoves"] = unit->maxMoves;
    j["fortified"] = unit->fortified;
    j["civilian"] = unit->isCivilian();
    j["category"] = unit->isCivilian() ? "civilian" : (unit->isRanged() ? "ranged" : "melee");

    // What it may be told to do, and whether any of it is allowed just now.
    nlohmann::json actions = nlohmann::json::array();
    for (const unciv::UnitAction& action :
         unit->getUnitActions(const_cast<unciv::TileInfo*>(tile), g_civ.get())) {
        nlohmann::json entry;
        entry["name"] = action.name;
        entry["enabled"] = action.enabled;
        actions.push_back(entry);
    }
    j["actions"] = actions;
    return j;
}

// Everything the city screen says: what the city is working at, how soon it will
// be finished, what its people are eating and earning, where its happiness comes
// from, and which of its fields are worked and which are left alone.
nlohmann::json cityJson(int index) {
    nlohmann::json j;
    unciv::CityInfo* here = city(index);
    if (!here) return j;
    const unciv::FullStats& stats = here->getCityStats();
    j["index"] = index;
    j["name"] = here->Name;
    j["x"] = (int)here->cityLocation.x;
    j["y"] = (int)here->cityLocation.y;
    j["population"] = here->population;
    j["health"] = here->health;
    j["maxHealth"] = here->getMaxHealth();
    j["strength"] = here->getStrengthForCombat();
    j["capital"] = here->IsCapital();
    j["razing"] = here->isBeingRazed;
    j["current"] = spoken(here->cityBuildings.CurrentBuilding);
    j["currentType"] = here->cityBuildings.CurrentBuilding;
    j["turnsToBuild"] = here->cityBuildings.TurnsToBuilding(here->cityBuildings.CurrentBuilding);
    j["productionText"] = here->cityBuildings.GetCityProductionText();
    j["foodStored"] = here->foodStored;
    j["foodToGrow"] = here->FoodToNextPopulation();
    j["cultureStored"] = here->cultureStored;
    j["cultureToTile"] = here->getCultureToNextTile();
    j["tilesClaimed"] = here->tilesClaimed;
    j["happiness"] = here->GetCityHappiness();
    j["happinessList"] = here->happinessList;
    j["stats"] = statsJson(stats, true);
    const unciv::FullStats specialistsNow = here->GetSpecialists();
    j["specialists"]["food"] = std::lround(specialistsNow.food);
    j["specialists"]["production"] = std::lround(specialistsNow.production);
    j["specialists"]["gold"] = std::lround(specialistsNow.gold);
    j["specialists"]["science"] = std::lround(specialistsNow.science);
    j["specialists"]["culture"] = std::lround(specialistsNow.culture);
    nlohmann::json built = nlohmann::json::array();
    for (const std::string& name : here->cityBuildings.getBuildings()) built.push_back(name);
    j["buildings"] = built;
    nlohmann::json working = nlohmann::json::array();
    for (const unciv::TileInfo* tile : here->GetTilesInRange())
        if (tile && tile->IsWorked()) {
            nlohmann::json entry;
            entry["x"] = tile->x;
            entry["y"] = tile->y;
            working.push_back(entry);
        }
    j["worked"] = working;
    // fd5aaaeee: the field the city is saving up for is marked on the map.
    const unciv::TileInfo* nextTile = here->getNextTileToExpandTo();
    if (nextTile) {
        j["nextTile"]["x"] = nextTile->x;
        j["nextTile"]["y"] = nextTile->y;
    }
    return j;
}

nlohmann::json stateJson() {
    nlohmann::json j;
    if (!g_civ || !g_tileMap) return j;

    const std::unordered_set<const unciv::TileInfo*> visible = visibleTiles();

    j["turn"] = g_civ->turns;
    j["year"] = g_civ->getYear();
    j["civName"] = g_civ->civName;
    j["mapWidth"] = g_tileMap->width;
    j["mapHeight"] = g_tileMap->height;
    j["difficulty"] = g_civ->difficulty;
    j["gold"] = g_civ->civStats.gold;
    j["science"] = g_civ->civStats.science;
    j["happiness"] = g_civ->GetHappinessForNextTurn();
    j["happinessBreakdown"] = g_civ->happinessBreakdown;
    j["stats"] = statsJson(g_civ->GetStatsForNextTurn(), true);
    j["policies"] = g_civ->policies;
    j["cultureNeededForNextPolicy"] = g_civ->GetCultureNeededForNextPolicy();
    j["canAdoptPolicy"] = g_civ->CanAdoptPolicy();
    j["goldenAge"]["turnsLeft"] = g_civ->goldenAges.turnsLeftForCurrentGoldenAge;
    j["goldenAge"]["storedHappiness"] = g_civ->goldenAges.storedHappiness;
    j["goldenAge"]["required"] = g_civ->goldenAges.happinessRequiredForNextGoldenAge();
    j["greatPeople"]["points"] = statsJson(g_civ->greatPeople.greatPersonPoints);
    j["greatPeople"]["pointsForNext"] = g_civ->greatPeople.pointsForNextGreatPerson;

    nlohmann::json tech;
    // The name upstream keeps in its files, and the same name as the player
    // reads it. Whoever is watching needs the second; choosing a technology
    // answers to the first.
    tech["current"] = spoken(g_civ->Tech.CurrentTechnology());
    tech["currentType"] = g_civ->Tech.CurrentTechnology();
    tech["researched"] = g_civ->Tech.TechsResearched;
    tech["turns"] = g_civ->Tech.CurrentTechnology().empty()
                        ? 0
                        : g_civ->TurnsToTech(g_civ->Tech.CurrentTechnology());
    tech["amount"] = g_civ->Tech.GetAmountResearchedText();
    nlohmann::json progress;
    for (const auto& [name, done] : g_civ->Tech.TechsInProgress) progress[name] = done;
    tech["progress"] = progress;
    tech["freeTechs"] = g_civ->Tech.FreeTechs;
    j["tech"] = tech;

    nlohmann::json notes = nlohmann::json::array();
    for (const unciv::Notification& note : g_civ->notifications) {
        nlohmann::json entry;
        entry["text"] = note.text;
        if (note.hasLocation) {
            entry["x"] = (int)note.location.x;
            entry["y"] = (int)note.location.y;
        }
        notes.push_back(entry);
    }
    j["notifications"] = notes;

    // The map: every tile anybody has laid eyes on, with what stood on it the
    // last time somebody looked. A tile nobody has seen is left black.
    nlohmann::json tiles = nlohmann::json::array();
    for (const auto& owned : g_tileMap->tiles) {
        const unciv::TileInfo* tile = owned.get();
        if (!tile) continue;
        nlohmann::json entry;
        if (!tile->explored) {
            entry["unknown"] = true;
            entry["x"] = tile->x;
            entry["y"] = tile->y;
            tiles.push_back(entry);
            continue;
        }
        entry["x"] = tile->x;
        entry["y"] = tile->y;
        entry["terrain"] = spoken(tile->terrain);
        entry["feature"] = spoken(tile->feature);
        entry["resource"] = spoken(tile->resource);
        entry["improvement"] = spoken(tile->improvement);
        entry["improvementInProgress"] = spoken(tile->improvementInProgress);
        entry["turnsToImprovement"] = tile->turnsToImprovement;
        entry["owner"] = tile->owner;
        entry["mine"] = tile->owner == g_civ->civName;
        entry["worked"] = tile->IsWorked();
        entry["hasRoad"] = tile->hasRoad();
        entry["visible"] = visible.count(tile) != 0;
        const unciv::CityInfo* standing = tile->GetCity();
        entry["city"] = standing ? standing->Name : "";
        tiles.push_back(entry);
    }
    j["tiles"] = tiles;

    nlohmann::json units = nlohmann::json::array();
    for (const unciv::Unit* unit : unciv::UnitRegistry::instance().allUnits()) {
        if (!unit) continue;
        const unciv::TileInfo* here = tileOf(unit);
        // Enemies nobody can see are not shown - upstream dims them out of the
        // map until one of our own runs into them.
        if (unit->owner != unciv::kPlayerOwner && (!here || visible.count(here) == 0)) continue;
        units.push_back(unitJson(unit, here));
    }
    j["units"] = units;

    nlohmann::json cities = nlohmann::json::array();
    for (std::size_t i = 0; i < g_civ->Cities.size(); ++i) cities.push_back(cityJson((int)i));
    j["cities"] = cities;
    return j;
}

} // namespace

extern "C" {

// A new game: the same beginning UnCivGame.startNewGame gives - a world made by
// the generator, a settler and a warrior on the ground it chose, and the
// barbarians out in the dark.
WEBAPI_EXPORT const char* unciv_new_game(int seed) {
    if (!g_loaded) {
        g_loaded = unciv::GameBasics::instance().loadFromDirectory("data/jsons");
        if (!g_loaded) return "{\"error\":\"the game's json did not load\"}";
    }
    if (seed > 0) std::srand((unsigned)seed);

    auto map = std::make_unique<unciv::TileMap>(unciv::RandomMapGenerator::kDefaultWidth,
                                                unciv::RandomMapGenerator::kDefaultHeight);
    unciv::RandomMapGenerator generator(*map);
    generator.generate();
    g_tileMap = std::move(map);
    g_civ = std::make_unique<unciv::CivilizationInfo>();
    g_civ->civName = "Babylon";
    g_civ->tileMap = g_tileMap.get();
    for (const auto& owned : g_tileMap->tiles)
        if (owned) owned->civInfo = g_civ.get();

    std::vector<unciv::TileInfo*> starts = generator.chooseStartingLocations(1);
    unciv::Vector2 start(0, 0);
    if (!starts.empty()) start = unciv::Vector2((float)starts[0]->x, (float)starts[0]->y);
    g_tileMap->placeUnitNearTile(start, "Settler");
    g_tileMap->placeUnitNearTile(start, "Warrior");
    // 4bc598dcd: and a scout besides him, for there is ground to look for.
    g_tileMap->placeUnitNearTile(start, "Scout");
    for (int i = 0; i < 5; ++i) g_tileMap->placeBarbarianUnit();

    updateExplored();
    g_game = std::make_unique<unciv::game::UnCivGame>();
    g_game->civInfo = g_civ.get();
    unciv::game::UnCivGame::Current = g_game.get();
    return g_answerFor(stateJson().dump());
}

WEBAPI_EXPORT const char* unciv_state() { return g_answerFor(stateJson().dump()); }

WEBAPI_EXPORT void unciv_next_turn() {
    if (g_civ) g_civ->NextTurn();
    updateExplored();
}

// Everything the player may choose between in one city: the buildings and the
// men it can raise, what each costs, how long it takes, and what it costs to buy
// outright. 65bff0790: pouring production into gold or science is offered too.
WEBAPI_EXPORT const char* unciv_constructions(int cityIndex) {
    nlohmann::json j;
    unciv::CityInfo* here = city(cityIndex);
    if (!here) return g_answerFor("{}");
    const unciv::CityBuildings& building = here->cityBuildings;
    for (const std::string& name : building.GetBuildableBuildings()) {
        nlohmann::json entry;
        entry["name"] = spoken(name);
        entry["type"] = name;
        const unciv::IConstruction* construction = building.GetConstruction(name);
        entry["cost"] = construction ? construction->getProductionCost() : 0;
        entry["gold"] = construction ? construction->getGoldCost() : 0;
        entry["turns"] = building.TurnsToBuilding(name);
        entry["bought"] = building.IsBuilt(name);
        const unciv::Building* asBuilding = building.GetGameBuilding(name);
        entry["wonder"] = asBuilding && asBuilding->isWonder();
        j.push_back(entry);
    }
    for (const std::string& special : {unciv::CityBuildings::Gold, unciv::CityBuildings::Science,
                                       unciv::CityBuildings::Nothing}) {
        nlohmann::json entry;
        entry["name"] = special;
        entry["cost"] = 0;
        entry["gold"] = 0;
        entry["turns"] = 0;
        j.push_back(entry);
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_set_production(int cityIndex, const char* what) {
    unciv::CityInfo* here = city(cityIndex);
    if (!here || !what) return 0;
    here->cityBuildings.CurrentBuilding = what;
    return 1;
}

WEBAPI_EXPORT int unciv_buy(int cityIndex, const char* what) {
    unciv::CityInfo* here = city(cityIndex);
    if (!here || !what) return 0;
    here->cityBuildings.PurchaseBuilding(what);
    return 1;
}

// One step towards a tile: the unit walks as far as the turn allows.
WEBAPI_EXPORT int unciv_move_unit(int unitId, int x, int y) {
    unciv::Unit* unit = findUnit(unitId);
    unciv::TileInfo* here = tileOf(unit);
    if (!unit || !here || !g_tileMap || unit->owner != unciv::kPlayerOwner) return 0;
    if (unit->movesLeft <= 0) return 0;
    unciv::TileInfo* next = unit->headTowards(g_tileMap.get(), here, unciv::Vector2((float)x, (float)y));
    if (!next || next == here) return 0;
    if (!g_tileMap->unitMayEnter(unit, next)) return 0;
    if (!g_tileMap->moveUnitToTile(unit, next, unit->movementCostTo(next))) return 0;
    updateExplored();
    return 1;
}

WEBAPI_EXPORT int unciv_do_action(int unitId, const char* actionName) {
    unciv::Unit* unit = findUnit(unitId);
    unciv::TileInfo* here = tileOf(unit);
    if (!unit || !here || !g_civ || !actionName) return 0;
    if (!unit->doUnitAction(here, g_civ.get(), actionName)) return 0;
    updateExplored();
    return 1;
}

// Who this man could fall on this turn: anybody whose owner is somebody else's
// and who stands within reach of a blow.
WEBAPI_EXPORT const char* unciv_attack_targets(int unitId) {
    nlohmann::json j = nlohmann::json::array();
    unciv::Unit* unit = findUnit(unitId);
    if (!unit || unit->isCivilian() || unit->owner != unciv::kPlayerOwner) return g_answerFor(j.dump());
    for (unciv::Unit* other : unciv::UnitRegistry::instance().allUnits()) {
        if (!other || other->owner == unit->owner) continue;
        if (unciv::TileMap::hexDistance(unit->x, unit->y, other->x, other->y) > 1) continue;
        nlohmann::json entry;
        entry["id"] = other->id;
        entry["name"] = other->getName();
        entry["x"] = other->x;
        entry["y"] = other->y;
        entry["health"] = other->health;
        // bd1a191b1: what a fight between these two would look like, which is
        // the table upstream shows before anybody strikes a blow.
        unciv::BattlePreview preview = unit->simulateBattle(other);
        nlohmann::json odds;
        odds["attackerHealthAfter"] = preview.attackerHealthAfter;
        odds["defenderHealthAfter"] = preview.defenderHealthAfter;
        odds["damageToAttacker"] = preview.damageToAttacker;
        odds["damageToDefender"] = preview.damageToDefender;
        entry["preview"] = odds;
        j.push_back(entry);
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_attack(int attackerId, int defenderId) {
    unciv::Unit* attacker = findUnit(attackerId);
    unciv::Unit* defender = findUnit(defenderId);
    if (!attacker || !defender || !g_tileMap || attacker->owner == defender->owner) return 0;
    unciv::Battle::attack(attacker, defender, g_tileMap.get());
    updateExplored();
    return 1;
}

// The technologies, with what each costs this civilization and how long the
// current one still has to go.
WEBAPI_EXPORT const char* unciv_techs() {
    nlohmann::json j = nlohmann::json::array();
    if (!g_civ) return g_answerFor(j.dump());
    for (const auto& [name, tech] : unciv::GameBasics::instance().technologies) {
        if (!tech) continue;
        nlohmann::json entry;
        entry["name"] = spoken(tech->type);
        entry["type"] = tech->type;
        entry["description"] = tech->description;
        entry["cost"] = g_civ->Tech.CostOfTech(tech->type);
        entry["researched"] = g_civ->Tech.IsResearched(tech->type);
        entry["researchLeft"] = entry["cost"].get<int>() - g_civ->Tech.ResearchOfTech(tech->type);
        entry["turns"] = entry["researched"].get<bool>() ? 0 : g_civ->TurnsToTech(tech->type);
        entry["canResearch"] = entry["researched"].get<bool>() ? false
                                                               : g_civ->Tech.CanBeResearched(tech->type);
        for (const std::string& needed : tech->prerequisites) entry["requires"].push_back(spoken(needed));
        entry["era"] = tech->era;
        j.push_back(entry);
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_choose_tech(const char* techName) {
    if (!g_civ || !techName) return 0;
    if (!g_civ->Tech.CanBeResearched(techName)) return 0;
    g_civ->Tech.TechsToResearch.clear();
    g_civ->Tech.TechsToResearch.push_back(techName);
    return 1;
}

// The social policies, branch by branch, with what they need before they may be
// taken and whether this civilization has taken them.
WEBAPI_EXPORT const char* unciv_policies() {
    nlohmann::json j = nlohmann::json::array();
    if (!g_civ) return g_answerFor(j.dump());
    for (const auto& [branchName, branch] : unciv::GameBasics::instance().PolicyBranches) {
        nlohmann::json entry;
        entry["name"] = branch.name;
        entry["description"] = branch.description;
        entry["adopted"] = g_civ->hasPolicy(branch.name);
        nlohmann::json policies = nlohmann::json::array();
        for (const unciv::Policy& policy : branch.policies) {
            nlohmann::json one;
            one["name"] = policy.name;
            one["description"] = policy.description;
            one["requires"] = policy.requiredPolicies;
            one["row"] = policy.row;
            one["column"] = policy.column;
            one["adopted"] = g_civ->hasPolicy(policy.name);
            policies.push_back(one);
        }
        entry["policies"] = policies;
        j.push_back(entry);
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_adopt_policy(const char* policyName) {
    if (!g_civ || !policyName) return 0;
    return g_civ->AdoptPolicy(policyName) ? 1 : 0;
}

WEBAPI_EXPORT int unciv_set_difficulty(const char* difficultyName) {
    if (!g_civ || !difficultyName) return 0;
    g_civ->difficulty = difficultyName;
    return 1;
}

// The difficulties the game knows, so that the browser can offer them the way
// Difficulties.json spells them.
WEBAPI_EXPORT const char* unciv_difficulties() {
    nlohmann::json j = nlohmann::json::array();
    for (const auto& [name, difficulty] : unciv::Database::instance().difficulties) {
        nlohmann::json entry;
        entry["name"] = name;
        entry["baseHappiness"] = difficulty.baseHappiness;
        entry["unhappinessModifier"] = difficulty.unhappinessModifier;
        entry["researchCostModifier"] = difficulty.researchCostModifier;
        j.push_back(entry);
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT const char* unciv_city(int cityIndex) {
    return g_answerFor(cityJson(cityIndex).dump());
}

WEBAPI_EXPORT const char* unciv_save() {
    if (!g_civ) return g_answerFor("{}");
    return g_answerFor(g_civ->toJson().dump());
}

// A game that was put away and taken out again. The save carries the world in it,
// so loading one hands back both halves of the game underneath.
WEBAPI_EXPORT const char* unciv_load(const char* save) {
    if (!save) return g_answerFor("{}");
    nlohmann::json j = nlohmann::json::parse(save, nullptr, false);
    if (j.is_discarded()) return g_answerFor("{\"error\":\"that is not a game\"}");
    std::unique_ptr<unciv::CivilizationInfo> civ = unciv::CivilizationInfo::fromJson(j);
    g_civ = std::move(civ);
    g_tileMap.reset(g_civ->tileMap);
    if (g_game) g_game->civInfo = g_civ.get();
    updateExplored();
    return g_answerFor(stateJson().dump());
}

} // extern "C"
