#include "unciv/ui/components/input/KeyCharAndCode.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/ui/components/input/VirtualMouseButtonKeys.hpp"

#include <cctype>
#include <mutex>
#include <utility>

namespace unciv::ui::components::input {

namespace {

constexpr int kGdxKeyFixesDel = gdx::Input::Keys::FORWARD_DEL;
constexpr int kGdxKeyFixesBackspace = gdx::Input::Keys::BACKSPACE;
constexpr int kGdxKeyFixesUnknown = gdx::Input::Keys::UNKNOWN;

struct KeyCodeFixState {
    std::mutex mutex;
    KeyCharAndCode::KeyCodeFixHooks hooks;
};

KeyCodeFixState& keyCodeFixState() {
    static KeyCodeFixState state;
    return state;
}

// Mirrors com.unciv.ui.components.extensions.GdxKeyCodeFixes.toString(keyCode) 1:1.
std::string defaultKeyCodeToString(int keyCode) {
    if (keyCode == kGdxKeyFixesUnknown) return "";
    if (keyCode == kGdxKeyFixesDel) return "Del";
    if (keyCode == kGdxKeyFixesBackspace) return "Backspace";

    if (const auto vmb = VirtualMouseButtonKeysUtil::fromKey(keyCode)) {
        return std::string(VirtualMouseButtonKeysUtil::label(*vmb));
    }

    // Handle extra GDX punctuation/numpad keycodes that Input::Keys::toString may map to "Unknown".
    switch (keyCode) {
        case gdx::Input::Keys::GRAVE: return "`";
        case gdx::Input::Keys::EQUALS: return "=";
        case gdx::Input::Keys::LEFT_BRACKET: return "[";
        case gdx::Input::Keys::RIGHT_BRACKET: return "]";
        case gdx::Input::Keys::BACKSLASH: return "\\";
        case gdx::Input::Keys::SEMICOLON: return ";";
        case gdx::Input::Keys::APOSTROPHE: return "'";
        case gdx::Input::Keys::NUMPAD_ADD: return "Num +";
        case gdx::Input::Keys::NUMPAD_SUBTRACT: return "Num -";
        case gdx::Input::Keys::NUMPAD_ENTER: return "Numpad Enter";
        default: break;
    }

    std::string name = gdx::Input::Keys::toString(keyCode);
    if (name == "Unknown") return "";
    return name;
}

// Mirrors com.unciv.ui.components.extensions.GdxKeyCodeFixes.valueOf(name) 1:1,
// returning -1 when unmapped so callers match KeyCharAndCode's `code == -1` check.
int defaultKeyCodeValueOf(std::string_view name) {
    if (name.empty()) return -1;
    if (name == "Del") return kGdxKeyFixesDel;
    if (name == "Backspace") return kGdxKeyFixesBackspace;

    if (const auto vmb = VirtualMouseButtonKeysUtil::fromLabel(name)) {
        return VirtualMouseButtonKeysUtil::keyCode(*vmb);
    }

    // Exact GDX key names for punctuation and numpad keys.
    if (name == "`") return gdx::Input::Keys::GRAVE;
    if (name == "=") return gdx::Input::Keys::EQUALS;
    if (name == "[") return gdx::Input::Keys::LEFT_BRACKET;
    if (name == "]") return gdx::Input::Keys::RIGHT_BRACKET;
    if (name == "\\") return gdx::Input::Keys::BACKSLASH;
    if (name == ";") return gdx::Input::Keys::SEMICOLON;
    if (name == "'") return gdx::Input::Keys::APOSTROPHE;
    if (name == "Num +" || name == "Numpad +") return gdx::Input::Keys::NUMPAD_ADD;
    if (name == "Num -" || name == "Numpad -") return gdx::Input::Keys::NUMPAD_SUBTRACT;
    if (name == "Numpad Enter") return gdx::Input::Keys::NUMPAD_ENTER;

    // Numpad 0..9 exact GDX toString output.
    if (name.size() == 8 && name.substr(0, 7) == "Numpad " &&
        name[7] >= '0' && name[7] <= '9') {
        return gdx::Input::Keys::NUMPAD_0 + (name[7] - '0');
    }

    // Shift/Ctrl/Alt exact GDX toString outputs.
    if (name == "L-Shift") return gdx::Input::Keys::SHIFT_LEFT;
    if (name == "R-Shift") return gdx::Input::Keys::SHIFT_RIGHT;
    if (name == "L-Ctrl") return gdx::Input::Keys::CONTROL_LEFT;
    if (name == "R-Ctrl") return gdx::Input::Keys::CONTROL_RIGHT;
    if (name == "L-Alt") return gdx::Input::Keys::ALT_LEFT;
    if (name == "R-Alt") return gdx::Input::Keys::ALT_RIGHT;

    // Case-sensitive check: gdx::Input::Keys::valueOf is case-insensitive and maps "esc"/"return",
    // whereas upstream GdxKeyCodeFixes.valueOf delegates to LibGDX Input.Keys.valueOf (case-sensitive).
    // For single characters, mapChar passes uppercase, so single ASCII letters/digits/punctuation match.
    const std::string nameStr(name);
    const int code = gdx::Input::Keys::valueOf(nameStr);
    if (code == gdx::Input::Keys::UNKNOWN) return -1;
    // Verify canonical GDX key name matches (except case for single char already handled).
    if (name.size() == 1) {
        const char ch = name[0];
        if (ch >= 'a' && ch <= 'z') return -1;
        return code;
    }
    const std::string canonical = gdx::Input::Keys::toString(code);
    if (canonical == nameStr) return code;
    return -1;
}

std::string keyCodeToString(int keyCode) {
    std::function<std::string(int)> fn;
    {
        std::lock_guard<std::mutex> lock(keyCodeFixState().mutex);
        fn = keyCodeFixState().hooks.toStringFn;
    }
    if (fn) return fn(keyCode);
    return defaultKeyCodeToString(keyCode);
}

int keyCodeValueOf(std::string_view name) {
    std::function<int(std::string_view)> fn;
    {
        std::lock_guard<std::mutex> lock(keyCodeFixState().mutex);
        fn = keyCodeFixState().hooks.valueOfFn;
    }
    if (fn) {
        const int res = fn(name);
        return res == kGdxKeyFixesUnknown ? -1 : res;
    }
    return defaultKeyCodeValueOf(name);
}

bool isAsciiLetter(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) != 0;
}

char toUpperAscii(char c) {
    return static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
}

char toLowerAscii(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

} // namespace

// Static constant instances matching companion object constants 1:1.
const KeyCharAndCode KeyCharAndCode::BACK = KeyCharAndCode(gdx::Input::Keys::BACK);
const KeyCharAndCode KeyCharAndCode::ESC = KeyCharAndCode(gdx::Input::Keys::ESCAPE);
const KeyCharAndCode KeyCharAndCode::RETURN = KeyCharAndCode(gdx::Input::Keys::ENTER);
const KeyCharAndCode KeyCharAndCode::NUMPAD_ENTER = KeyCharAndCode(gdx::Input::Keys::NUMPAD_ENTER);
const KeyCharAndCode KeyCharAndCode::SPACE = KeyCharAndCode(gdx::Input::Keys::SPACE);
const KeyCharAndCode KeyCharAndCode::DEL = KeyCharAndCode(kGdxKeyFixesDel);
const KeyCharAndCode KeyCharAndCode::TAB = KeyCharAndCode(gdx::Input::Keys::TAB);
const KeyCharAndCode KeyCharAndCode::UNKNOWN = KeyCharAndCode(gdx::Input::Keys::UNKNOWN);

KeyCharAndCode::KeyCharAndCode(char ch) {
    const KeyCharAndCode mapped = mapChar(ch);
    character = mapped.character;
    code = mapped.code;
}

std::string KeyCharAndCode::toString() const {
    if (*this == UNKNOWN) return "";
    if (character == '\0') return keyCodeToString(code);
    if (*this == ESC) return "ESC";
    if (static_cast<unsigned char>(character) < static_cast<unsigned char>(' ')) {
        return std::string("Ctrl-") + makeChar(toCode(character) + 64);
    }
    return std::string("\"") + character + "\"";
}

std::size_t KeyCharAndCode::hashCode() const noexcept {
    // Standard 31-multiplier hash combining char and code (mirrors Kotlin data class hashCode).
    const std::size_t h1 = static_cast<std::size_t>(static_cast<unsigned char>(character));
    const std::size_t h2 = static_cast<std::size_t>(code);
    return h1 * 31u + h2;
}

KeyCharAndCode KeyCharAndCode::ctrlFromCode(int keyCode) {
    const std::string name = keyCodeToString(keyCode);
    if (name.size() != 1 || !isAsciiLetter(name[0])) {
        return KeyCharAndCode('\0', keyCode);
    }
    return ctrl(name[0]);
}

KeyCharAndCode KeyCharAndCode::ascii(char ch) {
    return KeyCharAndCode(toLowerAscii(ch), 0);
}

KeyCharAndCode KeyCharAndCode::mapChar(char ch) {
    const std::string upper(1, toUpperAscii(ch));
    const int mappedCode = keyCodeValueOf(upper);
    if (mappedCode == -1) {
        return KeyCharAndCode(ch, 0);
    }
    return KeyCharAndCode('\0', mappedCode);
}

KeyCharAndCode KeyCharAndCode::parse(std::string_view text) {
    if (text.size() == 1) {
        // Any defined single byte character maps via KeyCharAndCode(char).
        return KeyCharAndCode(text[0]);
    }
    if (text.size() == 3 && text[0] == '"' && text[2] == '"') {
        return KeyCharAndCode(text[1]);
    }
    if (text.size() == 6 && text.substr(0, 5) == "Ctrl-") {
        return ctrl(text[5]);
    }
    if (text == "ESC") {
        return ESC;
    }
    const int parsedCode = keyCodeValueOf(text);
    if (parsedCode == -1 || parsedCode == kGdxKeyFixesUnknown) {
        return UNKNOWN;
    }
    return KeyCharAndCode(parsedCode);
}

nlohmann::json KeyCharAndCode::toJson() const {
    return Serializer::write(*this);
}

KeyCharAndCode KeyCharAndCode::fromJson(const nlohmann::json& j) {
    return Serializer::read(j);
}

nlohmann::json KeyCharAndCode::Serializer::write(const KeyCharAndCode& key) {
    return nlohmann::json(key.toString());
}

KeyCharAndCode KeyCharAndCode::Serializer::read(const nlohmann::json& jsonData) {
    if (jsonData.is_string()) {
        return parse(jsonData.get<std::string>());
    }
    if (jsonData.is_object() && jsonData.contains("value") && jsonData.at("value").is_string()) {
        return parse(jsonData.at("value").get<std::string>());
    }
    return UNKNOWN;
}

void KeyCharAndCode::setKeyCodeFixHooks(KeyCodeFixHooks hooks) {
    std::lock_guard<std::mutex> lock(keyCodeFixState().mutex);
    keyCodeFixState().hooks = std::move(hooks);
}

void KeyCharAndCode::resetKeyCodeFixHooks() {
    std::lock_guard<std::mutex> lock(keyCodeFixState().mutex);
    keyCodeFixState().hooks = {};
}

void KeyCharAndCode::registerJsonSerializer() {
    // nlohmann::json uses ADL to_json / from_json defined in this namespace.
}

void to_json(nlohmann::json& j, const KeyCharAndCode& key) {
    j = KeyCharAndCode::Serializer::write(key);
}

void from_json(const nlohmann::json& j, KeyCharAndCode& key) {
    key = KeyCharAndCode::Serializer::read(j);
}

} // namespace unciv::ui::components::input
