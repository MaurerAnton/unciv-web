#include "unciv/ui/components/NonTransformGroup.hpp"

namespace unciv::ui::components {

NonTransformGroup::NonTransformGroup() {
    setTransform(false);
}

void NonTransformGroup::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    drawChildren(batch, parentAlpha);
}

void NonTransformGroup::drawChildren(gdx::SpriteBatch& batch, float parentAlpha) {
    if (!isVisible()) {
        return;
    }
    const float alpha = parentAlpha * color_.a;
    for (const auto& child : children_) {
        if (child && child->isVisible()) {
            child->draw(batch, alpha);
        }
    }
}

} // namespace unciv::ui::components
