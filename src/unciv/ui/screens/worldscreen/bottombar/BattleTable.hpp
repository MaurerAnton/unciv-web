#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/tilegroups/WorldTileGroup.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/view/AttackableTileView.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/CombatantView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/TileView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::worldscreen::bottombar {

/**
 * Combat preview and attack execution panel shown at the bottom center of `WorldScreen`
 * when an eligible attacking unit or city targets an enemy, nuke tile, or air-sweep tile.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.bottombar.BattleTable` 1:1.
 */
class BattleTable : public gdx::Table {
public:
    /**
     * Runtime callbacks decoupling `BattleTable` from the not-yet-translated `WorldScreen`,
     * `WorldMapHolder`, `UnitTable`, and `UndoHandler`.
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.stage`. */
        std::function<gdx::Stage*(WorldScreen& worldScreen)> getWorldScreenStage;

        /** Mirrors `worldScreen.bottomUnitTable.selectedUnit`. */
        std::function<std::optional<view::MapUnitView>(WorldScreen& worldScreen)> getSelectedUnit;

        /** Mirrors `worldScreen.bottomUnitTable.selectedCity`. */
        std::function<std::optional<view::CityView>(WorldScreen& worldScreen)> getSelectedCity;

        /** Mirrors `worldScreen.mapHolder.selectedTile`. */
        std::function<view::TileView*(WorldScreen& worldScreen)> getSelectedTile;

        /** Mirrors `worldScreen.selectedGameView.civView`. */
        std::function<view::CivView*(WorldScreen& worldScreen)> getSelectedCivView;

        /** Mirrors `worldScreen.canChangeState`. */
        std::function<bool(const WorldScreen& worldScreen)> canChangeState;

        /** Mirrors `worldScreen.isPlayersTurn`. */
        std::function<bool(const WorldScreen& worldScreen)> isPlayersTurn;

        /** Mirrors `worldScreen.mapHolder.removeUnitActionOverlay()`. */
        std::function<void(WorldScreen& worldScreen)> removeUnitActionOverlay;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(WorldScreen& worldScreen, bool shouldUpdate)> setShouldUpdate;

        /** Mirrors `worldScreen.clearUndoCheckpoints()`. */
        std::function<void(WorldScreen& worldScreen)> clearUndoCheckpoints;

        /** Mirrors `worldScreen.mapHolder.tileGroups[tileView]`. */
        std::function<components::tilegroups::WorldTileGroup*(
            WorldScreen& worldScreen, const view::TileView& tileView)>
            getTileGroup;

        /** Mirrors `worldScreen.mapHolder.addActorToTileGroupMap(actor)`. */
        std::function<void(WorldScreen& worldScreen, std::shared_ptr<gdx::Actor> actor)>
            addActorToTileGroupMap;
    };

    WorldScreen& worldScreen;

    explicit BattleTable(WorldScreen& worldScreen);
    ~BattleTable() override = default;

    void update();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void hide();

    /** The selected unit, if it's eligible to attack (purely cosmetic checks - hide the battle table otherwise). */
    std::optional<view::MapUnitView> tryGetAttackerUnit() const;
    std::shared_ptr<view::CombatantView> tryGetDefender() const;
    std::shared_ptr<view::CombatantView> tryGetDefenderAtTile(
        const view::TileView& selectedTileView, bool includeFriendly) const;

    std::shared_ptr<gdx::Actor> getIcon(const view::CombatantView& combatantView) const;

    /**
     * Compact PC/Android header: nation/unit icon beside a two-line name stack.
     * Civ name sits above the unit/city name; when they match (typical city-state city),
     * only one line is shown to avoid wasting vertical space on small screens.
     */
    std::shared_ptr<gdx::Table> createCombatantHeader(
        const view::CombatantView& combatantView) const;

    std::shared_ptr<gdx::Table> getModifierTable(const std::string& key, int value) const;

    std::shared_ptr<components::widgets::AutoScrollPane> createModifiersScroll(
        const std::vector<std::shared_ptr<gdx::Table>>& modifiers,
        bool leftAligned = false) const;

    void simulateBattle(std::shared_ptr<view::CombatantView> attacker,
                        std::shared_ptr<view::CombatantView> defender,
                        const view::TileView& tileToAttackFromView);

    void onAttackButtonClicked(std::shared_ptr<view::CombatantView> attacker,
                               std::shared_ptr<view::CombatantView> defender,
                               const view::AttackableTileView& attackableTileView);

    void simulateNuke(std::shared_ptr<view::MapUnitCombatantView> attacker,
                      const view::TileView& targetTileView);

    void simulateAirsweep(std::shared_ptr<view::MapUnitCombatantView> attacker,
                          const view::TileView& targetTileView);

    gdx::Stage* getWorldScreenStage() const;
    std::optional<view::MapUnitView> getSelectedUnit() const;
    std::optional<view::CityView> getSelectedCity() const;
    view::TileView* getSelectedTile() const;
    view::CivView* getSelectedCivView() const;
    bool canChangeState() const;
    bool isPlayersTurn() const;
    void removeUnitActionOverlay();
    void setWorldScreenShouldUpdate(bool shouldUpdate);
    void clearWorldScreenUndoCheckpoints();
    components::tilegroups::WorldTileGroup* getTileGroup(const view::TileView& tileView) const;
    void addActorToTileGroupMap(std::shared_ptr<gdx::Actor> actor);

    float quarterScreen_ = 0.0f;
};

} // namespace unciv::ui::screens::worldscreen::bottombar
