#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcherVeto.hpp"

#include <functional>
#include <vector>

namespace unciv::ui::components::input {

/**
 * Scene2D `InputListener` that resolves keyboard shortcuts across a stage's actor tree and an
 * optional global [KeyShortcutDispatcher], honoring two-step vetoing via [DispatcherVetoerCreator].
 *
 * Mirrors `com.unciv.ui.components.input.KeyShortcutListener`.
 */
class KeyShortcutListener : public gdx::InputListener {
public:
    /** Lazy actor source mirroring Kotlin's `Sequence<Actor>` (e.g. `stage.actors.asSequence()`). */
    using ActorSupplier = std::function<std::vector<gdx::Actor*>()>;

    KeyShortcutListener(
        ActorSupplier actorsSupplier,
        KeyShortcutDispatcher* additionalShortcuts = nullptr,
        DispatcherVetoerCreator dispatcherVetoerCreator = {});

    KeyShortcutListener(
        std::vector<gdx::Actor*> actors,
        KeyShortcutDispatcher* additionalShortcuts = nullptr,
        DispatcherVetoerCreator dispatcherVetoerCreator = {});

    bool keyDown(gdx::InputEvent& event, int keycode) override;

    /** Nullable pointer overload mirroring Kotlin `keyDown(event: InputEvent?, keycode: Int)`. */
    bool keyDown(gdx::InputEvent* event, int keycode);

private:
    bool activate(const KeyCharAndCode& key, const DispatcherVetoer& dispatcherVetoer);

    ActorSupplier actorsSupplier_;
    KeyShortcutDispatcher* additionalShortcuts_ = nullptr;
    DispatcherVetoerCreator dispatcherVetoerCreator_;
};

} // namespace unciv::ui::components::input
