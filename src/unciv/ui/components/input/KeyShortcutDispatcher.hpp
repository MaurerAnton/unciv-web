#pragma once

#include "unciv/ui/components/input/ActivationActionMap.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"

#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::components::input {

/**
 * Stores keyboard shortcuts (hardcoded keys or abstract [KeyboardBinding]s) and resolves
 * highest-priority actions when a key is pressed.
 *
 * Mirrors `com.unciv.ui.components.input.KeyShortcutDispatcher`.
 */
class KeyShortcutDispatcher {
public:
    /**
     * @param binding  The abstract [KeyboardBinding] bound to an action
     * @param key      The hardcoded key bound to an action (used when binding == KeyboardBinding::None)
     * @param priority Used by [Resolver] - only actions bound to the incoming key with the highest priority run
     */
    struct KeyShortcut {
        KeyboardBinding binding = KeyboardBinding::None;
        KeyCharAndCode key{};
        int priority = 0;

        constexpr KeyShortcut() = default;
        constexpr KeyShortcut(
            KeyboardBinding bindingValue,
            KeyCharAndCode keyValue,
            int priorityValue = 0)
            : binding(bindingValue), key(keyValue), priority(priorityValue) {}

        /** Debug helper mirroring `override fun toString()`. */
        std::string toString() const;

        /** Resolves the effective key (looking up `KeyboardBindings` unless `binding == None`). */
        KeyCharAndCode getRealKey() const;

        /**
         * Bindings still on their default key (user-untouched) are prioritized 1 level below
         * unique, user-customized bindings.
         */
        int getRealPriority() const;

        constexpr bool operator==(const KeyShortcut& other) const noexcept {
            return binding == other.binding && key == other.key && priority == other.priority;
        }
        constexpr bool operator!=(const KeyShortcut& other) const noexcept {
            return !(*this == other);
        }
    };

    /**
     * Given that several different shortcuts could be mapped to the same key,
     * decides what will actually happen when the key is pressed.
     */
    class Resolver {
    public:
        KeyCharAndCode key;
        std::vector<ActivationAction> triggeredActions;

        explicit Resolver(KeyCharAndCode keyValue) : key(keyValue) {}

        void updateFor(const KeyShortcutDispatcher& dispatcher);

    private:
        int priority_ = std::numeric_limits<int>::min();
    };

    KeyShortcutDispatcher() = default;
    virtual ~KeyShortcutDispatcher() = default;

    void clear();

    void add(const KeyShortcut& shortcut, ActivationAction action);
    void add(const std::optional<KeyShortcut>& shortcut, ActivationAction action);

    void add(KeyboardBinding binding, int priority, ActivationAction action);
    void add(KeyboardBinding binding, ActivationAction action);

    void add(const KeyCharAndCode& key, ActivationAction action);
    void add(const std::optional<KeyCharAndCode>& key, ActivationAction action);

    void add(char ch, ActivationAction action);
    void add(std::optional<char> ch, ActivationAction action);

    void add(int keyCode, ActivationAction action);
    void add(std::optional<int> keyCode, ActivationAction action);

    /** Mirrors `operator fun contains(key: KeyCharAndCode)`. */
    bool contains(const KeyCharAndCode& key) const;

    virtual bool isActive() const { return true; }

private:
    struct ShortcutAction {
        KeyShortcut shortcut;
        ActivationAction action;
    };

    std::vector<ShortcutAction> shortcuts_;
};

} // namespace unciv::ui::components::input
