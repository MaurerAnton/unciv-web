#include "TestGame.hpp"

#include <iostream>
#include <string>
#include <vector>

#include "unciv/logic/HolidayDates.hpp"
#include "unciv/logic/event/Event.hpp"
#include "unciv/logic/event/EventBus.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaCategories.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaHistory.hpp"
#include "unciv/ui/screens/devconsole/CliInput.hpp"
#include "unciv/utils/LongPriorityQueue.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/TileView.hpp"

namespace unciv::tests {

namespace {
class SampleTestEvent : public logic::event::Event {
public:
    int payload = 0;
    explicit SampleTestEvent(int p) : payload(p) {}
};
} // namespace

void runSerializationViewsAndUtilityTests() {
    ensureTestEnvironment();

    std::cout << "  [Ser/Views/Utils 1/7] Save/Load JSON round-trip & GameInfo::clone..." << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(3);
        auto& civ = tg.addCiv({}, /*isPlayer=*/true, "Rome");
        auto& city = tg.addCity(civ, tg.getTile(0, 0), /*initialPopulation=*/true);
        tg.addBuilding("Monument", city);
        tg.addUnit("Warrior", civ, tg.getTile(1, 0));
        civ.gold = 420;
        tg.gameInfo.turns = 7;

        // Deep clone fidelity
        auto cloned = tg.gameInfo.clone();
        UNCIV_TEST_ASSERT(cloned.turns == 7);
        UNCIV_TEST_ASSERT(cloned.civilizations.size() == tg.gameInfo.civilizations.size());
        UNCIV_TEST_ASSERT(cloned.tileMap.values().size() == tg.gameInfo.tileMap.values().size());

        // Full JSON serialization -> deserialization round-trip (upstream GameSerializationTests)
        const std::string jsonText =
            logic::files::UncivFiles::gameInfoToString(tg.gameInfo, /*forceZip=*/false);
        UNCIV_TEST_ASSERT(!jsonText.empty());

        auto loaded = logic::files::UncivFiles::gameInfoFromString(jsonText);
        loaded.setTransients();
        UNCIV_TEST_ASSERT(loaded.turns == 7);
        UNCIV_TEST_ASSERT(loaded.civilizations.size() == tg.gameInfo.civilizations.size());
        auto* loadedRome = loaded.getCivilizationOrNull("Rome");
        UNCIV_TEST_ASSERT(loadedRome != nullptr);
        UNCIV_TEST_ASSERT(loadedRome->gold == 420);
        UNCIV_TEST_ASSERT(loadedRome->cities.size() == 1);
        UNCIV_TEST_ASSERT(loadedRome->cities[0]->cityConstructions.containsBuildingOrEquivalent("Monument"));
        UNCIV_TEST_ASSERT(loadedRome->units.getCivUnitsSize() >= 1);
    }

    std::cout << "  [Ser/Views/Utils 2/7] View layer (GameView, CivView, CityView, TileView, MapUnitView)..."
              << std::endl;
    {
        TestGame tg;
        tg.makeHexagonalMap(3);
        auto& civA = tg.addCiv({}, /*isPlayer=*/true, "Rome");
        auto& civB = tg.addCiv({}, /*isPlayer=*/false, "Greece");
        auto& cityA = tg.addCity(civA, tg.getTile(0, 0), /*initialPopulation=*/true);
        auto& warriorA = tg.addUnit("Warrior", civA, tg.getTile(1, 0));
        civA.cache.updateViewableTiles();

        view::GameView gameView(tg.gameInfo, civA, /*spectatorMode=*/false);
        UNCIV_TEST_ASSERT(gameView.getTurn() == tg.gameInfo.turns);
        UNCIV_TEST_ASSERT(&gameView.viewer() == &civA);

        auto& tileView0 = gameView.getTile(tg.getTile(0, 0));
        auto& tileView0Again = gameView.getTile(tg.getTile(0, 0));
        UNCIV_TEST_ASSERT(&tileView0 == &tileView0Again);

        auto cityView = gameView.getCityView(cityA);
        UNCIV_TEST_ASSERT(cityView.name() == cityA.name);

        auto unitView = gameView.getMapUnitView(warriorA);
        UNCIV_TEST_ASSERT(unitView.getName() == "Warrior");

        auto& foreignB = gameView.getForeignCivView(civB);
        auto* foreignBById = gameView.getForeignCivView("Greece");
        UNCIV_TEST_ASSERT(foreignBById == &foreignB);
    }

    std::cout << "  [Ser/Views/Utils 3/7] CivilopediaHistory navigation stack (upstream CivilopediaHistoryTests)..."
              << std::endl;
    {
        using ui::screens::civilopediascreen::CivilopediaCategories;
        using ui::screens::civilopediascreen::CivilopediaHistory;

        CivilopediaHistory::clear();
        UNCIV_TEST_ASSERT(CivilopediaHistory::isEmpty());
        UNCIV_TEST_ASSERT(!CivilopediaHistory::hasBack());
        UNCIV_TEST_ASSERT(!CivilopediaHistory::hasForward());

        CivilopediaHistory::push(CivilopediaCategories::Unit, "Warrior", 0.0f);
        CivilopediaHistory::push(CivilopediaCategories::Building, "Monument", 12.0f);
        CivilopediaHistory::push(CivilopediaCategories::Technology, "Pottery", 5.0f);
        UNCIV_TEST_ASSERT(CivilopediaHistory::current().has_value());
        UNCIV_TEST_ASSERT(CivilopediaHistory::current()->entry == "Pottery");
        UNCIV_TEST_ASSERT(CivilopediaHistory::hasBack());

        std::string visited;
        const bool wentBack = CivilopediaHistory::back(
            [&](const CivilopediaHistory::Entry& e) { visited = e.entry; });
        UNCIV_TEST_ASSERT(wentBack);
        UNCIV_TEST_ASSERT(visited == "Monument");
        UNCIV_TEST_ASSERT(CivilopediaHistory::hasForward());

        CivilopediaHistory::forward(
            [&](const CivilopediaHistory::Entry& e) { visited = e.entry; });
        UNCIV_TEST_ASSERT(visited == "Pottery");
        CivilopediaHistory::clear();
    }

    std::cout << "  [Ser/Views/Utils 4/7] EventBus & EventReceiver RAII delivery (upstream EventBusTest)..."
              << std::endl;
    {
        int sum = 0;
        {
            logic::event::EventReceiver receiver;
            receiver.receive<SampleTestEvent>([&](const SampleTestEvent& ev) {
                sum += ev.payload;
            });
            logic::event::EventBus::send(SampleTestEvent(10));
            logic::event::EventBus::send(SampleTestEvent(25));
            UNCIV_TEST_ASSERT(sum == 35);
        }
        // After receiver destruction, events must no longer be delivered
        logic::event::EventBus::send(SampleTestEvent(100));
        UNCIV_TEST_ASSERT(sum == 35);
    }

    std::cout << "  [Ser/Views/Utils 5/7] HolidayDates calendar checks (upstream HolidayDatesTest)..."
              << std::endl;
    {
        using logic::HolidayDates;
        using logic::LocalDate;
        const auto aprilFools = HolidayDates::getHolidayByDate(LocalDate::of(2025, 4, 1));
        const auto halloween = HolidayDates::getHolidayByDate(LocalDate::of(2025, 10, 31));
        const auto christmas = HolidayDates::getHolidayByDate(LocalDate::of(2025, 12, 25));
        UNCIV_TEST_ASSERT(aprilFools.has_value());
        UNCIV_TEST_ASSERT(halloween.has_value());
        UNCIV_TEST_ASSERT(christmas.has_value());
        UNCIV_TEST_ASSERT(*aprilFools != *christmas);
        UNCIV_TEST_ASSERT(*halloween != *christmas);
    }

    std::cout << "  [Ser/Views/Utils 6/7] LongPriorityQueue min-heap ordering (upstream LongPriorityQueueTest)..."
              << std::endl;
    {
        utils::LongPriorityQueue pq;
        UNCIV_TEST_ASSERT(pq.isEmpty());
        for (std::int64_t i = 0; i < 200; ++i) {
            pq.add((i * 73 + 19) % 200);
        }
        UNCIV_TEST_ASSERT(pq.size() == 200);
        std::int64_t prev = -1;
        while (!pq.isEmpty()) {
            const std::int64_t cur = pq.poll();
            UNCIV_TEST_ASSERT(cur >= prev);
            prev = cur;
        }
        UNCIV_TEST_ASSERT(prev == 199);
    }

    std::cout << "  [Ser/Views/Utils 7/7] DevConsole CliInput dashed/quoted parsing (upstream DevConsoleTests)..."
              << std::endl;
    {
        using ui::screens::devconsole::CliInput;
        CliInput dashed("mechanized-infantry", CliInput::Method::Dashed);
        CliInput quoted("\"Mechanized Infantry\"", CliInput::Method::Quoted);
        UNCIV_TEST_ASSERT(dashed == quoted);
        UNCIV_TEST_ASSERT(dashed.equals("Mechanized Infantry"));
        UNCIV_TEST_ASSERT(quoted.toMethod(CliInput::Method::Dashed).content == "mechanized-infantry");
    }

    std::cout << "  [PASS] All 7 Serialization, Views, Civilopedia, EventBus, HolidayDates, PriorityQueue & DevConsole tests passed!"
              << std::endl;
}

} // namespace unciv::tests
