#include "unciv/ui/screens/mainmenuscreen/EasterEggFloatingArt.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace unciv::ui::screens::mainmenuscreen {

namespace {

constexpr double kPi = 3.14159265358979323846;

/** Exact LibGDX `Interpolation.BounceOut(4)` helper. */
float applyBounceOut4(float a) {
    if (a >= 1.0f) {
        return 1.0f;
    }
    static constexpr std::array<float, 4> kWidths = {0.68f, 0.34f, 0.2f, 0.15f};
    static constexpr std::array<float, 4> kHeights = {1.0f, 0.26f, 0.11f, 0.03f};

    a += kWidths[0] * 0.5f;
    float width = kWidths[0];
    float height = kHeights[0];
    for (std::size_t i = 0; i < kWidths.size(); ++i) {
        width = kWidths[i];
        if (a <= width) {
            height = kHeights[i];
            break;
        }
        a -= width;
    }
    a /= width;
    const float z = 4.0f / width * height * a;
    return 1.0f - (z - z * a) * width;
}

/** Exact LibGDX `Interpolation.bounce` (`Bounce(4)`). */
gdx::Interpolation makeBounceInterpolation() {
    return gdx::Interpolation{[](float a) -> float {
        if (a <= 0.5f) {
            return (1.0f - applyBounceOut4(1.0f - a * 2.0f)) * 0.5f;
        }
        return applyBounceOut4(a * 2.0f - 1.0f) * 0.5f + 0.5f;
    }};
}

/** Exact LibGDX `Interpolation.swing` (`Swing(1.5f)`). */
gdx::Interpolation makeSwingInterpolation() {
    return gdx::Interpolation{[](float a) -> float {
        constexpr float kScale = 3.0f; // Swing(1.5f) stores scale = 1.5f * 2
        if (a <= 0.5f) {
            a *= 2.0f;
            return a * a * ((kScale + 1.0f) * a - kScale) * 0.5f;
        }
        a -= 1.0f;
        a *= 2.0f;
        return a * a * ((kScale + 1.0f) * a + kScale) * 0.5f + 1.0f;
    }};
}

/** Exact LibGDX `Interpolation.smoother` (Perlin quintic step). */
gdx::Interpolation makeSmootherInterpolation() {
    return gdx::Interpolation{[](float a) -> float {
        return a * a * a * (a * (a * 6.0f - 15.0f) + 10.0f);
    }};
}

/** Exact LibGDX `Interpolation.fastSlow` (`pow3Out`). */
gdx::Interpolation makeFastSlowInterpolation() {
    return gdx::Interpolation{[](float a) -> float {
        const float t = a - 1.0f;
        return t * t * t + 1.0f;
    }};
}

/** Exact LibGDX `Interpolation.slowFast` (`pow3In`). */
gdx::Interpolation makeSlowFastInterpolation() {
    return gdx::Interpolation{[](float a) -> float {
        return a * a * a;
    }};
}

/**
 * Relative move action with interpolation mirroring LibGDX `Actions.moveBy(x, y, duration, interp)`.
 */
class MoveByInterpolatedAction : public gdx::Action {
public:
    MoveByInterpolatedAction(float amountX,
                             float amountY,
                             float duration,
                             gdx::Interpolation interpolation)
        : amountX_(amountX),
          amountY_(amountY),
          duration_(duration),
          interpolation_(std::move(interpolation)) {}

    bool act(float delta) override {
        if (actor_ == nullptr) {
            return true;
        }
        elapsed_ += delta;
        const float rawPercent = (duration_ <= 0.0f)
            ? 1.0f
            : gdx::MathUtils::clamp(elapsed_ / duration_, 0.0f, 1.0f);
        const float percent = interpolation_.apply(rawPercent);
        const float deltaPercent = percent - lastPercent_;
        lastPercent_ = percent;
        actor_->moveBy(amountX_ * deltaPercent, amountY_ * deltaPercent);
        return rawPercent >= 1.0f;
    }

private:
    float amountX_ = 0.0f;
    float amountY_ = 0.0f;
    float duration_ = 0.0f;
    float elapsed_ = 0.0f;
    float lastPercent_ = 0.0f;
    gdx::Interpolation interpolation_;
};

} // namespace

std::shared_ptr<EasterEggFloatingArt> EasterEggFloatingArt::create(
    gdx::Stage& stage, const std::string& name) {
    auto art = std::make_shared<EasterEggFloatingArt>(stage, name);
    art->attachToStage(stage);
    return art;
}

EasterEggFloatingArt::EasterEggFloatingArt(gdx::Stage& stage, const std::string& name)
    : centerX_(stage.getWidth() * 0.5f),
      centerY_(stage.getHeight() * 0.5f) {
    for (int index = 1; index <= 99; ++index) {
        const std::string textureName = "EasterEggs/" + name + std::to_string(index);
        if (!images::ImageGetter::imageExists(textureName)) {
            break;
        }
        if (auto image = images::ImageGetter::getImage(textureName)) {
            images_.push_back(std::move(image));
        }
    }

    float maxPrefWidth = 0.0f;
    float maxPrefHeight = 0.0f;
    for (const auto& img : images_) {
        if (img) {
            maxPrefWidth = std::max(maxPrefWidth, img->getPrefWidth());
            maxPrefHeight = std::max(maxPrefHeight, img->getPrefHeight());
        }
    }

    placementRadius_ = std::sqrt(
        centerX_ * centerX_ + centerY_ * centerY_ +
        maxPrefWidth * maxPrefWidth + maxPrefHeight * maxPrefHeight);

    if (!images_.empty()) {
        setFillParent(true);
    }
}

void EasterEggFloatingArt::attachToStage(gdx::Stage& stage) {
    if (images_.empty() || started_) {
        return;
    }
    started_ = true;
    setFillParent(true);
    stage.addActor(shared_from_this());
    nextImage();
}

void EasterEggFloatingArt::nextImage() {
    if (images_.empty()) {
        return;
    }
    auto& rng = gdx::Random::Default();
    const float delaySeconds = rng.nextFloat() * 4.0f + 2.0f;

    std::weak_ptr<gdx::Actor> weakSelf = weak_from_this();
    const bool hasSharedOwner = !weakSelf.expired();
    EasterEggFloatingArt* rawSelf = this;

    addAction(gdx::Actions::delay(delaySeconds, gdx::Actions::run([weakSelf, hasSharedOwner, rawSelf]() {
        EasterEggFloatingArt* self = rawSelf;
        std::shared_ptr<gdx::Actor> keepAlive;
        if (hasSharedOwner) {
            keepAlive = weakSelf.lock();
            if (!keepAlive) {
                return;
            }
            self = static_cast<EasterEggFloatingArt*>(keepAlive.get());
        }
        if (self->images_.empty()) {
            return;
        }

        auto& localRng = gdx::Random::Default();
        const std::shared_ptr<gdx::Image>& image = localRng.random(self->images_);
        if (!image) {
            return;
        }

        const double angle = localRng.nextDouble() * 2.0 * kPi;
        // +/- 30 deg so they won't always cross the center exactly
        const double angle2 = angle + (localRng.nextDouble() * 0.3333 - 0.1667) * kPi;
        const float offsetX = static_cast<float>(self->placementRadius_ * std::cos(angle));
        const float offsetY = static_cast<float>(self->placementRadius_ * std::sin(angle));
        const float moveToX = static_cast<float>(self->placementRadius_ * std::cos(angle2));
        const float moveToY = static_cast<float>(self->placementRadius_ * std::sin(angle2));

        image->setPosition(self->centerX_ - offsetX, self->centerY_ - offsetY, gdx::Align::center);
        self->addActor(image);
        self->animateImage(*image, offsetX + moveToX, offsetY + moveToY);
    })));
}

void EasterEggFloatingArt::animateImage(gdx::Image& image, float moveByX, float moveByY) {
    auto& rng = gdx::Random::Default();
    const float duration = rng.nextFloat() * 8.0f + 3.0f;
    const gdx::Interpolation interpolation = pickRandomInterpolation(rng.nextInt(6));

    image.getColor().a = 1.0f;

    std::weak_ptr<gdx::Actor> weakSelf = weak_from_this();
    const bool hasSharedOwner = !weakSelf.expired();
    EasterEggFloatingArt* rawSelf = this;

    auto scheduleNext = gdx::Actions::run([weakSelf, hasSharedOwner, rawSelf]() {
        if (hasSharedOwner) {
            if (auto locked = weakSelf.lock()) {
                static_cast<EasterEggFloatingArt*>(locked.get())->nextImage();
            }
        } else {
            rawSelf->nextImage();
        }
    });

    image.addAction(gdx::Actions::sequence({
        std::make_shared<MoveByInterpolatedAction>(moveByX, moveByY, duration, interpolation),
        gdx::Actions::fadeOut(0.2f),
        std::move(scheduleNext),
        gdx::Actions::removeActor()
    }));
}

gdx::Interpolation EasterEggFloatingArt::pickRandomInterpolation(int index) {
    switch (index) {
        case 1:
            return makeBounceInterpolation();
        case 2:
            return makeSwingInterpolation();
        case 3:
            return makeSmootherInterpolation();
        case 4:
            return makeFastSlowInterpolation();
        case 5:
            return makeSlowFastInterpolation();
        default:
            return gdx::Interpolation::linear;
    }
}

} // namespace unciv::ui::screens::mainmenuscreen
