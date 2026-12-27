#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ui/popups/LoadingPopup.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens {

/**
 * A loading screen that creates a screenshot of the current screen and adds a "Loading..."
 * popup on top of that.
 *
 * Mirrors `com.unciv.ui.screens.LoadingScreen` 1:1.
 */
class LoadingScreen : public basescreen::BaseScreen {
public:
    /**
     * Optional runtime callbacks decoupling `LoadingScreen` from platform OpenGL framebuffer
     * readback and texture upload.
     */
    struct RuntimeHooks {
        /** Mirrors `Pixmap.createFromFrameBuffer(0, 0, backBufferWidth, backBufferHeight)`. */
        std::function<gdx::Pixmap(int width, int height)> createFromFrameBuffer;

        /** Mirrors `Texture(pixmap)` construction from a pixel buffer. */
        std::function<std::shared_ptr<gdx::Texture>(const gdx::Pixmap& pixmap)> createTexture;
    };

    /**
     * Image actor that draws the captured screenshot without blending its alpha a second time.
     * Mirrors the anonymous `object : Image(TextureRegion(...))` override in upstream.
     */
    class ScreenshotImage : public gdx::Image {
    public:
        explicit ScreenshotImage(gdx::TextureRegion region)
            : gdx::Image(std::move(region)) {}
        ~ScreenshotImage() override = default;

        void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
    };

    explicit LoadingScreen(basescreen::BaseScreen* previousScreen = nullptr);
    ~LoadingScreen() override = default;

    void dispose() override;

    const std::shared_ptr<gdx::Texture>& getScreenshot() const noexcept { return screenshot_; }

    /**
     * Registers the `LoadingScreen` factory on `UncivGame::RuntimeHooks` while preserving
     * any already-registered hooks (idempotent).
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    std::shared_ptr<gdx::Texture> takeScreenshot(basescreen::BaseScreen* previousScreen);

    std::shared_ptr<gdx::Texture> screenshot_;
    std::shared_ptr<popups::LoadingPopup> loadingPopup_;
    std::shared_ptr<ScreenshotImage> screenshotImage_;
};

} // namespace unciv::ui::screens
