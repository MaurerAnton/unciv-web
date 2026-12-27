#include "unciv/ui/components/widgets/ShadowedLabel.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& shadowedLabelHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ShadowedLabel::RuntimeHooks& shadowedLabelHooksSlot() {
    static ShadowedLabel::RuntimeHooks hooks;
    return hooks;
}

ShadowedLabel::RuntimeHooks currentShadowedLabelHooks() {
    std::lock_guard<std::mutex> lock(shadowedLabelHooksMutex());
    return shadowedLabelHooksSlot();
}

} // namespace

void ShadowedLabel::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(shadowedLabelHooksMutex());
    shadowedLabelHooksSlot() = std::move(hooks);
}

ShadowedLabel::RuntimeHooks ShadowedLabel::getRuntimeHooks() {
    return currentShadowedLabelHooks();
}

void ShadowedLabel::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(shadowedLabelHooksMutex());
    shadowedLabelHooksSlot() = RuntimeHooks{};
}

const gdx::Color& ShadowedLabel::charcoalColor() {
    static const gdx::Color kCharcoal(0x111111FFu);
    return kCharcoal;
}

std::shared_ptr<gdx::Label> ShadowedLabel::makeLabel(const std::string& text,
                                                     const gdx::Color& fontColor,
                                                     int fontSize,
                                                     int alignment,
                                                     bool hideIcons) {
    const RuntimeHooks hooks = currentShadowedLabelHooks();
    if (hooks.createLabel) {
        if (auto lbl = hooks.createLabel(text, fontColor, fontSize, alignment, hideIcons)) {
            return lbl;
        }
    }
    gdx::Label::LabelStyle style;
    style.fontColor = fontColor;
    auto lbl = std::make_shared<gdx::Label>(models::translations::tr(text, hideIcons), style);
    lbl->setFontScale(static_cast<float>(fontSize) / 100.0f);
    lbl->setAlignment(alignment);
    return lbl;
}

ShadowedLabel::ShadowedLabel(const std::string& text,
                             int fontSize,
                             const gdx::Color& labelColor,
                             const gdx::Color& shadowColor,
                             bool hideIcons,
                             float shadowOffset) {
    setTouchable(gdx::Touchable::disabled);

    shadowLabel_ = makeLabel(text, shadowColor, fontSize, gdx::Align::bottomRight, hideIcons);
    shadowLabel_->setTouchable(gdx::Touchable::disabled);
    addActor(shadowLabel_);

    foregroundLabel_ = makeLabel(text, labelColor, fontSize, gdx::Align::topLeft, hideIcons);
    foregroundLabel_->setTouchable(gdx::Touchable::disabled);
    addActor(foregroundLabel_);

    // Ensure shadow is rendered behind foreground label (mirrors `shadow.zIndex = 0`).
    shadowLabel_->toBack();

    // Displace the shadow under the label by shadowOffset; extending our size is enough
    // due to their different Align values.
    widthWithShadow_ = foregroundLabel_->getPrefWidth() + shadowOffset;
    heightWithShadow_ = foregroundLabel_->getPrefHeight() + shadowOffset;
    setSize(widthWithShadow_, heightWithShadow_);
}

} // namespace unciv::ui::components::widgets
