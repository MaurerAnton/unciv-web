#include "unciv/ui/components/input/SuppressiveActivationListener.hpp"

#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ActorAttachments.hpp"

namespace unciv::ui::components::input {

SuppressiveActivationListener::SuppressiveActivationListener(float halfTapSquareSize)
    : ActivationListener(halfTapSquareSize) {}

void SuppressiveActivationListener::onTouchDown(
    gdx::InputEvent* event, float x, float y, int pointer, int button) {
    (void)x;
    (void)y;
    (void)pointer;
    if (event == nullptr || event->listenerActor == nullptr) {
        return;
    }
    bool isInteractable = false;
    for (ActivationTypes type : ActivationTypesUtil::entries()) {
        if (ActivationTypesUtil::isGesture(type) &&
            ActivationTypesUtil::button(type) == button &&
            canBeActivated(*event->listenerActor, type)) {
            isInteractable = true;
            break;
        }
    }
    if (!isInteractable) {
        return;
    }
    event->stop();
}

bool SuppressiveActivationListener::canBeActivated(
    const gdx::Actor& actor, ActivationTypes type) const {
    const auto attachments = ActorAttachments::getOrNull(actor);
    if (!attachments) {
        return false;
    }
    const auto& actionsMap = attachments->activationActions();
    if (!actionsMap) {
        return false;
    }
    if (isActorDisabled(actor)) {
        return false;
    }
    const auto* actions = actionsMap->get(type);
    if (actions == nullptr) {
        return false;
    }
    return !actions->isEmpty();
}

} // namespace unciv::ui::components::input
