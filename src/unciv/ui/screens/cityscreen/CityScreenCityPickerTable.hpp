#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <optional>

namespace unciv::ui::screens::cityscreen {

class CityScreen;

/**
 * Widget for the City Screen -
 * the panel at bottom center showing the city name and offering arrows to cycle through the cities.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.CityScreenCityPickerTable` 1:1.
 */
class CityScreenCityPickerTable : public gdx::Table {
public:
    explicit CityScreenCityPickerTable(CityScreen& cityScreenRef);
    ~CityScreenCityPickerTable() override = default;

    void update();

private:
    CityScreen& cityScreen_;
    std::optional<view::MapUnitView> garrisonCache_;
};

} // namespace unciv::ui::screens::cityscreen
