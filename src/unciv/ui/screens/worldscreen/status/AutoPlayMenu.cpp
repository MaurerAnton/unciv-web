#include "unciv/ui/screens/worldscreen/status/AutoPlayMenu.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/civilization/AutomationCache.hpp"
#include "unciv/logic/automation/civilization/NextTurnAutomation.hpp"
#include "unciv/logic/automation/unit/UnitAutomation.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/managers/TurnManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/screens/worldscreen/WorldScreen.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnButton.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <algorithm>
#include <vector>

namespace unciv::ui::screens::worldscreen::status {

AutoPlayMenu::AutoPlayMenu(gdx::Stage& stage,
                           const gdx::Actor& positionNextTo,
                           NextTurnButton& nextTurnButton,
                           WorldScreen& worldScreen)
    : popups::AnimatedMenuPopup(stage, positionNextTo),
      nextTurnButton_(&nextTurnButton),
      worldScreen_(&worldScreen) {
    initializeMenu();
}

AutoPlayMenu::AutoPlayMenu(DeferShowTag tag,
                           gdx::Stage& stage,
                           const gdx::Actor& positionNextTo,
                           NextTurnButton& nextTurnButton,
                           WorldScreen& worldScreen)
    : popups::AnimatedMenuPopup(tag, stage, positionNextTo),
      nextTurnButton_(&nextTurnButton),
      worldScreen_(&worldScreen) {
    initializeMenu();
}

std::shared_ptr<AutoPlayMenu> AutoPlayMenu::create(gdx::Stage& stage,
                                                   const gdx::Actor& positionNextTo,
                                                   NextTurnButton& nextTurnButton,
                                                   WorldScreen& worldScreen) {
    std::shared_ptr<AutoPlayMenu> menu(
        new AutoPlayMenu(DeferShowTag{}, stage, positionNextTo, nextTurnButton, worldScreen));
    menu->scheduleCreateAndShow();
    return menu;
}

void AutoPlayMenu::initializeMenu() {
    // We need to activate the end turn button again after the menu closes.
    WorldScreen* ws = worldScreen_;
    auto alive = ws != nullptr ? ws->aliveToken() : std::shared_ptr<std::atomic<bool>>{};
    afterCloseCallback = [ws, alive]() {
        if (ws != nullptr && (!alive || alive->load())) {
            ws->shouldUpdate = true;
        }
    };
}

std::shared_ptr<gdx::Table> AutoPlayMenu::createContentTable() {
    using components::input::KeyboardBinding;

    auto table = popups::AnimatedMenuPopup::createContentTable();
    if (!table || worldScreen_ == nullptr) {
        return nullptr;
    }

    // Using the same keyboard binding for bypassing this menu and the default option.
    if (!worldScreen_->gameInfo || !worldScreen_->gameInfo->gameParameters.isOnlineMultiplayer) {
        table->add(getButton("Start AutoPlay",
                             KeyboardBinding::AutoPlay,
                             [this]() { multiturnAutoPlay(); }))
            .row();
    }
    table->add(getButton("AutoPlay End Turn",
                         KeyboardBinding::AutoPlayMenuEndTurn,
                         [this]() { autoPlayEndTurn(); }))
        .row();
    table->add(getButton("AutoPlay Military Once",
                         KeyboardBinding::AutoPlayMenuMilitary,
                         [this]() { autoPlayMilitary(); }))
        .row();
    table->add(getButton("AutoPlay Civilians Once",
                         KeyboardBinding::AutoPlayMenuCivilians,
                         [this]() { autoPlayCivilian(); }))
        .row();
    table->add(getButton("AutoPlay Economy Once",
                         KeyboardBinding::AutoPlayMenuEconomy,
                         [this]() { autoPlayEconomy(); }))
        .row();

    return table;
}

void AutoPlayMenu::autoPlayEndTurn() {
    if (worldScreen_ == nullptr || !worldScreen_->selectedGameView) {
        return;
    }

    WorldScreen* ws = worldScreen_;
    NextTurnButton* ntb = nextTurnButton_;
    auto alive = ws->aliveToken();

    auto endTurnFunction = [ws, ntb, alive]() {
        if (!alive->load() || !ws->selectedGameView) {
            return;
        }
        if (ntb != nullptr) {
            ntb->update();
        }
        logic::civilization::managers::TurnManager(ws->selectedGameView->civView.getCiv())
            .automateTurn();
        ws->autoPlayHandle().stopAutoPlay();
        ws->nextTurn();
    };

    const std::size_t unitsAndCitiesCount =
        ws->selectedGameView->civView.getUnits().size() +
        ws->selectedGameView->civView.cities().size();
    if (unitsAndCitiesCount >= 30) {
        ws->autoPlayHandle().runAutoPlayJobInNewThread(
            "AutoPlayEndTurn", *ws, false, std::move(endTurnFunction));
    } else {
        ws->autoPlayHandle().setAutoPlayTurnInProgress(true);
        endTurnFunction();
    }
}

void AutoPlayMenu::multiturnAutoPlay() {
    if (worldScreen_ == nullptr) {
        return;
    }
    worldScreen_->autoPlayHandle().startMultiturnAutoPlay();
    if (nextTurnButton_ != nullptr) {
        nextTurnButton_->update();
    }
}

void AutoPlayMenu::autoPlayMilitary() {
    if (worldScreen_ == nullptr || !worldScreen_->selectedGameView) {
        return;
    }

    WorldScreen* ws = worldScreen_;
    auto alive = ws->aliveToken();
    auto& civInfo = ws->selectedGameView->civView.getCiv();

    auto autoPlayMilitaryFunction = [ws, alive, &civInfo]() {
        if (!alive->load() || !ws->selectedGameView) {
            return;
        }
        const bool isAtWar = civInfo.isAtWar();
        logic::automation::civilization::AutomationCache cache;

        std::vector<logic::map::mapunit::MapUnit*> sortedUnits;
        for (auto* unit : civInfo.units.getCivUnits()) {
            if (unit != nullptr && unit->isMilitary()) {
                sortedUnits.push_back(unit);
            }
        }
        std::stable_sort(
            sortedUnits.begin(),
            sortedUnits.end(),
            [ws, isAtWar, &cache](logic::map::mapunit::MapUnit* a,
                                  logic::map::mapunit::MapUnit* b) {
                return logic::automation::civilization::NextTurnAutomation::getUnitPriority(
                           ws->selectedGameView->getMapUnitView(*a), isAtWar, cache) <
                       logic::automation::civilization::NextTurnAutomation::getUnitPriority(
                           ws->selectedGameView->getMapUnitView(*b), isAtWar, cache);
            });

        for (auto* unit : sortedUnits) {
            logic::automation::unit::UnitAutomation::automateUnitMoves(*unit, cache);
        }

        for (auto& cityView : ws->selectedGameView->civView.cityViews()) {
            logic::automation::unit::UnitAutomation::tryBombardEnemy(cityView.unwrap());
        }
        ws->shouldUpdate = true;
    };

    if (civInfo.units.getCivUnitsSize() > 30) {
        ws->autoPlayHandle().runAutoPlayJobInNewThread(
            "AutoPlayMilitary", *ws, true, std::move(autoPlayMilitaryFunction));
    } else {
        ws->autoPlayHandle().setAutoPlayTurnInProgress(true);
        autoPlayMilitaryFunction();
        ws->autoPlayHandle().setAutoPlayTurnInProgress(false);
    }
}

void AutoPlayMenu::autoPlayCivilian() {
    if (worldScreen_ == nullptr || !worldScreen_->selectedGameView) {
        return;
    }

    WorldScreen* ws = worldScreen_;
    auto alive = ws->aliveToken();
    auto& civInfo = ws->selectedGameView->civView.getCiv();

    auto autoPlayCivilianFunction = [ws, alive, &civInfo]() {
        if (!alive->load() || !ws->selectedGameView) {
            return;
        }
        const bool isAtWar = civInfo.isAtWar();
        logic::automation::civilization::AutomationCache cache;

        std::vector<logic::map::mapunit::MapUnit*> sortedUnits;
        for (auto* unit : civInfo.units.getCivUnits()) {
            if (unit != nullptr && unit->isCivilian()) {
                sortedUnits.push_back(unit);
            }
        }
        std::stable_sort(
            sortedUnits.begin(),
            sortedUnits.end(),
            [ws, isAtWar, &cache](logic::map::mapunit::MapUnit* a,
                                  logic::map::mapunit::MapUnit* b) {
                return logic::automation::civilization::NextTurnAutomation::getUnitPriority(
                           ws->selectedGameView->getMapUnitView(*a), isAtWar, cache) <
                       logic::automation::civilization::NextTurnAutomation::getUnitPriority(
                           ws->selectedGameView->getMapUnitView(*b), isAtWar, cache);
            });

        for (auto* unit : sortedUnits) {
            logic::automation::unit::UnitAutomation::automateUnitMoves(*unit, cache);
        }
        ws->shouldUpdate = true;
    };

    if (civInfo.units.getCivUnitsSize() > 50) {
        ws->autoPlayHandle().runAutoPlayJobInNewThread(
            "AutoPlayCivilian", *ws, true, std::move(autoPlayCivilianFunction));
    } else {
        ws->autoPlayHandle().setAutoPlayTurnInProgress(true);
        autoPlayCivilianFunction();
        ws->autoPlayHandle().setAutoPlayTurnInProgress(false);
    }
}

void AutoPlayMenu::autoPlayEconomy() {
    if (worldScreen_ == nullptr || !worldScreen_->selectedGameView) {
        return;
    }
    logic::automation::civilization::NextTurnAutomation::automateCities(
        worldScreen_->selectedGameView->civView);
    worldScreen_->shouldUpdate = true;
    worldScreen_->render(0.0f);
}

} // namespace unciv::ui::screens::worldscreen::status
