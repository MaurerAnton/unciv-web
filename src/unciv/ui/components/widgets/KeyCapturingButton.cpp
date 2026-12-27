#include "unciv/ui/components/widgets/KeyCapturingButton.hpp"

#include "gdx/Gdx.hpp"

#include <cctype>
#include <mutex>
#include <optional>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& keyCapturingButtonHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

KeyCapturingButton::RuntimeHooks& keyCapturingButtonHooksSlot() {
    static KeyCapturingButton::RuntimeHooks hooks;
    return hooks;
}

KeyCapturingButton::RuntimeHooks currentKeyCapturingButtonHooks() {
    std::lock_guard<std::mutex> lock(keyCapturingButtonHooksMutex());
    return keyCapturingButtonHooksSlot();
}

const models::skins::SkinStrings& resolveKeyCapturingSkinStrings() {
    const auto hooks = currentKeyCapturingButtonHooks();
    if (hooks.getSkinStrings) {
        if (const auto* skinStrings = hooks.getSkinStrings()) {
            return *skinStrings;
        }
    }
    static const models::skins::SkinStrings fallbackSkinStrings;
    return fallbackSkinStrings;
}

bool isControlKeyPressed() {
    const auto& input = gdx::Gdx::input();
    return input.isKeyPressed(gdx::Input::Keys::CONTROL_LEFT) ||
           input.isKeyPressed(gdx::Input::Keys::CONTROL_RIGHT);
}

} // namespace

ImageTextButton::ImageTextButton(const std::string& text, ImageTextButtonStyle style)
    : gdx::Button(style),
      itbStyle_(std::move(style)),
      image_(std::make_shared<gdx::Image>(itbStyle_.imageUp)),
      hoverTracker_(std::make_shared<gdx::ClickListener>()) {
    image_->setScaling(gdx::Scaling::fit);
    gdx::Label::LabelStyle labelStyle;
    labelStyle.font = itbStyle_.font;
    labelStyle.fontColor = itbStyle_.fontColor;
    label_ = std::make_shared<gdx::Label>(text, labelStyle);
    label_->setAlignment(gdx::Align::center);

    imageCell_ = &add(image_);
    labelCell_ = &add(label_);
    addListener(hoverTracker_);
    pack();
}

void ImageTextButton::setStyle(ImageTextButtonStyle style) {
    itbStyle_ = std::move(style);
    style_ = itbStyle_;
    if (label_) {
        label_->getStyle().font = itbStyle_.font;
        label_->getStyle().fontColor = isDisabled() ? itbStyle_.disabledFontColor : itbStyle_.fontColor;
    }
    if (image_) {
        image_->setDrawable(getImageDrawable());
    }
    invalidateHierarchy();
}

std::shared_ptr<gdx::Drawable> ImageTextButton::getImageDrawable() const {
    if (isDisabled() && itbStyle_.imageDisabled) {
        return itbStyle_.imageDisabled;
    }
    if (hoverTracker_ && hoverTracker_->isPressed() && itbStyle_.imageDown) {
        return itbStyle_.imageDown;
    }
    if (isChecked() && itbStyle_.imageChecked) {
        return itbStyle_.imageChecked;
    }
    if (hoverTracker_ && hoverTracker_->isOver() && itbStyle_.imageOver) {
        return itbStyle_.imageOver;
    }
    return itbStyle_.imageUp;
}

void ImageTextButton::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    if (image_) {
        image_->setDrawable(getImageDrawable());
    }
    if (label_) {
        label_->getStyle().fontColor = isDisabled() ? itbStyle_.disabledFontColor : itbStyle_.fontColor;
    }
    gdx::Button::draw(batch, parentAlpha);
}

KeyCapturingButton::KeyCharAndCode::KeyCharAndCode(char character) {
    const std::string upper(1, static_cast<char>(std::toupper(static_cast<unsigned char>(character))));
    const int mapped = gdx::Input::Keys::valueOf(upper);
    if (mapped == -1 || mapped == gdx::Input::Keys::UNKNOWN) {
        ch = character;
        code = 0;
    } else {
        ch = '\0';
        code = mapped;
    }
}

KeyCapturingButton::KeyCharAndCode KeyCapturingButton::KeyCharAndCode::ctrl(char letter) {
    return KeyCharAndCode(static_cast<char>(static_cast<unsigned char>(letter) & 31U), 0);
}

std::string KeyCapturingButton::KeyCharAndCode::keyCodeToString(int keyCode) {
    const RuntimeHooks hooks = currentKeyCapturingButtonHooks();
    if (hooks.formatKeyCode) {
        return hooks.formatKeyCode(keyCode);
    }
    // Mirrors GdxKeyCodeFixes.toString(keyCode) + VirtualMouseButtonKeys labels
    switch (keyCode) {
        case gdx::Input::Keys::UNKNOWN:
            return "";
        case gdx::Input::Keys::FORWARD_DEL:
            return "Del";
        case gdx::Input::Keys::BACKSPACE:
            return "Backspace";
        case 200:
            return "Mouse middle button";
        case 201:
            return "Mouse back button";
        case 202:
            return "Mouse forward button";
        default:
            return gdx::Input::Keys::toString(keyCode);
    }
}

KeyCapturingButton::KeyCharAndCode KeyCapturingButton::KeyCharAndCode::ctrlFromCode(int keyCode) {
    const std::string name = keyCodeToString(keyCode);
    if (name.size() != 1 || !std::isalpha(static_cast<unsigned char>(name[0]))) {
        return KeyCharAndCode('\0', keyCode);
    }
    return ctrl(name[0]);
}

std::string KeyCapturingButton::KeyCharAndCode::toString() const {
    if (*this == UNKNOWN()) {
        return "";
    }
    if (ch == '\0') {
        return keyCodeToString(code);
    }
    if (*this == ESC()) {
        return "ESC";
    }
    if (static_cast<unsigned char>(ch) < static_cast<unsigned char>(' ')) {
        return std::string("Ctrl-") + static_cast<char>(static_cast<unsigned char>(ch) + 64U);
    }
    return std::string("\"") + ch + "\"";
}

void KeyCapturingButton::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(keyCapturingButtonHooksMutex());
    keyCapturingButtonHooksSlot() = std::move(hooks);
}

KeyCapturingButton::RuntimeHooks KeyCapturingButton::getRuntimeHooks() {
    return currentKeyCapturingButtonHooks();
}

void KeyCapturingButton::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(keyCapturingButtonHooksMutex());
    keyCapturingButtonHooksSlot() = RuntimeHooks{};
}

KeyCapturingButton::KeyCapturingButtonStyle::KeyCapturingButtonStyle(
    float imageSizeValue,
    const std::string& imageName,
    const gdx::Color& imageUpTint,
    const gdx::Color& imageOverTint,
    float minWidth,
    float minHeight)
    : imageSize(imageSizeValue) {
    const float resolvedMinHeight = (minHeight < 0.0f) ? imageSize : minHeight;
    const RuntimeHooks hooks = currentKeyCapturingButtonHooks();

    if (hooks.getDefaultFont) {
        if (auto f = hooks.getDefaultFont()) {
            font = std::move(f);
        }
    }
    fontColor = gdx::Color::WHITE;

    std::shared_ptr<gdx::TextureRegionDrawable> image;
    if (hooks.getDrawable) {
        image = hooks.getDrawable(imageName);
    }
    if (!image) {
        auto tex = std::make_shared<gdx::Texture>(
            static_cast<int>(imageSize > 0.0f ? imageSize : 24.0f),
            static_cast<int>(imageSize > 0.0f ? imageSize : 24.0f),
            imageName);
        image = std::make_shared<gdx::TextureRegionDrawable>(gdx::TextureRegion(std::move(tex)));
    }

    imageUp = (imageUpTint == gdx::Color::CLEAR)
                  ? std::static_pointer_cast<gdx::Drawable>(image)
                  : std::static_pointer_cast<gdx::Drawable>(image->tint(imageUpTint));
    imageOver = (imageOverTint == gdx::Color::CLEAR)
                    ? imageUp
                    : std::static_pointer_cast<gdx::Drawable>(image->tint(imageOverTint));

    const auto& skinStrings = resolveKeyCapturingSkinStrings();
    up = skinStrings.getUiBackground("General/KeyCapturingButton",
                                     models::skins::SkinStrings::roundedEdgeRectangleSmallShape,
                                     skinStrings.skinConfig.baseColor);
    if (up) {
        up->setMinWidth(minWidth);
        up->setMinHeight(resolvedMinHeight);
    }
}

KeyCapturingButton::KeyCapturingButton(KeyCharAndCode defaultKey,
                                       KeyCapturingButtonStyle initialStyle,
                                       std::function<void(const KeyCharAndCode&)> onKeyHit)
    : ImageTextButton("", initialStyle),
      default_(defaultKey),
      onKeyHit_(std::move(onKeyHit)) {
    const float imgSize = initialStyle.imageSize;
    getImageCell().size(imgSize);
    getImageCell().align(gdx::Align::topLeft);

    const RuntimeHooks hooks = currentKeyCapturingButtonHooks();
    if (hooks.addTooltip && getImage()) {
        hooks.addTooltip(*getImage(), "Hit the desired key now", 18.0f, gdx::Align::bottomRight);
    }

    getLabelCell().expandX();

    normalStyle_ = getStyle();
    defaultStyle_ = normalStyle_;
    defaultStyle_.fontColor = gdx::Color::GRAY.cpy();
    conflictStyle_ = normalStyle_;
    conflictStyle_.fontColor = gdx::Color::RED.cpy();

    addListener(std::make_shared<ButtonListener>(*this));
}

void KeyCapturingButton::setCurrent(const KeyCharAndCode& value) {
    current_ = value;
    updateLabel();
}

void KeyCapturingButton::setMarkConflict(bool value) {
    markConflict_ = value;
    updateStyle();
}

void KeyCapturingButton::updateLabel() {
    if (getLabel()) {
        getLabel()->setText(current_ == KeyCharAndCode::BACK() ? "ESC/Back" : current_.toString());
    }
    updateStyle();
}

void KeyCapturingButton::updateStyle() {
    if (markConflict_) {
        setStyle(conflictStyle_);
    } else if (current_ == default_) {
        setStyle(defaultStyle_);
    } else {
        setStyle(normalStyle_);
    }
}

void KeyCapturingButton::handleKey(int code, bool control) {
    setCurrent(control ? KeyCharAndCode::ctrlFromCode(code) : KeyCharAndCode(code));
    if (onKeyHit_) {
        onKeyHit_(current_);
    }
}

void KeyCapturingButton::resetKey() {
    setCurrent(default_);
    if (onKeyHit_) {
        onKeyHit_(current_);
    }
}

void KeyCapturingButton::ButtonListener::enter(gdx::InputEvent& event,
                                               float x,
                                               float y,
                                               int pointer,
                                               gdx::Actor* fromActor) {
    (void)event;
    (void)x;
    (void)y;
    (void)pointer;
    (void)fromActor;
    gdx::Stage* stage = myButton_.getStage();
    if (stage == nullptr) {
        return;
    }
    myButton_.savedFocus_ = stage->getKeyboardFocus();
    stage->setKeyboardFocus(&myButton_);
}

void KeyCapturingButton::ButtonListener::exit(gdx::InputEvent& event,
                                              float x,
                                              float y,
                                              int pointer,
                                              gdx::Actor* toActor) {
    (void)event;
    (void)x;
    (void)y;
    (void)pointer;
    (void)toActor;
    gdx::Stage* stage = myButton_.getStage();
    if (stage == nullptr) {
        return;
    }
    stage->setKeyboardFocus(myButton_.savedFocus_);
    myButton_.savedFocus_ = nullptr;
}

bool KeyCapturingButton::ButtonListener::keyDown(gdx::InputEvent& event, int keycode) {
    if (keycode == gdx::Input::Keys::UNKNOWN) {
        return false;
    }
    if (keycode == gdx::Input::Keys::CONTROL_LEFT || keycode == gdx::Input::Keys::CONTROL_RIGHT) {
        return false;
    }

    myButton_.handleKey(mapEscToBack(keycode), isControlKeyPressed());
    event.cancel();
    return true;
}

int KeyCapturingButton::ButtonListener::mapEscToBack(int keycode) {
    return keycode == gdx::Input::Keys::ESCAPE ? gdx::Input::Keys::BACK : keycode;
}

void KeyCapturingButton::ButtonListener::clicked(gdx::InputEvent& event, float x, float y) {
    (void)x;
    (void)y;
    if (getTapCount() < 2 || dynamic_cast<gdx::Image*>(event.target) == nullptr) {
        return;
    }
    myButton_.resetKey();
}

} // namespace unciv::ui::components::widgets
