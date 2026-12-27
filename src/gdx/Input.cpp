#include "gdx/Input.hpp"
#include "gdx/KotlinCompat.hpp"

#include <algorithm>

namespace gdx {

void InputMultiplexer::addProcessor(InputProcessor* proc) {
    if (proc && std::find(processors_.begin(), processors_.end(), proc) == processors_.end())
        processors_.push_back(proc);
}

void InputMultiplexer::removeProcessor(InputProcessor* proc) {
    processors_.erase(std::remove(processors_.begin(), processors_.end(), proc), processors_.end());
}

bool InputMultiplexer::keyDown(int keycode) {
    for (auto* p : processors_) if (p && p->keyDown(keycode)) return true;
    return false;
}

bool InputMultiplexer::keyUp(int keycode) {
    for (auto* p : processors_) if (p && p->keyUp(keycode)) return true;
    return false;
}

bool InputMultiplexer::keyTyped(char ch) {
    for (auto* p : processors_) if (p && p->keyTyped(ch)) return true;
    return false;
}

bool InputMultiplexer::touchDown(int x, int y, int ptr, int btn) {
    for (auto* p : processors_) if (p && p->touchDown(x, y, ptr, btn)) return true;
    return false;
}

bool InputMultiplexer::touchUp(int x, int y, int ptr, int btn) {
    for (auto* p : processors_) if (p && p->touchUp(x, y, ptr, btn)) return true;
    return false;
}

bool InputMultiplexer::touchDragged(int x, int y, int ptr) {
    for (auto* p : processors_) if (p && p->touchDragged(x, y, ptr)) return true;
    return false;
}

bool InputMultiplexer::mouseMoved(int x, int y) {
    for (auto* p : processors_) if (p && p->mouseMoved(x, y)) return true;
    return false;
}

bool InputMultiplexer::scrolled(float ax, float ay) {
    for (auto* p : processors_) if (p && p->scrolled(ax, ay)) return true;
    return false;
}

std::string Input::Keys::toString(int keycode) {
    if (keycode >= A && keycode <= Z) return std::string(1, static_cast<char>('A' + (keycode - A)));
    if (keycode >= NUM_0 && keycode <= NUM_9)
        return std::string(1, static_cast<char>('0' + (keycode - NUM_0)));
    if (keycode >= F1 && keycode <= F12) return "F" + std::to_string(keycode - F1 + 1);
    if (keycode >= NUMPAD_0 && keycode <= NUMPAD_9)
        return "Numpad " + std::to_string(keycode - NUMPAD_0);
    switch (keycode) {
        case SPACE: return "Space";
        case ENTER: return "Enter";
        case ESCAPE: return "Escape";
        case TAB: return "Tab";
        case BACKSPACE: return "Delete";
        case FORWARD_DEL: return "Forward Delete";
        case UP: return "Up";
        case DOWN: return "Down";
        case LEFT: return "Left";
        case RIGHT: return "Right";
        case SHIFT_LEFT: return "L-Shift";
        case SHIFT_RIGHT: return "R-Shift";
        case CONTROL_LEFT: return "L-Ctrl";
        case CONTROL_RIGHT: return "R-Ctrl";
        case ALT_LEFT: return "L-Alt";
        case ALT_RIGHT: return "R-Alt";
        case PAGE_UP: return "Page Up";
        case PAGE_DOWN: return "Page Down";
        case HOME: return "Home";
        case END: return "End";
        case PLUS: return "+";
        case MINUS: return "-";
        case COMMA: return ",";
        case PERIOD: return ".";
        case SLASH: return "/";
        case BACK: return "Back";
        default: return "Unknown";
    }
}

int Input::Keys::valueOf(const std::string& keyName) {
    if (keyName.size() == 1) {
        char c = static_cast<char>(std::toupper(static_cast<unsigned char>(keyName[0])));
        if (c >= 'A' && c <= 'Z') return A + (c - 'A');
        if (c >= '0' && c <= '9') return NUM_0 + (c - '0');
        if (c == '+') return PLUS;
        if (c == '-') return MINUS;
        if (c == ',') return COMMA;
        if (c == '.') return PERIOD;
        if (c == '/') return SLASH;
    }
    const std::string low = str::toLower(keyName);
    if (low == "space") return SPACE;
    if (low == "enter" || low == "return") return ENTER;
    if (low == "escape" || low == "esc") return ESCAPE;
    if (low == "tab") return TAB;
    if (low == "backspace" || low == "delete") return BACKSPACE;
    if (low == "forward delete") return FORWARD_DEL;
    if (low == "up") return UP;
    if (low == "down") return DOWN;
    if (low == "left") return LEFT;
    if (low == "right") return RIGHT;
    if (low == "page up") return PAGE_UP;
    if (low == "page down") return PAGE_DOWN;
    if (low == "home") return HOME;
    if (low == "end") return END;
    if (low == "back") return BACK;
    if (low.size() >= 2 && low[0] == 'f') {
        auto n = str::toIntOrNull(low.substr(1));
        if (n && *n >= 1 && *n <= 12) return F1 + (*n - 1);
    }
    return UNKNOWN;
}

bool Input::isKeyPressed(int key) const {
    if (key == Keys::ANY_KEY) return !pressedKeys_.empty();
    return pressedKeys_.count(key) > 0;
}

bool Input::isKeyJustPressed(int key) const {
    if (key == Keys::ANY_KEY) return !justPressedKeys_.empty();
    return justPressedKeys_.count(key) > 0;
}

bool Input::isButtonPressed(int button) const {
    return pressedButtons_.count(button) > 0;
}

void Input::setCatchKey(int keycode, bool catchKey) {
    if (catchKey) caughtKeys_.insert(keycode);
    else caughtKeys_.erase(keycode);
}

bool Input::isCatchKey(int keycode) const { return caughtKeys_.count(keycode) > 0; }

void Input::onKeyDown(int keycode) {
    if (pressedKeys_.insert(keycode).second) justPressedKeys_.insert(keycode);
    if (processor_) processor_->keyDown(keycode);
}

void Input::onKeyUp(int keycode) {
    pressedKeys_.erase(keycode);
    if (processor_) processor_->keyUp(keycode);
}

void Input::onKeyTyped(char ch) {
    if (processor_) processor_->keyTyped(ch);
}

void Input::onTouchDown(int x, int y, int ptr, int btn) {
    mouseX_ = x; mouseY_ = y;
    pressedButtons_.insert(btn);
    if (processor_) processor_->touchDown(x, y, ptr, btn);
}

void Input::onTouchUp(int x, int y, int ptr, int btn) {
    mouseX_ = x; mouseY_ = y;
    pressedButtons_.erase(btn);
    if (processor_) processor_->touchUp(x, y, ptr, btn);
}

void Input::onTouchDragged(int x, int y, int ptr) {
    mouseX_ = x; mouseY_ = y;
    if (processor_) processor_->touchDragged(x, y, ptr);
}

void Input::onMouseMoved(int x, int y) {
    mouseX_ = x; mouseY_ = y;
    if (processor_) processor_->mouseMoved(x, y);
}

void Input::onScrolled(float ax, float ay) {
    if (processor_) processor_->scrolled(ax, ay);
}

} // namespace gdx
