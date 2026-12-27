#include "unciv/ui/components/input/ActivationListener.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ActivationTypes.hpp"

#include <cmath>

namespace unciv::ui::components::input {

//region GestureDetector

GestureDetector::GestureDetector(float halfTapSquareSize,
                                 float tapCountInterval,
                                 float longPressDuration,
                                 float maxFlingDelay)
    : tapSquareSize_(halfTapSquareSize),
      longPressSeconds_(longPressDuration),
      maxFlingDelaySeconds_(maxFlingDelay) {
    setTapCountInterval(tapCountInterval);
}

bool GestureDetector::isInTapSquare(float x, float y, float centerX, float centerY) const noexcept {
    return std::fabs(x - centerX) < tapSquareSize_ && std::fabs(y - centerY) < tapSquareSize_;
}

bool GestureDetector::isInTapSquare(float x, float y) const noexcept {
    return inTapSquare_ && isInTapSquare(x, y, tapSquareCenterX_, tapSquareCenterY_);
}

bool GestureDetector::isLongPressed(float durationSeconds) const noexcept {
    if (gestureStartTimeNanos_ == 0) {
        return false;
    }
    const std::int64_t elapsedNanos = gdx::nanoTime() - gestureStartTimeNanos_;
    return static_cast<double>(elapsedNanos) >= static_cast<double>(durationSeconds) * 1000000000.0;
}

bool GestureDetector::touchDown(float x, float y, int pointer, int button) {
    if (pointer > 1) {
        return false;
    }
    if (pointer == 0) {
        gestureStartTimeNanos_ = gdx::nanoTime();
        inTapSquare_ = true;
        trackingTouch_ = true;
        longPressFired_ = false;
        activePointer_ = pointer;
        activeButton_ = button;
        tapSquareCenterX_ = x;
        tapSquareCenterY_ = y;
    } else {
        inTapSquare_ = false;
    }
    return true;
}

bool GestureDetector::touchDragged(float x, float y, int pointer) {
    if (!trackingTouch_ || pointer != activePointer_) {
        return false;
    }
    if (inTapSquare_ && !isInTapSquare(x, y, tapSquareCenterX_, tapSquareCenterY_)) {
        inTapSquare_ = false;
    }
    return true;
}

int GestureDetector::touchUp(float x, float y, int pointer, int button) {
    if (pointer != activePointer_) {
        return 0;
    }
    const bool wasInTapSquare =
        inTapSquare_ && isInTapSquare(x, y, tapSquareCenterX_, tapSquareCenterY_);
    const bool wasLongPressed = longPressFired_;
    trackingTouch_ = false;
    inTapSquare_ = false;
    activePointer_ = -1;
    gestureStartTimeNanos_ = 0;

    if (wasLongPressed || !wasInTapSquare) {
        return 0;
    }

    const std::int64_t now = gdx::nanoTime();
    if (lastTapButton_ != button ||
        lastTapPointer_ != pointer ||
        (now - lastTapTimeNanos_) > tapCountIntervalNanos_ ||
        !isInTapSquare(x, y, lastTapX_, lastTapY_)) {
        tapCount_ = 0;
    }
    ++tapCount_;
    lastTapTimeNanos_ = now;
    lastTapX_ = x;
    lastTapY_ = y;
    lastTapButton_ = button;
    lastTapPointer_ = pointer;
    return tapCount_;
}

bool GestureDetector::checkLongPress() {
    if (!trackingTouch_ || !inTapSquare_ || longPressFired_) {
        return false;
    }
    if (isLongPressed(longPressSeconds_)) {
        longPressFired_ = true;
        inTapSquare_ = false;
        return true;
    }
    return false;
}

void GestureDetector::cancel() noexcept {
    trackingTouch_ = false;
    inTapSquare_ = false;
    longPressFired_ = true;
    gestureStartTimeNanos_ = 0;
}

void GestureDetector::reset() noexcept {
    trackingTouch_ = false;
    inTapSquare_ = false;
    longPressFired_ = false;
    activePointer_ = -1;
    gestureStartTimeNanos_ = 0;
    tapCount_ = 0;
}

//endregion

//region UncivActorGestureListener

float UncivActorGestureListener::longPressDelay() {
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings.longPressDelay;
    }
    return 1.1f;
}

float UncivActorGestureListener::multiTapInterval() {
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings.multiTapInterval;
    }
    return 0.25f;
}

UncivActorGestureListener::UncivActorGestureListener(float halfTapSquareSize)
    : gestureDetector_(halfTapSquareSize,
                       multiTapInterval(),
                       longPressDelay(),
                       static_cast<float>(std::numeric_limits<int>::max())) {}

void UncivActorGestureListener::reloadSettings() {
    gestureDetector_.setLongPressSeconds(longPressDelay());
    gestureDetector_.setTapCountInterval(multiTapInterval());
}

bool UncivActorGestureListener::touchDown(
    gdx::InputEvent& event, float x, float y, int pointer, int button) {
    touchDownTarget_ = event.target;
    listenerActor_ = event.listenerActor;
    lastTouchX_ = x;
    lastTouchY_ = y;
    const bool accepted = gestureDetector_.touchDown(x, y, pointer, button);
    onTouchDown(&event, x, y, pointer, button);
    return accepted;
}

void UncivActorGestureListener::touchDragged(gdx::InputEvent& event, float x, float y, int pointer) {
    (void)event;
    lastTouchX_ = x;
    lastTouchY_ = y;
    gestureDetector_.touchDragged(x, y, pointer);
}

void UncivActorGestureListener::touchUp(
    gdx::InputEvent& event, float x, float y, int pointer, int button) {
    lastTouchX_ = x;
    lastTouchY_ = y;
    const int count = gestureDetector_.touchUp(x, y, pointer, button);
    onTouchUp(&event, x, y, pointer, button);
    if (count > 0) {
        tap(&event, x, y, count, button);
    }
}

bool UncivActorGestureListener::updateLongPress() {
    if (!gestureDetector_.checkLongPress()) {
        return false;
    }
    return longPress(listenerActor_, lastTouchX_, lastTouchY_);
}

//endregion

//region ActivationListener

ActivationListener::ActivationListener(float halfTapSquareSize)
    : UncivActorGestureListener(halfTapSquareSize) {}

void ActivationListener::tap(gdx::InputEvent* event, float x, float y, int count, int button) {
    (void)x;
    (void)y;
    if (event == nullptr || event->listenerActor == nullptr) {
        return;
    }
    gdx::Actor* actor = event->listenerActor;
    std::optional<ActivationTypes> matchedType;
    for (ActivationTypes candidate : ActivationTypesUtil::entries()) {
        if (ActivationTypesUtil::isGesture(candidate) &&
            ActivationTypesUtil::tapCount(candidate) == count &&
            ActivationTypesUtil::button(candidate) == button) {
            matchedType = candidate;
            break;
        }
    }
    if (!matchedType.has_value()) {
        return;
    }
    activate(*actor, *matchedType);
}

bool ActivationListener::longPress(gdx::Actor* actor, float x, float y) {
    (void)x;
    (void)y;
    if (actor == nullptr) {
        return false;
    }
    // See #10050 - when a tap discards its actor or ascendants, Gdx can't cancel the longpress timer.
    if (actor->getStage() == nullptr) {
        return false;
    }
    return activate(*actor, ActivationTypes::Longpress);
}

//endregion

} // namespace unciv::ui::components::input
