#include "unciv/ui/screens/worldscreen/unit/presenter/CityPresenter.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/view/CityView.hpp"

#include <stdexcept>
#include <string>
#include <utility>

namespace unciv::ui::screens::worldscreen::unit::presenter {

CityPresenter::CityPresenter(UnitTable& unitTable, UnitPresenter& unitPresenter)
    : unitTable_(unitTable), unitPresenter_(unitPresenter) {}

std::optional<logic::map::HexCoord> CityPresenter::position() const {
    if (!selectedCity.has_value()) {
        return std::nullopt;
    }
    return view::location(*selectedCity);
}

bool CityPresenter::selectCity(const view::ForeignCityView& city) {
    // If the last selected unit is connecting a road, keep it selected. Otherwise, clear.
    if (unitPresenter_.selectedUnitIsConnectingRoad) {
        if (!unitPresenter_.selectedUnits.empty()) {
            view::MapUnitView firstUnit = unitPresenter_.selectedUnits.front();
            unitPresenter_.selectUnit(std::move(firstUnit));
        } else {
            unitPresenter_.selectUnit();
        }
        unitPresenter_.selectedUnitIsConnectingRoad = true; // selectUnit resets this
    } else {
        unitPresenter_.selectUnit();
    }

    if (selectedCity.has_value() && *selectedCity == city) {
        return false;
    }
    selectedCity = city;
    return true;
}

void CityPresenter::updateWhenNeeded() {
    if (gdx::Actor* separator = resolveSeparator(unitTable_)) {
        separator->setVisible(true);
    }

    if (!selectedCity.has_value()) {
        throw std::logic_error("CityPresenter::updateWhenNeeded called with no selectedCity");
    }
    const view::ForeignCityView city = *selectedCity;

    std::string nameLabelText = models::translations::tr(city.name());
    if (city.getHealth() < city.getMaxHealth()) {
        nameLabelText += std::string(" (") + models::translations::tr(city.getHealth()) + ")";
    }

    if (gdx::Label* unitNameLabel = resolveUnitNameLabel(unitTable_)) {
        if (unitNameLabel->getText() != nameLabelText) {
            unitNameLabel->setText(nameLabelText);
            unitNameLabel->clearListeners();
            components::input::onClick(*unitNameLabel, [this, city]() {
                worldscreen::WorldScreen* ws = resolveWorldScreen(unitTable_);
                if (ws == nullptr || !resolveWorldScreenCanChangeState(*ws)) {
                    return;
                }
                std::optional<view::CityView> cityView = city.tryGetCityView();
                if (!cityView.has_value()) {
                    return;
                }
                invokeOpenCityRenamePopup(*ws, std::move(*cityView), [this, ws, city]() {
                    if (gdx::Label* label = resolveUnitNameLabel(unitTable_)) {
                        label->setText(models::translations::tr(city.name()));
                    }
                    markWorldScreenShouldUpdate(*ws, true);
                });
            });
        }
    }

    if (gdx::Table* descriptionTable = resolveDescriptionTable(unitTable_)) {
        descriptionTable->clearChildren();
        descriptionTable->clearActions();
        descriptionTable->clearListeners();
        descriptionTable->defaults().pad(2.0f).padRight(5.0f);
        descriptionTable->add(models::translations::tr("Strength"));
        descriptionTable->add(models::translations::tr(city.getDefendingStrength())).row();
        descriptionTable->add(models::translations::tr("Bombard strength"));
        descriptionTable->add(models::translations::tr(city.getAttackingStrength())).row();
    }

    markUnitTableShouldUpdate(unitTable_, true);
}

} // namespace unciv::ui::screens::worldscreen::unit::presenter
