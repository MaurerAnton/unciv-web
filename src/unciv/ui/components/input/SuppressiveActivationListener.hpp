#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/input/ActivationListener.hpp"
#include "unciv/ui/components/input/ActivationTypes.hpp"

namespace unciv::ui::components::input {

/**
 * An [ActivationListener] that stops touchDown event propagation when the actor has
 * an active gesture action registered for the pressed mouse/touch button.
 *
 * Mirrors `com.unciv.ui.components.input.SuppressiveActivationListener` 1:1.
 */
class SuppressiveActivationListener : public ActivationListener {
public:
    explicit SuppressiveActivationListener(
        float halfTapSquareSize = Constants::DEFAULT_HALF_TAP_SQUARE_SIZE);
    ~SuppressiveActivationListener() override = default;

    /**
     * Stops [event] propagation if [event->listenerActor] can be activated by any
     * gesture type bound to [button]. Mirrors Kotlin `override fun touchDown(...)`.
     */
    void onTouchDown(gdx::InputEvent* event, float x, float y, int pointer, int button) override;

private:
    bool canBeActivated(const gdx::Actor& actor, ActivationTypes type) const;
};

} // namespace unciv::ui::components::input
