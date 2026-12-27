#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"

#include "unciv/ui/components/input/KeyboardBindings.hpp"

#include <algorithm>

namespace unciv::ui::components::input {

//region KeyShortcut

std::string KeyShortcutDispatcher::KeyShortcut::toString() const {
    if (KeyboardBindingUtil::hidden(binding)) {
        return key.toString() + "@" + std::to_string(priority);
    }
    return KeyboardBindingUtil::toString(binding) + "@" + std::to_string(priority);
}

KeyCharAndCode KeyShortcutDispatcher::KeyShortcut::getRealKey() const {
    if (binding == KeyboardBinding::None) {
        return key;
    }
    return KeyboardBindings::getGlobal(binding);
}

int KeyShortcutDispatcher::KeyShortcut::getRealPriority() const {
    // Bindings with the default key (user-untouched) are less prioritized than unique, user-set bindings.
    if (binding != KeyboardBinding::None &&
        KeyboardBindings::getGlobal(binding) == KeyboardBindingUtil::defaultKey(binding)) {
        return priority - 1;
    }
    return priority;
}

//endregion

//region KeyShortcutDispatcher

void KeyShortcutDispatcher::clear() {
    shortcuts_.clear();
}

void KeyShortcutDispatcher::add(const KeyShortcut& shortcut, ActivationAction action) {
    if (!action) return;
    shortcuts_.erase(
        std::remove_if(
            shortcuts_.begin(),
            shortcuts_.end(),
            [&shortcut](const ShortcutAction& entry) { return entry.shortcut == shortcut; }),
        shortcuts_.end());
    shortcuts_.push_back(ShortcutAction{shortcut, std::move(action)});
}

void KeyShortcutDispatcher::add(const std::optional<KeyShortcut>& shortcut, ActivationAction action) {
    if (!shortcut.has_value() || !action) return;
    add(*shortcut, std::move(action));
}

void KeyShortcutDispatcher::add(KeyboardBinding binding, int priority, ActivationAction action) {
    add(KeyShortcut(binding, KeyCharAndCode::UNKNOWN, priority), std::move(action));
}

void KeyShortcutDispatcher::add(KeyboardBinding binding, ActivationAction action) {
    add(binding, 1, std::move(action));
}

void KeyShortcutDispatcher::add(const KeyCharAndCode& key, ActivationAction action) {
    add(KeyShortcut(KeyboardBinding::None, key), std::move(action));
}

void KeyShortcutDispatcher::add(
    const std::optional<KeyCharAndCode>& key, ActivationAction action) {
    if (!key.has_value()) return;
    add(*key, std::move(action));
}

void KeyShortcutDispatcher::add(char ch, ActivationAction action) {
    add(KeyCharAndCode(ch), std::move(action));
}

void KeyShortcutDispatcher::add(std::optional<char> ch, ActivationAction action) {
    if (!ch.has_value()) return;
    add(*ch, std::move(action));
}

void KeyShortcutDispatcher::add(int keyCode, ActivationAction action) {
    add(KeyCharAndCode(keyCode), std::move(action));
}

void KeyShortcutDispatcher::add(std::optional<int> keyCode, ActivationAction action) {
    if (!keyCode.has_value()) return;
    add(*keyCode, std::move(action));
}

bool KeyShortcutDispatcher::contains(const KeyCharAndCode& key) const {
    return std::any_of(
        shortcuts_.begin(),
        shortcuts_.end(),
        [&key](const ShortcutAction& entry) { return key == entry.shortcut.getRealKey(); });
}

//endregion

//region Resolver

void KeyShortcutDispatcher::Resolver::updateFor(const KeyShortcutDispatcher& dispatcher) {
    if (!dispatcher.isActive()) return;

    for (const auto& entry : dispatcher.shortcuts_) {
        if (entry.shortcut.getRealKey() != key) continue;
        const int shortcutPriority = entry.shortcut.getRealPriority();
        // Always take the highest priority action; if several share the same priority, run all of them.
        if (shortcutPriority < priority_) continue;
        if (shortcutPriority > priority_) {
            priority_ = shortcutPriority;
            triggeredActions.clear();
        }
        triggeredActions.push_back(entry.action);
    }
}

//endregion

} // namespace unciv::ui::components::input
