#pragma once

#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::overviewscreen {

class EmpireOverviewScreen;
class UnitOverviewTab;

/**
 * Static factory creating the Unit Supply expandable breakdown widget shown at the top
 * of `UnitOverviewTab`.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.UnitSupplyTable` 1:1.
 */
class UnitSupplyTable {
public:
    UnitSupplyTable() = delete;

    static std::shared_ptr<components::widgets::ExpanderTab> create(
        EmpireOverviewScreen* overviewScreen,
        UnitOverviewTab& unitOverviewTab,
        const logic::civilization::Civilization& viewingPlayer,
        float supplyTableWidth);

private:
    static void addLabeledValue(gdx::Table& table, const std::string& label, int value);
    static void addLabeledValue(gdx::Table& table, const std::string& label, const std::string& value);
};

} // namespace unciv::ui::screens::overviewscreen
