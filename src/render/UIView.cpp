#include "render/UIView.hpp"

#include "render/Renderer.hpp"

namespace unciv {

namespace {

const SDL_Color kButtonNormal = makeColor(52, 58, 74, 245);
const SDL_Color kButtonHovered = makeColor(72, 80, 100, 245);
const SDL_Color kButtonPressed = makeColor(38, 44, 58, 245);
const SDL_Color kButtonDisabled = makeColor(44, 44, 48, 200);
const SDL_Color kButtonBorderNormal = makeColor(120, 132, 156);
const SDL_Color kButtonBorderHovered = makeColor(180, 195, 225);
const SDL_Color kButtonBorderPressed = makeColor(210, 220, 245);
const SDL_Color kButtonBorderDisabled = makeColor(80, 80, 86);
const SDL_Color kDisabledText = makeColor(150, 150, 150, 255);

} // namespace

UIView::UIView(Renderer& renderer) : renderer_(renderer) {
}

bool UIView::loadFont(const std::string& path, int pointSize) {
    TTF_Font* font = renderer_.loadFont(path, pointSize);
    if (font == nullptr) {
        return false;
    }
    font_ = font;
    return true;
}

void UIView::setFont(TTF_Font* font) {
    font_ = font;
}

TTF_Font* UIView::font() const {
    return font_;
}

// ------------------------------------------------------------------- drawing

void UIView::drawPanel(const UIPanel& panel) {
    drawPanel(panel.bounds, panel.background, panel.border);
}

void UIView::drawPanel(const SDL_Rect& bounds, const SDL_Color& background, const SDL_Color& border) {
    renderer_.drawRect(bounds, background, true);
    renderer_.drawRect(bounds, border, false);
}

void UIView::drawLabel(const UILabel& label) {
    if (!label.text.empty()) {
        const SDL_Rect inner = makeRect(label.bounds.x + label.padding, label.bounds.y,
                                        label.bounds.w - 2 * label.padding, label.bounds.h);
        renderer_.drawText(font_, label.text, inner, label.color, TextAlign::Left);
    }
}

void UIView::drawLabel(const std::string& text, int x, int y, const SDL_Color& color) {
    renderer_.drawText(font_, text, x, y, color);
}

void UIView::drawCenteredLabel(const std::string& text, const SDL_Rect& bounds, const SDL_Color& color) {
    renderer_.drawText(font_, text, bounds, color, TextAlign::Center);
}

void UIView::drawButton(const SDL_Rect& bounds, const std::string& text, ButtonState state) {
    UIButton button;
    button.bounds = bounds;
    button.text = text;
    button.state = state;
    drawButton(button);
}

void UIView::drawButton(const UIButton& button) {
    drawPanel(button.bounds, buttonBackground(button.state), buttonBorder(button.state));

    SDL_Color textColor = button.textColor;
    if (button.state == ButtonState::Disabled) {
        textColor = kDisabledText;
    }
    drawCenteredLabel(button.text, button.bounds, textColor);
}

void UIView::drawProgressBar(const SDL_Rect& bounds, float value, const SDL_Color& fill, const SDL_Color& background) {
    float fraction = value;
    if (fraction < 0.0f) {
        fraction = 0.0f;
    }
    if (fraction > 1.0f) {
        fraction = 1.0f;
    }

    renderer_.drawRect(bounds, background, true);
    const SDL_Rect filled = makeRect(bounds.x, bounds.y, static_cast<int>(bounds.w * fraction), bounds.h);
    renderer_.drawRect(filled, fill, true);
    renderer_.drawRect(bounds, kButtonBorderNormal, false);
}

void UIView::drawBorder(const SDL_Rect& bounds, const SDL_Color& color, int thickness) {
    if (thickness <= 0) {
        return;
    }
    for (int i = 0; i < thickness; ++i) {
        const SDL_Rect edge = makeRect(bounds.x + i, bounds.y + i, bounds.w - 2 * i, bounds.h - 2 * i);
        if (edge.w <= 0 || edge.h <= 0) {
            return;
        }
        renderer_.drawRect(edge, color, false);
    }
}

// -------------------------------------------------------------------- helpers

bool UIView::contains(const SDL_Rect& bounds, int x, int y) {
    return x >= bounds.x && x < bounds.x + bounds.w && y >= bounds.y && y < bounds.y + bounds.h;
}

SDL_Color UIView::buttonBackground(ButtonState state) const {
    switch (state) {
        case ButtonState::Hovered:
            return kButtonHovered;
        case ButtonState::Pressed:
            return kButtonPressed;
        case ButtonState::Disabled:
            return kButtonDisabled;
        case ButtonState::Normal:
        default:
            return kButtonNormal;
    }
}

SDL_Color UIView::buttonBorder(ButtonState state) const {
    switch (state) {
        case ButtonState::Hovered:
            return kButtonBorderHovered;
        case ButtonState::Pressed:
            return kButtonBorderPressed;
        case ButtonState::Disabled:
            return kButtonBorderDisabled;
        case ButtonState::Normal:
        default:
            return kButtonBorderNormal;
    }
}

} // namespace unciv
