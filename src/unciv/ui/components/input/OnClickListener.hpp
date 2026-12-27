#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/UncivSound.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <utility>

namespace unciv::ui::components::input {

/**
 * ClickListener supporting multiple tap-count-specific click callbacks and automatic sound
 * playback on the GL thread.
 *
 * Mirrors `com.unciv.ui.components.input.OnClickListener` 1:1.
 */
class OnClickListener : public gdx::ClickListener {
public:
    using ClickFunction = std::function<void(gdx::InputEvent*, float, float)>;

    /** Holds the sound, callback, and tap count for one click handler registration. */
    struct ClickListenerInstance {
        models::UncivSound sound = models::UncivSound::Click;
        ClickFunction function;
        int tapCount = 1;

        ClickListenerInstance() = default;
        ClickListenerInstance(models::UncivSound clickSound,
                              ClickFunction clickFn,
                              int requiredTapCount)
            : sound(std::move(clickSound)),
              function(std::move(clickFn)),
              tapCount(requiredTapCount) {}
    };

    models::UncivSound sound = models::UncivSound::Click;
    ClickFunction function;

    explicit OnClickListener(ClickFunction clickFn,
                             models::UncivSound clickSound = models::UncivSound::Click,
                             int tapCount = 1,
                             float tapInterval = 0.0f);

    /** Constructor matching upstream parameter order `(sound, function, tapCount, tapInterval)`. */
    OnClickListener(models::UncivSound clickSound,
                    ClickFunction clickFn,
                    int tapCount = 1,
                    float tapInterval = 0.0f);

    ~OnClickListener() override = default;

    void setTapCountInterval(float tapInterval) noexcept;
    float getTapCountInterval() const noexcept { return tapCountIntervalSeconds_; }
    int getEffectiveTapCount() const noexcept { return trackedTapCount_; }

    void addClickFunction(int tapCount,
                          ClickFunction clickFn,
                          const models::UncivSound& clickSound = models::UncivSound::Click);

    /** Overload matching upstream parameter order `(sound, tapCount, function)`. */
    void addClickFunction(const models::UncivSound& clickSound,
                          int tapCount,
                          ClickFunction clickFn);

    bool touchDown(gdx::InputEvent& event, float x, float y, int pointer, int button) override;
    void touchUp(gdx::InputEvent& event, float x, float y, int pointer, int button) override;
    void clicked(gdx::InputEvent& event, float x, float y) override;

    /** Nullable event overload mirroring Kotlin `override fun clicked(event: InputEvent?, x: Float, y: Float)`. */
    void clicked(gdx::InputEvent* event, float x, float y);

private:
    std::map<int, ClickListenerInstance> clickFunctions_;
    float tapCountIntervalSeconds_ = 0.0f;
    std::int64_t tapCountIntervalNanos_ = 0;
    std::int64_t lastTapTimeNanos_ = 0;
    int trackedTapCount_ = 0;
    bool usingTrackedTapCount_ = false;
};

} // namespace unciv::ui::components::input
