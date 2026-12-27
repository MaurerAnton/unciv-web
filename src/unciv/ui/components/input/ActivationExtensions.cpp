#include "unciv/ui/components/input/ActivationExtensions.hpp"

#include "unciv/ui/components/input/ActorAttachments.hpp"
#include "unciv/ui/components/input/ActorSemantics.hpp"
#include "unciv/ui/components/input/KeyShortcutListener.hpp"

#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::components::input {

namespace {

struct BindingTooltipHookState {
    std::mutex mutex;
    BindingTooltipHook hook;
};

BindingTooltipHookState& bindingTooltipHookState() {
    static BindingTooltipHookState state;
    return state;
}

class OnChangeListener final : public gdx::ChangeListener {
public:
    explicit OnChangeListener(std::function<void(gdx::ChangeEvent*)> fn)
        : function_(std::move(fn)) {}

    void changed(gdx::ChangeEvent& event, gdx::Actor*) override {
        if (function_) {
            function_(&event);
        }
    }

private:
    std::function<void(gdx::ChangeEvent*)> function_;
};

} // namespace

bool isActorDisabled(const gdx::Actor& actor) {
    if (const auto* btn = dynamic_cast<const gdx::Button*>(&actor)) {
        return btn->isDisabled();
    }
    if (const auto* tf = dynamic_cast<const gdx::TextField*>(&actor)) {
        return tf->isDisabled();
    }
    if (const auto* slider = dynamic_cast<const gdx::Slider*>(&actor)) {
        return slider->isDisabled();
    }
    return false;
}

void setBindingTooltipHook(BindingTooltipHook hook) {
    std::lock_guard<std::mutex> lock(bindingTooltipHookState().mutex);
    bindingTooltipHookState().hook = std::move(hook);
}

void resetBindingTooltipHook() {
    std::lock_guard<std::mutex> lock(bindingTooltipHookState().mutex);
    bindingTooltipHookState().hook = nullptr;
}

bool isActive(const gdx::Actor& actor) {
    return actor.isVisible() && !isActorDisabled(actor);
}

bool isActive(const gdx::Actor* actor) {
    return actor != nullptr && isActive(*actor);
}

bool activate(gdx::Actor& actor, ActivationTypes type) {
    if (!isActive(actor)) return false;
    auto attachment = ActorAttachments::getOrNull(&actor);
    if (!attachment) return false;
    return attachment->activate(type);
}

bool activate(gdx::Actor* actor, ActivationTypes type) {
    if (!actor) return false;
    return activate(*actor, type);
}

ActorKeyShortcutDispatcher& keyShortcuts(gdx::Actor& actor) {
    return ActorAttachments::get(actor)->keyShortcuts;
}

gdx::Actor& onActivation(
    gdx::Actor& actor,
    ActivationTypes type,
    const unciv::models::UncivSound& sound,
    bool noEquivalence,
    bool allowEventPropagation,
    float halfTapSquareSize,
    ActivationAction action) {
    ActorAttachments::get(actor)->addActivationAction(
        type, sound, noEquivalence, std::move(action), allowEventPropagation, halfTapSquareSize);
    return actor;
}

gdx::Actor& onActivation(
    gdx::Actor& actor,
    ActivationTypes type,
    const unciv::models::UncivSound& sound,
    ActivationAction action) {
    return onActivation(
        actor,
        type,
        sound,
        false,
        true,
        unciv::Constants::DEFAULT_HALF_TAP_SQUARE_SIZE,
        std::move(action));
}

gdx::Actor& onActivation(
    gdx::Actor& actor,
    ActivationTypes type,
    ActivationAction action) {
    return onActivation(actor, type, unciv::models::UncivSound::Click, std::move(action));
}

gdx::Actor& onActivation(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    KeyboardBinding binding,
    ActivationAction action) {
    onActivation(actor, ActivationTypes::Tap, sound, std::move(action));
    keyShortcuts(actor).add(binding);

    BindingTooltipHook tooltipHook;
    {
        std::lock_guard<std::mutex> lock(bindingTooltipHookState().mutex);
        tooltipHook = bindingTooltipHookState().hook;
    }
    if (tooltipHook) {
        tooltipHook(actor, binding);
    }

    ActorAttachments::get(actor)->getOrCreateSemantics().defaultLabel =
        KeyboardBindingUtil::label(binding);
    return actor;
}

gdx::Actor& onActivation(
    gdx::Actor& actor,
    KeyboardBinding binding,
    ActivationAction action) {
    return onActivation(actor, unciv::models::UncivSound::Click, binding, std::move(action));
}

gdx::Actor& onActivation(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action) {
    return onActivation(actor, ActivationTypes::Tap, sound, std::move(action));
}

gdx::Actor& onActivation(
    gdx::Actor& actor,
    ActivationAction action) {
    return onActivation(actor, ActivationTypes::Tap, unciv::models::UncivSound::Click, std::move(action));
}

gdx::Actor& onClick(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action) {
    return onActivation(
        actor,
        ActivationTypes::Tap,
        sound,
        true,
        true,
        unciv::Constants::DEFAULT_HALF_TAP_SQUARE_SIZE,
        std::move(action));
}

gdx::Actor& onClick(
    gdx::Actor& actor,
    ActivationAction action) {
    return onClick(actor, unciv::models::UncivSound::Click, std::move(action));
}

gdx::Actor& onClickSuppressive(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action) {
    return onActivation(
        actor,
        ActivationTypes::Tap,
        sound,
        true,
        false,
        unciv::Constants::DEFAULT_HALF_TAP_SQUARE_SIZE,
        std::move(action));
}

gdx::Actor& onClickSuppressive(
    gdx::Actor& actor,
    ActivationAction action) {
    return onClickSuppressive(actor, unciv::models::UncivSound::Click, std::move(action));
}

gdx::Actor& onDoubleClick(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action) {
    return onActivation(actor, ActivationTypes::Doubletap, sound, std::move(action));
}

gdx::Actor& onDoubleClick(
    gdx::Actor& actor,
    ActivationAction action) {
    return onDoubleClick(actor, unciv::models::UncivSound::Click, std::move(action));
}

gdx::Actor& onRightClick(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action) {
    return onActivation(actor, ActivationTypes::RightClick, sound, std::move(action));
}

gdx::Actor& onRightClick(
    gdx::Actor& actor,
    ActivationAction action) {
    return onRightClick(actor, unciv::models::UncivSound::Click, std::move(action));
}

gdx::Actor& onLongPress(
    gdx::Actor& actor,
    const unciv::models::UncivSound& sound,
    ActivationAction action) {
    return onActivation(
        actor,
        ActivationTypes::Longpress,
        sound,
        true,
        true,
        unciv::Constants::DEFAULT_HALF_TAP_SQUARE_SIZE,
        std::move(action));
}

gdx::Actor& onLongPress(
    gdx::Actor& actor,
    ActivationAction action) {
    return onLongPress(actor, unciv::models::UncivSound::Click, std::move(action));
}

void clearActivationActions(
    gdx::Actor& actor,
    ActivationTypes type,
    bool noEquivalence) {
    ActorAttachments::get(actor)->clearActivationActions(type, noEquivalence);
}

void installShortcutDispatcher(
    gdx::Stage& stage,
    KeyShortcutDispatcher* additionalShortcuts,
    DispatcherVetoerCreator dispatcherVetoerCreator) {
    auto root = stage.getRoot();
    if (!root) return;
    std::weak_ptr<gdx::Group> weakRoot = root;
    KeyShortcutListener::ActorSupplier supplier = [weakRoot]() {
        std::vector<gdx::Actor*> out;
        if (auto locked = weakRoot.lock()) {
            const auto& children = locked->getChildren();
            out.reserve(children.size());
            for (const auto& child : children) {
                if (child) out.push_back(child.get());
            }
        }
        return out;
    };
    root->addListener(std::make_shared<KeyShortcutListener>(
        std::move(supplier), additionalShortcuts, std::move(dispatcherVetoerCreator)));
}

gdx::Actor& onChange(
    gdx::Actor& actor,
    std::function<void(gdx::ChangeEvent*)> action) {
    actor.addListener(std::make_shared<OnChangeListener>(std::move(action)));
    return actor;
}

} // namespace unciv::ui::components::input
