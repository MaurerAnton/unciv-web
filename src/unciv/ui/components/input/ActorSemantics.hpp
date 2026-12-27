#pragma once

#include "gdx/Scene2D.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace unciv::ui::components::input {

/**
 * What an [gdx::Actor] means, for players who cannot see it: the "semantics" of other UI toolkits,
 * e.g. Android or Flutter.
 *
 * Stored in [ActorAttachments], and only allocated where UI building code has something to say.
 * Set using `semantics(...)`. Nothing here is needed for widgets that show plain text: that text
 * already is their label.
 *
 * Mirrors `com.unciv.ui.components.input.ActorSemantics` 1:1.
 */
class ActorSemantics {
public:
    /** What this is, as you'd say it: "Close", "Gold", "Difficulty". Untranslated. */
    std::optional<std::string> label = std::nullopt;

    /**
     * Like [label], but only used when the actor shows no text of its own.
     * Actors with a [KeyboardBinding] get this from its label automatically.
     */
    std::optional<std::string> defaultLabel = std::nullopt;

    /**
     * Can the player move the focus here?
     * - `std::nullopt`: decided by type - buttons and other controls, and anything with an activation action.
     * - `true`: yes, and it is one single stop: nothing inside is offered separately.
     * - `false`: no, but its children still may be.
     */
    std::optional<bool> focusable = std::nullopt;

    /** Leaves out this actor and everything inside: for decoration, or for what cannot be used one control at a time, like maps. */
    bool hidden = false;

    /** The current value, for actors that have one in addition to a [label]. Must already be translated. */
    std::function<std::string()> value = nullptr;

    /** The current state, if this is an on/off switch that is not a CheckBox. */
    std::function<bool()> checked = nullptr;

    /** Whether this is the chosen one of several alternatives, e.g. tabs. */
    std::function<bool()> selected = nullptr;

    /** For something that shows or hides more content below it: whether that is shown. */
    std::function<bool()> expanded = nullptr;

    /** How to change a value stepwise, `1` for up and `-1` for down. */
    std::function<void(int direction)> adjust = nullptr;

    /** Replaces everything that would otherwise be spoken. Must already be translated. */
    std::function<std::string()> spokenText = nullptr;

    ActorSemantics() = default;
};

/** Returns the [ActorSemantics] attached to [actor], or `nullptr` if none has been created. */
ActorSemantics* semanticsOrNull(const gdx::Actor& actor);
ActorSemantics* semanticsOrNull(const gdx::Actor* actor);

/**
 * Applies non-empty fields to [actor]'s [ActorSemantics] (creating attachments/semantics if needed).
 * Mirrors `fun <T : Actor> T.semantics(...)`.
 */
void applySemantics(
    gdx::Actor& actor,
    const std::optional<std::string>& label = std::nullopt,
    std::optional<bool> focusable = std::nullopt,
    std::optional<bool> hidden = std::nullopt,
    std::function<std::string()> value = nullptr,
    std::function<bool()> checked = nullptr,
    std::function<bool()> selected = nullptr,
    std::function<bool()> expanded = nullptr,
    std::function<void(int direction)> adjust = nullptr,
    std::function<std::string()> spokenText = nullptr
);

/**
 * Describes [actor] to screen readers - see [ActorSemantics] for the individual fields.
 * Can be called repeatedly; parameters left out keep what was set before.
 *
 * @return Reference to [actor] to allow chaining.
 */
template <typename T>
T& semantics(
    T& actor,
    const std::optional<std::string>& label = std::nullopt,
    std::optional<bool> focusable = std::nullopt,
    std::optional<bool> hidden = std::nullopt,
    std::function<std::string()> value = nullptr,
    std::function<bool()> checked = nullptr,
    std::function<bool()> selected = nullptr,
    std::function<bool()> expanded = nullptr,
    std::function<void(int direction)> adjust = nullptr,
    std::function<std::string()> spokenText = nullptr
) {
    applySemantics(
        actor,
        label,
        focusable,
        hidden,
        std::move(value),
        std::move(checked),
        std::move(selected),
        std::move(expanded),
        std::move(adjust),
        std::move(spokenText)
    );
    return actor;
}

/** Shared-pointer overload of `semantics(...)` returning the same `std::shared_ptr<T>` for chaining. */
template <typename T>
std::shared_ptr<T> semantics(
    std::shared_ptr<T> actor,
    const std::optional<std::string>& label = std::nullopt,
    std::optional<bool> focusable = std::nullopt,
    std::optional<bool> hidden = std::nullopt,
    std::function<std::string()> value = nullptr,
    std::function<bool()> checked = nullptr,
    std::function<bool()> selected = nullptr,
    std::function<bool()> expanded = nullptr,
    std::function<void(int direction)> adjust = nullptr,
    std::function<std::string()> spokenText = nullptr
) {
    if (actor) {
        applySemantics(
            *actor,
            label,
            focusable,
            hidden,
            std::move(value),
            std::move(checked),
            std::move(selected),
            std::move(expanded),
            std::move(adjust),
            std::move(spokenText)
        );
    }
    return actor;
}

} // namespace unciv::ui::components::input
