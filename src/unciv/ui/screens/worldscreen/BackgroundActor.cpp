#include "unciv/ui/screens/worldscreen/BackgroundActor.hpp"

#include "gdx/Math.hpp"
#include "unciv/ui/images/ClippingImage.hpp"
#include "unciv/ui/screens/mainmenuscreen/MainMenuScreen.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::screens::worldscreen {

namespace {

std::mutex& backgroundActorHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BackgroundActor::RuntimeHooks& backgroundActorHooksSlot() {
    static BackgroundActor::RuntimeHooks hooks;
    return hooks;
}

BackgroundActor::RuntimeHooks currentBackgroundActorHooks() {
    std::lock_guard<std::mutex> lock(backgroundActorHooksMutex());
    return backgroundActorHooksSlot();
}

} // namespace

BackgroundActor::BackgroundActor(std::shared_ptr<gdx::Drawable> backgroundDrawable, int align)
    : background(std::move(backgroundDrawable)),
      widthMultiplier_(isCenterHorizontal(align) ? 1.0f : 2.0f),
      heightMultiplier_(isCenterVertical(align) ? 1.0f : 2.0f),
      noClip_(isCenterHorizontal(align) && isCenterVertical(align)),
      xOffset_(isLeft(align) ? 0.5f : 0.0f),
      yOffset_(isBottom(align) ? 0.5f : 0.0f) {
    setTouchable(gdx::Touchable::disabled);
}

gdx::Actor* BackgroundActor::hit(float x, float y, bool touchable) {
    (void)x;
    (void)y;
    (void)touchable;
    return nullptr;
}

void BackgroundActor::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    if (!background) {
        return;
    }
    if (noClip_) {
        drawBackground(batch, parentAlpha);
        return;
    }

    batch.flush();
    if (!clipBegin()) {
        return;
    }
    const float w = getWidth() * widthMultiplier_;
    const float h = getHeight() * heightMultiplier_;
    drawBackground(batch, parentAlpha, getX() - xOffset_ * w, getY() - yOffset_ * h, w, h);
    batch.flush();
    clipEnd();
}

bool BackgroundActor::clipBegin() const {
    const float w = getWidth();
    const float h = getHeight();
    if (w <= 0.0f || h <= 0.0f) {
        return false;
    }

    const RuntimeHooks hooks = currentBackgroundActorHooks();
    if (hooks.clipBegin) {
        return hooks.clipBegin(*this, 0.0f, 0.0f, w, h);
    }

    const auto clippingHooks = images::ClippingImage::getRuntimeHooks();
    if (clippingHooks.clipBegin) {
        return clippingHooks.clipBegin(*this, 0.0f, 0.0f, w, h);
    }

    if (const gdx::Stage* activeStage = getStage(); activeStage != nullptr) {
        const gdx::Vector2 bottomLeft = localToStageCoordinates(gdx::Vector2{0.0f, 0.0f});
        const gdx::Vector2 topRight = localToStageCoordinates(gdx::Vector2{w, h});
        const gdx::Rectangle stageRect(0.0f, 0.0f, activeStage->getWidth(),
                                       activeStage->getHeight());
        const gdx::Rectangle clipRect(bottomLeft.x, bottomLeft.y, topRight.x - bottomLeft.x,
                                      topRight.y - bottomLeft.y);
        return stageRect.overlaps(clipRect);
    }
    return true;
}

void BackgroundActor::clipEnd() const {
    const RuntimeHooks hooks = currentBackgroundActorHooks();
    if (hooks.clipEnd) {
        hooks.clipEnd(*this);
        return;
    }
    const auto clippingHooks = images::ClippingImage::getRuntimeHooks();
    if (clippingHooks.clipEnd) {
        clippingHooks.clipEnd(*this);
    }
}

void BackgroundActor::drawBackground(gdx::SpriteBatch& batch, float parentAlpha) {
    drawBackground(batch, parentAlpha, getX(), getY(), getWidth(), getHeight());
}

void BackgroundActor::drawBackground(gdx::SpriteBatch& batch,
                                     float parentAlpha,
                                     float drawX,
                                     float drawY,
                                     float drawW,
                                     float drawH) {
    if (!background) {
        return;
    }
    const gdx::Color& c = getColor();
    batch.setColor(c.r, c.g, c.b, c.a * parentAlpha);
    background->draw(batch, drawX, drawY, drawW, drawH);
}

void BackgroundActor::registerRuntimeHooks() {
    auto menuHooks = mainmenuscreen::MainMenuScreen::getRuntimeHooks();
    if (!menuHooks.createBackgroundActor) {
        menuHooks.createBackgroundActor = [](std::shared_ptr<gdx::Drawable> drawable,
                                             int alignment) -> std::shared_ptr<gdx::Actor> {
            return std::make_shared<BackgroundActor>(std::move(drawable), alignment);
        };
        mainmenuscreen::MainMenuScreen::setRuntimeHooks(std::move(menuHooks));
    }
}

void BackgroundActor::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(backgroundActorHooksMutex());
    backgroundActorHooksSlot() = std::move(hooks);
}

BackgroundActor::RuntimeHooks BackgroundActor::getRuntimeHooks() {
    return currentBackgroundActorHooks();
}

void BackgroundActor::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(backgroundActorHooksMutex());
    backgroundActorHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::worldscreen
