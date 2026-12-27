#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Input.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/skins/SkinStrings.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::components::widgets {

/**
 * Lightweight Scene2D `ImageTextButton` mirroring `com.badlogic.gdx.scenes.scene2d.ui.ImageTextButton`,
 * which is not separately defined in `src/gdx/Scene2D.hpp`.
 */
class ImageTextButton : public gdx::Button {
public:
    struct ImageTextButtonStyle : public gdx::TextButton::TextButtonStyle {
        std::shared_ptr<gdx::Drawable> imageUp;
        std::shared_ptr<gdx::Drawable> imageDown;
        std::shared_ptr<gdx::Drawable> imageOver;
        std::shared_ptr<gdx::Drawable> imageChecked;
        std::shared_ptr<gdx::Drawable> imageDisabled;

        ImageTextButtonStyle() = default;
        ImageTextButtonStyle(const ImageTextButtonStyle&) = default;
        ImageTextButtonStyle& operator=(const ImageTextButtonStyle&) = default;
        ImageTextButtonStyle(ImageTextButtonStyle&&) noexcept = default;
        ImageTextButtonStyle& operator=(ImageTextButtonStyle&&) noexcept = default;
    };

    ImageTextButton(const std::string& text, ImageTextButtonStyle style);
    ~ImageTextButton() override = default;

    const ImageTextButtonStyle& getStyle() const noexcept { return itbStyle_; }
    ImageTextButtonStyle& getStyle() noexcept { return itbStyle_; }
    void setStyle(ImageTextButtonStyle style);

    std::shared_ptr<gdx::Image> getImage() const noexcept { return image_; }
    std::shared_ptr<gdx::Label> getLabel() const noexcept { return label_; }
    gdx::Cell& getImageCell() { return *imageCell_; }
    gdx::Cell& getLabelCell() { return *labelCell_; }

    void setText(const std::string& text) {
        if (label_) {
            label_->setText(text);
        }
    }
    const std::string& getText() const { return label_->getText(); }

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

protected:
    std::shared_ptr<gdx::Drawable> getImageDrawable() const;

private:
    ImageTextButtonStyle itbStyle_;
    std::shared_ptr<gdx::Image> image_;
    std::shared_ptr<gdx::Label> label_;
    gdx::Cell* imageCell_ = nullptr;
    gdx::Cell* labelCell_ = nullptr;
    std::shared_ptr<gdx::ClickListener> hoverTracker_;
};

/**
 * An `ImageTextButton` that captures keyboard keys.
 *
 * Its Label reflects the pressed key and is grayed when `current` equals `defaultKey`, or red
 * when `markConflict` is true. Double-clicking the keyboard icon resets `current` to `defaultKey`.
 *
 * Mirrors `com.unciv.ui.components.widgets.KeyCapturingButton` 1:1.
 */
class KeyCapturingButton : public ImageTextButton {
public:
    /**
     * Self-contained key representation mirroring `com.unciv.ui.components.input.KeyCharAndCode`
     * (translated in a separate batch). Holds both `ch` (ASCII/control char or `\0`) and `code`
     * (`gdx::Input::Keys::*` or `0`), with exact `ctrlFromCode`, `toString`, and constants.
     */
    struct KeyCharAndCode {
        char ch = '\0';
        int code = gdx::Input::Keys::UNKNOWN;

        constexpr KeyCharAndCode() = default;
        constexpr KeyCharAndCode(char character, int keyCode) : ch(character), code(keyCode) {}
        explicit constexpr KeyCharAndCode(int keyCode) : ch('\0'), code(keyCode) {}
        explicit KeyCharAndCode(char character);

        static KeyCharAndCode UNKNOWN() { return KeyCharAndCode('\0', gdx::Input::Keys::UNKNOWN); }
        static KeyCharAndCode BACK() { return KeyCharAndCode('\0', gdx::Input::Keys::BACK); }
        static KeyCharAndCode ESC() { return KeyCharAndCode('\0', gdx::Input::Keys::ESCAPE); }
        static KeyCharAndCode ctrl(char letter);
        static KeyCharAndCode ctrlFromCode(int keyCode);
        static std::string keyCodeToString(int keyCode);

        std::string toString() const;

        bool operator==(const KeyCharAndCode& other) const noexcept {
            return ch == other.ch && code == other.code;
        }
        bool operator!=(const KeyCharAndCode& other) const noexcept { return !(*this == other); }
    };

    /**
     * Runtime hooks decoupling `KeyCapturingButton` from `Fonts`, `ImageGetter`, `BaseScreen`,
     * and `UncivTooltip`. Built-in native fallbacks work standalone.
     */
    struct RuntimeHooks {
        /** Mirrors `Fonts.font`. */
        std::function<std::shared_ptr<gdx::BitmapFont>()> getDefaultFont;

        /** Mirrors `ImageGetter.getDrawable(imageName)`. */
        std::function<std::shared_ptr<gdx::TextureRegionDrawable>(const std::string& imageName)>
            getDrawable;

        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Mirrors `actor.addTooltip(text, size, targetAlign = targetAlign)`. */
        std::function<void(gdx::Actor& actor, const std::string& text, float size, int targetAlign)>
            addTooltip;

        /** Optional override for `GdxKeyCodeFixes.toString(keyCode)`. */
        std::function<std::string(int keyCode)> formatKeyCode;
    };

    /**
     * A subclass of `ImageTextButtonStyle` that allows setting the image parts (`imageUp` and
     * `imageOver`) via `ImageGetter` and background via `BaseScreen.skinStrings`.
     */
    class KeyCapturingButtonStyle : public ImageTextButtonStyle {
    public:
        float imageSize = 24.0f;

        explicit KeyCapturingButtonStyle(float imageSizeValue = 24.0f,
                                         const std::string& imageName = "OtherIcons/Keyboard",
                                         const gdx::Color& imageUpTint = gdx::Color::CLEAR,
                                         const gdx::Color& imageOverTint = gdx::Color::LIME,
                                         float minWidth = 150.0f,
                                         float minHeight = -1.0f);
    };

    explicit KeyCapturingButton(
        KeyCharAndCode defaultKey = KeyCharAndCode::UNKNOWN(),
        KeyCapturingButtonStyle initialStyle = KeyCapturingButtonStyle{},
        std::function<void(const KeyCharAndCode&)> onKeyHit = nullptr);

    ~KeyCapturingButton() override = default;

    /** Gets/sets the currently assigned `KeyCharAndCode`. */
    const KeyCharAndCode& getCurrent() const noexcept { return current_; }
    void setCurrent(const KeyCharAndCode& value);

    /** Gets/sets whether this button is marked as having a keybinding conflict. */
    bool isMarkConflict() const noexcept { return markConflict_; }
    void setMarkConflict(bool value);

    const KeyCharAndCode& getDefaultKey() const noexcept { return default_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    class ButtonListener : public gdx::ClickListener {
    public:
        explicit ButtonListener(KeyCapturingButton& button) : myButton_(button) {}

        void enter(gdx::InputEvent& event, float x, float y, int pointer,
                   gdx::Actor* fromActor) override;
        void exit(gdx::InputEvent& event, float x, float y, int pointer,
                  gdx::Actor* toActor) override;
        bool keyDown(gdx::InputEvent& event, int keycode) override;
        void clicked(gdx::InputEvent& event, float x, float y) override;

    private:
        static int mapEscToBack(int keycode);
        KeyCapturingButton& myButton_;
    };

    void updateLabel();
    void updateStyle();
    void handleKey(int code, bool control);
    void resetKey();

    KeyCharAndCode default_;
    std::function<void(const KeyCharAndCode&)> onKeyHit_;
    KeyCharAndCode current_ = KeyCharAndCode::UNKNOWN();
    bool markConflict_ = false;
    gdx::Actor* savedFocus_ = nullptr;
    ImageTextButtonStyle normalStyle_;
    ImageTextButtonStyle defaultStyle_;
    ImageTextButtonStyle conflictStyle_;
};

} // namespace unciv::ui::components::widgets
