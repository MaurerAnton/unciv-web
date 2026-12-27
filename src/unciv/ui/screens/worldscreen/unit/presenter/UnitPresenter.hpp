#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/ui/screens/worldscreen/unit/presenter/SummaryPresenter.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::worldscreen::unit::presenter {

/**
 * `UnitTable` presenter displaying one or more selected `MapUnitView` instances,
 * including stats, promotions, timed statuses, unit rename trigger, and Civilopedia link.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.presenter.UnitPresenter` 1:1.
 */
class UnitPresenter : public UnitTablePresenter {
public:
    /** This is in preparation for multi-select and multi-move. */
    std::vector<view::MapUnitView> selectedUnits;

    /** Whether the (first) selected unit is in unit-swapping mode. */
    bool selectedUnitIsSwapping = false;

    /** Whether the (first) selected unit is in road-connecting mode. */
    bool selectedUnitIsConnectingRoad = false;

    UnitPresenter(UnitTable& unitTable, worldscreen::WorldScreen& worldScreen);
    ~UnitPresenter() override = default;

    std::optional<view::MapUnitView> selectedUnit() const;
    std::optional<view::MapUnitView> getSelectedUnit() const { return selectedUnit(); }

    std::optional<logic::map::HexCoord> position() const override;

    void selectUnit(std::optional<view::MapUnitView> unitView = std::nullopt, bool append = false);
    void selectUnit(const view::MapUnitView* unitView, bool append = false);

    void update() override;
    void updateWhenNeeded() override;

private:
    static std::string buildNameLabelText(const view::MapUnitView& unit);

    UnitTable& unitTable_;
    worldscreen::WorldScreen& worldScreen_;
};

} // namespace unciv::ui::screens::worldscreen::unit::presenter
