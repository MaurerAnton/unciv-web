#include "unciv/ui/components/ParticleEffectFireworks.hpp"

#include "gdx/KotlinCompat.hpp"

#include <algorithm>
#include <string>
#include <unordered_set>
#include <vector>

namespace unciv::ui::components {

const std::array<gdx::Vector2, 3> ParticleEffectFireworks::initialEndPoints_ = {
    gdx::Vector2(0.5f, 1.5f),
    gdx::Vector2(0.2f, 1.0f),
    gdx::Vector2(0.8f, 1.0f),
};

const gdx::Vector2 ParticleEffectFireworks::startPoint_{0.5f, 0.0f};

void ParticleEffectFireworks::load() {
    ParticleEffectAnimation::load(
        effectsFile, defaultAtlasName, static_cast<int>(initialEndPoints_.size()));
}

void ParticleEffectFireworks::configure(ParticleEffectData& data) {
    auto& rng = gdx::Random::Default();

    data.startPoint = startPoint_;
    const bool isInitial =
        data.index >= 0 && data.index < static_cast<int>(initialEndPoints_.size());
    if (isInitial) {
        data.endPoint = initialEndPoints_[static_cast<std::size_t>(data.index)];
        data.delay = static_cast<float>(data.index) * initialDelay_;
    } else {
        data.endPoint = gdx::Vector2(
            offsetX_ + amplitudeX_ * rng.nextFloat(),
            offsetY_ + amplitudeY_ * rng.nextFloat());
        data.delay = rng.nextFloat() * amplitudeDelay_;
    }
    data.travelTime = travelTime_;
    // LibGDX Interpolation.fastSlow is identical to Interpolation.pow2Out (1 - (1 - a)^2).
    data.interpolation = gdx::Interpolation::pow2Out;

    // The file definition has a "rainbow" emitter and six "shower-color" ones.
    // Show either "rainbow" alone or a random selection of "shower" emitters.
    // It also has "dazzler" emitters excluded on most runs.
    const int type = rng.nextInt(-1, 5);
    if (type < 0) {
        // Leave only rainbow emitter.
        removeEmitters(data.effect, [](const std::string& emitterName) {
            return gdx::str::startsWith(emitterName, "shower");
        });
    } else {
        // Remove rainbow emitter and [type] randomly selected "shower-color" emitters.
        std::vector<std::string> showerNames;
        for (const auto& emitter : data.effect.emitters) {
            if (gdx::str::startsWith(emitter.name, "shower")) {
                showerNames.push_back(emitter.name);
            }
        }
        rng.shuffle(showerNames);
        const std::size_t takeCount =
            std::min(static_cast<std::size_t>(type), showerNames.size());
        std::unordered_set<std::string> namesToRemove(
            showerNames.begin(), showerNames.begin() + static_cast<std::ptrdiff_t>(takeCount));
        namesToRemove.insert("rainbow");
        removeEmitters(data.effect, [&namesToRemove](const std::string& emitterName) {
            return namesToRemove.find(emitterName) != namesToRemove.end();
        });
    }

    if (rng.nextInt(4) > 0) {
        removeEmitters(data.effect, [](const std::string& emitterName) {
            return gdx::str::startsWith(emitterName, "dazzler");
        });
    }
}

int ParticleEffectFireworks::onComplete(const ParticleEffectData& effectData) {
    (void)effectData;
    auto& rng = gdx::Random::Default();
    if (rng.nextInt(4) > 0) {
        return 1;
    }
    if (activeCount() <= minEffects_) {
        return rng.nextInt(1, 3);
    }
    if (activeCount() >= maxEffects_) {
        return rng.nextInt(0, 2);
    }
    return rng.nextInt(0, 3);
}

} // namespace unciv::ui::components
