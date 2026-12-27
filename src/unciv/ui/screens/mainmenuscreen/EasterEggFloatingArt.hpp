#pragma once

#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"

#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens::mainmenuscreen {

/**
 * Animated seasonal Easter-egg artwork floating across the main menu stage along randomized
 * chord trajectories with randomized LibGDX interpolations.
 *
 * Mirrors `com.unciv.ui.screens.mainmenuscreen.EasterEggFloatingArt : WidgetGroup` 1:1.
 */
class EasterEggFloatingArt : public gdx::WidgetGroup {
public:
    /**
     * Constructs an `EasterEggFloatingArt` for `name` (loading `"EasterEggs/<name>1..99"`) and,
     * if any matching textures exist, sets `fillParent`, attaches it to `stage`, and begins
     * spawning animated floating images.
     */
    static std::shared_ptr<EasterEggFloatingArt> create(gdx::Stage& stage, const std::string& name);

    EasterEggFloatingArt(gdx::Stage& stage, const std::string& name);
    ~EasterEggFloatingArt() override = default;

    /**
     * Attaches this `WidgetGroup` to `stage` via `shared_from_this()` and begins the animation
     * loop if images were found and it is not already attached.
     */
    void attachToStage(gdx::Stage& stage);

    const std::vector<std::shared_ptr<gdx::Image>>& getImages() const noexcept { return images_; }
    float getCenterX() const noexcept { return centerX_; }
    float getCenterY() const noexcept { return centerY_; }
    float getPlacementRadius() const noexcept { return placementRadius_; }

private:
    void nextImage();
    void animateImage(gdx::Image& image, float moveByX, float moveByY);

    static gdx::Interpolation pickRandomInterpolation(int index);

    std::vector<std::shared_ptr<gdx::Image>> images_;
    float centerX_ = 0.0f;
    float centerY_ = 0.0f;
    float placementRadius_ = 0.0f;
    bool started_ = false;
};

} // namespace unciv::ui::screens::mainmenuscreen
