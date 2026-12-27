#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"

#include <memory>

namespace unciv::ui::images {

/**
 * Either `gdx::Image` or `gdx::Drawable` reports its texture width/height as min width/height,
 * and `Image::getPrefWidth`/`getPrefHeight` always returns its drawable's `minWidth`/`minHeight`.
 *
 * This causes `Image::getPrefWidth`/`getPrefHeight` to ignore any explicit width/height set via
 * `setSize`. To fix this, this class provides a custom implementation of `getPrefWidth` and
 * `getPrefHeight`.
 *
 * Mirrors `com.unciv.ui.images.ImageWithCustomSize` 1:1.
 */
class ImageWithCustomSize : public gdx::Image {
public:
    explicit ImageWithCustomSize(std::shared_ptr<gdx::Drawable> drawable);
    explicit ImageWithCustomSize(const gdx::TextureRegion& region);

    ~ImageWithCustomSize() override = default;

    float getPrefWidth() const override;
    float getPrefHeight() const override;
};

} // namespace unciv::ui::images
