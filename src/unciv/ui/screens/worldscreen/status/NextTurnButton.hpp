#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/images/IconTextButton.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnAction.hpp"

#include <memory>

namespace unciv::ui::screens::worldscreen::status {

/**
 * Primary action button in the WorldScreen status bar displaying the highest-priority
 * [NextTurnAction], idle-unit sub-label, context menu, and multi-turn AutoPlay trigger.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.status.NextTurnButton : IconTextButton("", null, 30)` 1:1.
 */
class NextTurnButton : public images::IconTextButton {
public:
    explicit NextTurnButton(WorldScreen& worldScreen);
    ~NextTurnButton() override = default;

    void update();

    /** Updates button text, color, icon, and sub-label for [action] and repacks. */
    void updateButton(NextTurnAction action);

    bool isNextUnitAction() const noexcept { return nextTurnAction_ == NextTurnAction::NextUnit; }
    NextTurnAction getCurrentAction() const noexcept { return nextTurnAction_; }

private:
    static NextTurnAction getNextTurnAction(const WorldScreen& worldScreen);

    WorldScreen& worldScreen_;
    NextTurnAction nextTurnAction_ = NextTurnAction::Default;
    std::shared_ptr<gdx::Label> unitsDueLabel_;
    gdx::Cell* unitsDueCell_ = nullptr;
};

} // namespace unciv::ui::screens::worldscreen::status
