#pragma once

#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"

#include <cstdint>
#include <limits>
#include <optional>

namespace unciv::ui::components::input {

/**
 * Lightweight LibGDX `GestureDetector` mirror supporting configurable tap square size,
 * multi-tap interval, long-press duration, and fling timeout, plus manual/clock-driven
 * tap and long-press detection for `UncivActorGestureListener`.
 */
class GestureDetector {
public:
    GestureDetector(float halfTapSquareSize = Constants::DEFAULT_HALF_TAP_SQUARE_SIZE,
                    float tapCountInterval = 0.4f,
                    float longPressDuration = 1.1f,
                    float maxFlingDelay = static_cast<float>(std::numeric_limits<int>::max()));

    void setTapSquareSize(float halfTapSquareSize) noexcept {
        tapSquareSize_ = halfTapSquareSize;
    }
    float getTapSquareSize() const noexcept { return tapSquareSize_; }

    void setTapCountInterval(float tapCountInterval) noexcept {
        tapCountIntervalNanos_ = static_cast<std::int64_t>(tapCountInterval * 1000000000.0);
        tapCountIntervalSeconds_ = tapCountInterval;
    }
    float getTapCountInterval() const noexcept { return tapCountIntervalSeconds_; }

    void setLongPressSeconds(float longPressSeconds) noexcept {
        longPressSeconds_ = longPressSeconds;
    }
    float getLongPressSeconds() const noexcept { return longPressSeconds_; }

    void setMaxFlingDelay(float maxFlingDelay) noexcept {
        maxFlingDelaySeconds_ = maxFlingDelay;
    }
    float getMaxFlingDelay() const noexcept { return maxFlingDelaySeconds_; }

    bool isInTapSquare(float x, float y, float centerX, float centerY) const noexcept;
    bool isInTapSquare(float x, float y) const noexcept;
    void invalidateTapSquare() noexcept { inTapSquare_ = false; }
    bool isLongPressed() const noexcept { return longPressFired_; }
    bool isLongPressed(float durationSeconds) const noexcept;
    int getTapCount() const noexcept { return tapCount_; }

    /**
     * Records a touchDown event; returns true if accepted.
     * Tracks tap square center, pointer/button, and press timestamp.
     */
    bool touchDown(float x, float y, int pointer, int button);

    /** Records pointer movement; invalidates tap square if pointer leaves it. */
    bool touchDragged(float x, float y, int pointer);

    /**
     * Records a touchUp event; returns the computed tap count (`>= 1`) if a valid tap
     * completed inside the tap square without a preceding long-press, or `0` otherwise.
     */
    int touchUp(float x, float y, int pointer, int button);

    /**
     * Advances elapsed press time and returns true once when `longPressSeconds_` is reached
     * while a touch is still held inside the tap square.
     */
    bool checkLongPress();

    /** Cancels any pending long-press and resets active touch tracking. */
    void cancel() noexcept;
    void reset() noexcept;

private:
    float tapSquareSize_ = Constants::DEFAULT_HALF_TAP_SQUARE_SIZE;
    float tapCountIntervalSeconds_ = 0.4f;
    std::int64_t tapCountIntervalNanos_ = 400000000LL;
    float longPressSeconds_ = 1.1f;
    float maxFlingDelaySeconds_ = static_cast<float>(std::numeric_limits<int>::max());

    bool inTapSquare_ = false;
    bool trackingTouch_ = false;
    bool longPressFired_ = false;
    int activePointer_ = -1;
    int activeButton_ = 0;
    float tapSquareCenterX_ = 0.0f;
    float tapSquareCenterY_ = 0.0f;

    int tapCount_ = 0;
    int lastTapButton_ = -1;
    int lastTapPointer_ = -1;
    float lastTapX_ = 0.0f;
    float lastTapY_ = 0.0f;
    std::int64_t lastTapTimeNanos_ = 0;
    std::int64_t gestureStartTimeNanos_ = 0;
};

/**
 * Wraps LibGDX `ActorGestureListener`, pulling `multiTapInterval` and `longPressDelay`
 * from `UncivGame::Current.settings`.
 *
 * Mirrors `com.unciv.ui.components.input.UncivActorGestureListener` 1:1.
 */
class UncivActorGestureListener : public gdx::InputListener {
public:
    explicit UncivActorGestureListener(
        float halfTapSquareSize = Constants::DEFAULT_HALF_TAP_SQUARE_SIZE);
    ~UncivActorGestureListener() override = default;

    /** Reloads `longPressDelay` and `multiTapInterval` from global `GameSettings`. */
    void reloadSettings();

    GestureDetector& getGestureDetector() noexcept { return gestureDetector_; }
    const GestureDetector& getGestureDetector() const noexcept { return gestureDetector_; }

    /** Overrides `gdx::InputListener::touchDown` to track gestures and delegate to `touchDown` hook. */
    bool touchDown(gdx::InputEvent& event, float x, float y, int pointer, int button) override;
    void touchUp(gdx::InputEvent& event, float x, float y, int pointer, int button) override;
    void touchDragged(gdx::InputEvent& event, float x, float y, int pointer) override;

    /**
     * Checks whether an ongoing press has crossed `longPressDelay` and fires `longPress(...)`
     * if so. Useful in frame updates or headless tests.
     */
    bool updateLongPress();

    /** LibGDX `ActorGestureListener` overridable touchDown hook (void return, matches upstream). */
    virtual void onTouchDown(gdx::InputEvent* event, float x, float y, int pointer, int button) {
        (void)event;
        (void)x;
        (void)y;
        (void)pointer;
        (void)button;
    }

    /** LibGDX `ActorGestureListener` overridable touchUp hook. */
    virtual void onTouchUp(gdx::InputEvent* event, float x, float y, int pointer, int button) {
        (void)event;
        (void)x;
        (void)y;
        (void)pointer;
        (void)button;
    }

    /** Called when a tap (single, double, triple, left or right button) is recognized. */
    virtual void tap(gdx::InputEvent* event, float x, float y, int count, int button) {
        (void)event;
        (void)x;
        (void)y;
        (void)count;
        (void)button;
    }

    /** Called when a press is held for at least `longPressDelay` seconds inside the tap square. */
    virtual bool longPress(gdx::Actor* actor, float x, float y) {
        (void)actor;
        (void)x;
        (void)y;
        return false;
    }

    /** Accessors mirroring companion properties delegating to `UncivGame::Current.settings`. */
    static float longPressDelay();
    static float multiTapInterval();

protected:
    GestureDetector gestureDetector_;
    gdx::Actor* touchDownTarget_ = nullptr;
    gdx::Actor* listenerActor_ = nullptr;
    float lastTouchX_ = 0.0f;
    float lastTouchY_ = 0.0f;
};

/**
 * An `ActorGestureListener` routing taps, right-clicks, double-taps, and long-presses
 * to [ActorAttachments].
 *
 * Mirrors `com.unciv.ui.components.input.ActivationListener` 1:1.
 */
class ActivationListener : public UncivActorGestureListener {
public:
    explicit ActivationListener(float halfTapSquareSize = Constants::DEFAULT_HALF_TAP_SQUARE_SIZE);
    ~ActivationListener() override = default;

    void tap(gdx::InputEvent* event, float x, float y, int count, int button) override;
    bool longPress(gdx::Actor* actor, float x, float y) override;
};

} // namespace unciv::ui::components::input
