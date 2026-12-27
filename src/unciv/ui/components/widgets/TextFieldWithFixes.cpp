#include "unciv/ui/components/widgets/TextFieldWithFixes.hpp"

#include "gdx/Gdx.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& textFieldFixesHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TextFieldWithFixes::RuntimeHooks& textFieldFixesHooksSlot() {
    static TextFieldWithFixes::RuntimeHooks hooks;
    return hooks;
}

void notifyOnscreenKeyboard(bool visible, TextFieldWithFixes::OnscreenKeyboardType type) {
    const auto hooks = TextFieldWithFixes::getRuntimeHooks();
    if (hooks.setOnscreenKeyboardVisible) {
        hooks.setOnscreenKeyboardVisible(visible, type);
        return;
    }
    if (gdx::Gdx::isInitialized()) {
        gdx::Gdx::input().setOnscreenKeyboardVisible(visible);
    }
}

void collectTextFields(gdx::Actor* root, std::vector<gdx::TextField*>& out) {
    if (root == nullptr || !root->isVisible()) return;
    if (auto* tf = dynamic_cast<gdx::TextField*>(root)) {
        if (!tf->isDisabled()) {
            out.push_back(tf);
        }
    }
    if (auto* group = dynamic_cast<gdx::Group*>(root)) {
        for (const auto& child : group->getChildren()) {
            collectTextFields(child.get(), out);
        }
    }
}

} // namespace

// --- DefaultOnscreenKeyboard ---

class TextFieldWithFixes::DefaultOnscreenKeyboard final : public TextFieldWithFixes::OnscreenKeyboard {
public:
    explicit DefaultOnscreenKeyboard(TextFieldWithFixes* owner) : owner_(owner) {}

    void show(TextFieldWithFixes& textField) override {
        const auto type = textField.isPasswordMode() ? OnscreenKeyboardType::Password
                                                     : OnscreenKeyboardType::Default;
        notifyOnscreenKeyboard(true, type);
    }

    void close() override {
        const auto type = (owner_ && owner_->isPasswordMode()) ? OnscreenKeyboardType::Password
                                                               : OnscreenKeyboardType::Default;
        notifyOnscreenKeyboard(false, type);
    }

private:
    TextFieldWithFixes* owner_ = nullptr;
};

// --- KeyboardFocusListener (mirrors FocusListener::keyboardFocusChanged) ---

class TextFieldWithFixes::KeyboardFocusListener final : public gdx::EventListener {
public:
    explicit KeyboardFocusListener(TextFieldWithFixes* owner) : owner_(owner) {}

    bool handle(gdx::Event& event) override {
        auto* focusEvent = dynamic_cast<gdx::FocusEvent*>(&event);
        if (focusEvent == nullptr || focusEvent->type != gdx::FocusEvent::Type::keyboard) {
            return false;
        }
        if (owner_ == nullptr) return false;
        if (!focusEvent->focused &&
            dynamic_cast<TextFieldWithFixes*>(focusEvent->relatedActor) != nullptr) {
            return false; // Will be reactivated anyway.
        }
        if (owner_->onscreenKeyboard_) {
            if (focusEvent->focused) {
                owner_->onscreenKeyboard_->show(*owner_);
            } else {
                owner_->onscreenKeyboard_->close();
            }
        }
        return false;
    }

private:
    TextFieldWithFixes* owner_ = nullptr;
};

// --- TextFieldWithFixes ---

void TextFieldWithFixes::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(textFieldFixesHooksMutex());
    textFieldFixesHooksSlot() = std::move(hooks);
}

TextFieldWithFixes::RuntimeHooks TextFieldWithFixes::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(textFieldFixesHooksMutex());
    return textFieldFixesHooksSlot();
}

void TextFieldWithFixes::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(textFieldFixesHooksMutex());
    textFieldFixesHooksSlot() = RuntimeHooks{};
}

TextFieldWithFixes::TextFieldStyle TextFieldWithFixes::styleFromSkin(const gdx::Skin& skin) {
    TextFieldStyle resolved;
    if (skin.defaultFont) {
        resolved.font = skin.defaultFont;
    }
    return resolved;
}

TextFieldWithFixes::TextFieldWithFixes(std::string text, TextFieldStyle style)
    : gdx::TextField(std::move(text)), style_(std::move(style)) {
    onscreenKeyboard_ = std::make_shared<DefaultOnscreenKeyboard>(this);
    addListener(std::make_shared<KeyboardFocusListener>(this));
    setPasswordCharacter(U'\u2022'); // Unicode bullet rather than cp-1252 149.
}

TextFieldWithFixes::TextFieldWithFixes(std::string text, const gdx::Skin& skin)
    : TextFieldWithFixes(std::move(text), styleFromSkin(skin)) {}

TextFieldWithFixes::TextFieldWithFixes(const TextFieldWithFixes& other)
    : TextFieldWithFixes(other.getText(), other.style_) {
    textFieldFilter_ = other.textFieldFilter_;
    setMessageText(other.getMessageText());
    hasSelection_ = other.hasSelection_;
    cursor_ = other.cursor_;
    selectionStart_ = other.selectionStart_;
    alignment_ = other.alignment_;
    setPasswordMode(other.isPasswordMode_);
    setMaxLength(other.maxLength_);
}

gdx::TextField* TextFieldWithFixes::next(bool up) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.hasTabShortcut && hooks.hasTabShortcut(*this)) {
        return nullptr;
    }

    gdx::Stage* st = getStage();
    if (st == nullptr || !st->getRoot()) {
        return nullptr;
    }

    std::vector<gdx::TextField*> fields;
    collectTextFields(st->getRoot().get(), fields);
    if (fields.size() <= 1) {
        if (onscreenKeyboard_) {
            onscreenKeyboard_->close();
        }
        return nullptr;
    }

    const auto it = std::find(fields.begin(), fields.end(), static_cast<gdx::TextField*>(this));
    if (it == fields.end()) {
        return nullptr;
    }
    const std::size_t idx = static_cast<std::size_t>(std::distance(fields.begin(), it));
    const std::size_t targetIdx =
        up ? ((idx + fields.size() - 1) % fields.size()) : ((idx + 1) % fields.size());
    gdx::TextField* target = fields[targetIdx];
    st->setKeyboardFocus(target);
    return target;
}

void TextFieldWithFixes::setDisabled(bool disabled) {
    if (onscreenKeyboard_) {
        if (disabled) {
            onscreenKeyboard_->close();
        } else {
            onscreenKeyboard_->show(*this);
        }
    }
    gdx::TextField::setDisabled(disabled);
}

void TextFieldWithFixes::setText(std::string text) {
    if (maxLength_ > 0 && static_cast<int>(text.size()) > maxLength_) {
        text.resize(static_cast<std::size_t>(maxLength_));
    }
    gdx::TextField::setText(std::move(text));
    cursor_ = std::min(cursor_, static_cast<int>(getText().size()));
    selectionStart_ = std::min(selectionStart_, static_cast<int>(getText().size()));
}

void TextFieldWithFixes::setPasswordMode(bool passwordMode) {
    isPasswordMode_ = passwordMode;
    gdx::TextField::setPasswordMode(passwordMode);
}

void TextFieldWithFixes::setMaxLength(int maxLen) {
    maxLength_ = maxLen;
    gdx::TextField::setMaxLength(maxLen);
}

void TextFieldWithFixes::selectAll() {
    const int len = static_cast<int>(getText().size());
    selectionStart_ = 0;
    cursor_ = len;
    hasSelection_ = len > 0;
}

bool TextFieldWithFixes::acceptCharacter(char ch) const {
    if (textFieldFilter_) {
        return textFieldFilter_(*this, ch);
    }
    return true;
}

void TextFieldWithFixes::layout() {
    const bool hasFont = style_.font != nullptr;
    const bool oldEnable = hasFont ? style_.font->getData().markupEnabled : false;
    if (hasFont) {
        style_.font->getData().markupEnabled = false;
    }
    gdx::TextField::layout();
    if (hasFont) {
        style_.font->getData().markupEnabled = oldEnable;
    }
}

void TextFieldWithFixes::drawText(gdx::SpriteBatch& batch,
                                  gdx::BitmapFont& font,
                                  float x,
                                  float y) {
    const bool oldEnable = font.getData().markupEnabled;
    font.getData().markupEnabled = false;

    std::string displayText;
    if (isPasswordMode_) {
        const std::size_t count = getText().size();
        displayText.reserve(count * 3);
        for (std::size_t i = 0; i < count; ++i) {
            // UTF-8 encoding of U+2022 bullet by default.
            if (passwordCharacter_ <= 0x7FU) {
                displayText.push_back(static_cast<char>(passwordCharacter_));
            } else if (passwordCharacter_ <= 0x7FFU) {
                displayText.push_back(static_cast<char>(0xC0U | ((passwordCharacter_ >> 6) & 0x1FU)));
                displayText.push_back(static_cast<char>(0x80U | (passwordCharacter_ & 0x3FU)));
            } else {
                displayText.push_back(static_cast<char>(0xE0U | ((passwordCharacter_ >> 12) & 0x0FU)));
                displayText.push_back(static_cast<char>(0x80U | ((passwordCharacter_ >> 6) & 0x3FU)));
                displayText.push_back(static_cast<char>(0x80U | (passwordCharacter_ & 0x3FU)));
            }
        }
    } else {
        displayText = getText();
    }

    const gdx::Color& tint = isDisabled() ? style_.disabledFontColor : style_.fontColor;
    batch.drawText(font, displayText, x, y, tint);

    font.getData().markupEnabled = oldEnable;
}

void TextFieldWithFixes::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    if (!isVisible()) return;
    gdx::TextField::draw(batch, parentAlpha);
    if (style_.font) {
        drawText(batch, *style_.font, getX(), getY());
    }
}

void TextFieldWithFixes::copyTextAndSelection(const TextFieldWithFixes& textField) {
    setText(textField.getText());
    hasSelection_ = textField.hasSelection_;
    cursor_ = textField.cursor_;
    selectionStart_ = textField.selectionStart_;
}

} // namespace unciv::ui::components::widgets
