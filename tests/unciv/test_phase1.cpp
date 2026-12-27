#include <cassert>
#include <iostream>
#include <string>

#include "gdx/Gdx.hpp"
#include "unciv/logic/event/EventBus.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ImmutableColor.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/metadata/LocaleCode.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/models/translations/Translations.hpp"
#include "unciv/utils/LongPriorityQueue.hpp"

struct TestPingEvent : public unciv::logic::event::Event {
    int value = 0;
    explicit TestPingEvent(int v) : value(v) {}
};

int main() {
    gdx::Gdx::initialize(true);

    std::cout << "[1/6] Testing gdx::JsonParser lenient JSON parsing on upstream ruleset file..." << std::endl;
    {
        auto fh = gdx::Gdx::files().internal("jsons/Civ V - Gods & Kings/Buildings.json");
        assert(fh.exists());
        auto parsed = gdx::JsonParser::parseFile(fh);
        assert(parsed.is_array() && parsed.size() > 50);
    }

    std::cout << "[2/6] Testing unciv::models::stats::Stats..." << std::endl;
    {
        using namespace unciv::models::stats;
        Stats a(2.0f, 3.0f, 1.0f);
        Stats b(1.0f, 0.0f, 4.0f, 5.0f);
        a.add(b);
        assert(a.production == 3.0f);
        assert(a.food == 3.0f);
        assert(a.gold == 5.0f);
        assert(a.science == 5.0f);
        int nonZeroCount = 0;
        for (const auto& pair : a) {
            assert(pair.value != 0.0f);
            ++nonZeroCount;
        }
        assert(nonZeroCount == 4);
    }

    std::cout << "[3/6] Testing unciv::models::Counter non-zero invariant..." << std::endl;
    {
        unciv::models::Counter<std::string> c;
        c["Iron"] += 4;
        c["Horses"] += 2;
        assert(c["Iron"] == 4);
        assert(c["Coal"] == 0);
        assert(!c.contains("Coal"));
        c["Iron"] -= 4;
        assert(!c.contains("Iron"));
        assert(c.sumValues() == 2);
    }

    std::cout << "[4/6] Testing unciv::utils::LongPriorityQueue..." << std::endl;
    {
        unciv::utils::LongPriorityQueue pq;
        pq.add(30);
        pq.add(10);
        pq.add(20);
        pq.add(5);
        assert(pq.poll() == 5);
        assert(pq.poll() == 10);
        assert(pq.poll() == 20);
        assert(pq.poll() == 30);
        assert(pq.isEmpty());
    }

    std::cout << "[5/6] Testing unciv::logic::event::EventBus..." << std::endl;
    {
        int received = 0;
        {
            unciv::logic::event::EventReceiver rx;
            rx.receive<TestPingEvent>([&](const TestPingEvent& ev) { received += ev.value; });
            unciv::logic::event::EventBus::send(TestPingEvent(42));
            assert(received == 42);
        }
        // Receiver destroyed -> unsubscribed cleanly.
        unciv::logic::event::EventBus::send(TestPingEvent(10));
        assert(received == 42);
    }

    std::cout << "[6/6] Testing unciv::models::translations & GameSettings..." << std::endl;
    {
        unciv::models::metadata::GameSettings settings;
        assert(!settings.language.empty());
        auto filled = unciv::models::translations::fillPlaceholders("Cost: [amount] Gold", {"150"});
        assert(filled == "Cost: 150 Gold");
    }

    std::cout << "ALL 6 PHASE 1 FOUNDATION TESTS PASSED!" << std::endl;
    return 0;
}
