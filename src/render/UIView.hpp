#pragma once

// UIView - the SDL stand-in for the widget layer of com.unciv.ui: Label,
// TextButton, ImageButton and the Table/Stack that lays them out on a screen.
// Those libGDX actors are (background drawable + optional border + text); here
// each widget is one rect pass plus one SDL_ttf text pass issued through the
// Renderer, which keeps every SDL call inside the render layer.

#include <string>

#include <SDL.h>
#include <SDL_ttf.h>

#include "render/Renderer.hpp"

namespace unciv {

// Mirrors the visual states of Unciv's TextButton.
enum class ButtonState {
    Normal,
    Hovered,
    Pressed,
    Disabled
};

// A plain text label. Text is drawn left aligned and vertically centred inside
// bounds; use TextAlign through Renderer if you need something else.
struct UILabel {
    SDL_Rect bounds = makeRect(0, 0, 0, 0);
    std::string text;
    SDL_Color color = makeColor(255, 255, 255, 255);
    int padding = 4;
};

// Background + border plate, the base of every panel and button.
struct UIPanel {
    SDL_Rect bounds = makeRect(0, 0, 0, 0);
    SDL_Color background = makeColor(30, 34, 44, 235);
    SDL_Color border = makeColor(90, 100, 120, 255);
};

// Text button; background colours depend on ButtonState.
struct UIButton {
    SDL_Rect bounds = makeRect(0, 0, 0, 0);
    std::string text;
    ButtonState state = ButtonState::Normal;
    SDL_Color textColor = makeColor(245, 245, 245, 255);
};

class UIView {
public:
    explicit UIView(Renderer& renderer);

    // Loads (through the Renderer's font cache) the font used by every text
    // below. Returns false when the file cannot be opened; labels then draw
    // their plate only.
    bool loadFont(const std::string& path, int pointSize = 16);
    void setFont(TTF_Font* font);
    TTF_Font* font() const;

    // -------------------------------------------------------------- drawing

    void drawPanel(const UIPanel& panel);
    void drawPanel(const SDL_Rect& bounds, const SDL_Color& background, const SDL_Color& border);

    void drawLabel(const UILabel& label);
    void drawLabel(const std::string& text, int x, int y, const SDL_Color& color);
    void drawCenteredLabel(const std::string& text, const SDL_Rect& bounds, const SDL_Color& color);

    void drawButton(const UIButton& button);
    void drawButton(const SDL_Rect& bounds, const std::string& text, ButtonState state = ButtonState::Normal);

    // Rectangular progress bar, value in [0, 1].
    void drawProgressBar(const SDL_Rect& bounds, float value, const SDL_Color& fill,
                         const SDL_Color& background = makeColor(20, 20, 20, 220));

    // Thick border drawn as nested rectangles - SDL has no line width.
    void drawBorder(const SDL_Rect& bounds, const SDL_Color& color, int thickness = 1);

    // --------------------------------------------------------------- helpers

    // Hit testing for the widgets above (there is no libGDX input processor).
    static bool contains(const SDL_Rect& bounds, int x, int y);

private:
    SDL_Color buttonBackground(ButtonState state) const;
    SDL_Color buttonBorder(ButtonState state) const;

    Renderer& renderer_;
    TTF_Font* font_ = nullptr;
};

} // namespace unciv
