// The web build's JSON bridge.
//
// All game rules live in src/models/. This file exposes a thin C interface for
// Emscripten (and native test harnesses) that queries and commands GameInfo
// and returns JSON payloads for web/main.js to render.

#include <algorithm>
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
#include "models/Diplomacy.hpp"
#include "models/DisplayName.hpp"
#include "models/GameBasics.hpp"
#include "models/GameInfo.hpp"
#include "models/Promotion.hpp"
#include "models/Technology.hpp"
#include "models/Terrain.hpp"
#include "models/TileImprovement.hpp"
#include "models/TileInfo.hpp"
#include "models/TileMap.hpp"
#include "models/TileResource.hpp"
#include "models/Unit.hpp"

namespace {

std::unique_ptr<unciv::GameInfo> g_world;
std::unique_ptr<unciv::game::UnCivGame> g_game;
std::string g_answer;
bool g_loaded = false;

const char* g_answerFor(const std::string& json) {
    g_answer = json;
    return g_answer.c_str();
}

unciv::CivilizationInfo* playerCiv() {
    return g_world ? g_world->playerCiv() : nullptr;
}

unciv::TileMap* worldMap() {
    return g_world ? g_world->tileMap.get() : nullptr;
}

unciv::Unit* findUnit(int id) {
    return unciv::UnitRegistry::instance().findById(id);
}

unciv::TileInfo* tileOf(const unciv::Unit* unit) {
    unciv::TileMap* map = worldMap();
    return unit && map ? map->getTile(unit->x, unit->y) : nullptr;
}

unciv::CityInfo* playerCity(int index) {
    unciv::CivilizationInfo* civ = playerCiv();
    if (!civ || index < 0 || index >= static_cast<int>(civ->Cities.size())) return nullptr;
    return civ->Cities[index].get();
}

std::unordered_set<const unciv::TileInfo*> visibleTiles() {
    std::unordered_set<const unciv::TileInfo*> seen;
    unciv::TileMap* map = worldMap();
    unciv::CivilizationInfo* player = playerCiv();
    if (map && player) {
        for (const unciv::TileInfo* tile : map->getTilesViewableTo(player->ownerId))
            if (tile) seen.insert(tile);
    }
    return seen;
}

void syncAfterPlayerAction() {
    if (!g_world) return;
    g_world->updatePlayerExplored();
    g_world->checkContacts();
    g_world->checkVictoryConditions();
}

nlohmann::json statsJson(const unciv::CivStats& stats, bool rounded = false) {
    nlohmann::json j;
    auto put = [&](const char* name, float value) {
        j[name] = rounded ? static_cast<float>(std::lround(value)) : value;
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

std::string spoken(const std::string& name) {
    if (name.empty()) return "";
    const std::string out = unciv::DisplayName(name);
    if (out == "None") return "";
    return out;
}

nlohmann::json previewJson(const unciv::BattlePreview& preview) {
    nlohmann::json odds;
    odds["attackerName"] = preview.attackerName;
    odds["defenderName"] = preview.defenderName;
    odds["attackerHealth"] = preview.attackerHealth;
    odds["defenderHealth"] = preview.defenderHealth;
    odds["attackerHealthAfter"] = preview.attackerHealthAfter;
    odds["defenderHealthAfter"] = preview.defenderHealthAfter;
    odds["damageToAttacker"] = preview.damageToAttacker;
    odds["damageToDefender"] = preview.damageToDefender;
    odds["attackerStrength"] = std::round(preview.attackerStrength * 10.0f) / 10.0f;
    odds["defenderStrength"] = std::round(preview.defenderStrength * 10.0f) / 10.0f;
    odds["attackerModifiers"] = preview.attackerModifiers;
    odds["defenderModifiers"] = preview.defenderModifiers;
    return odds;
}

nlohmann::json unitJson(const unciv::Unit* unit, const unciv::TileInfo* tile) {
    unciv::CivilizationInfo* player = playerCiv();
    unciv::TileMap* map = worldMap();
    unciv::CivilizationInfo* ownerCiv = map ? map->getCivByOwner(unit->owner) : nullptr;

    nlohmann::json j;
    j["id"] = unit->id;
    j["x"] = unit->x;
    j["y"] = unit->y;
    const bool isMine = player && unit->owner == player->ownerId;
    j["mine"] = isMine;
    j["name"] = unit->getName();
    j["owner"] = unit->owner;
    j["ownerCiv"] = ownerCiv ? ownerCiv->civName
                             : (unit->owner == unciv::kBarbarianOwner ? "Barbarians" : "Unknown");
    j["color"] = ownerCiv ? ownerCiv->color : "#b91c1c";
    j["secondaryColor"] = ownerCiv ? ownerCiv->secondaryColor : "#fef2f2";
    j["atWar"] = (player && map && !isMine) ? map->areAtWar(player->ownerId, unit->owner) : false;
    j["health"] = unit->health;
    j["maxHealth"] = unit->maxHealth;
    j["strength"] = unit->strength;
    j["rangedStrength"] = unit->rangedStrength;
    j["range"] = unit->getAttackRange();
    j["movesLeft"] = unit->movesLeft;
    j["maxMoves"] = unit->maxMoves;
    j["attacksLeft"] = unit->attacksLeft;
    j["fortified"] = unit->fortified;
    j["turnsFortified"] = unit->turnsFortified;
    j["setUp"] = unit->isSetUpForRangedAttack;
    j["mustSetUp"] = unit->hasUnique("Must set up to ranged attack");
    j["action"] = unit->action;
    j["civilian"] = unit->isCivilian();
    j["category"] = unit->isCivilian() ? "civilian"
                  : (unit->unitType == unciv::UnitCategory::Mounted ? "mounted"
                  : (unit->unitType == unciv::UnitCategory::Siege   ? "siege"
                  : (unit->isRanged() ? "ranged" : "melee")));
    j["experience"] = unit->experience;
    j["level"] = unit->level;
    j["xpForNextLevel"] = unit->xpForNextLevel();
    j["canPromote"] = unit->canPromote();
    j["promotions"] = unit->promotions;
    j["upgradesTo"] = unit->upgradesTo;
    j["uniques"] = unit->getUniques();

    nlohmann::json actions = nlohmann::json::array();
    if (isMine && player) {
        for (const unciv::UnitAction& action :
             unit->getUnitActions(const_cast<unciv::TileInfo*>(tile), player)) {
            nlohmann::json entry;
            entry["name"] = action.name;
            entry["enabled"] = action.enabled;
            actions.push_back(entry);
        }
    }
    j["actions"] = actions;
    return j;
}

nlohmann::json cityJson(int index) {
    nlohmann::json j;
    unciv::CityInfo* here = playerCity(index);
    unciv::CivilizationInfo* player = playerCiv();
    unciv::TileMap* map = worldMap();
    if (!here || !player) return j;

    const unciv::FullStats stats = here->getCityStats();
    const unciv::IConstruction* curCon = here->cityBuildings.GetCurrentConstruction();
    j["index"] = index;
    j["name"] = here->Name;
    j["owner"] = player->civName;
    j["color"] = player->color;
    j["secondaryColor"] = player->secondaryColor;
    j["mine"] = true;
    j["x"] = static_cast<int>(here->cityLocation.x);
    j["y"] = static_cast<int>(here->cityLocation.y);
    j["population"] = here->population;
    j["freePop"] = here->GetFreePopulation();
    j["health"] = here->health;
    j["maxHealth"] = here->getMaxHealth();
    j["strength"] = here->getStrengthForCombat();
    j["rangedStrength"] = here->getRangedStrength();
    j["capital"] = here->IsCapital();
    j["isOriginalCapital"] = here->isOriginalCapital;
    j["razing"] = here->isBeingRazed;
    j["hasAttackedThisTurn"] = here->hasAttackedThisTurn;
    j["canBombard"] = !here->getBombardTargets().empty();
    j["current"] = spoken(here->cityBuildings.CurrentBuilding);
    j["currentType"] = here->cityBuildings.CurrentBuilding;
    j["turnsToBuild"] = here->cityBuildings.TurnsToBuilding(here->cityBuildings.CurrentBuilding);
    j["workDone"] = here->cityBuildings.WorkDone(here->cityBuildings.CurrentBuilding);
    j["workCost"] = curCon ? curCon->getProductionCost() : 0;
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

    // Buildings that provide specialist slots so the UI can slot/unslot specialists.
    nlohmann::json specBuildings = nlohmann::json::array();
    for (const std::string& bName : here->cityBuildings.getBuildings()) {
        const unciv::Building* b = here->cityBuildings.GetGameBuilding(bName);
        if (!b) continue;
        const auto& slots = b->specialistSlots;
        auto curIt = here->buildingsSpecialists.find(bName);
        const unciv::FullStats cur = curIt != here->buildingsSpecialists.end()
                                         ? curIt->second
                                         : unciv::FullStats();
        auto addSlot = [&](const char* statType, float maxVal, float curVal) {
            if (maxVal <= 0.0f) return;
            specBuildings.push_back({
                {"buildingType", bName},
                {"buildingName", spoken(bName)},
                {"stat", statType},
                {"assigned", std::lround(curVal)},
                {"max", std::lround(maxVal)}
            });
        };
        addSlot("science", slots.science, cur.science);
        addSlot("production", slots.production, cur.production);
        addSlot("gold", slots.gold, cur.gold);
        addSlot("culture", slots.culture, cur.culture);
    }
    j["specialistBuildings"] = specBuildings;

    nlohmann::json built = nlohmann::json::array();
    for (const std::string& name : here->cityBuildings.getBuildings()) built.push_back(spoken(name));
    j["buildings"] = built;

    nlohmann::json working = nlohmann::json::array();
    nlohmann::json workable = nlohmann::json::array();
    for (const unciv::TileInfo* tile : here->GetTilesInRange()) {
        if (!tile) continue;
        if (tile->workingCity == here->Name) {
            working.push_back({{"x", tile->x}, {"y", tile->y}});
        }
        if (!tile->IsCityCenter() && (tile->workingCity.empty() || tile->workingCity == here->Name)) {
            workable.push_back({
                {"x", tile->x},
                {"y", tile->y},
                {"worked", tile->workingCity == here->Name}
            });
        }
    }
    j["worked"] = working;
    j["workableTiles"] = workable;

    // Tiles this city may buy with gold right now (or see price for).
    nlohmann::json buyable = nlohmann::json::array();
    if (map) {
        for (const unciv::TileInfo* tile : map->getTilesInDistance(here->cityLocation, 3)) {
            if (!tile || !tile->owner.empty()) continue;
            bool touchesOwn = false;
            for (const unciv::TileInfo* nb :
                 map->getTilesInDistance(unciv::Vector2((float)tile->x, (float)tile->y), 1)) {
                if (nb && nb != tile && nb->owner == player->civName) {
                    touchesOwn = true;
                    break;
                }
            }
            if (!touchesOwn) continue;
            const int cost = here->getGoldCostOfTile(tile);
            buyable.push_back({
                {"x", tile->x},
                {"y", tile->y},
                {"cost", cost},
                {"affordable", player->civStats.gold >= cost}
            });
        }
    }
    j["buyableTiles"] = buyable;

    const unciv::TileInfo* nextTile = here->getNextTileToExpandTo();
    if (nextTile) {
        j["nextTile"]["x"] = nextTile->x;
        j["nextTile"]["y"] = nextTile->y;
    }
    return j;
}

nlohmann::json stateJson() {
    nlohmann::json j;
    unciv::CivilizationInfo* player = playerCiv();
    unciv::TileMap* map = worldMap();
    if (!g_world || !player || !map) return j;

    const std::unordered_set<const unciv::TileInfo*> visible = visibleTiles();

    j["turn"] = player->turns;
    j["year"] = player->getYear();
    j["civName"] = player->civName;
    j["leaderName"] = player->leaderName;
    j["color"] = player->color;
    j["secondaryColor"] = player->secondaryColor;
    j["playerOwner"] = player->ownerId;
    j["mapWidth"] = map->width;
    j["mapHeight"] = map->height;
    j["difficulty"] = player->difficulty;
    j["gold"] = player->civStats.gold;
    j["science"] = player->civStats.science;
    j["culture"] = player->civStats.culture;
    j["happiness"] = player->GetHappinessForNextTurn();
    j["happinessBreakdown"] = player->happinessBreakdown;
    j["stats"] = statsJson(player->GetStatsForNextTurn(), true);
    j["policies"] = player->policies;
    j["freePolicies"] = player->FreePolicies;
    j["cultureNeededForNextPolicy"] = player->GetCultureNeededForNextPolicy();
    j["canAdoptPolicy"] = player->CanAdoptPolicy();
    j["greatPersonCanBePicked"] = player->greatPersonCanBePicked;
    j["goldenAge"]["turnsLeft"] = player->goldenAges.turnsLeftForCurrentGoldenAge;
    j["goldenAge"]["storedHappiness"] = player->goldenAges.storedHappiness;
    j["goldenAge"]["required"] = player->goldenAges.happinessRequiredForNextGoldenAge();
    j["greatPeople"]["points"] = statsJson(player->greatPeople.greatPersonPoints);
    j["greatPeople"]["pointsForNext"] = player->greatPeople.pointsForNextGreatPerson;

    j["victory"]["type"] = g_world->victoryType;
    j["victory"]["winner"] = g_world->winnerCivName;
    j["victory"]["continued"] = g_world->continueAfterVictory;

    // Spaceship victory progress.
    int builtParts = 0, totalParts = 0;
    for (const auto& [part, need] : player->scienceVictory.requiredParts.data()) {
        totalParts += need;
        builtParts += std::min(need, player->scienceVictory.currentParts.get(part));
    }
    j["scienceVictory"]["builtParts"] = builtParts;
    j["scienceVictory"]["totalParts"] = totalParts;

    // Strategic & luxury resource inventory for top bar.
    nlohmann::json resList = nlohmann::json::array();
    for (const auto& [res, amt] : player->GetCivResources()) {
        if (!res || amt == 0) continue;
        resList.push_back({
            {"type", res->type},
            {"name", spoken(res->name)},
            {"class", res->resourceClass},
            {"amount", amt}
        });
    }
    j["resources"] = resList;

    nlohmann::json tech;
    tech["current"] = spoken(player->Tech.CurrentTechnology());
    tech["currentType"] = player->Tech.CurrentTechnology();
    tech["researched"] = player->Tech.TechsResearched;
    tech["turns"] = player->Tech.CurrentTechnology().empty()
                        ? 0
                        : player->TurnsToTech(player->Tech.CurrentTechnology());
    tech["amount"] = player->Tech.GetAmountResearchedText();
    nlohmann::json progress = nlohmann::json::object();
    for (const auto& [name, done] : player->Tech.TechsInProgress) progress[name] = done;
    tech["progress"] = progress;
    tech["freeTechs"] = player->Tech.FreeTechs;
    j["tech"] = tech;

    nlohmann::json notes = nlohmann::json::array();
    for (const unciv::Notification& note : player->notifications) {
        nlohmann::json entry;
        entry["text"] = note.text;
        if (note.hasLocation) {
            entry["x"] = static_cast<int>(note.location.x);
            entry["y"] = static_cast<int>(note.location.y);
        }
        notes.push_back(entry);
    }
    j["notifications"] = notes;

    // Civilization summary list.
    nlohmann::json civs = nlohmann::json::array();
    for (const auto& civPtr : g_world->civilizations) {
        if (!civPtr) continue;
        const bool isPlayer = civPtr->isPlayer;
        const bool met = isPlayer || g_world->diplomacy.haveMet(player->civName, civPtr->civName);
        nlohmann::json c;
        c["civName"] = met ? civPtr->civName : "Unmet Civilization";
        c["leaderName"] = met ? civPtr->leaderName : "";
        c["color"] = met ? civPtr->color : "#64748b";
        c["secondaryColor"] = met ? civPtr->secondaryColor : "#e2e8f0";
        c["isPlayer"] = isPlayer;
        c["ownerId"] = civPtr->ownerId;
        c["met"] = met;
        c["atWar"] = !isPlayer && g_world->diplomacy.areAtWar(player->civName, civPtr->civName);
        c["defeated"] = civPtr->IsDefeated();
        c["citiesCount"] = static_cast<int>(civPtr->Cities.size());
        c["score"] = civPtr->getScore();
        c["militaryStrength"] = civPtr->getMilitaryStrength();
        civs.push_back(c);
    }
    j["civilizations"] = civs;

    // Map tiles with fog of war and exact yields.
    nlohmann::json tiles = nlohmann::json::array();
    for (const auto& owned : map->tiles) {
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

        // Only reveal resources that the player has the tech to see.
        const unciv::TileResource* tileRes = tile->GetTileResource();
        bool resVisible = false;
        if (tileRes) {
            resVisible = tileRes->requiredTech.empty() ||
                         player->Tech.IsResearched(tileRes->requiredTech);
        }
        entry["resource"] = resVisible ? spoken(tile->resource) : "";
        entry["resourceClass"] = resVisible ? tileRes->resourceClass : "";

        entry["improvement"] = spoken(tile->improvement);
        entry["improvementType"] = tile->improvement;
        entry["improvementInProgress"] = spoken(tile->improvementInProgress);
        entry["turnsToImprovement"] = tile->turnsToImprovement;
        entry["owner"] = tile->owner;
        unciv::CivilizationInfo* ownerCiv = map->getCivByName(tile->owner);
        entry["ownerColor"] = ownerCiv ? ownerCiv->color : "";
        entry["mine"] = tile->owner == player->civName;
        entry["worked"] = tile->IsWorked();
        entry["workingCity"] = tile->workingCity;
        entry["hasRoad"] = tile->hasRoad();
        entry["hasRailroad"] = tile->hasRailroad();
        entry["visible"] = visible.count(tile) != 0;
        const unciv::CityInfo* standing = tile->GetCity();
        entry["city"] = (standing && static_cast<int>(standing->cityLocation.x) == tile->x &&
                         static_cast<int>(standing->cityLocation.y) == tile->y)
                            ? standing->Name
                            : "";
        const unciv::FullStats yields = tile->GetTileStats(standing);
        entry["yields"] = {
            {"food", std::lround(yields.food)},
            {"production", std::lround(yields.production)},
            {"gold", std::lround(yields.gold)},
            {"science", std::lround(yields.science)},
            {"culture", std::lround(yields.culture)}
        };
        tiles.push_back(entry);
    }
    j["tiles"] = tiles;

    nlohmann::json units = nlohmann::json::array();
    for (const unciv::Unit* unit : unciv::UnitRegistry::instance().allUnits()) {
        if (!unit) continue;
        const unciv::TileInfo* here = tileOf(unit);
        if (unit->owner != player->ownerId && (!here || visible.count(here) == 0)) continue;
        units.push_back(unitJson(unit, here));
    }
    j["units"] = units;

    nlohmann::json cities = nlohmann::json::array();
    for (std::size_t i = 0; i < player->Cities.size(); ++i)
        cities.push_back(cityJson(static_cast<int>(i)));
    j["cities"] = cities;

    // Explored rival cities (visible in fog once discovered, just like Civ V).
    nlohmann::json rivalCities = nlohmann::json::array();
    for (const auto& civPtr : g_world->civilizations) {
        if (!civPtr || civPtr->isPlayer) continue;
        for (const auto& city : civPtr->Cities) {
            if (!city) continue;
            const unciv::TileInfo* cTile =
                map->getTile(static_cast<int>(city->cityLocation.x),
                             static_cast<int>(city->cityLocation.y));
            if (!cTile || !cTile->explored) continue;
            rivalCities.push_back({
                {"name", city->Name},
                {"owner", civPtr->civName},
                {"ownerId", civPtr->ownerId},
                {"color", civPtr->color},
                {"secondaryColor", civPtr->secondaryColor},
                {"atWar", g_world->diplomacy.areAtWar(player->civName, civPtr->civName)},
                {"x", static_cast<int>(city->cityLocation.x)},
                {"y", static_cast<int>(city->cityLocation.y)},
                {"population", city->population},
                {"health", city->health},
                {"maxHealth", city->getMaxHealth()},
                {"strength", city->getStrengthForCombat()},
                {"capital", city->IsCapital()},
                {"isOriginalCapital", city->isOriginalCapital}
            });
        }
    }
    j["rivalCities"] = rivalCities;
    return j;
}

} // namespace

extern "C" {

WEBAPI_EXPORT const char* unciv_new_game_ex(const char* civName, const char* difficulty,
                                            int numRivals, int width, int height, int seed) {
    if (!g_loaded) {
        g_loaded = unciv::GameBasics::instance().loadFromDirectory("data/jsons");
        if (!g_loaded) return "{\"error\":\"the game's json did not load\"}";
    }
    g_world = std::make_unique<unciv::GameInfo>();
    g_world->startNewGame(civName ? civName : "Babylon",
                          difficulty ? difficulty : "Chieftain",
                          numRivals,
                          width > 0 ? width : 40,
                          height > 0 ? height : 26,
                          seed > 0 ? static_cast<unsigned int>(seed) : 0u);

    g_game = std::make_unique<unciv::game::UnCivGame>();
    g_game->civInfo = g_world->playerCiv();
    unciv::game::UnCivGame::Current = g_game.get();
    return g_answerFor(stateJson().dump());
}

WEBAPI_EXPORT const char* unciv_new_game(int seed) {
    return unciv_new_game_ex("Babylon", "Chieftain", 3, 40, 26, seed);
}

WEBAPI_EXPORT const char* unciv_state() {
    return g_answerFor(stateJson().dump());
}

WEBAPI_EXPORT void unciv_next_turn() {
    if (g_world) g_world->nextTurn();
}

WEBAPI_EXPORT const char* unciv_constructions(int cityIndex) {
    nlohmann::json j = nlohmann::json::array();
    unciv::CityInfo* here = playerCity(cityIndex);
    if (!here) return g_answerFor("[]");
    const unciv::CityBuildings& building = here->cityBuildings;
    for (const std::string& name : building.GetBuildableBuildings()) {
        nlohmann::json entry;
        entry["name"] = spoken(name);
        entry["type"] = name;
        const unciv::IConstruction* construction = building.GetConstruction(name);
        entry["cost"] = construction ? construction->getProductionCost() : 0;
        int goldCost = construction ? construction->getGoldCost() : 0;
        const unciv::Unit* asUnit = building.GetGameUnit(name);
        if (asUnit && here->civInfo && here->civInfo->hasPolicy("Militarism"))
            goldCost = static_cast<int>(goldCost * 2.0f / 3.0f);
        entry["gold"] = goldCost;
        entry["turns"] = building.TurnsToBuilding(name);
        entry["workDone"] = building.WorkDone(name);
        entry["bought"] = building.IsBuilt(name);
        const unciv::Building* asBuilding = building.GetGameBuilding(name);
        entry["wonder"] = asBuilding && asBuilding->isWonder();
        entry["nationalWonder"] = asBuilding && asBuilding->isNationalWonder;
        entry["category"] = asUnit ? "unit"
                          : (asBuilding && asBuilding->isWonder() ? "wonder" : "building");
        if (asUnit) {
            std::string summary;
            if (asUnit->strength > 0) summary += "Str " + std::to_string(asUnit->strength);
            if (asUnit->rangedStrength > 0)
                summary += (summary.empty() ? "" : ", ") + std::string("Rng ") +
                           std::to_string(asUnit->rangedStrength);
            summary += (summary.empty() ? "" : ", ") + std::string("Mov ") +
                       std::to_string(asUnit->movement);
            if (!asUnit->requiredResource.empty())
                summary += " · Req " + asUnit->requiredResource;
            entry["summary"] = summary;
        } else if (asBuilding) {
            entry["summary"] = asBuilding->getStats().toString();
        }
        j.push_back(entry);
    }
    for (const std::string& special : {unciv::CityBuildings::Gold, unciv::CityBuildings::Science,
                                       unciv::CityBuildings::Nothing}) {
        nlohmann::json entry;
        entry["name"] = special;
        entry["type"] = special;
        entry["category"] = "special";
        entry["cost"] = 0;
        entry["gold"] = 0;
        entry["turns"] = 0;
        entry["workDone"] = 0;
        entry["wonder"] = false;
        entry["summary"] = special == "Gold" ? "25% production -> gold"
                         : special == "Science" ? "25% production -> science"
                         : "Stand idle";
        j.push_back(entry);
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_set_production(int cityIndex, const char* what) {
    unciv::CityInfo* here = playerCity(cityIndex);
    if (!here || !what) return 0;
    here->cityBuildings.CurrentBuilding = what;
    here->updateCityStats();
    return 1;
}

WEBAPI_EXPORT int unciv_buy(int cityIndex, const char* what) {
    unciv::CityInfo* here = playerCity(cityIndex);
    unciv::CivilizationInfo* player = playerCiv();
    if (!here || !player || !what) return 0;
    const float goldBefore = player->civStats.gold;
    here->cityBuildings.PurchaseBuilding(what);
    syncAfterPlayerAction();
    return player->civStats.gold < goldBefore ? 1 : 0;
}

// One step along the shortest path towards (x, y). headTowards already performs
// moveUnitToTile and opens any Ancient Ruins on arrival.
WEBAPI_EXPORT int unciv_move_unit(int unitId, int x, int y) {
    unciv::Unit* unit = findUnit(unitId);
    unciv::TileInfo* here = tileOf(unit);
    unciv::TileMap* map = worldMap();
    unciv::CivilizationInfo* player = playerCiv();
    if (!unit || !here || !map || !player || unit->owner != player->ownerId) return 0;
    if (unit->movesLeft <= 0.0f) return 0;
    unciv::TileInfo* next = unit->headTowards(map, here, unciv::Vector2((float)x, (float)y));
    if (!next || next == here) return 0;
    syncAfterPlayerAction();
    return 1;
}

WEBAPI_EXPORT const char* unciv_reachable_tiles(int unitId) {
    nlohmann::json j = nlohmann::json::array();
    unciv::Unit* unit = findUnit(unitId);
    unciv::TileMap* map = worldMap();
    unciv::CivilizationInfo* player = playerCiv();
    if (!unit || !map || !player || unit->owner != player->ownerId)
        return g_answerFor(j.dump());
    for (const auto& [tile, cost] : map->getReachableTilesForUnit(unit)) {
        if (!tile) continue;
        j.push_back({{"x", tile->x}, {"y", tile->y}, {"cost", cost}});
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_do_action(int unitId, const char* actionName) {
    unciv::Unit* unit = findUnit(unitId);
    unciv::TileInfo* here = tileOf(unit);
    unciv::CivilizationInfo* player = playerCiv();
    if (!unit || !here || !player || !actionName || unit->owner != player->ownerId) return 0;
    if (!unit->doUnitAction(here, player, actionName)) return 0;
    syncAfterPlayerAction();
    return 1;
}

WEBAPI_EXPORT const char* unciv_worker_improvements(int unitId) {
    nlohmann::json j = nlohmann::json::array();
    unciv::Unit* unit = findUnit(unitId);
    unciv::TileInfo* here = tileOf(unit);
    unciv::CivilizationInfo* player = playerCiv();
    if (!unit || !here || !player || unit->owner != player->ownerId)
        return g_answerFor(j.dump());

    const auto& improvements = unciv::GameBasics::instance().improvements;
    for (const std::string& impName : unit->getAvailableImprovements(here, player)) {
        nlohmann::json entry;
        entry["type"] = impName;
        entry["name"] = spoken(impName);
        if (impName.rfind("Remove ", 0) == 0) {
            const unciv::Terrain* feat = here->GetTerrainFeature();
            entry["turns"] = feat && feat->removeTime > 0 ? feat->removeTime : 3;
            entry["yields"] = feat && feat->removeProduction > 0
                                  ? ("+" + std::to_string(feat->removeProduction) + " prod chop")
                                  : "Clears terrain";
        } else {
            auto it = improvements.find(impName);
            if (it != improvements.end() && it->second) {
                entry["turns"] = std::max(1, it->second->GetTurnsToBuild(player));
                unciv::FullStats s;
                s.food = it->second->food;
                s.production = it->second->production;
                s.gold = it->second->gold;
                s.science = it->second->science;
                s.culture = it->second->culture;
                entry["yields"] = impName == "IMPROVEMENT_ROAD" ? "Connects cities, fast movement"
                                : impName == "IMPROVEMENT_RAILROAD" ? "+25% prod to connected cities"
                                : impName == "IMPROVEMENT_FORT" ? "+50% defense bonus"
                                : s.toString();
            }
        }
        j.push_back(entry);
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_build_improvement(int unitId, const char* improvementName) {
    unciv::Unit* unit = findUnit(unitId);
    unciv::TileInfo* here = tileOf(unit);
    unciv::CivilizationInfo* player = playerCiv();
    if (!unit || !here || !player || !improvementName || unit->owner != player->ownerId) return 0;
    if (!unit->startImprovement(here, player, improvementName)) return 0;
    syncAfterPlayerAction();
    return 1;
}

WEBAPI_EXPORT const char* unciv_unit_promotions(int unitId) {
    nlohmann::json j = nlohmann::json::array();
    unciv::Unit* unit = findUnit(unitId);
    unciv::CivilizationInfo* player = playerCiv();
    if (!unit || !player || unit->owner != player->ownerId) return g_answerFor(j.dump());
    const auto& promos = unciv::GameBasics::instance().promotions;
    for (const std::string& name : unit->availablePromotions()) {
        nlohmann::json entry;
        entry["name"] = name;
        auto it = promos.find(name);
        entry["effect"] = (it != promos.end()) ? it->second.effect : "";
        j.push_back(entry);
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_promote_unit(int unitId, const char* promotionName) {
    unciv::Unit* unit = findUnit(unitId);
    unciv::CivilizationInfo* player = playerCiv();
    if (!unit || !player || !promotionName || unit->owner != player->ownerId) return 0;
    return unit->addPromotion(promotionName) ? 1 : 0;
}

// All attackable enemy units and enemy cities reachable by this unit right now.
WEBAPI_EXPORT const char* unciv_attack_targets(int unitId) {
    nlohmann::json out;
    out["units"] = nlohmann::json::array();
    out["cities"] = nlohmann::json::array();
    unciv::Unit* unit = findUnit(unitId);
    unciv::TileInfo* attTile = tileOf(unit);
    unciv::TileMap* map = worldMap();
    unciv::CivilizationInfo* player = playerCiv();
    if (!unit || !attTile || !map || !player || unit->isCivilian() ||
        unit->owner != player->ownerId)
        return g_answerFor(out.dump());

    const auto visible = visibleTiles();
    for (unciv::Unit* other : unciv::UnitRegistry::instance().allUnits()) {
        if (!other || other->owner == unit->owner) continue;
        if (!map->areAtWar(unit->owner, other->owner)) continue;
        unciv::TileInfo* defTile = tileOf(other);
        if (!defTile || visible.count(defTile) == 0) continue;
        if (!unciv::Battle::canReach(unit, defTile)) continue;
        nlohmann::json entry;
        entry["id"] = other->id;
        entry["name"] = other->getName();
        entry["x"] = other->x;
        entry["y"] = other->y;
        entry["health"] = other->health;
        entry["civilian"] = other->isCivilian();
        entry["preview"] = previewJson(unciv::Battle::preview(unit, other, attTile, defTile));
        out["units"].push_back(entry);
    }

    for (const auto& civPtr : g_world->civilizations) {
        if (!civPtr || civPtr->ownerId == unit->owner) continue;
        if (!map->areAtWar(unit->owner, civPtr->ownerId)) continue;
        for (const auto& city : civPtr->Cities) {
            if (!city) continue;
            unciv::TileInfo* cTile =
                map->getTile(static_cast<int>(city->cityLocation.x),
                             static_cast<int>(city->cityLocation.y));
            if (!cTile || !cTile->explored) continue;
            if (!unciv::Battle::canReach(unit, cTile)) continue;
            nlohmann::json entry;
            entry["name"] = city->Name;
            entry["owner"] = civPtr->civName;
            entry["x"] = cTile->x;
            entry["y"] = cTile->y;
            entry["health"] = city->health;
            entry["maxHealth"] = city->getMaxHealth();
            entry["preview"] = previewJson(
                unciv::Battle::previewAgainstCity(unit, city.get(), attTile, cTile));
            out["cities"].push_back(entry);
        }
    }

    return g_answerFor(out.dump());
}

WEBAPI_EXPORT int unciv_attack(int attackerId, int defenderId) {
    unciv::Unit* attacker = findUnit(attackerId);
    unciv::Unit* defender = findUnit(defenderId);
    unciv::TileMap* map = worldMap();
    unciv::CivilizationInfo* player = playerCiv();
    if (!attacker || !defender || !map || !player || attacker->owner != player->ownerId) return 0;
    unciv::TileInfo* defTile = tileOf(defender);
    if (!defTile || !unciv::Battle::canReach(attacker, defTile)) return 0;
    if (!map->areAtWar(attacker->owner, defender->owner)) return 0;
    unciv::Battle::attack(attacker, defender, map);
    syncAfterPlayerAction();
    return 1;
}

WEBAPI_EXPORT int unciv_attack_city(int attackerId, int cityX, int cityY) {
    unciv::Unit* attacker = findUnit(attackerId);
    unciv::TileMap* map = worldMap();
    unciv::CivilizationInfo* player = playerCiv();
    if (!attacker || !map || !player || attacker->owner != player->ownerId) return 0;
    unciv::TileInfo* cTile = map->getTile(cityX, cityY);
    if (!cTile || !cTile->IsCityCenter()) return 0;
    unciv::CityInfo* city = cTile->GetCity();
    if (!city || !city->civInfo || city->civInfo->ownerId == attacker->owner) return 0;
    if (!unciv::Battle::canReach(attacker, cTile)) return 0;
    if (!map->areAtWar(attacker->owner, city->civInfo->ownerId)) return 0;
    unciv::Battle::attackCity(attacker, city, map);
    syncAfterPlayerAction();
    return 1;
}

WEBAPI_EXPORT const char* unciv_city_bombard_targets(int cityIndex) {
    nlohmann::json j = nlohmann::json::array();
    unciv::CityInfo* here = playerCity(cityIndex);
    unciv::TileMap* map = worldMap();
    if (!here || !map) return g_answerFor(j.dump());
    for (unciv::Unit* target : here->getBombardTargets()) {
        if (!target) continue;
        unciv::TileInfo* tTile = map->getTile(target->x, target->y);
        nlohmann::json entry;
        entry["id"] = target->id;
        entry["name"] = target->getName();
        entry["x"] = target->x;
        entry["y"] = target->y;
        entry["health"] = target->health;
        entry["preview"] = previewJson(unciv::Battle::previewCityBombard(here, target, tTile));
        j.push_back(entry);
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_city_bombard(int cityIndex, int targetUnitId) {
    unciv::CityInfo* here = playerCity(cityIndex);
    unciv::Unit* target = findUnit(targetUnitId);
    unciv::TileMap* map = worldMap();
    if (!here || !target || !map) return 0;
    if (!unciv::Battle::cityAttackUnit(here, target, map)) return 0;
    syncAfterPlayerAction();
    return 1;
}

WEBAPI_EXPORT int unciv_buy_tile(int cityIndex, int x, int y) {
    unciv::CityInfo* here = playerCity(cityIndex);
    unciv::TileMap* map = worldMap();
    if (!here || !map) return 0;
    unciv::TileInfo* tile = map->getTile(x, y);
    if (!tile || !here->buyTile(tile)) return 0;
    syncAfterPlayerAction();
    return 1;
}

WEBAPI_EXPORT int unciv_toggle_tile_work(int cityIndex, int x, int y) {
    unciv::CityInfo* here = playerCity(cityIndex);
    unciv::TileMap* map = worldMap();
    if (!here || !map) return 0;
    unciv::TileInfo* tile = map->getTile(x, y);
    if (!tile) return 0;
    return here->toggleWorkTile(tile) ? 1 : 0;
}

WEBAPI_EXPORT int unciv_assign_specialist(int cityIndex, const char* buildingName,
                                          const char* statType, int delta) {
    unciv::CityInfo* here = playerCity(cityIndex);
    if (!here || !buildingName || !statType) return 0;
    return here->assignSpecialist(buildingName, statType, delta) ? 1 : 0;
}

WEBAPI_EXPORT int unciv_toggle_raze(int cityIndex) {
    unciv::CityInfo* here = playerCity(cityIndex);
    if (!here || here->IsCapital()) return 0;
    here->isBeingRazed = !here->isBeingRazed;
    return 1;
}

WEBAPI_EXPORT const char* unciv_techs() {
    nlohmann::json j = nlohmann::json::array();
    unciv::CivilizationInfo* player = playerCiv();
    if (!player) return g_answerFor(j.dump());
    const auto& dbTechs = unciv::Database::instance().technologies;
    for (const auto& [name, tech] : unciv::GameBasics::instance().technologies) {
        if (!tech) continue;
        nlohmann::json entry;
        entry["name"] = spoken(tech->type);
        entry["type"] = tech->type;
        entry["cost"] = player->Tech.CostOfTech(tech->type);
        entry["researched"] = player->Tech.IsResearched(tech->type);
        entry["researchLeft"] = entry["cost"].get<int>() - player->Tech.ResearchOfTech(tech->type);
        entry["turns"] = entry["researched"].get<bool>() ? 0 : player->TurnsToTech(tech->type);
        entry["canResearch"] = entry["researched"].get<bool>()
                                   ? false
                                   : player->Tech.CanBeResearched(tech->type);
        nlohmann::json reqs = nlohmann::json::array();
        for (const std::string& needed : tech->prerequisites) reqs.push_back(spoken(needed));
        entry["requires"] = reqs;
        entry["era"] = tech->era;

        nlohmann::json unlocks = nlohmann::json::array();
        auto dbIt = dbTechs.find(tech->type);
        if (dbIt != dbTechs.end()) {
            for (const std::string& u : dbIt->second.enablesUnits) unlocks.push_back(spoken(u));
            for (const std::string& b : dbIt->second.enablesBuildings) unlocks.push_back(spoken(b));
            for (const std::string& imp : dbIt->second.enablesImprovements) unlocks.push_back(spoken(imp));
        }
        entry["unlocks"] = unlocks;
        j.push_back(entry);
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_choose_tech(const char* techName) {
    unciv::CivilizationInfo* player = playerCiv();
    if (!player || !techName) return 0;
    if (player->Tech.IsResearched(techName)) return 0;
    if (!player->Tech.CanBeResearched(techName)) return 0;
    // Free Techs from Great Scientist / wonders unlock the chosen technology immediately.
    if (player->Tech.FreeTechs > 0) {
        player->Tech.FreeTechs--;
        player->Tech.TechsInProgress.erase(techName);
        player->Tech.AddTechnology(techName);
        player->addNotification("Free technology discovered: " + spoken(techName) + "!");
        player->Tech.RevealResources(techName);
        player->Tech.RetireObsoleteUnits(techName);
        for (auto& city : player->Cities)
            if (city) city->updateCityStats();
        return 1;
    }
    player->Tech.TechsToResearch.clear();
    player->Tech.TechsToResearch.push_back(techName);
    return 1;
}

WEBAPI_EXPORT const char* unciv_policies() {
    nlohmann::json j = nlohmann::json::array();
    unciv::CivilizationInfo* player = playerCiv();
    if (!player) return g_answerFor(j.dump());
    for (const auto& [branchName, branch] : unciv::GameBasics::instance().PolicyBranches) {
        nlohmann::json entry;
        entry["name"] = branch.name;
        entry["description"] = branch.description;
        entry["adopted"] = player->hasPolicy(branch.name);
        entry["canAdopt"] = !player->hasPolicy(branch.name) && player->CanAdoptPolicy();
        nlohmann::json policies = nlohmann::json::array();
        for (const unciv::Policy& policy : branch.policies) {
            nlohmann::json one;
            one["name"] = policy.name;
            one["description"] = policy.description;
            one["requires"] = policy.requiredPolicies;
            one["row"] = policy.row;
            one["column"] = policy.column;
            one["adopted"] = player->hasPolicy(policy.name);
            one["isComplete"] = policy.isCompletionPolicy();
            bool reqsMet = true;
            for (const std::string& req : policy.requiredPolicies)
                if (!player->hasPolicy(req)) { reqsMet = false; break; }
            one["canAdopt"] = !policy.isCompletionPolicy() && !player->hasPolicy(policy.name) &&
                              reqsMet && player->CanAdoptPolicy();
            policies.push_back(one);
        }
        entry["policies"] = policies;
        j.push_back(entry);
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_adopt_policy(const char* policyName) {
    unciv::CivilizationInfo* player = playerCiv();
    if (!player || !policyName) return 0;
    if (!player->AdoptPolicy(policyName)) return 0;
    syncAfterPlayerAction();
    return 1;
}

WEBAPI_EXPORT int unciv_pick_great_person(const char* unitName) {
    unciv::CivilizationInfo* player = playerCiv();
    if (!player || !unitName || !player->greatPersonCanBePicked) return 0;
    const std::string chosen(unitName);
    if (chosen != "Great Scientist" && chosen != "Great Engineer" &&
        chosen != "Great Artist" && chosen != "Great Merchant")
        return 0;
    player->greatPersonCanBePicked = false;
    player->AddGreatPerson(chosen);
    syncAfterPlayerAction();
    return 1;
}

WEBAPI_EXPORT const char* unciv_diplomacy() {
    nlohmann::json out;
    unciv::CivilizationInfo* player = playerCiv();
    if (!g_world || !player) return g_answerFor("{}");

    // Player's tradable resources.
    nlohmann::json myRes = nlohmann::json::array();
    for (const auto& [res, amt] : player->GetCivResources()) {
        if (!res || amt <= 0) continue;
        if (res->resourceClass != "Luxury" && res->resourceClass != "Strategic") continue;
        myRes.push_back({
            {"type", res->type},
            {"name", spoken(res->name)},
            {"class", res->resourceClass},
            {"amount", amt}
        });
    }
    out["myResources"] = myRes;

    nlohmann::json deals = nlohmann::json::array();
    for (const unciv::TradeDeal& d : g_world->diplomacy.activeDeals) {
        if (d.fromCiv == player->civName || d.toCiv == player->civName) {
            deals.push_back({
                {"fromCiv", d.fromCiv},
                {"toCiv", d.toCiv},
                {"resource", spoken(d.resource)},
                {"turnsRemaining", d.turnsRemaining}
            });
        }
    }
    out["activeDeals"] = deals;

    nlohmann::json rivals = nlohmann::json::array();
    for (const auto& civPtr : g_world->civilizations) {
        if (!civPtr || civPtr->isPlayer) continue;
        const unciv::CivilizationInfo* other = civPtr.get();
        if (!g_world->diplomacy.haveMet(player->civName, other->civName)) continue;

        const unciv::DiplomaticRelation* rel =
            g_world->diplomacy.getRelation(player->civName, other->civName);
        const unciv::OpinionBreakdown op = g_world->diplomacy.getOpinion(other, player);

        nlohmann::json entry;
        entry["civName"] = other->civName;
        entry["leaderName"] = other->leaderName;
        entry["color"] = other->color;
        entry["secondaryColor"] = other->secondaryColor;
        entry["defeated"] = other->IsDefeated();
        entry["citiesCount"] = static_cast<int>(other->Cities.size());
        entry["score"] = other->getScore();
        entry["militaryStrength"] = other->getMilitaryStrength();
        entry["gold"] = static_cast<int>(other->civStats.gold);
        entry["atWar"] = rel && rel->state == unciv::DiplomaticState::War;
        entry["canDeclareWar"] = g_world->diplomacy.canDeclareWar(player->civName, other->civName);
        entry["peaceTreatyTurns"] = g_world->diplomacy.peaceTreatyTurnsLeft(player->civName, other->civName);
        entry["openBordersUsToThem"] = g_world->diplomacy.hasOpenBorders(other->civName, player->civName);
        entry["openBordersThemToUs"] = g_world->diplomacy.hasOpenBorders(player->civName, other->civName);
        entry["friends"] = g_world->diplomacy.areFriends(player->civName, other->civName);
        entry["denouncedByUs"] = g_world->diplomacy.hasDenounced(player->civName, other->civName);
        entry["denouncedByThem"] = g_world->diplomacy.hasDenounced(other->civName, player->civName);
        entry["opinion"] = op.total;
        entry["attitude"] = op.attitude;
        nlohmann::json factors = nlohmann::json::array();
        for (const auto& [label, val] : op.factors)
            factors.push_back({{"label", label}, {"value", val}});
        entry["opinionFactors"] = factors;

        if (entry["atWar"].get<bool>()) {
            const unciv::PeaceEvaluation pe = g_world->diplomacy.evaluatePeace(player, other);
            entry["peaceEval"] = {
                {"willAccept", pe.willAccept},
                {"goldFromPlayer", pe.goldFromProposer},
                {"reason", pe.reason}
            };
        }

        nlohmann::json theirRes = nlohmann::json::array();
        for (const auto& [res, amt] : other->GetCivResources()) {
            if (!res || amt <= 0) continue;
            if (res->resourceClass != "Luxury" && res->resourceClass != "Strategic") continue;
            theirRes.push_back({
                {"type", res->type},
                {"name", spoken(res->name)},
                {"class", res->resourceClass},
                {"amount", amt}
            });
        }
        entry["resources"] = theirRes;
        rivals.push_back(entry);
    }
    out["rivals"] = rivals;
    return g_answerFor(out.dump());
}

WEBAPI_EXPORT const char* unciv_diplomacy_action(const char* actionJson) {
    nlohmann::json res = {{"ok", false}, {"message", "Invalid request."}};
    unciv::CivilizationInfo* player = playerCiv();
    unciv::TileMap* map = worldMap();
    if (!g_world || !player || !map || !actionJson) return g_answerFor(res.dump());

    nlohmann::json req = nlohmann::json::parse(actionJson, nullptr, false);
    if (req.is_discarded()) return g_answerFor(res.dump());

    const std::string action = req.value("action", "");
    const std::string targetName = req.value("target", "");
    unciv::CivilizationInfo* target = g_world->getCivByName(targetName);
    if (!target || target == player) {
        res["message"] = "Civilization not found.";
        return g_answerFor(res.dump());
    }

    std::string reply;
    if (action == "declare_war") {
        bool ok = g_world->diplomacy.declareWar(player, target, player->turns, map->civilizations);
        res["ok"] = ok;
        res["message"] = ok ? ("War declared on " + target->civName + "!")
                            : "Cannot declare war (peace treaty active or already at war).";
    } else if (action == "make_peace") {
        const unciv::PeaceEvaluation eval = g_world->diplomacy.evaluatePeace(player, target);
        if (!eval.willAccept) {
            res["ok"] = false;
            res["message"] = eval.reason;
        } else {
            bool ok = g_world->diplomacy.makePeace(player, target, eval.goldFromProposer, player->turns);
            res["ok"] = ok;
            res["message"] = ok ? eval.reason : "Unable to complete peace treaty.";
        }
    } else if (action == "open_borders") {
        const int gold = req.value("gold", 0);
        const bool mutual = req.value("mutual", true);
        bool ok = g_world->diplomacy.proposeOpenBorders(player, target, gold, mutual, reply);
        res["ok"] = ok;
        res["message"] = reply;
    } else if (action == "friendship") {
        bool ok = g_world->diplomacy.proposeFriendship(player, target, reply);
        res["ok"] = ok;
        res["message"] = reply;
    } else if (action == "denounce") {
        bool ok = g_world->diplomacy.denounce(player, target, reply);
        res["ok"] = ok;
        res["message"] = reply;
    } else if (action == "trade_resource") {
        const std::string offerRes = req.value("offerResource", "");
        const std::string reqRes = req.value("requestResource", "");
        const int gold = req.value("gold", 0);
        bool ok = g_world->diplomacy.proposeResourceTrade(player, target, offerRes, reqRes, gold, reply);
        res["ok"] = ok;
        res["message"] = reply;
    } else {
        res["message"] = "Unknown diplomatic action.";
    }
    if (res.value("ok", false)) {
        for (auto& city : player->Cities)
            if (city) city->updateCityStats();
        syncAfterPlayerAction();
    }
    return g_answerFor(res.dump());
}

WEBAPI_EXPORT const char* unciv_civilizations() {
    if (!g_loaded) g_loaded = unciv::GameBasics::instance().loadFromDirectory("data/jsons");
    nlohmann::json j = nlohmann::json::array();
    static const std::vector<std::string> playable = {
        "Babylon", "Rome", "Greece", "Egypt", "England",
        "France", "Russia", "China", "Arabia", "America"
    };
    const auto& leaders = unciv::GameBasics::instance().civilizationLeaders;
    const auto& colors = unciv::GameBasics::instance().civilizationColors;
    for (const std::string& name : playable) {
        auto lIt = leaders.find(name);
        auto cIt = colors.find(name);
        j.push_back({
            {"name", name},
            {"leader", lIt != leaders.end() ? lIt->second : ""},
            {"color", cIt != colors.end() ? cIt->second.first : "#3b82f6"},
            {"secondaryColor", cIt != colors.end() ? cIt->second.second : "#dbeafe"}
        });
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT int unciv_set_difficulty(const char* difficultyName) {
    if (!g_world || !difficultyName) return 0;
    g_world->setDifficulty(difficultyName);
    return 1;
}

WEBAPI_EXPORT const char* unciv_difficulties() {
    if (!g_loaded) g_loaded = unciv::GameBasics::instance().loadFromDirectory("data/jsons");
    nlohmann::json j = nlohmann::json::array();
    static const std::vector<std::string> order = {
        "Settler", "Chieftain", "Warlord", "Prince", "King", "Emperor", "Immortal", "Deity"
    };
    const auto& diffs = unciv::Database::instance().difficulties;
    for (const std::string& name : order) {
        auto it = diffs.find(name);
        if (it == diffs.end()) continue;
        j.push_back({
            {"name", it->second.name},
            {"baseHappiness", it->second.baseHappiness},
            {"unhappinessModifier", it->second.unhappinessModifier},
            {"researchCostModifier", it->second.researchCostModifier}
        });
    }
    return g_answerFor(j.dump());
}

WEBAPI_EXPORT const char* unciv_city(int cityIndex) {
    return g_answerFor(cityJson(cityIndex).dump());
}

WEBAPI_EXPORT const char* unciv_save() {
    if (!g_world) return g_answerFor("{}");
    return g_answerFor(g_world->toJson().dump());
}

WEBAPI_EXPORT const char* unciv_load(const char* save) {
    if (!save) return g_answerFor("{}");
    if (!g_loaded) g_loaded = unciv::GameBasics::instance().loadFromDirectory("data/jsons");
    nlohmann::json j = nlohmann::json::parse(save, nullptr, false);
    if (j.is_discarded()) return g_answerFor("{\"error\":\"that is not a game\"}");
    g_world = unciv::GameInfo::fromJson(j);
    if (!g_game) g_game = std::make_unique<unciv::game::UnCivGame>();
    g_game->civInfo = g_world->playerCiv();
    unciv::game::UnCivGame::Current = g_game.get();
    syncAfterPlayerAction();
    return g_answerFor(stateJson().dump());
}

WEBAPI_EXPORT int unciv_continue_game() {
    if (!g_world) return 0;
    g_world->continueAfterVictory = true;
    return 1;
}

} // extern "C"
