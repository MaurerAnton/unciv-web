#include "unciv/ui/screens/LoadingScreen.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/ui/screens/basescreen/FontLodBiasBatch.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::screens {

namespace {

std::mutex& loadingScreenHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

LoadingScreen::RuntimeHooks& loadingScreenHooksSlot() {
    static LoadingScreen::RuntimeHooks hooks;
    return hooks;
}

} // namespace

void LoadingScreen::ScreenshotImage::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    // The screenshot RGB is already composited. Do not blend its alpha again.
    basescreen::TextureArraySpriteBatch* textureArrayBatch =
        basescreen::TextureArraySpriteBatch::findByBatch(&batch);
    const bool wasBlendingEnabled =
        textureArrayBatch != nullptr && textureArrayBatch->isBlendingEnabled();
    if (textureArrayBatch != nullptr) {
        textureArrayBatch->disableBlending();
    }
    try {
        gdx::Image::draw(batch, parentAlpha);
    } catch (...) {
        if (textureArrayBatch != nullptr && wasBlendingEnabled) {
            textureArrayBatch->enableBlending();
        }
        throw;
    }
    if (textureArrayBatch != nullptr && wasBlendingEnabled) {
        textureArrayBatch->enableBlending();
    }
}

std::shared_ptr<gdx::Texture> LoadingScreen::takeScreenshot(basescreen::BaseScreen* previousScreen) {
    if (previousScreen != nullptr) {
        if (previousScreen->stage) {
            for (popups::Popup* popup : popups::popups(*previousScreen->stage)) {
                if (popup != nullptr) {
                    popup->setVisible(false);
                }
            }
        }
        previousScreen->render(gdx::Gdx::graphics().getDeltaTime());
    }

    const int backBufferWidth = gdx::Gdx::graphics().getWidth();
    const int backBufferHeight = gdx::Gdx::graphics().getHeight();
    const RuntimeHooks hooks = getRuntimeHooks();
    gdx::Pixmap pixmap = hooks.createFromFrameBuffer
                             ? hooks.createFromFrameBuffer(backBufferWidth, backBufferHeight)
                             : gdx::Pixmap(backBufferWidth, backBufferHeight);

    std::shared_ptr<gdx::Texture> screenshot;
    try {
        if (hooks.createTexture) {
            screenshot = hooks.createTexture(pixmap);
        } else {
            screenshot = std::make_shared<gdx::Texture>(pixmap);
        }
    } catch (...) {
        pixmap.dispose();
        throw;
    }
    pixmap.dispose();

    if (previousScreen != nullptr && previousScreen->stage) {
        for (popups::Popup* popup : popups::popups(*previousScreen->stage)) {
            if (popup != nullptr) {
                popup->setVisible(true);
            }
        }
    }
    return screenshot;
}

LoadingScreen::LoadingScreen(basescreen::BaseScreen* previousScreen) : BaseScreen() {
    screenshot_ = takeScreenshot(previousScreen);
    const int textureWidth = screenshot_ ? screenshot_->getWidth() : 0;
    const int textureHeight = screenshot_ ? screenshot_->getHeight() : 0;
    gdx::TextureRegion region(
        screenshot_,
        0,
        textureHeight,
        textureWidth,
        -textureHeight
    );
    screenshotImage_ = std::make_shared<ScreenshotImage>(std::move(region));
    screenshotImage_->setWidth(stage->getWidth());
    screenshotImage_->setHeight(stage->getHeight());
    stage->addActor(screenshotImage_);
    stage->addAction(gdx::Actions::sequence({
        gdx::Actions::delay(1000.0f),
        gdx::Actions::run([this]() {
            loadingPopup_ = popups::LoadingPopup::create(*this);
        })
    }));
}

void LoadingScreen::dispose() {
    if (screenshot_) {
        screenshot_->dispose();
    }
    if (stage && stage->getRoot()) {
        // super.dispose does that too, but prevent race condition.
        stage->getRoot()->clearActions();
    }
    if (loadingPopup_) {
        // Prevent leak due to EventReceiver reference.
        loadingPopup_->close();
        loadingPopup_.reset();
    }
    BaseScreen::dispose();
}

void LoadingScreen::registerRuntimeHooks() {
    basescreen::BaseScreen::registerRuntimeHooks();

    auto hooks = UncivGame::getRuntimeHooks();
    if (!hooks.createLoadingScreen) {
        hooks.createLoadingScreen =
            [](const std::shared_ptr<basescreen::BaseScreen>& previousScreen)
                -> std::shared_ptr<basescreen::BaseScreen> {
            return std::make_shared<LoadingScreen>(previousScreen.get());
        };
    }
    UncivGame::setRuntimeHooks(std::move(hooks));
}

void LoadingScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(loadingScreenHooksMutex());
    loadingScreenHooksSlot() = std::move(hooks);
}

LoadingScreen::RuntimeHooks LoadingScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(loadingScreenHooksMutex());
    return loadingScreenHooksSlot();
}

void LoadingScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(loadingScreenHooksMutex());
    loadingScreenHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens
