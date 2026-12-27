#include "unciv/ui/screens/worldscreen/ZoomButtonPair.hpp"

#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <memory>
#include <utility>

namespace unciv::ui::screens::worldscreen {

ZoomButtonPair::ZoomButtonPair(components::widgets::ZoomableScrollPane& mapHolder)
    : mapHolder_(mapHolder) {
    addButton("+", [this]() {
        mapHolder_.zoomIn();
    }).padRight(10.0f);
    // Figure / en-dash U+2013, not minus, looks better.
    addButton("\xE2\x80\x93", [this]() {
        mapHolder_.zoomOut();
    });
    pack();
}

gdx::Cell& ZoomButtonPair::addButton(const std::string& text, std::function<void()> action) {
    auto button = std::make_shared<gdx::TextButton>(
        text, basescreen::BaseScreen::defaultTextButtonStyle);
    if (auto lbl = button->getLabel()) {
        components::extensions::setFontSize(*lbl, 30);
        lbl->setAlignment(gdx::Align::center);
    }
    components::input::onClick(*button, std::move(action));
    return add(button);
}

} // namespace unciv::ui::screens::worldscreen
