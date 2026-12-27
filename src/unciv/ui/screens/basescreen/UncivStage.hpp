#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/event/Event.hpp"
#include "unciv/logic/event/EventBus.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::basescreen {

class StageMouseOverDebug;

/**
 * Main stage for the game. Catches all exceptions or errors thrown by event handlers,
 * calling `UncivGame::handleUncaughtThrowable` with the thrown exception or error.
 *
 * Mirrors `com.unciv.ui.screens.basescreen.UncivStage` 1:1.
 */
class UncivStage : public gdx::Stage {
public:
    /** Event dispatched on `EventBus` whenever the visible area of the stage changes. */
    class VisibleAreaChanged : public logic::event::Event {
    public:
        gdx::Rectangle visibleArea;

        explicit VisibleAreaChanged(gdx::Rectangle area) : visibleArea(area) {}
        ~VisibleAreaChanged() override = default;
    };

    /**
     * Defaults to `FontLodBiasBatch` (`TextureArraySpriteBatch`) to minimize GL rebinds/texture
     * swaps between draw calls, falling back to vanilla `gdx::SpriteBatch` on devices that don't
     * support texture arrays or when `GameSettings::alternativeRendering` is enabled.
     */
    static std::shared_ptr<gdx::SpriteBatch> getBatch(int size = 1000);

    /**
     * Enables/disables sending pointer enter/exit events to actors on this stage.
     * Checking for the enter/exit bounds is a relatively expensive operation and may thus be
     * disabled temporarily.
     */
    bool performPointerEnterExitEvents = true;

    explicit UncivStage(std::shared_ptr<gdx::Viewport> viewport,
                        std::shared_ptr<gdx::SpriteBatch> batch = nullptr);
    ~UncivStage() override;

    const gdx::Rectangle& getLastKnownVisibleArea() const noexcept { return lastKnownVisibleArea_; }
    const std::shared_ptr<gdx::SpriteBatch>& getBatchPtr() const noexcept { return batch_; }

    bool getMouseOverDebug() const noexcept { return mouseOverDebugImpl_ != nullptr; }
    void setMouseOverDebug(bool value);

    // Scene2D Stage debug state flags mirrored from LibGDX Stage.
    void setDebugAll(bool debugAll) noexcept { debugAll_ = debugAll; }
    bool isDebugAll() const noexcept { return debugAll_; }
    void setDebugUnderMouse(bool debugUnderMouse) noexcept { debugUnderMouse_ = debugUnderMouse; }
    bool isDebugUnderMouse() const noexcept { return debugUnderMouse_; }
    void setDebugParentUnderMouse(bool debugParentUnderMouse) noexcept {
        debugParentUnderMouse_ = debugParentUnderMouse;
    }
    bool isDebugParentUnderMouse() const noexcept { return debugParentUnderMouse_; }
    void setDebugTableUnderMouse(bool debugTableUnderMouse) noexcept {
        debugTableUnderMouse_ = debugTableUnderMouse;
    }
    bool isDebugTableUnderMouse() const noexcept { return debugTableUnderMouse_; }

    void setSceneDebugMode();

    virtual void dispose();
    virtual void draw();
    virtual void act();
    virtual void act(float delta);

    bool touchDown(int screenX, int screenY, int pointer, int button) override;
    bool touchDragged(int screenX, int screenY, int pointer) override;
    bool touchUp(int screenX, int screenY, int pointer, int button) override;
    bool mouseMoved(int screenX, int screenY) override;
    bool scrolled(float amountX, float amountY) override;

    bool keyDown(int keyCode) override;
    bool keyUp(int keyCode) override;
    bool keyTyped(char character) override;

private:
    bool deferKeyEvent(std::function<bool()> handler);
    void drawStageContents();

    std::shared_ptr<gdx::SpriteBatch> batch_;
    gdx::Rectangle lastKnownVisibleArea_;
    std::unique_ptr<StageMouseOverDebug> mouseOverDebugImpl_;
    logic::event::EventBus::EventReceiver events_;

    bool debugAll_ = false;
    bool debugUnderMouse_ = false;
    bool debugParentUnderMouse_ = false;
    bool debugTableUnderMouse_ = false;
};

} // namespace unciv::ui::screens::basescreen
