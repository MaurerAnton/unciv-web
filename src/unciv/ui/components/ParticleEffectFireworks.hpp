#pragma once

#include "gdx/Math.hpp"
#include "unciv/ui/components/ParticleEffectAnimation.hpp"

#include <array>

namespace unciv::ui::components {

/**
 * Fireworks particle animation built on `ParticleEffectAnimation`, launching rockets with
 * initial scripted endpoints followed by randomized trajectories and shower/rainbow/dazzler
 * emitter variations.
 *
 * Mirrors `com.unciv.ui.components.ParticleEffectFireworks` 1:1.
 */
class ParticleEffectFireworks : public ParticleEffectAnimation {
public:
    static constexpr const char* effectsFile = "effects/fireworks.p";

    ~ParticleEffectFireworks() override = default;

    /** Loads the fireworks particle effect definition and starts the initial rocket wave. */
    void load();

protected:
    using ParticleEffectAnimation::load;

    void configure(ParticleEffectData& data) override;
    int onComplete(const ParticleEffectData& effectData) override;

private:
    static const std::array<gdx::Vector2, 3> initialEndPoints_;
    static const gdx::Vector2 startPoint_;

    // Range of random endpoints defining how far out of the target actor bounds rockets fly.
    static constexpr float amplitudeX_ = 1.0f;
    static constexpr float offsetX_ = 0.0f;
    static constexpr float amplitudeY_ = 1.0f;
    static constexpr float offsetY_ = 0.5f;
    // Duration of tracer effect taken from the definition file.
    static constexpr float travelTime_ = 0.6f;
    // Delay between initial effects.
    static constexpr float initialDelay_ = travelTime_;
    // Max delay for next effect.
    static constexpr float amplitudeDelay_ = 0.25f;
    // Thresholds controlling how often onComplete spawns an extra restart or omits one.
    static constexpr int minEffects_ = 3;
    static constexpr int maxEffects_ = 5;
};

} // namespace unciv::ui::components
