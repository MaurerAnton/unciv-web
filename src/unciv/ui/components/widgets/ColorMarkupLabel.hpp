#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace unciv::ui::components::widgets {

/**
 * A `gdx::Label` subclass supporting LibGDX Color Markup Language (`[RED]text[]`, `[#RRGGBB]text[]`),
 * translating guillemets (`\xC2\xAB...\xC2\xBB`) into `[...]` after Unciv translation so markup
 * markers survive translation processing, and optionally coloring symbols and normal text
 * independently.
 *
 * Mirrors `com.unciv.ui.components.widgets.ColorMarkupLabel` 1:1.
 */
class ColorMarkupLabel : public gdx::Label {
public:
    /**
     * Runtime hooks decoupling `ColorMarkupLabel` from higher-layer `Fonts`, `FontRulesetIcons`,
     * and `BaseScreen::skin`. Complete built-in fallbacks exist for all standard LibGDX colors
     * and all built-in `Fonts` / `MayaCalendar` symbol codepoints.
     */
    struct RuntimeHooks {
        /** Mirrors `Fonts.font`. */
        std::function<std::shared_ptr<gdx::BitmapFont>()> getDefaultFont;

        /** Mirrors `BaseScreen.skin.get(Label.LabelStyle::class.java)`. */
        std::function<gdx::Label::LabelStyle()> getDefaultLabelStyle;

        /** Mirrors `char in Fonts.allSymbols`. */
        std::function<bool(char32_t codepoint)> isFontSymbol;

        /** Mirrors `char in FontRulesetIcons.charToRulesetImageActor`. */
        std::function<bool(char32_t codepoint)> isRulesetIconChar;

        /** Optional lookup into LibGDX `Colors.getColors()` for custom named colors. */
        std::function<std::optional<std::string>(const gdx::Color& color)> findNamedColor;
    };

    /**
     * Tag struct selecting the non-translating constructor mirroring Kotlin's private
     * `constructor(fontSize: Int, text: String)`.
     */
    struct RawMarkupTag {};

    /**
     * A Label allowing Gdx markup, auto-translated.
     *
     * Since Gdx markup markers are interpreted and removed by translation, use guillemets
     * (U+00AB / U+00BB) instead.
     *
     * @param text         Source text to translate and convert markup for.
     * @param fontSize     Requested font size in logical units.
     * @param defaultColor The color text starts with - converted to markup, not actor tint.
     * @param hideIcons    Passed to translation to prevent auto-insertion of gameplay symbols.
     */
    explicit ColorMarkupLabel(const std::string& text,
                              int fontSize = Constants::defaultFontSize,
                              const gdx::Color& defaultColor = gdx::Color::WHITE,
                              bool hideIcons = false);

    /**
     * A Label automatically applying Gdx markup colors to symbols and rest of text separately
     * after translating `text`.
     */
    ColorMarkupLabel(const std::string& text,
                     const gdx::Color& textColor,
                     const gdx::Color& symbolColor = gdx::Color::WHITE,
                     int fontSize = Constants::defaultFontSize);

    /** Non-translating constructor mirroring `private constructor(fontSize: Int, text: String)`. */
    ColorMarkupLabel(RawMarkupTag, int fontSize, const std::string& rawMarkupText);

    ~ColorMarkupLabel() override = default;

    /** Enables markup while running layout, restoring `font->getData().markupEnabled` afterwards. */
    void layout() override;

    /** Enables markup while computing preferred size into `layout`. */
    virtual void computePrefSize(gdx::GlyphLayout* layout);

    /**
     * Returns preferred width including background metrics even when `wrap` is enabled
     * (avoiding LibGDX's wrapped-label 0-width quirk).
     */
    float getPrefWidth() const override;

    /** Returns the minimum width (`48f`). */
    float getMinWidth() const override { return 48.0f; }

    /** Returns `unwrappedPrefWidth` (0 if wrap was never turned on, matching super). */
    virtual float getMaxWidth() const { return unwrappedPrefWidth_; }

    /** Records unwrapped preferred width before turning wrap on, then delegates to `Label::setWrap`. */
    void setWrap(bool wrap);
    bool isWrap() const noexcept { return wrapEnabled_; }

    /** Converts a `gdx::Color` to a LibGDX markup name or `#RRGGBB` / `#RRGGBBAA` hex string. */
    static std::string colorToMarkup(const gdx::Color& color);

    /**
     * Translates `text` and separates font symbols / ruleset icons from ordinary text with
     * Gdx color markup tags `[textColor]...[]` and `[symbolColor]...[]`.
     */
    static std::string prepareText(const std::string& text,
                                   const gdx::Color& textColor,
                                   const gdx::Color& symbolColor);

    /** Translates `text`, wraps in `defaultColor` markup if non-white, and maps guillemets to `[` / `]`. */
    static std::string mapMarkup(const std::string& text,
                                 const gdx::Color& defaultColor,
                                 bool hideIcons);

    /** Returns true if `codepoint` belongs to `Fonts.allSymbols` or `FontRulesetIcons`. */
    static bool isSymbolCodepoint(char32_t codepoint);

    /** Strips Gdx color markup tags (`[...]`, with `[[` escaped) for accurate width measurement. */
    static std::string stripMarkup(std::string_view text);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static constexpr float kOriginalFontSize = 100.0f;

    static gdx::Label::LabelStyle buildInitialStyle(int fontSize);
    static std::optional<std::string> lookupStandardColorName(const gdx::Color& color);
    float measureMarkupAwareWidth() const;

    /** Only if wrap was turned on, this is the prefWidth before. Used for getMaxWidth. */
    float unwrappedPrefWidth_ = 0.0f;
    bool wrapEnabled_ = false;
    float fontScaleCache_ = 1.0f;
    mutable float cachedPrefWidth_ = 0.0f;
    mutable bool prefSizeComputed_ = false;
};

} // namespace unciv::ui::components::widgets
