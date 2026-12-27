#pragma once

#include "unciv/logic/map/HexMath.hpp"
#include "unciv/ui/screens/worldscreen/unit/presenter/SummaryPresenter.hpp"
#include "unciv/view/SpyView.hpp"

#include <optional>

namespace unciv::ui::screens::worldscreen::unit::presenter {

/**
 * `UnitTable` presenter displaying the currently selected spy's name, icon, and rank stars.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.presenter.SpyPresenter` 1:1.
 */
class SpyPresenter : public UnitTablePresenter {
public:
    std::optional<view::SpyView> selectedSpy;

    explicit SpyPresenter(UnitTable& unitTable);
    ~SpyPresenter() override = default;

    std::optional<logic::map::HexCoord> position() const override;

    void selectSpy(std::optional<view::SpyView> spyView = std::nullopt);
    void selectSpy(const view::SpyView* spyView);

    bool shouldBeShown() const override;
    void updateWhenNeeded() override;

private:
    UnitTable& unitTable_;
};

} // namespace unciv::ui::screens::worldscreen::unit::presenter
