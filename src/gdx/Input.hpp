#pragma once

#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace gdx {

class InputProcessor {
public:
    virtual ~InputProcessor() = default;
    virtual bool keyDown(int keycode) { (void)keycode; return false; }
    virtual bool keyUp(int keycode) { (void)keycode; return false; }
    virtual bool keyTyped(char character) { (void)character; return false; }
    virtual bool touchDown(int screenX, int screenY, int pointer, int button) {
        (void)screenX; (void)screenY; (void)pointer; (void)button; return false;
    }
    virtual bool touchUp(int screenX, int screenY, int pointer, int button) {
        (void)screenX; (void)screenY; (void)pointer; (void)button; return false;
    }
    virtual bool touchDragged(int screenX, int screenY, int pointer) {
        (void)screenX; (void)screenY; (void)pointer; return false;
    }
    virtual bool mouseMoved(int screenX, int screenY) {
        (void)screenX; (void)screenY; return false;
    }
    virtual bool scrolled(float amountX, float amountY) {
        (void)amountX; (void)amountY; return false;
    }
};

class InputMultiplexer : public InputProcessor {
public:
    void addProcessor(InputProcessor* proc);
    void removeProcessor(InputProcessor* proc);
    void clear() { processors_.clear(); }
    const std::vector<InputProcessor*>& getProcessors() const { return processors_; }

    bool keyDown(int keycode) override;
    bool keyUp(int keycode) override;
    bool keyTyped(char character) override;
    bool touchDown(int screenX, int screenY, int pointer, int button) override;
    bool touchUp(int screenX, int screenY, int pointer, int button) override;
    bool touchDragged(int screenX, int screenY, int pointer) override;
    bool mouseMoved(int screenX, int screenY) override;
    bool scrolled(float amountX, float amountY) override;

private:
    std::vector<InputProcessor*> processors_;
};

class Input {
public:
    struct Keys {
        static constexpr int ANY_KEY = -1;
        static constexpr int UNKNOWN = 0;
        static constexpr int NUM_0 = 7;
        static constexpr int NUM_1 = 8;
        static constexpr int NUM_2 = 9;
        static constexpr int NUM_3 = 10;
        static constexpr int NUM_4 = 11;
        static constexpr int NUM_5 = 12;
        static constexpr int NUM_6 = 13;
        static constexpr int NUM_7 = 14;
        static constexpr int NUM_8 = 15;
        static constexpr int NUM_9 = 16;
        static constexpr int UP = 19;
        static constexpr int DOWN = 20;
        static constexpr int LEFT = 21;
        static constexpr int RIGHT = 22;
        static constexpr int A = 29;
        static constexpr int B = 30;
        static constexpr int C = 31;
        static constexpr int D = 32;
        static constexpr int E = 33;
        static constexpr int F = 34;
        static constexpr int G = 35;
        static constexpr int H = 36;
        static constexpr int I = 37;
        static constexpr int J = 38;
        static constexpr int K = 39;
        static constexpr int L = 40;
        static constexpr int M = 41;
        static constexpr int N = 42;
        static constexpr int O = 43;
        static constexpr int P = 44;
        static constexpr int Q = 45;
        static constexpr int R = 46;
        static constexpr int S = 47;
        static constexpr int T = 48;
        static constexpr int U = 49;
        static constexpr int V = 50;
        static constexpr int W = 51;
        static constexpr int X = 52;
        static constexpr int Y = 53;
        static constexpr int Z = 54;
        static constexpr int COMMA = 55;
        static constexpr int PERIOD = 56;
        static constexpr int ALT_LEFT = 57;
        static constexpr int ALT_RIGHT = 58;
        static constexpr int SHIFT_LEFT = 59;
        static constexpr int SHIFT_RIGHT = 60;
        static constexpr int TAB = 61;
        static constexpr int SPACE = 62;
        static constexpr int ENTER = 66;
        static constexpr int BACKSPACE = 67;
        static constexpr int GRAVE = 68;
        static constexpr int MINUS = 69;
        static constexpr int EQUALS = 70;
        static constexpr int LEFT_BRACKET = 71;
        static constexpr int RIGHT_BRACKET = 72;
        static constexpr int BACKSLASH = 73;
        static constexpr int SEMICOLON = 74;
        static constexpr int APOSTROPHE = 75;
        static constexpr int SLASH = 76;
        static constexpr int PLUS = 81;
        static constexpr int PAGE_UP = 92;
        static constexpr int PAGE_DOWN = 93;
        static constexpr int ESCAPE = 111;
        static constexpr int FORWARD_DEL = 112;
        static constexpr int CONTROL_LEFT = 129;
        static constexpr int CONTROL_RIGHT = 130;
        static constexpr int F1 = 131;
        static constexpr int F2 = 132;
        static constexpr int F3 = 133;
        static constexpr int F4 = 134;
        static constexpr int F5 = 135;
        static constexpr int F6 = 136;
        static constexpr int F7 = 137;
        static constexpr int F8 = 138;
        static constexpr int F9 = 139;
        static constexpr int F10 = 140;
        static constexpr int F11 = 141;
        static constexpr int F12 = 142;
        static constexpr int HOME = 3;
        static constexpr int END = 123;
        static constexpr int BACK = 4;
        static constexpr int DEL = 67;
        static constexpr int NUMPAD_0 = 144;
        static constexpr int NUMPAD_1 = 145;
        static constexpr int NUMPAD_2 = 146;
        static constexpr int NUMPAD_3 = 147;
        static constexpr int NUMPAD_4 = 148;
        static constexpr int NUMPAD_5 = 149;
        static constexpr int NUMPAD_6 = 150;
        static constexpr int NUMPAD_7 = 151;
        static constexpr int NUMPAD_8 = 152;
        static constexpr int NUMPAD_9 = 153;
        static constexpr int NUMPAD_ENTER = 160;
        static constexpr int NUMPAD_ADD = 157;
        static constexpr int NUMPAD_SUBTRACT = 156;
        static constexpr int MAX_KEYCODE = 255;

        static std::string toString(int keycode);
        static int valueOf(const std::string& keyName);
    };

    struct Buttons {
        static constexpr int LEFT = 0;
        static constexpr int RIGHT = 1;
        static constexpr int MIDDLE = 2;
        static constexpr int BACK = 3;
        static constexpr int FORWARD = 4;
    };

    bool isKeyPressed(int key) const;
    bool isKeyJustPressed(int key) const;
    bool isButtonPressed(int button) const;
    bool isTouched() const { return !pressedButtons_.empty(); }
    int getX() const { return mouseX_; }
    int getY() const { return mouseY_; }

    void setInputProcessor(InputProcessor* proc) { processor_ = proc; }
    InputProcessor* getInputProcessor() const { return processor_; }
    void setCatchKey(int keycode, bool catchKey);
    bool isCatchKey(int keycode) const;
    void setOnscreenKeyboardVisible(bool visible) { onscreenKeyboard_ = visible; }

    // Internal hooks invoked by SDL2 / platform event loop.
    void onKeyDown(int keycode);
    void onKeyUp(int keycode);
    void onKeyTyped(char ch);
    void onTouchDown(int x, int y, int pointer, int button);
    void onTouchUp(int x, int y, int pointer, int button);
    void onTouchDragged(int x, int y, int pointer);
    void onMouseMoved(int x, int y);
    void onScrolled(float ax, float ay);
    void endFrame() { justPressedKeys_.clear(); }

private:
    InputProcessor* processor_ = nullptr;
    std::unordered_set<int> pressedKeys_;
    std::unordered_set<int> justPressedKeys_;
    std::unordered_set<int> pressedButtons_;
    std::unordered_set<int> caughtKeys_;
    int mouseX_ = 0;
    int mouseY_ = 0;
    bool onscreenKeyboard_ = false;
};

} // namespace gdx
