#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::images {

/**
 * Translate a `std::string` and make a `gdx::Button` widget from it, with control over font size,
 * font colour, an optional icon, and custom formatting.
 *
 * Mirrors `com.unciv.ui.images.IconTextButton` 1:1.
 */
class IconTextButton : public gdx::Button {
public:
    /**
     * Optional runtime callbacks decoupling `IconTextButton` from higher-layer UI types
     * (`BaseScreen.skin`, `String.toLabel`, `Fonts.getDescenderHeight`).
     * Built-in standalone defaults execute whenever hooks are unset.
     */
    struct RuntimeHooks {
        /** Mirrors `BaseScreen.skin` button style lookup (`Button(BaseScreen.skin)`). */
        std::function<gdx::Button::ButtonStyle()> getButtonStyle;

        /** Mirrors `text.toLabel(fontColor, fontSize, Align.left, hideIcons)`. */
        std::function<std::shared_ptr<gdx::Label>(const std::string& text,
                                                  const gdx::Color& fontColor,
                                                  int fontSize,
                                                  int alignment,
                                                  bool hideIcons)>
            createLabel;

        /** Mirrors `Fonts.getDescenderHeight(fontSize)`. */
        std::function<float(int fontSize)> getDescenderHeight;
    };

    /** Mirrors `Fonts.ORIGINAL_FONT_SIZE` (`100.0f`). */
    static constexpr float ORIGINAL_FONT_SIZE = 100.0f;

    /** If non-null, `Actor` instance for icon left of the label. */
    std::shared_ptr<gdx::Actor> icon;

    /** Text colour passed to `String.toLabel`. */
    gdx::Color fontColor;

    /** `Label` instance produced with content and formatting as specified in `String.toLabel`. */
    std::shared_ptr<gdx::Label> label;

    /**
     * Table cell containing `icon` if any, or empty cell (actor is null) when no icon was supplied.
     * Owned by the base `gdx::Table`; pointer remains valid for the lifetime of this button's cells.
     */
    gdx::Cell* iconCell = nullptr;

    /**
     * Table cell instance containing `label`.
     * Owned by the base `gdx::Table`; pointer remains valid for the lifetime of this button's cells.
     */
    gdx::Cell* labelCell = nullptr;

    /** Font scale applied to `label` (`fontSize / ORIGINAL_FONT_SIZE`), used by `padTopDescent`. */
    float labelFontScaleY = 1.0f;

    explicit IconTextButton(const std::string& text,
                            std::shared_ptr<gdx::Actor> iconActor = nullptr,
                            int fontSize = Constants::defaultFontSize,
                            const gdx::Color& color = gdx::Color::WHITE);

    ~IconTextButton() override = default;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

/**
 * Intended for labels in tables that also contain icons, to ensure
 * the label vertically aligns correctly to the icon, respecting the baseline of the text.
 *
 * Mirrors `Cell<Label>.padTopDescent(): Cell<Label>`.
 */
gdx::Cell& padTopDescent(gdx::Cell& cell);

/** Overload accepting an explicit `labelFontScaleY` (matching `actor.fontScaleY`). */
gdx::Cell& padTopDescent(gdx::Cell& cell, float fontScaleY);

} // namespace unciv::ui::images
