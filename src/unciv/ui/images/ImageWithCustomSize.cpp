#include "unciv/ui/images/ImageWithCustomSize.hpp"

#include <utility>

namespace unciv::ui::images {

ImageWithCustomSize::ImageWithCustomSize(std::shared_ptr<gdx::Drawable> drawable)
    : gdx::Image(std::move(drawable)) {}

ImageWithCustomSize::ImageWithCustomSize(const gdx::TextureRegion& region)
    : ImageWithCustomSize(std::make_shared<gdx::TextureRegionDrawable>(region)) {}

float ImageWithCustomSize::getPrefWidth() const {
    if (getWidth() > 0.0f) {
        return getWidth();
    }
    const auto drawable = getDrawable();
    if (drawable != nullptr) {
        return drawable->getMinWidth();
    }
    return 0.0f;
}

float ImageWithCustomSize::getPrefHeight() const {
    if (getHeight() > 0.0f) {
        return getHeight();
    }
    const auto drawable = getDrawable();
    if (drawable != nullptr) {
        return drawable->getMinHeight();
    }
    return 0.0f;
}

} // namespace unciv::ui::images
