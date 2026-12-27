#include "unciv/ui/components/input/ActivationActionMap.hpp"

#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <utility>

namespace unciv::ui::components::input {

ActivationActionMap::ActivationActionList& ActivationActionMap::getOrPut(
    ActivationTypes type,
    const models::UncivSound& sound
) {
    if (auto* existing = map_.getPtr(type)) {
        return *existing;
    }
    map_.insertOrAssign(type, ActivationActionList(sound));
    return *map_.getPtr(type);
}

void ActivationActionMap::add(
    ActivationTypes type,
    const models::UncivSound& sound,
    bool noEquivalence,
    ActivationAction action
) {
    getOrPut(type, sound).add(action);
    if (noEquivalence) {
        return;
    }
    for (ActivationTypes other : ActivationTypesUtil::equivalentValues(type)) {
        getOrPut(other, sound).add(action);
    }
}

void ActivationActionMap::clear(ActivationTypes type) {
    if (map_.contains(type)) {
        map_.erase(type);
    }
}

void ActivationActionMap::clear(ActivationTypes type, bool noEquivalence) {
    clear(type);
    if (noEquivalence) {
        return;
    }
    for (ActivationTypes other : ActivationTypesUtil::equivalentValues(type)) {
        clear(other);
    }
}

void ActivationActionMap::clearGestures() {
    for (ActivationTypes type : ActivationTypesUtil::gestures()) {
        clear(type);
    }
}

bool ActivationActionMap::isNotEmpty() const {
    for (const auto& entry : map_) {
        if (entry.second.isNotEmpty()) {
            return true;
        }
    }
    return false;
}

bool ActivationActionMap::activate(ActivationTypes type) {
    const auto* actions = map_.getPtr(type);
    if (actions == nullptr || actions->isEmpty()) {
        return false;
    }
    if (actions->sound != models::UncivSound::Silent) {
        const models::UncivSound soundToPlay = actions->sound;
        utils::Concurrency::runOnGLThread("Sound", [soundToPlay]() {
            audio::SoundPlayer::play(soundToPlay);
        });
    }
    // We can't know an activation handler won't redefine activations, so iterate over a copy.
    const std::vector<ActivationAction> snapshot = actions->toList();
    for (const auto& action : snapshot) {
        if (action) {
            action();
        }
    }
    return true;
}

} // namespace unciv::ui::components::input
