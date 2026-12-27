#include "unciv/ui/popups/options/AutomationTab.hpp"

#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"

#include <array>
#include <memory>

namespace unciv::ui::popups::options {

AutomationTab::AutomationTab(OptionsPopup& optionsPopup) : OptionsPopupTab(optionsPopup) {}

void AutomationTab::lateInitialize() {
    using AutomaticPromotions = models::metadata::GameSettings::AutomaticPromotions;

    top(); // So the dynamically displayed parts will not make the page jump up and down.
    add().row(); // Empty cell for the "ensure layout won't jump" line below.

    addHeader("Automation");

    addCheckbox("Auto-assign city production", settings.autoAssignCityProduction,
                /*updateWorld=*/true,
                [this](bool enabled) { allCitiesChooseNextConstruction(enabled); });
    addCheckbox("Auto-build roads", settings.autoBuildingRoads);
    addCheckbox("Automated workers replace improvements",
                settings.automatedWorkersReplaceImprovements);
    addCheckbox("Stop automated workers from removing vegetation terrain",
                settings.stopAutomatedWorkersRemoveVegetation);
    addCheckbox("Automated units move on turn start", settings.automatedUnitsMoveOnTurnStart,
                /*updateWorld=*/true);
    addCheckbox("Automated units can upgrade", settings.automatedUnitsCanUpgrade);

    static constexpr std::array<AutomaticPromotions, 3> kAutomaticPromotionsEntries = {
        AutomaticPromotions::ForAllUnits,
        AutomaticPromotions::ForAutomatedUnits,
        AutomaticPromotions::Off
    };
    addSelectBox("Automatically choose promotions", settings.automaticPromotions,
                 kAutomaticPromotionsEntries);

    addCheckbox("Cities auto-bombard at end of turn", settings.citiesAutoBombardAtEndOfTurn);
    addCheckbox("Auto-assign specialists in new cities",
                settings.autoAssignSpecialistsInNewCities);

    addHeader("AutoPlay");

    addCheckbox("Show AutoPlay button", settings.autoPlay.showAutoPlayButton, /*updateWorld=*/true,
                [](bool /*enabled*/) {
                    auto worldScreen = GUI::getWorldScreenIfActive();
                    if (!worldScreen) {
                        return;
                    }
                    const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
                    if (hooks.stopWorldScreenAutoPlay) {
                        hooks.stopWorldScreenAutoPlay(*worldScreen);
                        return;
                    }
                    const auto gameHooks = UncivGame::getRuntimeHooks();
                    if (gameHooks.stopWorldScreenAutoPlay) {
                        gameHooks.stopWorldScreenAutoPlay(*worldScreen);
                    }
                });

    addCheckbox("AutoPlay until victory", settings.autoPlay.autoPlayUntilEnd, /*updateWorld=*/false,
                [this](bool enabled) {
                    if (autoPlayMaxTurnsSliderCell != nullptr) {
                        OptionsPopupHelpers::setTableCellActor(
                            *this,
                            *autoPlayMaxTurnsSliderCell,
                            enabled
                                ? nullptr
                                : std::static_pointer_cast<gdx::Actor>(
                                      autoPlayMaxTurnsSliderTable));
                    }
                    pack();
                });

    autoPlayMaxTurnsSliderCell = &addWrapped([this](gdx::Table& wrapped) {
        OptionsPopupHelpers::addSlider<int>(
            wrapped,
            "Multi-turn AutoPlay amount",
            settings.autoPlay.autoPlayMaxTurns,
            1,
            200,
            1,
            [this](float value, bool /*isDragging*/) {
                settings.autoPlay.autoPlayMaxTurns = static_cast<int>(value);
            });
    });

    autoPlayMaxTurnsSliderTable =
        std::dynamic_pointer_cast<gdx::Table>(autoPlayMaxTurnsSliderCell->actor);
    if (!getCells().empty() && autoPlayMaxTurnsSliderTable) {
        // Ensure layout will not jump when slider is hidden or shown.
        getCells()[0]->minWidth(autoPlayMaxTurnsSliderTable->getMinWidth());
    }

    if (settings.autoPlay.autoPlayUntilEnd && autoPlayMaxTurnsSliderCell != nullptr) {
        OptionsPopupHelpers::setTableCellActor(*this, *autoPlayMaxTurnsSliderCell, nullptr);
    }

    OptionsPopupTab::lateInitialize();
}

void AutomationTab::allCitiesChooseNextConstruction(bool shouldAutoAssignCityProduction) {
    if (!shouldAutoAssignCityProduction) {
        return;
    }

    auto worldScreen = GUI::getWorldScreenIfActive();
    if (!worldScreen) {
        return;
    }

    const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
    if (hooks.isWorldScreenSelectedCivCurrentHuman) {
        if (!hooks.isWorldScreenSelectedCivCurrentHuman(*worldScreen)) {
            return;
        }
    } else {
        const auto guiHooks = GUI::getRuntimeHooks();
        if (guiHooks.getWorldScreenSelectedCiv) {
            auto* selectedCiv = guiHooks.getWorldScreenSelectedCiv(*worldScreen);
            if (selectedCiv == nullptr || !selectedCiv->isCurrentPlayer() ||
                !selectedCiv->isHuman()) {
                return;
            }
        }
    }

    std::shared_ptr<logic::GameInfo> gameInfo;
    if (hooks.getWorldScreenGameInfo) {
        gameInfo = hooks.getWorldScreenGameInfo(*worldScreen);
    }
    if (!gameInfo) {
        const auto gameHooks = UncivGame::getRuntimeHooks();
        if (gameHooks.getWorldScreenGameInfo) {
            gameInfo = gameHooks.getWorldScreenGameInfo(*worldScreen);
        }
    }
    if (!gameInfo) {
        gameInfo = UncivGame::getGameInfoOrNull();
    }
    if (!gameInfo) {
        return;
    }

    auto& currentCiv = gameInfo->getCurrentPlayerCivilization();
    for (const auto& city : currentCiv.cities) {
        if (city) {
            city->cityConstructions.chooseNextConstruction();
        }
    }
}

} // namespace unciv::ui::popups::options
