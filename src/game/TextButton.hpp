#pragma once

#include <functional>
#include <string>

namespace unciv {
namespace game {

// TextButton - the port's stand-in for libGDX's TextButton actor used by the
// screens (WorldScreen.TechButton, the next-turn button, picker screens...).
// The actual drawing happens in the SDL render layer; this only keeps the state
// the game logic works with: the caption, the skin it was created with, whether
// it is enabled, and the callback fired when it is clicked.
class TextButton {
public:
    std::string text;
    std::string skin;
    bool enabled = true;

    TextButton() = default;
    TextButton(const std::string& text, const std::string& skin)
        : text(text), skin(skin) {}

    void setText(const std::string& newText) { text = newText; }
    const std::string& getText() const { return text; }

    void setEnabled(bool value) { enabled = value; }
    bool isEnabled() const { return enabled; }

    // Wired up by the screen; called when the button is clicked.
    std::function<void()> onClick;

    void click() {
        if (enabled && onClick) onClick();
    }
};

} // namespace game
} // namespace unciv
