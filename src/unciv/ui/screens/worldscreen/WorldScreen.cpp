#include "unciv/ui/screens/worldscreen/WorldScreen.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Input.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/automation/Timers.hpp"
#include "unciv/logic/automation/unit/UnitAutomation.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/logic/multiplayer/MultiplayerFiles.hpp"
#include "unciv/logic/multiplayer/OnlineMultiplayerEvents.hpp"
#include "unciv/logic/multiplayer/chat/ChatStore.hpp"
#include "unciv/logic/multiplayer/storage/FileStorage.hpp"
#include "unciv/logic/multiplayer/storage/MultiplayerServer.hpp"
#include "unciv/logic/trade/TradeEvaluation.hpp"
#include "unciv/models/TutorialTrigger.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/input/KeyboardPanningListener.hpp"
#include "unciv/ui/popups/AuthPopup.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/ui/popups/ToastPopup.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"
#include "unciv/ui/screens/espionage/EspionageScreen.hpp"
#include "unciv/ui/screens/mainmenuscreen/MainMenuScreen.hpp"
#include "unciv/ui/screens/newgamescreen/NewGameScreen.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"
#include "unciv/ui/screens/savescreens/LoadGameScreen.hpp"
#include "unciv/ui/screens/savescreens/QuickSave.hpp"
#include "unciv/ui/screens/savescreens/SaveGameScreen.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"
#include "unciv/ui/screens/worldscreen/status/AutoPlayStatusButton.hpp"
#include "unciv/ui/screens/worldscreen/status/MultiplayerStatusButton.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnProgress.hpp"
#include "unciv/utils/Log.hpp"
#include "unciv/view/ForeignCivView.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::worldscreen {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

WorldScreen::RuntimeHooks& hooksSlot() {
    static WorldScreen::RuntimeHooks hooks;
    return hooks;
}

/**
 * Lightweight `BaseScreen` bridge forwarding lifecycle events to standalone `gdx::Screen`
 * screens (`NewGameScreen`, `SaveGameScreen`, `LoadGameScreen`) until they directly inherit
 * `BaseScreen`.
 */
class GdxScreenBaseScreenBridge : public basescreen::BaseScreen {
public:
    explicit GdxScreenBaseScreenBridge(std::shared_ptr<gdx::Screen> inner)
        : inner_(std::move(inner)) {}

    void show() override {
        if (inner_) {
            inner_->show();
        }
    }

    void render(float delta) override {
        if (inner_) {
            inner_->render(delta);
        }
    }

    void resize(int width, int height) override {
        if (inner_) {
            inner_->resize(width, height);
        }
    }

    void pause() override {
        if (inner_) {
            inner_->pause();
        }
    }

    void resume() override {
        if (inner_) {
            inner_->resume();
        }
    }

    void hide() override {
        if (inner_) {
            inner_->hide();
        }
    }

    void dispose() override {
        if (inner_) {
            inner_->dispose();
        }
        basescreen::BaseScreen::dispose();
    }

private:
    std::shared_ptr<gdx::Screen> inner_;
};

std::shared_ptr<basescreen::BaseScreen> wrapGdxScreenAsBaseScreen(
    std::shared_ptr<gdx::Screen> screen) {
    if (!screen) {
        return nullptr;
    }
    if (auto alreadyBase = std::dynamic_pointer_cast<basescreen::BaseScreen>(screen)) {
        return alreadyBase;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.gdxScreenToBaseScreen) {
        if (auto converted = gameHooks.gdxScreenToBaseScreen(screen)) {
            return converted;
        }
    }
    return std::make_shared<GdxScreenBaseScreenBridge>(std::move(screen));
}

} // namespace

// ============================================================================
// Internal helper structs
// ============================================================================

struct WorldScreen::ResizeTimerState {
    std::mutex mutex;
    std::condition_variable cv;
    bool cancelled = false;
    std::thread thread;

    ~ResizeTimerState() {
        if (thread.joinable()) {
            if (thread.get_id() == std::this_thread::get_id()) {
                thread.detach();
            } else {
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    cancelled = true;
                }
                cv.notify_all();
                thread.join();
            }
        }
    }
};

/**
 * Full 1:1 standalone mirror of `com.unciv.ui.screens.worldscreen.unit.AutoPlay` used
 * whenever `RuntimeHooks::bindAutoPlay` is unset.
 */
struct WorldScreen::StandaloneAutoPlayState
    : public std::enable_shared_from_this<WorldScreen::StandaloneAutoPlayState> {
    WorldScreen* owner = nullptr;
    models::metadata::GameSettings::GameSettingsAutoPlay fallbackSettings;
    int turnsToAutoPlay = 0;
    std::atomic<bool> autoPlayTurnInProgress{false};
    utils::Job autoPlayJob;

    explicit StandaloneAutoPlayState(WorldScreen* worldScreenOwner) : owner(worldScreenOwner) {}

    const models::metadata::GameSettings::GameSettingsAutoPlay& autoPlaySettings() const {
        if (owner != nullptr && owner->game != nullptr) {
            return owner->game->settings.autoPlay;
        }
        return fallbackSettings;
    }

    void startMultiturnAutoPlay() {
        logic::automation::Timers::getSingleton().startTiming();
        autoPlayTurnInProgress.store(false);
        turnsToAutoPlay = autoPlaySettings().autoPlayMaxTurns;
    }

    void endTurnMultiturnAutoPlay() {
        if (!autoPlaySettings().autoPlayUntilEnd && turnsToAutoPlay > 0) {
            --turnsToAutoPlay;
        }
    }

    void stopAutoPlay() {
        turnsToAutoPlay = 0;
        autoPlayTurnInProgress.store(false);
        logic::automation::Timers::getSingleton().endTiming();
    }

    void runAutoPlayJobInNewThread(const std::string& jobName,
                                   WorldScreen& worldScreen,
                                   bool setPlayerTurnAfterEnd,
                                   std::function<void()> job) {
        if (autoPlayTurnInProgress.load()) {
            throw std::logic_error(
                "Trying to start an AutoPlay job while a job is currently running");
        }
        autoPlayTurnInProgress.store(true);
        worldScreen.isPlayersTurn = false;

        auto selfState = shared_from_this();
        WorldScreen* ws = &worldScreen;
        auto alive = worldScreen.aliveToken();
        autoPlayJob = utils::Concurrency::runOnNonDaemonThreadPool(
            jobName,
            [selfState, ws, alive, setPlayerTurnAfterEnd, jobFn = std::move(job)]() mutable {
                if (jobFn) {
                    jobFn();
                }
                selfState->autoPlayTurnInProgress.store(false);
                if (setPlayerTurnAfterEnd && alive->load()) {
                    ws->isPlayersTurn = true;
                }
            });
    }

    bool isAutoPlaying() const {
        return turnsToAutoPlay > 0 || autoPlayTurnInProgress.load();
    }

    bool isAutoPlayingAndFullAutoPlayAI() const {
        return isAutoPlaying() && autoPlaySettings().fullAutoPlayAI;
    }

    bool shouldContinueAutoPlaying() const {
        return !autoPlayTurnInProgress.load() && turnsToAutoPlay > 0;
    }
};

// ============================================================================
// Adapter forwarding methods
// ============================================================================

bool WorldScreen::AutoPlayAdapter::isAutoPlaying() const {
    return isAutoPlayingFn ? isAutoPlayingFn() : false;
}

bool WorldScreen::AutoPlayAdapter::isAutoPlayingAndFullAutoPlayAI() const {
    return isAutoPlayingAndFullAutoPlayAIFn ? isAutoPlayingAndFullAutoPlayAIFn() : false;
}

bool WorldScreen::AutoPlayAdapter::shouldContinueAutoPlaying() const {
    return shouldContinueAutoPlayingFn ? shouldContinueAutoPlayingFn() : false;
}

void WorldScreen::AutoPlayAdapter::startMultiturnAutoPlay() {
    if (startMultiturnAutoPlayFn) {
        startMultiturnAutoPlayFn();
    }
}

void WorldScreen::AutoPlayAdapter::endTurnMultiturnAutoPlay() {
    if (endTurnMultiturnAutoPlayFn) {
        endTurnMultiturnAutoPlayFn();
    }
}

void WorldScreen::AutoPlayAdapter::stopAutoPlay() {
    if (stopAutoPlayFn) {
        stopAutoPlayFn();
    }
}

bool WorldScreen::AutoPlayAdapter::autoPlayTurnInProgress() const {
    return getAutoPlayTurnInProgressFn ? getAutoPlayTurnInProgressFn() : false;
}

void WorldScreen::AutoPlayAdapter::setAutoPlayTurnInProgress(bool value) {
    if (setAutoPlayTurnInProgressFn) {
        setAutoPlayTurnInProgressFn(value);
    }
}

void WorldScreen::AutoPlayAdapter::runAutoPlayJobInNewThread(const std::string& jobName,
                                                             WorldScreen& worldScreen,
                                                             bool setPlayerTurnAfterEnd,
                                                             std::function<void()> job) {
    if (runAutoPlayJobInNewThreadFn) {
        runAutoPlayJobInNewThreadFn(jobName, worldScreen, setPlayerTurnAfterEnd, std::move(job));
    } else if (job) {
        job();
    }
}

void WorldScreen::WorldMapHolderAdapter::addTiles() {
    if (addTilesFn) {
        addTilesFn();
    }
}

bool WorldScreen::WorldMapHolderAdapter::setCenterPosition(
    const logic::map::HexCoord& position,
    bool immediately,
    bool selectUnit,
    const std::optional<view::MapUnitView>& forceSelectUnit) {
    if (setCenterPositionFn) {
        return setCenterPositionFn(position, immediately, selectUnit, forceSelectUnit);
    }
    return false;
}

std::optional<view::TileView> WorldScreen::WorldMapHolderAdapter::selectedTile() const {
    return getSelectedTileFn ? getSelectedTileFn() : std::nullopt;
}

void WorldScreen::WorldMapHolderAdapter::setSelectedTile(std::optional<view::TileView> tile) {
    if (setSelectedTileFn) {
        setSelectedTileFn(std::move(tile));
    }
}

void WorldScreen::WorldMapHolderAdapter::resetArrows() {
    if (resetArrowsFn) {
        resetArrowsFn();
    }
}

void WorldScreen::WorldMapHolderAdapter::updateMovementOverlay(
    const view::GameView& gameView,
    const std::vector<view::MapUnitView>& units) {
    if (updateMovementOverlayFn) {
        updateMovementOverlayFn(gameView, units);
    }
}

void WorldScreen::WorldMapHolderAdapter::updateTiles(const view::CivView& viewingCiv) {
    if (updateTilesFn) {
        updateTilesFn(viewingCiv);
    }
}

void WorldScreen::WorldMapHolderAdapter::removeBlinkAction() {
    if (removeBlinkActionFn) {
        removeBlinkActionFn();
    }
}

void WorldScreen::WorldScreenTopBarAdapter::update(
    const logic::civilization::Civilization& selectedCiv) {
    if (updateFn) {
        updateFn(selectedCiv);
    }
}

bool WorldScreen::TechPolicyDiplomacyButtonsAdapter::update() {
    return updateFn ? updateFn() : false;
}

void WorldScreen::ChatButtonAdapter::updatePosition() {
    if (updatePositionFn) {
        updatePositionFn();
    }
}

void WorldScreen::ChatButtonAdapter::refreshVisibility() {
    if (refreshVisibilityFn) {
        refreshVisibilityFn();
    }
}

void WorldScreen::ChatButtonAdapter::triggerChatIndication() {
    if (triggerChatIndicationFn) {
        triggerChatIndicationFn();
    }
}

void WorldScreen::UnitActionsTableAdapter::update(
    const std::optional<view::MapUnitView>& selectedUnit) {
    if (updateFn) {
        updateFn(selectedUnit);
    }
}

void WorldScreen::UnitTableAdapter::update() {
    if (updateFn) {
        updateFn();
    }
}

std::optional<view::MapUnitView> WorldScreen::UnitTableAdapter::getSelectedUnit() const {
    return getSelectedUnitFn ? getSelectedUnitFn() : std::nullopt;
}

std::optional<view::ForeignCityView> WorldScreen::UnitTableAdapter::getSelectedCity() const {
    return getSelectedCityFn ? getSelectedCityFn() : std::nullopt;
}

std::optional<view::SpyView> WorldScreen::UnitTableAdapter::getSelectedSpy() const {
    return getSelectedSpyFn ? getSelectedSpyFn() : std::nullopt;
}

void WorldScreen::UnitTableAdapter::selectUnit(const std::optional<view::MapUnitView>& unit) {
    if (selectUnitFn) {
        selectUnitFn(unit);
    }
}

void WorldScreen::UnitTableAdapter::selectSpy(const std::optional<view::SpyView>& spy) {
    if (selectSpyFn) {
        selectSpyFn(spy);
    }
}

void WorldScreen::BattleTableAdapter::update() {
    if (updateFn) {
        updateFn();
    }
}

void WorldScreen::MinimapHolderAdapter::update(logic::civilization::Civilization& civ) {
    if (updateFn) {
        updateFn(civ);
    }
}

void WorldScreen::MinimapHolderAdapter::toggleYieldDisplay() {
    if (toggleYieldDisplayFn) {
        toggleYieldDisplayFn();
    }
}

void WorldScreen::MinimapHolderAdapter::toggleWorkedTilesDisplay() {
    if (toggleWorkedTilesDisplayFn) {
        toggleWorkedTilesDisplayFn();
    }
}

void WorldScreen::MinimapHolderAdapter::toggleMovementDisplay() {
    if (toggleMovementDisplayFn) {
        toggleMovementDisplayFn();
    }
}

void WorldScreen::MinimapHolderAdapter::toggleResourceDisplay() {
    if (toggleResourceDisplayFn) {
        toggleResourceDisplayFn();
    }
}

void WorldScreen::MinimapHolderAdapter::toggleImprovementDisplay() {
    if (toggleImprovementDisplayFn) {
        toggleImprovementDisplayFn();
    }
}

void WorldScreen::TileInfoTableAdapter::update(const view::CivView& civView,
                                               const std::optional<view::TileView>& selectedTile) {
    if (updateFn) {
        updateFn(civView, selectedTile);
    }
}

void WorldScreen::TileInfoTableAdapter::setPosition() {
    if (setPositionFn) {
        setPositionFn();
    }
}

float WorldScreen::TileInfoTableAdapter::getCoveredNotificationsBottom() const {
    return getCoveredNotificationsBottomFn ? getCoveredNotificationsBottomFn() : 0.0f;
}

void WorldScreen::NotificationsScrollAdapter::update(
    const std::vector<logic::civilization::Notification>& notifications,
    float coveredTop,
    float coveredBottom) {
    if (updateFn) {
        updateFn(notifications, coveredTop, coveredBottom);
    }
}

void WorldScreen::NotificationsScrollAdapter::setOneTimeNotification(
    const logic::civilization::Notification& notification) {
    if (setOneTimeNotificationFn) {
        setOneTimeNotificationFn(notification);
    }
}

void WorldScreen::TutorialTaskTableAdapter::update() {
    if (updateFn) {
        updateFn();
    }
}

bool WorldScreen::UndoHandlerAdapter::canUndo() const {
    return canUndoFn ? canUndoFn() : false;
}

void WorldScreen::UndoHandlerAdapter::recordCheckpoint() {
    if (recordCheckpointFn) {
        recordCheckpointFn();
    }
}

void WorldScreen::UndoHandlerAdapter::restoreCheckpoint() {
    if (restoreCheckpointFn) {
        restoreCheckpointFn();
    }
}

void WorldScreen::UndoHandlerAdapter::clearCheckpoints() {
    if (clearCheckpointsFn) {
        clearCheckpointsFn();
    }
}

// ============================================================================
// WorldScreen::RestoreState
// ============================================================================

WorldScreen::RestoreState::RestoreState(const components::widgets::ZoomableScrollPane& mapHolderRef,
                                        std::string selectedCivNameVal,
                                        std::string viewingCivNameVal,
                                        bool fogOfWarVal)
    : selectedCivName(std::move(selectedCivNameVal)),
      viewingCivName(std::move(viewingCivNameVal)),
      fogOfWar(fogOfWarVal),
      zoom(mapHolderRef.getScaleX()),
      scrollX(mapHolderRef.getScrollX()),
      scrollY(mapHolderRef.getScrollY()) {}

WorldScreen::RestoreState::RestoreState(const WorldMapHolderAdapter& mapHolderRef,
                                        std::string selectedCivNameVal,
                                        std::string viewingCivNameVal,
                                        bool fogOfWarVal)
    : selectedCivName(std::move(selectedCivNameVal)),
      viewingCivName(std::move(viewingCivNameVal)),
      fogOfWar(fogOfWarVal),
      zoom(mapHolderRef.scrollPane ? mapHolderRef.scrollPane->getScaleX() : 1.0f),
      scrollX(mapHolderRef.scrollPane ? mapHolderRef.scrollPane->getScrollX() : 0.0f),
      scrollY(mapHolderRef.scrollPane ? mapHolderRef.scrollPane->getScrollY() : 0.0f) {}

// ============================================================================
// WorldScreen constructors & destructor
// ============================================================================

std::shared_ptr<logic::civilization::Civilization> WorldScreen::resolveViewingCivShared(
    const std::shared_ptr<logic::GameInfo>& gameInfoPtr,
    logic::civilization::Civilization& viewingCivRef) {
    if (gameInfoPtr) {
        for (const auto& civ : gameInfoPtr->civilizations) {
            if (civ.get() == &viewingCivRef) {
                return civ;
            }
        }
    }
    return std::shared_ptr<logic::civilization::Civilization>(
        &viewingCivRef, [](logic::civilization::Civilization*) {});
}

WorldScreen::WorldScreen(std::shared_ptr<logic::GameInfo> gameInfoArg,
                         std::shared_ptr<unit::AutoPlay> autoPlayArg,
                         std::shared_ptr<logic::civilization::Civilization> viewingCivArg,
                         std::optional<RestoreState> restoreState)
    : basescreen::BaseScreen(),
      gameInfo(std::move(gameInfoArg)),
      viewingCiv(std::move(viewingCivArg)),
      autoPlay_(std::move(autoPlayArg)),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    initializeScreen(restoreState);
}

WorldScreen::WorldScreen(logic::GameInfo& gameInfoRef,
                         std::shared_ptr<unit::AutoPlay> autoPlayArg,
                         logic::civilization::Civilization& viewingCivRef,
                         std::optional<RestoreState> restoreState)
    : basescreen::BaseScreen(),
      gameInfo(std::shared_ptr<logic::GameInfo>(&gameInfoRef, [](logic::GameInfo*) {})),
      viewingCiv(resolveViewingCivShared(gameInfo, viewingCivRef)),
      autoPlay_(std::move(autoPlayArg)),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    initializeScreen(restoreState);
}

WorldScreen::~WorldScreen() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
    cancelResizeDeferTimer();
    events_.stopReceiving();
}

void WorldScreen::initializeScreen(const std::optional<RestoreState>& restoreState) {
    if (!gameInfo || !viewingCiv) {
        throw std::invalid_argument("WorldScreen requires non-null gameInfo and viewingCiv");
    }

    isPlayersTurn = viewingCiv->isCurrentPlayer();
    selectedCiv = viewingCiv.get();
    selectedGameView = std::make_unique<view::GameView>(
        *gameInfo, *selectedCiv, viewingCiv->isSpectator);

    initAdapters();

    // Floating widgets constructed directly by WorldScreen.
    zoomController_ = std::make_shared<ZoomButtonPair>(*mapHolder.scrollPane);
    nextTurnButton = std::make_shared<status::NextTurnButton>(*this);
    statusButtons = std::make_shared<status::StatusButtons>(nextTurnButton);
    smallUnitButton = std::make_shared<status::SmallUnitButton>(*this, *statusButtons);

    const float stageWidth = getStage().getWidth();

    // Notifications are right-aligned, they take up only as much space as necessary.
    if (notificationsScroll.actor) {
        notificationsScroll.actor->setWidth(stageWidth / 2.0f);
    }
    if (minimapWrapper.actor) {
        minimapWrapper.actor->setX(stageWidth - minimapWrapper.actor->getWidth());
    }

    // This is the most memory-intensive operation we have currently, most OOM errors occur here.
    mapHolder.addTiles();
    if (mapHolder.scrollPane) {
        mapHolder.scrollPane->reloadMaxZoom();
    }

    // Resume music (in case choices from the menu lead to instantiation of a new WorldScreen).
    if (UncivGame::isCurrentInitialized() && UncivGame::current().musicController) {
        UncivGame::current().musicController->resume();
    }

    auto& scStage = getStage();
    if (mapHolder.scrollPane) {
        scStage.addActor(mapHolder.scrollPane);
        scStage.setScrollFocus(mapHolder.scrollPane.get());
    }
    if (notificationsScroll.actor) {
        // Very low in z-order, so we're free to let it extend below tile info and minimap.
        scStage.addActor(notificationsScroll.actor);
    }
    if (tutorialTaskTable_.actor) {
        // Behind topBar.
        scStage.addActor(tutorialTaskTable_.actor);
    }
    if (topBar.actor) {
        scStage.addActor(topBar.actor);
    }
    scStage.addActor(statusButtons);
    if (techPolicyAndDiplomacy.actor) {
        scStage.addActor(techPolicyAndDiplomacy.actor);
    }
    if (chatButton.actor) {
        scStage.addActor(chatButton.actor);
    }

    scStage.addActor(zoomController_);
    const bool showZoom = UncivGame::isCurrentInitialized()
                              ? UncivGame::current().settings.showZoomButtons
                              : (game != nullptr && game->settings.showZoomButtons);
    zoomController_->setVisible(showZoom);

    if (bottomUnitTable.actor) {
        scStage.addActor(bottomUnitTable.actor);
    }
    if (unitActionsTable.actor) {
        scStage.addActor(unitActionsTable.actor);
    }
    if (bottomTileInfoTable.actor) {
        scStage.addActor(bottomTileInfoTable.actor);
    }
    if (minimapWrapper.actor) {
        scStage.addActor(minimapWrapper.actor);
    }
    if (battleTable.actor) {
        battleTable.actor->setWidth(stageWidth / 3.0f);
        battleTable.actor->setX(stageWidth / 3.0f);
        scStage.addActor(battleTable.actor);
    }

    logic::map::HexCoord tileToCenterOn = logic::map::HexCoord::Zero;
    if (auto* capital = viewingCiv->getCapital()) {
        tileToCenterOn = capital->location;
    } else {
        const auto civUnits = viewingCiv->units.getCivUnits();
        if (!civUnits.empty() && civUnits.front() != nullptr && civUnits.front()->hasTile()) {
            tileToCenterOn = civUnits.front()->getTile().position;
        }
    }

    if (mapHolder.scrollPane) {
        const bool isDesktop =
            gdx::Gdx::isInitialized() &&
            gdx::Gdx::app().getType() == gdx::ApplicationType::Desktop;
        mapHolder.scrollPane->isAutoScrollEnabled =
            isDesktop && game != nullptr && game->settings.mapAutoScroll;
        if (game != nullptr) {
            mapHolder.scrollPane->mapPanningSpeed = game->settings.mapPanningSpeed;
        }
    }

    // Don't select unit and change selectedCiv when centering as spectator.
    mapHolder.setCenterPosition(
        tileToCenterOn, /*immediately=*/true, /*selectUnit=*/!viewingCiv->isSpectator);

    getTutorialController().allTutorialsShowedCallback = [this]() { shouldUpdate = true; };

    addKeyboardListener(); // for map panning by W,S,A,D
    addKeyboardPresses();  // shortcut keys like F1

    if (gameInfo->gameParameters.isOnlineMultiplayer && !gameInfo->isUpToDate) {
        isPlayersTurn = false; // until we're up to date, don't let the player do anything
    }

    if (gameInfo->gameParameters.isOnlineMultiplayer) {
        const std::string gameId = gameInfo->gameId;
        auto alive = aliveToken_;
        events_.receive<logic::multiplayer::MultiplayerGameUpdated>(
            [gameId](const logic::multiplayer::MultiplayerGameUpdated& ev) {
                return ev.preview.gameId == gameId;
            },
            [this, alive](const logic::multiplayer::MultiplayerGameUpdated& ev) {
                if (!alive->load()) {
                    return;
                }
                if (isNextTurnUpdateRunning() ||
                    (game != nullptr && game->onlineMultiplayer &&
                     game->onlineMultiplayer->hasLatestGameState(*gameInfo, ev.preview))) {
                    return;
                }
                utils::Concurrency::run(
                    "Load latest multiplayer state",
                    [this, alive](utils::CoroutineScope& scope) {
                        if (alive->load()) {
                            loadLatestMultiplayerState(scope);
                        }
                    });
            });
    }

    if (restoreState.has_value()) {
        restore(*restoreState);
    }

    // Don't run update() directly, because UncivGame.worldScreen should be set so that city
    // buttons and tile groups know what the viewing civ is.
    shouldUpdate = true;
}

void WorldScreen::initAdapters() {
    const auto hooks = getRuntimeHooks();

    if (hooks.bindAutoPlay) {
        autoPlayAdapter_ = hooks.bindAutoPlay(autoPlay_, *this);
    } else {
        autoPlayAdapter_ = buildDefaultAutoPlayAdapter();
    }

    if (hooks.createWorldMapHolder) {
        mapHolder = hooks.createWorldMapHolder(*this, gameInfo->tileMap);
        if (!mapHolder.scrollPane) {
            mapHolder.scrollPane = std::make_shared<components::widgets::ZoomableScrollPane>();
        }
    } else {
        mapHolder = buildDefaultWorldMapHolderAdapter();
    }

    if (hooks.createTopBar) {
        topBar = hooks.createTopBar(*this);
    } else {
        topBar.actor = std::make_shared<gdx::Table>();
    }

    if (hooks.createTechPolicyDiplomacyButtons) {
        techPolicyAndDiplomacy = hooks.createTechPolicyDiplomacyButtons(*this);
    } else {
        techPolicyAndDiplomacy.actor = std::make_shared<gdx::Table>();
    }

    if (hooks.createChatButton) {
        chatButton = hooks.createChatButton(*this);
    } else {
        chatButton.actor = std::make_shared<gdx::Table>();
    }

    if (hooks.createUnitActionsTable) {
        unitActionsTable = hooks.createUnitActionsTable(*this);
    } else {
        unitActionsTable.actor = std::make_shared<gdx::Table>();
    }

    if (hooks.createUnitTable) {
        bottomUnitTable = hooks.createUnitTable(*this);
    } else {
        bottomUnitTable = buildDefaultUnitTableAdapter();
    }

    if (hooks.createBattleTable) {
        battleTable = hooks.createBattleTable(*this);
    } else {
        battleTable.actor = std::make_shared<gdx::Table>();
    }

    if (hooks.createMinimapHolder) {
        minimapWrapper = hooks.createMinimapHolder(*this, mapHolder);
    } else {
        minimapWrapper.actor = std::make_shared<gdx::Table>();
    }

    if (hooks.createTileInfoTable) {
        bottomTileInfoTable = hooks.createTileInfoTable(*this);
    } else {
        bottomTileInfoTable.actor = std::make_shared<gdx::Table>();
    }

    if (hooks.createNotificationsScroll) {
        notificationsScroll = hooks.createNotificationsScroll(*this);
    } else {
        notificationsScroll.actor = std::make_shared<gdx::Table>();
    }

    if (hooks.createTutorialTaskTable) {
        tutorialTaskTable_ = hooks.createTutorialTaskTable(*this);
    } else {
        tutorialTaskTable_.actor = std::make_shared<gdx::Table>();
    }

    if (hooks.createUndoHandler) {
        undoHandler = hooks.createUndoHandler(*this);
    } else {
        undoHandler = buildDefaultUndoHandlerAdapter();
    }
}

WorldScreen::AutoPlayAdapter WorldScreen::buildDefaultAutoPlayAdapter() {
    standaloneAutoPlayState_ = std::make_shared<StandaloneAutoPlayState>(this);
    auto state = standaloneAutoPlayState_;

    AutoPlayAdapter adapter;
    adapter.raw = autoPlay_;
    adapter.isAutoPlayingFn = [state]() { return state->isAutoPlaying(); };
    adapter.isAutoPlayingAndFullAutoPlayAIFn = [state]() {
        return state->isAutoPlayingAndFullAutoPlayAI();
    };
    adapter.shouldContinueAutoPlayingFn = [state]() {
        return state->shouldContinueAutoPlaying();
    };
    adapter.startMultiturnAutoPlayFn = [state]() { state->startMultiturnAutoPlay(); };
    adapter.endTurnMultiturnAutoPlayFn = [state]() { state->endTurnMultiturnAutoPlay(); };
    adapter.stopAutoPlayFn = [state]() { state->stopAutoPlay(); };
    adapter.getAutoPlayTurnInProgressFn = [state]() {
        return state->autoPlayTurnInProgress.load();
    };
    adapter.setAutoPlayTurnInProgressFn = [state](bool value) {
        state->autoPlayTurnInProgress.store(value);
    };
    adapter.runAutoPlayJobInNewThreadFn = [state](const std::string& jobName,
                                                  WorldScreen& ws,
                                                  bool setPlayerTurnAfterEnd,
                                                  std::function<void()> job) {
        state->runAutoPlayJobInNewThread(jobName, ws, setPlayerTurnAfterEnd, std::move(job));
    };
    return adapter;
}

WorldScreen::WorldMapHolderAdapter WorldScreen::buildDefaultWorldMapHolderAdapter() {
    struct FallbackMapState {
        std::optional<view::TileView> selectedTile;
        std::optional<logic::map::HexCoord> centeredPosition;
    };
    auto state = std::make_shared<FallbackMapState>();

    WorldMapHolderAdapter adapter;
    adapter.scrollPane = std::make_shared<components::widgets::ZoomableScrollPane>();
    adapter.getSelectedTileFn = [state]() { return state->selectedTile; };
    adapter.setSelectedTileFn = [state](std::optional<view::TileView> tile) {
        state->selectedTile = std::move(tile);
    };
    adapter.setCenterPositionFn = [this, state](
                                      const logic::map::HexCoord& position,
                                      bool /*immediately*/,
                                      bool selectUnit,
                                      const std::optional<view::MapUnitView>& forceSelectUnit) {
        const bool changed = !state->centeredPosition.has_value() ||
                             *state->centeredPosition != position;
        state->centeredPosition = position;
        if (selectedGameView) {
            if (auto* tileView = selectedGameView->tileMapView.getTile(position)) {
                state->selectedTile = *tileView;
            }
        }
        if (forceSelectUnit.has_value()) {
            bottomUnitTable.selectUnit(forceSelectUnit);
        } else if (selectUnit && selectedGameView) {
            for (const auto& u : selectedGameView->civView.getUnits()) {
                if (auto tile = u.getTile(); tile && tile->position() == position) {
                    bottomUnitTable.selectUnit(u);
                    break;
                }
            }
        }
        return changed;
    };
    return adapter;
}

WorldScreen::UnitTableAdapter WorldScreen::buildDefaultUnitTableAdapter() {
    struct FallbackUnitTableState {
        std::optional<view::MapUnitView> selectedUnit;
        std::optional<view::ForeignCityView> selectedCity;
        std::optional<view::SpyView> selectedSpy;
    };
    auto state = std::make_shared<FallbackUnitTableState>();

    UnitTableAdapter adapter;
    adapter.actor = std::make_shared<gdx::Table>();
    adapter.getSelectedUnitFn = [state]() { return state->selectedUnit; };
    adapter.getSelectedCityFn = [state]() { return state->selectedCity; };
    adapter.getSelectedSpyFn = [state]() { return state->selectedSpy; };
    adapter.selectUnitFn = [state](const std::optional<view::MapUnitView>& unit) {
        state->selectedUnit = unit;
        if (!unit.has_value()) {
            state->selectedCity.reset();
        }
    };
    adapter.selectSpyFn = [state](const std::optional<view::SpyView>& spy) {
        state->selectedSpy = spy;
    };
    return adapter;
}

WorldScreen::UndoHandlerAdapter WorldScreen::buildDefaultUndoHandlerAdapter() {
    struct FallbackUndoState {
        std::shared_ptr<logic::GameInfo> checkpoint;
    };
    auto state = std::make_shared<FallbackUndoState>();

    UndoHandlerAdapter adapter;
    adapter.canUndoFn = [state]() { return state->checkpoint != nullptr; };
    adapter.recordCheckpointFn = [this, state]() {
        if (gameInfo) {
            state->checkpoint = gameInfo->cloneShared();
        }
    };
    adapter.restoreCheckpointFn = [this, state]() {
        if (state->checkpoint) {
            auto restored = state->checkpoint->cloneShared();
            restored->setTransients();
            state->checkpoint.reset();
            startNewScreenJob(std::move(restored), autoPlay_, true);
        }
    };
    adapter.clearCheckpointsFn = [state]() { state->checkpoint.reset(); };
    return adapter;
}

// ============================================================================
// Accessors
// ============================================================================

bool WorldScreen::canChangeState() const noexcept {
    return isPlayersTurn && viewingCiv != nullptr && !viewingCiv->isSpectator;
}

logic::civilization::Civilization& WorldScreen::getSelectedCiv() const {
    if (selectedCiv == nullptr) {
        throw std::logic_error("WorldScreen::selectedCiv is null");
    }
    return *selectedCiv;
}

view::GameView& WorldScreen::getSpectatorGameView() {
    if (!spectatorGameView_) {
        if (!viewingCiv || !viewingCiv->isSpectator) {
            throw std::logic_error("Managed to disable fog of war without being spectator?!");
        }
        spectatorGameView_ = std::make_unique<view::GameView>(*gameInfo, *viewingCiv, true);
    }
    return *spectatorGameView_;
}

view::GameView& WorldScreen::getGameViewConsideringForOfWar() {
    return fogOfWar ? *selectedGameView : getSpectatorGameView();
}

// ============================================================================
// BaseScreen overrides
// ============================================================================

void WorldScreen::dispose() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
    cancelResizeDeferTimer();
    events_.stopReceiving();
    if (statusButtons) {
        statusButtons->dispose();
    }
    basescreen::BaseScreen::dispose();
}

models::ruleset::Ruleset WorldScreen::getCivilopediaRuleset() {
    return gameInfo ? gameInfo->ruleset : basescreen::BaseScreen::getCivilopediaRuleset();
}

void WorldScreen::openOptionsPopup(
    std::optional<popups::options::OptionsPopupPages> startingPage,
    bool withDebug,
    std::function<void()> onClose) {
    // Handle disabling and re-enabling WASD listener while Options are open.
    if (stage && stage->getRoot()) {
        std::shared_ptr<gdx::EventListener> oldListener;
        for (const auto& listener : stage->getRoot()->getListeners()) {
            if (dynamic_cast<components::input::KeyboardPanningListener*>(listener.get()) !=
                nullptr) {
                oldListener = listener;
                break;
            }
        }
        if (oldListener) {
            stage->getRoot()->removeListener(oldListener);
            if (auto* panning =
                    dynamic_cast<components::input::KeyboardPanningListener*>(oldListener.get())) {
                panning->dispose();
            }
        }
    }

    auto alive = aliveToken_;
    basescreen::BaseScreen::openOptionsPopup(
        startingPage,
        withDebug,
        [this, alive, onCloseCb = std::move(onClose)]() {
            if (alive->load()) {
                addKeyboardListener();
            }
            if (onCloseCb) {
                onCloseCb();
            }
        });
}

components::input::DispatcherVetoer WorldScreen::getShortcutDispatcherVetoer() {
    // We contain a map...
    return components::input::KeyShortcutDispatcherVeto::createTileGroupMapDispatcherVetoer();
}

void WorldScreen::resize(int width, int height) {
    const bool hadPendingTimer = hasPendingResizeDeferTimer();
    cancelResizeDeferTimer();

    if (!hadPendingTimer && stage && stage->getViewport() &&
        stage->getViewport()->getScreenWidth() == width &&
        stage->getViewport()->getScreenHeight() == height) {
        return;
    }

    if (utils::Concurrency::isSingleThreadedPlatform()) {
        startNewScreenJob(gameInfo, autoPlay_, true); // start over
        return;
    }

    auto state = std::make_shared<ResizeTimerState>();
    {
        std::lock_guard<std::mutex> lock(resizeTimerMutex_);
        resizeDeferTimer_ = state;
    }

    auto infoCopy = gameInfo;
    auto autoPlayCopy = autoPlay_;
    auto alive = aliveToken_;

    state->thread = std::thread([this, state, infoCopy, autoPlayCopy, alive]() {
        std::unique_lock<std::mutex> lock(state->mutex);
        const bool cancelled = state->cv.wait_for(
            lock,
            std::chrono::milliseconds(500),
            [&state]() { return state->cancelled; });
        if (cancelled || state->cancelled) {
            return;
        }
        lock.unlock();

        if (alive->load()) {
            std::lock_guard<std::mutex> timerLock(resizeTimerMutex_);
            if (resizeDeferTimer_ == state) {
                resizeDeferTimer_.reset();
            }
        }
        startNewScreenJob(infoCopy, autoPlayCopy, true); // start over
    });
}

void WorldScreen::render(float delta) {
    // This is so that updates happen in the MAIN THREAD, where there is a GL Context,
    // otherwise images will not load properly!
    if (shouldUpdate && !hasPendingResizeDeferTimer()) {
        shouldUpdate = false;

        // Since updating the worldscreen can take a long time, especially the first time,
        // we disable input processing to avoid ANRs.
        if (gdx::Gdx::isInitialized()) {
            gdx::Gdx::input().setInputProcessor(nullptr);
        }
        update();
        showTutorialsOnNextTurn();
        // Update may have replaced the worldscreen with a GreatPersonPickerScreen etc,
        // so the input would already be set.
        if (gdx::Gdx::isInitialized() && gdx::Gdx::input().getInputProcessor() == nullptr) {
            screenReaderInputProcessor_ =
                screenreader::ScreenReaderController::inputFor(getStage());
            gdx::Gdx::input().setInputProcessor(screenReaderInputProcessor_.get());
        }
    }

    basescreen::BaseScreen::render(delta);
}

// ============================================================================
// Screen navigation & actions
// ============================================================================

void WorldScreen::openEmpireOverview(
    std::optional<overviewscreen::EmpireOverviewCategories> category,
    const std::string& selection) {
    if (!selectedGameView) {
        return;
    }
    auto civView = selectedGameView->civView;
    getGame().pushScreen([civView, category, selection]() {
        return std::make_shared<overviewscreen::EmpireOverviewScreen>(
            civView, category, selection);
    });
}

void WorldScreen::openNewGameScreen() {
    if (!gameInfo) {
        return;
    }
    auto newGameSetupInfo = models::metadata::GameSetupInfo::fromGameInfo(*gameInfo);
    newGameSetupInfo.reseedMapParameters();

    const auto hooks = getRuntimeHooks();
    if (hooks.createNewGameScreen) {
        auto screen = hooks.createNewGameScreen(newGameSetupInfo);
        getGame().pushScreen([screen]() { return screen; });
        return;
    }

    auto newGameScreen = std::make_shared<newgamescreen::NewGameScreen>(newGameSetupInfo);
    const auto ngHooks = newgamescreen::NewGameScreen::getRuntimeHooks();
    std::shared_ptr<basescreen::BaseScreen> baseScreen =
        ngHooks.asBaseScreen ? ngHooks.asBaseScreen(newGameScreen)
                             : wrapGdxScreenAsBaseScreen(newGameScreen);
    getGame().pushScreen([baseScreen]() { return baseScreen; });
}

void WorldScreen::openSaveGameScreen() {
    // See #10353 - we don't support locally saving an online multiplayer game.
    if (!gameInfo || gameInfo->gameParameters.isOnlineMultiplayer) {
        return;
    }
    const auto hooks = getRuntimeHooks();
    if (hooks.createSaveGameScreen) {
        auto info = gameInfo;
        getGame().pushScreen([hooks, info]() -> std::shared_ptr<basescreen::BaseScreen> {
            return hooks.createSaveGameScreen(*info);
        });
        return;
    }

    auto info = gameInfo;
    getGame().pushScreen([info]() -> std::shared_ptr<basescreen::BaseScreen> {
        return wrapGdxScreenAsBaseScreen(std::make_shared<savescreens::SaveGameScreen>(info));
    });
}

void WorldScreen::openDeveloperConsole() {
    if (!gameInfo) {
        return;
    }
    // No cheating unless you're by yourself, ignoring a possible spectator.
    int humanNonSpectatorCount = 0;
    for (const auto& civ : gameInfo->civilizations) {
        if (civ && civ->isHuman() && !civ->isSpectator) {
            ++humanNonSpectatorCount;
        }
    }
    if (humanNonSpectatorCount > 1) {
        return;
    }
    auto popup = std::make_shared<devconsole::DevConsolePopup>(*this);
    if (auto root = popup->stageToShowOn.getRoot()) {
        root->removeActor(popup.get());
        popup->stageToShowOn.addActor(popup);
    }
}

bool WorldScreen::hasPendingTradeRequests() const {
    return viewingCiv != nullptr && !viewingCiv->tradeRequests.empty();
}

bool WorldScreen::hasPendingFreeGreatPerson() const {
    return viewingCiv != nullptr && viewingCiv->greatPeople.freeGreatPeople > 0;
}

void WorldScreen::openGreatPersonPicker() {
    deferFreeGreatPersonPicker = false;
    const auto hooks = getRuntimeHooks();
    if (hooks.createGreatPersonPickerScreen && viewingCiv) {
        auto civ = viewingCiv;
        getGame().pushScreen([this, hooks, civ]() -> std::shared_ptr<basescreen::BaseScreen> {
            return hooks.createGreatPersonPickerScreen(*this, *civ);
        });
    }
}

void WorldScreen::setSelectedCiv(logic::civilization::Civilization& civ) {
    if (!viewingCiv || !viewingCiv->isSpectator) {
        throw std::logic_error("Tried to select a different civ when not spectator!");
    }
    selectedCiv = &civ;
    selectedGameView = std::make_unique<view::GameView>(*gameInfo, civ, viewingCiv->isSpectator);
}

WorldScreen::RestoreState WorldScreen::getRestoreState() const {
    return RestoreState(
        mapHolder,
        selectedCiv != nullptr ? selectedCiv->civID : std::string{},
        viewingCiv != nullptr ? viewingCiv->civID : std::string{},
        fogOfWar);
}

// ============================================================================
// Keyboard bindings & UI toggling
// ============================================================================

void WorldScreen::addKeyboardPresses() {
    using components::input::KeyboardBinding;
    using overviewscreen::EmpireOverviewCategories;

    globalShortcuts.add(KeyboardBinding::DeselectOrQuit, [this]() { backButtonAndESCHandler(); });

    // Space and N are assigned in NextTurnButton constructor.
    // Functions that have a big button are assigned there (WorldScreenTopBar, TechPolicyDiplomacyButtons..).
    globalShortcuts.add(KeyboardBinding::Civilopedia, [this]() { openCivilopedia(); });
    globalShortcuts.add(KeyboardBinding::EmpireOverviewTrades, [this]() {
        openEmpireOverview(EmpireOverviewCategories::Trades);
    });
    globalShortcuts.add(KeyboardBinding::EmpireOverviewUnits, [this]() {
        openEmpireOverview(EmpireOverviewCategories::Units);
    });
    globalShortcuts.add(KeyboardBinding::EmpireOverviewPolitics, [this]() {
        openEmpireOverview(EmpireOverviewCategories::Politics);
    });
    globalShortcuts.add(KeyboardBinding::EmpireOverviewNotifications, [this]() {
        openEmpireOverview(EmpireOverviewCategories::Notifications);
    });
    globalShortcuts.add(KeyboardBinding::VictoryScreen, [this]() {
        getGame().pushScreen([this]() {
            return std::make_shared<victoryscreen::VictoryScreen>(*this);
        });
    });
    globalShortcuts.add(KeyboardBinding::EmpireOverviewStats, [this]() {
        openEmpireOverview(EmpireOverviewCategories::Stats);
    });
    globalShortcuts.add(KeyboardBinding::EmpireOverviewResources, [this]() {
        openEmpireOverview(EmpireOverviewCategories::Resources);
    });
    globalShortcuts.add(KeyboardBinding::QuickSave, [this]() {
        if (gameInfo) {
            savescreens::QuickSave::save(*gameInfo, *this);
        }
    });
    globalShortcuts.add(KeyboardBinding::QuickLoad, [this]() {
        savescreens::QuickSave::load(*this);
    });
    globalShortcuts.add(KeyboardBinding::ViewCapitalCity, [this]() {
        if (!gameInfo || !selectedGameView) {
            return;
        }
        auto* capital = gameInfo->getCurrentPlayerCivilization().getCapital();
        if (capital != nullptr && !mapHolder.setCenterPosition(capital->location)) {
            auto cityView = selectedGameView->getCityView(*capital);
            getGame().pushScreen([cityView]() {
                return std::make_shared<cityscreen::CityScreen>(cityView);
            });
        }
    });
    globalShortcuts.add(KeyboardBinding::Options, [this]() {
        // Game Options
        openOptionsPopup(std::nullopt, false, [this]() {
            if (nextTurnButton) {
                nextTurnButton->update();
            }
        });
    });
    globalShortcuts.add(KeyboardBinding::SaveGame, [this]() { openSaveGameScreen(); });
    globalShortcuts.add(KeyboardBinding::LoadGame, [this]() {
        const auto hooks = getRuntimeHooks();
        if (hooks.createLoadGameScreen) {
            getGame().pushScreen([hooks]() -> std::shared_ptr<basescreen::BaseScreen> {
                return hooks.createLoadGameScreen();
            });
        } else {
            getGame().pushScreen([]() -> std::shared_ptr<basescreen::BaseScreen> {
                return wrapGdxScreenAsBaseScreen(
                    std::make_shared<savescreens::LoadGameScreen>());
            });
        }
    });
    globalShortcuts.add(KeyboardBinding::QuitGame, [this]() {
        // WorldScreen is the last screen, so this quits.
        getGame().popScreen();
    });
    globalShortcuts.add(KeyboardBinding::NewGame, [this]() { openNewGameScreen(); });
    globalShortcuts.add(KeyboardBinding::MusicPlayer, [this]() {
        const auto hooks = getRuntimeHooks();
        if (hooks.openMusicPopup) {
            hooks.openMusicPopup(*this);
        }
    });
    globalShortcuts.add(gdx::Input::Keys::NUMPAD_ADD, [this]() {
        if (mapHolder.scrollPane) {
            mapHolder.scrollPane->zoomIn();
        }
    });
    globalShortcuts.add(gdx::Input::Keys::NUMPAD_SUBTRACT, [this]() {
        if (mapHolder.scrollPane) {
            mapHolder.scrollPane->zoomOut();
        }
    });
    globalShortcuts.add(KeyboardBinding::ToggleUI, [this]() { toggleUI(); });
    globalShortcuts.add(KeyboardBinding::ToggleYieldDisplay, [this]() {
        minimapWrapper.toggleYieldDisplay();
    });
    globalShortcuts.add(KeyboardBinding::ToggleWorkedTilesDisplay, [this]() {
        minimapWrapper.toggleWorkedTilesDisplay();
    });
    globalShortcuts.add(KeyboardBinding::ToggleMovementDisplay, [this]() {
        minimapWrapper.toggleMovementDisplay();
    });
    globalShortcuts.add(KeyboardBinding::ToggleResourceDisplay, [this]() {
        minimapWrapper.toggleResourceDisplay();
    });
    globalShortcuts.add(KeyboardBinding::ToggleImprovementDisplay, [this]() {
        minimapWrapper.toggleImprovementDisplay();
    });

    globalShortcuts.add(KeyboardBinding::DeveloperConsole, [this]() { openDeveloperConsole(); });
}

void WorldScreen::toggleUI() {
    uiEnabled_ = !uiEnabled_;
    if (topBar.actor) {
        topBar.actor->setVisible(uiEnabled_);
    }
    if (statusButtons) {
        statusButtons->setVisible(uiEnabled_);
    }
    if (techPolicyAndDiplomacy.actor) {
        techPolicyAndDiplomacy.actor->setVisible(uiEnabled_);
    }
    if (tutorialTaskTable_.actor) {
        tutorialTaskTable_.actor->setVisible(uiEnabled_);
    }
    if (bottomTileInfoTable.actor) {
        bottomTileInfoTable.actor->setVisible(uiEnabled_);
    }
    if (unitActionsTable.actor) {
        unitActionsTable.actor->setVisible(uiEnabled_);
    }
    if (notificationsScroll.actor) {
        notificationsScroll.actor->setVisible(uiEnabled_);
    }
    if (minimapWrapper.actor) {
        minimapWrapper.actor->setVisible(uiEnabled_);
    }
    if (bottomUnitTable.actor) {
        bottomUnitTable.actor->setVisible(uiEnabled_);
    }
    if (uiEnabled_) {
        battleTable.update();
    } else if (battleTable.actor) {
        battleTable.actor->setVisible(false);
    }
}

void WorldScreen::addKeyboardListener() {
    if (stage && stage->getRoot() && mapHolder.scrollPane) {
        stage->getRoot()->addListener(
            std::make_shared<components::input::KeyboardPanningListener>(
                *mapHolder.scrollPane, /*allowWASD=*/true));
    }
}

// ============================================================================
// Multiplayer reload
// ============================================================================

void WorldScreen::loadLatestMultiplayerState(utils::CoroutineScope& scope) {
    if (game == nullptr || game->getScreen().get() != this) {
        // User already went somewhere else.
        return;
    }

    auto loadingGamePopup = std::make_shared<popups::Popup>(*this);
    auto alive = aliveToken_;
    utils::launchOnGLThread(scope, [loadingGamePopup, alive](utils::CoroutineScope&) {
        if (!alive->load()) {
            return;
        }
        loadingGamePopup->addGoodSizedLabel("Loading latest game state...");
        loadingGamePopup->open();
    });

    try {
        utils::debug(
            "loadLatestMultiplayerState current game: gameId: %s, turn: %s, curCiv: %s",
            gameInfo->gameId,
            gameInfo->turns,
            gameInfo->currentPlayer);
        auto latestGame = std::make_shared<logic::GameInfo>(
            game->onlineMultiplayer->multiplayerServer.downloadGame(gameInfo->gameId));
        utils::debug(
            "loadLatestMultiplayerState downloaded game: gameId: %s, turn: %s, curCiv: %s",
            latestGame->gameId,
            latestGame->turns,
            latestGame->currentPlayer);
        if (viewingCiv->civID == latestGame->currentPlayer ||
            viewingCiv->civID == Constants::spectator) {
            game->notifyTurnStarted();
        }
        utils::launchOnGLThread(scope, [loadingGamePopup, alive](utils::CoroutineScope&) {
            if (alive->load()) {
                loadingGamePopup->close();
            }
        });
        startNewScreenJob(std::move(latestGame), autoPlay_);
    } catch (...) {
        auto ex = std::current_exception();
        utils::launchOnGLThread(
            scope,
            [this, loadingGamePopup, alive, ex](utils::CoroutineScope& glScope) {
                if (!alive->load()) {
                    return;
                }
                const auto [message, isUserError] =
                    savescreens::LoadGameScreen::getLoadExceptionMessage(
                        ex, "Couldn't download the latest game state!");
                (void)isUserError;
                loadingGamePopup->clear();
                loadingGamePopup->addGoodSizedLabel(message).colspan(2).row();
                loadingGamePopup
                    ->addButton(
                        "Retry",
                        [this, alive, glScope]() {
                            utils::launchOnThreadPool(
                                glScope,
                                "Load latest multiplayer state after error",
                                [this, alive](utils::CoroutineScope& retryScope) {
                                    if (alive->load()) {
                                        loadLatestMultiplayerState(retryScope);
                                    }
                                });
                        })
                    .right();
                loadingGamePopup
                    ->addButton(
                        "Main menu",
                        [this]() {
                            getGame().pushScreen([]() {
                                return std::make_shared<mainmenuscreen::MainMenuScreen>();
                            });
                        })
                    .left();
            });
    }
}

// ============================================================================
// Main update pass & pending decisions
// ============================================================================

void WorldScreen::update() {
    if (uiEnabled_) {
        displayTutorialsOnUpdate();

        updateSelectedCiv();

        bottomUnitTable.update();

        minimapWrapper.update(getGameViewConsideringForOfWar().civView.getCiv());
        bottomTileInfoTable.update(
            getGameViewConsideringForOfWar().civView, mapHolder.selectedTile());
        bottomTileInfoTable.setPosition();

        battleTable.update();
    }

    mapHolder.resetArrows();
    if (UncivGame::isCurrentInitialized() &&
        UncivGame::current().settings.showUnitMovements && selectedGameView) {
        mapHolder.updateMovementOverlay(
            getGameViewConsideringForOfWar(), selectedGameView->civView.getUnits());
    }

    if (zoomController_) {
        const bool showZoom = UncivGame::isCurrentInitialized()
                                  ? UncivGame::current().settings.showZoomButtons
                                  : (game != nullptr && game->settings.showZoomButtons);
        zoomController_->setVisible(showZoom);
    }

    // If we use the clone, then when we update viewable tiles it doesn't update the explored
    // tiles of the civ (causes a bug when moving a unit to an unexplored tile).
    mapHolder.updateTiles(getGameViewConsideringForOfWar().civView);

    if (selectedCiv != nullptr) {
        topBar.update(*selectedCiv);
    }

    if (techPolicyAndDiplomacy.update()) {
        displayTutorial(models::TutorialTrigger::OtherCivEncountered);
    }

    if (uiEnabled_) {
        // UnitActionsTable measures geometry (its own y, techPolicyAndDiplomacy and fogOfWarButton),
        // so call update this late.
        if (unitActionsTable.actor && bottomUnitTable.actor) {
            unitActionsTable.actor->setY(bottomUnitTable.actor->getHeight());
        }
        unitActionsTable.update(bottomUnitTable.getSelectedUnit());
    }

    // If the game has ended, stop AutoPlay.
    if (autoPlayAdapter_.isAutoPlaying() && gameInfo && !gameInfo->oneMoreTurnMode &&
        (viewingCiv->isDefeated() || gameInfo->checkForVictory())) {
        autoPlayAdapter_.stopAutoPlay();
    }

    showPendingDecision();
    updateGameplayButtons();

    // Late: the task card is fitted into the room left by the widgets around it,
    // so they must have their final size.
    if (uiEnabled_) {
        tutorialTaskTable_.update();
    }

    const float stageWidth = getStage().getWidth();
    const float stageHeight = getStage().getHeight();
    const float coveredNotificationsTop =
        stageHeight - (statusButtons ? statusButtons->getY() : stageHeight);
    const float coveredNotificationsBottom =
        bottomTileInfoTable.getCoveredNotificationsBottom();
    notificationsScroll.update(
        viewingCiv->notifications, coveredNotificationsTop, coveredNotificationsBottom);

    const bool showMinimap = game != nullptr && game->settings.showMinimap;
    const float posZoomFromRight =
        showMinimap
            ? (minimapWrapper.actor ? minimapWrapper.actor->getWidth() : 0.0f)
            : (bottomTileInfoTable.actor ? bottomTileInfoTable.actor->getWidth() : 0.0f);
    if (zoomController_) {
        zoomController_->setPosition(
            stageWidth - posZoomFromRight - 10.0f, 10.0f, gdx::Align::bottomRight);
    }
}

void WorldScreen::showPendingDecision() {
    if (popups::hasOpenPopups(*this) || autoPlayAdapter_.isAutoPlaying() || !isPlayersTurn) {
        return;
    }

    const auto popupAlerts =
        selectedGameView ? selectedGameView->civView.getPopupAlerts()
                         : std::vector<view::PopupAlertView>{};
    const auto hooks = getRuntimeHooks();

    if (viewingCiv->shouldShowDiplomaticVotingResults()) {
        if (hooks.createDiplomaticVoteResultScreen) {
            auto votes = gameInfo->diplomaticVictoryVotesCast;
            auto civ = viewingCiv;
            getGame().pushScreen(
                [hooks, votes = std::move(votes), civ]() -> std::shared_ptr<basescreen::BaseScreen> {
                    return hooks.createDiplomaticVoteResultScreen(votes, *civ);
                });
        }
    } else if (!gameInfo->oneMoreTurnMode &&
               (viewingCiv->isDefeated() || gameInfo->checkForVictory())) {
        getGame().pushScreen([this]() {
            return std::make_shared<victoryscreen::VictoryScreen>(*this);
        });
    } else if (hasPendingFreeGreatPerson() && !deferFreeGreatPersonPicker) {
        openGreatPersonPicker();
    } else if (!popupAlerts.empty()) {
        if (hooks.openAlertPopup) {
            hooks.openAlertPopup(*this, popupAlerts.front());
        }
    } else if (!hasPendingTradeRequests()) {
        deferTradeRequests = false;
    } else if (!deferTradeRequests) {
        // The player may have spent resources or accepted another offer while reviewing the map.
        const auto requestsSnapshot = viewingCiv->tradeRequests;
        logic::trade::TradeEvaluation evaluator;
        for (const auto& tradeRequest : requestsSnapshot) {
            const auto& requester = gameInfo->getCivilization(tradeRequest.requestingCiv);
            if (!evaluator.isTradeValid(tradeRequest.trade, *viewingCiv, requester)) {
                auto it = std::find(viewingCiv->tradeRequests.begin(),
                                    viewingCiv->tradeRequests.end(),
                                    tradeRequest);
                if (it != viewingCiv->tradeRequests.end()) {
                    viewingCiv->tradeRequests.erase(it);
                }
            }
        }

        if (hasPendingTradeRequests() && hooks.openTradePopup) {
            hooks.openTradePopup(*this);
        }
    }
}

void WorldScreen::displayTutorialsOnUpdate() {
    using models::TutorialTrigger;

    displayTutorial(TutorialTrigger::Introduction);

    displayTutorial(TutorialTrigger::EnemyCityNeedsConqueringWithMeleeUnit, [this]() {
        for (const auto& [civKey, diplo] : viewingCiv->diplomacy) {
            (void)civKey;
            if (diplo.diplomaticStatus != logic::civilization::diplomacy::DiplomaticStatus::War) {
                continue;
            }
            auto* other = diplo.getOtherCivOrNull();
            if (other == nullptr) {
                continue;
            }
            for (const auto& city : other->cities) {
                if (!city || city->health != 1) {
                    continue;
                }
                for (auto* tile : city->getCenterTile().getTilesInDistance(2)) {
                    if (tile == nullptr) {
                        continue;
                    }
                    for (auto* unit : tile->getUnits()) {
                        if (unit != nullptr && unit->civ == viewingCiv.get()) {
                            return true;
                        }
                    }
                }
            }
        }
        return false;
    });

    displayTutorial(TutorialTrigger::AfterConquering, [this]() {
        for (const auto& city : viewingCiv->cities) {
            if (city && city->hasJustBeenConquered) {
                return true;
            }
        }
        return false;
    });

    displayTutorial(TutorialTrigger::InjuredUnits, [this]() {
        for (auto* unit : gameInfo->getCurrentPlayerCivilization().units.getCivUnits()) {
            if (unit != nullptr && unit->health < 100) {
                return true;
            }
        }
        return false;
    });

    displayTutorial(TutorialTrigger::Workers, [this]() {
        for (auto* unit : gameInfo->getCurrentPlayerCivilization().units.getCivUnits()) {
            if (unit != nullptr && unit->cache.hasUniqueToBuildImprovements &&
                unit->isCivilian() && !unit->isGreatPerson()) {
                return true;
            }
        }
        return false;
    });
}

void WorldScreen::updateSelectedCiv() {
    // Only spectators/replays follow the selection's owner. For ordinary players selectedCiv must
    // stay viewingCiv: otherwise a selected unit that just changed owner (gifted to a city-state,
    // captured) would switch the whole view to its new owner, defeat UnitPresenter's
    // "no longer ours" deselection, and leave a stale selection.
    if (!viewingCiv || !viewingCiv->isSpectator) {
        return;
    }

    if (const auto selectedUnit = bottomUnitTable.getSelectedUnit(); selectedUnit.has_value()) {
        setSelectedCiv(selectedUnit->civ().getCiv());
    } else if (const auto selectedCity = bottomUnitTable.getSelectedCity();
               selectedCity.has_value()) {
        setSelectedCiv(selectedCity->owningCiv().getCiv());
    } else {
        setSelectedCiv(*viewingCiv);
    }
}

void WorldScreen::restore(const RestoreState& restoreState) {
    // This is not the case if you have a multiplayer game where you play as 2 civs.
    if (!viewingCiv || viewingCiv->civID != restoreState.viewingCivName) {
        return;
    }

    if (mapHolder.scrollPane) {
        mapHolder.scrollPane->zoom(restoreState.zoom);
        mapHolder.scrollPane->setScrollX(restoreState.scrollX);
        mapHolder.scrollPane->setScrollY(restoreState.scrollY);
        mapHolder.scrollPane->updateVisualScroll();
    }

    if (!viewingCiv->isSpectator) {
        return;
    }
    setSelectedCiv(gameInfo->getCivilization(restoreState.selectedCivName));
    fogOfWar = restoreState.fogOfWar;
}

// ============================================================================
// Turn advancement
// ============================================================================

void WorldScreen::nextTurn() {
    isPlayersTurn = false;
    shouldUpdate = true;
    auto progressBar = status::NextTurnProgress::create(nextTurnButton.get());
    progressBar->start(*this);

    auto alive = aliveToken_;
    // On a separate thread so the user can explore their world while passing the turn.
    nextTurnUpdateJob_ = utils::Concurrency::runOnNonDaemonThreadPool(
        "NextTurn",
        [this, progressBar, alive](utils::CoroutineScope& scope) {
            if (!alive->load()) {
                return;
            }
            utils::debug("Next turn starting");
            const auto startTime = std::chrono::steady_clock::now();

            auto originalGameInfo = gameInfo;
            auto gameInfoClone = originalGameInfo->cloneShared();
            // This can get expensive on large games, not the clone itself.
            gameInfoClone->setTransients();

            progressBar->increment();

            gameInfoClone->nextTurn(progressBar.get(), true);

            if (originalGameInfo->gameParameters.isOnlineMultiplayer) {
                // Outer try-catch for non-auth exceptions.
                try {
                    // Keep retrying if upload fails AND reauthentication succeeds.
                    bool retryUpload = false;
                    do {
                        try {
                            game->onlineMultiplayer->updateGame(*gameInfoClone);
                            // Upload succeeded.
                            retryUpload = false;
                        } catch (const logic::multiplayer::storage::MultiplayerAuthException&) {
                            // True only if authentication succeeds (the popup permits retries).
                            // False only if user closes the auth popup or popup init crashes.
                            if (utils::Concurrency::isSingleThreadedPlatform() ||
                                utils::Concurrency::isOnGLThread()) {
                                if (alive->load()) {
                                    auto authPopup =
                                        std::make_shared<popups::AuthPopup>(*this, nullptr);
                                    authPopup->open(true);
                                }
                                retryUpload = false;
                            } else {
                                auto authPromise = std::make_shared<std::promise<bool>>();
                                auto authFuture = authPromise->get_future();
                                auto completed = std::make_shared<std::atomic<bool>>(false);
                                auto completeAuth = [authPromise, completed](bool result) {
                                    if (!completed->exchange(true)) {
                                        authPromise->set_value(result);
                                    }
                                };

                                utils::launchOnGLThread(
                                    scope,
                                    [this, alive, completeAuth](utils::CoroutineScope&) {
                                        if (!alive->load()) {
                                            completeAuth(false);
                                            return;
                                        }
                                        try {
                                            auto authPopup = std::make_shared<popups::AuthPopup>(
                                                *this, completeAuth);
                                            authPopup->open(true);
                                        } catch (...) {
                                            // GL thread crashed during AuthPopup init, wrap up.
                                            completeAuth(false);
                                            // Ensure exception is passed to crash handler.
                                            throw;
                                        }
                                    });
                                retryUpload = authFuture.get();
                            }
                        }
                    } while (retryUpload);
                } catch (const logic::multiplayer::storage::FileStorageRateLimitReached& ex) {
                    const std::string message =
                        "Server limit reached! Please wait for [" +
                        std::to_string(ex.limitRemainingSeconds) + "] seconds";
                    utils::launchOnGLThread(
                        scope, [this, alive, message](utils::CoroutineScope&) {
                            if (!alive->load()) {
                                return;
                            }
                            auto popup = std::make_shared<popups::Popup>(*this);
                            popup->addGoodSizedLabel(message).row();
                            popup->addCloseButton();
                            popup->open();
                        });
                    failedUpload_ = true;
                    shouldUpdate = true;
                    return;
                } catch (const std::exception& ex) {
                    const std::string reason =
                        (ex.what() != nullptr && ex.what()[0] != '\0') ? std::string(ex.what())
                                                                       : std::string("Unknown");
                    const std::string message = "Could not upload game! Reason: [" + reason + "]";
                    const std::string clipboardDetails = reason;
                    utils::launchOnGLThread(
                        scope,
                        [this, alive, message, clipboardDetails](utils::CoroutineScope&) {
                            if (!alive->load()) {
                                return;
                            }
                            auto popup = std::make_shared<popups::Popup>(*this);
                            popup->addGoodSizedLabel(message).row();
                            popup->addButton("Copy to clipboard", [clipboardDetails]() {
                                if (gdx::Gdx::isInitialized()) {
                                    gdx::Gdx::app().getClipboard().setContents(clipboardDetails);
                                }
                            });
                            popup->addCloseButton();
                            popup->open();
                        });
                    // Since we couldn't push the new game clone, we need to try again.
                    failedUpload_ = true;
                    shouldUpdate = true;
                    return;
                } catch (...) {
                    const std::string message = "Could not upload game! Reason: [Unknown]";
                    utils::launchOnGLThread(
                        scope, [this, alive, message](utils::CoroutineScope&) {
                            if (!alive->load()) {
                                return;
                            }
                            auto popup = std::make_shared<popups::Popup>(*this);
                            popup->addGoodSizedLabel(message).row();
                            popup->addButton("Copy to clipboard", []() {
                                if (gdx::Gdx::isInitialized()) {
                                    gdx::Gdx::app().getClipboard().setContents("Unknown error");
                                }
                            });
                            popup->addCloseButton();
                            popup->open();
                        });
                    failedUpload_ = true;
                    shouldUpdate = true;
                    return;
                }
            }

            if (game == nullptr || game->gameInfo != originalGameInfo) {
                // While this was turning we loaded another game.
                return;
            }

            const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                       std::chrono::steady_clock::now() - startTime)
                                       .count();
            utils::debug("Next turn took %sms", elapsedMs);

            // Special case: when you are the only alive human player, the game is always up to date.
            if (originalGameInfo->gameParameters.isOnlineMultiplayer) {
                int aliveHumans = 0;
                for (const auto& civ : gameInfoClone->civilizations) {
                    if (civ && civ->isAlive() &&
                        civ->playerType == logic::civilization::PlayerType::Human) {
                        ++aliveHumans;
                    }
                }
                if (aliveHumans == 1) {
                    gameInfoClone->isUpToDate = true;
                }
            }

            progressBar->increment();

            startNewScreenJob(std::move(gameInfoClone), autoPlay_);
        });
}

// ============================================================================
// Due unit cycling
// ============================================================================

std::optional<view::MapUnitView> WorldScreen::cycleThroughDueUnits(
    const std::optional<view::MapUnitView>& unitToSkip) {
    if (!selectedGameView || !viewingCiv) {
        return std::nullopt;
    }

    const auto civView = selectedGameView->getCivView(*viewingCiv);
    std::optional<view::MapUnitView> nextDueUnit;

    if (GUI::getSettings().alternateUnitCycleOrder) {
        std::optional<view::TileView> center;
        if (unitToSkip.has_value()) {
            if (auto t = unitToSkip->getTile()) {
                center = *t;
            }
        }
        if (!center.has_value()) {
            if (auto cap = view::getCapital(civView); cap.has_value()) {
                center = cap->getCenterTile();
            }
        }
        if (!center.has_value()) {
            if (auto* zeroTile =
                    selectedGameView->tileMapView.getTile(logic::map::HexCoord::Zero)) {
                center = *zeroTile;
            }
        }

        std::vector<view::MapUnitView> dueUnits;
        for (const auto& u : civView.getUnits()) {
            if (u.due() && u.isIdle() && (!unitToSkip.has_value() || u != *unitToSkip)) {
                dueUnits.push_back(u);
            }
        }

        if (!center.has_value()) {
            if (!dueUnits.empty()) {
                nextDueUnit = dueUnits.front();
            }
        } else {
            int bestDist = std::numeric_limits<int>::max();
            for (const auto& u : dueUnits) {
                auto tile = u.getTile();
                if (!tile) {
                    continue;
                }
                const int dist = tile->aerialDistanceTo(*center);
                if (!nextDueUnit.has_value() || dist < bestDist) {
                    bestDist = dist;
                    nextDueUnit = u;
                }
            }
        }
    } else {
        // Search starts right after the unit we last cycled to.
        const auto units = civView.getUnits();
        std::size_t start = 0;
        if (lastCycledUnit_.has_value()) {
            for (std::size_t i = 0; i < units.size(); ++i) {
                if (units[i] == *lastCycledUnit_) {
                    start = i + 1;
                    break;
                }
            }
        }

        std::vector<view::MapUnitView> dueUnits;
        for (std::size_t i = start; i < units.size(); ++i) {
            if (units[i].due() && units[i].isIdle()) {
                dueUnits.push_back(units[i]);
            }
        }
        for (std::size_t i = 0; i < start && i < units.size(); ++i) {
            if (units[i].due() && units[i].isIdle()) {
                dueUnits.push_back(units[i]);
            }
        }

        for (const auto& u : dueUnits) {
            if (!unitToSkip.has_value() || u != *unitToSkip) {
                nextDueUnit = u;
                break;
            }
        }
        if (!nextDueUnit.has_value() && !dueUnits.empty()) {
            nextDueUnit = dueUnits.front();
        }
    }

    if (nextDueUnit.has_value()) {
        lastCycledUnit_ = nextDueUnit;
    }
    return nextDueUnit;
}

void WorldScreen::switchToNextUnit(bool resetDue) {
    // Try to select something new if we already have the next pending unit selected.
    auto currentSelected = bottomUnitTable.getSelectedUnit();
    if (currentSelected.has_value() && resetDue) {
        currentSelected->setDue(false);
    }

    const auto nextDueUnit = cycleThroughDueUnits(currentSelected);
    if (nextDueUnit.has_value()) {
        if (auto tile = nextDueUnit->getTile()) {
            mapHolder.setCenterPosition(
                tile->position(), /*immediately=*/false, /*selectUnit=*/false);
        }
        bottomUnitTable.selectUnit(nextDueUnit);
    } else {
        mapHolder.removeBlinkAction();
        mapHolder.setSelectedTile(std::nullopt);
        bottomUnitTable.selectUnit(std::nullopt);
    }
    shouldUpdate = true;
}

bool WorldScreen::isNextTurnUpdateRunning() const {
    return nextTurnUpdateJob_.isValid() && nextTurnUpdateJob_.isActive();
}

// ============================================================================
// Status buttons & gameplay buttons layout
// ============================================================================

void WorldScreen::updateGameplayButtons() {
    if (nextTurnButton) {
        nextTurnButton->update();
    }

    updateAutoPlayStatusButton();
    updateMultiplayerStatusButton();

    if (statusButtons) {
        statusButtons->update(false);
        const float techWidth =
            techPolicyAndDiplomacy.actor ? techPolicyAndDiplomacy.actor->getWidth() : 0.0f;
        const float maxWidth = getStage().getWidth() - techWidth - 25.0f;
        if (statusButtons->getWidth() > maxWidth) {
            statusButtons->update(true);
        }
        const float topBarY = topBar.actor ? topBar.actor->getY() : getStage().getHeight();
        statusButtons->setPosition(
            getStage().getWidth() - statusButtons->getWidth() - 10.0f,
            topBarY - statusButtons->getHeight() - 10.0f);
    }

    // Update chat button position to always be below techPolicyAndDiplomacy.
    chatButton.updatePosition();
}

void WorldScreen::updateAutoPlayStatusButton() {
    if (!statusButtons || game == nullptr) {
        return;
    }
    if (!statusButtons->autoPlayStatusButton) {
        if (game->settings.autoPlay.showAutoPlayButton && nextTurnButton) {
            statusButtons->autoPlayStatusButton =
                std::make_shared<status::AutoPlayStatusButton>(*this, *nextTurnButton);
        }
    } else {
        if (!game->settings.autoPlay.showAutoPlayButton) {
            statusButtons->autoPlayStatusButton.reset();
            autoPlayAdapter_.stopAutoPlay();
        }
    }
}

void WorldScreen::updateMultiplayerStatusButton() {
    if (!statusButtons || !gameInfo || game == nullptr) {
        return;
    }
    if (gameInfo->gameParameters.isOnlineMultiplayer ||
        game->settings.multiplayer.statusButtonInSinglePlayer) {
        if (statusButtons->multiplayerStatusButton != nullptr) {
            return;
        }
        std::shared_ptr<logic::multiplayer::MultiplayerGamePreview> curGame;
        if (game->onlineMultiplayer) {
            curGame = game->onlineMultiplayer->multiplayerFiles.getGameByGameId(gameInfo->gameId);
        }
        statusButtons->multiplayerStatusButton =
            std::make_shared<status::MultiplayerStatusButton>(*this, std::move(curGame));
    } else {
        if (statusButtons->multiplayerStatusButton == nullptr) {
            return;
        }
        statusButtons->multiplayerStatusButton.reset();
    }
}

// ============================================================================
// Tutorials, back/ESC, autosave, timer helpers
// ============================================================================

void WorldScreen::showTutorialsOnNextTurn() {
    using models::TutorialTrigger;
    using models::ruleset::tile::ResourceType;
    using models::ruleset::unique::UniqueType;

    if (game == nullptr || !game->settings.showTutorials || autoPlayAdapter_.isAutoPlaying()) {
        return;
    }

    displayTutorial(TutorialTrigger::SlowStart);
    displayTutorial(TutorialTrigger::CityExpansion, [this]() {
        for (const auto& city : viewingCiv->cities) {
            if (city && city->expansion.tilesClaimed() > 0) {
                return true;
            }
        }
        return false;
    });
    displayTutorial(TutorialTrigger::BarbarianEncountered, [this]() {
        for (auto* tile : viewingCiv->viewableTiles) {
            if (tile == nullptr) {
                continue;
            }
            for (auto* unit : tile->getUnits()) {
                if (unit != nullptr && unit->civ != nullptr && unit->civ->isBarbarian) {
                    return true;
                }
            }
        }
        return false;
    });
    displayTutorial(TutorialTrigger::RoadsAndRailroads, [this]() {
        return viewingCiv->cities.size() > 2;
    });
    displayTutorial(TutorialTrigger::Happiness, [this]() {
        return viewingCiv->getHappiness() < 5;
    });
    displayTutorial(TutorialTrigger::Unhappiness, [this]() {
        return viewingCiv->getHappiness() < 0;
    });
    displayTutorial(TutorialTrigger::GoldenAge, [this]() {
        return viewingCiv->goldenAges.isGoldenAge();
    });
    displayTutorial(TutorialTrigger::IdleUnits, [this]() {
        return gameInfo->turns >= 50 && game->settings.checkForDueUnits;
    });
    displayTutorial(TutorialTrigger::ContactMe, [this]() { return gameInfo->turns >= 100; });

    displayTutorial(TutorialTrigger::LuxuryResource, [this]() {
        for (const auto& entry : viewingCiv->detailedCivResources) {
            if (entry.origin == "All" && entry.resource.resourceType == ResourceType::Luxury) {
                return true;
            }
        }
        return false;
    });
    displayTutorial(TutorialTrigger::StrategicResource, [this]() {
        for (const auto& entry : viewingCiv->detailedCivResources) {
            if (entry.origin == "All" && entry.resource.resourceType == ResourceType::Strategic) {
                return true;
            }
        }
        return false;
    });
    displayTutorial(TutorialTrigger::EnemyCity, [this]() {
        for (auto* knownCiv : viewingCiv->getKnownCivs()) {
            if (knownCiv == nullptr || !viewingCiv->isAtWarWith(*knownCiv)) {
                continue;
            }
            for (const auto& city : knownCiv->cities) {
                if (city && viewingCiv->hasExplored(city->getCenterTile())) {
                    return true;
                }
            }
        }
        return false;
    });
    displayTutorial(TutorialTrigger::Embarking, [this]() {
        return viewingCiv->hasUnique(UniqueType::LandUnitEmbarkation);
    });
    displayTutorial(TutorialTrigger::NaturalWonders, [this]() {
        return !viewingCiv->naturalWonders.empty();
    });
    displayTutorial(TutorialTrigger::WeLoveTheKingDay, [this]() {
        for (const auto& city : viewingCiv->cities) {
            if (city && !city->demandedResource.empty()) {
                return true;
            }
        }
        return false;
    });
}

void WorldScreen::backButtonAndESCHandler() {
    // Deselect Unit.
    if (bottomUnitTable.getSelectedUnit().has_value()) {
        bottomUnitTable.selectUnit(std::nullopt);
        shouldUpdate = true;
        return;
    }

    // Deselect City.
    if (bottomUnitTable.getSelectedCity().has_value()) {
        bottomUnitTable.selectUnit(std::nullopt);
        shouldUpdate = true;
        return;
    }

    if (bottomUnitTable.getSelectedSpy().has_value()) {
        bottomUnitTable.selectSpy(std::nullopt);
        shouldUpdate = true;
        return;
    }

    getGame().popScreen();
}

void WorldScreen::autoSave() {
    waitingForAutosave = true;
    shouldUpdate = true;

    if (!UncivGame::isCurrentInitialized() || !UncivGame::current().files || !gameInfo) {
        waitingForAutosave = false;
        shouldUpdate = true;
        return;
    }

    auto alive = aliveToken_;
    UncivGame::current()
        .files->autosaves.requestAutoSave(*gameInfo, true)
        .invokeOnCompletion([this, alive](std::optional<utils::CancellationException>) {
            if (!alive->load()) {
                return;
            }
            // Only enable the user to next turn once we've saved the current one.
            waitingForAutosave = false;
            shouldUpdate = true;
        });
}

void WorldScreen::cancelResizeDeferTimer() {
    std::shared_ptr<ResizeTimerState> timerState;
    {
        std::lock_guard<std::mutex> lock(resizeTimerMutex_);
        timerState = std::move(resizeDeferTimer_);
    }
    if (!timerState) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(timerState->mutex);
        timerState->cancelled = true;
    }
    timerState->cv.notify_all();
    if (timerState->thread.joinable()) {
        if (timerState->thread.get_id() == std::this_thread::get_id()) {
            timerState->thread.detach();
        } else {
            timerState->thread.join();
        }
    }
}

bool WorldScreen::hasPendingResizeDeferTimer() const {
    std::lock_guard<std::mutex> lock(resizeTimerMutex_);
    return resizeDeferTimer_ != nullptr;
}

// ============================================================================
// RuntimeHooks & global integration wiring
// ============================================================================

void WorldScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

WorldScreen::RuntimeHooks WorldScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

void WorldScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

void WorldScreen::registerRuntimeHooks() {
    status::NextTurnProgress::registerRuntimeHooks();

    // --- UncivGame::RuntimeHooks ---
    {
        auto hooks = UncivGame::getRuntimeHooks();
        if (!hooks.createWorldScreen) {
            hooks.createWorldScreen =
                [](std::shared_ptr<logic::GameInfo> gi,
                   std::shared_ptr<unit::AutoPlay> ap,
                   std::shared_ptr<logic::civilization::Civilization> vc,
                   std::shared_ptr<void> restoreStateOpaque) -> std::shared_ptr<WorldScreen> {
                std::optional<RestoreState> restoreOpt;
                if (restoreStateOpaque) {
                    if (auto typed =
                            std::static_pointer_cast<RestoreState>(restoreStateOpaque)) {
                        restoreOpt = *typed;
                    }
                }
                return std::make_shared<WorldScreen>(
                    std::move(gi), std::move(ap), std::move(vc), std::move(restoreOpt));
            };
        }
        if (!hooks.worldScreenToBaseScreen) {
            hooks.worldScreenToBaseScreen =
                [](const std::shared_ptr<WorldScreen>& ws)
                    -> std::shared_ptr<basescreen::BaseScreen> { return ws; };
        }
        if (!hooks.asWorldScreen) {
            hooks.asWorldScreen =
                [](const std::shared_ptr<basescreen::BaseScreen>& screen)
                    -> std::shared_ptr<WorldScreen> {
                return std::dynamic_pointer_cast<WorldScreen>(screen);
            };
        }
        if (!hooks.setWorldScreenShouldUpdate) {
            hooks.setWorldScreenShouldUpdate = [](WorldScreen& ws, bool shouldUpdateVal) {
                ws.shouldUpdate = shouldUpdateVal;
            };
        }
        if (!hooks.getWorldScreenViewingCivId) {
            hooks.getWorldScreenViewingCivId = [](const WorldScreen& ws) -> std::string {
                return ws.viewingCiv ? ws.viewingCiv->civID : std::string{};
            };
        }
        if (!hooks.getWorldScreenRestoreState) {
            hooks.getWorldScreenRestoreState =
                [](const WorldScreen& ws) -> std::shared_ptr<void> {
                return std::make_shared<RestoreState>(ws.getRestoreState());
            };
        }
        if (!hooks.getWorldScreenGameInfo) {
            hooks.getWorldScreenGameInfo = [](const WorldScreen& ws) { return ws.gameInfo; };
        }
        if (!hooks.stopWorldScreenAutoPlay) {
            hooks.stopWorldScreenAutoPlay = [](WorldScreen& ws) {
                ws.autoPlayHandle().stopAutoPlay();
            };
        }
        UncivGame::setRuntimeHooks(std::move(hooks));
    }

    // --- GUI::RuntimeHooks ---
    {
        auto hooks = GUI::getRuntimeHooks();
        if (!hooks.setWorldScreenShouldUpdate) {
            hooks.setWorldScreenShouldUpdate = [](WorldScreen& ws, bool value) {
                ws.shouldUpdate = value;
            };
        }
        if (!hooks.isWorldScreenPlayersTurn) {
            hooks.isWorldScreenPlayersTurn = [](const WorldScreen& ws) {
                return ws.isPlayersTurn;
            };
        }
        if (!hooks.canWorldScreenChangeState) {
            hooks.canWorldScreenChangeState = [](const WorldScreen& ws) {
                return ws.canChangeState();
            };
        }
        if (!hooks.getWorldScreenMapHolder) {
            hooks.getWorldScreenMapHolder = [](WorldScreen& ws) { return ws.mapHolder.raw; };
        }
        if (!hooks.getWorldScreenUnitTable) {
            hooks.getWorldScreenUnitTable = [](WorldScreen& ws) { return ws.bottomUnitTable.raw; };
        }
        if (!hooks.getWorldScreenSelectedCiv) {
            hooks.getWorldScreenSelectedCiv = [](WorldScreen& ws) { return ws.selectedCiv; };
        }
        if (!hooks.clearWorldScreenUndoCheckpoints) {
            hooks.clearWorldScreenUndoCheckpoints = [](WorldScreen& ws) {
                ws.undoHandler.clearCheckpoints();
            };
        }
        GUI::setRuntimeHooks(std::move(hooks));
    }

    // --- BaseScreen::RuntimeHooks ---
    {
        auto hooks = basescreen::BaseScreen::getRuntimeHooks();
        if (!hooks.isWorldScreenAutoPlaying) {
            hooks.isWorldScreenAutoPlaying = [](const basescreen::BaseScreen& screen) {
                if (const auto* ws = dynamic_cast<const WorldScreen*>(&screen)) {
                    return ws->isAutoPlaying();
                }
                return false;
            };
        }
        if (!hooks.getWorldScreenRuleset) {
            hooks.getWorldScreenRuleset =
                [](const WorldScreen& ws) -> std::optional<models::ruleset::Ruleset> {
                if (ws.gameInfo) {
                    return ws.gameInfo->ruleset;
                }
                return std::nullopt;
            };
        }
        basescreen::BaseScreen::setRuntimeHooks(std::move(hooks));
    }

    // --- GameInfo::RuntimeHooks ---
    {
        auto hooks = logic::GameInfo::getRuntimeHooks();
        if (!hooks.isAutoPlaying) {
            hooks.isAutoPlaying = []() {
                if (auto* g = UncivGame::currentOrNull()) {
                    if (auto ws = g->worldScreen()) {
                        return ws->isAutoPlaying();
                    }
                }
                return false;
            };
        }
        if (!hooks.stopAutoPlay) {
            hooks.stopAutoPlay = []() {
                if (auto* g = UncivGame::currentOrNull()) {
                    if (auto ws = g->worldScreen()) {
                        ws->autoPlayHandle().stopAutoPlay();
                    }
                }
            };
        }
        logic::GameInfo::setRuntimeHooks(std::move(hooks));
    }

    // --- Civilization::RuntimeHooks ---
    {
        auto hooks = logic::civilization::Civilization::getRuntimeHooks();
        if (!hooks.isWorldScreenAutoPlayingForCiv) {
            hooks.isWorldScreenAutoPlayingForCiv =
                [](const logic::civilization::Civilization& civ) {
                    if (auto* g = UncivGame::currentOrNull()) {
                        if (auto ws = g->worldScreen(); ws && ws->selectedGameView) {
                            return &ws->selectedGameView->civView.getCiv() == &civ &&
                                   ws->isAutoPlaying();
                        }
                    }
                    return false;
                };
        }
        logic::civilization::Civilization::setRuntimeHooks(std::move(hooks));
    }

    // --- City::RuntimeHooks ---
    {
        auto hooks = logic::city::City::getRuntimeHooks();
        if (!hooks.isFullAutoPlayAI) {
            hooks.isFullAutoPlayAI = []() {
                if (auto* g = UncivGame::currentOrNull()) {
                    if (auto ws = g->worldScreen()) {
                        return ws->autoPlayHandle().isAutoPlayingAndFullAutoPlayAI();
                    }
                }
                return false;
            };
        }
        logic::city::City::setRuntimeHooks(std::move(hooks));
    }

    // --- UnitAutomation::RuntimeHooks ---
    {
        auto hooks = logic::automation::unit::UnitAutomation::getRuntimeHooks();
        if (!hooks.isAutoPlaying) {
            hooks.isAutoPlaying = []() {
                if (auto ws = GUI::getWorldScreenIfActive()) {
                    return ws->isAutoPlaying();
                }
                return false;
            };
        }
        if (!hooks.isAutoPlayingAndFullAutoPlayAI) {
            hooks.isAutoPlayingAndFullAutoPlayAI = []() -> std::optional<bool> {
                if (auto* g = UncivGame::currentOrNull()) {
                    if (auto ws = g->worldScreen()) {
                        return ws->autoPlayHandle().isAutoPlayingAndFullAutoPlayAI();
                    }
                }
                return std::nullopt;
            };
        }
        logic::automation::unit::UnitAutomation::setRuntimeHooks(std::move(hooks));
    }

    // --- CityScreen::RuntimeHooks ---
    {
        auto hooks = cityscreen::CityScreen::getRuntimeHooks();
        if (!hooks.setWorldScreenMapCenter) {
            hooks.setWorldScreenMapCenter =
                [](WorldScreen& ws, const logic::map::HexCoord& coord, bool immediately) {
                    ws.mapHolder.setCenterPosition(coord, immediately);
                };
        }
        if (!hooks.selectWorldScreenBottomUnit) {
            hooks.selectWorldScreenBottomUnit = [](WorldScreen& ws) {
                ws.bottomUnitTable.selectUnit(std::nullopt);
            };
        }
        if (!hooks.openEmpireOverview) {
            hooks.openEmpireOverview = [](WorldScreen& ws,
                                          models::metadata::OverviewCategory category,
                                          const std::string& select) {
                ws.openEmpireOverview(
                    overviewscreen::EmpireOverviewCategoriesUtil::fromOverviewCategory(category),
                    select);
            };
        }
        cityscreen::CityScreen::setRuntimeHooks(std::move(hooks));
    }

    // --- DevConsolePopup::RuntimeHooks ---
    {
        auto hooks = devconsole::DevConsolePopup::getRuntimeHooks();
        if (!hooks.getStage) {
            hooks.getStage = [](WorldScreen& ws) -> gdx::Stage* {
                return ws.stage ? ws.stage.get() : nullptr;
            };
        }
        if (!hooks.getGameInfo) {
            hooks.getGameInfo = [](WorldScreen& ws) -> logic::GameInfo* {
                return ws.gameInfo.get();
            };
        }
        if (!hooks.getSettings) {
            hooks.getSettings = [](WorldScreen& ws) -> models::metadata::GameSettings* {
                return ws.game != nullptr ? &ws.game->settings : nullptr;
            };
        }
        if (!hooks.getSelectedCiv) {
            hooks.getSelectedCiv = [](WorldScreen& ws) { return ws.selectedCiv; };
        }
        if (!hooks.getViewingCiv) {
            hooks.getViewingCiv = [](WorldScreen& ws) { return ws.viewingCiv.get(); };
        }
        if (!hooks.getSelectedTilePosition) {
            hooks.getSelectedTilePosition =
                [](WorldScreen& ws) -> std::optional<logic::map::HexCoord> {
                if (const auto tile = ws.mapHolder.selectedTile(); tile.has_value()) {
                    return tile->position();
                }
                return std::nullopt;
            };
        }
        if (!hooks.getSelectedUnitId) {
            hooks.getSelectedUnitId = [](WorldScreen& ws) -> std::optional<int> {
                if (const auto unit = ws.bottomUnitTable.getSelectedUnit(); unit.has_value()) {
                    return unit->id();
                }
                return std::nullopt;
            };
        }
        if (!hooks.setShouldUpdate) {
            hooks.setShouldUpdate = [](WorldScreen& ws, bool value) { ws.shouldUpdate = value; };
        }
        if (!hooks.setOneTimeNotification) {
            hooks.setOneTimeNotification =
                [](WorldScreen& ws, const logic::civilization::Notification& notification) {
                    ws.notificationsScroll.setOneTimeNotification(notification);
                };
        }
        if (!hooks.removeWorldScreens) {
            hooks.removeWorldScreens = [](UncivGame& g) { g.removeScreensOfType<WorldScreen>(); };
        }
        devconsole::DevConsolePopup::setRuntimeHooks(std::move(hooks));
    }

    // --- EspionageScreen::RuntimeHooks ---
    {
        auto hooks = espionage::EspionageScreen::getRuntimeHooks();
        if (!hooks.canChangeState) {
            hooks.canChangeState = [](const WorldScreen& ws) { return ws.canChangeState(); };
        }
        if (!hooks.getWorldScreenGame) {
            hooks.getWorldScreenGame = [](WorldScreen& ws) { return ws.game; };
        }
        if (!hooks.setMapCenterPosition) {
            hooks.setMapCenterPosition =
                [](WorldScreen& ws, const logic::map::HexCoord& centerPosition) {
                    ws.mapHolder.setCenterPosition(centerPosition);
                };
        }
        if (!hooks.selectSpy) {
            hooks.selectSpy = [](WorldScreen& ws, models::Spy& spy) {
                if (ws.selectedGameView) {
                    ws.bottomUnitTable.selectSpy(ws.selectedGameView->getSpyView(spy));
                }
            };
        }
        if (!hooks.setShouldUpdate) {
            hooks.setShouldUpdate = [](WorldScreen& ws, bool value) { ws.shouldUpdate = value; };
        }
        if (!hooks.getWorldScreenSelectedCiv) {
            hooks.getWorldScreenSelectedCiv = [](WorldScreen& ws) { return ws.selectedCiv; };
        }
        espionage::EspionageScreen::setRuntimeHooks(std::move(hooks));
    }

    // --- VictoryScreen::RuntimeHooks ---
    {
        auto hooks = victoryscreen::VictoryScreen::getRuntimeHooks();
        if (!hooks.getWorldScreenGameInfo) {
            hooks.getWorldScreenGameInfo = [](const WorldScreen& ws) { return ws.gameInfo; };
        }
        if (!hooks.getWorldScreenSelectedCiv) {
            hooks.getWorldScreenSelectedCiv = [](const WorldScreen& ws) { return ws.selectedCiv; };
        }
        if (!hooks.getWorldScreenViewingCiv) {
            hooks.getWorldScreenViewingCiv =
                [](const WorldScreen& ws) -> logic::civilization::Civilization* {
                if (ws.selectedGameView) {
                    return &ws.selectedGameView->civView.getCiv();
                }
                return ws.viewingCiv.get();
            };
        }
        if (!hooks.stopAutoPlay) {
            hooks.stopAutoPlay = [](WorldScreen& ws) { ws.autoPlayHandle().stopAutoPlay(); };
        }
        if (!hooks.getWorldScreenStageWidth) {
            hooks.getWorldScreenStageWidth = [](const WorldScreen& ws) {
                return ws.stage ? ws.stage->getWidth() : 1280.0f;
            };
        }
        if (!hooks.getWorldScreenStageHeight) {
            hooks.getWorldScreenStageHeight = [](const WorldScreen& ws) {
                return ws.stage ? ws.stage->getHeight() : 720.0f;
            };
        }
        if (!hooks.getWorldScreenIsPortrait) {
            hooks.getWorldScreenIsPortrait = [](const WorldScreen& ws) {
                return ws.isPortrait();
            };
        }
        victoryscreen::VictoryScreen::setRuntimeHooks(std::move(hooks));
    }

    // --- QuickSave::RuntimeHooks ---
    {
        auto hooks = savescreens::QuickSave::getRuntimeHooks();
        if (!hooks.stopAutoPlay) {
            hooks.stopAutoPlay = [](WorldScreen& ws) { ws.autoPlayHandle().stopAutoPlay(); };
        }
        if (!hooks.showWorldScreenToast) {
            hooks.showWorldScreenToast = [](const std::string& message, WorldScreen& ws) {
                auto toast = popups::ToastPopup::create(message, ws);
                return savescreens::QuickSave::PopupHandle{
                    [toast]() {
                        if (toast) {
                            toast->close();
                        }
                    }};
            };
        }
        savescreens::QuickSave::setRuntimeHooks(std::move(hooks));
    }

    // --- EmpireOverviewScreen::RuntimeHooks ---
    {
        auto hooks = overviewscreen::EmpireOverviewScreen::getRuntimeHooks();
        if (!hooks.setNotificationsScrollOneTimeNotification) {
            hooks.setNotificationsScrollOneTimeNotification =
                [](const logic::civilization::Notification& notification) {
                    if (auto* g = UncivGame::currentOrNull()) {
                        if (auto ws = g->worldScreen()) {
                            ws->notificationsScroll.setOneTimeNotification(notification);
                        }
                    }
                };
        }
        overviewscreen::EmpireOverviewScreen::setRuntimeHooks(std::move(hooks));
    }

    // --- ChatStore::RuntimeHooks ---
    {
        auto hooks = logic::multiplayer::chat::ChatStore::getRuntimeHooks();
        if (!hooks.getWorldScreenGameId) {
            hooks.getWorldScreenGameId = []() -> std::optional<std::string> {
                if (auto* g = UncivGame::currentOrNull()) {
                    if (auto ws = g->worldScreen(); ws && ws->gameInfo) {
                        return ws->gameInfo->gameId;
                    }
                }
                return std::nullopt;
            };
        }
        if (!hooks.getWorldScreenCurrentPlayer) {
            hooks.getWorldScreenCurrentPlayer = []() -> std::optional<std::string> {
                if (auto* g = UncivGame::currentOrNull()) {
                    if (auto ws = g->worldScreen(); ws && ws->gameInfo) {
                        return ws->gameInfo->currentPlayer;
                    }
                }
                return std::nullopt;
            };
        }
        if (!hooks.triggerWorldScreenChatIndication) {
            hooks.triggerWorldScreenChatIndication = []() {
                if (auto* g = UncivGame::currentOrNull()) {
                    if (auto ws = g->worldScreen()) {
                        ws->chatButton.triggerChatIndication();
                    }
                }
            };
        }
        logic::multiplayer::chat::ChatStore::setRuntimeHooks(std::move(hooks));
    }

    // --- MultiplayerServer::RuntimeHooks ---
    {
        auto hooks = logic::multiplayer::storage::MultiplayerServer::getRuntimeHooks();
        if (!hooks.refreshChatButtonVisibility) {
            hooks.refreshChatButtonVisibility = []() {
                if (auto* g = UncivGame::currentOrNull()) {
                    if (auto ws = g->worldScreen()) {
                        ws->chatButton.refreshVisibility();
                    }
                }
            };
        }
        logic::multiplayer::storage::MultiplayerServer::setRuntimeHooks(std::move(hooks));
    }

    // --- NewGameScreen::RuntimeHooks ---
    {
        auto hooks = newgamescreen::NewGameScreen::getRuntimeHooks();
        if (!hooks.worldScreenAutoSave) {
            hooks.worldScreenAutoSave = [](WorldScreen& ws) { ws.autoSave(); };
        }
        if (!hooks.showWorldScreenToast) {
            hooks.showWorldScreenToast = [](const std::string& message,
                                            const std::shared_ptr<WorldScreen>& ws,
                                            std::int64_t timeMs) {
                if (ws) {
                    popups::ToastPopup::create(message, *ws, timeMs);
                }
            };
        }
        newgamescreen::NewGameScreen::setRuntimeHooks(std::move(hooks));
    }

    // --- MainMenuScreen::RuntimeHooks ---
    {
        auto hooks = mainmenuscreen::MainMenuScreen::getRuntimeHooks();
        if (!hooks.removeWorldScreens) {
            hooks.removeWorldScreens = [](UncivGame& g) { g.removeScreensOfType<WorldScreen>(); };
        }
        mainmenuscreen::MainMenuScreen::setRuntimeHooks(std::move(hooks));
    }
}

// ============================================================================
// Top-level startNewScreenJob helper
// ============================================================================

void startNewScreenJob(std::shared_ptr<logic::GameInfo> gameInfo,
                       std::shared_ptr<unit::AutoPlay> autoPlay,
                       bool autosaveDisabled) {
    utils::Concurrency::run(
        [gameInfo = std::move(gameInfo), autoPlay = std::move(autoPlay), autosaveDisabled]() {
            if (!UncivGame::isCurrentInitialized() || !gameInfo) {
                return;
            }

            std::shared_ptr<WorldScreen> newWorldScreen;
            try {
                newWorldScreen = UncivGame::current().loadGame(gameInfo, autoPlay);
            } catch (const logic::UncivShowableException& notAPlayer) {
                const auto [message, isUserError] =
                    savescreens::LoadGameScreen::getLoadExceptionMessage(notAPlayer);
                (void)isUserError;
                utils::withGLContext([message]() {
                    UncivGame::current().goToMainMenu(
                        [message](const std::shared_ptr<mainmenuscreen::MainMenuScreen>& mainMenu) {
                            if (mainMenu) {
                                popups::ToastPopup::create(message, *mainMenu);
                            }
                        });
                });
                return;
            } catch (const std::bad_alloc&) {
                utils::withGLContext([]() {
                    UncivGame::current().goToMainMenu(
                        [](const std::shared_ptr<mainmenuscreen::MainMenuScreen>& mainMenu) {
                            if (mainMenu) {
                                popups::ToastPopup::create(
                                    "Not enough memory on phone to load game!", *mainMenu);
                            }
                        });
                });
                return;
            }

            const int turnsBetweenAutosaves =
                UncivGame::current().settings.turnsBetweenAutosaves;
            const bool shouldAutoSave =
                !autosaveDisabled && turnsBetweenAutosaves > 0 &&
                (gameInfo->turns % turnsBetweenAutosaves == 0);
            if (shouldAutoSave && newWorldScreen) {
                newWorldScreen->autoSave();
            }
        });
}

} // namespace unciv::ui::screens::worldscreen
