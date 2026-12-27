#include "unciv/ui/screens/cityscreen/ConstructionInfoTable.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/GUI.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/SmallButtonStyle.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/extensions/ViewExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/view/CityConstructionsView.hpp"
#include "unciv/view/CityView.hpp"

#include <exception>
#include <mutex>
#include <optional>
#include <utility>

namespace unciv::ui::screens::cityscreen {

namespace {

std::mutex& constructionInfoHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ConstructionInfoTable::RuntimeHooks& constructionInfoHooksSlot() {
    static ConstructionInfoTable::RuntimeHooks hooks;
    return hooks;
}

gdx::Stage& fallbackConstructionInfoStage() {
    static gdx::Stage stage;
    return stage;
}

std::string resolveTurnsToConstructionString(
    const view::CityConstructionsView& cityConstructions,
    const models::ruleset::IConstruction& construction) {
    const auto extHooks = components::extensions::getViewExtensionsHooks();
    if (extHooks.getCityConstructions) {
        return components::extensions::getTurnsToConstructionString(cityConstructions, construction);
    }
    const auto* rawConstructions =
        static_cast<const logic::city::CityConstructions*>(cityConstructions.wrappedIdentity());
    if (rawConstructions != nullptr) {
        return components::extensions::getTurnsToConstructionString(*rawConstructions, construction);
    }
    return {};
}

} // namespace

void ConstructionInfoTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(constructionInfoHooksMutex());
    constructionInfoHooksSlot() = std::move(hooks);
}

ConstructionInfoTable::RuntimeHooks ConstructionInfoTable::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(constructionInfoHooksMutex());
    return constructionInfoHooksSlot();
}

void ConstructionInfoTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(constructionInfoHooksMutex());
    constructionInfoHooksSlot() = RuntimeHooks{};
}

ConstructionInfoTable::ConstructionInfoTable(CityScreen& cityScreenRef)
    : gdx::Table(),
      cityScreen(&cityScreenRef),
      selectedConstructionTable_(std::make_shared<gdx::Table>()) {
    selectedConstructionTable_->setBackground(
        basescreen::BaseScreen::skinStrings.getUiBackground(
            "CityScreen/ConstructionInfoTable/SelectedConstructionTable",
            std::nullopt,
            components::extensions::darken(
                basescreen::BaseScreen::skinStrings.skinConfig.baseColor, 0.5f)));
    add(selectedConstructionTable_).pad(2.0f).fill();
    setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "CityScreen/ConstructionInfoTable/Background",
        std::nullopt,
        gdx::Color::WHITE));
}

view::CityView* ConstructionInfoTable::resolveCityView() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getCityView && cityScreen != nullptr) {
        return hooks.getCityView(*cityScreen);
    }
    return nullptr;
}

gdx::Stage& ConstructionInfoTable::resolveStage() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getStage && cityScreen != nullptr) {
        if (gdx::Stage* st = hooks.getStage(*cityScreen)) {
            return *st;
        }
    }
    return fallbackConstructionInfoStage();
}

void ConstructionInfoTable::update(const models::ruleset::IConstruction* selectedConstruction) {
    // Clears content and listeners
    selectedConstructionTable_->clearChildren();
    selectedConstructionTable_->clearListeners();

    if (selectedConstruction == nullptr) {
        setVisible(false);
        return;
    }
    setVisible(true);

    updateSelectedConstructionTable(*selectedConstruction);
    pack();
}

void ConstructionInfoTable::updateSelectedConstructionTable(
    const models::ruleset::IConstruction& construction) {
    view::CityView* cityView = resolveCityView();
    if (cityView == nullptr) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    const view::CityConstructionsView cityConstructions = cityView->constructions();

    selectedConstructionTable_->pad(10.0f);

    auto portrait = images::ImageGetter::getConstructionPortrait(construction.name, 50.0f);
    if (const auto* rulesetObj = dynamic_cast<const models::ruleset::IRulesetObject*>(&construction)) {
        const std::string link = rulesetObj->makeLink();
        if (!link.empty() && portrait) {
            portrait->setTouchable(gdx::Touchable::enabled);
            components::input::onClick(*portrait, [this, link]() {
                const RuntimeHooks currentHooks = getRuntimeHooks();
                if (currentHooks.openCivilopedia && cityScreen != nullptr) {
                    currentHooks.openCivilopedia(*cityScreen, link);
                } else {
                    GUI::openCivilopedia(link);
                }
            });
        }
    }
    selectedConstructionTable_->add(std::move(portrait)).pad(5.0f);

    std::string buildingText = models::translations::tr(construction.name, /*hideIcons=*/true);
    const auto* specialConstruction =
        models::ruleset::PerpetualConstruction::getByName(construction.name);
    if (specialConstruction != nullptr) {
        buildingText += cityView->getProductionTooltip(*specialConstruction);
    } else {
        buildingText += resolveTurnsToConstructionString(cityConstructions, construction);
    }

    // Already translated
    selectedConstructionTable_->add(
        std::make_shared<gdx::Label>(buildingText, basescreen::BaseScreen::defaultLabelStyle))
        .expandX()
        .row();

    std::string description;
    if (const auto* unit = dynamic_cast<const models::ruleset::unit::BaseUnit*>(&construction)) {
        description = cityView->getUnitDescription(*unit);
    } else if (const auto* building = dynamic_cast<const models::ruleset::Building*>(&construction)) {
        description = cityView->getBuildingDescription(*building);
    } else if (const auto* statConv =
                   dynamic_cast<const models::ruleset::PerpetualConstruction::StatConversion*>(
                       &construction)) {
        const std::string replaced = gdx::str::replaceAll(
            statConv->description,
            "[rate]",
            "[" + std::to_string(cityView->getConversionRate(*statConv)) + "]");
        description = models::translations::tr(replaced);
    } else if (const auto* perpetual =
                   dynamic_cast<const models::ruleset::PerpetualConstruction*>(&construction)) {
        description = models::translations::tr(perpetual->description);
    }

    // Already translated
    auto descriptionLabel =
        std::make_shared<gdx::Label>(description, basescreen::BaseScreen::defaultLabelStyle);
    descriptionLabel->setWrap(true);
    const bool cramped =
        (hooks.isCrampedPortrait && cityScreen != nullptr) ? hooks.isCrampedPortrait(*cityScreen)
                                                           : false;
    selectedConstructionTable_->add(std::move(descriptionLabel))
        .colspan(2)
        .width(resolveStage().getWidth() / (cramped ? 3.0f : 4.0f));

    if (const auto* nonPerpetual =
            dynamic_cast<const models::ruleset::INonPerpetualConstruction*>(&construction)) {
        if (description.find("require") != std::string::npos) {
            tryAddShowMissingCities(*selectedConstructionTable_, cityConstructions, *nonPerpetual);
        }
    }

    if (cityConstructions.isBuilt(construction.name)) {
        showSellButton(construction);
    } else if (hooks.hasBuyButtons && cityScreen != nullptr &&
               hooks.hasBuyButtons(*cityScreen, construction)) {
        selectedConstructionTable_->row();
        if (hooks.getBuyButtons) {
            for (auto& button : hooks.getBuyButtons(*cityScreen, construction)) {
                selectedConstructionTable_->add(std::move(button))
                    .padTop(5.0f)
                    .colspan(2)
                    .center()
                    .row();
            }
        }
    }

    if (const auto* unit = dynamic_cast<const models::ruleset::unit::BaseUnit*>(&construction)) {
        const std::string baseUnit = unit->name;
        const std::optional<bool> buildUnitWithPromotions =
            cityView->getUnitShouldUseSavedPromotion(baseUnit);
        if (buildUnitWithPromotions.has_value()) {
            selectedConstructionTable_->row();
            auto checkBox = components::extensions::toCheckBox(
                "Use default promotions",
                *buildUnitWithPromotions,
                [this, baseUnit](bool checked) {
                    if (view::CityView* cv = resolveCityView()) {
                        cv->trySetUnitShouldUseSavedPromotion(baseUnit, checked);
                    }
                });
            selectedConstructionTable_->add(std::move(checkBox)).colspan(2).center();
        }
    }
}

void ConstructionInfoTable::tryAddShowMissingCities(
    gdx::Table& targetTable,
    const view::CityConstructionsView& cityConstructions,
    const models::ruleset::INonPerpetualConstruction& construction) {
    const auto rejections = cityConstructions.getRejectionReasons(construction);
    for (const auto& rejection : rejections) {
        if (rejection.type != models::ruleset::RejectionReasonType::RequiresBuildingInAllCities ||
            !rejection.extraData) {
            continue;
        }
        const auto* extra =
            dynamic_cast<const models::ruleset::RejectionReason::RequiresBuildingInAllCitiesExtraData*>(
                rejection.extraData.get());
        if (extra == nullptr) {
            continue;
        }
        const std::string& requiredBuilding = extra->required;
        const std::vector<logic::city::City*>& missingCities = extra->cities;
        if (missingCities.empty()) {
            return;
        }

        auto addButton = [&targetTable](const std::string& label, std::function<void()> action) {
            const gdx::TextButton::TextButtonStyle style =
                static_cast<const gdx::TextButton::TextButtonStyle&>(
                    components::SmallButtonStyle());
            auto button = components::extensions::toTextButton(
                label, std::optional<gdx::TextButton::TextButtonStyle>(style));
            components::input::onClick(*button, std::move(action));
            targetTable.row();
            targetTable.add(std::move(button)).padTop(5.0f).colspan(2).center();
        };

        if (missingCities.size() == 1 && missingCities[0] != nullptr) {
            logic::city::City* targetCity = missingCities[0];
            addButton("Show [" + targetCity->name + "]",
                      [this, targetCity]() { jumpToCity(*targetCity); });
        } else {
            const models::ruleset::INonPerpetualConstruction* constructionPtr = &construction;
            addButton("Show cities missing requirements",
                      [this, missingCities, requiredBuilding, constructionPtr]() {
                          notifyMissingCities(missingCities, requiredBuilding, *constructionPtr);
                      });
        }
    }
}

void ConstructionInfoTable::jumpToCity(logic::city::City& city) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.jumpToCity && cityScreen != nullptr) {
        hooks.jumpToCity(*cityScreen, city);
    }
}

void ConstructionInfoTable::notifyMissingCities(
    const std::vector<logic::city::City*>& missingCities,
    const std::string& requiredBuilding,
    const models::ruleset::INonPerpetualConstruction& construction) {
    std::vector<logic::map::HexCoord> locations;
    locations.reserve(missingCities.size());
    for (const logic::city::City* city : missingCities) {
        if (city != nullptr) {
            locations.push_back(city->location);
        }
    }

    logic::civilization::Notification notification(
        "[" + std::to_string(missingCities.size()) + "] cities need a [" + requiredBuilding +
            "] to allow construction of [" + construction.name + "]",
        std::vector<std::string>{logic::civilization::NotificationIcon::City},
        logic::civilization::LocationAction::toActions(locations));

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showNotificationOnWorldScreen && cityScreen != nullptr) {
        hooks.showNotificationOnWorldScreen(*cityScreen, notification);
    } else if (GUI::isWorldLoaded()) {
        try {
            GUI::resetToWorldScreen();
            notification.resetExecuteRoundRobin();
            notification.execute(GUI::getWorldScreen());
        } catch (const std::exception&) {
            // WorldScreen hooks not yet attached
        }
    }
}

void ConstructionInfoTable::showSellButton(const models::ruleset::IConstruction& construction) {
    const auto* building = dynamic_cast<const models::ruleset::Building*>(&construction);
    if (building == nullptr || !building->isSellable()) {
        return;
    }

    const view::CityView* cityView = resolveCityView();
    if (cityView == nullptr) {
        return;
    }

    const int sellAmount = cityView->getGoldForSellingBuilding(building->name);
    const std::string sellText =
        "{Sell} " + std::to_string(sellAmount) + " " + components::fonts::Fonts::goldStr;
    auto sellBuildingButton = components::extensions::toTextButton(sellText);

    selectedConstructionTable_->row();
    selectedConstructionTable_->add(sellBuildingButton).padTop(5.0f).colspan(2).center();

    const RuntimeHooks hooks = getRuntimeHooks();
    const bool isFree = (hooks.hasFreeBuilding && cityScreen != nullptr)
                            ? hooks.hasFreeBuilding(*cityScreen, *building)
                            : cityView->hasFreeBuilding(*building);
    const bool canChange =
        (hooks.canChangeState && cityScreen != nullptr) ? hooks.canChangeState(*cityScreen) : false;
    const bool enableSell = !isFree &&
                            !cityView->isPuppet() &&
                            canChange &&
                            (!cityView->hasSoldBuildingThisTurn() || cityView->isGodModeEnabled());
    components::extensions::setEnabled(*sellBuildingButton, enableSell);

    if (enableSell) {
        components::input::onClick(
            *sellBuildingButton,
            models::UncivSound::Coin,
            [this, button = sellBuildingButton, building, sellText]() {
                components::extensions::disable(*button);
                sellBuildingClicked(*building, sellText);
            });
    }

    if ((cityView->hasSoldBuildingThisTurn() && !cityView->isGodModeEnabled()) ||
        cityView->isPuppet() || !canChange) {
        components::extensions::disable(*sellBuildingButton);
    }
}

void ConstructionInfoTable::sellBuildingClicked(const models::ruleset::Building& construction,
                                                const std::string& sellText) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.closeAllPopups && cityScreen != nullptr) {
        hooks.closeAllPopups(*cityScreen);
    } else {
        popups::closeAllPopups(resolveStage());
    }

    const models::ruleset::Building* buildingPtr = &construction;
    auto confirmPopup = std::make_shared<popups::ConfirmPopup>(
        resolveStage(),
        "Are you sure you want to sell this [" + construction.name + "]?",
        sellText,
        /*isConfirmPositive=*/false,
        /*restoreDefault=*/
        [this]() {
            const RuntimeHooks currentHooks = getRuntimeHooks();
            if (currentHooks.updateAsync && cityScreen != nullptr) {
                currentHooks.updateAsync(*cityScreen);
            }
        },
        /*action=*/
        [this, buildingPtr]() { sellBuildingConfirmed(*buildingPtr); });
    confirmPopup->open();
}

void ConstructionInfoTable::sellBuildingConfirmed(const models::ruleset::Building& construction) {
    if (view::CityView* cityView = resolveCityView()) {
        cityView->trySellBuilding(construction);
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.clearSelection && cityScreen != nullptr) {
        hooks.clearSelection(*cityScreen);
    }
    if (hooks.updateAsync && cityScreen != nullptr) {
        hooks.updateAsync(*cityScreen);
    }
}

} // namespace unciv::ui::screens::cityscreen
