#include "unciv/ui/images/ClippingImage.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::images {

namespace {

std::mutex& clippingImageHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ClippingImage::RuntimeHooks& clippingImageHooksSlot() {
    static ClippingImage::RuntimeHooks hooks;
    return hooks;
}

ClippingImage::RuntimeHooks currentClippingImageHooks() {
    std::lock_guard<std::mutex> lock(clippingImageHooksMutex());
    return clippingImageHooksSlot();
}

} // namespace

ClippingImage::ClippingImage(std::shared_ptr<gdx::Drawable> drawable)
    : gdx::Image(std::move(drawable)) {}

void ClippingImage::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    batch.flush();
    const gdx::Group* parentGroup = getParent();
    const float clipWidth = parentGroup != nullptr ? parentGroup->getWidth() : getWidth();
    const float clipHeight = parentGroup != nullptr ? parentGroup->getHeight() : getHeight();
    if (clipBegin(0.0f, 0.0f, clipWidth, clipHeight)) {
        gdx::Image::draw(batch, parentAlpha);
        batch.flush();
        clipEnd();
    }
}

bool ClippingImage::clipBegin(float x, float y, float width, float height) const {
    if (width <= 0.0f || height <= 0.0f) {
        return false;
    }
    const RuntimeHooks hooks = currentClippingImageHooks();
    if (hooks.clipBegin) {
        return hooks.clipBegin(*this, x, y, width, height);
    }
    if (const gdx::Stage* activeStage = getStage(); activeStage != nullptr) {
        const gdx::Vector2 bottomLeft = localToStageCoordinates(gdx::Vector2{x, y});
        const gdx::Vector2 topRight =
            localToStageCoordinates(gdx::Vector2{x + width, y + height});
        const gdx::Rectangle stageRect(0.0f, 0.0f, activeStage->getWidth(),
                                       activeStage->getHeight());
        const gdx::Rectangle clipRect(bottomLeft.x, bottomLeft.y, topRight.x - bottomLeft.x,
                                      topRight.y - bottomLeft.y);
        return stageRect.overlaps(clipRect);
    }
    return true;
}

void ClippingImage::clipEnd() const {
    const RuntimeHooks hooks = currentClippingImageHooks();
    if (hooks.clipEnd) {
        hooks.clipEnd(*this);
    }
}

void ClippingImage::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(clippingImageHooksMutex());
    clippingImageHooksSlot() = std::move(hooks);
}

ClippingImage::RuntimeHooks ClippingImage::getRuntimeHooks() {
    return currentClippingImageHooks();
}

void ClippingImage::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(clippingImageHooksMutex());
    clippingImageHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::images
