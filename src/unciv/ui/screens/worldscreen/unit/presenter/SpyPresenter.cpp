#include "unciv/ui/screens/worldscreen/unit/presenter/SpyPresenter.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/view/ForeignCityView.hpp"

#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::worldscreen::unit::presenter {

SpyPresenter::SpyPresenter(UnitTable& unitTable) : unitTable_(unitTable) {}

std::optional<logic::map::HexCoord> SpyPresenter::position() const {
    if (!selectedSpy.has_value()) {
        return std::nullopt;
    }
    const std::optional<view::ForeignCityView> cityView = selectedSpy->getCityViewOrNull();
    if (!cityView.has_value()) {
        return std::nullopt;
    }
    return view::location(*cityView);
}

void SpyPresenter::selectSpy(std::optional<view::SpyView> spyView) {
    selectedSpy = std::move(spyView);
}

void SpyPresenter::selectSpy(const view::SpyView* spyView) {
    if (spyView != nullptr) {
        selectedSpy = *spyView;
    } else {
        selectedSpy.reset();
    }
}

bool SpyPresenter::shouldBeShown() const {
    return selectedSpy.has_value();
}

void SpyPresenter::updateWhenNeeded() {
    if (!selectedSpy.has_value()) {
        throw std::logic_error("SpyPresenter::updateWhenNeeded called with no selectedSpy");
    }
    const view::SpyView& spyView = *selectedSpy;

    if (gdx::Label* unitNameLabel = resolveUnitNameLabel(unitTable_)) {
        unitNameLabel->clearListeners();
        unitNameLabel->setText(models::translations::tr(spyView.name(), true));
    }

    gdx::Table* descriptionTable = resolveDescriptionTable(unitTable_);
    if (descriptionTable != nullptr) {
        descriptionTable->clearChildren();
        descriptionTable->clearActions();
        descriptionTable->clearListeners();
    }

    if (gdx::Table* unitIconHolder = resolveUnitIconHolder(unitTable_)) {
        unitIconHolder->clearChildren();
        unitIconHolder->clearActions();
        unitIconHolder->clearListeners();
        auto spyIcon = images::ImageGetter::getImage("OtherIcons/Spy_White");
        if (spyIcon) {
            spyIcon->setColor(gdx::Color::WHITE);
        }
        unitIconHolder->add(std::move(spyIcon)).size(30.0f);
    }

    if (gdx::Actor* separator = resolveSeparator(unitTable_)) {
        separator->setVisible(true);
    }

    const int displayRank = spyView.getEffectiveRank();
    gdx::Color starColor = images::ImageGetter::charcoal();
    switch (displayRank) {
        case 1:
            starColor = gdx::Color::BROWN;
            break;
        case 2:
            starColor = gdx::Color::LIGHT_GRAY;
            break;
        case 3:
            starColor = gdx::Color::GOLD;
            break;
        default:
            starColor = images::ImageGetter::charcoal();
            break;
    }

    if (descriptionTable != nullptr) {
        for (int i = 0; i < displayRank; ++i) {
            auto star = images::ImageGetter::getImage("OtherIcons/Star");
            if (star) {
                star->setColor(starColor);
            }
            descriptionTable->add(std::move(star)).size(20.0f).pad(1.0f);
        }
    }
}

} // namespace unciv::ui::screens::worldscreen::unit::presenter
