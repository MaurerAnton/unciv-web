#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::components::widgets {

/**
 * A widget containing two `gdx::Label`s superimposed with an offset to create a shadow effect.
 *
 * Reported `prefWidth`, `prefHeight`, `minWidth`, and `minHeight` are always those of the
 * Label plus `shadowOffset`.
 * If not sized by a parent Layout hierarchy, this starts pre-packed at its preferred size.
 *
 * Mirrors `com.unciv.ui.components.widgets.ShadowedLabel` 1:1.
 */
class ShadowedLabel : public gdx::Stack {
public:
    /**
     * Runtime hook decoupling `ShadowedLabel` from `Scene2dExtensions::toLabel`.
     */
    struct RuntimeHooks {
        /** Mirrors `text.toLabel(fontColor, fontSize, alignment, hideIcons)`. */
        std::function<std::shared_ptr<gdx::Label>(const std::string& text,
                                                  const gdx::Color& fontColor,
                                                  int fontSize,
                                                  int alignment,
                                                  bool hideIcons)>
            createLabel;
    };

    /** Mirrors `ImageGetter.CHARCOAL` (`Color(0x111111FF)`). */
    static const gdx::Color& charcoalColor();

    explicit ShadowedLabel(const std::string& text,
                           int fontSize = Constants::defaultFontSize,
                           const gdx::Color& labelColor = gdx::Color::WHITE,
                           const gdx::Color& shadowColor = charcoalColor(),
                           bool hideIcons = true,
                           float shadowOffset = 1.0f);

    ~ShadowedLabel() override = default;

    float getPrefWidth() const override { return widthWithShadow_; }
    float getPrefHeight() const override { return heightWithShadow_; }
    float getMinWidth() const override { return widthWithShadow_; }
    float getMinHeight() const override { return heightWithShadow_; }

    const std::shared_ptr<gdx::Label>& getShadowLabel() const noexcept { return shadowLabel_; }
    const std::shared_ptr<gdx::Label>& getForegroundLabel() const noexcept { return foregroundLabel_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static std::shared_ptr<gdx::Label> makeLabel(const std::string& text,
                                                 const gdx::Color& fontColor,
                                                 int fontSize,
                                                 int alignment,
                                                 bool hideIcons);

    float widthWithShadow_ = 0.0f;
    float heightWithShadow_ = 0.0f;
    std::shared_ptr<gdx::Label> shadowLabel_;
    std::shared_ptr<gdx::Label> foregroundLabel_;
};

} // namespace unciv::ui::components::widgets
