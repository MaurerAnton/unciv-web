#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/tilegroups/citybutton/CityButton.hpp"

namespace unciv::ui::components::tilegroups::citybutton {

/**
 * Bottom-most decoration showing zero or more icons
 * (blockaded, connected to capital, resistance, puppet, razing, WLTK),
 * goes below main button and city-state influence bar.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.citybutton.StatusTable` 1:1.
 */
class StatusTable : public gdx::Table {
public:
    explicit StatusTable(view::ForeignCityView& cityView, float iconSize = 18.0f);
    ~StatusTable() override = default;
};

} // namespace unciv::ui::components::tilegroups::citybutton
