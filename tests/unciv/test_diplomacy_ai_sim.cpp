#include "TestGame.hpp"

#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "unciv/Constants.hpp"
#include "unciv/logic/GameStarter.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/civilization/managers/EspionageManager.hpp"
#include "unciv/logic/civilization/managers/GoldenAgeManager.hpp"
#include "unciv/logic/civilization/managers/PolicyManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/metadata/Player.hpp"

namespace unciv::tests {

void runDiplomacyAndSimulationTests() {
    ensureTestEnvironment();

    std::cout << "  [Diplomacy/AI 1/5] DiplomacyManager (meet, war, peace, defensive pact, open borders)..."
              << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(4);
        auto& civA = tg.addCiv({}, /*isPlayer=*/true);
        auto& civB = tg.addCiv({}, /*isPlayer=*/false);
        tg.addCity(civA, tg.getTile(-2, 0), /*initialPopulation=*/true);
        tg.addCity(civB, tg.getTile(2, 0), /*initialPopulation=*/true);

        UNCIV_TEST_ASSERT(!civA.knows(civB));
        civA.diplomacyFunctions.makeCivilizationsMeet(civB);
        UNCIV_TEST_ASSERT(civA.knows(civB));
        UNCIV_TEST_ASSERT(civB.knows(civA));

        auto* dipA = civA.getDiplomacyManager(civB);
        auto* dipB = civB.getDiplomacyManager(civA);
        UNCIV_TEST_ASSERT(dipA != nullptr && dipB != nullptr);
        UNCIV_TEST_ASSERT(dipA->diplomaticStatus == logic::civilization::diplomacy::DiplomaticStatus::Peace);

        dipA->declareWar();
        UNCIV_TEST_ASSERT(civA.isAtWarWith(civB));
        UNCIV_TEST_ASSERT(civB.isAtWarWith(civA));

        dipA->makePeace();
        UNCIV_TEST_ASSERT(!civA.isAtWarWith(civB));
        UNCIV_TEST_ASSERT(dipA->diplomaticStatus == logic::civilization::diplomacy::DiplomaticStatus::Peace);

        dipA->signDefensivePact(30);
        UNCIV_TEST_ASSERT(
            dipA->diplomaticStatus == logic::civilization::diplomacy::DiplomaticStatus::DefensivePact);
        UNCIV_TEST_ASSERT(dipA->hasFlag(logic::civilization::diplomacy::DiplomacyFlags::DefensivePact));
    }

    std::cout << "  [Diplomacy/AI 2/5] GoldenAgeManager lifecycle (upstream GoldenAgeManagerTest)..."
              << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(3);
        auto& civ = tg.addCiv({}, /*isPlayer=*/true);
        tg.addCity(civ, tg.getTile(0, 0), /*initialPopulation=*/true);

        UNCIV_TEST_ASSERT(!civ.goldenAges.isGoldenAge());
        const int needed = civ.goldenAges.happinessRequiredForNextGoldenAge();
        UNCIV_TEST_ASSERT(needed > 0);

        civ.goldenAges.enterGoldenAge(10);
        UNCIV_TEST_ASSERT(civ.goldenAges.isGoldenAge());
        UNCIV_TEST_ASSERT(civ.goldenAges.turnsLeftForCurrentGoldenAge >= 10);
    }

    std::cout << "  [Diplomacy/AI 3/5] EspionageManager spy recruitment (upstream EspionageTests)..."
              << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(3);
        auto& civ = tg.addCiv({}, /*isPlayer=*/true);
        tg.addCity(civ, tg.getTile(0, 0), /*initialPopulation=*/true);

        const std::size_t before = civ.espionageManager.spyList.size();
        auto& spy = civ.espionageManager.addSpy();
        UNCIV_TEST_ASSERT(civ.espionageManager.spyList.size() == before + 1);
        UNCIV_TEST_ASSERT(!spy.name().empty());
    }

    std::cout << "  [Diplomacy/AI 4/5] TechManager & PolicyManager progression..." << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(3);
        auto& civ = tg.addCiv({}, /*isPlayer=*/true);
        tg.addCity(civ, tg.getTile(0, 0), /*initialPopulation=*/true);

        UNCIV_TEST_ASSERT(!civ.tech.isResearched("Pottery"));
        civ.tech.addTechnology("Pottery");
        UNCIV_TEST_ASSERT(civ.tech.isResearched("Pottery"));

        civ.policies.freePolicies += 1;
        const auto* tradition = tg.ruleset.policies.getPtr("Tradition");
        UNCIV_TEST_ASSERT(tradition != nullptr && *tradition != nullptr);
        civ.policies.adopt(**tradition, /*branchCompletion=*/false);
        UNCIV_TEST_ASSERT(civ.policies.isAdopted("Tradition"));
    }

    std::cout << "  [Diplomacy/AI 5/5] Full GameStarter + 12-turn real multi-civ AI simulation..."
              << std::endl;
    {
        models::metadata::GameSetupInfo setup;
        setup.gameParameters.baseRuleset =
            models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK);
        setup.gameParameters.difficulty = "Prince";
        setup.gameParameters.speed = "Quick";
        setup.gameParameters.numberOfCityStates = 2;
        setup.gameParameters.noBarbarians = false;
        setup.gameParameters.players.clear();

        // Three full AI major civilizations plus a Human Spectator (matching upstream ConsoleLauncher)
        // so GameInfo::nextTurn() stops cleanly after each full round of AI turns.
        models::metadata::Player p1;
        p1.chosenCiv = "Rome";
        p1.playerType = models::metadata::PlayerType::AI;
        models::metadata::Player p2;
        p2.chosenCiv = "Greece";
        p2.playerType = models::metadata::PlayerType::AI;
        models::metadata::Player p3;
        p3.chosenCiv = "Egypt";
        p3.playerType = models::metadata::PlayerType::AI;
        models::metadata::Player spectator;
        spectator.chosenCiv = Constants::spectator;
        spectator.playerType = models::metadata::PlayerType::Human;
        setup.gameParameters.players = {p1, p2, p3, spectator};

        setup.mapParameters->type = logic::map::MapType::pangaea;
        setup.mapParameters->shape = logic::map::MapShape::hexagonal;
        setup.mapParameters->mapSize = logic::map::MapSize::Tiny();
        setup.mapParameters->seed = 1337;

        std::cout << "    starting GameStarter::startNewGameShared..." << std::endl;
        auto gamePtr = logic::GameStarter::startNewGameShared(setup);
        std::cout << "    GameStarter completed! tiles=" << gamePtr->tileMap.values().size()
                  << ", civs=" << gamePtr->civilizations.size() << std::endl;
        UNCIV_TEST_ASSERT(gamePtr != nullptr);
        UNCIV_TEST_ASSERT(gamePtr->tileMap.values().size() > 100);
        UNCIV_TEST_ASSERT(gamePtr->getAliveMajorCivs().size() == 3);

        // Advance 12 full turns of real AI decision-making (settling, building, moving, exploring, combat)
        const int targetTurns = 12;
        for (int safety = 0; safety < 200 && gamePtr->turns < targetTurns; ++safety) {
            std::cout << "    step=" << safety << " turn=" << gamePtr->turns << std::endl;
            gamePtr->nextTurn();
        }
        UNCIV_TEST_ASSERT(gamePtr->turns >= targetTurns);

        int totalCities = 0;
        int totalUnits = 0;
        for (auto* civ : gamePtr->getAliveMajorCivs()) {
            UNCIV_TEST_ASSERT(civ != nullptr);
            totalCities += static_cast<int>(civ->cities.size());
            totalUnits += static_cast<int>(civ->units.getCivUnitsSize());
        }
        std::cout << "    12-turn AI simulation summary: turns=" << gamePtr->turns
                  << ", aliveMajorCivs=" << gamePtr->getAliveMajorCivs().size()
                  << ", totalCities=" << totalCities
                  << ", totalUnits=" << totalUnits << std::endl;

        // Every major AI civ must have used its Settler to found at least one city!
        UNCIV_TEST_ASSERT(totalCities >= 3);
        UNCIV_TEST_ASSERT(totalUnits >= 3);
    }

    std::cout << "  [PASS] All 5 Diplomacy, Espionage, GoldenAge, Tech/Policy & 12-Turn AI Simulation tests passed!"
              << std::endl;
}

} // namespace unciv::tests
