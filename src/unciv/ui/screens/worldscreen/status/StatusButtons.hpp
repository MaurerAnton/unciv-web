#pragma once

#include "gdx/Scene2D.hpp"

#include <memory>

namespace unciv::ui::screens::worldscreen::status {

class AutoPlayStatusButton;
class MultiplayerStatusButton;
class NextTurnButton;
class SmallUnitButton;

/**
 * Container laying out [NextTurnButton], [SmallUnitButton], [AutoPlayStatusButton], and
 * [MultiplayerStatusButton] either horizontally or vertically to avoid colliding with
 * `TechPolicyDiplomacyButtons`.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.status.StatusButtons : Table(), Disposable` 1:1.
 */
class StatusButtons : public gdx::Table {
public:
    std::shared_ptr<NextTurnButton> nextTurnButton;
    std::shared_ptr<AutoPlayStatusButton> autoPlayStatusButton;
    std::shared_ptr<MultiplayerStatusButton> multiplayerStatusButton;
    std::shared_ptr<SmallUnitButton> smallUnitButton;

    explicit StatusButtons(std::shared_ptr<NextTurnButton> nextTurnButtonArg);
    ~StatusButtons() override = default;

    void update(bool verticalWrap);

    /** Mirrors `Disposable.dispose()`. */
    virtual void dispose();

private:
    static constexpr float padXSpace = 10.0f;
    static constexpr float padYSpace = 5.0f;
};

} // namespace unciv::ui::screens::worldscreen::status
