#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/simulation/MutableInt.hpp"
#include "unciv/logic/simulation/SimulationStep.hpp"

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace unciv::logic::simulation {

/**
 * Multi-threaded headless AI simulation runner for automated game balancing,
 * A/B experiment-group testing, win-rate statistics, and binomial significance tests.
 *
 * Mirrors `com.unciv.logic.simulation.Simulation` 1:1.
 */
class Simulation {
public:
    enum class Stat {
        SUM,
        NUM
    };

    /**
     * Runtime callbacks decoupling `Simulation` from `Timers` and output sinks.
     */
    struct RuntimeHooks {
        /** Mirrors `Timers.singleton.startTiming()`. */
        std::function<void()> startTimersTiming;

        /** Mirrors `Timers.singleton.endTiming()`. */
        std::function<void()> endTimersTiming;

        /** Optional output sink replacing `std::cout << line << '\n'`. */
        std::function<void(const std::string& line)> printLine;
    };

    int simulationsPerThread = 1;
    gdx::OrderedMap<std::string, MutableInt> numWins;

    Simulation(GameInfo& newGameInfo,
               int simulationsPerThreadCount = 1,
               int threadsNumber = 1,
               int maxTurns = 500,
               std::vector<int> statTurns = {},
               std::unordered_set<std::string> civIdsInExperimentGroup = {});

    void start();

    void add(const SimulationStep& step, int threadId = 1);
    void updateCounter(int threadId = 1);
    void print();
    std::string text() const;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    using SummaryStatMap =
        std::unordered_map<std::string,
                           std::unordered_map<int, std::unordered_map<Stat, MutableInt>>>;

    const models::ruleset::Ruleset& activeRuleset() const;
    void initHash(SummaryStatMap& summary);
    void summaryStatSet(
        SummaryStatMap& summaryHash,
        const std::string& civ,
        int turn,
        const gdx::OrderedMap<std::string, gdx::OrderedMap<int, MutableInt>>& stat);

    static std::string summaryStatsText(const std::unordered_map<Stat, MutableInt>& summaryStats,
                                        int turn,
                                        const std::string& statStr);

    std::string groupText(const std::string& groupName,
                          const std::vector<std::string>& groupCivs) const;
    std::string textUnlocked() const;

    static double binomialTest(double successes,
                               double trials,
                               double p,
                               const std::string& alternative);
    static double normalCdf(double z);
    static double erfApprox(double x);

    static void emitLine(const std::string& line);

    GameInfo& newGameInfo_;
    int threadsNumber_ = 1;
    int maxTurns_ = 500;
    std::vector<int> statTurns_;
    std::unordered_set<std::string> civIdsInExperimentGroup_;

    int maxSimulations_ = 1;
    std::vector<std::string> majorCivs_;
    int numMajorCivs_ = 0;

    std::int64_t startTime_ = 0;
    int talliedGames_ = 0;

    SummaryStatMap summaryStatsPop_;
    SummaryStatMap summaryStatsProd_;
    SummaryStatMap summaryStatsCities_;
    SummaryStatMap summaryStatsAvgPop_;

    std::unordered_map<std::string, gdx::OrderedMap<std::string, MutableInt>> winRateByVictory_;
    std::unordered_map<std::string, gdx::OrderedMap<std::string, MutableInt>> winTurnByVictory_;

    float avgSpeed_ = 0.0f;
    gdx::Duration avgDuration_{0};
    int totalTurns_ = 0;
    gdx::Duration totalDuration_{0};
    int stepCounter_ = 0;

    // Print flags mirroring Simulation.kt defaults.
    bool printPop_ = true;
    bool printProd_ = false;
    bool printCityCnt_ = false;
    bool printAvgCityPop_ = false;

    mutable std::recursive_mutex syncMutex_;
};

} // namespace unciv::logic::simulation
