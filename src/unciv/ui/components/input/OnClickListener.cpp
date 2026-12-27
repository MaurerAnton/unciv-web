#include "unciv/ui/components/input/OnClickListener.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <limits>
#include <utility>

namespace unciv::ui::components::input {

OnClickListener::OnClickListener(ClickFunction clickFn,
                                 models::UncivSound clickSound,
                                 int tapCount,
                                 float tapInterval)
    : OnClickListener(std::move(clickSound), std::move(clickFn), tapCount, tapInterval) {}

OnClickListener::OnClickListener(models::UncivSound clickSound,
                                 ClickFunction clickFn,
                                 int tapCount,
                                 float tapInterval)
    : sound(std::move(clickSound)), function(std::move(clickFn)) {
    setTapCountInterval(tapInterval);
    clickFunctions_.insert_or_assign(
        tapCount, ClickListenerInstance(sound, function, tapCount));
}

void OnClickListener::setTapCountInterval(float tapInterval) noexcept {
    tapCountIntervalSeconds_ = tapInterval;
    tapCountIntervalNanos_ = static_cast<std::int64_t>(tapInterval * 1000000000.0);
}

void OnClickListener::addClickFunction(int tapCount,
                                       ClickFunction clickFn,
                                       const models::UncivSound& clickSound) {
    clickFunctions_.insert_or_assign(
        tapCount, ClickListenerInstance(clickSound, std::move(clickFn), tapCount));
}

void OnClickListener::addClickFunction(const models::UncivSound& clickSound,
                                       int tapCount,
                                       ClickFunction clickFn) {
    addClickFunction(tapCount, std::move(clickFn), clickSound);
}

bool OnClickListener::touchDown(
    gdx::InputEvent& event, float x, float y, int pointer, int button) {
    const bool accepted = gdx::ClickListener::touchDown(event, x, y, pointer, button);
    if (accepted) {
        const std::int64_t now = gdx::nanoTime();
        if (lastTapTimeNanos_ == 0 || (now - lastTapTimeNanos_) > tapCountIntervalNanos_) {
            trackedTapCount_ = 0;
        }
        ++trackedTapCount_;
        lastTapTimeNanos_ = now;
        usingTrackedTapCount_ = true;
    }
    return accepted;
}

void OnClickListener::touchUp(
    gdx::InputEvent& event, float x, float y, int pointer, int button) {
    gdx::ClickListener::touchUp(event, x, y, pointer, button);
}

void OnClickListener::clicked(gdx::InputEvent& event, float x, float y) {
    clicked(&event, x, y);
}

void OnClickListener::clicked(gdx::InputEvent* event, float x, float y) {
    const int currentTapCount = usingTrackedTapCount_ ? trackedTapCount_ : getTapCount();
    int effectiveTapCount = currentTapCount;

    auto it = clickFunctions_.find(effectiveTapCount);
    if (it == clickFunctions_.end()) {
        // Fallback to the highest registered tapCount strictly less than currentTapCount.
        // Happens if there is a double (or higher) click function but no single click, or vice versa.
        int bestTapCount = std::numeric_limits<int>::min();
        bool found = false;
        for (const auto& entry : clickFunctions_) {
            if (entry.first < currentTapCount && (!found || entry.first > bestTapCount)) {
                bestTapCount = entry.first;
                found = true;
            }
        }
        if (!found) {
            return;
        }
        effectiveTapCount = bestTapCount;
        it = clickFunctions_.find(effectiveTapCount);
        if (it == clickFunctions_.end()) {
            return;
        }
    }

    const ClickListenerInstance clickInstance = it->second;
    const models::UncivSound soundToPlay = clickInstance.sound;
    utils::Concurrency::runOnGLThread("Sound", [soundToPlay]() {
        audio::SoundPlayer::play(soundToPlay);
    });
    if (clickInstance.function) {
        clickInstance.function(event, x, y);
    }
}

} // namespace unciv::ui::components::input
