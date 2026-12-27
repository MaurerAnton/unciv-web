#include "unciv/ui/components/input/ActorAttachments.hpp"

#include "unciv/screenreader/ScreenReaderUi.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/SuppressiveActivationListener.hpp"

#include <algorithm>
#include <any>
#include <utility>

namespace unciv::ui::components::input {

namespace {

std::shared_ptr<screenreader::ScreenReaderSemantics> toScreenReaderSemantics(
    const ActorSemantics& src) {
    auto out = std::make_shared<screenreader::ScreenReaderSemantics>();
    out->label = src.label;
    out->defaultLabel = src.defaultLabel;
    out->focusable = src.focusable;
    out->hidden = src.hidden;
    out->value = src.value;
    out->checked = src.checked;
    out->selected = src.selected;
    out->expanded = src.expanded;
    out->adjust = src.adjust;
    out->spokenText = src.spokenText;
    return out;
}

} // namespace

ActorAttachments::ActorAttachments(gdx::Actor& actorRef)
    : keyShortcuts(&actorRef) {}

std::shared_ptr<ActorAttachments> ActorAttachments::getOrNull(const gdx::Actor& actor) {
    const std::any& obj = actor.getUserObject();
    if (!obj.has_value()) {
        return nullptr;
    }
    if (const auto* ptr = std::any_cast<std::shared_ptr<ActorAttachments>>(&obj)) {
        return *ptr;
    }
    return nullptr;
}

std::shared_ptr<ActorAttachments> ActorAttachments::getOrNull(const gdx::Actor* actor) {
    if (actor == nullptr) {
        return nullptr;
    }
    return getOrNull(*actor);
}

std::shared_ptr<ActorAttachments> ActorAttachments::get(gdx::Actor& actor) {
    if (auto existing = getOrNull(actor)) {
        return existing;
    }
    std::shared_ptr<ActorAttachments> created(new ActorAttachments(actor));
    actor.setUserObject(created);
    return created;
}

void ActorAttachments::registerScreenReaderBridge() {
    screenreader::ScreenReaderUi::setSemanticsProvider(
        [](const gdx::Actor* actor) -> std::shared_ptr<screenreader::ScreenReaderSemantics> {
            const auto attachments = ActorAttachments::getOrNull(actor);
            if (!attachments || !attachments->semantics()) {
                return nullptr;
            }
            return toScreenReaderSemantics(*attachments->semantics());
        });

    screenreader::ScreenReaderUi::setActivationProviders(
        [](const gdx::Actor* actor) -> bool {
            const auto attachments = ActorAttachments::getOrNull(actor);
            return attachments && attachments->activationActions() != nullptr;
        },
        [](gdx::Actor* actor) -> bool {
            if (actor == nullptr) {
                return false;
            }
            // Fully qualified: unqualified lookup would find the non-static member
            // ActorAttachments::activate(ActivationTypes) instead of the free function.
            return ::unciv::ui::components::input::activate(*actor, ActivationTypes::Tap);
        });
}

ActorSemantics& ActorAttachments::getOrCreateSemantics() {
    if (!semantics_) {
        semantics_ = std::make_shared<ActorSemantics>();
    }
    return *semantics_;
}

bool ActorAttachments::activate(ActivationTypes type) {
    if (!activationActions_) {
        return false;
    }
    gdx::Actor* owner = actor();
    if (owner != nullptr && isActorDisabled(*owner)) {
        return false; // Skip if disabled.
    }
    return activationActions_->activate(type);
}

void ActorAttachments::addActivationAction(
    ActivationTypes type,
    const models::UncivSound& sound,
    bool noEquivalence,
    ActivationAction action,
    bool allowEventPropagation,
    float halfTapSquareSize
) {
    gdx::Actor* owner = actor();
    if (!activationActions_) {
        activationActions_ = std::make_shared<ActivationActionMap>();
    } else if (activationListener_ && owner != nullptr) {
        const auto& listeners = owner->getListeners();
        const bool isRegistered =
            std::find(listeners.begin(), listeners.end(), activationListener_) != listeners.end();
        if (!isRegistered) {
            // We think our listener should be active but it isn't - Actor.clearListeners() was called.
            // Decision: To keep existing code (which could have to call clearActivationActions otherwise),
            // we start over clearing any registered actions using that listener.
            owner->addListener(activationListener_);
            activationActions_->clearGestures();
        }
    }

    activationActions_->add(type, sound, noEquivalence, std::move(action));

    if (!ActivationTypesUtil::isGesture(type) || activationListener_ || owner == nullptr) {
        return;
    }
    if (allowEventPropagation) {
        activationListener_ = std::make_shared<ActivationListener>(halfTapSquareSize);
    } else {
        activationListener_ = std::make_shared<SuppressiveActivationListener>(halfTapSquareSize);
    }
    owner->addListener(activationListener_);
}

void ActorAttachments::clearActivationActions(ActivationTypes type, bool noEquivalence) {
    if (!activationActions_) {
        return;
    }
    activationActions_->clear(type, noEquivalence);
    if (!activationListener_ || activationActions_->isNotEmpty()) {
        return;
    }
    if (gdx::Actor* owner = actor()) {
        owner->removeListener(activationListener_);
    }
    activationListener_.reset();
}

void ActorAttachments::reloadSettings() {
    if (activationListener_) {
        activationListener_->reloadSettings();
    }
}

} // namespace unciv::ui::components::input
