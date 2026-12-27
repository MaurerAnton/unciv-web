#include "unciv/ui/components/tilegroups/citybutton/AirUnitTable.hpp"

#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

namespace unciv::ui::components::tilegroups::citybutton {

AirUnitTable::AirUnitTable(view::ForeignCityView& cityView, int numberOfUnits, float size)
    : widgets::BorderedTable(
          "WorldScreen/CityButton/AirUnitTable",
          models::skins::SkinStrings::roundedEdgeRectangleSmallShape,
          models::skins::SkinStrings::roundedEdgeRectangleSmallShape) {
    pad(2.0f, 10.0f, 2.0f, 10.0f);

    const auto hooks = CityButton::getRuntimeHooks();
    const gdx::Color textColor = detail::resolveCityCivInnerColor(hooks, cityView);
    const gdx::Color nationOuterColor = detail::resolveCityNationOuterColor(hooks, cityView);
    bgColor = nationOuterColor;
    bgBorderColor = nationOuterColor;

    auto aircraftImage = images::ImageGetter::getImage("OtherIcons/Aircraft");
    aircraftImage->setColor(textColor);
    aircraftImage->setSize(size, size);

    add(aircraftImage);
    add(extensions::toLabel(
        models::translations::tr(numberOfUnits), textColor, static_cast<int>(size)));
}

} // namespace unciv::ui::components::tilegroups::citybutton
