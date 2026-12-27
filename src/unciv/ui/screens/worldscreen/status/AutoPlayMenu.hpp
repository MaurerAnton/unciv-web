#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/popups/AnimatedMenuPopup.hpp"

#include <memory>

namespace unciv::ui::screens::worldscreen::status {

class NextTurnButton;

/**
 * The "context" menu for the AutoPlay button.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.status.AutoPlayMenu : AnimatedMenuPopup` 1:1.
 */
class AutoPlayMenu : public popups::AnimatedMenuPopup {
public:
    AutoPlayMenu(gdx::Stage& stage,
                 const gdx::Actor& positionNextTo,
                 NextTurnButton& nextTurnButton,
                 WorldScreen& worldScreen);
    ~AutoPlayMenu() override = default;

    /**
     * Preferred shared-ownership factory scheduling menu display once the `std::shared_ptr`
     * control block is established.
     */
    static std::shared_ptr<AutoPlayMenu> create(gdx::Stage& stage,
                                                const gdx::Actor& positionNextTo,
                                                NextTurnButton& nextTurnButton,
                                                WorldScreen& worldScreen);

    std::shared_ptr<gdx::Table> createContentTable() override;

private:
    AutoPlayMenu(DeferShowTag tag,
                 gdx::Stage& stage,
                 const gdx::Actor& positionNextTo,
                 NextTurnButton& nextTurnButton,
                 WorldScreen& worldScreen);

    void initializeMenu();

    void autoPlayEndTurn();
    void multiturnAutoPlay();
    void autoPlayMilitary();
    void autoPlayCivilian();
    void autoPlayEconomy();

    NextTurnButton* nextTurnButton_ = nullptr;
    WorldScreen* worldScreen_ = nullptr;
};

} // namespace unciv::ui::screens::worldscreen::status
