#pragma once

#include "gdx/Input.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::ui::components::input {

/*
 * For now, many combination keys cannot easily be expressed.
 * Pressing Ctrl-Letter will arrive as one event for Input::Keys::CONTROL_LEFT and one for the
 * ASCII control code point so Ctrl-R can be handled using KeyCharAndCode('\x12') or
 * KeyCharAndCode::ctrl('R').
 * Pressing Alt-Something likewise will fire once for Alt and once for the unmodified keys with no
 * indication Alt is held (exception: international keyboard AltGr combos).
 *
 * Note: KeyCharAndCode is an immutable value type suitable as an unordered_map/OrderedMap key.
 */

/**
 * Represents a key for use in an `InputListener::keyDown` handler.
 *
 * Example: `KeyCharAndCode('R')`, `KeyCharAndCode(gdx::Input::Keys::F1)`
 * Mirrors `com.unciv.ui.components.input.KeyCharAndCode`.
 */
struct KeyCharAndCode {
    /** Key character (`'\0'` when identified by keycode). Mirrors Kotlin `val char: Char`. */
    char character = '\0';
    /** LibGDX keycode (`0` when identified by character). Mirrors Kotlin `val code: Int`. */
    int code = 0;

    /** Default constructor producing `UNKNOWN` (`'\0'`, `0`). */
    constexpr KeyCharAndCode() = default;

    /** Primary constructor matching `KeyCharAndCode(val char: Char, val code: Int)`. */
    constexpr KeyCharAndCode(char ch, int keyCode) : character(ch), code(keyCode) {}

    /** Map keys from a Char - detects by keycode if one can be mapped, by character otherwise. */
    explicit KeyCharAndCode(char ch);

    /** Express keys that only have a keyCode like F1. */
    explicit constexpr KeyCharAndCode(int keyCode) : character('\0'), code(keyCode) {}

    /** Helper accessor matching Kotlin `char` field name without conflicting with C++ keyword. */
    constexpr char getChar() const { return character; }
    constexpr int getCode() const { return code; }

    /** Debug helper, also used for tooltips and serialization. */
    std::string toString() const;

    constexpr bool operator==(const KeyCharAndCode& other) const noexcept {
        return character == other.character && code == other.code;
    }
    constexpr bool operator!=(const KeyCharAndCode& other) const noexcept {
        return !(*this == other);
    }
    constexpr bool operator<(const KeyCharAndCode& other) const noexcept {
        return character != other.character ? character < other.character : code < other.code;
    }

    std::size_t hashCode() const noexcept;

    /** Serializes this key as its string representation (mirrors `KeyCharAndCode.Serializer`). */
    nlohmann::json toJson() const;

    /** Deserializes from a JSON string or legacy `{"value": "..."}` object. */
    static KeyCharAndCode fromJson(const nlohmann::json& j);

    // Convenience shortcuts for frequently used constants.
    /** Android back, assigns [ESC] automatically as well. */
    static const KeyCharAndCode BACK;
    /** Automatically assigned for [BACK] - please use that instead. */
    static const KeyCharAndCode ESC;
    /** Assigns [NUMPAD_ENTER] automatically as well. */
    static const KeyCharAndCode RETURN;
    /** Automatically assigned for [RETURN]. */
    static const KeyCharAndCode NUMPAD_ENTER;
    static const KeyCharAndCode SPACE;
    static const KeyCharAndCode DEL;
    static const KeyCharAndCode TAB;
    /** Guaranteed to be ignored by KeyShortcutDispatcher and never generated for an actual event. */
    static const KeyCharAndCode UNKNOWN;

    static constexpr int toCode(char c) noexcept {
        return static_cast<int>(static_cast<unsigned char>(c));
    }
    static constexpr char makeChar(int c) noexcept {
        return static_cast<char>(c);
    }

    /** Mini-factory for control codes - case insensitive. */
    static constexpr KeyCharAndCode ctrl(char letter) noexcept {
        return KeyCharAndCode(makeChar(toCode(letter) & 31), 0);
    }

    /** Mini-factory for control codes from keyCodes. */
    static KeyCharAndCode ctrlFromCode(int keyCode);

    /** Mini-factory for KeyCharAndCode values to be compared by character, not by code. */
    static KeyCharAndCode ascii(char ch);

    /** Factory maps a Char to a keyCode if possible, returns a Char-based instance otherwise. */
    static KeyCharAndCode mapChar(char ch);

    /**
     * Parse a human-readable representation into a KeyCharAndCode, inverse of `toString()`,
     * case-sensitive.
     *
     * Understands:
     * - Single characters or quoted single characters (double-quotes)
     * - Names as produced by `Input::Keys::toString(int)`, with fixes for DEL and BACKSPACE.
     * Unparseable input, including the empty string, results in `KeyCharAndCode::UNKNOWN`.
     */
    static KeyCharAndCode parse(std::string_view text);

    /**
     * Serializer facade mirroring `KeyCharAndCode.Serializer` for JSON read/write.
     */
    struct Serializer {
        static nlohmann::json write(const KeyCharAndCode& key);
        static KeyCharAndCode read(const nlohmann::json& jsonData);
    };

    /**
     * Optional hooks allowing `Scene2dExtensions::GdxKeyCodeFixes` to supply custom key-code
     * formatting/parsing once translated. Built-in defaults already match upstream
     * `GdxKeyCodeFixes` 1:1 (including `DEL`, `BACKSPACE`, `VirtualMouseButtonKeys`, and GDX keys).
     */
    struct KeyCodeFixHooks {
        std::function<std::string(int keyCode)> toStringFn;
        std::function<int(std::string_view name)> valueOfFn;
    };

    static void setKeyCodeFixHooks(KeyCodeFixHooks hooks);
    static void resetKeyCodeFixHooks();

    /** Registers `KeyCharAndCode` serializer hooks with `UncivJson` (idempotent). */
    static void registerJsonSerializer();
};

void to_json(nlohmann::json& j, const KeyCharAndCode& key);
void from_json(const nlohmann::json& j, KeyCharAndCode& key);

} // namespace unciv::ui::components::input

namespace std {

template <>
struct hash<unciv::ui::components::input::KeyCharAndCode> {
    std::size_t operator()(
        const unciv::ui::components::input::KeyCharAndCode& key) const noexcept {
        return key.hashCode();
    }
};

} // namespace std
