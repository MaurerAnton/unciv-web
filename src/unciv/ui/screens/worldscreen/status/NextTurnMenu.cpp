#include "unciv/ui/screens/worldscreen/status/NextTurnMenu.hpp"

#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/screens/worldscreen/WorldScreen.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnAction.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnButton.hpp"

namespace unciv::ui::screens::worldscreen::status {

NextTurnMenu::NextTurnMenu(gdx::Stage& stage,
                           const NextTurnButton& nextTurnButton,
                           WorldScreen& worldScreen)
    : popups::AnimatedMenuPopup(stage, nextTurnButton),
      worldScreen_(worldScreen) {
    initializeMenu();
}

NextTurnMenu::NextTurnMenu(DeferShowTag tag,
                           gdx::Stage& stage,
                           const NextTurnButton& nextTurnButton,
                           WorldScreen& worldScreen)
    : popups::AnimatedMenuPopup(tag, stage, nextTurnButton),
      worldScreen_(worldScreen) {
    initializeMenu();
}

std::shared_ptr<NextTurnMenu> NextTurnMenu::create(gdx::Stage& stage,
                                                   const NextTurnButton& nextTurnButton,
                                                   WorldScreen& worldScreen) {
    std::shared_ptr<NextTurnMenu> menu(
        new NextTurnMenu(DeferShowTag{}, stage, nextTurnButton, worldScreen));
    menu->scheduleCreateAndShow();
    return menu;
}

void NextTurnMenu::initializeMenu() {
    // We need to activate the end turn button again after the menu closes.
    WorldScreen* ws = &worldScreen_;
    auto alive = worldScreen_.aliveToken();
    afterCloseCallback = [ws, alive]() {
        if (alive->load()) {
            ws->shouldUpdate = true;
        }
    };
}

std::shared_ptr<gdx::Table> NextTurnMenu::createContentTable() {
    using components::input::KeyboardBinding;

    auto table = popups::AnimatedMenuPopup::createContentTable();
    if (!table) {
        return nullptr;
    }

    const NextTurnAction reviewTrade = NextTurnAction::ReviewTrade;
    const bool hasTrade = NextTurnActionUtil::isChoice(reviewTrade, worldScreen_);
    const std::string text = hasTrade
                                 ? NextTurnActionUtil::getText(reviewTrade, worldScreen_)
                                 : std::string("Next Turn");

    WorldScreen* ws = &worldScreen_;
    table->add(getButton(text, KeyboardBinding::NextTurnMenuNextTurn, [hasTrade, reviewTrade, ws]() {
        if (hasTrade) {
            NextTurnActionUtil::action(reviewTrade, *ws);
        } else {
            ws->nextTurn();
        }
    })).row();

    if (NextTurnActionUtil::isChoice(NextTurnAction::MoveAutomatedUnits, worldScreen_)) {
        table->add(getButton("Move automated units",
                             KeyboardBinding::NextTurnMenuMoveAutomatedUnits,
                             [ws]() {
                                 NextTurnActionUtil::action(NextTurnAction::MoveAutomatedUnits, *ws);
                             }))
            .row();
    }

    return table;
}

} // namespace unciv::ui::screens::worldscreen::status
