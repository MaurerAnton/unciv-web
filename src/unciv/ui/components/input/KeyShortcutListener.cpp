#include "unciv/ui/components/input/KeyShortcutListener.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Input.hpp"
#include "unciv/ui/components/input/ActorAttachments.hpp"
#include "unciv/ui/components/input/ActorKeyShortcutDispatcher.hpp"

#include <deque>
#include <utility>

namespace unciv::ui::components::input {

namespace {

bool isControlKeyPressed() {
    if (!gdx::Gdx::isInitialized()) return false;
    const auto& input = gdx::Gdx::input();
    return input.isKeyPressed(gdx::Input::Keys::CONTROL_LEFT) ||
           input.isKeyPressed(gdx::Input::Keys::CONTROL_RIGHT);
}

} // namespace

KeyShortcutListener::KeyShortcutListener(
    ActorSupplier actorsSupplier,
    KeyShortcutDispatcher* additionalShortcuts,
    DispatcherVetoerCreator dispatcherVetoerCreator)
    : actorsSupplier_(std::move(actorsSupplier)),
      additionalShortcuts_(additionalShortcuts),
      dispatcherVetoerCreator_(std::move(dispatcherVetoerCreator)) {}

KeyShortcutListener::KeyShortcutListener(
    std::vector<gdx::Actor*> actors,
    KeyShortcutDispatcher* additionalShortcuts,
    DispatcherVetoerCreator dispatcherVetoerCreator)
    : actorsSupplier_([captured = std::move(actors)]() { return captured; }),
      additionalShortcuts_(additionalShortcuts),
      dispatcherVetoerCreator_(std::move(dispatcherVetoerCreator)) {}

bool KeyShortcutListener::keyDown(gdx::InputEvent& event, int keycode) {
    return keyDown(&event, keycode);
}

bool KeyShortcutListener::keyDown(gdx::InputEvent* event, int /*keycode*/) {
    KeyCharAndCode key = KeyCharAndCode::UNKNOWN;
    if (event != nullptr) {
        if (isControlKeyPressed()) {
            key = KeyCharAndCode::ctrlFromCode(event->keyCode);
        } else {
            key = KeyCharAndCode(event->keyCode);
        }
    }
    if (key == KeyCharAndCode::UNKNOWN) return false;

    DispatcherVetoer dispatcherVetoer;
    if (dispatcherVetoerCreator_) {
        dispatcherVetoer = dispatcherVetoerCreator_();
    }
    if (!dispatcherVetoer) {
        dispatcherVetoer = KeyShortcutDispatcherVeto::defaultDispatcherVetoer();
    }

    if (activate(key, dispatcherVetoer)) {
        return true;
    }

    // Make both Enter keys equivalent.
    if ((key == KeyCharAndCode::NUMPAD_ENTER && activate(KeyCharAndCode::RETURN, dispatcherVetoer)) ||
        (key == KeyCharAndCode::RETURN && activate(KeyCharAndCode::NUMPAD_ENTER, dispatcherVetoer))) {
        return true;
    }
    // Likewise always match Back to ESC.
    if ((key == KeyCharAndCode::ESC && activate(KeyCharAndCode::BACK, dispatcherVetoer)) ||
        (key == KeyCharAndCode::BACK && activate(KeyCharAndCode::ESC, dispatcherVetoer))) {
        return true;
    }

    return false;
}

bool KeyShortcutListener::activate(
    const KeyCharAndCode& key, const DispatcherVetoer& dispatcherVetoer) {
    KeyShortcutDispatcher::Resolver shortcutResolver(key);
    std::deque<gdx::Actor*> pendingActors;
    if (actorsSupplier_) {
        for (gdx::Actor* actor : actorsSupplier_()) {
            if (actor) pendingActors.push_back(actor);
        }
    }

    if (additionalShortcuts_ != nullptr &&
        dispatcherVetoer(nullptr) == DispatcherVetoResult::Accept) {
        shortcutResolver.updateFor(*additionalShortcuts_);
    }

    while (!pendingActors.empty()) {
        gdx::Actor* actor = pendingActors.front();
        pendingActors.pop_front();
        if (!actor) continue;

        auto attachments = ActorAttachments::getOrNull(actor);
        ActorKeyShortcutDispatcher* shortcuts = attachments ? &attachments->keyShortcuts : nullptr;
        const DispatcherVetoResult vetoResult = dispatcherVetoer(actor);

        if (shortcuts != nullptr && vetoResult == DispatcherVetoResult::Accept) {
            shortcutResolver.updateFor(*shortcuts);
        }
        if (auto* group = dynamic_cast<gdx::Group*>(actor);
            group != nullptr && vetoResult != DispatcherVetoResult::SkipWithChildren) {
            for (const auto& child : group->getChildren()) {
                if (child) pendingActors.push_back(child.get());
            }
        }
    }

    for (const auto& action : shortcutResolver.triggeredActions) {
        if (action) action();
    }
    return !shortcutResolver.triggeredActions.empty();
}

} // namespace unciv::ui::components::input
