#include "unciv/logic/automation/Timers.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/managers/TurnManager.hpp"
#include "unciv/logic/civilization/transients/CivInfoStatsForNextTurn.hpp"
#include "unciv/logic/civilization/transients/CivInfoTransientCache.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::automation {

namespace {

template <typename HooksRegistry, typename Getter, typename Setter>
void installTimeThisHook(Getter getHooks, Setter setHooks) {
    auto hooks = getHooks();
    if (!hooks.timeThis) {
        hooks.timeThis = [](std::string_view spanName, const std::function<void()>& body) {
            Timers::timeThis(std::string(spanName), body);
        };
        setHooks(std::move(hooks));
    }
}

} // namespace

const Timers::TimePoint Timers::NO_TIME_POINT = Timers::noTimePoint();
const Timers::TimePoint Timers::TIMING_DISABLED = Timers::timingDisabled();
const utils::GdxIntArray Timers::NO_TIME_DATA = Timers::noTimeData();
const Timers::AutoCloseable Timers::NO_SPAN{};
Timers Timers::singleton{};

const Timers::TimePoint& Timers::noTimePoint() noexcept {
    static const TimePoint instance = Clock::now();
    return instance;
}

const Timers::TimePoint& Timers::timingDisabled() noexcept {
    return noTimePoint();
}

const utils::GdxIntArray& Timers::noTimeData() noexcept {
    static const utils::GdxIntArray instance{};
    return instance;
}

const Timers::AutoCloseable& Timers::noSpan() noexcept {
    static const AutoCloseable instance{};
    return instance;
}

Timers& Timers::getSingleton() noexcept {
    return singleton;
}

Timers::Timers() : timingEnabledTimestamp(noTimePoint()) {}

void Timers::startTiming() {
    if (!utils::Log::shouldLog()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mapMutex_);
        for (auto& [spanName, times] : spanTimesInMicroseconds) {
            (void)spanName;
            times.clear();
        }
    }
    if (const UncivGame* game = UncivGame::currentOrNull(); game != nullptr) {
        startGcCount = game->getGcCount();
    } else {
        startGcCount = std::nullopt;
    }
    timingEnabledTimestamp = Clock::now();
}

void Timers::endTiming() {
    if (timingEnabledTimestamp == timingDisabled()) {
        return;
    }
    const TimePoint automationEndTime = Clock::now();
    const std::int64_t totalTimingDuration =
        std::chrono::duration_cast<std::chrono::microseconds>(
            automationEndTime - timingEnabledTimestamp)
            .count();

    std::lock_guard<std::mutex> mapLock(mapMutex_);
    if (spanTimesInMicroseconds.empty()) {
        return;
    }

    const std::optional<int> initialGcCount = startGcCount;
    const std::optional<int> finalGcCount =
        UncivGame::currentOrNull() != nullptr ? UncivGame::currentOrNull()->getGcCount()
                                              : std::nullopt;
    if (initialGcCount.has_value() && finalGcCount.has_value()) {
        const int gcCount = *finalGcCount - *initialGcCount;
        const auto* nextTurnTimes = spanTimesInMicroseconds.getPtr("GameInfo.nextTurn");
        const std::size_t turnSamples =
            nextTurnTimes != nullptr ? nextTurnTimes->size() : static_cast<std::size_t>(1);
        const double gcCountPerTurn =
            static_cast<double>(gcCount) / static_cast<double>(turnSamples);
        std::ostringstream oss;
        oss << "Timing took " << totalTimingDuration << ", with " << gcCountPerTurn
            << " GCs per turn on average";
        utils::Log::debug(oss.str());
    } else {
        std::ostringstream oss;
        oss << "Timing took " << totalTimingDuration;
        utils::Log::debug(oss.str());
    }

    utils::Log::debug(
        "Span Timing:\tname\tcount\tmean\t95CiMin\t95CiMax\tsum\tpercent\tstddev\tstderr\t"
        "variance\tmin\tp50\tp90\tp95\tp99\tmax");

    std::vector<std::string> order = spanTimesInMicroseconds.keys();
    std::sort(order.begin(), order.end());

    for (const std::string& name : order) {
        utils::GdxIntArray* times = spanTimesInMicroseconds.getPtr(name);
        if (times == nullptr) {
            continue;
        }
        auto& mtxPtr = spanMutexes_[name];
        if (!mtxPtr) {
            mtxPtr = std::make_unique<std::mutex>();
        }
        std::lock_guard<std::mutex> spanLock(*mtxPtr);
        if (times->empty()) {
            continue;
        }
        std::sort(times->begin(), times->end());
        const double countDbl = static_cast<double>(times->size());
        const double sqrtCount = std::sqrt(countDbl);
        // 64-bit integer can sum up to 584,000 years as microseconds, so no risk of overflow
        const std::int64_t sum = utils::fold(
            *times, std::int64_t{0},
            [](std::int64_t acc, std::int32_t value) { return acc + value; });
        const double percent =
            static_cast<double>(sum) / static_cast<double>(totalTimingDuration);
        const double avg = static_cast<double>(sum) / countDbl;
        const double sumOfSquaredDifferences = utils::fold(
            *times, 0.0, [avg](double acc, std::int32_t value) {
                const double deltaMean = static_cast<double>(value) - avg;
                return acc + deltaMean * deltaMean;
            });
        const double variance = sumOfSquaredDifferences / countDbl;
        const double stdDev = std::sqrt(variance);
        const double stdErrMean = stdDev / sqrtCount;
        const double confidence95 = 1.96 * stdDev / sqrtCount;
        const std::int32_t minVal = times->front();
        const double p50 = interpolate(*times, 0.50);
        const double p90 = interpolate(*times, 0.90);
        const double p95 = interpolate(*times, 0.95);
        const double p99 = interpolate(*times, 0.99);
        const std::int32_t maxVal = times->back();

        std::ostringstream line;
        line << "Span Timing(\xC2\xB5s):\t" << name << '\t' << times->size() << '\t' << avg << '\t'
             << (avg - confidence95) << '\t' << (avg + confidence95) << '\t' << sum << '\t'
             << percent << '\t' << stdDev << '\t' << stdErrMean << '\t' << variance << '\t'
             << minVal << '\t' << p50 << '\t' << p90 << '\t' << p95 << '\t' << p99 << '\t'
             << maxVal;
        utils::Log::debug(line.str());
    }

    timingEnabledTimestamp = timingDisabled();
}

double Timers::interpolate(const utils::GdxIntArray& times, double percentile) {
    const double percentileIdxDbl = percentile * static_cast<double>(times.size());
    const double percentileInterpolationPercent = std::fmod(percentileIdxDbl, 1.0);
    const int leftIdx = static_cast<int>(percentileIdxDbl);
    if (leftIdx >= static_cast<int>(times.size()) - 1) {
        return static_cast<double>(times.back());
    }
    const double interpolation =
        static_cast<double>(times[static_cast<std::size_t>(leftIdx + 1)] -
                            times[static_cast<std::size_t>(leftIdx)]) *
        percentileInterpolationPercent;
    return static_cast<double>(times[static_cast<std::size_t>(leftIdx)]) + interpolation;
}

void Timers::registerRuntimeHooks() {
    {
        auto hooks = UncivGame::getRuntimeHooks();
        if (!hooks.endTimersTiming) {
            hooks.endTimersTiming = []() { Timers::getSingleton().endTiming(); };
            UncivGame::setRuntimeHooks(std::move(hooks));
        }
    }
    installTimeThisHook<GameInfo::RuntimeHooks>(&GameInfo::getRuntimeHooks,
                                                &GameInfo::setRuntimeHooks);
    installTimeThisHook<logic::civilization::Civilization::RuntimeHooks>(
        &logic::civilization::Civilization::getRuntimeHooks,
        &logic::civilization::Civilization::setRuntimeHooks);
    installTimeThisHook<logic::city::City::RuntimeHooks>(&logic::city::City::getRuntimeHooks,
                                                         &logic::city::City::setRuntimeHooks);
    installTimeThisHook<logic::city::managers::CityPopulationManager::RuntimeHooks>(
        &logic::city::managers::CityPopulationManager::getRuntimeHooks,
        &logic::city::managers::CityPopulationManager::setRuntimeHooks);
    installTimeThisHook<map::tile::Tile::RuntimeHooks>(&map::tile::Tile::getRuntimeHooks,
                                                       &map::tile::Tile::setRuntimeHooks);
    installTimeThisHook<map::mapunit::MapUnit::RuntimeHooks>(
        &map::mapunit::MapUnit::getRuntimeHooks, &map::mapunit::MapUnit::setRuntimeHooks);
    installTimeThisHook<map::mapunit::movement::UnitMovement::RuntimeHooks>(
        &map::mapunit::movement::UnitMovement::getRuntimeHooks,
        &map::mapunit::movement::UnitMovement::setRuntimeHooks);
    installTimeThisHook<map::pathingmap::PathingMap::RuntimeHooks>(
        &map::pathingmap::PathingMap::getRuntimeHooks,
        &map::pathingmap::PathingMap::setRuntimeHooks);
    installTimeThisHook<logic::civilization::diplomacy::DiplomacyManager::RuntimeHooks>(
        &logic::civilization::diplomacy::DiplomacyManager::getRuntimeHooks,
        &logic::civilization::diplomacy::DiplomacyManager::setRuntimeHooks);
    installTimeThisHook<logic::civilization::transients::CivInfoStatsForNextTurn::RuntimeHooks>(
        &logic::civilization::transients::CivInfoStatsForNextTurn::getRuntimeHooks,
        &logic::civilization::transients::CivInfoStatsForNextTurn::setRuntimeHooks);
    installTimeThisHook<logic::civilization::transients::CivInfoTransientCache::RuntimeHooks>(
        &logic::civilization::transients::CivInfoTransientCache::getRuntimeHooks,
        &logic::civilization::transients::CivInfoTransientCache::setRuntimeHooks);
    installTimeThisHook<logic::civilization::managers::TurnManager::RuntimeHooks>(
        &logic::civilization::managers::TurnManager::getRuntimeHooks,
        &logic::civilization::managers::TurnManager::setRuntimeHooks);
    installTimeThisHook<battle::Battle::RuntimeHooks>(&battle::Battle::getRuntimeHooks,
                                                      &battle::Battle::setRuntimeHooks);
    installTimeThisHook<models::ruleset::Building::RuntimeHooks>(
        &models::ruleset::Building::getRuntimeHooks,
        &models::ruleset::Building::setRuntimeHooks);
}

} // namespace unciv::logic::automation
