#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"

namespace unciv::ui::components {

/**
 * Performance-optimized Group subclass with transforms disabled (`isTransform = false`).
 *
 * Mirrors `com.unciv.ui.components.NonTransformGroup` 1:1.
 */
class NonTransformGroup : public gdx::Group {
public:
    NonTransformGroup();
    ~NonTransformGroup() override = default;

    // Reduces need to check isTransform twice in every draw call
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

protected:
    /** Helper mirroring LibGDX `Group.drawChildren(batch, parentAlpha)`. */
    void drawChildren(gdx::SpriteBatch& batch, float parentAlpha);
};

} // namespace unciv::ui::components
