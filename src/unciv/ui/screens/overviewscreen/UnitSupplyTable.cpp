#include "unciv/ui/screens/overviewscreen/UnitSupplyTable.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/ui/components/NonTransformGroup.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/overviewscreen/UnitOverviewTab.hpp"
#include "unciv/ui/screens/overviewscreen/UnitOverviewTabHelpers.hpp"

#include <optional>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

std::shared_ptr<components::widgets::ExpanderTab> UnitSupplyTable::create(
    EmpireOverviewScreen* overviewScreen,
    UnitOverviewTab& unitOverviewTab,
    const logic::civilization::Civilization& viewingPlayer,
    float supplyTableWidth) {
    const auto& stats = viewingPlayer.stats;
    const int deficit = stats.getUnitSupplyDeficit();

    std::shared_ptr<gdx::Actor> icon;
    if (deficit > 0) {
        auto group = std::make_shared<components::NonTransformGroup>();
        group->setSize(36.0f, 36.0f);
        auto image = images::ImageGetter::getImage("OtherIcons/ExclamationMark");
        image->setColor(gdx::Color::FIREBRICK);
        image->setSize(36.0f, 36.0f);
        components::extensions::center(*image, *group);
        image->setOrigin(gdx::Align::center);
        group->addActor(std::move(image));
        icon = std::move(group);
    }

    UnitOverviewTab* tabPtr = &unitOverviewTab;
    const int baseSupply = stats.getBaseUnitSupply();
    const int fromCities = stats.getUnitSupplyFromCities();
    const int fromPop = stats.getUnitSupplyFromPop();
    const int totalSupply = stats.getUnitSupply();
    const int inUse = viewingPlayer.units.getCivUnitsSize();
    const int penaltyPercent = static_cast<int>(stats.getUnitSupplyProductionPenalty());

    components::widgets::ExpanderTab::Config config;
    config.title = "Unit Supply";
    config.fontSize = Constants::defaultFontSize;
    config.icon = std::move(icon);
    config.startsOutOpened = deficit > 0;
    config.defaultPad = 0.0f;
    config.expanderWidth = supplyTableWidth;
    config.onChange = [overviewScreen, tabPtr]() {
        const auto hooks = UnitOverviewTabHelpers::getRuntimeHooks();
        if (hooks.resizeOverviewPage && overviewScreen != nullptr && tabPtr != nullptr) {
            hooks.resizeOverviewPage(*overviewScreen, *tabPtr);
        }
    };
    config.initContent = [baseSupply, fromCities, fromPop, totalSupply, inUse, deficit,
                          penaltyPercent, supplyTableWidth](gdx::Table& inner) {
        gdx::Cell& defs = inner.defaults().pad(5.0f);
        defs.fillX_ = 0.0f;
        defs.fillY_ = 0.0f;

        inner.setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
            "OverviewScreen/UnitOverviewTab/UnitSupplyTable",
            std::nullopt,
            components::extensions::darken(
                basescreen::BaseScreen::skinStrings.skinConfig.baseColor, 0.6f)));

        addLabeledValue(inner, "Base Supply", baseSupply);
        addLabeledValue(inner, "Cities", fromCities);
        addLabeledValue(inner, "Population", fromPop);
        components::extensions::addSeparator(inner);
        addLabeledValue(inner, "Total Supply", totalSupply);
        addLabeledValue(inner, "In Use", inUse);
        components::extensions::addSeparator(inner);
        addLabeledValue(inner, "Supply Deficit", deficit);
        addLabeledValue(inner, "Production Penalty", std::to_string(penaltyPercent) + "%");

        if (deficit > 0) {
            auto penaltyLabel = components::extensions::toLabel(
                "Increase your supply or reduce the amount of units to remove the production penalty",
                gdx::Color::FIREBRICK);
            penaltyLabel->setWrap(true);
            inner.add(std::move(penaltyLabel)).colspan(2).left().width(supplyTableWidth).row();
        }
    };

    return std::make_shared<components::widgets::ExpanderTab>(std::move(config));
}

void UnitSupplyTable::addLabeledValue(gdx::Table& table, const std::string& label, int value) {
    table.add(components::extensions::toLabel(label)).left();
    table.add(components::extensions::toLabel(value)).right().row();
}

void UnitSupplyTable::addLabeledValue(gdx::Table& table,
                                      const std::string& label,
                                      const std::string& value) {
    table.add(components::extensions::toLabel(label)).left();
    table.add(components::extensions::toLabel(value)).right().row();
}

} // namespace unciv::ui::screens::overviewscreen
