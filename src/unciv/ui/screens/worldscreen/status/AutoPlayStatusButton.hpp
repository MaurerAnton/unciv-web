#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"

#include <memory>

namespace unciv::ui::screens::worldscreen::status {

class NextTurnButton;

/**
 * Status button toggling AutoPlay or opening [AutoPlayMenu] on click, and starting
 * multi-turn AutoPlay directly on right-click or [KeyboardBinding::AutoPlay].
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.status.AutoPlayStatusButton : Button(BaseScreen.skin), Disposable` 1:1.
 */
class AutoPlayStatusButton : public gdx::Button {
public:
    WorldScreen& worldScreen;

    AutoPlayStatusButton(WorldScreen& worldScreenRef, NextTurnButton& nextTurnButton);
    ~AutoPlayStatusButton() override = default;

    /** Returns `true` while pointer press is held down on this button (mirrors `Button.isPressed`). */
    bool isPressed() const;

    /** Mirrors `Disposable.dispose()`. */
    virtual void dispose();

private:
    class PressTracker;

    static std::shared_ptr<gdx::Image> createAutoplayImage();

    std::shared_ptr<gdx::Image> autoPlayImage_;
    std::shared_ptr<PressTracker> pressTracker_;
};

} // namespace unciv::ui::screens::worldscreen::status
