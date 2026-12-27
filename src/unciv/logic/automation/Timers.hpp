#pragma once

#include "unciv/utils/CollectionExtensions.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include "gdx/KotlinCompat.hpp"

namespace unciv::logic::automation {

/**
 * Lightweight monotonic microsecond span profiler for AI automation and turn processing.
 *
 * Mirrors `com.unciv.logic.automation.Timers` 1:1.
 * Thread-safe: map lookup is synchronized separately from per-span sample recording, and
 * timestamps are captured outside any lock to avoid distorting measured durations.
 */
class Timers {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    /** Minimal resource guard mirroring `java.lang.AutoCloseable` (`Timers.NO_SPAN`). */
    struct AutoCloseable {
        virtual ~AutoCloseable() = default;
        virtual void close() {}
    };

    /** Recorded span durations in microseconds keyed by span name. */
    gdx::OrderedMap<std::string, utils::GdxIntArray> spanTimesInMicroseconds;

    /** Timestamp captured by `startTiming()`, or `TIMING_DISABLED` when inactive. */
    TimePoint timingEnabledTimestamp;

    /** Optional GC count snapshot taken at `startTiming()`. */
    std::optional<int> startGcCount = std::nullopt;

    Timers();
    Timers(const Timers&) = delete;
    Timers& operator=(const Timers&) = delete;
    Timers(Timers&&) = delete;
    Timers& operator=(Timers&&) = delete;
    ~Timers() = default;

    /**
     * Clears accumulated spans and begins a new timing session if `Log::shouldLog()` is true.
     * Mirrors `fun startTiming()`.
     */
    void startTiming();

    /**
     * Ends the active timing session, computes summary statistics (mean, 95% CI, sum, percent,
     * stddev, stderr, variance, min, p50, p90, p95, p99, max), logs them via `Log::debug`,
     * and disables timing.
     * Mirrors `fun endTiming()`.
     */
    void endTiming();

    /**
     * Measures the execution duration of [block] under [name] on this `Timers` instance.
     * Mirrors instance method `inline fun <T> timeThis(name: String, block: () -> T): T`.
     */
    template <typename Fn>
    decltype(auto) timeSpan(const std::string& name, Fn&& block) {
        const bool enabledAtStart = (timingEnabledTimestamp != timingDisabled());
        utils::GdxIntArray* times = nullptr;
        std::mutex* spanMutex = nullptr;
        if (enabledAtStart) {
            std::lock_guard<std::mutex> mapLock(mapMutex_);
            auto* existing = spanTimesInMicroseconds.getPtr(name);
            if (existing == nullptr) {
                utils::GdxIntArray fresh;
                fresh.reserve(1024);
                spanTimesInMicroseconds.insertOrAssign(name, std::move(fresh));
                existing = spanTimesInMicroseconds.getPtr(name);
            }
            times = existing;
            auto& mtxPtr = spanMutexes_[name];
            if (!mtxPtr) {
                mtxPtr = std::make_unique<std::mutex>();
            }
            spanMutex = mtxPtr.get();
        }

        // Capture start time outside synchronized block
        const TimePoint spanStartTime = enabledAtStart ? Clock::now() : noTimePoint();

        using ReturnType = std::invoke_result_t<Fn&>;
        if constexpr (std::is_void_v<ReturnType>) {
            std::invoke(block);
            if (timingEnabledTimestamp != timingDisabled() && times != nullptr &&
                spanMutex != nullptr) {
                // Capture end time outside synchronized block; up to 35 minutes per span
                const TimePoint endTime = Clock::now();
                const auto elapsedMicros = static_cast<std::int32_t>(
                    std::chrono::duration_cast<std::chrono::microseconds>(endTime - spanStartTime)
                        .count());
                std::lock_guard<std::mutex> spanLock(*spanMutex);
                times->push_back(elapsedMicros);
            }
        } else {
            ReturnType result = std::invoke(block);
            if (timingEnabledTimestamp != timingDisabled() && times != nullptr &&
                spanMutex != nullptr) {
                // Capture end time outside synchronized block; up to 35 minutes per span
                const TimePoint endTime = Clock::now();
                const auto elapsedMicros = static_cast<std::int32_t>(
                    std::chrono::duration_cast<std::chrono::microseconds>(endTime - spanStartTime)
                        .count());
                std::lock_guard<std::mutex> spanLock(*spanMutex);
                times->push_back(elapsedMicros);
            }
            return result;
        }
    }

    // --- Companion constants and SIOF-safe accessors ---

    static const TimePoint NO_TIME_POINT;
    static const TimePoint TIMING_DISABLED;
    static const utils::GdxIntArray NO_TIME_DATA;
    static const AutoCloseable NO_SPAN;

    static Timers singleton;

    static const TimePoint& noTimePoint() noexcept;
    static const TimePoint& timingDisabled() noexcept;
    static const utils::GdxIntArray& noTimeData() noexcept;
    static const AutoCloseable& noSpan() noexcept;
    static Timers& getSingleton() noexcept;

    /**
     * Measures [block] on the global `singleton` profiler.
     * Mirrors `Timers.Companion.timeThis(name: String, block: () -> T): T`.
     */
    template <typename Fn>
    static decltype(auto) timeThis(const std::string& name, Fn&& block) {
        return getSingleton().timeSpan(name, std::forward<Fn>(block));
    }

    /**
     * Explicit-instance overload mirroring `timers.timeThis(name, block)`.
     */
    template <typename Fn>
    static decltype(auto) timeThis(Timers& instance, const std::string& name, Fn&& block) {
        return instance.timeSpan(name, std::forward<Fn>(block));
    }

    /**
     * Wires `Timers::timeThis` and `Timers::getSingleton().endTiming()` into engine-wide
     * `RuntimeHooks` registries while preserving any other callbacks already installed.
     */
    static void registerRuntimeHooks();

private:
    static double interpolate(const utils::GdxIntArray& times, double percentile);

    mutable std::mutex mapMutex_;
    std::unordered_map<std::string, std::unique_ptr<std::mutex>> spanMutexes_;
};

} // namespace unciv::logic::automation
