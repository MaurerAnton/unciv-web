#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/screens/worldscreen/unit/actions/UiUnitAction.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <atomic>
#include <cstddef>
#include <functional>
#include <limits>
#include <memory>
#include <optional>

namespace unciv::ui::screens::worldscreen::unit::actions {

/**
 * Displays the paginated vertical stack of unit action buttons on the left edge of [WorldScreen],
 * binding invisible pages' keyboard shortcuts and animating unit selection transitions.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.actions.UnitActionsTable` 1:1.
 */
class UnitActionsTable : public gdx::Table {
public:
    /**
     * Runtime callbacks decoupling `UnitActionsTable` from not-yet-translated `WorldScreen`
     * members (`canChangeState`, `stage`, `shouldUpdate`, `techPolicyAndDiplomacy`,
     * `mapHolder.removeUnitActionOverlay()`, `switchToNextUnit()`, `bottomUnitTable.shouldUpdate`).
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.canChangeState`. */
        std::function<bool(const WorldScreen& worldScreen)> canChangeState;

        /** Mirrors `worldScreen.stage`. */
        std::function<gdx::Stage*(const WorldScreen& worldScreen)> getStage;

        /** Upcasts `WorldScreen&` to `basescreen::BaseScreen*` (for `ConfirmPopup`). */
        std::function<basescreen::BaseScreen*(WorldScreen& worldScreen)> asBaseScreen;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(WorldScreen& worldScreen, bool value)> setShouldUpdate;

        /** Mirrors `worldScreen.techPolicyAndDiplomacy.y`. */
        std::function<float(const WorldScreen& worldScreen)> getTechPolicyAndDiplomacyY;

        /** Mirrors `worldScreen.mapHolder.removeUnitActionOverlay()`. */
        std::function<void(WorldScreen& worldScreen)> removeUnitActionOverlay;

        /** Mirrors `worldScreen.switchToNextUnit()`. */
        std::function<void(WorldScreen& worldScreen)> switchToNextUnit;

        /** Mirrors `worldScreen.bottomUnitTable.shouldUpdate = value`. */
        std::function<void(WorldScreen& worldScreen, bool value)> setBottomUnitTableShouldUpdate;
    };

    WorldScreen& worldScreen;

    explicit UnitActionsTable(WorldScreen& worldScreenRef);
    ~UnitActionsTable() override;

    UnitActionsTable(const UnitActionsTable&) = delete;
    UnitActionsTable& operator=(const UnitActionsTable&) = delete;

    void changePage(int delta, const view::MapUnitView& unit);

    /** Rebuilds the action buttons and off-page shortcuts for [unit] (`nullptr` clears the table). */
    void update(const view::MapUnitView* unit);
    void update(const view::MapUnitView& unit);
    void update(const std::optional<view::MapUnitView>& unit);

    int getCurrentPage() const noexcept { return currentPage_; }
    int getButtonsPerPage() const noexcept { return buttonsPerPage_; }
    int getNumPages() const noexcept { return numPages_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /**
     * Maximum for how many pages there can be.
     * `(minButtonsPerPage - 1) * maxAllowedPages` is the upper bound for displayed actions.
     */
    static constexpr int maxAllowedPages = 10;

    /**
     * Lower bound for how many buttons to distribute per page, including navigation buttons.
     * Affects really cramped displays.
     */
    static constexpr int minButtonsPerPage = 3;

    /**
     * Upper bound for how many buttons to distribute per page, including navigation buttons.
     * Affects large displays, resulting in more map visible between actions and tech/diplo/policy.
     */
    static constexpr int maxButtonsPerPage = 7;

    /**
     * Maximum number of buttons to present without paging, overriding page preferences
     * (implementation currently limited to merging two pages).
     */
    static constexpr int maxSinglePageButtons = 5;

    /** Padding between and to the left of the Buttons. */
    static constexpr float padBetweenButtons = 2.0f;

    void updateButtonsPerPage(const gdx::Button& button);
    std::shared_ptr<gdx::Button> getUnitActionButton(const view::MapUnitView& unit,
                                                     const UiUnitAction& unitAction);
    void activateAction(const UiUnitAction& unitAction, const view::MapUnitView& unit);
    void invokeAction(const UiUnitAction& unitAction, const view::MapUnitView& unit);
    void animateButton(const std::shared_ptr<gdx::Button>& button, float delay);

    bool resolveCanChangeState() const;
    gdx::Stage* resolveStage() const;
    basescreen::BaseScreen* resolveBaseScreen() const;
    float resolveTechPolicyAndDiplomacyY() const;
    void setWorldScreenShouldUpdate(bool value) const;
    void removeWorldScreenMapUnitActionOverlay() const;
    void switchWorldScreenToNextUnit() const;
    void setWorldScreenBottomUnitTableShouldUpdate(bool value) const;

    // Distribute UnitActions on "pages"
    int currentPage_ = 0;
    int buttonsPerPage_ = std::numeric_limits<int>::max();
    int numPages_ = 2;
    std::size_t shownForUnitHash_ = 0;
    bool animationNotFinished_ = false;
    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

} // namespace unciv::ui::screens::worldscreen::unit::actions
