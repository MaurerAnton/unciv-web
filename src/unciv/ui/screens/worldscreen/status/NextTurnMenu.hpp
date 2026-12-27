#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/popups/AnimatedMenuPopup.hpp"

#include <memory>

namespace unciv::ui::screens::worldscreen::status {

class NextTurnButton;

/**
 * Context menu opened on right-click / long-press of [NextTurnButton], offering direct
 * "Next Turn" / "Trade request" and "Move automated units" shortcuts.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.status.NextTurnMenu : AnimatedMenuPopup` 1:1.
 */
class NextTurnMenu : public popups::AnimatedMenuPopup {
public:
    NextTurnMenu(gdx::Stage& stage,
                 const NextTurnButton& nextTurnButton,
                 WorldScreen& worldScreen);
    ~NextTurnMenu() override = default;

    /**
     * Preferred shared-ownership factory scheduling menu display once the `std::shared_ptr`
     * control block is established.
     */
    static std::shared_ptr<NextTurnMenu> create(gdx::Stage& stage,
                                                const NextTurnButton& nextTurnButton,
                                                WorldScreen& worldScreen);

    std::shared_ptr<gdx::Table> createContentTable() override;

private:
    NextTurnMenu(DeferShowTag tag,
                 gdx::Stage& stage,
                 const NextTurnButton& nextTurnButton,
                 WorldScreen& worldScreen);

    void initializeMenu();

    WorldScreen& worldScreen_;
};

} // namespace unciv::ui::screens::worldscreen::status
