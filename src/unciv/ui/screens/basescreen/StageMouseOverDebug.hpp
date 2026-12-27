#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace unciv::ui::screens::basescreen {

using AddToStringBuilderFactory = std::function<void(std::string&)>;

/**
 * A debug helper drawing mouse-over info and world coordinate axes onto a Stage.
 *
 * Usage: save an instance, and in your `Stage::draw` override, call `draw(yourStage)` *after*
 * `Stage::draw()`.
 *
 * Implementation notes:
 * - Uses the stage's `SpriteBatch`, plus optional `RuntimeHooks` (or fallback batch quads) for
 *   shape rendering of actor bounds and axis ticks.
 * - Reuses an internal string buffer (`sb_`, pre-reserved to 320 bytes) to minimize per-frame
 *   allocations.
 *
 * Mirrors `com.unciv.ui.screens.basescreen.StageMouseOverDebug` 1:1.
 */
class StageMouseOverDebug {
public:
    /**
     * Optional rendering hooks decoupling `StageMouseOverDebug` from a platform GL `ShapeRenderer`.
     * When unset, debug outlines and coordinate axis ticks draw via `SpriteBatch::drawRect`.
     */
    struct RuntimeHooks {
        /** Draws an unfilled axis-aligned debug outline rectangle in stage coordinates. */
        std::function<void(const gdx::Stage& stage,
                           float x,
                           float y,
                           float width,
                           float height,
                           const gdx::Color& color)>
            drawDebugOutlineRect;

        /** Called before drawing axis ticks (`GL_BLEND`, `ShapeRenderer.begin(Filled)`). */
        std::function<void(const gdx::Stage& stage)> beginAxes;

        /** Draws a single thick line segment for an axis tick (`ShapeRenderer.rectLine`). */
        std::function<void(float x1,
                           float y1,
                           float x2,
                           float y2,
                           float width,
                           const gdx::Color& color)>
            drawAxisRectLine;

        /** Called after drawing axis ticks (`ShapeRenderer.end()`, disable `GL_BLEND`). */
        std::function<void()> endAxes;
    };

    static constexpr float padding = 3.0f;
    static constexpr float overlayAlpha = 0.8f;

    static constexpr int axisInterval = 20;
    static constexpr float axisTickLength = 6.0f;
    static constexpr float axisTickWidth = 1.5f;

    static constexpr int maxTextLength = 20;
    static constexpr int maxChainDepth = 4;

    StageMouseOverDebug();
    ~StageMouseOverDebug();

    void draw(gdx::Stage& stage, gdx::SpriteBatch* batch = nullptr);
    void touchDown(gdx::Stage& stage, int screenX, int screenY, int pointer, int button);

    /** Exposes the debug overlay label and last formatted text for inspection and tests. */
    std::shared_ptr<gdx::Label> getLabel() const noexcept;
    const std::string& getLastFormattedText() const noexcept { return sb_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    class DebugLabel;

    void addActorLabel(const gdx::Actor* actor);
    bool shouldSkipActor(const gdx::Actor& actor) const;
    bool hasDrawable(const gdx::Actor& actor) const;
    gdx::Actor* debugHit(gdx::Stage& stage, float x, float y, bool touchable);
    void addActorAttributes(const gdx::Actor& actor);
    void appendColor(const gdx::Color& color);
    std::optional<std::string> findDrawableName(
        const std::shared_ptr<gdx::Drawable>& drawable) const;
    AddToStringBuilderFactory getActorDescriptiveName(const gdx::Actor& actor) const;
    static void appendLimited(std::string& sb, std::string_view text);
    void layoutLabel(const gdx::Stage& stage);
    void drawDebugOutline(const gdx::Stage& stage,
                          const gdx::Actor& actor,
                          gdx::SpriteBatch& fallbackBatch);
    void drawAxes(const gdx::Stage& stage, gdx::SpriteBatch& fallbackBatch);

    static gdx::Vector2 parentToLocalCoordinates(const gdx::Actor& actor, gdx::Vector2 parentCoords);
    static std::string simpleClassName(const gdx::Actor& actor);

    std::shared_ptr<DebugLabel> label_;
    gdx::Vector2 mouseCoords_;
    gdx::Vector2 tmpVec_;
    gdx::Color axisColor_;
    std::string sb_;
    gdx::SpriteBatch fallbackBatch_;
};

} // namespace unciv::ui::screens::basescreen
