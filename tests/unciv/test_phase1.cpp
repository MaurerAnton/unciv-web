#include <cassert>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <memory>
#if defined(__linux__)
#include <execinfo.h>
#include <unistd.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstdio>
#include <windows.h>
#endif
#include <stdexcept>
#include <string>

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/stats/GameResource.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/models/translations/Translations.hpp"
#include "unciv/ui/crashhandling/CrashScreen.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

namespace unciv::tests {
void runRulesetAndUniqueTests();
void runMapBattleAndCityTests();
void runDiplomacyAndSimulationTests();
void runSerializationViewsAndUtilityTests();
} // namespace unciv::tests

namespace {

void runPhase1FoundationTests() {
    using namespace unciv;
    using namespace unciv::models::stats;
    using namespace unciv::models::translations;

    gdx::Gdx::initialize(/*headless=*/true);

    std::cout << "[Foundation 1/6] Testing gdx::JsonParser lenient JSON parsing on upstream ruleset file..."
              << std::endl;
    auto buildingsFile = gdx::Gdx::files().internal("jsons/Civ V - Vanilla/Buildings.json");
    assert(buildingsFile.exists() && "assets/jsons/Civ V - Vanilla/Buildings.json must exist");
    auto parsed = gdx::JsonParser::parse(buildingsFile.readString());
    assert(parsed.isArray() && parsed.size() > 50);

    std::cout << "[Foundation 2/6] Testing Stats arithmetic and serialization..." << std::endl;
    Stats s1(2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f);
    Stats s2(1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    Stats sum = s1 + s2;
    assert(sum.production == 3.0f);
    assert(sum.food == 4.0f);
    assert(sum.gold == 5.0f);
    assert(sum.science == 6.0f);
    assert(sum.culture == 7.0f);
    assert(sum.happiness == 8.0f);
    assert(sum.faith == 9.0f);
    assert(sum.get(Stat::Gold) == 5.0f);

    std::cout << "[Foundation 3/6] Testing Constants and Version..." << std::endl;
    assert(std::string(Constants::settler) == "Settler");
    assert(std::string(Constants::ocean) == "Ocean");
    unciv::logic::Version v("4.16.1", 1042);
    assert(v.toNiceString() == "4.16.1 (Build 1042)");

    std::cout << "[Foundation 4/6] Testing Translations placeholder extraction and loading..."
              << std::endl;
    auto placeholders =
        models::translations::getPlaceholderParameters("Gain [100] [Gold] in [Rome]");
    assert(placeholders.size() == 3);
    assert(placeholders[0] == "100");
    assert(placeholders[1] == "Gold");
    assert(placeholders[2] == "Rome");
    assert(models::translations::getPlaceholderText("Gain [100] [Gold]") == "Gain [] []");

    Translations translations;
    translations.tryReadTranslationForCurrentLanguage();

    std::cout << "[Foundation 5/6] Testing UncivGame and GUI lifecycle..." << std::endl;
    UncivGame game(/*isConsoleMode=*/true);
    UncivGame::setCurrent(&game);
    assert(UncivGame::isCurrentInitialized());
    assert(UncivGame::current().isConsoleMode());
    assert(!GUI::isWorldLoaded());

    std::cout << "[Foundation 6/6] Testing gdx::OrderedMap insertion order..." << std::endl;
    gdx::OrderedMap<std::string, int> omap;
    omap.put("third", 3);
    omap.put("first", 1);
    omap.put("second", 2);
    assert(omap.size() == 3);
    auto it = omap.begin();
    assert(it->first == "third");
    ++it;
    assert(it->first == "first");
    ++it;
    assert(it->first == "second");

    UncivGame::setCurrent(nullptr);
    std::cout << "ALL 6 FOUNDATION TESTS PASSED!" << std::endl;
}

void runUiAndRuntimeWiringTests() {
    using namespace unciv;
    using namespace unciv::ui::screens::basescreen;
    using namespace unciv::ui::crashhandling;

    std::cout << "[UI/Wiring 1/4] Registering full engine + UI RuntimeHooks graph..." << std::endl;
    gdx::Gdx::initialize(/*headless=*/true);
    logic::GameInfo::registerRuntimeHooks();
    BaseScreen::registerRuntimeHooks();

    const auto gameHooks = UncivGame::getRuntimeHooks();
    assert(static_cast<bool>(gameHooks.createCrashScreen));
    assert(static_cast<bool>(gameHooks.createMusicController));
    assert(static_cast<bool>(gameHooks.chooseMusicTrack));
    assert(static_cast<bool>(gameHooks.clearSoundPlayerCache));
    assert(static_cast<bool>(gameHooks.disableInput));
    assert(static_cast<bool>(gameHooks.onScreenChangedInputProcessor));
    assert(static_cast<bool>(gameHooks.showExitConfirmPopup));
    assert(static_cast<bool>(gameHooks.getLoadExceptionMessage));
    assert(static_cast<bool>(gameHooks.showMessagePopup));

    std::cout << "[UI/Wiring 2/4] Verifying CrashScreen inherits BaseScreen and renders safely..."
              << std::endl;
    UncivGame game(/*isConsoleMode=*/true);
    UncivGame::setCurrent(&game);
    auto crashBase = gameHooks.createCrashScreen(
        std::make_exception_ptr(std::runtime_error("synthetic crash test")));
    assert(crashBase != nullptr);
    auto crash = std::dynamic_pointer_cast<CrashScreen>(crashBase);
    assert(crash != nullptr);
    assert(crash->getLayoutTable() != nullptr);
    assert(crash->getActiveStagePtr() != nullptr);
    crash->render(0.016f);
    crash->dispose();

    std::cout << "[UI/Wiring 3/4] Verifying SpriteBatch headless draw-call accounting..."
              << std::endl;
    gdx::SpriteBatch batch;
    batch.resetDrawCalls();
    batch.begin();
    batch.drawRect(0.0f, 0.0f, 64.0f, 32.0f, gdx::Color::WHITE);
    gdx::BitmapFont testFont;
    batch.drawText(testFont, "Unciv", 4.0f, 16.0f, gdx::Color::WHITE);
    batch.end();
    assert(batch.getDrawCalls() == 2);

    std::cout << "[UI/Wiring 4/4] Verifying Popup construction and lifecycle..." << std::endl;
    class HeadlessTestScreen : public BaseScreen {
    public:
        HeadlessTestScreen()
            : BaseScreen(BaseScreen::ConstructionOptions{/*isGameStartScreen=*/false,
                                                         /*isCrashScreen=*/false}) {}
    };
    HeadlessTestScreen screen;
    auto popup = std::make_shared<ui::popups::Popup>(screen);
    popup->addGoodSizedLabel("Parity check popup").row();
    popup->addCloseButton();
    popup->open(true);
    popup->close();
    screen.dispose();

    UncivGame::setCurrent(nullptr);
    std::cout << "ALL 4 UI & RUNTIME WIRING TESTS PASSED!" << std::endl;
}

} // namespace

int main() {
#if defined(__linux__)
    auto crashHandler = [](int sig) {
        void* frames[64];
        const int count = backtrace(frames, 64);
        const char msg[] = "\n=== CRASH BACKTRACE ===\n";
        (void)write(STDERR_FILENO, msg, sizeof(msg) - 1);
        backtrace_symbols_fd(frames, count, STDERR_FILENO);
        _exit(128 + sig);
    };
    std::signal(SIGABRT, crashHandler);
    std::signal(SIGSEGV, crashHandler);
#elif defined(_WIN32)
    SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* ep) -> LONG {
        const unsigned long code =
            (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionCode : 0UL;
        void* addr =
            (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionAddress : nullptr;
        std::fprintf(stderr,
                     "\n=== UNHANDLED WINDOWS EXCEPTION 0x%08lX at %p ===\n",
                     code,
                     addr);
        std::fflush(stderr);
        return EXCEPTION_EXECUTE_HANDLER;
    });
#endif
    int failedSuites = 0;
    auto runSuite = [&](const char* name, auto&& fn) {
        try {
            fn();
        } catch (const std::exception& ex) {
            std::cerr << "[SUITE FAILED] " << name << ": " << ex.what() << std::endl;
            ++failedSuites;
        } catch (...) {
            std::cerr << "[SUITE FAILED] " << name << ": unknown exception" << std::endl;
            ++failedSuites;
        }
    };

    runSuite("Phase1Foundation", []() { runPhase1FoundationTests(); });
    runSuite("RulesetsAndUniques", []() { unciv::tests::runRulesetAndUniqueTests(); });
    runSuite("MapBattleAndCity", []() { unciv::tests::runMapBattleAndCityTests(); });
    runSuite("SerializationViewsAndUtilities", []() {
        unciv::tests::runSerializationViewsAndUtilityTests();
    });
    runSuite("UiAndRuntimeWiring", []() { runUiAndRuntimeWiringTests(); });
    runSuite("DiplomacyAndAiSimulation", []() { unciv::tests::runDiplomacyAndSimulationTests(); });

    if (failedSuites > 0) {
        unciv::utils::Concurrency::stopThreadPools();
        unciv::UncivGame::setCurrent(nullptr);
        std::cerr << "=== " << failedSuites << " TEST SUITE(S) FAILED ===" << std::endl;
        return 1;
    }
    unciv::utils::Concurrency::stopThreadPools();
    unciv::UncivGame::setCurrent(nullptr);
    std::cout << "=== ALL UNCIV FULL C++20 PARITY TEST SUITES PASSED ===" << std::endl;
    return 0;
}
