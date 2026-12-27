#include "unciv/ui/screens/cityscreen/CitizenManagementTable.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/city/CityFocus.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"
#include "unciv/view/CivView.hpp"

#include <optional>
#include <string>
#include <utility>

namespace unciv::ui::screens::cityscreen {

CitizenManagementTable::CitizenManagementTable(CityScreen& cityScreenRef)
    : gdx::Table(),
      cityScreen(cityScreenRef),
      cityView_(cityScreenRef.cityView) {}

void CitizenManagementTable::update() {
    clearChildren();

    const gdx::Color colorSelected = basescreen::BaseScreen::getSkin().getColor("selection");
    const gdx::Color colorButton = basescreen::BaseScreen::getSkin().getColor("color");

    auto topTable = std::make_shared<gdx::Table>(); // holds 2 buttons
    // effectively a button, but didn't want to rewrite TextButton style
    // and much more compact and can control backgrounds easily based on settings
    auto resetLabel = components::extensions::toLabel("Reset Citizens");
    auto resetCell = std::make_shared<gdx::Table>();
    resetCell->add(resetLabel).pad(5.0f);
    if (cityScreen.canCityBeChanged()) {
        resetCell->setTouchable(gdx::Touchable::enabled);
        components::input::onActivation(
            *resetCell,
            components::input::KeyboardBinding::ResetCitizens,
            [this]() {
                cityView_.tryReassignPopulation(true);
                cityScreen.updateAsync();
            });
    }
    resetCell->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "CityScreen/CitizenManagementTable/ResetCell",
        std::nullopt,
        colorButton));
    topTable->add(resetCell).pad(3.0f);

    auto avoidLabel = components::extensions::toLabel("Avoid Growth");
    auto avoidCell = std::make_shared<gdx::Table>();
    avoidCell->add(avoidLabel).pad(5.0f);
    if (cityScreen.canCityBeChanged()) {
        avoidCell->setTouchable(gdx::Touchable::enabled);
        components::input::onActivation(
            *avoidCell,
            components::input::KeyboardBinding::AvoidGrowth,
            [this]() {
                cityView_.tryToggleAvoidGrowth();
                cityScreen.updateAsync();
            });
    }
    avoidCell->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "CityScreen/CitizenManagementTable/AvoidCell",
        std::nullopt,
        cityView_.avoidGrowth() ? colorSelected : colorButton));
    topTable->add(avoidCell).pad(3.0f);
    add(topTable).colspan(numCol_).growX();
    row();

    auto focusLabel = components::extensions::toLabel("Citizen Focus");
    auto focusCell = std::make_shared<gdx::Table>();
    focusCell->add(focusLabel).pad(5.0f);
    add(focusCell).colspan(numCol_).growX().pad(3.0f);
    row();

    int currCol = numCol_;
    auto defaultTable = std::make_shared<gdx::Table>();
    for (const logic::city::CityFocus focus : logic::city::CityFocusUtil::entries()) {
        if (!logic::city::CityFocusUtil::tableEnabled(focus)) {
            continue;
        }
        if (focus == logic::city::CityFocus::FaithFocus &&
            !cityView_.viewingCiv().isReligionEnabled()) {
            continue;
        }

        auto label = components::extensions::toLabel(logic::city::CityFocusUtil::label(focus));
        auto cell = std::make_shared<gdx::Table>();
        cell->add(label).pad(5.0f);
        if (cityScreen.canCityBeChanged()) {
            cell->setTouchable(gdx::Touchable::enabled);
            // Note the binding here only works when visible, so the main one is on CityStatsTable.miniStatsTable
            // If we bind both, both are executed - so only add the one here that re-applies the current focus
            const auto focusBinding =
                components::input::KeyboardBindingUtil::safeValueOf(
                    logic::city::CityFocusUtil::bindingName(focus))
                    .value_or(components::input::KeyboardBinding::None);
            const auto binding = (cityView_.getCityFocus() == focus)
                                     ? focusBinding
                                     : components::input::KeyboardBinding::None;
            components::input::onActivation(
                *cell,
                binding,
                [this, focus]() {
                    cityView_.trySetCityFocus(focus);
                    cityScreen.updateAsync();
                });
        }
        cell->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
            "CityScreen/CitizenManagementTable/FocusCell",
            std::nullopt,
            (cityView_.getCityFocus() == focus) ? colorSelected : colorButton));

        // make NoFocus and Manual their own special row
        if (focus == logic::city::CityFocus::NoFocus) {
            defaultTable->add(cell).growX().pad(3.0f);
        } else if (focus == logic::city::CityFocus::Manual) {
            defaultTable->add(cell).growX().pad(3.0f);
            add(defaultTable).colspan(numCol_).growX();
            row();
        } else {
            cell->pad(5.0f, 0.0f, 0.0f, 0.0f); // Stat symbols need extra padding on top
            add(cell).growX().pad(3.0f);
            --currCol;
            if (currCol == 0) { // make new row
                row();
                currCol = numCol_;
            }
        }
    }

    pack();
}

std::shared_ptr<components::widgets::ExpanderTab> CitizenManagementTable::asExpander(
    std::function<void()> onChange) {
    components::widgets::ExpanderTab::Config config;
    config.title = "{Citizen Management}";
    config.fontSize = Constants::defaultFontSize;
    config.persistenceID = std::string("CityStatsTable.CitizenManagement");
    config.startsOutOpened = false;
    config.toggleKeyName = components::input::KeyboardBindingUtil::name(
        components::input::KeyboardBinding::CitizenManagement);
    config.onChange = std::move(onChange);
    config.initContent = [this](gdx::Table& content) {
        auto self = weak_from_this().lock();
        if (!self) {
            self = std::shared_ptr<gdx::Actor>(std::shared_ptr<void>{}, this);
        }
        content.add(self);
        update();
    };
    return std::make_shared<components::widgets::ExpanderTab>(std::move(config));
}

} // namespace unciv::ui::screens::cityscreen
