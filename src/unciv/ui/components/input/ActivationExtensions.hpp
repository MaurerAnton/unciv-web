#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/ui/components/input/ActivationActionMap.hpp"
#include "unciv/ui/components/input/ActivationTypes.hpp"
#include "unciv/ui/components/input/ActorKeyShortcutDispatcher.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcherVeto.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"

#include <functional>

namespace unciv::ui::components::input {

/** Bridge hook allowing `UncivTooltip::addTooltip(actor, binding)` to attach tooltips once translated. */
using BindingTooltipHook = std::function<void(gdx::Actor& actor, KeyboardBinding binding)>;

void setBindingTooltipHook(BindingTooltipHook hook);
void resetBindingTooltipHook();

/** Used to check whether [actor] is currently disabled (Button, TextField, or Slider). */
bool isActorDisabled(const gdx::Actor& actor);

/** Used to stop activation events if this returns `false` (visible and not disabled). */
bool isActive(const gdx::Actor& actor);
bool isActive(const gdx::Actor* actor);

/** Routes activation events from the listener to [ActorAttachments]. */
bool activate(gdx::Actor& actor, ActivationTypes type = ActivationTypes::Tap);
bool activate(gdx::Actor* actor, ActivationTypes type = ActivationTypes::Tap);

/**
 * Accesses the shortcut dispatcher for [actor] (creates one if the actor has none).
 * Shortcuts added with handlers are routed directly; those without are routed to `onActivation`
 * with type `ActivationTypes::Keystroke`.
 */
ActorKeyShortcutDispatcher& keyShortcuts(gdx::Actor& actor);

/**
 * Routes input events of [type] to [action].
 * Will also be activated for events equivalent to [type] unless [noEquivalence] is true.
 * [sound] is played concurrently on activation unless `UncivSound::Silent`.
 * Note: [allowEventPropagation] and [halfTapSquareSize] are only used the first time any
 * gesture activation is attached to this actor.
 */
gdx::Actor& onActivation(
    gdx::Actor& actor,
    ActivationTypes type,
    const unciv::models::UncivSound& sound,
    bool noEquivalence,
    bool allowEventPropagation,
    float halfTapSquareSize,
    ActivationAction action);

gdx::Actor& onActivation(
    gdx::Actor& actor,
    ActivationTypes type,
    const unciv::models::UncivSound& sound,
    ActivationAction action);

gdx::Actor& onActivation(
    gdx::Actor& actor,
    ActivationTypes type,
    ActivationAction action);

/**
 * Assigns an activation handler to [actor] reacting to clicks and [binding].
 * Attaches a tooltip via the tooltip hook and sets `ActorSemantics::defaultLabel` to the binding's label.
 */
gdx::Actor& onActivation(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    KeyboardBinding binding,
    ActivationAction action);

gdx::Actor& onActivation(
    gdx::Actor& actor,
    KeyboardBinding binding,
    ActivationAction action);

/** Routes clicks and keyboard shortcuts to [action] with [sound]. */
gdx::Actor& onActivation(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action);

/** Routes clicks and keyboard shortcuts to [action] with `UncivSound::Click`. */
gdx::Actor& onActivation(
    gdx::Actor& actor,
    ActivationAction action);

/** Routes clicks to [action], ignoring keyboard shortcuts. */
gdx::Actor& onClick(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action);

gdx::Actor& onClick(
    gdx::Actor& actor,
    ActivationAction action);

/** Routes clicks to [action], ignoring keyboard shortcuts and suppressing event propagation. */
gdx::Actor& onClickSuppressive(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action);

gdx::Actor& onClickSuppressive(
    gdx::Actor& actor,
    ActivationAction action);

/** Routes double-clicks to [action]. */
gdx::Actor& onDoubleClick(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action);

gdx::Actor& onDoubleClick(
    gdx::Actor& actor,
    ActivationAction action);

/** Routes right-clicks and long-presses to [action]. */
gdx::Actor& onRightClick(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action);

gdx::Actor& onRightClick(
    gdx::Actor& actor,
    ActivationAction action);

/** Routes long-presses (but not right-clicks) to [action]. */
gdx::Actor& onLongPress(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action);

gdx::Actor& onLongPress(
    gdx::Actor& actor,
    ActivationAction action);

/**
 * Clears activation actions for a specific [type], and if [noEquivalence] is false,
 * also clears its equivalent types.
 */
void clearActivationActions(
    gdx::Actor& actor,
    ActivationTypes type,
    bool noEquivalence = true);

/**
 * Installs a shortcut dispatcher listener on [stage]. It activates all actions associated with
 * the pressed key in [additionalShortcuts] (if non-null) and all actors in the stage recursively.
 */
void installShortcutDispatcher(
    gdx::Stage& stage,
    KeyShortcutDispatcher* additionalShortcuts = nullptr,
    DispatcherVetoerCreator dispatcherVetoerCreator = {});

/** Attaches a `ChangeListener` to [actor] and routes its changed event to [action]. */
gdx::Actor& onChange(
    gdx::Actor& actor,
    std::function<void(gdx::ChangeEvent*)> action);

} // namespace unciv::ui::components::input
