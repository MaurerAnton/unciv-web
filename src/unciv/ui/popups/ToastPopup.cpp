#include "unciv/ui/popups/ToastPopup.hpp"

#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ActivationTypes.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"

#include <chrono>
#include <condition_variable>
#include <functional>
#include <string_view>
#include <utility>

namespace unciv::ui::popups {

struct ToastPopup::TimerState {
    std::mutex mutex;
    std::condition_variable cv;
    std::atomic<bool> cancelled{false};
};

namespace {

/** Cancellable delay action used on single-threaded Emscripten builds to avoid blocking the main thread. */
class ToastDelayAction final : public gdx::Action {
public:
    ToastDelayAction(float durationSeconds,
                     std::function<bool()> isCancelled,
                     std::function<void()> onExpired)
        : duration_(durationSeconds),
          isCancelled_(std::move(isCancelled)),
          onExpired_(std::move(onExpired)) {}

    bool act(float delta) override {
        if (isCancelled_ && isCancelled_()) {
            return true;
        }
        elapsed_ += delta;
        if (elapsed_ < duration_) {
            return false;
        }
        if (onExpired_) {
            onExpired_();
        }
        return true;
    }

private:
    float duration_ = 0.0f;
    float elapsed_ = 0.0f;
    std::function<bool()> isCancelled_;
    std::function<void()> onExpired_;
};

} // namespace

ToastPopup::ToastPopup(const std::string& message,
                       gdx::Stage& stageToShowOnRef,
                       std::int64_t durationMs)
    : Popup(stageToShowOnRef),
      time(durationMs),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    initializeContent(message);
    openAndPosition();
}

ToastPopup::ToastPopup(const std::string& message,
                       screens::basescreen::BaseScreen& screen,
                       std::int64_t durationMs)
    : ToastPopup(message, resolveStage(screen), durationMs) {}

ToastPopup::ToastPopup(DeferOpenTag,
                       const std::string& message,
                       gdx::Stage& stageToShowOnRef,
                       std::int64_t durationMs)
    : Popup(stageToShowOnRef),
      time(durationMs),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    initializeContent(message);
}

ToastPopup::~ToastPopup() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
    stopTimer();
}

std::shared_ptr<ToastPopup> ToastPopup::create(const std::string& message,
                                               gdx::Stage& stageToShowOnRef,
                                               std::int64_t durationMs) {
    std::shared_ptr<ToastPopup> popup(
        new ToastPopup(DeferOpenTag{}, message, stageToShowOnRef, durationMs));
    popup->openAndPosition();
    return popup;
}

std::shared_ptr<ToastPopup> ToastPopup::create(const std::string& message,
                                               screens::basescreen::BaseScreen& screen,
                                               std::int64_t durationMs) {
    return create(message, resolveStage(screen), durationMs);
}

void ToastPopup::initializeContent(const std::string& message) {
    setName("ToastPopup");
    // Make this popup unobtrusive
    setFillParent(false);
    components::input::onClick(*this, [this]() { stayVisible(); });

    auto label = std::make_shared<components::widgets::ColorMarkupLabel>(message);
    label->setWrap(true);
    label->setAlignment(gdx::Align::center);
    add(std::move(label)).width(stageToShowOn.getWidth() / 2.0f);
}

void ToastPopup::openAndPosition() {
    bool hasExistingToast = false;
    if (auto root = stageToShowOn.getRoot()) {
        for (const auto& actor : root->getChildren()) {
            if (dynamic_cast<ToastPopup*>(actor.get()) != nullptr) {
                hasExistingToast = true;
                break;
            }
        }
    }
    open(/*force=*/!hasExistingToast);

    // Move it to the top so it is not in the middle of the screen.
    // Must be done after open() because open() centers the popup.
    setY(stageToShowOn.getHeight() - (getHeight() + 20.0f));
}

void ToastPopup::startTimer() {
    stopTimer();

    auto state = std::make_shared<TimerState>();
    {
        std::lock_guard<std::mutex> lock(timerMutex_);
        timerState_ = state;
    }

    if (utils::Concurrency::isSingleThreadedPlatform()) {
        // Non-blocking Scene2D delay on single-threaded Emscripten builds.
        const float durationSeconds = static_cast<float>(time) / 1000.0f;
        addAction(std::make_shared<ToastDelayAction>(
            durationSeconds,
            [state]() { return state->cancelled.load(); },
            [this, state, alive = aliveToken_]() {
                if (state->cancelled.load() || !alive || !alive->load()) {
                    return;
                }
                close();
            }));
        return;
    }

    const std::int64_t durationMs = time;
    utils::Job job = utils::Concurrency::run(
        std::optional<std::string_view>(std::string_view("ResponsePopup")),
        [this, state, alive = aliveToken_, durationMs](utils::CoroutineScope& scope) {
            {
                std::unique_lock<std::mutex> stateLock(state->mutex);
                if (durationMs > 0) {
                    state->cv.wait_for(stateLock,
                                       std::chrono::milliseconds(durationMs),
                                       [&state]() { return state->cancelled.load(); });
                }
                if (state->cancelled.load()) {
                    return;
                }
            }
            if (!scope.isActive() || !alive || !alive->load()) {
                return;
            }
            {
                std::lock_guard<std::mutex> lock(timerMutex_);
                if (timerState_ == state) {
                    timerJob_ = utils::Job{};
                }
            }
            utils::launchOnGLThread(scope, [this, state, alive]() {
                if (state->cancelled.load() || !alive || !alive->load()) {
                    return;
                }
                close();
            });
        });

    std::lock_guard<std::mutex> lock(timerMutex_);
    if (timerState_ == state) {
        timerJob_ = std::move(job);
    } else {
        job.cancel();
    }
}

void ToastPopup::stopTimer() {
    std::shared_ptr<TimerState> stateToCancel;
    utils::Job jobToCancel;
    {
        std::lock_guard<std::mutex> lock(timerMutex_);
        stateToCancel = std::move(timerState_);
        jobToCancel = std::move(timerJob_);
        timerJob_ = utils::Job{};
    }
    if (stateToCancel) {
        {
            std::lock_guard<std::mutex> stateLock(stateToCancel->mutex);
            stateToCancel->cancelled.store(true);
        }
        stateToCancel->cv.notify_all();
    }
    if (jobToCancel.isValid()) {
        jobToCancel.cancel();
    }
}

void ToastPopup::close() {
    auto selfGuard = weak_from_this().lock();
    stopTimer();
    Popup::close();
}

void ToastPopup::setVisible(bool visible) {
    if (visible) {
        startTimer();
    }
    Popup::setVisible(visible);
}

void ToastPopup::stayVisible() {
    stopTimer();
    components::input::clearActivationActions(*this, components::input::ActivationTypes::Tap, false);
    components::input::onClick(*this, [this]() { close(); });
    components::extensions::addRoundCloseButton(*this, [this]() { close(); });
}

} // namespace unciv::ui::popups
