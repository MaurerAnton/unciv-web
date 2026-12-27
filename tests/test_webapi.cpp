#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "models/Battle.hpp"
#include "models/GameBasics.hpp"
#include "models/HexMath.hpp"
#include "models/TileMap.hpp"
#include "models/Unit.hpp"

extern "C" {
const char* unciv_new_game(int seed);
const char* unciv_new_game_ex(const char* civName, const char* difficulty,
                              int numRivals, int width, int height, int seed);
const char* unciv_state();
void unciv_next_turn();
const char* unciv_constructions(int cityIndex);
int unciv_set_production(int cityIndex, const char* what);
int unciv_buy(int cityIndex, const char* what);
int unciv_move_unit(int unitId, int x, int y);
const char* unciv_reachable_tiles(int unitId);
int unciv_do_action(int unitId, const char* actionName);
const char* unciv_worker_improvements(int unitId);
int unciv_build_improvement(int unitId, const char* improvementName);
const char* unciv_unit_promotions(int unitId);
int unciv_promote_unit(int unitId, const char* promotionName);
const char* unciv_attack_targets(int unitId);
int unciv_attack(int attackerId, int defenderId);
int unciv_attack_city(int attackerId, int cityX, int cityY);
const char* unciv_city_bombard_targets(int cityIndex);
int unciv_city_bombard(int cityIndex, int targetUnitId);
int unciv_buy_tile(int cityIndex, int x, int y);
int unciv_toggle_tile_work(int cityIndex, int x, int y);
int unciv_assign_specialist(int cityIndex, const char* buildingName,
                            const char* statType, int delta);
int unciv_toggle_raze(int cityIndex);
const char* unciv_techs();
int unciv_choose_tech(const char* techName);
const char* unciv_policies();
int unciv_adopt_policy(const char* policyName);
int unciv_pick_great_person(const char* unitName);
const char* unciv_diplomacy();
const char* unciv_diplomacy_action(const char* actionJson);
const char* unciv_civilizations();
const char* unciv_difficulties();
int unciv_set_difficulty(const char* difficultyName);
const char* unciv_city(int cityIndex);
const char* unciv_save();
const char* unciv_load(const char* save);
int unciv_continue_game();
}

using json = nlohmann::json;

static json J(const char* s) { return json::parse(s); }

int main() {
    std::cout << "[1/10] Testing odd-q hex coordinate symmetry and distance..." << std::endl;
    {
        unciv::TileMap tm(20, 14);
        for (int y = 0; y < tm.height; ++y) {
            for (int x = 0; x < tm.width; ++x) {
                auto nbs = tm.getNeighbors(x, y);
                auto adj = unciv::HexMath::GetAdjacentVectors(unciv::Vector2((float)x, (float)y));
                auto ring1 = tm.getTilesInDistance(unciv::Vector2((float)x, (float)y), 1);
                assert(ring1.size() == nbs.size() + 1);
                for (auto [nx, ny] : nbs) {
                    assert(unciv::TileMap::hexDistance(x, y, nx, ny) == 1);
                    assert(unciv::HexMath::GetDistance(unciv::Vector2((float)x, (float)y),
                                                       unciv::Vector2((float)nx, (float)ny)) == 1);
                    auto back = tm.getNeighbors(nx, ny);
                    bool symmetric = false;
                    for (auto [bx, by] : back)
                        if (bx == x && by == y) symmetric = true;
                    assert(symmetric);
                }
                for (const auto& v : adj) {
                    int ax = (int)v.x, ay = (int)v.y;
                    if (ax >= 0 && ax < tm.width && ay >= 0 && ay < tm.height) {
                        bool found = false;
                        for (auto [nx, ny] : nbs)
                            if (nx == ax && ny == ay) found = true;
                        assert(found);
                    }
                }
            }
        }
    }

    std::cout << "[2/10] Testing multi-civ game setup, deterministic seed, and starting techs..." << std::endl;
    json civsList = J(unciv_civilizations());
    assert(civsList.size() >= 10);
    json diffsList = J(unciv_difficulties());
    assert(diffsList.size() == 8);

    json st = J(unciv_new_game_ex("Rome", "Prince", 3, 36, 24, 12345));
    assert(st["civName"] == "Rome");
    assert(st["difficulty"] == "Prince");
    assert(st["civilizations"].size() == 4);
    bool hasAgri = false;
    for (const auto& t : st["tech"]["researched"])
        if (t == "TECH_AGRICULTURE") hasAgri = true;
    assert(hasAgri);

    std::cout << "[3/10] Testing unit movement, reachable tiles, and founding a city..." << std::endl;
    int settlerId = -1, warriorId = -1, scoutId = -1;
    for (const auto& u : st["units"]) {
        if (!u["mine"].get<bool>()) continue;
        if (u["name"] == "Settler") settlerId = u["id"];
        if (u["name"] == "Warrior") warriorId = u["id"];
        if (u["name"] == "Scout") scoutId = u["id"];
    }
    assert(settlerId > 0 && warriorId > 0 && scoutId > 0);

    json reach = J(unciv_reachable_tiles(scoutId));
    assert(!reach.empty());
    int destX = reach[0]["x"], destY = reach[0]["y"];
    assert(unciv_move_unit(scoutId, destX, destY) == 1);

    assert(unciv_do_action(settlerId, "Found City") == 1);
    st = J(unciv_state());
    assert(st["cities"].size() == 1);
    assert(st["cities"][0]["name"] == "Rome");
    assert(st["cities"][0]["capital"] == true);

    std::cout << "[4/10] Testing unit tech prerequisites, fortify, and citizen toggling..." << std::endl;
    json cons = J(unciv_constructions(0));
    bool foundInfantry = false, foundWorker = false, foundWarrior = false;
    for (const auto& c : cons) {
        if (c["type"] == "Infantry") foundInfantry = true;
        if (c["type"] == "Worker") foundWorker = true;
        if (c["type"] == "Warrior") foundWarrior = true;
    }
    assert(!foundInfantry); // Must NOT be buildable on Turn 1.
    assert(foundWorker && foundWarrior);

    assert(unciv_set_production(0, "Worker") == 1);
    assert(unciv_choose_tech("TECH_MINING") == 1);

    // Fortify & Wake up on warrior.
    assert(unciv_do_action(warriorId, "Fortify") == 1);
    st = J(unciv_state());
    for (const auto& u : st["units"]) {
        if (u["id"] == warriorId) assert(u["fortified"] == true);
    }
    assert(unciv_do_action(warriorId, "Wake up") == 1);

    // Toggle a workable tile in city range.
    const auto& workable = st["cities"][0]["workableTiles"];
    if (!workable.empty()) {
        int wx = workable[0]["x"], wy = workable[0]["y"];
        assert(unciv_toggle_tile_work(0, wx, wy) == 1);
    }

    std::cout << "[5/10] Testing multi-turn simulation with 3 AI rivals & barbarians (30 turns)..." << std::endl;
    assert(unciv_do_action(scoutId, "Explore") == 1);
    int policyPromptTurn = -1;
    for (int t = 0; t < 30; ++t) {
        unciv_next_turn();
        st = J(unciv_state());
        // Verify player policies are NOT auto-adopted behind the player's back.
        if (st["canAdoptPolicy"].get<bool>() && policyPromptTurn < 0) {
            policyPromptTurn = st["turn"];
            assert(st["policies"].empty());
            assert(unciv_adopt_policy("Tradition") == 1);
            st = J(unciv_state());
            assert(!st["policies"].empty());
        }
        // Pick next tech if finished.
        if (st["tech"]["currentType"].get<std::string>().empty()) {
            json techs = J(unciv_techs());
            for (const auto& tk : techs) {
                if (tk["canResearch"].get<bool>()) {
                    assert(unciv_choose_tech(tk["type"].get<std::string>().c_str()) == 1);
                    break;
                }
            }
        }
    }
    st = J(unciv_state());
    assert(st["turn"] == 30);
    int totalAiCities = 0;
    for (const auto& c : st["civilizations"]) {
        if (!c["isPlayer"].get<bool>()) totalAiCities += c["citiesCount"].get<int>();
    }
    std::cout << "    AI total cities after 30 turns: " << totalAiCities << std::endl;
    assert(totalAiCities >= 2);

    std::cout << "[6/10] Testing worker improvement list & building improvement..." << std::endl;
    int workerId = -1;
    for (const auto& u : st["units"]) {
        if (u["mine"].get<bool>() && u["name"] == "Worker") {
            workerId = u["id"];
            break;
        }
    }
    if (workerId < 0) {
        unciv_set_production(0, "Worker");
        for (int i = 0; i < 15 && workerId < 0; ++i) {
            unciv_next_turn();
            st = J(unciv_state());
            for (const auto& u : st["units"])
                if (u["mine"].get<bool>() && u["name"] == "Worker") workerId = u["id"];
        }
    }
    assert(workerId > 0);
    // Step worker off city center onto a nearby owned tile if possible.
    json wReach = J(unciv_reachable_tiles(workerId));
    if (!wReach.empty()) {
        unciv_move_unit(workerId, wReach[0]["x"], wReach[0]["y"]);
    }
    json wImps = J(unciv_worker_improvements(workerId));
    if (!wImps.empty()) {
        std::string firstImp = wImps[0]["type"];
        assert(unciv_build_improvement(workerId, firstImp.c_str()) == 1);
    }

    std::cout << "[7/10] Testing tile purchase and unit promotion mechanics..." << std::endl;
    st = J(unciv_state());
    for (const auto& bt : st["cities"][0]["buyableTiles"]) {
        if (bt["affordable"].get<bool>()) {
            assert(unciv_buy_tile(0, bt["x"], bt["y"]) == 1);
            break;
        }
    }
    unciv::Unit* wUnit = unciv::UnitRegistry::instance().findById(warriorId);
    if (wUnit) {
        wUnit->experience = 15;
        assert(wUnit->canPromote());
        json promos = J(unciv_unit_promotions(warriorId));
        assert(!promos.empty());
        assert(unciv_promote_unit(warriorId, "Shock I") == 1);
        assert(wUnit->level == 2);
        assert(wUnit->hasUnique("+15% Strength in Open terrain"));
    }

    std::cout << "[8/10] Testing diplomacy actions..." << std::endl;
    json diplo = J(unciv_diplomacy());
    std::cout << "    Met rivals so far: " << diplo["rivals"].size() << std::endl;
    if (!diplo["rivals"].empty()) {
        std::string target = diplo["rivals"][0]["civName"];
        if (!diplo["rivals"][0]["atWar"].get<bool>() && diplo["rivals"][0]["canDeclareWar"].get<bool>()) {
            json res = J(unciv_diplomacy_action(
                json({{"action", "declare_war"}, {"target", target}}).dump().c_str()));
            assert(res["ok"] == true);
            json diploAfter = J(unciv_diplomacy());
            bool nowAtWar = false;
            for (const auto& r : diploAfter["rivals"])
                if (r["civName"] == target && r["atWar"].get<bool>()) nowAtWar = true;
            assert(nowAtWar);
        }
    }

    std::cout << "[9/10] Testing ranged attack (no teleport on kill) & combat safety..." << std::endl;
    {
        unciv::TileMap tm(12, 12);
        for (int y = 0; y < 12; ++y)
            for (int x = 0; x < 12; ++x)
                if (auto* t = tm.getTile(x, y)) t->terrain = "TERRAIN_GRASSLAND";
        unciv::Unit* archer = tm.placeUnitNearTile(unciv::Vector2(4, 4), "Archer", unciv::kPlayerOwner);
        unciv::Unit* barb = tm.placeUnitNearTile(unciv::Vector2(6, 4), "Warrior", unciv::kBarbarianOwner);
        assert(archer && barb);
        const int archerStartX = archer->x, archerStartY = archer->y;
        barb->health = 1; // Guarantee lethal ranged strike.
        assert(unciv::Battle::canReach(archer, tm.getTile(barb->x, barb->y)));
        unciv::Battle::attack(archer, barb, &tm);
        // Ranged unit MUST remain on its starting tile, never teleporting onto defender's tile!
        assert(archer->x == archerStartX && archer->y == archerStartY);
        assert(archer->experience > 0);
    }

    std::cout << "[10/10] Testing full Save/Load roundtrip fidelity..." << std::endl;
    st = J(unciv_state());
    const int savedTurn = st["turn"];
    const int savedPop = st["cities"][0]["population"];
    const std::string savedCiv = st["civName"];
    const std::string savedBlob = unciv_save();
    assert(savedBlob.size() > 500);

    unciv_new_game_ex("Egypt", "Settler", 1, 28, 20, 999);
    json loaded = J(unciv_load(savedBlob.c_str()));
    assert(!loaded.contains("error"));
    assert(loaded["civName"] == savedCiv);
    assert(loaded["turn"] == savedTurn);
    assert(loaded["cities"][0]["population"] == savedPop);
    assert(loaded["civilizations"].size() == 4);

    // Run 10 more turns after load to verify all pointers and registries re-wired cleanly.
    for (int t = 0; t < 10; ++t) unciv_next_turn();
    loaded = J(unciv_state());
    assert(loaded["turn"] == savedTurn + 10);

    std::cout << "ALL 10 END-TO-END TESTS PASSED SUCCESSFULLY!" << std::endl;
    return 0;
}
