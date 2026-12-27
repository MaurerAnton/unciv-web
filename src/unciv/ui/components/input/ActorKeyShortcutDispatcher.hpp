#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"

#include <optional>

namespace unciv::ui::components::input {

class ActorAttachments;

/**
 * Simple subclass of [KeyShortcutDispatcher] for which all shortcut actions default to
 * activating the owning actor. Explicit actions are also supported via the base class overloads.
 *
 * Mirrors `com.unciv.ui.components.input.ActorKeyShortcutDispatcher`.
 */
class ActorKeyShortcutDispatcher : public KeyShortcutDispatcher {
public:
    using KeyShortcutDispatcher::add;

    gdx::Actor* actor = nullptr;
    ActivationAction action;

    void add(const KeyShortcut& shortcut);
    void add(const std::optional<KeyShortcut>& shortcut);
    void add(KeyboardBinding binding, int priority = 1);
    void add(const KeyCharAndCode& key);
    void add(const std::optional<KeyCharAndCode>& key);
    void add(char ch);
    void add(std::optional<char> ch);
    void add(int keyCode);
    void add(std::optional<int> keyCode);

    bool isActive() const override;

private:
    friend class ActorAttachments;
    explicit ActorKeyShortcutDispatcher(gdx::Actor* actorPtr);
};

} // namespace unciv::ui::components::input
