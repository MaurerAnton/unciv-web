#include "unciv/ui/popups/AnimatedMenuPopup.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <utility>

namespace unciv::ui::popups {

namespace {

/** Interpolated alpha animation updating an external `gdx::Color*` (mirrors `Actions.alpha(...).apply { color = ... }`). */
class ColorAlphaTemporalAction final : public components::TemporalAction {
public:
    ColorAlphaTemporalAction(gdx::Color* targetColor,
                             float targetAlpha,
                             float duration,
                             gdx::Interpolation interpolation)
        : TemporalAction(duration, std::move(interpolation)),
          targetColor_(targetColor),
          endAlpha_(targetAlpha) {}

protected:
    void begin() override {
        startAlpha_ = targetColor_ != nullptr ? targetColor_->a : 0.0f;
    }

    void update(float percent) override {
        if (targetColor_ != nullptr) {
            targetColor_->a = startAlpha_ + (endAlpha_ - startAlpha_) * percent;
        }
    }

private:
    gdx::Color* targetColor_ = nullptr;
    float startAlpha_ = 0.0f;
    float endAlpha_ = 0.0f;
};

/** Interpolated alpha animation on the action's owning `gdx::Actor`. */
class ActorAlphaTemporalAction final : public components::TemporalAction {
public:
    ActorAlphaTemporalAction(float targetAlpha, float duration, gdx::Interpolation interpolation)
        : TemporalAction(duration, std::move(interpolation)),
          endAlpha_(targetAlpha) {}

protected:
    void begin() override {
        if (gdx::Actor* actor = getActor()) {
            startAlpha_ = actor->getColor().a;
        }
    }

    void update(float percent) override {
        if (gdx::Actor* actor = getActor()) {
            actor->getColor().a = startAlpha_ + (endAlpha_ - startAlpha_) * percent;
        }
    }

private:
    float startAlpha_ = 1.0f;
    float endAlpha_ = 1.0f;
};

/** Interpolated scale animation on the action's owning `gdx::Actor`. */
class ScaleToTemporalAction final : public components::TemporalAction {
public:
    ScaleToTemporalAction(float targetScaleX,
                          float targetScaleY,
                          float duration,
                          gdx::Interpolation interpolation)
        : TemporalAction(duration, std::move(interpolation)),
          endX_(targetScaleX),
          endY_(targetScaleY) {}

protected:
    void begin() override {
        if (gdx::Actor* actor = getActor()) {
            startX_ = actor->getScaleX();
            startY_ = actor->getScaleY();
        }
    }

    void update(float percent) override {
        if (gdx::Actor* actor = getActor()) {
            actor->setScale(startX_ + (endX_ - startX_) * percent,
                            startY_ + (endY_ - startY_) * percent);
        }
    }

private:
    float startX_ = 1.0f;
    float startY_ = 1.0f;
    float endX_ = 1.0f;
    float endY_ = 1.0f;
};

models::metadata::GameSettings::LongPressIndicatorSetting currentLongPressSetting() {
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings.showLongPressIndicators;
    }
    return models::metadata::GameSettings::LongPressIndicatorSetting::Default;
}

bool isAndroidApp() {
    return gdx::Gdx::isInitialized() &&
           gdx::Gdx::app().getType() == gdx::ApplicationType::Android;
}

} // namespace

/**
 * Drawable wrapper delegating to the Popup's base background while applying the live
 * animated `backgroundColor_` tint on every draw call.
 */
class AnimatedMenuPopup::AnimatedBackgroundDrawable final : public gdx::Drawable {
public:
    AnimatedBackgroundDrawable(std::shared_ptr<gdx::Drawable> baseDrawable,
                               const gdx::Color* liveColor)
        : baseDrawable_(std::move(baseDrawable)), liveColor_(liveColor) {
        if (baseDrawable_) {
            setLeftWidth(baseDrawable_->getLeftWidth());
            setRightWidth(baseDrawable_->getRightWidth());
            setTopHeight(baseDrawable_->getTopHeight());
            setBottomHeight(baseDrawable_->getBottomHeight());
            setMinWidth(baseDrawable_->getMinWidth());
            setMinHeight(baseDrawable_->getMinHeight());
        }
    }

    void draw(gdx::SpriteBatch& batch, float x, float y, float width, float height) override {
        const gdx::Color tint = liveColor_ != nullptr ? *liveColor_ : gdx::Color::CLEAR;
        if (auto ninePatch = std::dynamic_pointer_cast<gdx::NinePatchDrawable>(baseDrawable_)) {
            ninePatch->tint(tint)->draw(batch, x, y, width, height);
            return;
        }
        if (auto region = std::dynamic_pointer_cast<gdx::TextureRegionDrawable>(baseDrawable_)) {
            region->tint(tint)->draw(batch, x, y, width, height);
            return;
        }
        batch.drawRect(x, y, width, height, tint);
    }

private:
    std::shared_ptr<gdx::Drawable> baseDrawable_;
    const gdx::Color* liveColor_ = nullptr;
};

// --- Helpers ---

void AnimatedMenuPopup::Helpers::addIndicator(gdx::Group& actor, float indicatorMinSizeRelative) {
    using Setting = models::metadata::GameSettings::LongPressIndicatorSetting;
    const Setting setting = currentLongPressSetting();
    if (setting == Setting::Off) {
        return;
    }
    if (setting == Setting::Debug || isAndroidApp()) {
        addIndicatorAndroid(actor, indicatorMinSizeRelative);
    } else {
        addIndicatorDesktop(actor, indicatorMinSizeRelative);
    }
}

void AnimatedMenuPopup::Helpers::adjustPosition(gdx::Actor& actor) {
    using Setting = models::metadata::GameSettings::LongPressIndicatorSetting;
    const Setting setting = currentLongPressSetting();
    if (setting == Setting::Off) {
        return;
    }
    if (setting != Setting::Debug && isAndroidApp()) {
        return;
    }
    gdx::Group* parent = actor.getParent();
    if (parent == nullptr) {
        return;
    }
    const float x = parent->getWidth() + actor.getWidth() * indicatorXOffsetRelativeAndroid_;
    actor.setPosition(x, 0.0f, gdx::Align::bottomRight);
}

float AnimatedMenuPopup::Helpers::getIndicatorSize(const gdx::Group& actor,
                                                   float indicatorMinSizeRelative) {
    const float actorHeight = actor.getPrefHeight();
    return std::min(maxIndicatorSize_, actorHeight * indicatorMinSizeRelative);
}

void AnimatedMenuPopup::Helpers::addIndicatorAndroid(gdx::Group& actor,
                                                     float indicatorMinSizeRelative) {
    auto icon = images::ImageGetter::getImage(indicatorAndroid, gdx::Color::WHITE);
    icon->setName(indicatorAndroid);
    const float size = getIndicatorSize(actor, indicatorMinSizeRelative);
    components::extensions::setSize(*icon, size);
    const float x = actor.getPrefWidth() + size * indicatorXOffsetRelativeAndroid_;
    icon->setPosition(x, 0.0f, gdx::Align::bottomRight);
    actor.addActor(std::move(icon));
}

void AnimatedMenuPopup::Helpers::addIndicatorDesktop(gdx::Group& actor,
                                                     float indicatorMinSizeRelative) {
    auto icon = images::ImageGetter::getImage(indicatorDesktop_, gdx::Color::WHITE);
    const float size = getIndicatorSize(actor, indicatorMinSizeRelative);
    components::extensions::setSize(*icon, size);
    const float offset = size * indicatorXOffsetRelativeDesktop_;
    actor.addListener(std::make_shared<components::UncivTooltip<gdx::Image>>(
        &actor,
        std::move(icon),
        gdx::Align::bottomRight,
        gdx::Align::bottomRight,
        gdx::Vector2{offset, 0.0f}));
}

// --- AnimatedMenuPopup ---

gdx::Vector2 AnimatedMenuPopup::getAlignedPosition(const gdx::Actor& actor, int align) {
    return actor.localToStageCoordinates(components::UncivTooltipBase::getEdgePoint(actor, align));
}

void AnimatedMenuPopup::addContextMenu(gdx::Group& group,
                                       float indicatorMinSizeRelative,
                                       std::function<std::shared_ptr<AnimatedMenuPopup>()> factory) {
    Helpers::addIndicator(group, indicatorMinSizeRelative);
    components::input::onRightClick(group, [groupPtr = &group, factory = std::move(factory)]() {
        if (components::input::isActive(groupPtr) && factory) {
            factory();
        }
    });
}

void AnimatedMenuPopup::addContextMenu(gdx::Group& group,
                                       std::function<std::shared_ptr<AnimatedMenuPopup>()> factory) {
    addContextMenu(group, 0.5f, std::move(factory));
}

void AnimatedMenuPopup::adjustContextMenuIndicators(gdx::Group& group) {
    for (gdx::Actor* icon : components::extensions::allChildren(group)) {
        if (icon != nullptr && icon->getName() == indicatorAndroid) {
            Helpers::adjustPosition(*icon);
        }
    }
}

AnimatedMenuPopup::AnimatedMenuPopup(gdx::Stage& stage, gdx::Vector2 position)
    : Popup(stage, Scrollability::None),
      container_(std::make_shared<gdx::Container>()),
      initialPosition_(position),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    initializeMenuCommon();
    // Decouple content creation from object initialization so subclasses finish initializing
    // their fields before createContentTable() runs.
    scheduleCreateAndShow(initialPosition_);
}

AnimatedMenuPopup::AnimatedMenuPopup(gdx::Stage& stage, const gdx::Actor& actor, int align)
    : AnimatedMenuPopup(stage, getAlignedPosition(actor, align)) {}

AnimatedMenuPopup::AnimatedMenuPopup(DeferShowTag, gdx::Stage& stage, gdx::Vector2 position)
    : Popup(stage, Scrollability::None),
      container_(std::make_shared<gdx::Container>()),
      initialPosition_(position),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    initializeMenuCommon();
}

AnimatedMenuPopup::AnimatedMenuPopup(DeferShowTag tag,
                                     gdx::Stage& stage,
                                     const gdx::Actor& actor,
                                     int align)
    : AnimatedMenuPopup(tag, stage, getAlignedPosition(actor, align)) {}

AnimatedMenuPopup::~AnimatedMenuPopup() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
}

void AnimatedMenuPopup::initializeMenuCommon() {
    setName("AnimatedMenuPopup");
    clickBehindToClose = true;
    components::input::keyShortcuts(*this).add(
        components::input::KeyCharAndCode::BACK, [this]() { close(); });
    innerTable->remove();

    setBackground(std::make_shared<AnimatedBackgroundDrawable>(getBackground(), &backgroundColor_));
}

void AnimatedMenuPopup::scheduleCreateAndShow(gdx::Vector2 position) {
    auto selfPin = weak_from_this().lock();
    utils::Concurrency::runOnGLThread(
        [this, selfPin = std::move(selfPin), alive = aliveToken_, position]() {
            if (!alive || !alive->load()) {
                return;
            }
            createAndShow(position);
        });
}

void AnimatedMenuPopup::scheduleCreateAndShow() {
    scheduleCreateAndShow(initialPosition_);
}

const components::SmallButtonStyle& AnimatedMenuPopup::getSmallButtonStyle() {
    if (!smallButtonStyle_.has_value()) {
        smallButtonStyle_.emplace();
    }
    return *smallButtonStyle_;
}

std::shared_ptr<gdx::Table> AnimatedMenuPopup::createContentTable() {
    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(5.0f, 15.0f, 5.0f, 15.0f).growX();
    const models::skins::SkinStrings skinStrings = resolveSkinStrings();
    table->setBackground(skinStrings.getUiBackground(
        "General/AnimatedMenu",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        gdx::Color::DARK_GRAY));
    return table;
}

std::shared_ptr<gdx::TextButton> AnimatedMenuPopup::getButton(
    const std::string& text,
    components::input::KeyboardBinding binding,
    std::function<void()> action) {
    const std::optional<gdx::TextButton::TextButtonStyle> buttonStyle(
        static_cast<const gdx::TextButton::TextButtonStyle&>(getSmallButtonStyle()));
    auto button = components::extensions::toTextButton(text, buttonStyle);
    components::input::onActivation(
        *button,
        binding,
        [this, action = std::move(action)]() {
            auto selfGuard = weak_from_this().lock();
            anyButtonWasClicked_ = true;
            if (action) {
                action();
            }
            close();
        });
    return button;
}

void AnimatedMenuPopup::createAndShow(gdx::Vector2 position) {
    std::shared_ptr<gdx::Table> newInnerTable = createContentTable();
    if (!newInnerTable) {
        // Special case: we don't want the context menu after all.
        return;
    }
    newInnerTable->pack();
    container_->setActor(newInnerTable);
    container_->setTouchable(gdx::Touchable::childrenOnly);
    container_->setTransform(true);
    container_->setScale(0.05f);
    container_->getColor().a = 0.0f;

    // Opens the screen-covering "click-behind" portion and ensures stage is set.
    open(true);

    // Guard against newInnerTable being bigger than the stage; padding keeps rounded edges clean.
    const float stageW = getStage() != nullptr ? getStage()->getWidth() : stageToShowOn.getWidth();
    const float stageH = getStage() != nullptr ? getStage()->getHeight() : stageToShowOn.getHeight();
    const float paddedHalfWidth = newInnerTable->getWidth() / 2.0f + 2.0f;
    const float paddedHalfHeight = newInnerTable->getHeight() / 2.0f + 2.0f;
    const float targetX = (paddedHalfWidth * 2.0f > stageW)
                              ? (stageW / 2.0f)
                              : std::clamp(position.x, paddedHalfWidth, stageW - paddedHalfWidth);
    const float targetY = (paddedHalfHeight * 2.0f > stageH)
                              ? (stageH / 2.0f)
                              : std::clamp(position.y, paddedHalfHeight, stageH - paddedHalfHeight);
    container_->setPosition(targetX, targetY);
    gdx::Group::addActor(container_);

    // Zoom-fade the container in.
    container_->addAction(gdx::Actions::parallel({
        std::make_shared<ScaleToTemporalAction>(
            1.0f, 1.0f, animationDuration_, gdx::Interpolation::fade),
        std::make_shared<ActorAlphaTemporalAction>(
            1.0f, animationDuration_, gdx::Interpolation::fade)
    }));

    // Gradually darken the outside backdrop at the same time.
    backgroundColor_.set(0.0f, 0.0f, 0.0f, 0.0f);
    gdx::Actor::addAction(std::make_shared<ColorAlphaTemporalAction>(
        &backgroundColor_, 0.35f, animationDuration_, gdx::Interpolation::fade));
}

void AnimatedMenuPopup::close() {
    auto selfGuard = weak_from_this().lock();
    const auto toNotify = closeListeners;
    closeListeners.clear();
    for (const auto& listener : toNotify) {
        if (listener) {
            listener();
        }
    }

    if (container_->getParent() == nullptr) {
        Popup::close();
        if (afterCloseCallback) {
            afterCloseCallback();
        }
        return;
    }

    gdx::Actor::addAction(std::make_shared<ColorAlphaTemporalAction>(
        &backgroundColor_, 0.0f, animationDuration_, gdx::Interpolation::fade));

    container_->addAction(gdx::Actions::sequence({
        gdx::Actions::parallel({
            std::make_shared<ScaleToTemporalAction>(
                0.05f, 0.05f, animationDuration_, gdx::Interpolation::fade),
            std::make_shared<ActorAlphaTemporalAction>(
                0.0f, animationDuration_, gdx::Interpolation::fade)
        }),
        gdx::Actions::run([this, alive = aliveToken_]() {
            if (!alive || !alive->load()) {
                return;
            }
            auto innerGuard = weak_from_this().lock();
            container_->remove();
            Popup::close();
            if (afterCloseCallback) {
                afterCloseCallback();
            }
        })
    }));
}

void addContextMenu(gdx::Group& group,
                    float indicatorMinSizeRelative,
                    std::function<std::shared_ptr<AnimatedMenuPopup>()> factory) {
    AnimatedMenuPopup::addContextMenu(group, indicatorMinSizeRelative, std::move(factory));
}

void addContextMenu(gdx::Group& group,
                    std::function<std::shared_ptr<AnimatedMenuPopup>()> factory) {
    AnimatedMenuPopup::addContextMenu(group, std::move(factory));
}

void adjustContextMenuIndicators(gdx::Group& group) {
    AnimatedMenuPopup::adjustContextMenuIndicators(group);
}

} // namespace unciv::ui::popups
