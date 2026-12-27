#include "unciv/ui/components/ZoomGestureListener.hpp"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <limits>
#include <mutex>
#include <optional>
#include <utility>

namespace unciv::ui::components {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mutex;
    return mutex;
}

ZoomGestureListener::RuntimeHooks& storedHooks() {
    static ZoomGestureListener::RuntimeHooks hooks;
    return hooks;
}

ZoomGestureListener::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return storedHooks();
}

/**
 * Mirrors LibGDX `InputEvent.isTouchFocusCancel()` (`stageX == Integer.MIN_VALUE || stageY == Integer.MIN_VALUE`).
 */
bool isTouchFocusCancelEvent(const gdx::InputEvent& event) {
    const float cancelSentinel = static_cast<float>((std::numeric_limits<int>::min)());
    return event.stageX == cancelSentinel || event.stageY == cancelSentinel;
}

class PinchZoomAdapter : public GestureDetector::GestureAdapter {
public:
    PinchZoomAdapter(ZoomGestureListener& owner, std::function<gdx::Vector2()> stageSize)
        : owner_(owner), stageSize_(std::move(stageSize)) {}

    bool pinch(const gdx::Vector2& stageInitialPointer1,
               const gdx::Vector2& stageInitialPointer2,
               const gdx::Vector2& stagePointer1,
               const gdx::Vector2& stagePointer2) override {
        if (!lastFocus_.has_value()) {
            lastFocus_ = stageInitialPointer1.cpy().add(stageInitialPointer2).scl(0.5f);
            lastDistance_ = stageInitialPointer1.dst(stageInitialPointer2);
        }

        // The current focal point is the center of the two pointers
        const gdx::Vector2 currentFocus = stagePointer1.cpy().add(stagePointer2).scl(0.5f);

        // Translation caused by moving the focal point
        gdx::Vector2 translation = currentFocus.cpy().sub(*lastFocus_);
        lastFocus_ = currentFocus.cpy();

        // Scale change caused by changing distance of the two pointers
        const float currentDistance = stagePointer1.dst(stagePointer2);
        const float scaleChange =
            (lastDistance_ != 0.0f) ? (currentDistance / lastDistance_) : 1.0f;
        lastDistance_ = currentDistance;

        // Calculate the translation (dx, dy) needed to direct the zoom towards the
        // current focal point instead of the center of the stage.
        const gdx::Vector2 size = stageSize_ ? stageSize_() : gdx::Vector2::Zero;
        const float dx = (size.x / 2.0f - currentFocus.x) * (scaleChange - 1.0f);
        const float dy = (size.y / 2.0f - currentFocus.y) * (scaleChange - 1.0f);

        // Add scale-induced focal offset to focal-point movement translation.
        translation.add(dx, dy);

        owner_.pinch(translation, scaleChange);
        return true;
    }

    void pinchStop() override {
        lastFocus_.reset();
        owner_.pinchStop();
    }

private:
    ZoomGestureListener& owner_;
    std::function<gdx::Vector2()> stageSize_;
    std::optional<gdx::Vector2> lastFocus_;
    float lastDistance_ = 0.0f;
};

} // namespace

// --- GestureDetector::VelocityTracker ---

void GestureDetector::VelocityTracker::start(float x, float y, std::int64_t timeStamp) {
    lastX = x;
    lastY = y;
    deltaX = 0.0f;
    deltaY = 0.0f;
    numSamples = 0;
    meanX.fill(0.0f);
    meanY.fill(0.0f);
    meanTime.fill(0);
    lastTime = timeStamp;
}

void GestureDetector::VelocityTracker::update(float x, float y, std::int64_t currTime) {
    deltaX = x - lastX;
    deltaY = y - lastY;
    lastX = x;
    lastY = y;
    const std::int64_t deltaTime = currTime - lastTime;
    lastTime = currTime;
    const int index = numSamples % kSampleSize;
    meanX[static_cast<std::size_t>(index)] = deltaX;
    meanY[static_cast<std::size_t>(index)] = deltaY;
    meanTime[static_cast<std::size_t>(index)] = deltaTime;
    ++numSamples;
}

float GestureDetector::VelocityTracker::getVelocityX() const {
    const float avgX = getAverage(meanX, numSamples);
    const float avgTime = static_cast<float>(getAverage(meanTime, numSamples)) / 1000000000.0f;
    if (avgTime == 0.0f) {
        return 0.0f;
    }
    return avgX / avgTime;
}

float GestureDetector::VelocityTracker::getVelocityY() const {
    const float avgY = getAverage(meanY, numSamples);
    const float avgTime = static_cast<float>(getAverage(meanTime, numSamples)) / 1000000000.0f;
    if (avgTime == 0.0f) {
        return 0.0f;
    }
    return avgY / avgTime;
}

float GestureDetector::VelocityTracker::getAverage(
    const std::array<float, kSampleSize>& values,
    int samples) {
    const int count = (samples < kSampleSize) ? samples : kSampleSize;
    if (count <= 0) {
        return 0.0f;
    }
    float sum = 0.0f;
    for (int i = 0; i < count; ++i) {
        sum += values[static_cast<std::size_t>(i)];
    }
    return sum / static_cast<float>(count);
}

std::int64_t GestureDetector::VelocityTracker::getAverage(
    const std::array<std::int64_t, kSampleSize>& values,
    int samples) {
    const int count = (samples < kSampleSize) ? samples : kSampleSize;
    if (count <= 0) {
        return 0;
    }
    std::int64_t sum = 0;
    for (int i = 0; i < count; ++i) {
        sum += values[static_cast<std::size_t>(i)];
    }
    return sum / count;
}

// --- GestureDetector ---

GestureDetector::GestureDetector(float halfTapSquareSize,
                                 float tapCountInterval,
                                 float longPressDuration,
                                 float maxFlingDelay,
                                 std::shared_ptr<GestureListener> listener)
    : GestureDetector(halfTapSquareSize,
                      halfTapSquareSize,
                      tapCountInterval,
                      longPressDuration,
                      maxFlingDelay,
                      std::move(listener)) {}

GestureDetector::GestureDetector(float halfTapRectangleWidth,
                                 float halfTapRectangleHeight,
                                 float tapCountInterval,
                                 float longPressDuration,
                                 float maxFlingDelay,
                                 std::shared_ptr<GestureListener> listener)
    : halfTapRectangleWidth_(halfTapRectangleWidth),
      halfTapRectangleHeight_(halfTapRectangleHeight),
      tapCountIntervalNs_(static_cast<std::int64_t>(
          static_cast<double>(tapCountInterval) * 1000000000.0)),
      longPressSeconds_(longPressDuration),
      listener_(std::move(listener)) {
    const double flingNanos = static_cast<double>(maxFlingDelay) * 1000000000.0;
    const double maxInt64 = static_cast<double>((std::numeric_limits<std::int64_t>::max)());
    maxFlingDelayNs_ = (flingNanos >= maxInt64)
                           ? (std::numeric_limits<std::int64_t>::max)()
                           : static_cast<std::int64_t>(flingNanos);
}

std::int64_t GestureDetector::currentTimeNanos() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
}

bool GestureDetector::isWithinTapRectangle(float x, float y, float centerX, float centerY) const {
    return std::fabs(x - centerX) < halfTapRectangleWidth_ &&
           std::fabs(y - centerY) < halfTapRectangleHeight_;
}

bool GestureDetector::touchDown(float x, float y, int pointer, int button) {
    if (pointer > 1) {
        return false;
    }

    if (pointer == 0) {
        pointer1_.set(x, y);
        pointer1Active_ = true;
        touchDownTimeNs_ = currentTimeNanos();
        tracker_.start(x, y, touchDownTimeNs_);
        if (pointer2Active_) {
            // Start pinch
            inTapRectangle_ = false;
            pinching_ = true;
            initialPointer1_.set(pointer1_);
            initialPointer2_.set(pointer2_);
        } else {
            // Normal touch down
            inTapRectangle_ = true;
            pinching_ = false;
            longPressFired_ = false;
            tapRectangleCenterX_ = x;
            tapRectangleCenterY_ = y;
        }
    } else {
        // Second pointer down -> start pinch
        pointer2_.set(x, y);
        pointer2Active_ = true;
        inTapRectangle_ = false;
        pinching_ = true;
        initialPointer1_.set(pointer1_);
        initialPointer2_.set(pointer2_);
    }

    return listener_ ? listener_->touchDown(x, y, pointer, button) : false;
}

bool GestureDetector::touchDragged(float x, float y, int pointer) {
    if (pointer > 1) {
        return false;
    }
    if (longPressFired_) {
        return false;
    }

    if (pointer == 0) {
        pointer1_.set(x, y);
    } else {
        pointer2_.set(x, y);
    }

    if (pinching_) {
        if (!listener_) {
            return false;
        }
        const bool result =
            listener_->pinch(initialPointer1_, initialPointer2_, pointer1_, pointer2_);
        return listener_->zoom(initialPointer1_.dst(initialPointer2_),
                               pointer1_.dst(pointer2_)) ||
               result;
    }

    tracker_.update(x, y, currentTimeNanos());

    if (inTapRectangle_ &&
        !isWithinTapRectangle(x, y, tapRectangleCenterX_, tapRectangleCenterY_)) {
        inTapRectangle_ = false;
    }

    if (!inTapRectangle_) {
        panning_ = true;
        return listener_ ? listener_->pan(x, y, tracker_.deltaX, tracker_.deltaY) : false;
    }

    return false;
}

bool GestureDetector::touchUp(float x, float y, int pointer, int button) {
    if (pointer > 1) {
        return false;
    }

    if (inTapRectangle_ &&
        !isWithinTapRectangle(x, y, tapRectangleCenterX_, tapRectangleCenterY_)) {
        inTapRectangle_ = false;
    }

    const bool wasPanning = panning_;
    panning_ = false;

    if (pointer == 0) {
        pointer1Active_ = false;
    } else {
        pointer2Active_ = false;
    }

    if (longPressFired_) {
        return false;
    }

    if (inTapRectangle_) {
        if (lastTapButton_ != button ||
            lastTapPointer_ != pointer ||
            currentTimeNanos() - lastTapTimeNs_ > tapCountIntervalNs_ ||
            !isWithinTapRectangle(x, y, lastTapX_, lastTapY_)) {
            tapCount_ = 0;
        }
        ++tapCount_;
        lastTapTimeNs_ = currentTimeNanos();
        lastTapX_ = x;
        lastTapY_ = y;
        lastTapButton_ = button;
        lastTapPointer_ = pointer;
        touchDownTimeNs_ = 0;
        return listener_ ? listener_->tap(x, y, tapCount_, button) : false;
    }

    if (pinching_) {
        pinching_ = false;
        if (listener_) {
            listener_->pinchStop();
        }
        panning_ = true;
        // Re-anchor pan tracking to the remaining pointer
        if (pointer == 0) {
            tracker_.start(pointer2_.x, pointer2_.y, currentTimeNanos());
        } else {
            tracker_.start(pointer1_.x, pointer1_.y, currentTimeNanos());
        }
        return false;
    }

    bool handled = false;
    if (wasPanning && !panning_ && listener_) {
        handled = listener_->panStop(x, y, pointer, button);
    }

    const std::int64_t timeNs = currentTimeNanos();
    if (touchDownTimeNs_ != 0 && timeNs - touchDownTimeNs_ <= maxFlingDelayNs_) {
        tracker_.update(x, y, timeNs);
        if (listener_) {
            handled = listener_->fling(tracker_.getVelocityX(), tracker_.getVelocityY(), button) ||
                      handled;
        }
    }
    touchDownTimeNs_ = 0;
    return handled;
}

void GestureDetector::checkLongPress() {
    if (!inTapRectangle_ || longPressFired_ || touchDownTimeNs_ == 0 || !listener_) {
        return;
    }
    if (isLongPressed()) {
        longPressFired_ = listener_->longPress(pointer1_.x, pointer1_.y);
    }
}

void GestureDetector::cancel() {
    longPressFired_ = true;
}

bool GestureDetector::isLongPressed() const {
    return isLongPressed(longPressSeconds_);
}

bool GestureDetector::isLongPressed(float duration) const {
    if (touchDownTimeNs_ == 0) {
        return false;
    }
    const std::int64_t elapsed = currentTimeNanos() - touchDownTimeNs_;
    return elapsed >= static_cast<std::int64_t>(static_cast<double>(duration) * 1000000000.0);
}

void GestureDetector::reset() {
    touchDownTimeNs_ = 0;
    panning_ = false;
    if (pinching_) {
        pinching_ = false;
        if (listener_) {
            listener_->pinchStop();
        }
    }
    inTapRectangle_ = false;
    longPressFired_ = false;
    pointer1Active_ = false;
    pointer2Active_ = false;
    tracker_.lastTime = 0;
}

void GestureDetector::setTapSquareSize(float halfTapSquareSize) {
    setTapRectangleSize(halfTapSquareSize, halfTapSquareSize);
}

void GestureDetector::setTapRectangleSize(float halfTapRectangleWidth,
                                          float halfTapRectangleHeight) {
    halfTapRectangleWidth_ = halfTapRectangleWidth;
    halfTapRectangleHeight_ = halfTapRectangleHeight;
}

void GestureDetector::setTapCountInterval(float tapCountInterval) {
    tapCountIntervalNs_ =
        static_cast<std::int64_t>(static_cast<double>(tapCountInterval) * 1000000000.0);
}

// --- ZoomGestureListener ---

void ZoomGestureListener::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    storedHooks() = std::move(hooks);
}

ZoomGestureListener::RuntimeHooks ZoomGestureListener::getRuntimeHooks() {
    return currentHooks();
}

void ZoomGestureListener::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    storedHooks() = RuntimeHooks{};
}

ZoomGestureListener::ZoomGestureListener(float halfTapSquareSize,
                                         float tapCountInterval,
                                         float longPressDuration,
                                         float maxFlingDelay,
                                         std::function<gdx::Vector2()> stageSize)
    : detector_(std::make_unique<GestureDetector>(
          halfTapSquareSize,
          tapCountInterval,
          longPressDuration,
          maxFlingDelay,
          std::make_shared<PinchZoomAdapter>(*this, std::move(stageSize)))) {}

ZoomGestureListener::ZoomGestureListener(std::function<gdx::Vector2()> stageSize)
    : ZoomGestureListener(
          20.0f,
          0.4f,
          1.1f,
          static_cast<float>((std::numeric_limits<int>::max)()),
          std::move(stageSize)) {}

bool ZoomGestureListener::handle(gdx::Event& event) {
    auto* inputEvent = dynamic_cast<gdx::InputEvent*>(&event);
    if (inputEvent == nullptr) {
        return false;
    }

    switch (inputEvent->type) {
        case gdx::InputEvent::Type::touchDown: {
            detector_->touchDown(
                inputEvent->stageX, inputEvent->stageY, inputEvent->pointer, inputEvent->button);
            const auto hooks = currentHooks();
            if (hooks.addTouchFocus) {
                gdx::Stage* stage = nullptr;
                if (inputEvent->listenerActor != nullptr) {
                    stage = inputEvent->listenerActor->getStage();
                } else if (inputEvent->target != nullptr) {
                    stage = inputEvent->target->getStage();
                }
                if (stage != nullptr) {
                    hooks.addTouchFocus(stage, this, inputEvent->listenerActor,
                                        inputEvent->target, inputEvent->pointer,
                                        inputEvent->button);
                }
            }
            return true;
        }
        case gdx::InputEvent::Type::touchUp: {
            if (isTouchFocusCancelEvent(*inputEvent)) {
                detector_->reset();
                return false;
            }
            detector_->touchUp(
                inputEvent->stageX, inputEvent->stageY, inputEvent->pointer, inputEvent->button);
            return true;
        }
        case gdx::InputEvent::Type::touchDragged: {
            detector_->touchDragged(inputEvent->stageX, inputEvent->stageY, inputEvent->pointer);
            return true;
        }
        case gdx::InputEvent::Type::scrolled: {
            return scrolled(inputEvent->scrollAmountX, inputEvent->scrollAmountY);
        }
        default:
            return false;
    }
}

bool ZoomGestureListener::scrolled(float amountX, float amountY) {
    (void)amountX;
    (void)amountY;
    return false;
}

void ZoomGestureListener::pinch(const gdx::Vector2& translation, float scaleChange) {
    (void)translation;
    (void)scaleChange;
}

void ZoomGestureListener::pinchStop() {}

} // namespace unciv::ui::components
