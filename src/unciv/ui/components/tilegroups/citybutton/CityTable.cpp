#include "unciv/ui/components/tilegroups/citybutton/CityTable.hpp"

#include "gdx/Math.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/images/IconTextButton.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <memory>
#include <string>

namespace unciv::ui::components::tilegroups::citybutton {

CityTable::CityTable(view::ForeignCityView& city, bool forPopup)
    : widgets::BorderedTable(
          "WorldScreen/CityButton/IconTable",
          models::skins::SkinStrings::roundedEdgeRectangleMidShape,
          models::skins::SkinStrings::roundedEdgeRectangleMidBorderShape) {
    setTransform(false);
    setTouchable(gdx::Touchable::enabled);
    pad(0.0f, 4.0f, 0.0f, 4.0f); // outer pad left and right

    const auto hooks = CityButton::getRuntimeHooks();
    const logic::civilization::Civilization* fallbackViewingCiv =
        hooks.getCityViewingCiv ? hooks.getCityViewingCiv(city) : nullptr;
    const logic::civilization::Civilization* selectedCiv =
        detail::resolveSelectedPlayerOrNull(fallbackViewingCiv);

    const bool isOwnedByViewer = hooks.isCityOwnedByViewer && hooks.isCityOwnedByViewer(city);
    const bool isAtWarWithSelected = (selectedCiv != nullptr && hooks.isCityAtWarWith)
                                         ? hooks.isCityAtWarWith(city, *selectedCiv)
                                         : false;

    if (isOwnedByViewer) {
        borderOnTop = true;
        borderSize = 4.0f;
        bgBorderColor = gdx::Color::valueOf("#E9E9AC");
    } else if (isAtWarWithSelected) {
        borderSize = 4.0f;
        bgBorderColor = gdx::Color::valueOf("#E63200");
    } else {
        borderSize = 2.0f;
        bgBorderColor = images::ImageGetter::charcoal();
    }

    bgColor = detail::resolveCityNationOuterColor(hooks, city).cpy();
    bgColor.a = 0.9f;

    const view::CityView* detailedCityView =
        hooks.tryGetCityView ? hooks.tryGetCityView(city) : nullptr;

    addCityPopNumber(city);

    if (detailedCityView != nullptr) {
        addCityGrowthBar(*detailedCityView);
    }

    addCityText(city, forPopup);

    if (detailedCityView != nullptr) {
        addCityConstruction(*detailedCityView);
    }

    if (!isOwnedByViewer) {
        addCivIcon(city);
    }
}

void CityTable::addCityPopNumber(const view::ForeignCityView& city) {
    const auto hooks = CityButton::getRuntimeHooks();
    const gdx::Color textColor = detail::resolveCityCivInnerColor(hooks, city);
    const int popCount = hooks.getCityPopulationCount ? hooks.getCityPopulationCount(city) : 0;
    auto popLabel =
        extensions::toLabel(models::translations::tr(popCount), textColor, 18, gdx::Align::center);
    add(popLabel).minWidth(26.0f);
}

void CityTable::addCityGrowthBar(const view::CityView& city) {
    const auto hooks = CityButton::getRuntimeHooks();
    auto table = std::make_shared<gdx::Table>();

    const int foodToNextPop =
        hooks.getCityViewFoodToNextPopulation ? hooks.getCityViewFoodToNextPopulation(city) : 0;
    const auto calcGrowthPercentage = [foodToNextPop](int food) -> float {
        if (foodToNextPop <= 0) {
            return food > 0 ? 1.0f : 0.0f;
        }
        return gdx::MathUtils::clamp(
            static_cast<float>(food) / static_cast<float>(foodToNextPop), 0.0f, 1.0f);
    };

    const bool isGrowing = hooks.isCityViewGrowing ? hooks.isCityViewGrowing(city) : false;
    const bool isStarving = hooks.isCityViewStarving ? hooks.isCityViewStarving(city) : false;
    const int foodStored = hooks.getCityViewFoodStored ? hooks.getCityViewFoodStored(city) : 0;

    const float growthPercentage = calcGrowthPercentage(foodStored);
    auto growthBar = images::ImageGetter::getProgressBarVertical(
        4.0f,
        30.0f,
        isStarving ? 1.0f : growthPercentage,
        isStarving ? gdx::Color::RED : CityButton::colorGrowth(),
        images::ImageGetter::charcoal(),
        1.0f);
    growthBar->getColor().a = 0.8f;

    if (isGrowing) {
        const int foodForNextTurn =
            hooks.getCityViewFoodForNextTurn ? hooks.getCityViewFoodForNextTurn(city) : 0;
        const float nextTurnPercentage = calcGrowthPercentage(foodForNextTurn + foodStored);
        growthBar->setSemiProgress(
            extensions::darken(CityButton::colorGrowth(), 0.4f), nextTurnPercentage, 1.0f);
    }

    std::string turnLabelText = "-";
    if (isGrowing) {
        const std::optional<int> turnsToGrowth =
            hooks.getCityViewNumTurnsToNewPopulation
                ? hooks.getCityViewNumTurnsToNewPopulation(city)
                : std::nullopt;
        if (turnsToGrowth.has_value() && *turnsToGrowth < 100) {
            turnLabelText = models::translations::tr(*turnsToGrowth);
        } else {
            turnLabelText = fonts::Fonts::infinityStr;
        }
    } else if (isStarving) {
        const std::optional<int> turnsToStarvation =
            hooks.getCityViewNumTurnsToStarvation
                ? hooks.getCityViewNumTurnsToStarvation(city)
                : std::nullopt;
        if (turnsToStarvation.has_value() && *turnsToStarvation < 100) {
            turnLabelText = models::translations::tr(*turnsToStarvation);
        } else {
            turnLabelText = fonts::Fonts::infinityStr;
        }
    }

    const gdx::Color textColor = detail::resolveCityViewCivInnerColor(hooks, city);
    auto turnLabel = extensions::toLabel(turnLabelText, textColor, 13);

    table->add(growthBar).padRight(2.0f);
    table->add(turnLabel).expandY().bottom();
    add(table).minWidth(6.0f).padLeft(2.0f);
}

void CityTable::addCityText(const view::ForeignCityView& city, bool forPopup) {
    const auto hooks = CityButton::getRuntimeHooks();
    const gdx::Color textColor = detail::resolveCityCivInnerColor(hooks, city);

    auto table = std::make_shared<gdx::Table>();
    table->setTransform(false);

    if (hooks.isCityCapital && hooks.isCityCapital(city)) {
        std::shared_ptr<gdx::Image> capitalIcon;
        if (hooks.isCityState && hooks.isCityState(city)) {
            capitalIcon = images::ImageGetter::getNationIcon("CityState");
            capitalIcon->setColor(textColor);
        } else {
            capitalIcon = images::ImageGetter::getImage("OtherIcons/Capital");
        }
        table->add(capitalIcon).size(20.0f).padRight(5.0f);
    }

    const std::string cityNameStr = hooks.getCityName ? hooks.getCityName(city) : std::string{};
    auto cityName = extensions::toLabel(
        cityNameStr, textColor, Constants::defaultFontSize, gdx::Align::center, true);
    auto& cityNameCell = table->add(cityName).growY().center();
    images::padTopDescent(
        cityNameCell,
        static_cast<float>(Constants::defaultFontSize) / fonts::Fonts::ORIGINAL_FONT_SIZE);

    if (!forPopup && hooks.getCityMajorityReligion) {
        if (const models::Religion* cityReligion = hooks.getCityMajorityReligion(city)) {
            auto religionIcon = images::ImageGetter::getReligionIcon(cityReligion->getIconName());
            religionIcon->setColor(textColor);
            auto religionImage = extensions::toGroup(std::move(religionIcon), 20.0f);
            table->add(religionImage).size(20.0f).padLeft(5.0f);
        }
    }

    table->pack();
    add(table).minHeight(34.0f).padLeft(10.0f).padRight(10.0f).expandY().center();
}

void CityTable::addCityConstruction(const view::CityView& city) {
    const auto hooks = CityButton::getRuntimeHooks();
    const gdx::Color textColor = detail::resolveCityViewCivInnerColor(hooks, city);

    const view::CityConstructionsView* cityConstructions =
        hooks.getCityViewConstructions ? hooks.getCityViewConstructions(city) : nullptr;
    // Once: a second read could see a different queue
    const std::string currentName =
        (cityConstructions != nullptr && hooks.getConstructionsCurrentName)
            ? hooks.getConstructionsCurrentName(*cityConstructions)
            : std::string{};
    const models::ruleset::IConstruction* cityCurrentConstruction =
        (cityConstructions != nullptr && hooks.getConstructionsConstruction)
            ? hooks.getConstructionsConstruction(*cityConstructions, currentName)
            : nullptr;

    auto progressTable = std::make_shared<gdx::Table>();

    // There are two different "idle" states: No entry in the queue and PerpetualConstruction::idle
    // queued. getCurrentConstruction does not distinguish these, only currentConstructionName does.
    // We want the icon to only show in the second case.
    float nextTurnPercentage = 0.0f;
    float percentage = 0.0f;
    std::shared_ptr<gdx::Actor> icon;
    if (!currentName.empty() && cityCurrentConstruction != nullptr) {
        icon = images::ImageGetter::getConstructionPortrait(cityCurrentConstruction->name, 24.0f);
    }

    std::string turns = "-";
    if (cityCurrentConstruction == nullptr ||
        cityCurrentConstruction == &models::ruleset::PerpetualConstruction::idle() ||
        dynamic_cast<const models::ruleset::PerpetualConstruction::IdleType*>(
            cityCurrentConstruction) != nullptr) {
        turns = "-";
    } else if (dynamic_cast<const models::ruleset::PerpetualConstruction*>(
                   cityCurrentConstruction) != nullptr) {
        turns = fonts::Fonts::infinityStr;
    } else if (const auto* nonPerpetual =
                   dynamic_cast<const models::ruleset::INonPerpetualConstruction*>(
                       cityCurrentConstruction)) {
        const int turnsToConstruction =
            (cityConstructions != nullptr && hooks.getConstructionsTurnsToConstruction)
                ? hooks.getConstructionsTurnsToConstruction(*cityConstructions, nonPerpetual->name)
                : 0;
        const float workDone =
            (cityConstructions != nullptr && hooks.getConstructionsWorkDone)
                ? static_cast<float>(
                      hooks.getConstructionsWorkDone(*cityConstructions, nonPerpetual->name))
                : 0.0f;
        const int cost =
            hooks.getCityViewConstructionProductionCost
                ? hooks.getCityViewConstructionProductionCost(city, *nonPerpetual)
                : 0;
        const auto getPercentage = [cost](float done) -> float {
            if (cost <= 0) {
                return done > 0.0f ? 1.0f : 0.0f;
            }
            return gdx::MathUtils::clamp(done / static_cast<float>(cost), 0.0f, 1.0f);
        };
        const float production =
            hooks.getCityViewCurrentCityStats ? hooks.getCityViewCurrentCityStats(city).production
                                              : 0.0f;
        nextTurnPercentage = getPercentage(workDone + production);
        percentage = getPercentage(workDone);
        turns = (turnsToConstruction < 100) ? models::translations::tr(turnsToConstruction) : "-";
    }

    auto productionBar = images::ImageGetter::getProgressBarVertical(
        4.0f,
        30.0f,
        percentage,
        CityButton::colorConstruction(),
        images::ImageGetter::charcoal(),
        1.0f);
    productionBar->setSemiProgress(
        extensions::darken(CityButton::colorConstruction(), 0.4f), nextTurnPercentage, 1.0f);
    productionBar->getColor().a = 0.8f;

    progressTable->add(extensions::toLabel(turns, textColor, 13)).expandY().bottom();
    progressTable->add(productionBar).padLeft(2.0f);

    add(progressTable).minWidth(6.0f).padRight(2.0f);
    add(icon).minWidth(26.0f);
}

void CityTable::addCivIcon(const view::ForeignCityView& city) {
    const auto hooks = CityButton::getRuntimeHooks();
    const view::ForeignCivView* owningCiv =
        hooks.getCityOwningCiv ? hooks.getCityOwningCiv(city) : nullptr;

    std::shared_ptr<gdx::Image> icon;
    if (owningCiv != nullptr && owningCiv->getNation().isMajorCiv()) {
        icon = images::ImageGetter::getNationIcon(owningCiv->getNation().name);
    } else {
        const std::string cityStateTypeName =
            hooks.getCityStateTypeName ? hooks.getCityStateTypeName(city) : std::string{};
        icon = images::ImageGetter::getImage("CityStateIcons/" + cityStateTypeName);
    }
    icon->setColor(detail::resolveCityCivInnerColor(hooks, city));

    add(extensions::toGroup(std::move(icon), 20.0f)).minWidth(26.0f);
}

} // namespace unciv::ui::components::tilegroups::citybutton
