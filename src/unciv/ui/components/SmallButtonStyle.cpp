#include "unciv/ui/components/SmallButtonStyle.hpp"

#include "unciv/ui/images/ImageGetter.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::components {

namespace {

std::mutex& smallButtonHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

SmallButtonStyle::RuntimeHooks& smallButtonHooksSlot() {
    static SmallButtonStyle::RuntimeHooks hooks;
    return hooks;
}

} // namespace

std::shared_ptr<gdx::NinePatchDrawable> SmallButtonStyle::reduce(
    const std::shared_ptr<gdx::NinePatchDrawable>& drawable) {
    std::shared_ptr<gdx::NinePatchDrawable> reduced =
        drawable ? std::make_shared<gdx::NinePatchDrawable>(*drawable)
                 : std::make_shared<gdx::NinePatchDrawable>();
    reduced->setTopHeight(10.0f);
    reduced->setBottomHeight(10.0f);
    reduced->setMinHeight(20.0f);
    return reduced;
}

gdx::TextButton::TextButtonStyle SmallButtonStyle::resolveBaseStyle(const RuntimeHooks& hooks) {
    if (hooks.getDefaultTextButtonStyle) {
        return hooks.getDefaultTextButtonStyle();
    }
    gdx::TextButton::TextButtonStyle baseStyle;
    if (hooks.getBaseSkin) {
        if (const gdx::Skin* skin = hooks.getBaseSkin(); skin != nullptr && skin->defaultFont) {
            baseStyle.font = skin->defaultFont;
        }
    }
    return baseStyle;
}

SmallButtonStyle::SmallButtonStyle()
    : gdx::TextButton::TextButtonStyle(resolveBaseStyle(getRuntimeHooks())) {
    const RuntimeHooks hooks = getRuntimeHooks();
    const gdx::Skin* skin = hooks.getBaseSkin ? hooks.getBaseSkin() : nullptr;
    if (hooks.getBaseSkinStrings) {
        if (const models::skins::SkinStrings* ss = hooks.getBaseSkinStrings(); ss != nullptr) {
            initializeFrom(skin, *ss, hooks);
            return;
        }
    }
    const models::skins::SkinStrings fallbackSkinStrings;
    initializeFrom(skin, fallbackSkinStrings, hooks);
}

SmallButtonStyle::SmallButtonStyle(const gdx::Skin& skin,
                                   const models::skins::SkinStrings& skinStrings)
    : gdx::TextButton::TextButtonStyle(resolveBaseStyle(getRuntimeHooks())) {
    if (skin.defaultFont) {
        font = skin.defaultFont;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    initializeFrom(&skin, skinStrings, hooks);
}

void SmallButtonStyle::initializeFrom(const gdx::Skin* skin,
                                      const models::skins::SkinStrings& skinStrings,
                                      const RuntimeHooks& hooks) {
    const gdx::Color upColor = skin ? skin->getColor("color") : gdx::Color::WHITE;
    const gdx::Color downColor = skin ? skin->getColor("pressed") : gdx::Color::GRAY;
    const gdx::Color overColor = skin ? skin->getColor("highlight") : gdx::Color::LIGHT_GRAY;
    const gdx::Color disabledColor = skin ? skin->getColor("disabled") : gdx::Color::DARK_GRAY;

    const std::string defaultShapeName(models::skins::SkinStrings::roundedEdgeRectangleMidShape);
    const std::shared_ptr<gdx::NinePatchDrawable> skinned =
        skinStrings.getUiBackground("AnimatedMenu/Button", defaultShapeName);
    const std::shared_ptr<gdx::NinePatchDrawable> defaultPatch =
        hooks.getDefaultNinePatch ? hooks.getDefaultNinePatch(defaultShapeName)
                                  : images::ImageGetter::getNinePatch(defaultShapeName);

    std::shared_ptr<gdx::NinePatchDrawable> shape;
    if (skinned && defaultPatch && skinned.get() == defaultPatch.get()) {
        shape = reduce(defaultPatch);
    } else if (skinned) {
        shape = skinned;
    } else {
        shape = reduce(defaultPatch);
    }

    up = shape->tint(upColor);
    down = shape->tint(downColor);
    over = shape->tint(overColor);
    disabled = shape->tint(disabledColor);
    disabledFontColor = gdx::Color::GRAY;
}

void SmallButtonStyle::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(smallButtonHooksMutex());
    smallButtonHooksSlot() = std::move(hooks);
}

SmallButtonStyle::RuntimeHooks SmallButtonStyle::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(smallButtonHooksMutex());
    return smallButtonHooksSlot();
}

void SmallButtonStyle::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(smallButtonHooksMutex());
    smallButtonHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::components
