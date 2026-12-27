#pragma once

#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/ui/components/tilegroups/citybutton/CityButton.hpp"
#include "unciv/ui/components/widgets/BorderedTable.hpp"

namespace unciv::ui::components::tilegroups::citybutton {

/**
 * This is the little badge showing city defence, just above the main button,
 * below the air unit indicator.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.citybutton.DefenceTable` 1:1.
 */
class DefenceTable : public widgets::BorderedTable {
public:
    DefenceTable(view::ForeignCityView& cityView,
                 const logic::civilization::Civilization& selectedCiv);
    ~DefenceTable() override = default;
};

} // namespace unciv::ui::components::tilegroups::citybutton
