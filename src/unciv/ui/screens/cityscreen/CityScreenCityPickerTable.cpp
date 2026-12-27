#include "unciv/ui/screens/cityscreen/CityScreenCityPickerTable.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/UnitIconGroup.hpp"
#include "unciv/ui/images/IconTextButton.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"
#include "unciv/view/ForeignCivView.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::cityscreen {

CityScreenCityPickerTable::CityScreenCityPickerTable(CityScreen& cityScreenRef)
    : gdx::Table(),
      cityScreen_(cityScreenRef) {}

void CityScreenCityPickerTable::update() {
    const view::CityView& cityView = cityScreen_.cityView;
    const view::ForeignCivView& civView = cityView.owningCiv();
    setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "CityScreen/CityPickerTable",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        civView.getOuterColor().toColor()));
    clearChildren();

    if (cityScreen_.viewableCities.size() > 1) {
        auto prevCityButton = std::make_shared<gdx::Table>(); // wider clickable area than just the image itself
        auto image = images::ImageGetter::getImage("OtherIcons/BackArrow");
        image->setColor(civView.getInnerColor().toColor());
        prevCityButton->add(image).size(25.0f).pad(10.0f);
        prevCityButton->setTouchable(gdx::Touchable::enabled);
        components::input::onClick(*prevCityButton, [this]() { cityScreen_.page(-1); });
        add(prevCityButton).pad(10.0f);
    } else {
        add();
    }

    auto cityNameTable = std::make_shared<gdx::Table>();

    if (cityView.isBeingRazed()) {
        auto fireImage = images::ImageGetter::getImage("OtherIcons/Fire");
        cityNameTable->add(fireImage).size(20.0f).padRight(5.0f);
    }

    if (cityView.isPuppet()) {
        auto puppetImage = images::ImageGetter::getImage("OtherIcons/Puppet");
        puppetImage->setColor(gdx::Color::LIGHT_GRAY);
        cityNameTable->add(puppetImage).size(20.0f).padRight(5.0f);
    }

    if (cityView.isInResistance()) {
        auto resistanceImage = images::ImageGetter::getImage("StatIcons/Resistance");
        cityNameTable->add(resistanceImage).size(20.0f).padRight(5.0f);
    }

    if (cityView.isCapital()) {
        auto starImage = images::ImageGetter::getImage("OtherIcons/Star");
        starImage->setColor(gdx::Color::LIGHT_GRAY);
        cityNameTable->add(starImage).size(20.0f).padRight(5.0f);
    }

    const float titleFontScale = 30.0f / components::fonts::Fonts::ORIGINAL_FONT_SIZE;
    auto currentCityLabel = components::extensions::toLabel(
        cityView.name(),
        civView.getInnerColor().toColor(),
        30,
        gdx::Align::left,
        true);
    if (cityScreen_.canChangeState) {
        components::input::onClick(*currentCityLabel, [this, cityViewCopy = cityView]() {
            CityScreen::openCityRenamePopup(cityScreen_, cityViewCopy, [this]() {
                view::CityView refreshedCity = cityScreen_.cityView;
                cityScreen_.getGame().replaceCurrentScreen(
                    [refreshedCity]() -> std::shared_ptr<basescreen::BaseScreen> {
                        return std::make_shared<CityScreen>(refreshedCity);
                    });
            });
        });
    }

    currentCityLabel->setEllipsis(true);
    images::padTopDescent(cityNameTable->add(currentCityLabel).minWidth(0.0f), titleFontScale);

    auto currentCityPop = components::extensions::toLabel(
        " (" + std::to_string(cityView.getPopulationCount()) + ")",
        civView.getInnerColor().toColor(),
        30,
        gdx::Align::left,
        true);
    images::padTopDescent(cityNameTable->add(currentCityPop), titleFontScale);

    garrisonCache_ = cityView.getGarrison();
    if (garrisonCache_.has_value()) {
        cityNameTable
            ->add(std::make_shared<components::widgets::UnitIconGroup>(
                garrisonCache_->unwrap(), 30.0f, true))
            .padLeft(5.0f);
    }

    // Accessing this Table's stage directly led to a race condition in rare cases (#15621)
    const float width =
        cityScreen_.getStage().getWidth() / (cityScreen_.isCrampedPortrait() ? 3.0f : 4.0f);
    add(cityNameTable).width(width);

    if (cityScreen_.viewableCities.size() > 1) {
        auto nextCityButton = std::make_shared<gdx::Table>(); // wider clickable area than just the image itself
        auto image = images::ImageGetter::getImage("OtherIcons/BackArrow");
        image->setSize(25.0f, 25.0f);
        image->setOrigin(gdx::Align::center);
        image->setRotation(180.0f);
        image->setColor(civView.getInnerColor().toColor());
        nextCityButton->add(image).size(25.0f).pad(10.0f);
        nextCityButton->setTouchable(gdx::Touchable::enabled);
        components::input::onClick(*nextCityButton, [this]() { cityScreen_.page(1); });
        add(nextCityButton).pad(10.0f);
    } else {
        add();
    }

    pack();
}

} // namespace unciv::ui::screens::cityscreen
