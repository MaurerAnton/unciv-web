#pragma once

#include "unciv/ui/components/tilegroups/citybutton/CityButton.hpp"
#include "unciv/ui/components/widgets/BorderedTable.hpp"

namespace unciv::ui::components::tilegroups::citybutton {

/**
 * This is the main "button" inside [CityButton], the one with a rounded edge look,
 * excluding the air units / defence badges above and influence / status indicators below.
 *
 * It's the only touchable component of `CityButton`.
 *
 * Components (* only if you're allowed to see - you're owner, spectator, debug flag):
 * - population number
 * - pop growth bar (vertical)*
 * - capital indicator icon
 * - name
 * - religion icon (unless [forPopup] is `true`)
 * - construction turns to completion* ('infinity' for perpetual constructions, "-" for idle)
 * - construction progress bar* (showing 0% for perpetual constructions)
 * - construction icon* (perpetual ones show empty space instead)
 * - nation or city-state icon (unless yours)
 *
 * Mirrors `com.unciv.ui.components.tilegroups.citybutton.CityTable` 1:1.
 */
class CityTable : public widgets::BorderedTable {
public:
    explicit CityTable(view::ForeignCityView& city, bool forPopup = false);
    ~CityTable() override = default;

private:
    void addCityPopNumber(const view::ForeignCityView& city);
    void addCityGrowthBar(const view::CityView& city);
    void addCityText(const view::ForeignCityView& city, bool forPopup);
    void addCityConstruction(const view::CityView& city);
    void addCivIcon(const view::ForeignCityView& city);
};

} // namespace unciv::ui::components::tilegroups::citybutton
