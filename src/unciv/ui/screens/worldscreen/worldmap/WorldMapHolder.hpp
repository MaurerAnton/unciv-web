#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/ui/components/MapArrowType.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/tilegroups/TileGroupMap.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"
#include "unciv/ui/components/tilegroups/WorldTileGroup.hpp"
#include "unciv/ui/components/widgets/ZoomableScrollPane.hpp"
#include "unciv/view/CombatantView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/SpyView.hpp"
#include "unciv/view/TileView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace unciv::ui::screens::worldscreen {
class WorldScreen;
namespace unit {
class UnitTable;
} // namespace unit
} // namespace unciv::ui::screens::worldscreen

namespace unciv::ui::screens::worldscreen::worldmap {

class OverlayButtonData;

/**
 * Interactive zoomable / pannable world map scroll pane hosting all `WorldTileGroup` tiles,
 * unit movement/swap/road/spy overlays, movement/attack arrows, unit movement animations,
 * explored-region scroll clamping, and city-button zoom clamping.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.worldmap.WorldMapHolder : ZoomableScrollPane` 1:1.
 */
class WorldMapHolder : public components::widgets::ZoomableScrollPane {
public:
    /**
     * Runtime callbacks decoupling `WorldMapHolder`, `OverlayButtonData`, and
     * `WorldMapTileUpdater` from the not-yet-translated `WorldScreen`, `UnitTable`,
     * `UndoHandler`, and `BattleTableHelpers`.
     */
    struct RuntimeHooks {
        // --- WorldScreen state ---
        std::function<logic::GameInfo*(WorldScreen&)> getGameInfo;
        std::function<UncivGame*(WorldScreen&)> getGame;
        std::function<gdx::Stage*(WorldScreen&)> getStage;
        std::function<view::GameView*(WorldScreen&)> getSelectedGameView;
        std::function<logic::civilization::Civilization*(WorldScreen&)> getSelectedCiv;
        std::function<bool(const WorldScreen&)> isPlayersTurn;
        std::function<bool(const WorldScreen&)> canChangeState;
        std::function<bool(const WorldScreen&)> getShouldUpdate;
        std::function<void(WorldScreen&, bool)> setShouldUpdate;
        std::function<void(WorldScreen&)> switchToNextUnit;

        // --- UndoHandler / BattleTableHelpers ---
        std::function<void(WorldScreen&)> recordUndoCheckpoint;
        std::function<void(WorldScreen&,
                           std::shared_ptr<view::CombatantView> attacker,
                           int damageToAttacker,
                           std::shared_ptr<view::CombatantView> defender,
                           int damageToDefender)>
            battleAnimationDeferred;

        // --- WorldScreen.bottomUnitTable (UnitTable) ---
        std::function<std::optional<view::MapUnitView>(const WorldScreen&)> getSelectedUnit;
        std::function<std::vector<view::MapUnitView>(const WorldScreen&)> getSelectedUnits;
        std::function<std::optional<view::ForeignCityView>(const WorldScreen&)> getSelectedCity;
        std::function<std::optional<view::SpyView>(const WorldScreen&)> getSelectedSpy;
        std::function<bool(const WorldScreen&)> isSelectedUnitSwapping;
        std::function<bool(const WorldScreen&)> isSelectedUnitConnectingRoad;
        std::function<void(WorldScreen&, bool)> setSelectedUnitConnectingRoad;
        std::function<void(WorldScreen&,
                           const view::TileView& tile,
                           const std::optional<view::MapUnitView>& forceSelectUnit)>
            tileSelected;
        std::function<void(WorldScreen&, const view::ForeignCityView& city)> citySelected;
        std::function<void(WorldScreen&,
                           const std::optional<view::MapUnitView>& unit,
                           bool append)>
            selectUnit;
        std::function<void(WorldScreen&, const std::optional<view::SpyView>& spy)> selectSpy;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /**
     * Registers `WorldMapHolder` callbacks into `NotificationAction` and `EspionageScreen`
     * hooks when `GUI::getRuntimeHooks().getWorldScreenMapHolder` is wired.
     */
    static void registerRuntimeHooks();

    // --- Public / internal fields mirroring WorldMapHolder.kt 1:1 ---
    WorldScreen& worldScreen;
    logic::map::TileMap& tileMap;

    std::optional<view::TileView> selectedTile;
    std::unordered_map<view::TileView, std::shared_ptr<components::tilegroups::WorldTileGroup>>
        tileGroups;

    /** Holds buttons created by [OverlayButtonData] implementations. */
    std::vector<std::shared_ptr<gdx::Actor>> unitActionOverlays;

    std::unordered_map<view::MapUnitView, std::vector<view::TileView>> unitMovementPaths;
    std::unordered_map<view::MapUnitView, std::vector<view::TileView>> unitConnectRoadPaths;

    std::shared_ptr<components::tilegroups::TileSetStrings> currentTileSetStrings;
    std::shared_ptr<gdx::Action> blinkAction;

    WorldMapHolder(WorldScreen& worldScreenRef, logic::map::TileMap& tileMapRef);
    ~WorldMapHolder() override = default;

    void addTiles();

    void onTileClicked(const view::TileView& tileView);

    void moveUnitToTargetTile(const std::vector<view::MapUnitView>& selectedUnits,
                              const view::TileView& targetTileView);

    void swapMoveUnitToTargetTile(view::MapUnitView selectedUnitView,
                                  const view::TileView& targetTileView);

    /** Adds [actor] as a direct child of the TileGroupMap, rendered above all layer groups. */
    void addActorToTileGroupMap(std::shared_ptr<gdx::Actor> actor);

    void addOverlayOnTileGroup(const components::tilegroups::TileGroup& group,
                               std::shared_ptr<gdx::Actor> actor);

    /** Clear all arrows to be drawn on the next update. */
    void resetArrows();

    /** Add an arrow to draw on the next update. */
    void addArrow(const view::TileView& fromTileView,
                  view::TileView& toTileView,
                  const components::MapArrowType& arrowType);
    void addArrow(const view::TileView& fromTileView,
                  view::TileView& toTileView,
                  components::UnitMovementMemoryType arrowType);
    void addArrow(const view::TileView& fromTileView,
                  view::TileView& toTileView,
                  components::MiscArrowTypes arrowType);
    void addArrow(const view::TileView& fromTileView,
                  view::TileView& toTileView,
                  const components::MapArrowVariant& arrowType);

    /**
     * Add arrows to show all past and planned movements and attacks, if the options setting
     * to do so is enabled.
     */
    void updateMovementOverlay(const view::GameView& gameView,
                               const std::vector<view::MapUnitView>& targetVisibleUnits);

    /**
     * Scrolls the world map to specified coordinates.
     * @param vector Position to center on
     * @param immediately Do so without animation
     * @param selectUnit Select a unit at the destination
     * @param forceSelectUnit Optional explicit unit to select at the destination
     * @return `true` if scroll position was changed, `false` otherwise
     */
    bool setCenterPosition(const logic::map::HexCoord& vector,
                           bool immediately = false,
                           bool selectUnit = true,
                           const std::optional<view::MapUnitView>& forceSelectUnit = std::nullopt);

    void zoom(float zoomScale) override;

    void removeUnitActionOverlay();

    void reloadMaxZoom() override;

    float restrictX(float deltaX) const override;
    float restrictY(float deltaY) const override;

    // For debugging purposes
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
    void act(float delta) override;
    void clear();

    // --- WorldScreen / UnitTable bridge helpers (shared with OverlayButtonData & WorldMapTileUpdater) ---
    logic::GameInfo* getWorldScreenGameInfo() const;
    UncivGame* getWorldScreenGame() const;
    gdx::Stage* getWorldScreenStage() const;
    view::GameView* getSelectedGameView() const;
    logic::civilization::Civilization* getSelectedCiv() const;
    bool isWorldScreenPlayersTurn() const;
    bool canWorldScreenChangeState() const;
    bool getWorldScreenShouldUpdate() const;
    void setWorldScreenShouldUpdate(bool shouldUpdate);
    void switchToNextUnit();
    void recordUndoCheckpoint();
    void battleAnimationDeferred(std::shared_ptr<view::CombatantView> attacker,
                                 int damageToAttacker,
                                 std::shared_ptr<view::CombatantView> defender,
                                 int damageToDefender);

    std::optional<view::MapUnitView> getSelectedUnit() const;
    std::vector<view::MapUnitView> getSelectedUnits() const;
    std::optional<view::ForeignCityView> getSelectedCity() const;
    std::optional<view::SpyView> getSelectedSpy() const;
    bool isSelectedUnitSwapping() const;
    bool isSelectedUnitConnectingRoad() const;
    void setSelectedUnitIsConnectingRoad(bool connectingRoad);
    void unitTableTileSelected(const view::TileView& tileView,
                               const std::optional<view::MapUnitView>& forceSelectUnit =
                                   std::nullopt);
    void unitTableCitySelected(const view::ForeignCityView& city);
    void selectUnit(const std::optional<view::MapUnitView>& unit, bool append = false);
    void selectSpy(const std::optional<view::SpyView>& spy);

    void setFlingTime(float flingTimeSeconds) noexcept { flingTime_ = flingTimeSeconds; }
    float getFlingTime() const noexcept { return flingTime_; }

private:
    void setupZoomPanListeners();
    void updateActHitState();
    void addClickListener();

    void onTileRightClicked(view::MapUnitView unitView, const view::TileView& tileView);
    static void markUnitMoveTutorialComplete(const view::MapUnitView& unitView);

    void animateMovement(const view::TileView& previousTileView,
                         const view::MapUnitView& selectedUnit,
                         const view::TileView& targetTileView,
                         const std::vector<view::TileView>& pathToTile);

    void addTileOverlaysWithUnitMovement(const std::vector<view::MapUnitView>& selectedUnits,
                                         const view::TileView& tileView);
    void addTileOverlaysWithUnitSwapping(const view::MapUnitView& selectedUnitView,
                                         const view::TileView& tileView);
    void addTileOverlaysWithUnitRoadConnecting(const view::MapUnitView& selectedUnitView,
                                               const view::TileView& tileView);
    void addMovingSpyOverlay(const view::SpyView& spyView, const view::TileView& tileView);
    void addTileOverlays(const view::TileView& tileView,
                         const std::shared_ptr<OverlayButtonData>& buttonDto = nullptr);

    void clampCityButtonSize();

    std::shared_ptr<components::tilegroups::TileGroupMap<components::tilegroups::WorldTileGroup>>
        tileGroupMap_;
    bool isPanning_ = false;
    float flingTime_ = 1.0f;
};

} // namespace unciv::ui::screens::worldscreen::worldmap
