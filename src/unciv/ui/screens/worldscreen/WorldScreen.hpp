#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/event/EventBus.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcherVeto.hpp"
#include "unciv/ui/components/widgets/ZoomableScrollPane.hpp"
#include "unciv/ui/popups/options/OptionsPopupPages.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewCategories.hpp"
#include "unciv/ui/screens/worldscreen/ZoomButtonPair.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnButton.hpp"
#include "unciv/ui/screens/worldscreen/status/SmallUnitButton.hpp"
#include "unciv/ui/screens/worldscreen/status/StatusButtons.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/PopupAlertView.hpp"
#include "unciv/view/SpyView.hpp"
#include "unciv/view/TileView.hpp"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

// Forward declarations for WorldScreen sibling widgets & popups translated in other batches.
namespace unciv::ui::screens::worldscreen {
class AlertPopup;
class NotificationsScroll;
class TechPolicyDiplomacyButtons;
class TradePopup;
class TutorialTaskTable;
class UndoHandler;

namespace bottombar {
class BattleTable;
class TileInfoTable;
} // namespace bottombar

namespace chat {
class ChatButton;
} // namespace chat

namespace mainmenu {
class WorldScreenMusicPopup;
} // namespace mainmenu

namespace minimap {
class MinimapHolder;
} // namespace minimap

namespace topbar {
class WorldScreenTopBar;
} // namespace topbar

namespace unit {
class AutoPlay;
class UnitTable;
namespace actions {
class UnitActionsTable;
} // namespace actions
} // namespace unit

namespace worldmap {
class WorldMapHolder;
} // namespace worldmap
} // namespace unciv::ui::screens::worldscreen

namespace unciv::ui::screens::worldscreen {

/**
 * Primary gameplay screen hosting the world map, top bar, notifications, unit/city selection,
 * unit actions, tile info, battle preview, minimap, zoom controls, status/next-turn buttons,
 * tutorials, pending decision popups, and multiplayer turn synchronization.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.WorldScreen : BaseScreen()` 1:1.
 */
class WorldScreen : public basescreen::BaseScreen {
public:
    // --- Adapters decoupling WorldScreen from sibling widgets translated in other batches ---

    struct AutoPlayAdapter {
        std::shared_ptr<unit::AutoPlay> raw;
        std::function<bool()> isAutoPlayingFn;
        std::function<bool()> isAutoPlayingAndFullAutoPlayAIFn;
        std::function<bool()> shouldContinueAutoPlayingFn;
        std::function<void()> startMultiturnAutoPlayFn;
        std::function<void()> endTurnMultiturnAutoPlayFn;
        std::function<void()> stopAutoPlayFn;
        std::function<bool()> getAutoPlayTurnInProgressFn;
        std::function<void(bool)> setAutoPlayTurnInProgressFn;
        std::function<void(const std::string& jobName,
                           WorldScreen& worldScreen,
                           bool setPlayerTurnAfterEnd,
                           std::function<void()> job)>
            runAutoPlayJobInNewThreadFn;

        bool isAutoPlaying() const;
        bool isAutoPlayingAndFullAutoPlayAI() const;
        bool shouldContinueAutoPlaying() const;
        void startMultiturnAutoPlay();
        void endTurnMultiturnAutoPlay();
        void stopAutoPlay();
        bool autoPlayTurnInProgress() const;
        void setAutoPlayTurnInProgress(bool value);
        void runAutoPlayJobInNewThread(const std::string& jobName,
                                       WorldScreen& worldScreen,
                                       bool setPlayerTurnAfterEnd,
                                       std::function<void()> job);
    };

    struct WorldMapHolderAdapter {
        std::shared_ptr<components::widgets::ZoomableScrollPane> scrollPane;
        worldmap::WorldMapHolder* raw = nullptr;
        std::function<void()> addTilesFn;
        std::function<bool(const logic::map::HexCoord& position,
                           bool immediately,
                           bool selectUnit,
                           const std::optional<view::MapUnitView>& forceSelectUnit)>
            setCenterPositionFn;
        std::function<std::optional<view::TileView>()> getSelectedTileFn;
        std::function<void(std::optional<view::TileView>)> setSelectedTileFn;
        std::function<void()> resetArrowsFn;
        std::function<void(const view::GameView& gameView,
                           const std::vector<view::MapUnitView>& units)>
            updateMovementOverlayFn;
        std::function<void(const view::CivView& viewingCiv)> updateTilesFn;
        std::function<void()> removeBlinkActionFn;

        void addTiles();
        bool setCenterPosition(
            const logic::map::HexCoord& position,
            bool immediately = false,
            bool selectUnit = true,
            const std::optional<view::MapUnitView>& forceSelectUnit = std::nullopt);
        std::optional<view::TileView> selectedTile() const;
        void setSelectedTile(std::optional<view::TileView> tile);
        void resetArrows();
        void updateMovementOverlay(const view::GameView& gameView,
                                   const std::vector<view::MapUnitView>& units);
        void updateTiles(const view::CivView& viewingCiv);
        void removeBlinkAction();
    };

    struct WorldScreenTopBarAdapter {
        std::shared_ptr<gdx::Table> actor;
        std::function<void(const logic::civilization::Civilization& selectedCiv)> updateFn;

        void update(const logic::civilization::Civilization& selectedCiv);
    };

    struct TechPolicyDiplomacyButtonsAdapter {
        std::shared_ptr<gdx::Table> actor;
        std::function<bool()> updateFn;

        bool update();
    };

    struct ChatButtonAdapter {
        std::shared_ptr<gdx::Actor> actor;
        std::function<void()> updatePositionFn;
        std::function<void()> refreshVisibilityFn;
        std::function<void()> triggerChatIndicationFn;

        void updatePosition();
        void refreshVisibility();
        void triggerChatIndication();
    };

    struct UnitActionsTableAdapter {
        std::shared_ptr<gdx::Table> actor;
        std::function<void(const std::optional<view::MapUnitView>& selectedUnit)> updateFn;

        void update(const std::optional<view::MapUnitView>& selectedUnit);
    };

    struct UnitTableAdapter {
        std::shared_ptr<gdx::Table> actor;
        unit::UnitTable* raw = nullptr;
        std::function<void()> updateFn;
        std::function<std::optional<view::MapUnitView>()> getSelectedUnitFn;
        std::function<std::optional<view::ForeignCityView>()> getSelectedCityFn;
        std::function<std::optional<view::SpyView>()> getSelectedSpyFn;
        std::function<void(const std::optional<view::MapUnitView>& unit)> selectUnitFn;
        std::function<void(const std::optional<view::SpyView>& spy)> selectSpyFn;

        void update();
        std::optional<view::MapUnitView> getSelectedUnit() const;
        std::optional<view::ForeignCityView> getSelectedCity() const;
        std::optional<view::SpyView> getSelectedSpy() const;
        void selectUnit(const std::optional<view::MapUnitView>& unit = std::nullopt);
        void selectSpy(const std::optional<view::SpyView>& spy = std::nullopt);
    };

    struct BattleTableAdapter {
        std::shared_ptr<gdx::Table> actor;
        std::function<void()> updateFn;

        void update();
    };

    struct MinimapHolderAdapter {
        std::shared_ptr<gdx::Table> actor;
        std::function<void(logic::civilization::Civilization& civ)> updateFn;
        std::function<void()> toggleYieldDisplayFn;
        std::function<void()> toggleWorkedTilesDisplayFn;
        std::function<void()> toggleMovementDisplayFn;
        std::function<void()> toggleResourceDisplayFn;
        std::function<void()> toggleImprovementDisplayFn;

        void update(logic::civilization::Civilization& civ);
        void toggleYieldDisplay();
        void toggleWorkedTilesDisplay();
        void toggleMovementDisplay();
        void toggleResourceDisplay();
        void toggleImprovementDisplay();
    };

    struct TileInfoTableAdapter {
        std::shared_ptr<gdx::Table> actor;
        std::function<void(const view::CivView& civView,
                           const std::optional<view::TileView>& selectedTile)>
            updateFn;
        std::function<void()> setPositionFn;
        std::function<float()> getCoveredNotificationsBottomFn;

        void update(const view::CivView& civView,
                    const std::optional<view::TileView>& selectedTile);
        void setPosition();
        float getCoveredNotificationsBottom() const;
    };

    struct NotificationsScrollAdapter {
        std::shared_ptr<gdx::Actor> actor;
        std::function<void(const std::vector<logic::civilization::Notification>& notifications,
                           float coveredTop,
                           float coveredBottom)>
            updateFn;
        std::function<void(const logic::civilization::Notification& notification)>
            setOneTimeNotificationFn;

        void update(const std::vector<logic::civilization::Notification>& notifications,
                    float coveredTop,
                    float coveredBottom);
        void setOneTimeNotification(const logic::civilization::Notification& notification);
    };

    struct TutorialTaskTableAdapter {
        std::shared_ptr<gdx::Table> actor;
        std::function<void()> updateFn;

        void update();
    };

    struct UndoHandlerAdapter {
        std::function<bool()> canUndoFn;
        std::function<void()> recordCheckpointFn;
        std::function<void()> restoreCheckpointFn;
        std::function<void()> clearCheckpointsFn;

        bool canUndo() const;
        void recordCheckpoint();
        void restoreCheckpoint();
        void clearCheckpoints();
    };

    /**
     * Runtime callbacks decoupling `WorldScreen` from sibling worldscreen widgets, popups,
     * and picker screens residing in other translation batches.
     */
    struct RuntimeHooks {
        /** Binds a real `unit::AutoPlay` instance into an [AutoPlayAdapter]. */
        std::function<AutoPlayAdapter(std::shared_ptr<unit::AutoPlay> autoPlay,
                                      WorldScreen& worldScreen)>
            bindAutoPlay;

        /** Mirrors `WorldMapHolder(worldScreen, tileMap)`. */
        std::function<WorldMapHolderAdapter(WorldScreen& worldScreen, logic::map::TileMap& tileMap)>
            createWorldMapHolder;

        /** Mirrors `WorldScreenTopBar(worldScreen)`. */
        std::function<WorldScreenTopBarAdapter(WorldScreen& worldScreen)> createTopBar;

        /** Mirrors `TechPolicyDiplomacyButtons(worldScreen)`. */
        std::function<TechPolicyDiplomacyButtonsAdapter(WorldScreen& worldScreen)>
            createTechPolicyDiplomacyButtons;

        /** Mirrors `ChatButton(worldScreen)`. */
        std::function<ChatButtonAdapter(WorldScreen& worldScreen)> createChatButton;

        /** Mirrors `UnitActionsTable(worldScreen)`. */
        std::function<UnitActionsTableAdapter(WorldScreen& worldScreen)> createUnitActionsTable;

        /** Mirrors `UnitTable(worldScreen)`. */
        std::function<UnitTableAdapter(WorldScreen& worldScreen)> createUnitTable;

        /** Mirrors `BattleTable(worldScreen)`. */
        std::function<BattleTableAdapter(WorldScreen& worldScreen)> createBattleTable;

        /** Mirrors `MinimapHolder(mapHolder)`. */
        std::function<MinimapHolderAdapter(WorldScreen& worldScreen,
                                           WorldMapHolderAdapter& mapHolder)>
            createMinimapHolder;

        /** Mirrors `TileInfoTable(worldScreen)`. */
        std::function<TileInfoTableAdapter(WorldScreen& worldScreen)> createTileInfoTable;

        /** Mirrors `NotificationsScroll(worldScreen)`. */
        std::function<NotificationsScrollAdapter(WorldScreen& worldScreen)>
            createNotificationsScroll;

        /** Mirrors `TutorialTaskTable(worldScreen)`. */
        std::function<TutorialTaskTableAdapter(WorldScreen& worldScreen)> createTutorialTaskTable;

        /** Mirrors `UndoHandler(worldScreen)`. */
        std::function<UndoHandlerAdapter(WorldScreen& worldScreen)> createUndoHandler;

        /** Mirrors `WorldScreenMusicPopup(worldScreen).open(force = true)`. */
        std::function<void(WorldScreen& worldScreen)> openMusicPopup;

        /** Mirrors `AlertPopup(worldScreen, popupAlert)`. */
        std::function<void(WorldScreen& worldScreen, const view::PopupAlertView& alert)>
            openAlertPopup;

        /** Mirrors `TradePopup(worldScreen).open()`. */
        std::function<void(WorldScreen& worldScreen)> openTradePopup;

        /** Mirrors `DiplomaticVoteResultScreen(votesCast, viewingCiv)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            const gdx::OrderedMap<std::string, std::optional<std::string>>& votesCast,
            logic::civilization::Civilization& viewingCiv)>
            createDiplomaticVoteResultScreen;

        /** Mirrors `GreatPersonPickerScreen(worldScreen, viewingCiv)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            WorldScreen& worldScreen,
            logic::civilization::Civilization& viewingCiv)>
            createGreatPersonPickerScreen;

        /** Optional overrides for pushing `NewGameScreen`, `SaveGameScreen`, `LoadGameScreen`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            const models::metadata::GameSetupInfo& setupInfo)>
            createNewGameScreen;
        std::function<std::shared_ptr<basescreen::BaseScreen>(logic::GameInfo& gameInfo)>
            createSaveGameScreen;
        std::function<std::shared_ptr<basescreen::BaseScreen>()> createLoadGameScreen;
    };

    /**
     * Snapshot of map viewport and spectator state restored across reloads / resizes.
     *
     * Mirrors `WorldScreen.RestoreState` 1:1.
     */
    class RestoreState {
    public:
        std::string selectedCivName;
        std::string viewingCivName;
        bool fogOfWar = true;
        float zoom = 1.0f;
        float scrollX = 0.0f;
        float scrollY = 0.0f;

        RestoreState() = default;
        RestoreState(const components::widgets::ZoomableScrollPane& mapHolder,
                     std::string selectedCivNameVal,
                     std::string viewingCivNameVal,
                     bool fogOfWarVal);
        RestoreState(const WorldMapHolderAdapter& mapHolder,
                     std::string selectedCivNameVal,
                     std::string viewingCivNameVal,
                     bool fogOfWarVal);
    };

    // --- Public / internal properties mirroring WorldScreen.kt ---

    std::shared_ptr<logic::GameInfo> gameInfo;
    std::shared_ptr<logic::civilization::Civilization> viewingCiv;

    /** When set, causes the screen to update in the next [render] event. */
    bool shouldUpdate = false;

    /** Indicates it's the player's ([viewingCiv]) turn. */
    bool isPlayersTurn = false;

    /** Defers reopening an unfulfilled free-Great-Person choice until the player requests it. */
    bool deferFreeGreatPersonPicker = false;

    /** Keep incoming offers in order while the player inspects the map. */
    bool deferTradeRequests = false;

    /** Selected civilization, used in spectator and replay mode, equals viewingCiv in ordinary games. */
    logic::civilization::Civilization* selectedCiv = nullptr;

    /** The [selectedCiv]'s perspective. For non-spectators this equals viewingGameView. */
    std::unique_ptr<view::GameView> selectedGameView;

    /** UI toggle only (spectator mode): fogged [selectedGameView] vs unrestricted [spectatorGameView]. */
    bool fogOfWar = true;

    WorldMapHolderAdapter mapHolder;
    bool waitingForAutosave = false;

    // Floating widgets going counter-clockwise
    WorldScreenTopBarAdapter topBar;
    TechPolicyDiplomacyButtonsAdapter techPolicyAndDiplomacy;
    ChatButtonAdapter chatButton;
    UnitActionsTableAdapter unitActionsTable;
    /** Bottom left widget holding information about a selected unit or city. */
    UnitTableAdapter bottomUnitTable;
    BattleTableAdapter battleTable;
    MinimapHolderAdapter minimapWrapper;
    TileInfoTableAdapter bottomTileInfoTable;
    NotificationsScrollAdapter notificationsScroll;
    std::shared_ptr<status::NextTurnButton> nextTurnButton;
    std::shared_ptr<status::StatusButtons> statusButtons;
    std::shared_ptr<status::SmallUnitButton> smallUnitButton;
    UndoHandlerAdapter undoHandler;

    // --- Constructors & destructor ---

    WorldScreen(std::shared_ptr<logic::GameInfo> gameInfoArg,
                std::shared_ptr<unit::AutoPlay> autoPlayArg,
                std::shared_ptr<logic::civilization::Civilization> viewingCivArg,
                std::optional<RestoreState> restoreState = std::nullopt);

    WorldScreen(logic::GameInfo& gameInfoRef,
                std::shared_ptr<unit::AutoPlay> autoPlayArg,
                logic::civilization::Civilization& viewingCivRef,
                std::optional<RestoreState> restoreState = std::nullopt);

    ~WorldScreen() override;

    WorldScreen(const WorldScreen&) = delete;
    WorldScreen& operator=(const WorldScreen&) = delete;
    WorldScreen(WorldScreen&&) = delete;
    WorldScreen& operator=(WorldScreen&&) = delete;

    // --- Accessors ---

    /** Indicates that a game failed to upload, and needs to be uploaded (`var failedUpload`). */
    bool failedUpload() const noexcept { return failedUpload_; }

    /** `true` when it's the player's turn unless he is a spectator. */
    bool canChangeState() const noexcept;

    logic::civilization::Civilization& getSelectedCiv() const;
    const std::shared_ptr<unit::AutoPlay>& getAutoPlayRaw() const noexcept { return autoPlay_; }
    AutoPlayAdapter& autoPlayHandle() noexcept { return autoPlayAdapter_; }
    const AutoPlayAdapter& autoPlayHandle() const noexcept { return autoPlayAdapter_; }
    bool isAutoPlaying() const { return autoPlayAdapter_.isAutoPlaying(); }

    /** Returns `selectedGameView` when `fogOfWar` is true, else `spectatorGameView`. */
    view::GameView& getGameViewConsideringForOfWar();

    /** Convenience accessor returning `bottomUnitTable.getSelectedUnit()`. */
    std::optional<view::MapUnitView> getSelectedUnit() const {
        return bottomUnitTable.getSelectedUnit();
    }

    const std::shared_ptr<std::atomic<bool>>& aliveToken() const noexcept { return aliveToken_; }

    // --- BaseScreen overrides ---

    void dispose() override;
    models::ruleset::Ruleset getCivilopediaRuleset() override;

    using basescreen::BaseScreen::openOptionsPopup;
    void openOptionsPopup(
        std::optional<popups::options::OptionsPopupPages> startingPage = std::nullopt,
        bool withDebug = false,
        std::function<void()> onClose = {}) override;

    components::input::DispatcherVetoer getShortcutDispatcherVetoer() override;
    void resize(int width, int height) override;
    void render(float delta) override;

    // --- Screen navigation & actions ---

    void openEmpireOverview(
        std::optional<overviewscreen::EmpireOverviewCategories> category = std::nullopt,
        const std::string& selection = "");

    void openNewGameScreen();
    void openSaveGameScreen();
    void openDeveloperConsole();

    bool hasPendingTradeRequests() const;
    bool hasPendingFreeGreatPerson() const;
    void openGreatPersonPicker();

    void setSelectedCiv(logic::civilization::Civilization& civ);

    RestoreState getRestoreState() const;

    void nextTurn();
    void switchToNextUnit(bool resetDue = true);
    bool isNextTurnUpdateRunning() const;

    void autoSave();

    /**
     * Wires `WorldScreen` callbacks into `UncivGame`, `GUI`, `BaseScreen`, `TurnManager`,
     * `GameInfo`, `Civilization`, `UnitAutomation`, `CityScreen`, `DevConsolePopup`,
     * `EspionageScreen`, `VictoryScreen`, `QuickSave`, `EmpireOverviewScreen`, `ChatStore`,
     * and `MultiplayerServer` while preserving any already-registered hooks (idempotent).
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct ResizeTimerState;
    struct StandaloneAutoPlayState;

    void initializeScreen(const std::optional<RestoreState>& restoreState);
    void initAdapters();
    AutoPlayAdapter buildDefaultAutoPlayAdapter();
    WorldMapHolderAdapter buildDefaultWorldMapHolderAdapter();
    UnitTableAdapter buildDefaultUnitTableAdapter();
    UndoHandlerAdapter buildDefaultUndoHandlerAdapter();

    view::GameView& getSpectatorGameView();

    void addKeyboardPresses();
    void toggleUI();
    void addKeyboardListener();

    void loadLatestMultiplayerState(utils::CoroutineScope& scope);
    void update();
    void showPendingDecision();
    void displayTutorialsOnUpdate();
    void updateSelectedCiv();
    void restore(const RestoreState& restoreState);

    std::optional<view::MapUnitView> cycleThroughDueUnits(
        const std::optional<view::MapUnitView>& unitToSkip);

    void updateGameplayButtons();
    void updateAutoPlayStatusButton();
    void updateMultiplayerStatusButton();

    void showTutorialsOnNextTurn();
    void backButtonAndESCHandler();

    void cancelResizeDeferTimer();
    bool hasPendingResizeDeferTimer() const;

    static std::shared_ptr<logic::civilization::Civilization> resolveViewingCivShared(
        const std::shared_ptr<logic::GameInfo>& gameInfoPtr,
        logic::civilization::Civilization& viewingCivRef);

    std::shared_ptr<unit::AutoPlay> autoPlay_;
    std::shared_ptr<StandaloneAutoPlayState> standaloneAutoPlayState_;
    AutoPlayAdapter autoPlayAdapter_;

    bool failedUpload_ = false;
    std::unique_ptr<view::GameView> spectatorGameView_;

    std::shared_ptr<ZoomButtonPair> zoomController_;
    TutorialTaskTableAdapter tutorialTaskTable_;

    utils::Job nextTurnUpdateJob_;
    logic::event::EventBus::EventReceiver events_;
    bool uiEnabled_ = true;

    std::optional<view::MapUnitView> lastCycledUnit_;

    mutable std::mutex resizeTimerMutex_;
    std::shared_ptr<ResizeTimerState> resizeDeferTimer_;

    std::shared_ptr<gdx::InputProcessor> screenReaderInputProcessor_;
    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

/**
 * Top-level helper launching [UncivGame::loadGame] without retaining a reference to the
 * outgoing [WorldScreen] so it can be released cleanly.
 *
 * Mirrors top-level `startNewScreenJob` in `WorldScreen.kt` 1:1.
 */
void startNewScreenJob(std::shared_ptr<logic::GameInfo> gameInfo,
                       std::shared_ptr<unit::AutoPlay> autoPlay,
                       bool autosaveDisabled = false);

} // namespace unciv::ui::screens::worldscreen
