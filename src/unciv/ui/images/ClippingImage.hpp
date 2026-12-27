#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::images {

/**
 * Image that is constrained by the size of its parent. Instead of spilling over if it is larger
 * than the parent, the spilling parts simply get clipped off.
 *
 * Mirrors `com.unciv.ui.images.ClippingImage` 1:1.
 */
class ClippingImage : public gdx::Image {
public:
    /**
     * Optional rendering hooks for scissor/clip regions when a graphics backend provides
     * LibGDX-equivalent `Actor::clipBegin(x, y, width, height)` / `Actor::clipEnd()`.
     */
    struct RuntimeHooks {
        /** Begins clipping in actor-local coordinates; returns true if the clip area is non-empty. */
        std::function<bool(const gdx::Actor& actor, float x, float y, float width, float height)>
            clipBegin;

        /** Ends the most recent scissor/clip region started by `clipBegin`. */
        std::function<void(const gdx::Actor& actor)> clipEnd;
    };

    explicit ClippingImage(std::shared_ptr<gdx::Drawable> drawable);

    ~ClippingImage() override = default;

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    /**
     * Clips drawing to the given rectangle in this actor's local coordinate space,
     * mirroring `Actor.clipBegin(x, y, width, height)` in LibGDX.
     */
    bool clipBegin(float x, float y, float width, float height) const;

    /** Ends clipping started by `clipBegin`, mirroring `Actor.clipEnd()` in LibGDX. */
    void clipEnd() const;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::ui::images
