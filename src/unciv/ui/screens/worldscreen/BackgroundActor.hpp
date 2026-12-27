#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::worldscreen {

/**
 * An Actor that draws a Drawable [background], preferably a `gdx::NinePatchDrawable` created
 * by `ImageGetter::getRoundedEdgeRectangle`, meant to work in Table Cells and to be overlaid
 * with other Widgets.
 *
 * The drawable's center can be moved to any of the corners or vertex centers using `align`,
 * which will also scale the drawable up by factor 2 and clip to the original rectangle.
 * This can be used to draw rectangles with one or two rounded corners.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.BackgroundActor` 1:1.
 */
class BackgroundActor : public gdx::Actor {
public:
    /**
     * Optional rendering hooks for scissor/clip regions when a graphics backend provides
     * LibGDX-equivalent `Actor::clipBegin()` / `Actor::clipEnd()`.
     * Falls back to `ClippingImage::RuntimeHooks` and stage-overlap testing when unset.
     */
    struct RuntimeHooks {
        /** Begins clipping to this actor's bounds; returns true if the clip area is non-empty. */
        std::function<bool(const gdx::Actor& actor, float x, float y, float width, float height)>
            clipBegin;

        /** Ends the most recent scissor/clip region started by `clipBegin`. */
        std::function<void(const gdx::Actor& actor)> clipEnd;
    };

    /** Drawable rendered by this background actor (`val background: Drawable`). */
    std::shared_ptr<gdx::Drawable> background;

    /**
     * @param backgroundDrawable The drawable to render.
     * @param align An `gdx::Align` constant specifying which corner of the `BackgroundActor`
     *              rectangle the center of `background` should be placed at.
     */
    BackgroundActor(std::shared_ptr<gdx::Drawable> backgroundDrawable, int align);

    ~BackgroundActor() override = default;

    /** Always ignores hit-testing so pointer events pass through. */
    gdx::Actor* hit(float x, float y, bool touchable) override;

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    /**
     * Clips drawing to this actor's local bounds `(0, 0, width, height)`,
     * mirroring LibGDX `Actor.clipBegin()`.
     */
    bool clipBegin() const;

    /** Ends clipping started by `clipBegin()`, mirroring LibGDX `Actor.clipEnd()`. */
    void clipEnd() const;

    /**
     * Registers `BackgroundActor` creation into `MainMenuScreen::RuntimeHooks::createBackgroundActor`
     * while preserving any callbacks already installed (idempotent).
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static constexpr bool isCenterHorizontal(int align) noexcept {
        return (align & gdx::Align::left) == 0 && (align & gdx::Align::right) == 0;
    }

    static constexpr bool isCenterVertical(int align) noexcept {
        return (align & gdx::Align::top) == 0 && (align & gdx::Align::bottom) == 0;
    }

    static constexpr bool isLeft(int align) noexcept {
        return (align & gdx::Align::left) != 0;
    }

    static constexpr bool isBottom(int align) noexcept {
        return (align & gdx::Align::bottom) != 0;
    }

    void drawBackground(gdx::SpriteBatch& batch, float parentAlpha);
    void drawBackground(gdx::SpriteBatch& batch,
                        float parentAlpha,
                        float drawX,
                        float drawY,
                        float drawW,
                        float drawH);

    float widthMultiplier_ = 1.0f;
    float heightMultiplier_ = 1.0f;
    bool noClip_ = true;
    float xOffset_ = 0.0f;
    float yOffset_ = 0.0f;
};

} // namespace unciv::ui::screens::worldscreen
