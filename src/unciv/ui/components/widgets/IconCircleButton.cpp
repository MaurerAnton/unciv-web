#include "unciv/ui/components/widgets/IconCircleButton.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& iconCircleButtonHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

IconCircleButton::RuntimeHooks& iconCircleButtonHooksSlot() {
    static IconCircleButton::RuntimeHooks hooks;
    return hooks;
}

IconCircleButton::RuntimeHooks currentIconCircleButtonHooks() {
    std::lock_guard<std::mutex> lock(iconCircleButtonHooksMutex());
    return iconCircleButtonHooksSlot();
}

} // namespace

ImageButton::ImageButton(ImageButtonStyle style)
    : gdx::Button(style),
      imageStyle_(std::move(style)),
      image_(std::make_shared<gdx::Image>(imageStyle_.imageUp)),
      hoverTracker_(std::make_shared<gdx::ClickListener>()) {
    image_->setScaling(gdx::Scaling::fit);
    add(image_);
    addListener(hoverTracker_);
}

void ImageButton::setImageButtonStyle(ImageButtonStyle style) {
    imageStyle_ = std::move(style);
    style_ = imageStyle_;
    if (image_) {
        image_->setDrawable(getImageDrawable());
    }
    invalidateHierarchy();
}

std::shared_ptr<gdx::Drawable> ImageButton::getImageDrawable() const {
    if (isDisabled() && imageStyle_.imageDisabled) {
        return imageStyle_.imageDisabled;
    }
    if (hoverTracker_ && hoverTracker_->isPressed() && imageStyle_.imageDown) {
        return imageStyle_.imageDown;
    }
    if (isChecked() && imageStyle_.imageChecked) {
        return imageStyle_.imageChecked;
    }
    if (hoverTracker_ && hoverTracker_->isOver() && imageStyle_.imageOver) {
        return imageStyle_.imageOver;
    }
    return imageStyle_.imageUp;
}

void ImageButton::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    if (image_) {
        image_->setDrawable(getImageDrawable());
    }
    gdx::Button::draw(batch, parentAlpha);
}

void IconCircleButton::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(iconCircleButtonHooksMutex());
    iconCircleButtonHooksSlot() = std::move(hooks);
}

IconCircleButton::RuntimeHooks IconCircleButton::getRuntimeHooks() {
    return currentIconCircleButtonHooks();
}

void IconCircleButton::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(iconCircleButtonHooksMutex());
    iconCircleButtonHooksSlot() = RuntimeHooks{};
}

std::shared_ptr<ImageButton> IconCircleButton::getButton(const std::string& texturePath,
                                                         float iconSize,
                                                         const gdx::Color& overColor,
                                                         const gdx::Color& disabledColor) {
    const RuntimeHooks hooks = currentIconCircleButtonHooks();
    std::shared_ptr<gdx::TextureRegionDrawable> image;
    if (hooks.getDrawable) {
        image = hooks.getDrawable(texturePath);
    }
    if (!image) {
        auto tex = std::make_shared<gdx::Texture>(
            static_cast<int>(iconSize > 0.0f ? iconSize : 1.0f),
            static_cast<int>(iconSize > 0.0f ? iconSize : 1.0f),
            texturePath);
        image = std::make_shared<gdx::TextureRegionDrawable>(gdx::TextureRegion(std::move(tex)));
    }

    ImageButton::ImageButtonStyle style;
    style.imageUp = image;
    style.imageOver = image->tint(overColor);
    style.disabled = image->tint(disabledColor);

    auto button = std::make_shared<ImageButton>(std::move(style));
    button->setSize(iconSize, iconSize);
    return button;
}

IconCircleButton::IconCircleButton(const std::string& texturePath,
                                   float iconSize,
                                   float circleSize,
                                   const gdx::Color& circleColor,
                                   const gdx::Color& overColor,
                                   const gdx::Color& disabledColor)
    : IconCircleGroup<ImageButton>(circleSize,
                                   getButton(texturePath, iconSize, overColor, disabledColor),
                                   false,
                                   circleColor) {}

bool IconCircleButton::isDisabled() const {
    return actor ? actor->isDisabled() : false;
}

void IconCircleButton::setDisabled(bool value) {
    if (actor) {
        actor->setDisabled(value);
    }
    if (circle) {
        circle->getColor().a = value ? 0.5f : 1.0f;
    }
    saveOrRestoreTooltipListener(value);
}

void IconCircleButton::saveOrRestoreTooltipListener(bool disable) {
    const RuntimeHooks hooks = currentIconCircleButtonHooks();
    std::shared_ptr<gdx::EventListener> listener;
    if (hooks.isTooltipListener) {
        for (const auto& candidate : getListeners()) {
            if (candidate && hooks.isTooltipListener(candidate.get())) {
                listener = candidate;
                break;
            }
        }
    } else if (savedTooltip_) {
        for (const auto& candidate : getListeners()) {
            if (candidate == savedTooltip_) {
                listener = candidate;
                break;
            }
        }
    }

    if (disable && listener != nullptr) {
        savedTooltip_ = listener;
        removeListener(listener);
    } else if (!disable && listener == nullptr && savedTooltip_ != nullptr) {
        addListener(savedTooltip_);
    }
}

std::shared_ptr<IconCircleButton> IconCircleButton::getCloseButton(
    std::function<void()> action,
    float size,
    std::optional<float> iconSize,
    std::optional<gdx::Color> circleColor,
    const gdx::Color& overColor) {
    const float resolvedIconSize = iconSize.value_or(size - 20.0f);
    gdx::Color resolvedCircleColor;
    if (circleColor.has_value()) {
        resolvedCircleColor = *circleColor;
    } else {
        const RuntimeHooks hooks = currentIconCircleButtonHooks();
        if (hooks.getSkinStrings && hooks.getSkinStrings() != nullptr) {
            resolvedCircleColor = hooks.getSkinStrings()->skinConfig.baseColor;
        } else {
            static const models::skins::SkinStrings fallbackSkinStrings;
            resolvedCircleColor = fallbackSkinStrings.skinConfig.baseColor;
        }
    }
    return getCloseButton(
        size, resolvedIconSize, resolvedCircleColor, overColor, std::move(action));
}

std::shared_ptr<IconCircleButton> IconCircleButton::getCloseButton(
    float size,
    float iconSize,
    const gdx::Color& circleColor,
    const gdx::Color& overColor,
    std::function<void()> action) {
    auto closeButton = std::make_shared<IconCircleButton>(
        "OtherIcons/Close", iconSize, size, circleColor, overColor);
    const RuntimeHooks hooks = currentIconCircleButtonHooks();
    if (hooks.bindOnActivation) {
        hooks.bindOnActivation(*closeButton, std::move(action));
    } else if (action) {
        closeButton->addListener(std::make_shared<gdx::ClickListener>(std::move(action)));
    }
    if (hooks.bindBackKeyShortcut) {
        hooks.bindBackKeyShortcut(*closeButton);
    }
    return closeButton;
}

} // namespace unciv::ui::components::widgets
