#include "unciv/ui/screens/worldscreen/minimap/MapOverlayToggleButton.hpp"

#include "unciv/GUI.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <utility>

namespace unciv::ui::screens::worldscreen::minimap {

std::shared_ptr<gdx::Image> MapOverlayToggleButton::createSizedIcon(const std::string& iconPath,
                                                                    float iconSize) {
    auto image = images::ImageGetter::getImage(iconPath);
    if (image) {
        components::extensions::setSize(*image, iconSize);
    }
    return image;
}

MapOverlayToggleButton::MapOverlayToggleButton(const std::string& iconPath,
                                               float iconSize,
                                               std::function<bool()> getter,
                                               std::function<void(bool)> setter)
    : components::widgets::IconCircleGroup<gdx::Image>(
          iconSize + 2.0f,
          createSizedIcon(iconPath, iconSize),
          false),
      getter_(std::move(getter)),
      setter_(std::move(setter)) {
    if (circle) {
        if (!circle->getDrawable()) {
            circle->setDrawable(images::ImageGetter::getCircleDrawable());
        }
        circle->setColor(images::ImageGetter::charcoal());
    }
    components::input::onClick(*this, [this]() { toggle(); });
}

MapOverlayToggleButton::MapOverlayToggleButton(const std::string& iconPath,
                                               std::function<bool()> getter,
                                               std::function<void(bool)> setter)
    : MapOverlayToggleButton(iconPath, 30.0f, std::move(getter), std::move(setter)) {}

void MapOverlayToggleButton::toggle() {
    if (getter_ && setter_) {
        setter_(!getter_());
    }
    GUI::setUpdateWorldOnNextRender();
    // Setting worldScreen.shouldUpdate implicitly causes this.update() to be called by the
    // WorldScreen on the next update.
}

void MapOverlayToggleButton::update() {
    if (actor && getter_) {
        actor->getColor().a = getter_() ? 1.0f : 0.5f;
    }
}

} // namespace unciv::ui::screens::worldscreen::minimap
