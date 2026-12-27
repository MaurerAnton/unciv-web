#include "unciv/ui/components/ParticleEffectMapFireworks.hpp"

#include "unciv/UncivGame.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::components {

namespace {

std::mutex& mapFireworksHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ParticleEffectMapFireworks::RuntimeHooks& mapFireworksHooksSlot() {
    static ParticleEffectMapFireworks::RuntimeHooks hooks;
    return hooks;
}

} // namespace

ParticleEffectMapFireworks::ParticleEffectMapFireworks(widgets::ZoomableScrollPane* mapHolder)
    : mapHolder_(mapHolder) {}

std::unique_ptr<ParticleEffectMapFireworks> ParticleEffectMapFireworks::create(
    const UncivGame& game,
    screens::cityscreen::CityMapHolder& mapScrollPane) {
    if (!isEnabled(game, defaultAtlasName)) {
        return nullptr;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    widgets::ZoomableScrollPane* pane =
        hooks.cityMapHolderAsScrollPane ? hooks.cityMapHolderAsScrollPane(mapScrollPane) : nullptr;
    auto fireworks = std::make_unique<ParticleEffectMapFireworks>(pane);
    fireworks->load();
    return fireworks;
}

std::unique_ptr<ParticleEffectMapFireworks> ParticleEffectMapFireworks::create(
    const UncivGame& game,
    widgets::ZoomableScrollPane& mapScrollPane) {
    if (!isEnabled(game, defaultAtlasName)) {
        return nullptr;
    }
    auto fireworks = std::make_unique<ParticleEffectMapFireworks>(&mapScrollPane);
    fireworks->load();
    return fireworks;
}

void ParticleEffectMapFireworks::setActorBounds(const tilegroups::CityTileGroup& tileGroup) {
    setActorBounds(tileGroup.getX(),
                   tileGroup.getY(),
                   tileGroup.getWidth(),
                   tileGroup.getHeight(),
                   tileGroup.hexagonImageWidth);
}

void ParticleEffectMapFireworks::setActorBounds(float x,
                                                float y,
                                                float width,
                                                float height,
                                                float hexagonImageWidth) {
    // Factors fine-tune visual appearance without modifying the particle effect definition file.
    actorBounds_.set(x + (width - hexagonImageWidth) / 2.0f,
                     y + height / 4.0f,
                     hexagonImageWidth,
                     height * 1.667f);
}

float ParticleEffectMapFireworks::getScale() {
    const float scaleX = (mapHolder_ != nullptr) ? mapHolder_->getScaleX() : 1.0f;
    return scaleX * 0.667f;
}

void ParticleEffectMapFireworks::getTargetBounds(gdx::Rectangle& bounds) {
    // Empiric math - localToStageCoordinates does not account for ZoomableScrollPane viewport offset.
    if (mapHolder_ == nullptr) {
        bounds = actorBounds_;
        return;
    }
    const float scale = mapHolder_->getScaleX(); // Assumes scaleX == scaleY.
    mapHolder_->getViewport(tempViewport_);
    bounds.x = (actorBounds_.x - tempViewport_.x) * scale;
    bounds.y = (actorBounds_.y - tempViewport_.y) * scale;
    bounds.width = actorBounds_.width * scale;
    bounds.height = actorBounds_.height * scale;
}

void ParticleEffectMapFireworks::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapFireworksHooksMutex());
    mapFireworksHooksSlot() = std::move(hooks);
}

ParticleEffectMapFireworks::RuntimeHooks ParticleEffectMapFireworks::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapFireworksHooksMutex());
    return mapFireworksHooksSlot();
}

void ParticleEffectMapFireworks::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapFireworksHooksMutex());
    mapFireworksHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::components
