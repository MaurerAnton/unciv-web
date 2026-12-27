#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <concepts>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

namespace unciv::ui::components::input {
enum class KeyboardBinding;
} // namespace unciv::ui::components::input

namespace unciv::ui::components {

/**
 * Runtime hooks decoupling `UncivTooltip` from `ColorMarkupLabel`, `KeyboardBindings`,
 * and optional Stage `mouseOverActor` inspection.
 */
struct UncivTooltipHooks {
    /** Mirrors `ColorMarkupLabel(text, defaultColor, fontSize = fontSize)`. */
    std::function<std::shared_ptr<gdx::Label>(
        const std::string& text,
        const gdx::Color& defaultColor,
        int fontSize)>
        createColorMarkupLabel;

    /** Mirrors `ColorMarkupLabel.prepareText(text, textColor, symbolColor)`. */
    std::function<std::string(
        const std::string& text,
        const gdx::Color& textColor,
        const gdx::Color& symbolColor)>
        prepareColorMarkupText;

    /** Mirrors `KeyboardBindings[binding].toString()`. */
    std::function<std::string(input::KeyboardBinding binding)> keyboardBindingToString;

    /**
     * Optional hook mirroring Java reflection access to libGDX `Stage.mouseOverActor`
     * used as a workaround for libGDX issue #7577 on actor removal.
     */
    std::function<gdx::Actor*(gdx::Stage* stage)> getStageMouseOverActor;
};

void setUncivTooltipHooks(UncivTooltipHooks hooks);
UncivTooltipHooks getUncivTooltipHooks();
void resetUncivTooltipHooks();

/**
 * LibGDX-compatible `TemporalAction` driving duration-based interpolated animations.
 */
class TemporalAction : public gdx::Action {
public:
    TemporalAction() = default;
    explicit TemporalAction(float duration) : duration_(duration) {}
    TemporalAction(float duration, gdx::Interpolation interpolation)
        : duration_(duration), interpolation_(std::move(interpolation)) {}

    bool act(float delta) override;

    void finish() { time_ = duration_; }
    void restart();
    virtual void reset();

    float getTime() const { return time_; }
    void setTime(float time) { time_ = time; }
    float getDuration() const { return duration_; }
    void setDuration(float duration) { duration_ = duration; }
    const gdx::Interpolation& getInterpolation() const { return interpolation_; }
    void setInterpolation(gdx::Interpolation interpolation) {
        interpolation_ = std::move(interpolation);
    }
    bool isReverse() const { return reverse_; }
    void setReverse(bool reverse) { reverse_ = reverse; }
    bool isComplete() const { return complete_; }

protected:
    virtual void begin() {}
    virtual void update(float percent) = 0;
    virtual void end() {}

private:
    float duration_ = 0.0f;
    float time_ = 0.0f;
    gdx::Interpolation interpolation_ = gdx::Interpolation::linear;
    bool reverse_ = false;
    bool began_ = false;
    bool complete_ = false;
};

/**
 * `gdx::Container` subclass with background drawable, padding-aware preferred size,
 * and background rendering (mirroring libGDX `Container<T>` background/pack support).
 */
class TooltipContainer : public gdx::Container {
public:
    explicit TooltipContainer(std::shared_ptr<gdx::Actor> actor = nullptr);

    void setBackground(std::shared_ptr<gdx::Drawable> background);
    std::shared_ptr<gdx::Drawable> getBackground() const { return background_; }

    float getPrefWidth() const override;
    float getPrefHeight() const override;
    void layout() override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

private:
    std::shared_ptr<gdx::Drawable> background_;
};

/**
 * Non-template polymorphic base for `UncivTooltip<T>`, enabling type-erased discovery
 * and removal in `removeTooltips(gdx::Actor&)`.
 */
class UncivTooltipBase : public gdx::InputListener {
public:
    enum class TipState { Hidden, Showing, Shown, Hiding };

    /** Duration of the fade/zoom-in/out animations (seconds). */
    static constexpr float kTipAnimationDuration = 0.2f;

    /** Mirrors `AnimatedMenuPopup.indicatorAndroid`. */
    static constexpr const char* kAnimatedMenuIndicatorAndroid =
        "OtherIcons/ContextMenuAvailableA";

    virtual void show(bool immediate = false) = 0;
    virtual void hide(bool immediate = false) = 0;
    virtual TipState getState() const = 0;

    static float getOriginX(float width, int align);
    static float getOriginY(float height, int align);

    /** Returns `true` if [candidate] is [ancestor] or a descendant of [ancestor]. */
    static bool isDescendantOf(const gdx::Actor& candidate, const gdx::Actor* ancestor);

    /** Get a point over [actor]'s center, edge, or corner depending on [align]. */
    static gdx::Vector2 getEdgePoint(const gdx::Actor& actor, int align);

    /**
     * Add a `Label`-based tooltip with a rounded-corner background to [actor].
     * Removes any previous tooltips (passing empty [text] clears tooltips).
     */
    static void addTooltip(
        gdx::Actor& actor,
        const std::string& text,
        float size = 26.0f,
        bool always = false,
        int targetAlign = gdx::Align::topRight,
        int tipAlign = gdx::Align::top,
        bool hideIcons = false,
        std::function<std::string()> dynamicTextProvider = nullptr);

    /** Hide and remove all tooltips and Android context-menu indicator children on [actor]. */
    static void removeTooltips(gdx::Actor& actor);

    /** Add a single-char `Label`-based tooltip (`'I'`/`'i'` rendered lowercase `'i'`, others upper). */
    static void addTooltip(gdx::Actor& actor, char ch, float size = 26.0f);

    /** Add a dynamic `KeyboardBinding`-backed tooltip refreshed each time it is shown. */
    static void addTooltip(gdx::Actor& actor,
                           input::KeyboardBinding binding,
                           float size = 26.0f);

    /** Non-template helper for key tooltips when `KeyCharAndCode` is already resolved. */
    static void addTooltipForKey(gdx::Actor& actor,
                                 const std::string& keyDisplay,
                                 bool isUnknown,
                                 float size = 26.0f);

    /**
     * Add a `Label`-based tooltip for a `KeyCharAndCode` (mirrors `Actor.addTooltip(key, size)`).
     * Templated to avoid coupling to `KeyCharAndCode` header or tag kind before its batch is built.
     */
    template <typename KeyT>
        requires (!std::is_same_v<std::remove_cvref_t<KeyT>, char> &&
                  !std::is_same_v<std::remove_cvref_t<KeyT>, std::string> &&
                  !std::is_same_v<std::remove_cvref_t<KeyT>, input::KeyboardBinding> &&
                  requires(const KeyT& k) {
                      { k.toString() } -> std::convertible_to<std::string>;
                      { KeyT::UNKNOWN };
                      { k != KeyT::UNKNOWN } -> std::convertible_to<bool>;
                  })
    static void addTooltip(gdx::Actor& actor, const KeyT& key, float size = 26.0f) {
        if (key != KeyT::UNKNOWN) {
            addTooltip(actor, models::translations::tr(key.toString()), size);
        }
    }
};

/**
 * A replacement for libGDX `Tooltip` whose placement is anchored to the target actor
 * rather than following the mouse cursor.
 *
 * Mirrors `com.unciv.ui.components.UncivTooltip<T : Actor>` 1:1.
 *
 * @tparam T Actor type displayed inside the tooltip container.
 */
template <typename T = gdx::Actor>
    requires std::derived_from<T, gdx::Actor>
class UncivTooltip : public UncivTooltipBase {
public:
    using TipState = UncivTooltipBase::TipState;

    UncivTooltip(
        gdx::Actor* target,
        std::shared_ptr<T> content,
        int targetAlign = gdx::Align::topRight,
        int tipAlign = gdx::Align::topRight,
        gdx::Vector2 offset = gdx::Vector2::Zero,
        bool animate = true,
        std::optional<gdx::Vector2> forceContentSize = std::nullopt,
        std::function<std::optional<gdx::Vector2>()> contentRefresher = nullptr)
        : target_(target),
          content_(std::move(content)),
          targetAlign_(targetAlign),
          tipAlign_(tipAlign),
          offset_(offset),
          animate_(animate),
          contentRefresher_(std::move(contentRefresher)),
          container_(std::make_shared<TooltipContainer>(content_)) {
        if (content_) {
            content_->setTouchable(gdx::Touchable::disabled);
        }
        container_->pack();
        contentWidth_ = forceContentSize.has_value()
                            ? forceContentSize->x
                            : (content_ ? content_->getWidth() : 0.0f);
        contentHeight_ = forceContentSize.has_value()
                             ? forceContentSize->y
                             : (content_ ? content_->getHeight() : 0.0f);
    }

    /** Current visibility state of the Tooltip. */
    TipState getState() const override { return state_; }

    /** Show the Tooltip (`immediate`ly or begin the animation). Can be called programmatically. */
    void show(bool immediate = false) override {
        if (target_ == nullptr || target_->getStage() == nullptr) {
            return;
        }

        const bool useAnimation = animate_ && !immediate;
        if (state_ == TipState::Shown ||
            (state_ == TipState::Showing && useAnimation) ||
            target_->getParent() == nullptr) {
            return;
        }
        if (state_ == TipState::Showing || state_ == TipState::Hiding) {
            container_->clearActions();
            state_ = TipState::Hidden;
            container_->remove();
        }

        if (contentRefresher_) {
            const auto forceSize = contentRefresher_();
            container_->pack();
            contentWidth_ = forceSize.has_value()
                                ? forceSize->x
                                : (content_ ? content_->getWidth() : 0.0f);
            contentHeight_ = forceSize.has_value()
                                 ? forceSize->y
                                 : (content_ ? content_->getHeight() : 0.0f);
        }

        const gdx::Vector2 pos =
            target_->localToStageCoordinates(getEdgePoint(*target_, targetAlign_)).add(offset_);
        const float originX = getOriginX(contentWidth_, tipAlign_);
        const float originY = getOriginY(contentHeight_, tipAlign_);
        container_->setOrigin(originX, originY);
        container_->setPosition(pos.x - originX, pos.y - originY);
        if (useAnimation) {
            container_->setTransform(true);
            container_->getColor().a = 0.1f;
            container_->setScale(0.1f);
        } else {
            container_->setTransform(false);
            container_->getColor().a = 1.0f;
            container_->setScale(1.0f);
        }

        target_->getStage()->addActor(container_);

        if (useAnimation) {
            startShowAction(TipState::Shown);
        } else {
            state_ = TipState::Shown;
        }
    }

    /** Hide the Tooltip (`immediate`ly or begin the animation). Can be called programmatically. */
    void hide(bool immediate = false) override {
        const bool useAnimation = animate_ && !immediate;
        if (state_ == TipState::Hidden || (state_ == TipState::Hiding && useAnimation)) {
            return;
        }
        if (state_ == TipState::Showing || state_ == TipState::Hiding) {
            container_->clearActions();
            // Edge case: may only be partially shown - animate hide anyway.
            state_ = TipState::Shown;
        }
        if (useAnimation) {
            startShowAction(TipState::Hidden);
        } else {
            container_->remove();
            state_ = TipState::Hidden;
        }
    }

    void enter(gdx::InputEvent& event,
               float x,
               float y,
               int pointer,
               gdx::Actor* fromActor) override {
        (void)event;
        (void)x;
        (void)y;
        (void)pointer;
        if (fromActor != nullptr && isDescendantOf(*fromActor, target_)) {
            return;
        }
        show();
    }

    void exit(gdx::InputEvent& event,
              float x,
              float y,
              int pointer,
              gdx::Actor* toActor) override {
        (void)event;
        (void)x;
        (void)y;
        (void)pointer;
        bool mouseOverPresent = (toActor != nullptr && toActor->getStage() != nullptr);
        const auto hooks = getUncivTooltipHooks();
        if (hooks.getStageMouseOverActor) {
            gdx::Stage* stage = (target_ != nullptr) ? target_->getStage() : nullptr;
            mouseOverPresent = (hooks.getStageMouseOverActor(stage) != nullptr);
        }
        if (!touchDownSeen_ && toActor != nullptr &&
            isDescendantOf(*toActor, target_) && mouseOverPresent) {
            return;
        }
        touchDownSeen_ = false;
        hide();
    }

    bool touchDown(gdx::InputEvent& event,
                   float x,
                   float y,
                   int pointer,
                   int button) override {
        touchDownSeen_ = true;
        container_->toFront();
        return gdx::InputListener::touchDown(event, x, y, pointer, button);
    }

private:
    class ShowAction : public TemporalAction {
    public:
        ShowAction(UncivTooltip* owner, TipState endState)
            : TemporalAction(kTipAnimationDuration, gdx::Interpolation::fade),
              owner_(owner),
              endState_(endState) {
            if (endState_ == TipState::Shown) {
                transitionState_ = TipState::Showing;
                valueAdd_ = 0.1f;
                valueMul_ = 0.9f;
            } else {
                transitionState_ = TipState::Hiding;
                valueAdd_ = 1.0f;
                valueMul_ = -0.9f;
            }
            if (owner_ != nullptr) {
                owner_->state_ = transitionState_;
            }
        }

    protected:
        void update(float percent) override {
            gdx::Actor* actionTarget = getActor();
            if (actionTarget == nullptr) {
                if (owner_ != nullptr) {
                    owner_->hide(true);
                }
                finish();
                return;
            }
            if (actionTarget->getParent() == nullptr) {
                if (owner_ != nullptr) {
                    owner_->hide(true);
                }
                finish();
            }
            const float value = percent * valueMul_ + valueAdd_;
            actionTarget->getColor().a = value;
            actionTarget->setScale(value);
        }

        void end() override {
            if (owner_ != nullptr && owner_->state_ == transitionState_) {
                owner_->state_ = endState_;
            }
            if (endState_ == TipState::Hidden) {
                if (gdx::Actor* actionTarget = getActor()) {
                    actionTarget->remove();
                }
            }
        }

    private:
        UncivTooltip* owner_ = nullptr;
        TipState endState_ = TipState::Hidden;
        TipState transitionState_ = TipState::Hiding;
        float valueAdd_ = 1.0f;
        float valueMul_ = -0.9f;
    };

    void startShowAction(TipState endState) {
        container_->clearActions();
        container_->addAction(std::make_shared<ShowAction>(this, endState));
    }

    gdx::Actor* target_ = nullptr;
    std::shared_ptr<T> content_;
    int targetAlign_ = gdx::Align::topRight;
    int tipAlign_ = gdx::Align::topRight;
    gdx::Vector2 offset_ = gdx::Vector2::Zero;
    bool animate_ = true;
    std::function<std::optional<gdx::Vector2>()> contentRefresher_;

    std::shared_ptr<TooltipContainer> container_;
    TipState state_ = TipState::Hidden;
    bool touchDownSeen_ = false;
    float contentWidth_ = 0.0f;
    float contentHeight_ = 0.0f;
};

// Free-function convenience wrappers mirroring Kotlin `Actor` extensions in `UncivTooltip.Companion`

inline gdx::Vector2 getEdgePoint(const gdx::Actor& actor, int align) {
    return UncivTooltipBase::getEdgePoint(actor, align);
}

inline void addTooltip(
    gdx::Actor& actor,
    const std::string& text,
    float size = 26.0f,
    bool always = false,
    int targetAlign = gdx::Align::topRight,
    int tipAlign = gdx::Align::top,
    bool hideIcons = false,
    std::function<std::string()> dynamicTextProvider = nullptr) {
    UncivTooltipBase::addTooltip(actor, text, size, always, targetAlign, tipAlign,
                                 hideIcons, std::move(dynamicTextProvider));
}

inline void removeTooltips(gdx::Actor& actor) {
    UncivTooltipBase::removeTooltips(actor);
}

inline void addTooltip(gdx::Actor& actor, char ch, float size = 26.0f) {
    UncivTooltipBase::addTooltip(actor, ch, size);
}

inline void addTooltip(gdx::Actor& actor,
                       input::KeyboardBinding binding,
                       float size = 26.0f) {
    UncivTooltipBase::addTooltip(actor, binding, size);
}

template <typename KeyT>
    requires (!std::is_same_v<std::remove_cvref_t<KeyT>, char> &&
              !std::is_same_v<std::remove_cvref_t<KeyT>, std::string> &&
              !std::is_same_v<std::remove_cvref_t<KeyT>, input::KeyboardBinding> &&
              requires(const KeyT& k) {
                  { k.toString() } -> std::convertible_to<std::string>;
                  { KeyT::UNKNOWN };
                  { k != KeyT::UNKNOWN } -> std::convertible_to<bool>;
              })
inline void addTooltip(gdx::Actor& actor, const KeyT& key, float size = 26.0f) {
    UncivTooltipBase::addTooltip(actor, key, size);
}

} // namespace unciv::ui::components
