#include "unciv/ui/components/input/ActorSemantics.hpp"

#include "unciv/ui/components/input/ActorAttachments.hpp"

#include <utility>

namespace unciv::ui::components::input {

ActorSemantics* semanticsOrNull(const gdx::Actor& actor) {
    auto attachments = ActorAttachments::getOrNull(actor);
    if (!attachments) {
        return nullptr;
    }
    return attachments->semantics().get();
}

ActorSemantics* semanticsOrNull(const gdx::Actor* actor) {
    if (actor == nullptr) {
        return nullptr;
    }
    return semanticsOrNull(*actor);
}

void applySemantics(
    gdx::Actor& actor,
    const std::optional<std::string>& label,
    std::optional<bool> focusable,
    std::optional<bool> hidden,
    std::function<std::string()> value,
    std::function<bool()> checked,
    std::function<bool()> selected,
    std::function<bool()> expanded,
    std::function<void(int direction)> adjust,
    std::function<std::string()> spokenText
) {
    ActorSemantics& sem = ActorAttachments::get(actor)->getOrCreateSemantics();
    if (label.has_value()) {
        sem.label = *label;
    }
    if (focusable.has_value()) {
        sem.focusable = *focusable;
    }
    if (hidden.has_value()) {
        sem.hidden = *hidden;
    }
    if (value) {
        sem.value = std::move(value);
    }
    if (checked) {
        sem.checked = std::move(checked);
    }
    if (selected) {
        sem.selected = std::move(selected);
    }
    if (expanded) {
        sem.expanded = std::move(expanded);
    }
    if (adjust) {
        sem.adjust = std::move(adjust);
    }
    if (spokenText) {
        sem.spokenText = std::move(spokenText);
    }
}

} // namespace unciv::ui::components::input
