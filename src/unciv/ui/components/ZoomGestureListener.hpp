#pragma once

#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>

namespace unciv::ui::components {

/**
 * LibGDX-compatible multi-pointer `GestureDetector` supporting tap, multi-tap,
 * long-press tracking, pan, fling velocity estimation, and two-finger pinch/zoom.
 */
class GestureDetector {
public:
    class GestureListener {
    public:
        virtual ~GestureListener() = default;
        virtual bool touchDown(float x, float y, int pointer, int button) = 0;
        virtual bool tap(float x, float y, int count, int button) = 0;
        virtual bool longPress(float x, float y) = 0;
        virtual bool fling(float velocityX, float velocityY, int button) = 0;
        virtual bool pan(float x, float y, float deltaX, float deltaY) = 0;
        virtual bool panStop(float x, float y, int pointer, int button) = 0;
        virtual bool zoom(float initialDistance, float distance) = 0;
        virtual bool pinch(const gdx::Vector2& initialPointer1,
                           const gdx::Vector2& initialPointer2,
                           const gdx::Vector2& pointer1,
                           const gdx::Vector2& pointer2) = 0;
        virtual void pinchStop() = 0;
    };

    class GestureAdapter : public GestureListener {
    public:
        bool touchDown(float, float, int, int) override { return false; }
        bool tap(float, float, int, int) override { return false; }
        bool longPress(float, float) override { return false; }
        bool fling(float, float, int) override { return false; }
        bool pan(float, float, float, float) override { return false; }
        bool panStop(float, float, int, int) override { return false; }
        bool zoom(float, float) override { return false; }
        bool pinch(const gdx::Vector2&,
                   const gdx::Vector2&,
                   const gdx::Vector2&,
                   const gdx::Vector2&) override {
            return false;
        }
        void pinchStop() override {}
    };

    GestureDetector(float halfTapSquareSize,
                    float tapCountInterval,
                    float longPressDuration,
                    float maxFlingDelay,
                    std::shared_ptr<GestureListener> listener);

    GestureDetector(float halfTapRectangleWidth,
                    float halfTapRectangleHeight,
                    float tapCountInterval,
                    float longPressDuration,
                    float maxFlingDelay,
                    std::shared_ptr<GestureListener> listener);

    bool touchDown(float x, float y, int pointer, int button);
    bool touchDragged(float x, float y, int pointer);
    bool touchUp(float x, float y, int pointer, int button);

    /** Evaluates pending long-press timer when driven manually by a render/update loop. */
    void checkLongPress();

    void cancel();
    bool isLongPressed() const;
    bool isLongPressed(float duration) const;
    bool isPanning() const { return panning_; }
    bool isPinching() const { return pinching_; }
    void reset();

    void setTapSquareSize(float halfTapSquareSize);
    void setTapRectangleSize(float halfTapRectangleWidth, float halfTapRectangleHeight);
    void setTapCountInterval(float tapCountInterval);
    void setLongPressSeconds(float longPressSeconds) { longPressSeconds_ = longPressSeconds; }
    void setMaxFlingDelay(std::int64_t maxFlingDelayNanos) { maxFlingDelayNs_ = maxFlingDelayNanos; }

private:
    struct VelocityTracker {
        static constexpr int kSampleSize = 10;

        int numSamples = 0;
        float lastX = 0.0f;
        float lastY = 0.0f;
        float deltaX = 0.0f;
        float deltaY = 0.0f;
        std::int64_t lastTime = 0;
        std::array<float, kSampleSize> meanX{};
        std::array<float, kSampleSize> meanY{};
        std::array<std::int64_t, kSampleSize> meanTime{};

        void start(float x, float y, std::int64_t timeStamp);
        void update(float x, float y, std::int64_t currTime);
        float getVelocityX() const;
        float getVelocityY() const;

    private:
        static float getAverage(const std::array<float, kSampleSize>& values, int samples);
        static std::int64_t getAverage(const std::array<std::int64_t, kSampleSize>& values,
                                       int samples);
    };

    bool isWithinTapRectangle(float x, float y, float centerX, float centerY) const;
    static std::int64_t currentTimeNanos();

    float halfTapRectangleWidth_ = 20.0f;
    float halfTapRectangleHeight_ = 20.0f;
    std::int64_t tapCountIntervalNs_ = 400000000LL;
    float longPressSeconds_ = 1.1f;
    std::int64_t maxFlingDelayNs_ = 0;

    std::shared_ptr<GestureListener> listener_;

    bool inTapRectangle_ = false;
    int tapCount_ = 0;
    std::int64_t lastTapTimeNs_ = 0;
    float lastTapX_ = 0.0f;
    float lastTapY_ = 0.0f;
    int lastTapButton_ = 0;
    int lastTapPointer_ = 0;
    bool longPressFired_ = false;
    bool pinching_ = false;
    bool panning_ = false;
    bool pointer1Active_ = false;
    bool pointer2Active_ = false;

    float tapRectangleCenterX_ = 0.0f;
    float tapRectangleCenterY_ = 0.0f;
    std::int64_t touchDownTimeNs_ = 0;
    gdx::Vector2 pointer1_;
    gdx::Vector2 pointer2_;
    gdx::Vector2 initialPointer1_;
    gdx::Vector2 initialPointer2_;
    VelocityTracker tracker_;
};

/**
 * Scene2D `EventListener` translating mouse wheel scroll and two-finger pinch gestures
 * into focal-point-directed zoom scale and stage-space translation deltas.
 *
 * Mirrors `com.unciv.ui.components.ZoomGestureListener` 1:1.
 */
class ZoomGestureListener : public gdx::EventListener {
public:
    /**
     * Optional runtime hook for registering touch focus with a Stage implementation
     * that tracks multi-pointer touch focus entries.
     */
    struct RuntimeHooks {
        std::function<void(gdx::Stage* stage,
                           gdx::EventListener* listener,
                           gdx::Actor* listenerActor,
                           gdx::Actor* target,
                           int pointer,
                           int button)>
            addTouchFocus;
    };

    ZoomGestureListener(float halfTapSquareSize,
                        float tapCountInterval,
                        float longPressDuration,
                        float maxFlingDelay,
                        std::function<gdx::Vector2()> stageSize);

    explicit ZoomGestureListener(std::function<gdx::Vector2()> stageSize);

    ~ZoomGestureListener() override = default;

    bool handle(gdx::Event& event) override;

    virtual bool scrolled(float amountX, float amountY);

    /** `[translation]` in stage coordinates. */
    virtual void pinch(const gdx::Vector2& translation, float scaleChange);

    virtual void pinchStop();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    std::unique_ptr<GestureDetector> detector_;
};

} // namespace unciv::ui::components
