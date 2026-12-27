#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/ui/components/input/ActivationActionMap.hpp"
#include "unciv/ui/components/input/ActivationListener.hpp"
#include "unciv/ui/components/input/ActivationTypes.hpp"
#include "unciv/ui/components/input/ActorKeyShortcutDispatcher.hpp"
#include "unciv/ui/components/input/ActorSemantics.hpp"

#include <memory>

namespace unciv::ui::components::input {

/**
 * Per-actor attachment bundle stored in `gdx::Actor::userObject`, holding screen-reader
 * [ActorSemantics], [ActivationActionMap], gesture [ActivationListener], and
 * [ActorKeyShortcutDispatcher].
 *
 * Mirrors `com.unciv.ui.components.input.ActorAttachments` 1:1.
 */
class ActorAttachments {
public:
    /** Returns the attached `ActorAttachments`, or `nullptr` if none has been attached yet. */
    static std::shared_ptr<ActorAttachments> getOrNull(const gdx::Actor& actor);
    static std::shared_ptr<ActorAttachments> getOrNull(const gdx::Actor* actor);

    /** Returns the attached `ActorAttachments`, creating and storing it in `actor.userObject` if absent. */
    static std::shared_ptr<ActorAttachments> get(gdx::Actor& actor);

    /**
     * Registers `ActorAttachments` as the semantics and activation bridge provider
     * in `unciv::screenreader::ScreenReaderUi`. Safe to call multiple times (idempotent).
     */
    static void registerScreenReaderBridge();

    /**
     * Keyboard dispatcher for the [actor] this is attached to.
     *
     * Routing goes `KeyShortcutListener` -> `ActorKeyShortcutDispatcher` -> `ActivationActionMap`:
     * shortcuts registered with an explicit action bypass `ActivationActionMap` (silent), while
     * shortcuts added without an explicit action route through `ActivationActionMap` with
     * `ActivationTypes` equivalence to tap/click and default Click sound.
     */
    ActorKeyShortcutDispatcher keyShortcuts;

    gdx::Actor* actor() const noexcept { return keyShortcuts.actor; }

    /** What this actor means to a screen reader, `nullptr` if its text says it all. */
    const std::shared_ptr<ActorSemantics>& semantics() const noexcept { return semantics_; }

    /** Lazily creates and returns this actor's [ActorSemantics]. */
    ActorSemantics& getOrCreateSemantics();

    /** Registered activation actions map, or `nullptr` if no activation actions have been added. */
    const std::shared_ptr<ActivationActionMap>& activationActions() const noexcept {
        return activationActions_;
    }
    std::shared_ptr<ActivationActionMap>& activationActions() noexcept {
        return activationActions_;
    }

    bool activate(ActivationTypes type);

    void addActivationAction(
        ActivationTypes type,
        const models::UncivSound& sound = models::UncivSound::Click,
        bool noEquivalence = false,
        ActivationAction action = nullptr,
        bool allowEventPropagation = true,
        float halfTapSquareSize = Constants::DEFAULT_HALF_TAP_SQUARE_SIZE
    );

    void clearActivationActions(ActivationTypes type, bool noEquivalence = true);

    void reloadSettings();

private:
    explicit ActorAttachments(gdx::Actor& actorRef);

    std::shared_ptr<ActorSemantics> semantics_;
    std::shared_ptr<ActivationActionMap> activationActions_;
    std::shared_ptr<ActivationListener> activationListener_;
};

} // namespace unciv::ui::components::input
