#include "unciv/ui/components/tilegroups/citybutton/DefenceTable.hpp"

#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <string>

namespace unciv::ui::components::tilegroups::citybutton {

DefenceTable::DefenceTable(view::ForeignCityView& cityView,
                           const logic::civilization::Civilization& selectedCiv)
    : widgets::BorderedTable(
          "WorldScreen/CityButton/DefenceTable",
          models::skins::SkinStrings::roundedTopEdgeRectangleSmallShape,
          models::skins::SkinStrings::roundedTopEdgeRectangleSmallBorderShape) {
    pad(2.0f, 3.0f, 0.0f, 3.0f);

    borderSize = 4.0f;
    bgColor = images::ImageGetter::charcoal();

    const auto hooks = CityButton::getRuntimeHooks();
    const bool ownedByViewer = hooks.isCityOwnedByViewer && hooks.isCityOwnedByViewer(cityView);
    const bool atWar = hooks.isCityAtWarWith && hooks.isCityAtWarWith(cityView, selectedCiv);

    if (ownedByViewer) {
        bgBorderColor = extensions::colorFromRGB(255, 237, 200);
    } else if (atWar) {
        bgBorderColor = gdx::Color::RED;
    } else {
        bgBorderColor = images::ImageGetter::charcoal();
    }

    const int cityStrength =
        hooks.getCityDefendingStrength ? hooks.getCityDefendingStrength(cityView) : 0;
    const std::string strengthText =
        std::string(fonts::Fonts::strengthStr) + std::to_string(cityStrength);
    auto cityStrengthLabel =
        extensions::toLabel(strengthText, gdx::Color::WHITE, 12, gdx::Align::center);
    add(cityStrengthLabel).grow().center();
}

} // namespace unciv::ui::components::tilegroups::citybutton
