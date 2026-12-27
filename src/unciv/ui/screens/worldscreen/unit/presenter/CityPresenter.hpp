#pragma once

#include "unciv/logic/map/HexMath.hpp"
#include "unciv/ui/screens/worldscreen/unit/presenter/SummaryPresenter.hpp"
#include "unciv/ui/screens/worldscreen/unit/presenter/UnitPresenter.hpp"
#include "unciv/view/ForeignCityView.hpp"

#include <optional>

namespace unciv::ui::screens::worldscreen::unit::presenter {

/**
 * `UnitTable` presenter displaying a selected city's name, health, combat strengths,
 * and click-to-rename trigger.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.presenter.CityPresenter` 1:1.
 */
class CityPresenter : public UnitTablePresenter {
public:
    std::optional<view::ForeignCityView> selectedCity;

    CityPresenter(UnitTable& unitTable, UnitPresenter& unitPresenter);
    ~CityPresenter() override = default;

    std::optional<logic::map::HexCoord> position() const override;

    bool selectCity(const view::ForeignCityView& city);

    void updateWhenNeeded() override;

private:
    UnitTable& unitTable_;
    UnitPresenter& unitPresenter_;
};

} // namespace unciv::ui::screens::worldscreen::unit::presenter
