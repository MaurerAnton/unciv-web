#pragma once

#include "gdx/Scene2D.hpp"

#include <functional>

namespace unciv::ui::components::input {

/**
 * Factory and helper definitions for vetoing keyboard shortcut dispatchers during
 * recursive stage traversal.
 *
 * Mirrors `com.unciv.ui.components.input.KeyShortcutDispatcherVeto` 1:1.
 */
class KeyShortcutDispatcherVeto {
public:
    enum class DispatcherVetoResult {
        Accept,
        Skip,
        SkipWithChildren
    };

    /**
     * A callable testing for a given `associatedActor` whether its shortcuts should be
     * processed and whether the deep scan for child actors should continue.
     * `associatedActor == nullptr` means the dispatcher is `BaseScreen::globalShortcuts`.
     */
    using DispatcherVetoer = std::function<DispatcherVetoResult(const gdx::Actor* associatedActor)>;

    /** Factory callable producing a per-keypress [DispatcherVetoer] (or empty for default). */
    using DispatcherVetoerCreator = std::function<DispatcherVetoer()>;

    /** Default vetoer accepting every actor and global shortcut. */
    static const DispatcherVetoer& defaultDispatcherVetoer();

    /**
     * When a Popup ([activePopup]) is active, creates a [DispatcherVetoer] that disables
     * all shortcuts on actors outside the popup and also the global shortcuts on the screen itself.
     */
    static DispatcherVetoer createPopupBasedDispatcherVetoer(const gdx::Actor* activePopup);
    static DispatcherVetoer createPopupBasedDispatcherVetoer(const gdx::Actor& activePopup);

    /**
     * Return this from `BaseScreen::getShortcutDispatcherVetoer` for screens containing
     * a `TileGroupMap` so shortcut traversal skips its thousands of tile children.
     */
    static DispatcherVetoer createTileGroupMapDispatcherVetoer();

    /** Returns true if [actor] is [ancestor] or has [ancestor] in its parent chain. */
    static bool isDescendantOf(const gdx::Actor* actor, const gdx::Actor* ancestor);
};

/** Top-level aliases matching Kotlin `typealias DispatcherVetoer` and vetoer creator callbacks. */
using DispatcherVetoResult = KeyShortcutDispatcherVeto::DispatcherVetoResult;
using DispatcherVetoer = KeyShortcutDispatcherVeto::DispatcherVetoer;
using DispatcherVetoerCreator = KeyShortcutDispatcherVeto::DispatcherVetoerCreator;

} // namespace unciv::ui::components::input
