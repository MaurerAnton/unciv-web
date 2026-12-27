#include "unciv/ui/components/widgets/LoadingImage.hpp"

#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"

#include <cmath>
#include <cstdint>
#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& loadingImageHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

LoadingImage::RuntimeHooks& loadingImageHooksSlot() {
    static LoadingImage::RuntimeHooks hooks;
    return hooks;
}

LoadingImage::RuntimeHooks currentLoadingImageHooks() {
    std::lock_guard<std::mutex> lock(loadingImageHooksMutex());
    return loadingImageHooksSlot();
}

} // namespace

// Mirrors LibGDX TemporalAction-derived FadeoverAction in LoadingImage.kt.
class LoadingImage::FadeoverAction : public gdx::Action {
public:
    FadeoverAction(LoadingImage& owner,
                   float endAlpha,
                   float delay,
                   std::function<void()> onComplete = nullptr)
        : owner_(owner),
          endAlpha_(endAlpha),
          duration_(owner.style_.fadeDuration),
          onComplete_(std::move(onComplete)) {
        if (delay > 0.0f) {
            time_ = -delay;
        }
    }

    bool act(float delta) override {
        if (complete_) {
            return true;
        }
        if (!began_) {
            begin();
            began_ = true;
        }
        time_ += delta;
        complete_ = (time_ >= duration_);
        float percent = 0.0f;
        if (complete_) {
            percent = 1.0f;
        } else if (duration_ > 0.0f) {
            percent = time_ / duration_;
        } else {
            percent = 1.0f;
        }
        update(percent);
        if (complete_) {
            end();
        }
        return complete_;
    }

private:
    void begin() {
        startAlpha_ = owner_.loadingIcon_ ? owner_.loadingIcon_->getColor().a : 0.0f;
        totalChange_ = endAlpha_ - startAlpha_;
        duration_ = owner_.style_.fadeDuration * std::fabs(totalChange_);
    }

    void update(float percent) {
        if (percent < 0.0f) {
            return;
        }
        const float alpha = startAlpha_ + percent * totalChange_;
        if (owner_.loadingIcon_) {
            owner_.loadingIcon_->getColor().a = alpha;
        }
        if (!owner_.idleIcon_) {
            return;
        }
        const float hiddenAlpha = owner_.style_.idleIconHiddenAlpha;
        owner_.idleIcon_->getColor().a = (1.0f - alpha) * (1.0f - hiddenAlpha) + hiddenAlpha;
    }

    void end() {
        if (endAlpha_ == 0.0f) {
            owner_.setHidden();
        }
        if (onComplete_) {
            onComplete_();
        }
    }

    LoadingImage& owner_;
    float endAlpha_ = 0.0f;
    float startAlpha_ = 0.0f;
    float totalChange_ = 1.0f;
    float duration_ = 0.2f;
    float time_ = 0.0f;
    bool began_ = false;
    bool complete_ = false;
    std::function<void()> onComplete_;
};

// Mirrors LibGDX TemporalAction-derived SpinAction in LoadingImage.kt.
class LoadingImage::SpinAction : public gdx::Action {
public:
    explicit SpinAction(LoadingImage& owner)
        : owner_(owner),
          duration_(owner.style_.rotationDuration) {}

    bool act(float delta) override {
        time_ += delta;
        const bool complete = (duration_ <= 0.0f) || (time_ >= duration_);
        float percent = complete ? 1.0f : (time_ / duration_);
        // Arrows point clockwise, Actor.rotation is counterclockwise: negate.
        if (owner_.loadingIcon_) {
            owner_.loadingIcon_->setRotation(360.0f * (1.0f - percent));
        }
        if (complete) {
            // Mirrors `restart()` in SpinAction.end() so the spin loops continuously.
            time_ = 0.0f;
            return false;
        }
        return false;
    }

private:
    LoadingImage& owner_;
    float duration_ = 4.0f;
    float time_ = 0.0f;
};

void LoadingImage::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(loadingImageHooksMutex());
    loadingImageHooksSlot() = std::move(hooks);
}

LoadingImage::RuntimeHooks LoadingImage::getRuntimeHooks() {
    return currentLoadingImageHooks();
}

void LoadingImage::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(loadingImageHooksMutex());
    loadingImageHooksSlot() = RuntimeHooks{};
}

std::shared_ptr<gdx::Image> LoadingImage::resolveImage(const std::string& name) {
    const RuntimeHooks hooks = currentLoadingImageHooks();
    if (hooks.getImage) {
        if (auto img = hooks.getImage(name)) {
            return img;
        }
    }
    auto fallback = std::make_shared<gdx::Image>();
    fallback->setName(name);
    return fallback;
}

void LoadingImage::centerActor(gdx::Actor& child, const gdx::Actor& parent) {
    child.setPosition((parent.getWidth() - child.getWidth()) * 0.5f,
                      (parent.getHeight() - child.getHeight()) * 0.5f);
}

LoadingImage::LoadingImage(float size, Style style)
    : animated(UncivGame::isCurrentInitialized() ? GUI::getSettings().continuousRendering : false),
      size_(size),
      style_(std::move(style)) {
    setTransform(false);
    setSize(size_, size_);

    float factor = 1.0f;
    if (!std::isnan(style_.innerSizeFactor)) {
        factor = style_.innerSizeFactor;
    } else if (style_.circleColor == gdx::Color::CLEAR) {
        factor = 1.0f;
    } else {
        factor = 0.785f; // close to pi/4
    }
    const float innerSize = size_ * factor;

    if (style_.circleColor != gdx::Color::CLEAR) {
        circle_ = resolveImage(style_.circleImageName);
        circle_->setColor(style_.circleColor);
        circle_->setSize(size_, size_);
        addActor(circle_);
    }

    if (style_.idleIconColor != gdx::Color::CLEAR) {
        idleIcon_ = resolveImage(style_.idleImageName);
        idleIcon_->setColor(style_.idleIconColor);
        idleIcon_->setSize(innerSize, innerSize);
        centerActor(*idleIcon_, *this);
        addActor(idleIcon_);
    }

    loadingIcon_ = resolveImage(style_.loadingImageName);
    loadingIcon_->setColor(style_.loadingColor);
    loadingIcon_->getColor().a = 0.0f;
    loadingIcon_->setSize(innerSize, innerSize);
    loadingIcon_->setOrigin(gdx::Align::center);
    loadingIcon_->setVisible(false);
    centerActor(*loadingIcon_, *this);
    addActor(loadingIcon_);
}

void LoadingImage::show() {
    loadingStarted_ = std::chrono::steady_clock::now();
    if (loadingIcon_) {
        loadingIcon_->setVisible(true);
    }
    clearActions();
    if (animated) {
        addAction(std::make_shared<FadeoverAction>(*this, 1.0f, 0.0f));
        addAction(std::make_shared<SpinAction>(*this));
    } else {
        if (loadingIcon_) {
            loadingIcon_->getColor().a = 1.0f;
        }
        if (idleIcon_) {
            idleIcon_->getColor().a = style_.idleIconHiddenAlpha;
        }
    }
}

void LoadingImage::hide(std::function<void()> onComplete) {
    if (animated) {
        hideAnimated(std::move(onComplete));
    } else {
        hideDelayed(std::move(onComplete));
    }
}

bool LoadingImage::isShowing() const {
    return loadingIcon_ && loadingIcon_->isVisible() && !hasActions();
}

void LoadingImage::hideAnimated(std::function<void()> onComplete) {
    clearActions();
    const float delay = getWaitDuration() - 2.0f * style_.fadeDuration;
    addAction(std::make_shared<FadeoverAction>(*this, 0.0f, delay, std::move(onComplete)));
}

void LoadingImage::hideDelayed(std::function<void()> onComplete) {
    const float waitDuration = getWaitDuration();
    if (waitDuration == 0.0f) {
        setHidden();
        return;
    }
    clearActions();
    addAction(gdx::Actions::delay(waitDuration, gdx::Actions::run([this, cb = std::move(onComplete)]() {
        setHidden();
        if (cb) {
            cb();
        }
    })));
}

void LoadingImage::setHidden() {
    clearActions();
    if (loadingIcon_) {
        loadingIcon_->setVisible(false);
        loadingIcon_->getColor().a = 0.0f;
    }
    if (idleIcon_) {
        idleIcon_->getColor().a = 1.0f;
    }
}

float LoadingImage::getWaitDuration() const {
    std::int64_t elapsedMs = 0;
    if (loadingStarted_.has_value()) {
        const auto now = std::chrono::steady_clock::now();
        elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now - *loadingStarted_)
                        .count();
    }
    if (elapsedMs >= static_cast<std::int64_t>(style_.minShowTime)) {
        return 0.0f;
    }
    return static_cast<float>(static_cast<std::int64_t>(style_.minShowTime) - elapsedMs) * 0.001f;
}

void LoadingImage::dispose() {
    clearActions();
}

} // namespace unciv::ui::components::widgets
