#include "models/GameInfo.hpp"

#include <algorithm>
#include <cstdlib>
#include <unordered_set>

#include "data/Database.hpp"
#include "game/UnCivGame.hpp"
#include "models/Battle.hpp"
#include "models/Building.hpp"
#include "models/CityInfo.hpp"
#include "models/DisplayName.hpp"
#include "models/GameBasics.hpp"
#include "models/MapGenerator.hpp"
#include "models/Technology.hpp"
#include "models/Unit.hpp"

namespace unciv {

namespace {

// Candidate playable civilizations that ship with complete 30-city name lists.
const std::vector<std::string>& defaultCivPool() {
    static const std::vector<std::string> pool = {
        "Babylon", "Rome", "Greece", "Egypt", "England",
        "France", "Russia", "China", "Arabia", "America"
    };
    return pool;
}

std::pair<std::string, std::string> colorsForCiv(const std::string& civName, int idx) {
    const auto& palette = GameBasics::instance().civilizationColors;
    const auto it = palette.find(civName);
    if (it != palette.end()) return it->second;
    static const std::vector<std::pair<std::string, std::string>> fallback = {
        {"#3b82f6", "#dbeafe"}, {"#8b5cf6", "#fde047"}, {"#06b6d4", "#ecfeff"},
        {"#eab308", "#7c2d12"}, {"#dc2626", "#fef2f2"}, {"#10b981", "#ecfdf5"},
        {"#ea580c", "#fff7ed"}, {"#d97706", "#fef3c7"}
    };
    return fallback[static_cast<std::size_t>(idx) % fallback.size()];
}

std::string leaderForCiv(const std::string& civName) {
    const auto& leaders = GameBasics::instance().civilizationLeaders;
    const auto it = leaders.find(civName);
    return it != leaders.end() ? it->second : "";
}

std::string resolveTechType(const std::string& nameOrType) {
    const auto& techs = GameBasics::instance().technologies;
    if (techs.count(nameOrType)) return nameOrType;
    for (const auto& [type, ptr] : techs) {
        if (NameEquals(type, nameOrType)) return type;
    }
    return "";
}

} // namespace

CivilizationInfo* GameInfo::playerCiv() const {
    for (const auto& civ : civilizations) {
        if (civ && civ->isPlayer) return civ.get();
    }
    return civilizations.empty() ? nullptr : civilizations[0].get();
}

CivilizationInfo* GameInfo::getCivByName(const std::string& name) const {
    for (const auto& civ : civilizations) {
        if (civ && civ->civName == name) return civ.get();
    }
    return nullptr;
}

CivilizationInfo* GameInfo::getCivByOwner(int owner) const {
    for (const auto& civ : civilizations) {
        if (civ && civ->ownerId == owner) return civ.get();
    }
    return nullptr;
}

void GameInfo::wirePointers() {
    if (!tileMap) return;
    tileMap->civilizations.clear();
    tileMap->diplomacy = &diplomacy;
    CivilizationInfo* player = playerCiv();

    for (auto& civ : civilizations) {
        if (!civ) continue;
        civ->tileMap = tileMap.get();
        civ->Tech.civInfo = civ.get();
        civ->goldenAges.civInfo = civ.get();
        civ->greatPeople.civInfo = civ.get();
        tileMap->civilizations.push_back(civ.get());
        for (auto& city : civ->Cities) {
            if (!city) continue;
            city->civInfo = civ.get();
            city->cityBuildings.cityInfo = city.get();
        }
    }

    for (auto& ownedTile : tileMap->tiles) {
        if (!ownedTile) continue;
        CivilizationInfo* ownerCiv = getCivByName(ownedTile->owner);
        ownedTile->civInfo = ownerCiv ? ownerCiv : player;
    }
}

bool GameInfo::startNewGame(const std::string& playerCivName,
                            const std::string& difficultyName,
                            int numRivals,
                            int mapWidth,
                            int mapHeight,
                            unsigned int seed) {
    winnerCivName.clear();
    victoryType.clear();
    continueAfterVictory = false;
    diplomacy = DiplomacyManager();
    civilizations.clear();

    difficulty = difficultyName.empty() ? "Chieftain" : difficultyName;
    numRivals = std::max(0, std::min(7, numRivals));
    mapWidth = std::max(20, std::min(64, mapWidth));
    mapHeight = std::max(16, std::min(44, mapHeight));

    if (seed > 0) std::srand(seed);

    tileMap = std::make_unique<TileMap>(mapWidth, mapHeight);
    RandomMapGenerator generator(*tileMap, seed);
    generator.generate();

    // Build list of civilizations: player first, then distinct rivals.
    std::vector<std::string> chosenNames;
    std::string playerChoice = playerCivName.empty() ? "Babylon" : playerCivName;
    chosenNames.push_back(playerChoice);

    std::vector<std::string> candidates;
    for (const std::string& name : defaultCivPool()) {
        if (name != playerChoice) candidates.push_back(name);
    }
    // Shuffle rival candidates deterministically using std::rand.
    for (int i = static_cast<int>(candidates.size()) - 1; i > 0; --i) {
        int j = std::rand() % (i + 1);
        std::swap(candidates[i], candidates[j]);
    }
    for (int i = 0; i < numRivals && i < static_cast<int>(candidates.size()); ++i) {
        chosenNames.push_back(candidates[i]);
    }

    const int totalCivs = static_cast<int>(chosenNames.size());
    std::vector<TileInfo*> starts = generator.chooseStartingLocations(totalCivs);
    const int actualCivs = std::min(totalCivs, static_cast<int>(starts.size()));

    const Database::DifficultyData* diffData = Database::instance().getDifficulty(difficulty);

    for (int i = 0; i < actualCivs; ++i) {
        auto civ = std::make_unique<CivilizationInfo>();
        civ->civName = chosenNames[i];
        civ->isPlayer = (i == 0);
        // 0 = player, 1 = barbarians (kBarbarianOwner), 2..N = AI rivals.
        civ->ownerId = (i == 0) ? kPlayerOwner : (kBarbarianOwner + i);
        civ->difficulty = difficulty;
        civ->leaderName = leaderForCiv(civ->civName);
        auto [c1, c2] = colorsForCiv(civ->civName, i);
        civ->color = c1;
        civ->secondaryColor = c2;
        // Every civilization starts with Agriculture (standard Civ V / Unciv rule).
        if (GameBasics::instance().technologies.count("TECH_AGRICULTURE"))
            civ->Tech.AddTechnology("TECH_AGRICULTURE");
        // Higher difficulties grant AI rivals their starting bonus techs.
        if (!civ->isPlayer && diffData) {
            for (const std::string& freeTech : diffData->aiFreeTechs) {
                const std::string resolved = resolveTechType(freeTech);
                if (!resolved.empty()) civ->Tech.AddTechnology(resolved);
            }
        }
        civilizations.push_back(std::move(civ));
    }

    wirePointers();

    // Place starting units for every civilization.
    for (int i = 0; i < actualCivs; ++i) {
        CivilizationInfo* civ = civilizations[i].get();
        const Vector2 start((float)starts[i]->x, (float)starts[i]->y);
        tileMap->placeUnitNearTile(start, "Settler", civ->ownerId);
        tileMap->placeUnitNearTile(start, "Warrior", civ->ownerId);
        if (civ->isPlayer) {
            tileMap->placeUnitNearTile(start, "Scout", civ->ownerId);
        } else {
            // AI rivals start with an extra scout or warrior on higher difficulties.
            if (difficulty == "King" || difficulty == "Emperor" ||
                difficulty == "Immortal" || difficulty == "Deity") {
                tileMap->placeUnitNearTile(start, "Scout", civ->ownerId);
            }
            if (difficulty == "Emperor" || difficulty == "Immortal" || difficulty == "Deity") {
                tileMap->placeUnitNearTile(start, "Warrior", civ->ownerId);
            }
        }
    }

    // Place initial barbarians in unseen areas.
    const int initialBarbs = std::max(5, (mapWidth * mapHeight) / 180);
    for (int i = 0; i < initialBarbs; ++i) tileMap->placeBarbarianUnit();

    updatePlayerExplored();
    checkContacts();
    return true;
}

void GameInfo::setDifficulty(const std::string& difficultyName) {
    difficulty = difficultyName;
    for (auto& civ : civilizations) {
        if (civ) civ->difficulty = difficultyName;
    }
}

void GameInfo::updatePlayerExplored() {
    CivilizationInfo* player = playerCiv();
    if (!tileMap || !player) return;
    for (TileInfo* tile : tileMap->getTilesViewableTo(player->ownerId)) {
        if (tile) tile->explored = true;
    }
}

void GameInfo::checkContacts() {
    if (!tileMap) return;
    const int turn = playerCiv() ? playerCiv()->turns : 0;

    for (std::size_t i = 0; i < civilizations.size(); ++i) {
        CivilizationInfo* civA = civilizations[i].get();
        if (!civA || civA->IsDefeated()) continue;
        const std::vector<TileInfo*> viewA = tileMap->getTilesViewableTo(civA->ownerId);
        for (TileInfo* tile : viewA) {
            if (!tile) continue;
            // Sighting another civ's territory/city triggers first contact.
            if (!tile->owner.empty() && tile->owner != civA->civName) {
                if (CivilizationInfo* civB = getCivByName(tile->owner)) {
                    if (!civB->IsDefeated()) diplomacy.meet(civA, civB, turn);
                }
            }
            // Sighting another civ's unit triggers first contact.
            for (int unitId : tile->unitIds) {
                Unit* u = UnitRegistry::instance().findById(unitId);
                if (!u || u->owner == civA->ownerId || u->owner == kBarbarianOwner) continue;
                if (CivilizationInfo* civB = getCivByOwner(u->owner)) {
                    if (!civB->IsDefeated()) diplomacy.meet(civA, civB, turn);
                }
            }
        }
    }
}

void GameInfo::runAiCityProduction(CivilizationInfo* ai) {
    if (!ai || !tileMap) return;

    int workers = 0, settlers = 0, military = 0;
    for (const Unit* u : UnitRegistry::instance().allUnits()) {
        if (!u || u->owner != ai->ownerId) continue;
        if (NameEquals(u->getName(), "Worker")) workers++;
        else if (NameEquals(u->getName(), "Settler")) settlers++;
        else if (!u->isCivilian()) military++;
    }

    bool atWarWithAnyone = false;
    for (const auto& other : civilizations) {
        if (other && other.get() != ai && !other->IsDefeated() &&
            diplomacy.areAtWar(ai->civName, other->civName)) {
            atWarWithAnyone = true;
            break;
        }
    }

    const int desiredCities = 3 + std::min(2, ai->turns / 60);
    const int desiredMilitary = std::max(2, static_cast<int>(ai->Cities.size()) * (atWarWithAnyone ? 3 : 2));

    for (auto& city : ai->Cities) {
        if (!city) continue;
        const std::string& cur = city->cityBuildings.CurrentBuilding;
        // Let the city finish a valid construction in progress unless under siege.
        const bool underAttack = city->health < city->getMaxHealth();
        if (!underAttack && !cur.empty() && !CityBuildings::IsSpecialConstruction(cur)) {
            const IConstruction* c = city->cityBuildings.GetConstruction(cur);
            if (c && c->isBuildable(&city->cityBuildings)) continue;
        }

        const auto buildable = city->cityBuildings.GetBuildableBuildings();
        auto canBuild = [&](const std::string& name) {
            return std::find(buildable.begin(), buildable.end(), name) != buildable.end();
        };

        auto pickBestMilitary = [&]() -> std::string {
            std::string best;
            int bestScore = -1;
            for (const std::string& name : buildable) {
                const Unit* u = city->cityBuildings.GetGameUnit(name);
                if (!u || u->isCivilian()) continue;
                int score = std::max(u->strength, u->rangedStrength) * 10 - u->cost / 10;
                if (u->isRanged()) score += 8;
                if (score > bestScore) { bestScore = score; best = name; }
            }
            return best;
        };

        if (underAttack || military < desiredMilitary) {
            const std::string mil = pickBestMilitary();
            if (!mil.empty()) {
                city->cityBuildings.CurrentBuilding = mil;
                military++;
                continue;
            }
        }

        if (workers < static_cast<int>(ai->Cities.size()) && canBuild("Worker")) {
            city->cityBuildings.CurrentBuilding = "Worker";
            workers++;
            continue;
        }

        if (!atWarWithAnyone &&
            static_cast<int>(ai->Cities.size()) + settlers < desiredCities &&
            city->population >= 3 &&
            ai->GetHappinessForNextTurn() >= 3 &&
            canBuild("Settler")) {
            city->cityBuildings.CurrentBuilding = "Settler";
            settlers++;
            continue;
        }

        // Priority infrastructure buildings.
        static const std::vector<std::string> buildingOrder = {
            "BUILDING_MONUMENT", "BUILDING_GRANARY", "BUILDING_LIBRARY",
            "BUILDING_WALLS", "BUILDING_MARKET", "BUILDING_BARRACKS",
            "BUILDING_WATER_MILL", "BUILDING_COLOSSEUM", "BUILDING_UNIVERSITY",
            "BUILDING_WORKSHOP", "BUILDING_BANK", "BUILDING_CASTLE"
        };
        bool picked = false;
        for (const std::string& b : buildingOrder) {
            if (canBuild(b)) {
                city->cityBuildings.CurrentBuilding = b;
                picked = true;
                break;
            }
        }
        if (picked) continue;

        // Otherwise build military or any available non-civilian building.
        const std::string mil = pickBestMilitary();
        if (!mil.empty()) {
            city->cityBuildings.CurrentBuilding = mil;
        } else {
            city->cityBuildings.ChooseNextBuilding();
        }
    }
}

void GameInfo::runAiDiplomacy(CivilizationInfo* ai) {
    if (!ai || !tileMap || ai->IsDefeated()) return;
    if (ai->turns < 25) return; // Early exploration grace period.

    const int myMil = ai->getMilitaryStrength();
    for (auto& otherPtr : civilizations) {
        CivilizationInfo* other = otherPtr.get();
        if (!other || other == ai || other->IsDefeated()) continue;
        if (!diplomacy.haveMet(ai->civName, other->civName)) continue;

        if (diplomacy.areAtWar(ai->civName, other->civName)) {
            // If losing badly against another AI, try signing peace.
            if (!other->isPlayer) {
                const PeaceEvaluation eval = diplomacy.evaluatePeace(ai, other);
                if (eval.willAccept && eval.goldFromProposer <= ai->civStats.gold) {
                    diplomacy.makePeace(ai, other, eval.goldFromProposer, ai->turns);
                }
            }
            continue;
        }

        if (!diplomacy.canDeclareWar(ai->civName, other->civName)) continue;
        const OpinionBreakdown op = diplomacy.getOpinion(ai, other);
        const int otherMil = std::max(1, other->getMilitaryStrength());

        // Opportunistic war declaration when hostile and noticeably stronger.
        const bool veryHostile = op.total <= -35 && myMil >= otherMil * 1.3f;
        const bool greedyAttack = op.total <= -15 && myMil >= otherMil * 2.2f && myMil >= 25;
        if ((veryHostile || greedyAttack) && (std::rand() % 18 == 0)) {
            diplomacy.declareWar(ai, other, ai->turns, tileMap->civilizations);
            break;
        }
    }
}

void GameInfo::runAiTurn(CivilizationInfo* ai) {
    if (!ai || !tileMap || ai->IsDefeated()) return;

    // Make sure UnCivGame::Current points at this AI while its turn evaluates
    // policy-dependent building stats and costs.
    CivilizationInfo* prevCurrent =
        game::UnCivGame::Current ? game::UnCivGame::Current->civInfo : nullptr;
    if (game::UnCivGame::Current) game::UnCivGame::Current->civInfo = ai;

    ai->StartTurn();
    runAiDiplomacy(ai);
    runAiCityProduction(ai);
    Battle::automateMoves(tileMap.get(), ai->ownerId);
    ai->EndTurn();
    ai->GreatPersonPointsForTurn();
    for (auto& city : ai->Cities)
        if (city) city->updateCityStats();
    ai->turns += 1;

    if (game::UnCivGame::Current) game::UnCivGame::Current->civInfo = prevCurrent;
}

void GameInfo::checkVictoryConditions() {
    if (!winnerCivName.empty() && continueAfterVictory) return;
    CivilizationInfo* player = playerCiv();
    if (!player) return;

    if (player->IsDefeated()) {
        winnerCivName = "";
        victoryType = "Defeat";
        return;
    }

    for (const auto& civ : civilizations) {
        if (!civ || civ->IsDefeated()) continue;
        if (civ->HasWonScienceVictory()) {
            winnerCivName = civ->civName;
            victoryType = "Science";
            return;
        }
        if (civ->HasWonCulturalVictory()) {
            winnerCivName = civ->civName;
            victoryType = "Cultural";
            return;
        }
        if (civ->HasWonDominationVictory()) {
            winnerCivName = civ->civName;
            victoryType = "Domination";
            return;
        }
    }
}

void GameInfo::nextTurn() {
    CivilizationInfo* player = playerCiv();
    if (!player || !tileMap) return;

    player->notifications.clear();
    if (game::UnCivGame::Current) game::UnCivGame::Current->civInfo = player;

    // 1. Finish the player's turn (cities produce/grow, workers progress, units heal).
    player->EndTurn();
    player->GreatPersonPointsForTurn();

    // 2. Run every living AI rival civilization's turn.
    for (auto& civ : civilizations) {
        if (!civ || civ->isPlayer || civ->IsDefeated()) continue;
        runAiTurn(civ.get());
    }

    // 3. Barbarians act and periodically spawn in unseen territory (capped).
    int barbCount = 0;
    for (Unit* u : UnitRegistry::instance().allUnits()) {
        if (!u || u->owner != kBarbarianOwner) continue;
        u->movesLeft = static_cast<float>(u->maxMoves);
        u->attacksLeft = u->getMaxAttacks();
        barbCount++;
    }
    Battle::automateMoves(tileMap.get(), kBarbarianOwner);
    if (player->turns % 10 == 0 && barbCount < 10) {
        tileMap->placeBarbarianUnit();
    }

    // 4. Advance diplomatic timers & trade deals.
    diplomacy.nextTurn(tileMap->civilizations);

    // 5. Start the player's new turn (restore moves, execute queued orders).
    if (game::UnCivGame::Current) game::UnCivGame::Current->civInfo = player;
    player->StartTurn();
    for (auto& city : player->Cities)
        if (city) city->updateCityStats();
    player->turns += 1;

    // 6. Refresh fog of war, diplomatic contacts, and victory state.
    updatePlayerExplored();
    checkContacts();
    checkVictoryConditions();
}

nlohmann::json GameInfo::toJson() const {
    nlohmann::json j;
    j["version"] = 2;
    j["difficulty"] = difficulty;
    j["winnerCivName"] = winnerCivName;
    j["victoryType"] = victoryType;
    j["continueAfterVictory"] = continueAfterVictory;
    if (tileMap) j["tileMap"] = tileMap->toJson();
    j["diplomacy"] = diplomacy.toJson();
    j["civilizations"] = nlohmann::json::array();
    for (const auto& civ : civilizations) {
        if (!civ) continue;
        // Serialize each civilization without duplicating the shared tileMap inside it.
        TileMap* savedMap = civ->tileMap;
        civ->tileMap = nullptr;
        j["civilizations"].push_back(civ->toJson());
        civ->tileMap = savedMap;
    }
    return j;
}

std::unique_ptr<GameInfo> GameInfo::fromJson(const nlohmann::json& j) {
    auto game = std::make_unique<GameInfo>();

    // Backwards compatibility with version 1 single-civ saves.
    if (!j.contains("civilizations")) {
        auto civ = CivilizationInfo::fromJson(j);
        game->difficulty = civ->difficulty;
        game->tileMap.reset(civ->tileMap);
        civ->tileMap = game->tileMap.get();
        civ->isPlayer = true;
        civ->ownerId = kPlayerOwner;
        game->civilizations.push_back(std::move(civ));
        game->wirePointers();
        return game;
    }

    game->difficulty = j.value("difficulty", "Chieftain");
    game->winnerCivName = j.value("winnerCivName", "");
    game->victoryType = j.value("victoryType", "");
    game->continueAfterVictory = j.value("continueAfterVictory", false);
    if (j.contains("tileMap")) game->tileMap = TileMap::fromJson(j["tileMap"]);
    if (j.contains("diplomacy")) game->diplomacy.fromJson(j["diplomacy"]);

    for (const auto& civJson : j["civilizations"]) {
        auto civ = CivilizationInfo::fromJson(civJson);
        game->civilizations.push_back(std::move(civ));
    }

    game->wirePointers();
    for (auto& civ : game->civilizations) {
        if (!civ) continue;
        for (auto& city : civ->Cities)
            if (city) city->updateCityStats();
    }
    return game;
}

} // namespace unciv
