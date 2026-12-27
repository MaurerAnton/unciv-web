#include "unciv/logic/AlternatingStateManager.hpp"

#include "gdx/Gdx.hpp"

#include <cmath>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>

namespace unciv::logic {

struct AlternatingStateManager::DelayControl {
    std::mutex mutex;
    std::condition_variable cv;
    bool cancelled = false;

    void cancel() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            cancelled = true;
        }
        cv.notify_all();
    }

    // Waits for [interval] unless cancelled earlier; returns true if wait completed without cancellation.
    bool waitFor(gdx::Duration interval, const utils::Job& job) {
        if (job.isCancelled()) {
            return false;
        }
        if (interval.count() <= 0) {
            return !isCancelled();
        }
        if (utils::Concurrency::isSingleThreadedPlatform()) {
            return !isCancelled() && !job.isCancelled();
        }

        std::unique_lock<std::mutex> lock(mutex);
        const bool stoppedEarly = cv.wait_for(lock, interval, [this, &job]() {
            return cancelled || job.isCancelled();
        });
        return !stoppedEarly && !cancelled && !job.isCancelled();
    }

    bool isCancelled() {
        std::lock_guard<std::mutex> lock(mutex);
        return cancelled;
    }
};

struct AlternatingStateManager::ControlState {
    std::string name;
    std::function<void()> onOriginalState;
    std::function<void()> onAlternateState;

    mutable std::mutex mutex;
    utils::Job job;
    std::shared_ptr<DelayControl> activeDelay;

    ControlState(std::string managerName,
                 std::function<void()> originalCb,
                 std::function<void()> alternateCb)
        : name(std::move(managerName)),
          onOriginalState(std::move(originalCb)),
          onAlternateState(std::move(alternateCb)) {}
};

AlternatingStateManager::AlternatingStateManager(std::string name,
                                                 std::function<void()> onOriginalState,
                                                 std::function<void()> onAlternateState)
    : state_(std::make_unique<ControlState>(std::move(name),
                                            std::move(onOriginalState),
                                            std::move(onAlternateState))) {}

AlternatingStateManager::~AlternatingStateManager() {
    cancelActiveRun();
}

AlternatingStateManager::AlternatingStateManager(AlternatingStateManager&& other) noexcept = default;

AlternatingStateManager& AlternatingStateManager::operator=(AlternatingStateManager&& other) noexcept {
    if (this != &other) {
        cancelActiveRun();
        state_ = std::move(other.state_);
    }
    return *this;
}

void AlternatingStateManager::cancelActiveRun() {
    if (!state_) return;

    utils::Job oldJob;
    std::shared_ptr<DelayControl> oldDelay;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        oldJob = state_->job;
        oldDelay = state_->activeDelay;
        state_->activeDelay.reset();
    }
    if (oldDelay) {
        oldDelay->cancel();
    }
    if (oldJob.isValid()) {
        oldJob.cancel();
    }
}

void AlternatingStateManager::start(gdx::Duration duration, gdx::Duration interval) {
    if (!state_) return;

    // Cancel any previously running sequence before launching a new one.
    cancelActiveRun();

    const std::string runName = state_->name;
    const auto originalCb = state_->onOriginalState;
    const auto alternateCb = state_->onAlternateState;
    auto delayControl = std::make_shared<DelayControl>();

    int times = 0;
    if (duration.count() > 0 && interval.count() > 0) {
        const double ratio =
            std::chrono::duration<double>(duration) / std::chrono::duration<double>(interval);
        if (ratio >= static_cast<double>(std::numeric_limits<int>::max())) {
            times = std::numeric_limits<int>::max();
        } else if (ratio > 0.0) {
            times = static_cast<int>(ratio);
        }
    }

    utils::Job newJob = utils::Concurrency::run(
        std::optional<std::string_view>(runName),
        [delayControl, originalCb, alternateCb, times, interval](utils::CoroutineScope& scope) {
            const utils::Job currentJob = scope.coroutineContext().job();
            bool isAlternateState = true;

            for (int i = 0; i < times; ++i) {
                if (delayControl->isCancelled() || currentJob.isCancelled()) {
                    return;
                }

                if (isAlternateState) {
                    if (alternateCb) {
                        gdx::Gdx::app().postRunnable(alternateCb);
                    }
                    isAlternateState = false;
                } else {
                    if (originalCb) {
                        gdx::Gdx::app().postRunnable(originalCb);
                    }
                    isAlternateState = true;
                }

                if (!delayControl->waitFor(interval, currentJob)) {
                    return;
                }
            }

            // Revert to original state before exiting if it is not currently in original state.
            if (!isAlternateState && !delayControl->isCancelled() && !currentJob.isCancelled()) {
                if (originalCb) {
                    gdx::Gdx::app().postRunnable(originalCb);
                }
            }
        });

    newJob.invokeOnCompletion([delayControl](std::optional<utils::CancellationException>) {
        delayControl->cancel();
    });

    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->job = newJob;
        state_->activeDelay = delayControl;
    }
}

void AlternatingStateManager::stop() {
    if (!state_) return;

    cancelActiveRun();
    if (state_->onOriginalState) {
        gdx::Gdx::app().postRunnable(state_->onOriginalState);
    }
}

const std::string& AlternatingStateManager::name() const noexcept {
    static const std::string kEmpty;
    return state_ ? state_->name : kEmpty;
}

bool AlternatingStateManager::isRunning() const {
    if (!state_) return false;
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->job.isValid() && state_->job.isActive();
}

utils::Job AlternatingStateManager::currentJob() const {
    if (!state_) return {};
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->job;
}

} // namespace unciv::logic
