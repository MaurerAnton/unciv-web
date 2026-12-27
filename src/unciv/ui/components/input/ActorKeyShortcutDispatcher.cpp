#include "unciv/ui/components/input/ActorKeyShortcutDispatcher.hpp"

#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ActivationTypes.hpp"

namespace unciv::ui::components::input {

ActorKeyShortcutDispatcher::ActorKeyShortcutDispatcher(gdx::Actor* actorPtr)
    : actor(actorPtr),
      action([actorPtr]() {
          if (actorPtr) {
              activate(*actorPtr, ActivationTypes::Keystroke);
          }
      }) {}

void ActorKeyShortcutDispatcher::add(const KeyShortcut& shortcut) {
    KeyShortcutDispatcher::add(shortcut, action);
}

void ActorKeyShortcutDispatcher::add(const std::optional<KeyShortcut>& shortcut) {
    KeyShortcutDispatcher::add(shortcut, action);
}

void ActorKeyShortcutDispatcher::add(KeyboardBinding binding, int priority) {
    KeyShortcutDispatcher::add(binding, priority, action);
}

void ActorKeyShortcutDispatcher::add(const KeyCharAndCode& key) {
    KeyShortcutDispatcher::add(key, action);
}

void ActorKeyShortcutDispatcher::add(const std::optional<KeyCharAndCode>& key) {
    KeyShortcutDispatcher::add(key, action);
}

void ActorKeyShortcutDispatcher::add(char ch) {
    KeyShortcutDispatcher::add(ch, action);
}

void ActorKeyShortcutDispatcher::add(std::optional<char> ch) {
    KeyShortcutDispatcher::add(ch, action);
}

void ActorKeyShortcutDispatcher::add(int keyCode) {
    KeyShortcutDispatcher::add(keyCode, action);
}

void ActorKeyShortcutDispatcher::add(std::optional<int> keyCode) {
    KeyShortcutDispatcher::add(keyCode, action);
}

bool ActorKeyShortcutDispatcher::isActive() const {
    return actor != nullptr && unciv::ui::components::input::isActive(*actor);
}

} // namespace unciv::ui::components::input
