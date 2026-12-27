#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"

#include <functional>
#include <limits>
#include <memory>
#include <string>

namespace unciv::ui::components::widgets {

/**
 * A Label that participates correctly in layout and can distribute wrapping points so overall
 * width is minimized without triggering additional line breaks.
 *
 * Caveat: Turn wrap on after instantiation (setWrap(true)), mirroring upstream WrappableLabel.
 *
 * Mirrors com.unciv.ui.components.widgets.WrappableLabel 1:1.
 */
class WrappableLabel : public gdx::Label {
public:
    /**
     * Optional runtime callbacks supplying the global Unciv bitmap font and skin label style
     * when BaseScreen / Fonts are initialized.
     */
    struct RuntimeHooks {
        /** Returns the global BitmapFont (mirrors Fonts.font). */
        std::function<std::shared_ptr<gdx::BitmapFont>()> getGlobalFont;

        /** Returns the default LabelStyle from BaseScreen.skin. */
        std::function<gdx::Label::LabelStyle()> getDefaultLabelStyle;
    };

    static constexpr float ORIGINAL_FONT_SIZE = 100.0f;

    WrappableLabel(const std::string& text,
                   float expectedWidth,
                   const gdx::Color& fontColor = gdx::Color::WHITE,
                   int fontSize = unciv::Constants::defaultFontSize,
                   bool hideIcons = false);

    ~WrappableLabel() override = default;

    /** Enables or disables wrapping, capturing the unwrapped preferred width before enabling. */
    void setWrap(bool wrap);
    bool isWrap() const noexcept { return wrapState_; }

    float getMinWidth() const override;
    float getPrefWidth() const override;
    virtual float getMaxWidth() const;

    /**
     * If the label can wrap and needs to, determines the minimum width that will still wrap
     * to the least number of lines possible. Sets and returns that width.
     */
    float optimizePrefWidth();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    float getMeasuredWidth() const;

    float expectedWidth_ = std::numeric_limits<float>::max();
    int fontSize_ = unciv::Constants::defaultFontSize;
    float measuredWidth_ = 0.0f;
    float optimizedWidth_ = std::numeric_limits<float>::max();
    bool wrapState_ = false;
};

} // namespace unciv::ui::components::widgets
