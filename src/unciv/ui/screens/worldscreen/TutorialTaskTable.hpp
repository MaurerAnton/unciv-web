#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Event.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <vector>

namespace unciv::ui::screens::worldscreen {

/**
 * The floating card on `WorldScreen` showing the current tutorial task, centered right below the
 * `WorldScreenTopBar`. A click collapses it to an icon and back.
 *
 * It floats over the map in between the other floating widgets, so `update()` fits it into the
 * room they leave - which means it must run once their geometry is final, late in
 * `WorldScreen::update`.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.TutorialTaskTable` 1:1.
 */
class TutorialTaskTable : public gdx::Table {
public:
    /**
     * Runtime callbacks decoupling `TutorialTaskTable` from the not-yet-translated `WorldScreen`
     * and its sibling floating widgets (`WorldScreenTopBar`, `UnitTable`, `UnitActionsTable`,
     * `TileInfoTable`, `MinimapWrapper`, `BattleTable`, `StatusButtons`).
     */
    struct RuntimeHooks {
        /** Mirrors `&worldScreen.stage`. */
        std::function<gdx::Stage*(const WorldScreen& worldScreen)> getWorldScreenStage;

        /** Mirrors `&worldScreen.game`. */
        std::function<UncivGame*(const WorldScreen& worldScreen)> getWorldScreenGame;

        /** Mirrors `worldScreen.gameInfo`. */
        std::function<std::shared_ptr<logic::GameInfo>(const WorldScreen& worldScreen)>
            getWorldScreenGameInfo;

        /** Mirrors `&worldScreen.viewingCiv`. */
        std::function<logic::civilization::Civilization*(const WorldScreen& worldScreen)>
            getWorldScreenViewingCiv;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(WorldScreen& worldScreen, bool shouldUpdate)>
            setWorldScreenShouldUpdate;

        /** Mirrors `worldScreen.topBar.getYForTutorialTask()`. */
        std::function<float(const WorldScreen& worldScreen)> getTopBarYForTutorialTask;

        /** Mirrors `&worldScreen.techPolicyAndDiplomacy`. */
        std::function<const gdx::Actor*(const WorldScreen& worldScreen)>
            getTechPolicyAndDiplomacy;

        /** Mirrors `&worldScreen.statusButtons`. */
        std::function<const gdx::Actor*(const WorldScreen& worldScreen)> getStatusButtons;

        /**
         * Mirrors `sequenceOf(bottomUnitTable, unitActionsTable, bottomTileInfoTable,
         * minimapWrapper, battleTable)` on `WorldScreen`.
         */
        std::function<std::vector<const gdx::Actor*>(const WorldScreen& worldScreen)>
            getBottomWidgets;
    };

    explicit TutorialTaskTable(WorldScreen& worldScreenRef);
    ~TutorialTaskTable() override = default;

    /**
     * Rebuilds the card if needed, then refits and repositions it - or hides it when there is no
     * task to show. Safe to call as often as `WorldScreen` updates.
     */
    void update();

    void layout() override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Padding between the card's background and its content. */
    static constexpr float contentPad = 10.0f;
    /** Padding around, and size of, the icon shown in place of the card while it is collapsed. */
    static constexpr float collapsedPad = 5.0f;
    static constexpr float collapsedIconSize = 30.0f;

    void setInvisible();
    const models::ruleset::Event* getCurrentTask() const;

    /** @return `false` when `task` turns out not to be renderable. */
    bool buildTask(const models::ruleset::Event& task);
    void buildCollapsedIcon();

    /**
     * Width the card's texts wrap to, so the card does not slide under the button groups flanking
     * it. Since the card is centered on the stage, the wider of the two groups decides.
     * Under half of full width, keeps full width rather than wrapping into single-word columns.
     */
    float getTaskWidth() const;

    /**
     * Height the centered card may use without covering the widgets sitting at the bottom of the
     * screen. Only widgets overlapping the card's horizontal span count.
     */
    float getTaskHeight(float taskWidth) const;

    gdx::Stage* resolveStage() const;
    UncivGame* resolveGame() const;
    std::shared_ptr<logic::GameInfo> resolveGameInfo() const;
    logic::civilization::Civilization* resolveViewingCiv() const;
    void markWorldScreenShouldUpdate() const;
    float resolveTopBarYForTutorialTask() const;
    const gdx::Actor* resolveTechPolicyAndDiplomacy() const;
    const gdx::Actor* resolveStatusButtons() const;
    std::vector<const gdx::Actor*> resolveBottomWidgets() const;

    WorldScreen& worldScreen_;

    /** Identifies the content currently built, so an `update()` that changes nothing keeps it. */
    std::size_t contentHash_ = 0;
};

} // namespace unciv::ui::screens::worldscreen
