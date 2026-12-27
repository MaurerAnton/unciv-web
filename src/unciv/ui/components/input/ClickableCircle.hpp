#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"

#include <functional>

namespace unciv::ui::components::input {

/**
 * Minimal abstraction for Scene2D debug shape drawing (circle + rect outline) mirroring
 * LibGDX `ShapeRenderer` usage in `ClickableCircle::drawDebugBounds`.
 */
struct DebugShapeRenderer {
    enum class ShapeType { Point, Line, Filled };

    ShapeType type = ShapeType::Line;
    gdx::Color color = gdx::Color::WHITE;

    std::function<void(ShapeType)> onSetType;
    std::function<void(const gdx::Color&)> onSetColor;
    std::function<void(float x, float y, float radius)> onCircle;
    std::function<void(float x, float y, float width, float height)> onRect;

    void set(ShapeType shapeType);
    void setColor(const gdx::Color& c);
    void circle(float x, float y, float radius);
    void rect(float x, float y, float width, float height);
};

/**
 * Invisible Widget that supports detecting clicks in a circular area.
 *
 * (An Image Actor does not respect alpha for its hit area, it's always square,
 *  so this provides a clickable circle.)
 *
 * - Usage: instantiate, position and overlay on something with `addActor`, add listener using `onActivation`.
 * - This is a non-transforming `Group`, and adding children will not work.
 * - Scene2D debug mode draws the hit circle and a faint rectangle for the normal bounds.
 *
 * Mirrors `com.unciv.ui.components.input.ClickableCircle`.
 */
class ClickableCircle : public gdx::Group {
public:
    explicit ClickableCircle(float size);
    ~ClickableCircle() override = default;

    void setWidth(float w) override;
    void setHeight(float h) override;
    void setSize(float w, float h) override;
    void setBounds(float x, float y, float w, float h) override;

    /** Recomputes hit circle center and squared radius whenever bounds change. */
    virtual void sizeChanged();

    gdx::Actor* hit(float x, float y, bool touchable) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    void setDebug(bool enabled) { debug_ = enabled; }
    bool getDebug() const { return debug_; }

    /** Draws the debug hit circle and faint bounding box matching `ClickableCircle.drawDebugBounds`. */
    virtual void drawDebugBounds(DebugShapeRenderer* shapes) const;

    const gdx::Vector2& center() const { return center_; }
    float maxDst2() const { return maxDst2_; }

private:
    gdx::Vector2 center_;
    float maxDst2_ = 0.0f;
    bool debug_ = false;
};

} // namespace unciv::ui::components::input
