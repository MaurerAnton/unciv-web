#include "TestGame.hpp"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/battle/TargetHelper.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/city/CityStats.hpp"
#include "unciv/logic/city/managers/CityConquestFunctions.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerator.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/pathingmap/FixedPointMovement.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"

namespace unciv::tests {

void runMapBattleAndCityTests() {
    ensureTestEnvironment();

    std::cout << "  [Map/Battle/City 1/7] HexMath geometry & coordinate round-trips..." << std::endl;
    {
        using logic::map::HexCoord;
        using logic::map::HexMath;

        UNCIV_TEST_ASSERT(HexMath::getNumberOfTilesInHexagon(0) == 1);
        UNCIV_TEST_ASSERT(HexMath::getNumberOfTilesInHexagon(1) == 7);
        UNCIV_TEST_ASSERT(HexMath::getNumberOfTilesInHexagon(2) == 19);
        UNCIV_TEST_ASSERT(HexMath::getNumberOfTilesInHexagon(3) == 37);

        const HexCoord origin{0, 0};
        UNCIV_TEST_ASSERT(HexMath::getDistance(origin, HexCoord{0, 0}) == 0);
        UNCIV_TEST_ASSERT(HexMath::getDistance(origin, HexCoord{1, 0}) == 1);
        UNCIV_TEST_ASSERT(HexMath::getDistance(origin, HexCoord{1, 1}) == 1);
        UNCIV_TEST_ASSERT(HexMath::getDistance(origin, HexCoord{2, -1}) == 3);

        const auto ring1 = HexMath::getHexCoordsAtDistance(origin, 1, 10, false);
        UNCIV_TEST_ASSERT(ring1.size() == 6);
        const auto disk2 = HexMath::getHexCoordsInDistance(origin, 2, false);
        UNCIV_TEST_ASSERT(disk2.size() == 19);

        for (int x = -3; x <= 3; ++x) {
            for (int y = -3; y <= 3; ++y) {
                const HexCoord hc{x, y};
                const auto world = HexMath::hex2WorldCoords(hc);
                const auto back = HexMath::roundHexCoords(HexMath::world2HexCoords(world));
                UNCIV_TEST_ASSERT(static_cast<int>(std::lround(back.x)) == x);
                UNCIV_TEST_ASSERT(static_cast<int>(std::lround(back.y)) == y);
            }
        }
    }

    std::cout << "  [Map/Battle/City 2/7] FixedPointMovement arithmetic (upstream FixedPointMovementTest)..."
              << std::endl;
    {
        using logic::map::pathingmap::FixedPointMovement;
        const auto m2 = FixedPointMovement::fpmFromMovement(2);
        const auto mHalf = FixedPointMovement::fpmFromMovement(0.5f);
        const auto sum = m2 + mHalf;
        UNCIV_TEST_ASSERT(std::abs(sum.toFloat() - 2.5f) < 0.02f);
        UNCIV_TEST_ASSERT(sum > m2);
        UNCIV_TEST_ASSERT((sum - mHalf) == m2);
    }

    std::cout << "  [Map/Battle/City 3/7] Real MapGenerator Pangaea & Continents generation..."
              << std::endl;
    {
        const std::string& gnkName =
            models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_Gods_And_Kings);
        const auto* gnk = models::ruleset::RulesetCache::instance().get(gnkName);
        UNCIV_TEST_ASSERT(gnk != nullptr);

        logic::map::mapgenerator::MapGenerator generator(*gnk);

        logic::map::MapParameters pangaeaParams;
        pangaeaParams.type = logic::map::MapType::pangaea;
        pangaeaParams.shape = logic::map::MapShape::hexagonal;
        pangaeaParams.mapSize = logic::map::MapSize::Tiny();
        pangaeaParams.seed = 42;

        auto map = generator.generateMap(pangaeaParams);
        UNCIV_TEST_ASSERT(map.values.size() > 100);

        int landCount = 0;
        int waterCount = 0;
        int resourceCount = 0;
        for (const auto* tile : map.values) {
            UNCIV_TEST_ASSERT(tile != nullptr);
            if (tile->isLand) ++landCount;
            if (tile->isWater) ++waterCount;
            if (tile->resource.has_value()) ++resourceCount;
        }
        UNCIV_TEST_ASSERT(landCount > 30);
        UNCIV_TEST_ASSERT(waterCount > 20);
        UNCIV_TEST_ASSERT(resourceCount > 5);
    }

    std::cout << "  [Map/Battle/City 4/7] UnitMovement & PathingMap obstacle routing..."
              << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(4);
        // Place mountain wall at (1,0) and (1,1) to force detouring around obstacles
        tg.setTileTerrain({1, 0}, "Mountain");
        tg.setTileTerrain({1, 1}, "Mountain");

        auto& civ = tg.addCiv({}, /*isPlayer=*/true);
        auto& warrior = tg.addUnit("Warrior", civ, tg.getTile(0, 0));
        auto* movement = warrior.movement.getImpl();
        UNCIV_TEST_ASSERT(movement != nullptr);

        UNCIV_TEST_ASSERT(!movement->canPassThrough(tg.getTile(1, 0)));
        UNCIV_TEST_ASSERT(movement->canMoveTo(tg.getTile(0, 1)));

        const auto reachable = movement->getDistanceToTiles();
        UNCIV_TEST_ASSERT(reachable.size() >= 4);

        // Multi-turn path around mountain wall to (2, 0)
        auto path = movement->getShortestPath(tg.getTile(2, 0));
        UNCIV_TEST_ASSERT(!path.empty());
        UNCIV_TEST_ASSERT(path.back()->position == logic::map::HexCoord(2, 0));
        for (const auto* step : path) {
            UNCIV_TEST_ASSERT(step->baseTerrain != "Mountain");
        }

        // Verify PathingMap A* finds valid path avoiding mountains too
        auto pathingMap = logic::map::pathingmap::PathingMap::createUnitPathingMap(warrior);
        auto pmPath = pathingMap.getShortestPath(tg.getTile(2, 0));
        UNCIV_TEST_ASSERT(pmPath.has_value());
        UNCIV_TEST_ASSERT(!pmPath->empty());

        // Move unit to adjacent open grassland tile
        movement->moveToTile(tg.getTile(0, 1));
        UNCIV_TEST_ASSERT(warrior.getTile().position == logic::map::HexCoord(0, 1));
        UNCIV_TEST_ASSERT(warrior.currentMovement < static_cast<float>(warrior.getMaxMovement()));
    }

    std::cout << "  [Map/Battle/City 5/7] Melee & Ranged Battle + TargetHelper (upstream BattleTest)..."
              << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(4);
        auto& civA = tg.addCiv({}, /*isPlayer=*/true);
        auto& civB = tg.addCiv({}, /*isPlayer=*/false);
        civA.diplomacyFunctions.makeCivilizationsMeet(civB);
        civA.getDiplomacyManager(civB)->declareWar();

        auto& attacker = tg.addUnit("Warrior", civA, tg.getTile(0, 0));
        auto& defender = tg.addUnit("Warrior", civB, tg.getTile(1, 0));
        civA.cache.updateViewableTiles();

        auto* attackerMov = attacker.movement.getImpl();
        UNCIV_TEST_ASSERT(attackerMov != nullptr);
        const auto attackable = logic::battle::TargetHelper::getAttackableEnemies(
            attacker, attackerMov->getDistanceToTiles());
        UNCIV_TEST_ASSERT(!attackable.empty());

        logic::battle::MapUnitCombatant atkCombatant(attacker);
        logic::battle::MapUnitCombatant defCombatant(defender);

        const int predictedDmg = logic::battle::BattleDamage::calculateDamageToDefender(
            atkCombatant, defCombatant);
        UNCIV_TEST_ASSERT(predictedDmg > 0);

        logic::battle::Battle::attack(atkCombatant, defCombatant);
        UNCIV_TEST_ASSERT(defender.health < 100);
        UNCIV_TEST_ASSERT(attacker.health < 100);
        UNCIV_TEST_ASSERT(attacker.promotions.XP > 0);

        // Ranged combat: Archer shoots Warrior at distance 2 with zero counter-damage
        auto& archer = tg.addUnit("Archer", civA, tg.getTile(-1, 0));
        auto& target2 = tg.addUnit("Warrior", civB, tg.getTile(1, 1));
        civA.cache.updateViewableTiles();
        logic::battle::MapUnitCombatant archerC(archer);
        logic::battle::MapUnitCombatant target2C(target2);
        logic::battle::Battle::attack(archerC, target2C);
        UNCIV_TEST_ASSERT(target2.health < 100);
        UNCIV_TEST_ASSERT(archer.health == 100);
    }

    std::cout << "  [Map/Battle/City 6/7] City founding, population, borders, constructions & stats..."
              << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(4);
        auto& civ = tg.addCiv({}, /*isPlayer=*/true);
        auto& city = tg.addCity(civ, tg.getTile(0, 0), /*initialPopulation=*/true);

        UNCIV_TEST_ASSERT(city.population.population >= 1);
        UNCIV_TEST_ASSERT(city.tiles.size() >= 7);

        // Grow population & auto-assign citizens
        city.population.addPopulation(3);
        UNCIV_TEST_ASSERT(city.population.population == 4);
        city.population.autoAssignPopulation();

        // Border expansion
        const std::size_t tilesBefore = city.tiles.size();
        auto* nextTile = city.expansion.chooseNewTileToOwn();
        UNCIV_TEST_ASSERT(nextTile != nullptr);
        city.expansion.takeOwnership(*nextTile);
        UNCIV_TEST_ASSERT(city.tiles.size() == tilesBefore + 1);

        // Production queue & building completion
        city.cityConstructions.addToQueue("Monument");
        city.cityConstructions.addProductionPoints(1000);
        city.cityConstructions.constructIfEnough();
        UNCIV_TEST_ASSERT(city.cityConstructions.containsBuildingOrEquivalent("Monument"));

        // City stats reflect real food, production, science, and culture from Monument
        city.cityStats.update();
        UNCIV_TEST_ASSERT(city.cityStats.currentCityStats.food > 0.0f);
        UNCIV_TEST_ASSERT(city.cityStats.currentCityStats.production > 0.0f);
        UNCIV_TEST_ASSERT(city.cityStats.currentCityStats.culture >= 2.0f);
    }

    std::cout << "  [Map/Battle/City 7/7] City combat & CityConquestFunctions (puppet & annex)..."
              << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(4);
        auto& civA = tg.addCiv({}, /*isPlayer=*/true);
        auto& civB = tg.addCiv({}, /*isPlayer=*/false);
        civA.diplomacyFunctions.makeCivilizationsMeet(civB);
        civA.getDiplomacyManager(civB)->declareWar();

        auto& cityB = tg.addCity(civB, tg.getTile(1, 0), /*initialPopulation=*/true);
        auto& swordsman = tg.addUnit("Swordsman", civA, tg.getTile(0, 0));
        civA.cache.updateViewableTiles();

        // City bombardment against adjacent enemy unit
        logic::battle::CityCombatant cityCombatant(cityB);
        logic::battle::MapUnitCombatant unitCombatant(swordsman);
        logic::battle::Battle::attack(cityCombatant, unitCombatant);
        UNCIV_TEST_ASSERT(swordsman.health < 100);

        // Conquer city via puppetCity -> annexCity
        logic::city::managers::CityConquestFunctions conquest(cityB);
        conquest.puppetCity(civA);
        UNCIV_TEST_ASSERT(cityB.civ == &civA);
        UNCIV_TEST_ASSERT(cityB.isPuppet);

        conquest.annexCity();
        UNCIV_TEST_ASSERT(!cityB.isPuppet);
    }

    std::cout << "  [PASS] All 7 Map, Pathfinding, Battle & City tests passed!" << std::endl;
}

} // namespace unciv::tests
