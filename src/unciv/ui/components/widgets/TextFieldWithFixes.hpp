#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::components::widgets {

/**
 * TextField subclass with Unciv fixes over standard LibGDX `TextField`:
 * - Disables color markup while laying out and drawing text so `[]` display literally
 * - Suppresses Tab focus navigation (`next()`) when Tab is bound in `keyShortcuts`
 * - Manages on-screen keyboard visibility on focus gain/loss and disable toggles (with password hint)
 * - Fixes the password mask character to Unicode bullet U+2022 (`\xE2\x80\xA2`)
 * - Provides a cloning constructor and `copyTextAndSelection` helper
 *
 * Mirrors `com.unciv.ui.components.widgets.TextFieldWithFixes` 1:1.
 */
class TextFieldWithFixes : public gdx::TextField {
public:
    /** Style descriptor mirroring LibGDX `TextField.TextFieldStyle`. */
    struct TextFieldStyle {
        std::shared_ptr<gdx::BitmapFont> font = std::make_shared<gdx::BitmapFont>(18.0f);
        gdx::Color fontColor = gdx::Color::WHITE;
        gdx::Color focusedFontColor = gdx::Color::WHITE;
        gdx::Color disabledFontColor = gdx::Color::GRAY;
        std::shared_ptr<gdx::Drawable> background;
        std::shared_ptr<gdx::Drawable> focusedBackground;
        std::shared_ptr<gdx::Drawable> disabledBackground;
        std::shared_ptr<gdx::Drawable> cursor;
        std::shared_ptr<gdx::Drawable> selection;
        std::shared_ptr<gdx::BitmapFont> messageFont;
        gdx::Color messageFontColor = gdx::Color::GRAY;
    };

    /** Mirrors LibGDX `Input.OnscreenKeyboardType`. */
    enum class OnscreenKeyboardType {
        Default,
        NumberPad,
        PhonePad,
        Email,
        Password,
        URI
    };

    /** Mirrors LibGDX `TextField.OnscreenKeyboard`. */
    class OnscreenKeyboard {
    public:
        virtual ~OnscreenKeyboard() = default;
        virtual void show(TextFieldWithFixes& textField) = 0;
        virtual void close() = 0;
    };

    /** Filter predicate mirroring LibGDX `TextField.TextFieldFilter`. */
    using TextFieldFilter = std::function<bool(const TextFieldWithFixes&, char)>;

    /** Optional hooks connecting `TextFieldWithFixes` to `keyShortcuts` and platform keyboard APIs. */
    struct RuntimeHooks {
        /** Mirrors `KeyCharAndCode.TAB in actor.keyShortcuts`. */
        std::function<bool(const gdx::Actor& actor)> hasTabShortcut;
        /** Mirrors `Gdx.input.setOnscreenKeyboardVisible(visible, type)`. */
        std::function<void(bool visible, OnscreenKeyboardType type)> setOnscreenKeyboardVisible;
    };

    TextFieldWithFixes(std::string text, const gdx::Skin& skin);
    TextFieldWithFixes(const TextFieldWithFixes& other);
    ~TextFieldWithFixes() override = default;

    /** Returns the next focusable TextField on Tab navigation, or nullptr if Tab is handled by shortcuts. */
    virtual gdx::TextField* next(bool up);

    /** Sets disabled state, closing/showing the on-screen keyboard accordingly. */
    void setDisabled(bool disabled);

    /** Virtual `setText` wrapper allowing subclasses such as `UncivTextField::Numeric` to override. */
    virtual void setText(std::string text);

    void layout() override;

    /** Draws text with `font.data.markupEnabled` temporarily forced off. */
    virtual void drawText(gdx::SpriteBatch& batch,
                          gdx::BitmapFont& font,
                          float x,
                          float y);

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    /** Copies text, selection state, cursor position, and selection start from `other`. */
    void copyTextAndSelection(const TextFieldWithFixes& other);

    // Extended LibGDX TextField properties tracked cleanly on this subclass.
    const TextFieldStyle& getStyle() const noexcept { return style_; }
    TextFieldStyle& getStyle() noexcept { return style_; }
    void setStyle(TextFieldStyle style) { style_ = std::move(style); }

    bool isPasswordMode() const noexcept { return isPasswordMode_; }
    void setPasswordMode(bool passwordMode);

    char32_t getPasswordCharacter() const noexcept { return passwordCharacter_; }
    void setPasswordCharacter(char32_t ch) noexcept { passwordCharacter_ = ch; }

    int getMaxLength() const noexcept { return maxLength_; }
    void setMaxLength(int maxLen);

    const TextFieldFilter& getTextFieldFilter() const noexcept { return textFieldFilter_; }
    void setTextFieldFilter(TextFieldFilter filter) { textFieldFilter_ = std::move(filter); }

    bool getHasSelection() const noexcept { return hasSelection_; }
    void setHasSelection(bool hasSel) noexcept { hasSelection_ = hasSel; }

    int getCursorPosition() const noexcept { return cursor_; }
    void setCursorPosition(int pos) noexcept { cursor_ = pos; }

    int getSelectionStart() const noexcept { return selectionStart_; }
    void setSelectionStart(int start) noexcept { selectionStart_ = start; }

    int getAlignment() const noexcept { return alignment_; }
    void setAlignment(int align) noexcept { alignment_ = align; }

    void selectAll();

    const std::shared_ptr<OnscreenKeyboard>& getOnscreenKeyboard() const noexcept {
        return onscreenKeyboard_;
    }
    void setOnscreenKeyboard(std::shared_ptr<OnscreenKeyboard> keyboard) {
        onscreenKeyboard_ = std::move(keyboard);
    }

    /** Applies the current `textFieldFilter_` when inserting a typed character. */
    bool acceptCharacter(char ch) const;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    TextFieldWithFixes(std::string text, TextFieldStyle style);

private:
    class DefaultOnscreenKeyboard;
    class KeyboardFocusListener;

    static TextFieldStyle styleFromSkin(const gdx::Skin& skin);

    TextFieldStyle style_;
    std::shared_ptr<OnscreenKeyboard> onscreenKeyboard_;
    TextFieldFilter textFieldFilter_;
    bool hasSelection_ = false;
    int cursor_ = 0;
    int selectionStart_ = 0;
    int alignment_ = gdx::Align::left;
    bool isPasswordMode_ = false;
    int maxLength_ = 0;
    char32_t passwordCharacter_ = U'\u2022';
};

} // namespace unciv::ui::components::widgets
