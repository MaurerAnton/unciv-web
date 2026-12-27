#pragma once

#include "unciv/ui/components/tilegroups/citybutton/CityButton.hpp"
#include "unciv/ui/components/widgets/BorderedTable.hpp"

namespace unciv::ui::components::tilegroups::citybutton {

/**
 * This is the topmost badge showing number of air units above the main city button
 * and defence badge.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.citybutton.AirUnitTable` 1:1.
 */
class AirUnitTable : public widgets::BorderedTable {
public:
    /**
     * @param cityView City whose nation colors style the badge.
     * @param numberOfUnits Number of stationed air units to display.
     * @param size Used both as size for the aircraft icon and font size for the [numberOfUnits] label.
     */
    AirUnitTable(view::ForeignCityView& cityView, int numberOfUnits, float size = 14.0f);
    ~AirUnitTable() override = default;
};

} // namespace unciv::ui::components::tilegroups::citybutton
