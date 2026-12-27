#include "unciv/ui/images/IconTextButton.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <cmath>
#include <mutex>
#include <utility>

namespace unciv::ui::images {

namespace {

std::mutex& iconTextButtonHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

IconTextButton::RuntimeHooks& iconTextButtonHooksSlot() {
    static IconTextButton::RuntimeHooks hooks;
    return hooks;
}

IconTextButton::RuntimeHooks currentIconTextButtonHooks() {
    std::lock_guard<std::mutex> lock(iconTextButtonHooksMutex());
    return iconTextButtonHooksSlot();
}

gdx::Button::ButtonStyle resolveButtonStyle(const IconTextButton::RuntimeHooks& hooks) {
    if (hooks.getButtonStyle) {
        return hooks.getButtonStyle();
    }
    return gdx::Button::ButtonStyle{};
}

std::shared_ptr<gdx::Label> createLabelWithFallback(const IconTextButton::RuntimeHooks& hooks,
                                                    const std::string& text,
                                                    const gdx::Color& fontColor,
                                                    int fontSize,
                                                    int alignment,
                                                    bool hideIcons) {
    if (hooks.createLabel) {
        auto custom = hooks.createLabel(text, fontColor, fontSize, alignment, hideIcons);
        if (custom != nullptr) {
            return custom;
        }
    }
    gdx::Label::LabelStyle style;
    style.font = std::make_shared<gdx::BitmapFont>(IconTextButton::ORIGINAL_FONT_SIZE);
    style.fontColor = fontColor;
    const std::string translated = models::translations::tr(text, hideIcons);
    auto lbl = std::make_shared<gdx::Label>(translated, std::move(style));
    lbl->setFontScale(static_cast<float>(fontSize) / IconTextButton::ORIGINAL_FONT_SIZE);
    lbl->setAlignment(alignment);
    return lbl;
}

// Mirrors `Fonts.getDescenderHeight(fontSize)`:
// `(metrics.descent / metrics.height) * fontSize + 2.25f`.
float computeDescenderHeight(int fontSize) {
    const IconTextButton::RuntimeHooks hooks = currentIconTextButtonHooks();
    if (hooks.getDescenderHeight) {
        return hooks.getDescenderHeight(fontSize);
    }
    // Fallback using gdx::BitmapFont default metrics ratio when platform FontImplementation
    // is not yet attached.
    gdx::BitmapFont defaultFont(IconTextButton::ORIGINAL_FONT_SIZE);
    const auto& data = defaultFont.getData();
    const float height = data.lineHeight > 0.0f ? data.lineHeight : IconTextButton::ORIGINAL_FONT_SIZE;
    const float descent = std::fabs(data.descent);
    const float ratio = descent / height;
    return ratio * static_cast<float>(fontSize) + 2.25f;
}

float inferLabelFontScaleY(const gdx::Cell& cell) {
    const auto lbl = std::dynamic_pointer_cast<gdx::Label>(cell.actor);
    if (lbl == nullptr) {
        return 1.0f;
    }
    const auto& font = lbl->getStyle().font;
    if (font == nullptr) {
        return 1.0f;
    }
    const float unscaledHeight = font->measureTextHeight(lbl->getText(), 0.0f);
    if (unscaledHeight <= 0.0f) {
        return 1.0f;
    }
    const float scaledHeight = lbl->getPrefHeight();
    return scaledHeight / unscaledHeight;
}

} // namespace

IconTextButton::IconTextButton(const std::string& text,
                               std::shared_ptr<gdx::Actor> iconActor,
                               int fontSize,
                               const gdx::Color& color)
    : gdx::Button(resolveButtonStyle(currentIconTextButtonHooks())),
      icon(std::move(iconActor)),
      fontColor(color),
      labelFontScaleY(static_cast<float>(fontSize) / ORIGINAL_FONT_SIZE) {
    const RuntimeHooks hooks = currentIconTextButtonHooks();
    // hideIcons = true since by definition we already have an icon.
    label = createLabelWithFallback(hooks, text, fontColor, fontSize, gdx::Align::left, true);

    if (icon != nullptr) {
        const float size = static_cast<float>(fontSize);
        icon->setSize(size, size);
        icon->setOrigin(gdx::Align::center);
        iconCell = &add(icon).size(size).padRight(size / 3.0f);
    } else {
        // An explicit empty actor disambiguates `Table::add(shared_ptr<Actor>)` from
        // `Table::add(const std::string&)` (both accept `nullptr`).
        iconCell = &add(std::shared_ptr<gdx::Actor>{})
                        .padRight(static_cast<float>(fontSize) / 2.0f);
    }

    labelCell = &add(label);

    pad(10.0f);
    // Aligned with icon.
    padTopDescent(*labelCell, labelFontScaleY);
}

void IconTextButton::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(iconTextButtonHooksMutex());
    iconTextButtonHooksSlot() = std::move(hooks);
}

IconTextButton::RuntimeHooks IconTextButton::getRuntimeHooks() {
    return currentIconTextButtonHooks();
}

void IconTextButton::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(iconTextButtonHooksMutex());
    iconTextButtonHooksSlot() = RuntimeHooks{};
}

gdx::Cell& padTopDescent(gdx::Cell& cell) {
    return padTopDescent(cell, inferLabelFontScaleY(cell));
}

gdx::Cell& padTopDescent(gdx::Cell& cell, float fontScaleY) {
    const float descender =
        computeDescenderHeight(static_cast<int>(IconTextButton::ORIGINAL_FONT_SIZE));
    return cell.padTop(descender * fontScaleY);
}

} // namespace unciv::ui::images
