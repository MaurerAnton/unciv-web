#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace unciv::ui::components::widgets {

/**
 * ScrollPane supporting pinch/wheel zoom, smooth animated `scrollTo`, edge auto-scrolling,
 * keyboard/mouse panning, continuous horizontal wrapping, and cullable viewport propagation.
 *
 * Mirrors `com.unciv.ui.components.widgets.ZoomableScrollPane` 1:1.
 */
class ZoomableScrollPane : public gdx::ScrollPane {
public:
    /** Mirrors `KeyboardPanningListener.deltaTime` (0.01f seconds per panning tick). */
    static constexpr float kKeyboardPanningDeltaTime = 0.01f;

    /**
     * Runtime callbacks decoupling `ZoomableScrollPane` from `KeyboardPanningListener`
     * and `ActorSemantics` while still integrating cleanly when those modules register hooks.
     */
    struct RuntimeHooks {
        /** Mirrors `KeyboardPanningListener.deltaTime` (default `0.01f`). */
        std::function<float()> getKeyboardPanningDeltaTime;

        /** Mirrors `Actor.semantics(hidden = true)`. */
        std::function<void(gdx::Actor& actor, bool hidden)> setActorSemanticsHidden;
    };

    /**
     * Lightweight temporal action mirroring LibGDX `TemporalAction`
     * (duration, interpolation, begin/update/end lifecycle, finish/restart).
     */
    class TemporalAction : public gdx::Action {
    public:
        TemporalAction() = default;
        explicit TemporalAction(float durationSeconds,
                                gdx::Interpolation interp = gdx::Interpolation::linear);
        ~TemporalAction() override = default;

        bool act(float delta) override;

        void finish();
        void restart();

        float getDuration() const noexcept { return duration_; }
        void setDuration(float d) noexcept { duration_ = d; }
        float getTime() const noexcept { return time_; }
        void setTime(float t) noexcept { time_ = t; }
        bool isComplete() const noexcept { return complete_; }
        bool isReverse() const noexcept { return reverse_; }
        void setReverse(bool r) noexcept { reverse_ = r; }
        const gdx::Interpolation& getInterpolation() const noexcept { return interpolation_; }
        void setInterpolation(gdx::Interpolation interp) { interpolation_ = std::move(interp); }

    protected:
        virtual void begin() {}
        virtual void end() {}
        virtual void update(float percent) = 0;

    private:
        float duration_ = 0.0f;
        float time_ = 0.0f;
        gdx::Interpolation interpolation_ = gdx::Interpolation::linear;
        bool reverse_ = false;
        bool began_ = false;
        bool complete_ = false;
    };

    /**
     * Float interpolation action mirroring LibGDX `FloatAction(start, end, duration)`.
     */
    class FloatAction : public TemporalAction {
    public:
        FloatAction(float startValue = 0.0f,
                    float endValue = 1.0f,
                    float durationSeconds = 0.0f,
                    gdx::Interpolation interp = gdx::Interpolation::linear);
        ~FloatAction() override = default;

        float getValue() const noexcept { return value_; }
        void setValue(float v) noexcept { value_ = v; }
        float getStart() const noexcept { return start_; }
        void setStart(float s) noexcept { start_ = s; }
        float getEnd() const noexcept { return end_; }
        void setEnd(float e) noexcept { end_ = e; }

    protected:
        void begin() override;
        void update(float percent) override;

    private:
        float start_ = 0.0f;
        float end_ = 1.0f;
        float value_ = 0.0f;
    };

    /**
     * Gesture listener base mirroring LibGDX `ActorGestureListener` for drag/pan tracking.
     */
    class ActorGestureListener : public gdx::InputListener {
    public:
        ActorGestureListener() = default;
        ~ActorGestureListener() override = default;

        bool touchDown(gdx::InputEvent& event, float x, float y, int pointer, int button) override;
        void touchDragged(gdx::InputEvent& event, float x, float y, int pointer) override;
        void touchUp(gdx::InputEvent& event, float x, float y, int pointer, int button) override;

        virtual void pan(gdx::InputEvent& event, float x, float y, float deltaX, float deltaY) {
            (void)event;
            (void)x;
            (void)y;
            (void)deltaX;
            (void)deltaY;
        }

        virtual void panStop(gdx::InputEvent* event, float x, float y, int pointer, int button) {
            (void)event;
            (void)x;
            (void)y;
            (void)pointer;
            (void)button;
        }

    private:
        bool tracking_ = false;
        bool panning_ = false;
        int activePointer_ = -1;
        int activeButton_ = 0;
        float lastX_ = 0.0f;
        float lastY_ = 0.0f;
    };

    /**
     * Two-finger pinch and scroll-wheel listener mirroring
     * `com.unciv.ui.components.ZoomGestureListener` as the base of `ZoomListener`.
     */
    class ZoomGestureBase : public gdx::EventListener {
    public:
        ZoomGestureBase(float halfTapSquareSize,
                        float tapCountInterval,
                        float longPressDuration,
                        float maxFlingDelay,
                        std::function<gdx::Vector2()> stageSize);

        explicit ZoomGestureBase(std::function<gdx::Vector2()> stageSize);
        ~ZoomGestureBase() override = default;

        bool handle(gdx::Event& event) override;

        virtual bool scrolled(float amountX, float amountY) {
            (void)amountX;
            (void)amountY;
            return false;
        }

        /** [translation] in stage coordinates. */
        virtual void pinch(const gdx::Vector2& translation, float scaleChange) {
            (void)translation;
            (void)scaleChange;
        }

        virtual void pinchStop() {}

        void resetDetector();

    private:
        struct PointerState {
            bool active = false;
            gdx::Vector2 initialPos;
            gdx::Vector2 currentPos;
        };

        void handleTouchDown(float stageX, float stageY, int pointer);
        void handleTouchDragged(float stageX, float stageY, int pointer);
        void handleTouchUp(int pointer);

        float halfTapSquareSize_ = 20.0f;
        float tapCountInterval_ = 0.4f;
        float longPressDuration_ = 1.1f;
        float maxFlingDelay_ = 2147483647.0f;
        std::function<gdx::Vector2()> stageSize_;

        PointerState pointer0_;
        PointerState pointer1_;
        bool pinching_ = false;
        std::optional<gdx::Vector2> lastFocus_;
        float lastDistance_ = 0.0f;
    };

    /**
     * Inner zoom listener mirroring `ZoomableScrollPane.ZoomListener`.
     */
    class ZoomListener : public ZoomGestureBase {
    public:
        /** Animated zoom interpolation action mirroring `ZoomListener.ZoomAction`. */
        class ZoomAction : public TemporalAction {
        public:
            float startingZoom = 1.0f;
            float finishingZoom = 1.0f;
            float currentZoom = 1.0f;

            explicit ZoomAction(ZoomListener& listener);
            ~ZoomAction() override = default;

        protected:
            void begin() override;
            void end() override;
            void update(float percent) override;

        private:
            ZoomListener& listener_;
        };

        bool isZooming = false;

        explicit ZoomListener(ZoomableScrollPane& owner);
        ~ZoomListener() override = default;

        void zoomOut(float zoomMultiplier = 0.82f);
        void zoomIn(float zoomMultiplier = 0.82f);

        void pinch(const gdx::Vector2& translation, float scaleChange) override;
        void pinchStop() override;
        bool scrolled(float amountX, float amountY) override;

    private:
        ZoomableScrollPane& owner_;
        std::shared_ptr<ZoomAction> zoomAction_;
    };

    /**
     * Inner flick/pan scroll listener mirroring `ZoomableScrollPane.FlickScrollListener`.
     */
    class FlickScrollListener : public ActorGestureListener {
    public:
        explicit FlickScrollListener(ZoomableScrollPane& owner);
        ~FlickScrollListener() override = default;

        void pan(gdx::InputEvent& event, float x, float y, float deltaX, float deltaY) override;
        void panStop(gdx::InputEvent* event, float x, float y, int pointer, int button) override;

    private:
        ZoomableScrollPane& owner_;
        bool isPanning_ = false;
    };

    /**
     * Smooth animated scroll-to action mirroring `ZoomableScrollPane.ScrollToAction`.
     */
    class ScrollToAction : public FloatAction {
    public:
        explicit ScrollToAction(ZoomableScrollPane& zoomableScrollPane);
        ~ScrollToAction() override = default;

    protected:
        void update(float percent) override;

    private:
        ZoomableScrollPane& zoomableScrollPane_;
        float originalScrollX_ = 0.0f;
        float originalScrollY_ = 0.0f;
    };

    float minZoom = 0.5f;
    float maxZoom = 2.0f;
    bool continuousScrollingX = false;

    std::function<void(float width, float height, const gdx::Rectangle& viewport)>
        onViewportChangedListener;
    std::function<void()> onPanStopListener;
    std::function<void()> onPanStartListener;
    std::function<void()> onZoomStopListener;
    std::function<void()> onZoomStartListener;

    /** Will be set from `GameSettings.mapAutoScroll`. */
    bool isAutoScrollEnabled = false;
    /** Will be set from `GameSettings.mapPanningSpeed`. */
    float mapPanningSpeed = 6.0f;

    explicit ZoomableScrollPane(float extraCullingX = 0.0f,
                                float extraCullingY = 0.0f,
                                float minZoomValue = 0.5f,
                                std::optional<float> maxZoomValue = std::nullopt);
    ZoomableScrollPane(float extraCullingX,
                       float extraCullingY,
                       float minZoomValue,
                       float maxZoomValue);
    ~ZoomableScrollPane() override = default;

    virtual void reloadMaxZoom();

    /** No-op override suppressing default mouse-wheel vertical scrolling. */
    virtual void addScrollListener() {}

    /** Returns the content actor placed inside the internal padding Group, or `nullptr`. */
    std::shared_ptr<gdx::Actor> getActor() const;

    /** Sets the content actor inside the internal padding Group (preserving the wrapper Group). */
    void setActor(std::shared_ptr<gdx::Actor> content);

    /** Returns the internal wrapper Group directly held by `gdx::ScrollPane`. */
    std::shared_ptr<gdx::Group> getWrapperGroup() const;

    void scrollX(float pixelsX);
    void setScrollX(float pixels);
    void scrollY(float pixelsY);
    void setScrollY(float pixels);

    void setWidth(float w) override;
    void setHeight(float h) override;
    void setSize(float w, float h) override;
    void setBounds(float x, float y, float w, float h) override;

    virtual void sizeChanged();

    void updateCulling();

    virtual void zoom(float zoomScale);
    void zoomIn(bool immediate = false);
    void zoomOut(bool immediate = false);
    bool isZooming() const noexcept;

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    virtual float restrictX(float deltaX) const;
    virtual float restrictY(float deltaY) const;

    /**
     * Perform keyboard WASD or mouse-at-edge panning.
     * Called from `KeyboardPanningListener` and `draw` if `isAutoScrollEnabled` is on.
     *
     * Positive [deltaX] = Left, Positive [deltaY] = DOWN.
     */
    void doKeyOrMousePanning(float deltaX, float deltaY);

    virtual std::shared_ptr<ActorGestureListener> getFlickScrollListener();
    const std::shared_ptr<ZoomListener>& getZoomListener() const noexcept { return zoomListener_; }

    void setScrollbarsVisible(bool visible) noexcept { scrollbarsVisible_ = visible; }
    bool areScrollbarsVisible() const noexcept { return scrollbarsVisible_; }

    /** Removes a specific action from this actor (mirroring LibGDX `Actor.removeAction`). */
    void removeAction(const std::shared_ptr<gdx::Action>& action);

    bool isScrolling() const;

    /** Get the scrolling destination if currently scrolling, else the current scroll position. */
    gdx::Vector2 scrollingDestination() const;

    /**
     * Scroll the pane to specified coordinates.
     * @return `true` if scroll position got changed or started being changed, `false`
     *   if already centered there or already scrolling there.
     */
    bool scrollTo(float x, float y, bool immediately = false);

    using gdx::ScrollPane::scrollTo;

    /** Overwrite [rect] with the currently scrolled-to viewport of the whole scrollable area. */
    void getViewport(gdx::Rectangle& rect) const;

    /** Returns the currently scrolled-to viewport of the whole scrollable area. */
    gdx::Rectangle getViewport() const;

    /**
     * Horizontal/vertical scroll maxima based on the internal padding wrapper's current dimensions.
     */
    float getMaxX() const;
    float getMaxY() const;

    void onViewportChanged();

    void act(float delta) override;

    /**
     * LibGDX `Interpolation.fastSlow` (exact alias of `Interpolation.pow2Out`: `1 - (1 - a)^2`).
     */
    static gdx::Interpolation fastSlowInterpolation();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    float horizontalPadding() const noexcept { return getWidth() * 0.5f; }
    float verticalPadding() const noexcept { return getHeight() * 0.5f; }

private:
    void updatePadding();

    float extraCullingX_ = 0.0f;
    float extraCullingY_ = 0.0f;
    std::shared_ptr<ZoomListener> zoomListener_;
    std::shared_ptr<ActorGestureListener> flickScrollListener_;
    bool scrollbarsVisible_ = false;
    std::optional<gdx::Vector2> scrollingTo_;
    std::shared_ptr<gdx::Action> scrollingAction_;
};

} // namespace unciv::ui::components::widgets
