#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/IconCircleGroup.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::screens::worldscreen::minimap {

/**
 * Class that unifies the behaviour of the little green map overlay toggle buttons shown next to
 * the minimap.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.minimap.MapOverlayToggleButton` 1:1.
 */
class MapOverlayToggleButton : public components::widgets::IconCircleGroup<gdx::Image> {
public:
    /**
     * @param iconPath Path to an Image to display, fetched via `ImageGetter::getImage`.
     * @param iconSize Inner icon size (2.0f outer circle will be added).
     * @param getter   Function returning the current backing state of the toggle.
     * @param setter   Function setting the backing state of the toggle.
     */
    MapOverlayToggleButton(const std::string& iconPath,
                           float iconSize,
                           std::function<bool()> getter,
                           std::function<void(bool)> setter);

    /** Convenience constructor using the upstream default `iconSize = 30.0f`. */
    MapOverlayToggleButton(const std::string& iconPath,
                           std::function<bool()> getter,
                           std::function<void(bool)> setter);

    ~MapOverlayToggleButton() override = default;

    /** Toggle overlay. Called on click. */
    void toggle();

    /** Update. Called via `WorldScreen.shouldUpdate` on toggle. */
    void update();

private:
    static std::shared_ptr<gdx::Image> createSizedIcon(const std::string& iconPath,
                                                       float iconSize);

    std::function<bool()> getter_;
    std::function<void(bool)> setter_;
};

} // namespace unciv::ui::screens::worldscreen::minimap
