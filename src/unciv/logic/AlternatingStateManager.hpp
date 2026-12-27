#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <chrono>
#include <functional>
#include <memory>
#include <string>

namespace unciv::logic {

/**
 * Periodically alternates between an alternate state callback and an original state callback
 * on the GDX GL thread for a bounded duration, always reverting to the original state on
 * completion or explicit stop.
 *
 * Mirrors `com.unciv.logic.AlternatingStateManager` 1:1.
 */
class AlternatingStateManager {
public:
    static constexpr gdx::Duration kDefaultDuration = std::chrono::milliseconds(5000);
    static constexpr gdx::Duration kDefaultInterval = std::chrono::milliseconds(500);

    AlternatingStateManager(std::string name,
                            std::function<void()> onOriginalState,
                            std::function<void()> onAlternateState);
    ~AlternatingStateManager();

    AlternatingStateManager(const AlternatingStateManager&) = delete;
    AlternatingStateManager& operator=(const AlternatingStateManager&) = delete;
    AlternatingStateManager(AlternatingStateManager&& other) noexcept;
    AlternatingStateManager& operator=(AlternatingStateManager&& other) noexcept;

    /**
     * Cancels any active alternating sequence and starts a new one running for [duration],
     * toggling between [onAlternateState] and [onOriginalState] every [interval] on the GL thread.
     */
    void start(gdx::Duration duration = kDefaultDuration,
               gdx::Duration interval = kDefaultInterval);

    /** Convenience overload accepting arbitrary std::chrono durations. */
    template <typename Rep1, typename Period1, typename Rep2, typename Period2>
    void start(std::chrono::duration<Rep1, Period1> duration,
               std::chrono::duration<Rep2, Period2> interval) {
        start(std::chrono::duration_cast<gdx::Duration>(duration),
              std::chrono::duration_cast<gdx::Duration>(interval));
    }

    /**
     * Cancels any active alternating sequence and posts [onOriginalState] to the GL thread.
     */
    void stop();

    /** Returns the coroutine name associated with this manager. */
    const std::string& name() const noexcept;

    /** Returns true if an alternating job is currently active. */
    bool isRunning() const;

    /** Returns the most recently launched job handle (may be invalid if never started). */
    utils::Job currentJob() const;

private:
    struct DelayControl;
    struct ControlState;

    void cancelActiveRun();

    std::unique_ptr<ControlState> state_;
};

} // namespace unciv::logic
