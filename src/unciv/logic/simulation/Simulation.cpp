#include "unciv/logic/simulation/Simulation.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/GameStarter.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>

namespace unciv::logic::simulation {

namespace {

std::mutex& simulationHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Simulation::RuntimeHooks& simulationHooksSlot() {
    static Simulation::RuntimeHooks hooks;
    return hooks;
}

std::string formatOneDecimal(float value) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(value));
    return std::string(buf);
}

std::string formatDoubleCompact(double value) {
    std::ostringstream oss;
    oss << value;
    return oss.str();
}

std::string formatFloatCompact(float value) {
    std::ostringstream oss;
    oss << value;
    return oss.str();
}

// Formats a millisecond duration similarly to Kotlin `kotlin.time.Duration.toString()`.
std::string formatDuration(gdx::Duration duration) {
    std::int64_t totalMs = duration.count();
    if (totalMs == 0) {
        return "0s";
    }
    const bool negative = totalMs < 0;
    if (negative) {
        totalMs = -totalMs;
    }

    std::string prefix = negative ? "-" : "";
    if (totalMs < 1000) {
        return prefix + std::to_string(totalMs) + "ms";
    }

    const std::int64_t totalSeconds = totalMs / 1000;
    const std::int64_t remMs = totalMs % 1000;
    const std::int64_t hours = totalSeconds / 3600;
    const std::int64_t minutes = (totalSeconds % 3600) / 60;
    const std::int64_t seconds = totalSeconds % 60;

    std::ostringstream oss;
    oss << prefix;
    bool hasPart = false;
    if (hours > 0) {
        oss << hours << "h";
        hasPart = true;
    }
    if (minutes > 0 || (hours > 0 && (seconds > 0 || remMs > 0))) {
        if (hasPart) oss << ' ';
        oss << minutes << "m";
        hasPart = true;
    }
    if (seconds > 0 || remMs > 0 || !hasPart) {
        if (hasPart) oss << ' ';
        if (remMs == 0) {
            oss << seconds << "s";
        } else {
            char fracBuf[16];
            std::snprintf(fracBuf, sizeof(fracBuf), "%03lld", static_cast<long long>(remMs));
            std::string frac(fracBuf);
            while (!frac.empty() && frac.back() == '0') {
                frac.pop_back();
            }
            oss << seconds << '.' << frac << "s";
        }
    }
    return oss.str();
}

} // namespace

// ============================================================================
// Construction & Initialization
// ============================================================================

Simulation::Simulation(GameInfo& newGameInfo,
                       int simulationsPerThreadCount,
                       int threadsNumber,
                       int maxTurns,
                       std::vector<int> statTurns,
                       std::unordered_set<std::string> civIdsInExperimentGroup)
    : simulationsPerThread(simulationsPerThreadCount),
      newGameInfo_(newGameInfo),
      threadsNumber_(threadsNumber),
      maxTurns_(maxTurns),
      statTurns_(std::move(statTurns)),
      civIdsInExperimentGroup_(std::move(civIdsInExperimentGroup)),
      maxSimulations_(threadsNumber * simulationsPerThreadCount) {
    for (const auto& civ : newGameInfo_.civilizations) {
        if (civ && !civ->isSpectator && civ->isMajorCiv) {
            majorCivs_.push_back(civ->civID);
        }
    }
    numMajorCivs_ = static_cast<int>(majorCivs_.size());

    utils::DebugUtils::CIV_IDS_IN_EXPERIMENT_GROUP = civIdsInExperimentGroup_;

    const auto& victories = activeRuleset().victories;
    for (const auto& civ : majorCivs_) {
        numWins[civ] = MutableInt(0);
        auto& rateMap = winRateByVictory_[civ];
        auto& turnMap = winTurnByVictory_[civ];
        for (const auto& [victoryName, victoryObj] : victories) {
            (void)victoryObj;
            rateMap[victoryName] = MutableInt(0);
            turnMap[victoryName] = MutableInt(0);
        }
    }

    initHash(summaryStatsPop_);
    initHash(summaryStatsProd_);
    initHash(summaryStatsCities_);
    initHash(summaryStatsAvgPop_);
}

const models::ruleset::Ruleset& Simulation::activeRuleset() const {
    if (const auto currentGame = UncivGame::getGameInfoOrNull(); currentGame != nullptr) {
        return currentGame->ruleset;
    }
    return newGameInfo_.ruleset;
}

void Simulation::initHash(SummaryStatMap& summary) {
    for (const auto& civ : majorCivs_) {
        for (int turn : statTurns_) {
            summary[civ][turn][Stat::SUM] = MutableInt(0);
            summary[civ][turn][Stat::NUM] = MutableInt(0);
        }
        const int endTurn = -1; // end of game
        summary[civ][endTurn][Stat::SUM] = MutableInt(0);
        summary[civ][endTurn][Stat::NUM] = MutableInt(0);
    }
}

// ============================================================================
// Execution
// ============================================================================

void Simulation::start() {
    startTime_ = gdx::currentTimeMillis();

    std::vector<std::string> majorIds;
    std::vector<std::string> minorIds;
    for (const auto& civ : newGameInfo_.civilizations) {
        if (!civ) continue;
        if (civ->isMajorCiv) majorIds.push_back(civ->civID);
        if (civ->isCityState) minorIds.push_back(civ->civID);
    }
    emitLine("Starting new game with major civs: " + gdx::str::join(majorIds) +
             " and minor civs: " + gdx::str::join(minorIds));

    newGameInfo_.gameParameters.shufflePlayerOrder = true;

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.startTimersTiming) {
        hooks.startTimersTiming();
    }

    auto runWorker = [this](int threadId) {
        for (int simIdx = 0; simIdx < simulationsPerThread; ++simIdx) {
            SimulationStep step(newGameInfo_, statTurns_);
            models::metadata::GameSetupInfo gameSetupInfo =
                models::metadata::GameSetupInfo::fromGameInfo(newGameInfo_);
            if (gameSetupInfo.mapParameters) {
                gameSetupInfo.mapParameters->seed = 0;
            }
            gameSetupInfo.mapParametersJson["seed"] = 0;

            std::shared_ptr<GameInfo> gameInfo = GameStarter::startNewGameShared(gameSetupInfo);
            gameInfo->simulateUntilWin = true;

            for (int turn : statTurns_) {
                gameInfo->simulateUntilWin = true;
                gameInfo->simulateMaxTurns = turn;
                gameInfo->nextTurn();
                step.update(*gameInfo);
                if (step.victoryType.has_value()) {
                    break;
                }
                step.saveTurnStats(*gameInfo);
            }

            step.update(*gameInfo);

            if (!step.victoryType.has_value()) {
                gameInfo->simulateUntilWin = true;
                gameInfo->simulateMaxTurns = maxTurns_;
                gameInfo->nextTurn();
                step.update(*gameInfo);
            }

            if (step.victoryType.has_value()) {
                step.saveTurnStats(*gameInfo);
                step.winner = step.currentPlayer;
                emitLine(*step.winner + " won " + *step.victoryType + " victory on turn " +
                         std::to_string(step.turns));
            } else if (gameInfo->getAliveMajorCivs().empty()) {
                emitLine("No major civ left on turn " + std::to_string(step.turns) + ": Draw");
            } else {
                emitLine("Max simulation " + std::to_string(step.turns) + " turns reached: Draw");
            }

            // Thread-safe statistics aggregation and status reporting.
            updateCounter(threadId);
            add(step, threadId);
            print();
        }
    };

    std::exception_ptr workerException;
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    for (int threadId = 1; threadId <= threadsNumber_; ++threadId) {
        runWorker(threadId);
    }
#else
    std::mutex exceptionMutex;

    if (threadsNumber_ <= 1 || utils::Concurrency::isSingleThreadedPlatform()) {
        for (int threadId = 1; threadId <= threadsNumber_; ++threadId) {
            runWorker(threadId);
        }
    } else {
        std::vector<std::thread> workers;
        workers.reserve(static_cast<std::size_t>(threadsNumber_));
        for (int threadId = 1; threadId <= threadsNumber_; ++threadId) {
            workers.emplace_back([threadId, &runWorker, &workerException, &exceptionMutex]() {
                try {
                    runWorker(threadId);
                } catch (...) {
                    std::lock_guard<std::mutex> lock(exceptionMutex);
                    if (!workerException) {
                        workerException = std::current_exception();
                    }
                }
            });
        }
        for (auto& worker : workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }
    }
#endif

    if (hooks.endTimersTiming) {
        hooks.endTimersTiming();
    } else {
        const auto gameHooks = UncivGame::getRuntimeHooks();
        if (gameHooks.endTimersTiming) {
            gameHooks.endTimersTiming();
        }
    }

    if (workerException) {
        std::rethrow_exception(workerException);
    }
}

// ============================================================================
// Thread-safe aggregation & reporting
// ============================================================================

void Simulation::add(const SimulationStep& step, int threadId) {
    (void)threadId;
    std::lock_guard<std::recursive_mutex> lock(syncMutex_);

    ++talliedGames_;
    totalTurns_ += step.turns;

    if (step.winner.has_value()) {
        const std::string& winnerId = *step.winner;
        numWins[winnerId].inc();
        if (step.victoryType.has_value()) {
            const std::string& victory = *step.victoryType;
            winRateByVictory_[winnerId][victory].inc();
            winTurnByVictory_[winnerId][victory].add(step.turns);
        }
    }

    for (const auto& civ : majorCivs_) {
        for (int turn : statTurns_) {
            summaryStatSet(summaryStatsPop_, civ, turn, step.turnStatsPop);
            summaryStatSet(summaryStatsProd_, civ, turn, step.turnStatsProd);
            summaryStatSet(summaryStatsCities_, civ, turn, step.turnStatsCities);

            const auto* popMap = step.turnStatsPop.getPtr(civ);
            const auto* cityMap = step.turnStatsCities.getPtr(civ);
            if (popMap != nullptr && cityMap != nullptr) {
                const auto* popVal = popMap->getPtr(turn);
                const auto* cityVal = cityMap->getPtr(turn);
                if (popVal != nullptr && cityVal != nullptr &&
                    popVal->value != -1 && cityVal->value != -1) {
                    if (cityVal->value != 0) {
                        summaryStatsAvgPop_[civ][turn][Stat::SUM].add(
                            popVal->value / cityVal->value);
                    }
                    summaryStatsAvgPop_[civ][turn][Stat::NUM].inc();
                }
            }
        }

        const int endTurn = -1; // end of game
        summaryStatSet(summaryStatsPop_, civ, endTurn, step.turnStatsPop);
        summaryStatSet(summaryStatsProd_, civ, endTurn, step.turnStatsProd);
        summaryStatSet(summaryStatsCities_, civ, endTurn, step.turnStatsCities);

        const auto* popMap = step.turnStatsPop.getPtr(civ);
        const auto* cityMap = step.turnStatsCities.getPtr(civ);
        if (popMap != nullptr && cityMap != nullptr) {
            const auto* popVal = popMap->getPtr(endTurn);
            const auto* cityVal = cityMap->getPtr(endTurn);
            if (popVal != nullptr && cityVal != nullptr) {
                if (cityVal->value != 0) {
                    summaryStatsAvgPop_[civ][endTurn][Stat::SUM].add(
                        popVal->value / cityVal->value);
                }
                summaryStatsAvgPop_[civ][endTurn][Stat::NUM].inc();
            }
        }
    }
}

void Simulation::updateCounter(int threadId) {
    (void)threadId;
    std::lock_guard<std::recursive_mutex> lock(syncMutex_);
    ++stepCounter_;
    emitLine("Simulation step (" + std::to_string(stepCounter_) + "/" +
             std::to_string(maxSimulations_) + ")");
}

void Simulation::print() {
    std::lock_guard<std::recursive_mutex> lock(syncMutex_);
    totalDuration_ = gdx::Duration(gdx::currentTimeMillis() - startTime_);
    const std::int64_t wholeSeconds = totalDuration_.count() / 1000LL;
    avgSpeed_ = static_cast<float>(totalTurns_) / static_cast<float>(wholeSeconds);
    avgDuration_ = gdx::Duration(totalDuration_.count() / std::max(talliedGames_, 1));
    emitLine(textUnlocked());
}

void Simulation::summaryStatSet(
    SummaryStatMap& summaryHash,
    const std::string& civ,
    int turn,
    const gdx::OrderedMap<std::string, gdx::OrderedMap<int, MutableInt>>& stat) {
    const auto* civMap = stat.getPtr(civ);
    if (civMap == nullptr) return;
    const auto* val = civMap->getPtr(turn);
    if (val != nullptr && val->value != -1) {
        summaryHash[civ][turn][Stat::SUM].add(val->value);
        summaryHash[civ][turn][Stat::NUM].inc();
    }
}

std::string Simulation::summaryStatsText(const std::unordered_map<Stat, MutableInt>& summaryStats,
                                         int turn,
                                         const std::string& statStr) {
    const std::string turnStr = (turn == -1) ? "END" : std::to_string(turn);
    const int sum = summaryStats.at(Stat::SUM).value;
    const int num = summaryStats.at(Stat::NUM).value;
    const float avg = static_cast<float>(sum) / static_cast<float>(num);
    return "@" + turnStr + ": " + statStr + " avg=" + formatFloatCompact(avg) +
           " cnt=" + std::to_string(num) + "\n";
}

std::string Simulation::groupText(const std::string& groupName,
                                  const std::vector<std::string>& groupCivs) const {
    if (groupCivs.empty()) {
        return "";
    }
    const int numSteps = std::max(talliedGames_, 1);
    int groupWins = 0;
    for (const auto& civ : groupCivs) {
        if (const auto* w = numWins.getPtr(civ); w != nullptr) {
            groupWins += w->value;
        }
    }

    const float expWinRate =
        static_cast<float>(groupCivs.size()) / static_cast<float>(std::max(numMajorCivs_, 1));
    const std::string winRate =
        formatOneDecimal(static_cast<float>(groupWins) * 100.0f / static_cast<float>(numSteps));
    const std::string expected = formatOneDecimal(expWinRate * 100.0f);

    std::string outString = "\n" + groupName + " (" + gdx::str::join(groupCivs) + "):\n";
    outString += winRate + "% total win rate (expected " + expected + "% if no effect)\n";
    if (static_cast<float>(numSteps) * expWinRate >= 10.0f &&
        static_cast<float>(numSteps) * (1.0f - expWinRate) >= 10.0f) {
        const double pval = binomialTest(static_cast<double>(groupWins),
                                         static_cast<double>(numSteps),
                                         static_cast<double>(expWinRate),
                                         "greater");
        outString += "one-tail binomial pval = " + formatDoubleCompact(pval) + "\n";
    }

    const auto& victories = activeRuleset().victories;
    for (const auto& [victory, victoryObj] : victories) {
        (void)victoryObj;
        int victorySum = 0;
        for (const auto& civ : groupCivs) {
            const auto civIt = winRateByVictory_.find(civ);
            if (civIt != winRateByVictory_.end()) {
                if (const auto* v = civIt->second.getPtr(victory); v != nullptr) {
                    victorySum += v->value;
                }
            }
        }
        const int winsVictory = victorySum * 100 / std::max(groupWins, 1);
        outString += victory + ": " + std::to_string(winsVictory) + "%    ";
    }
    outString += "\n";
    return outString;
}

std::string Simulation::text() const {
    std::lock_guard<std::recursive_mutex> lock(syncMutex_);
    return textUnlocked();
}

std::string Simulation::textUnlocked() const {
    std::string outString;
    if (!civIdsInExperimentGroup_.empty()) {
        std::vector<std::string> experimentCivs;
        std::vector<std::string> controlCivs;
        for (const auto& civ : majorCivs_) {
            if (civIdsInExperimentGroup_.contains(civ)) {
                experimentCivs.push_back(civ);
            } else {
                controlCivs.push_back(civ);
            }
        }
        outString += groupText("Experiment group", experimentCivs);
        outString += groupText("Control group", controlCivs);
    }

    const auto& victories = activeRuleset().victories;

    for (const auto& civ : majorCivs_) {
        const int numSteps = std::max(talliedGames_, 1);
        const float expWinRate = 1.0f / static_cast<float>(std::max(numMajorCivs_, 1));
        const int civWins = numWins.getPtr(civ) != nullptr ? numWins.getPtr(civ)->value : 0;
        if (civWins == 0) continue;

        const std::string winRate =
            formatOneDecimal(static_cast<float>(civWins) * 100.0f / static_cast<float>(numSteps));

        outString += "\n" + civ + ":\n";
        outString += winRate + "% total win rate \n";

        if (static_cast<float>(numSteps) * expWinRate >= 10.0f &&
            static_cast<float>(numSteps) * (1.0f - expWinRate) >= 10.0f) {
            // Large enough sample size: binomial distribution approximates the normal curve.
            const double pval = binomialTest(static_cast<double>(civWins),
                                             static_cast<double>(numSteps),
                                             static_cast<double>(expWinRate),
                                             "greater");
            outString += "one-tail binomial pval = " + formatDoubleCompact(pval) + "\n";
        }

        const auto& civWinRates = winRateByVictory_.at(civ);
        const auto& civWinTurns = winTurnByVictory_.at(civ);

        for (const auto& [victory, victoryObj] : victories) {
            (void)victoryObj;
            const int vWins =
                civWinRates.getPtr(victory) != nullptr ? civWinRates.getPtr(victory)->value : 0;
            const int winsVictory = vWins * 100 / std::max(civWins, 1);
            outString += victory + ": " + std::to_string(winsVictory) + "%    ";
        }
        outString += "\n";

        for (const auto& [victory, victoryObj] : victories) {
            (void)victoryObj;
            const int vWins =
                civWinRates.getPtr(victory) != nullptr ? civWinRates.getPtr(victory)->value : 0;
            const int vTurns =
                civWinTurns.getPtr(victory) != nullptr ? civWinTurns.getPtr(victory)->value : 0;
            const int winsTurns = vTurns / std::max(vWins, 1);
            outString += victory + ": " + std::to_string(winsTurns) + "    ";
        }
        outString += "avg turns\n";

        for (int turn : statTurns_) {
            if (printPop_) {
                outString += summaryStatsText(summaryStatsPop_.at(civ).at(turn), turn, "popSum");
            }
            if (printProd_) {
                outString += summaryStatsText(summaryStatsProd_.at(civ).at(turn), turn, "prodSum");
            }
            if (printCityCnt_) {
                outString +=
                    summaryStatsText(summaryStatsCities_.at(civ).at(turn), turn, "cityCount");
            }
            if (printAvgCityPop_) {
                outString +=
                    summaryStatsText(summaryStatsAvgPop_.at(civ).at(turn), turn, "avgCityPop");
            }
        }

        const int endTurn = -1; // end of match
        if (printPop_) {
            outString += summaryStatsText(summaryStatsPop_.at(civ).at(endTurn), endTurn, "popSum");
        }
        if (printProd_) {
            outString +=
                summaryStatsText(summaryStatsProd_.at(civ).at(endTurn), endTurn, "prodSum");
        }
        if (printCityCnt_) {
            outString +=
                summaryStatsText(summaryStatsCities_.at(civ).at(endTurn), endTurn, "cityCount");
        }
        if (printAvgCityPop_) {
            outString +=
                summaryStatsText(summaryStatsAvgPop_.at(civ).at(endTurn), endTurn, "avgCityPop");
        }
    }

    outString += "\nAverage speed: " + formatOneDecimal(avgSpeed_) + " turns/s \n";
    outString += "Average game duration: " + formatDuration(avgDuration_) + "\n";
    outString += "Total time: " + formatDuration(totalDuration_) + "\n";
    return outString;
}

// ============================================================================
// Statistical helpers
// ============================================================================

double Simulation::binomialTest(double successes,
                                double trials,
                                double p,
                                const std::string& alternative) {
    const double q = 1.0 - p;
    const double mean = trials * p;
    const double variance = trials * p * q;
    const double stdDev = std::sqrt(variance);
    const double z = (successes - mean) / stdDev;
    const double pValue = 1.0 - normalCdf(z);
    if (alternative == "greater") {
        return pValue;
    }
    if (alternative == "less") {
        return 1.0 - pValue;
    }
    throw std::invalid_argument("Alternative must be 'greater' or 'less'");
}

double Simulation::normalCdf(double z) {
    return 0.5 * (1.0 + erfApprox(z / std::sqrt(2.0)));
}

// Approximation of the error function (Abramowitz & Stegun / Numerical Recipes).
double Simulation::erfApprox(double x) {
    const double t = 1.0 / (1.0 + 0.5 * std::abs(x));
    const double tau =
        t * std::exp(-x * x - 1.26551223 +
                     t * (1.00002368 +
                          t * (0.37409196 +
                               t * (0.09678418 +
                                    t * (-0.18628806 +
                                         t * (0.27886807 +
                                              t * (-1.13520398 +
                                                   t * (1.48851587 +
                                                        t * (-0.82215223 +
                                                             t * 0.17087277)))))))));
    return x >= 0.0 ? (1.0 - tau) : (tau - 1.0);
}

void Simulation::emitLine(const std::string& line) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.printLine) {
        hooks.printLine(line);
    } else {
        std::cout << line << '\n';
    }
}

void Simulation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(simulationHooksMutex());
    simulationHooksSlot() = std::move(hooks);
}

Simulation::RuntimeHooks Simulation::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(simulationHooksMutex());
    return simulationHooksSlot();
}

void Simulation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(simulationHooksMutex());
    simulationHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::simulation
