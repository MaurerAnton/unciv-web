#include "unciv/ui/components/input/ClickableCircle.hpp"

#include <algorithm>

namespace unciv::ui::components::input {

void DebugShapeRenderer::set(ShapeType shapeType) {
    type = shapeType;
    if (onSetType) onSetType(shapeType);
}

void DebugShapeRenderer::setColor(const gdx::Color& c) {
    color = c;
    if (onSetColor) onSetColor(c);
}

void DebugShapeRenderer::circle(float x, float y, float radius) {
    if (onCircle) onCircle(x, y, radius);
}

void DebugShapeRenderer::rect(float x, float y, float width, float height) {
    if (onRect) onRect(x, y, width, height);
}

ClickableCircle::ClickableCircle(float size) {
    setTouchable(gdx::Touchable::enabled);
    setTransform(false);
    setSize(size, size);
}

void ClickableCircle::setWidth(float w) {
    gdx::Group::setWidth(w);
    sizeChanged();
}

void ClickableCircle::setHeight(float h) {
    gdx::Group::setHeight(h);
    sizeChanged();
}

void ClickableCircle::setSize(float w, float h) {
    gdx::Group::setSize(w, h);
    sizeChanged();
}

void ClickableCircle::setBounds(float x, float y, float w, float h) {
    gdx::Group::setBounds(x, y, w, h);
    sizeChanged();
}

void ClickableCircle::sizeChanged() {
    center_.set(width_ / 2.0f, height_ / 2.0f);
    const float size = std::max(height_, width_);
    maxDst2_ = size * size / 4.0f; // squared radius
}

gdx::Actor* ClickableCircle::hit(float x, float y, bool /*touchable*/) {
    return center_.dst2(x, y) < maxDst2_ ? this : nullptr;
}

void ClickableCircle::draw(gdx::SpriteBatch&, float) {}

void ClickableCircle::drawDebugBounds(DebugShapeRenderer* shapes) const {
    if (!debug_ || shapes == nullptr || stage_ == nullptr) return;
    shapes->set(DebugShapeRenderer::ShapeType::Line);
    // LibGDX Stage.debugColor default is Color(0, 1, 0, 0.85f).
    shapes->setColor(gdx::Color(0.0f, 1.0f, 0.0f, 0.85f));
    shapes->circle(x_ + width_ * 0.5f, y_ + height_ * 0.5f, width_ * 0.5f);
    gdx::Color rectColor = gdx::Color::GRAY;
    rectColor.a = 0.33f;
    shapes->setColor(rectColor);
    shapes->rect(x_, y_, width_, height_);
}

} // namespace unciv::ui::components::input
