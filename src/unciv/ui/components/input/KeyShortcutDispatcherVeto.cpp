#include "unciv/ui/components/input/KeyShortcutDispatcherVeto.hpp"

#include "unciv/ui/components/tilegroups/TileGroupMap.hpp"

namespace unciv::ui::components::input {

bool KeyShortcutDispatcherVeto::isDescendantOf(
    const gdx::Actor* actor, const gdx::Actor* ancestor) {
    if (actor == nullptr || ancestor == nullptr) {
        return false;
    }
    for (const gdx::Actor* current = actor; current != nullptr; current = current->getParent()) {
        if (current == ancestor) {
            return true;
        }
    }
    return false;
}

const KeyShortcutDispatcherVeto::DispatcherVetoer&
KeyShortcutDispatcherVeto::defaultDispatcherVetoer() {
    static const DispatcherVetoer kDefault = [](const gdx::Actor*) {
        return DispatcherVetoResult::Accept;
    };
    return kDefault;
}

KeyShortcutDispatcherVeto::DispatcherVetoer
KeyShortcutDispatcherVeto::createPopupBasedDispatcherVetoer(const gdx::Actor* activePopup) {
    return [activePopup](const gdx::Actor* associatedActor) -> DispatcherVetoResult {
        if (associatedActor == nullptr) {
            return DispatcherVetoResult::Skip;
        }
        if (isDescendantOf(associatedActor, activePopup)) {
            return DispatcherVetoResult::Accept;
        }
        return DispatcherVetoResult::SkipWithChildren;
    };
}

KeyShortcutDispatcherVeto::DispatcherVetoer
KeyShortcutDispatcherVeto::createPopupBasedDispatcherVetoer(const gdx::Actor& activePopup) {
    return createPopupBasedDispatcherVetoer(&activePopup);
}

KeyShortcutDispatcherVeto::DispatcherVetoer
KeyShortcutDispatcherVeto::createTileGroupMapDispatcherVetoer() {
    return [](const gdx::Actor* associatedActor) -> DispatcherVetoResult {
        if (associatedActor != nullptr &&
            dynamic_cast<const tilegroups::TileGroupMapBase*>(associatedActor) != nullptr) {
            return DispatcherVetoResult::SkipWithChildren;
        }
        return DispatcherVetoResult::Accept;
    };
}

} // namespace unciv::ui::components::input
