#include "unciv/ui/screens/worldscreen/worldmap/WorldMapHolder.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Math.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/ExploredRegion.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ActivationListener.hpp"
#include "unciv/ui/components/input/ClickableCircle.hpp"
#include "unciv/ui/components/input/KeyboardPanningListener.hpp"
#include "unciv/ui/components/tilegroups/citybutton/CityButton.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerCityButton.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerMisc.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerOverlay.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerUnitSprite.hpp"
#include "unciv/ui/components/widgets/UnitIconGroup.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/basescreen/UncivStage.hpp"
#include "unciv/ui/screens/espionage/EspionageScreen.hpp"
#include "unciv/ui/screens/worldscreen/worldmap/OverlayButtonData.hpp"
#include "unciv/view/AttackableTileView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/ForeignMapUnitView.hpp"
#include "unciv/view/TileMapView.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <exception>
#include <mutex>
#include <string_view>
#include <utility>

namespace unciv::ui::screens::worldscreen::worldmap {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mutex;
    return mutex;
}

WorldMapHolder::RuntimeHooks& hooksStorage() {
    static WorldMapHolder::RuntimeHooks hooks;
    return hooks;
}

/** Smoothly translates its actor by `(deltaX, deltaY)` over `duration` using an Interpolation. */
class InterpolatedMoveByAction final : public components::widgets::ZoomableScrollPane::TemporalAction {
public:
    InterpolatedMoveByAction(float deltaX,
                             float deltaY,
                             float durationSeconds,
                             gdx::Interpolation interp)
        : TemporalAction(durationSeconds, std::move(interp)),
          amountX_(deltaX),
          amountY_(deltaY) {}

protected:
    void begin() override { lastPercent_ = 0.0f; }

    void update(float percent) override {
        if (actor_ == nullptr) {
            return;
        }
        const float step = percent - lastPercent_;
        lastPercent_ = percent;
        actor_->moveBy(amountX_ * step, amountY_ * step);
    }

private:
    float amountX_ = 0.0f;
    float amountY_ = 0.0f;
    float lastPercent_ = 0.0f;
};

/** Smoothly interpolates its actor's alpha to `endAlpha` over `duration` using an Interpolation. */
class InterpolatedAlphaAction final : public components::widgets::ZoomableScrollPane::TemporalAction {
public:
    InterpolatedAlphaAction(float endAlpha,
                            float durationSeconds,
                            gdx::Interpolation interp)
        : TemporalAction(durationSeconds, std::move(interp)),
          endAlpha_(endAlpha) {}

protected:
    void begin() override {
        if (actor_ != nullptr) {
            startAlpha_ = actor_->getColor().a;
        }
    }

    void update(float percent) override {
        if (actor_ != nullptr) {
            actor_->getColor().a = startAlpha_ + (endAlpha_ - startAlpha_) * percent;
        }
    }

private:
    float startAlpha_ = 0.0f;
    float endAlpha_ = 1.0f;
};

} // namespace

void WorldMapHolder::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksStorage() = std::move(hooks);
}

WorldMapHolder::RuntimeHooks WorldMapHolder::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksStorage();
}

void WorldMapHolder::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksStorage() = RuntimeHooks{};
}

void WorldMapHolder::registerRuntimeHooks() {
    basescreen::BaseScreen::registerRuntimeHooks();

    auto notifHooks = logic::civilization::NotificationAction::getRuntimeHooks();
    if (!notifHooks.setCenterPosition) {
        notifHooks.setCenterPosition = [](WorldScreen& worldScreenRef,
                                          const logic::map::HexCoord& location,
                                          bool selectUnitFlag) {
            auto guiHooks = GUI::getRuntimeHooks();
            if (!guiHooks.getWorldScreenMapHolder) {
                return;
            }
            if (auto* mapHolder = guiHooks.getWorldScreenMapHolder(worldScreenRef)) {
                mapHolder->setCenterPosition(location, false, selectUnitFlag);
            }
        };
    }
    if (!notifHooks.setCenterPositionForceSelectUnit) {
        notifHooks.setCenterPositionForceSelectUnit =
            [](WorldScreen& worldScreenRef,
               const logic::map::HexCoord& unitLocation,
               logic::map::mapunit::MapUnit& forceSelectUnit) {
                auto guiHooks = GUI::getRuntimeHooks();
                if (!guiHooks.getWorldScreenMapHolder) {
                    return;
                }
                auto* mapHolder = guiHooks.getWorldScreenMapHolder(worldScreenRef);
                if (mapHolder == nullptr) {
                    return;
                }
                std::optional<view::MapUnitView> unitView;
                if (auto* gameView = mapHolder->getSelectedGameView()) {
                    unitView = gameView->getForeignMapUnitView(forceSelectUnit).tryGetMapUnitView();
                }
                mapHolder->setCenterPosition(unitLocation, false, true, unitView);
            };
    }
    logic::civilization::NotificationAction::setRuntimeHooks(std::move(notifHooks));

    auto espHooks = espionage::EspionageScreen::getRuntimeHooks();
    if (!espHooks.setMapCenterPosition) {
        espHooks.setMapCenterPosition = [](WorldScreen& worldScreenRef,
                                           const logic::map::HexCoord& centerPosition) {
            auto guiHooks = GUI::getRuntimeHooks();
            if (!guiHooks.getWorldScreenMapHolder) {
                return;
            }
            if (auto* mapHolder = guiHooks.getWorldScreenMapHolder(worldScreenRef)) {
                mapHolder->setCenterPosition(centerPosition);
            }
        };
        espionage::EspionageScreen::setRuntimeHooks(std::move(espHooks));
    }
}

WorldMapHolder::WorldMapHolder(WorldScreen& worldScreenRef, logic::map::TileMap& tileMapRef)
    : ZoomableScrollPane(20.0f, 20.0f), worldScreen(worldScreenRef), tileMap(tileMapRef) {
    if (gdx::Gdx::isInitialized() && gdx::Gdx::app().getType() == gdx::ApplicationType::Desktop) {
        setFlingTime(0.0f);
    }
    continuousScrollingX = tileMap.mapParameters.worldWrap;
    setupZoomPanListeners();
}

void WorldMapHolder::setupZoomPanListeners() {
    onPanStartListener = [this]() {
        isPanning_ = true;
        updateActHitState();
    };
    onPanStopListener = [this]() {
        isPanning_ = false;
        updateActHitState();
    };
    onZoomStartListener = [this]() { updateActHitState(); };
    onZoomStopListener = [this]() { updateActHitState(); };
}

void WorldMapHolder::updateActHitState() {
    const bool isEnabled = !isZooming() && !isPanning_;
    if (auto* uncivStage = dynamic_cast<basescreen::UncivStage*>(getStage())) {
        uncivStage->performPointerEnterExitEvents = isEnabled;
    }
    if (tileGroupMap_) {
        tileGroupMap_->shouldAct = isEnabled;
        tileGroupMap_->shouldHit = isEnabled;
    }
}

void WorldMapHolder::addTiles() {
    logic::GameInfo* gameInfo = getWorldScreenGameInfo();
    UncivGame* game = getWorldScreenGame();
    view::GameView* gameView = getSelectedGameView();

    if (gameInfo != nullptr && game != nullptr) {
        currentTileSetStrings = std::make_shared<components::tilegroups::TileSetStrings>(
            gameInfo->ruleset, game->settings);
    } else if (UncivGame::isCurrentInitialized() && gameInfo != nullptr) {
        currentTileSetStrings = std::make_shared<components::tilegroups::TileSetStrings>(
            gameInfo->ruleset, UncivGame::current().settings);
    } else {
        currentTileSetStrings = std::make_shared<components::tilegroups::TileSetStrings>();
    }

    std::vector<std::shared_ptr<components::tilegroups::WorldTileGroup>> tileGroupsNew;
    tileGroupsNew.reserve(tileMap.values().size());
    if (gameView != nullptr) {
        view::TileMapView& tileMapView = gameView->tileMapView;
        for (const auto& tilePtr : tileMap.values()) {
            if (!tilePtr) {
                continue;
            }
            view::TileView& tv = tileMapView.getTile(*tilePtr);
            tileGroupsNew.push_back(std::make_shared<components::tilegroups::WorldTileGroup>(
                &tv, currentTileSetStrings));
        }
    }

    tileGroupMap_ = std::make_shared<
        components::tilegroups::TileGroupMap<components::tilegroups::WorldTileGroup>>(
        static_cast<ZoomableScrollPane*>(this), tileGroupsNew, continuousScrollingX);

    tileGroups.clear();
    for (const auto& tileGroup : tileGroupsNew) {
        if (tileGroup && tileGroup->tileView() != nullptr) {
            tileGroups.emplace(*tileGroup->tileView(), tileGroup);
        }
    }

    addClickListener();

    setActor(tileGroupMap_);
    if (gdx::Stage* wsStage = getWorldScreenStage()) {
        setSize(wsStage->getWidth(), wsStage->getHeight());
    }
    // Fit the scroll pane to the contents - otherwise, setScroll won't work!
    layout();
}

void WorldMapHolder::addClickListener() {
    if (!tileGroupMap_) {
        return;
    }

    // ActivationListener-like listener so we create only one listener for the entire
    // WorldMapHolder instead of one per tile.
    class WorldMapGestureListener final : public components::input::UncivActorGestureListener {
    public:
        explicit WorldMapGestureListener(WorldMapHolder& holder) : holder_(holder) {}

        void tap(gdx::InputEvent* event, float x, float y, int count, int button) override {
            (void)event;
            (void)count;
            if (!holder_.tileGroupMap_) {
                return;
            }
            gdx::Actor* child = holder_.tileGroupMap_->hit(x, y, true);
            if (child == nullptr) {
                return;
            }

            // The hit actor is a descendant of the city button (e.g. a label inside CityTable),
            // not the button itself. The city button can be below the tilegroup since it moves
            // down when first clicked.
            auto* cityButton =
                components::extensions::firstAscendant<components::tilegroups::citybutton::CityButton>(
                    *child);
            if (cityButton == nullptr) {
                cityButton =
                    dynamic_cast<components::tilegroups::citybutton::CityButton*>(child);
            }
            if (cityButton != nullptr) {
                holder_.onTileClicked(cityButton->foreignCityView.getCenterTile());
                return;
            }

            if (auto* worldTileGroup =
                    dynamic_cast<components::tilegroups::WorldTileGroup*>(child)) {
                if (worldTileGroup->tileView() == nullptr) {
                    return;
                }
                const view::TileView clickedTile = *worldTileGroup->tileView();

                utils::Concurrency::runOnGLThread(std::string_view("Sound"), []() {
                    audio::SoundPlayer::play(models::UncivSound::Click);
                });

                if (button == 0) {
                    // Regular click
                    holder_.onTileClicked(clickedTile);
                } else if (button == 1) {
                    // Right button click = move unit to tile
                    if (!UncivGame::isCurrentInitialized() ||
                        !UncivGame::current().settings.longTapMove) {
                        return;
                    }
                    auto unit = holder_.getSelectedUnit();
                    if (!unit.has_value()) {
                        return;
                    }
                    holder_.onTileRightClicked(*unit, clickedTile);
                }
            }
        }

        bool longPress(gdx::Actor* actor, float x, float y) override {
            if (actor == nullptr) {
                return false;
            }
            // See #10050 - when a tap discards its actor or ascendants, Gdx can't cancel the longpress timer
            if (actor->getStage() == nullptr) {
                return false;
            }

            if (!UncivGame::isCurrentInitialized() ||
                !UncivGame::current().settings.longTapMove) {
                return false;
            }
            auto unit = holder_.getSelectedUnit();
            if (!unit.has_value()) {
                return false;
            }
            if (!gdx::Gdx::isInitialized() ||
                gdx::Gdx::app().getType() != gdx::ApplicationType::Android) {
                return false;
            }
            if (!holder_.tileGroupMap_) {
                return false;
            }

            gdx::Actor* child = holder_.tileGroupMap_->hit(x, y, true);
            auto* worldTileGroup = dynamic_cast<components::tilegroups::WorldTileGroup*>(child);
            if (worldTileGroup == nullptr || worldTileGroup->tileView() == nullptr) {
                return false;
            }

            const view::TileView targetTile = *worldTileGroup->tileView();
            const view::MapUnitView unitVal = *unit;
            WorldMapHolder* holderPtr = &holder_;
            utils::Concurrency::run(
                std::string_view("WorldScreenClick"), [holderPtr, unitVal, targetTile]() {
                    holderPtr->onTileRightClicked(unitVal, targetTile);
                });
            return true;
        }

    private:
        WorldMapHolder& holder_;
    };

    tileGroupMap_->addListener(std::make_shared<WorldMapGestureListener>(*this));
}

void WorldMapHolder::onTileClicked(const view::TileView& tileView) {
    removeUnitActionOverlay();
    selectedTile = tileView;
    unitMovementPaths.clear();
    unitConnectRoadPaths.clear();

    const std::vector<view::MapUnitView> previousSelectedUnitViews = getSelectedUnits();
    const std::optional<view::ForeignCityView> previousSelectedCity = getSelectedCity();
    const bool previousSelectedUnitIsSwapping = isSelectedUnitSwapping();
    const bool previousSelectedUnitIsConnectingRoad = isSelectedUnitConnectingRoad();
    const std::optional<view::SpyView> selectedSpy = getSelectedSpy();
    const bool movingSpyOnMap = selectedSpy.has_value();

    if (!movingSpyOnMap) {
        unitTableTileSelected(tileView);
    }
    const std::optional<view::MapUnitView> newSelectedUnit = getSelectedUnit();

    if (previousSelectedCity.has_value() && tileView != previousSelectedCity->getCenterTile() &&
        !movingSpyOnMap) {
        const auto it = tileGroups.find(previousSelectedCity->getCenterTile());
        if (it != tileGroups.end() && it->second && it->second->layerCityButton) {
            it->second->layerCityButton->moveUp();
        }
    }

    if (!previousSelectedUnitViews.empty()) {
        const bool isTileDifferent = std::any_of(
            previousSelectedUnitViews.begin(),
            previousSelectedUnitViews.end(),
            [&tileView](const view::MapUnitView& unit) {
                const auto unitTile = unit.getTile();
                return !unitTile || *unitTile != tileView;
            });
        const bool isPlayerTurn = isWorldScreenPlayersTurn();
        const bool existsUnitNotPreparingAirSweep = std::any_of(
            previousSelectedUnitViews.begin(),
            previousSelectedUnitViews.end(),
            [](const view::MapUnitView& unit) { return !unit.isPreparingAirSweep(); });

        bool canPerformActionsOnTile = false;
        if (previousSelectedUnitIsSwapping) {
            canPerformActionsOnTile = previousSelectedUnitViews.front().canSwapTo(tileView);
        } else if (previousSelectedUnitIsConnectingRoad) {
            canPerformActionsOnTile = true;
        } else {
            canPerformActionsOnTile = std::any_of(
                previousSelectedUnitViews.begin(),
                previousSelectedUnitViews.end(),
                [&tileView](const view::MapUnitView& unit) {
                    return unit.canMoveTo(tileView) ||
                           (unit.isUnknownTileWeShouldAssumeToBePassable(tileView) &&
                            !unit.isAirUnit());
                });
        }

        if (isTileDifferent && isPlayerTurn && canPerformActionsOnTile &&
            existsUnitNotPreparingAirSweep) {
            if (previousSelectedUnitIsSwapping) {
                addTileOverlaysWithUnitSwapping(previousSelectedUnitViews.front(), tileView);
            } else if (previousSelectedUnitIsConnectingRoad) {
                addTileOverlaysWithUnitRoadConnecting(previousSelectedUnitViews.front(), tileView);
            } else {
                // Long-running pathfinding task
                addTileOverlaysWithUnitMovement(previousSelectedUnitViews, tileView);
            }
        } else {
            // Regular "switch unit view to another unit", no special actions
            addTileOverlays(tileView);
        }
    } else if (movingSpyOnMap) {
        addMovingSpyOverlay(*selectedSpy, tileView);
    } else {
        // No unit movement, but display the units in the tile etc.
        addTileOverlays(tileView);
    }

    if (!newSelectedUnit.has_value() || newSelectedUnit->isCivilian()) {
        const auto unitsInTile = tileView.getVisibleUnits();
        if (previousSelectedCity.has_value() && previousSelectedCity->canBombard() &&
            !unitsInTile.empty()) {
            const auto explored2 = tileView.getExploredTilesInDistance(2);
            const view::TileView cityCenterTile = previousSelectedCity->getCenterTile();
            const bool withinRange =
                std::find(explored2.begin(), explored2.end(), cityCenterTile) != explored2.end();
            view::GameView* gameView = getSelectedGameView();
            if (withinRange && gameView != nullptr &&
                unitsInTile.front().civ().isAtWarWith(gameView->civView)) {
                // Try to select the closest city to bombard this enemy unit
                unitTableCitySelected(*previousSelectedCity);
            }
        }
    }
    setWorldScreenShouldUpdate(true);
}

void WorldMapHolder::onTileRightClicked(view::MapUnitView unitView,
                                        const view::TileView& tileView) {
    const auto unitTile = unitView.getTile();
    if (unitTile && *unitTile == tileView) {
        return;
    }
    removeUnitActionOverlay();
    selectedTile = tileView;
    unitMovementPaths.clear();
    unitConnectRoadPaths.clear();
    if (!canWorldScreenChangeState()) {
        return;
    }

    // Concurrency might open up a race condition window - if worldScreen.shouldUpdate is on too
    // early, concurrent code might call worldScreen.render() and consume our request prematurely,
    // leaving a stale BattleTable visible after battle resolution here.
    bool localShouldUpdate = getWorldScreenShouldUpdate();
    setWorldScreenShouldUpdate(false);

    if (isSelectedUnitSwapping()) {
        // Right-click Swap
        if (unitView.canSwapTo(tileView)) {
            swapMoveUnitToTargetTile(unitView, tileView);
            localShouldUpdate = true;
        }
        // If we are in unit-swapping mode and didn't find a swap partner, do not move or attack.
    } else {
        // Also computes tileToAttackFrom
        std::shared_ptr<view::AttackableTileView> attackableTile;
        for (const auto& candidate : unitView.getAttackableEnemies()) {
            if (candidate && candidate->getTileToAttack() == tileView) {
                attackableTile = candidate;
                break;
            }
        }

        // As in Civ V, a ranged unit captures a lone enemy civilian by moving onto it;
        // one on the other domain (a land unit and a civilian at sea) can only be attacked.
        const std::shared_ptr<view::CombatantView> defender =
            attackableTile ? attackableTile->getCombatant() : nullptr;
        const auto* unitDefender = dynamic_cast<const view::MapUnitCombatantView*>(defender.get());
        const bool capturesByMoving =
            unitDefender != nullptr && unitDefender->getUnitView().isCivilian() &&
            unitView.getBaseUnit().isRanged() &&
            (tileView.isLand() == unitView.getBaseUnit().isLandUnit()) &&
            unitView.canReachInCurrentTurn(tileView);

        if (capturesByMoving) {
            // Right-click Move to capture
            moveUnitToTargetTile({unitView}, tileView);
            localShouldUpdate = true;
        } else if (unitView.canAttack() && attackableTile != nullptr) {
            // Right-click Attack
            auto attackerCombatant = unitView.asCombatant();
            if (!unitView.tryMovePreparingAttack(*attackableTile)) {
                return;
            }
            if (!audio::SoundPlayer::play(models::UncivSound(attackerCombatant->getCombatantName()))) {
                audio::SoundPlayer::play(attackerCombatant->getAttackSound());
            }
            const auto damage = unitView.attackOrNuke(*attackableTile);
            const int damageToDefender = damage.attackerDealt;
            const int damageToAttacker = damage.defenderDealt;
            const auto defenderCombatant = attackableTile->getCombatant();
            if (defenderCombatant) {
                battleAnimationDeferred(
                    attackerCombatant, damageToAttacker, defenderCombatant, damageToDefender);
            }
            localShouldUpdate = true;
        } else if (unitView.canReach(tileView)) {
            // Right-click Move
            moveUnitToTargetTile({unitView}, tileView);
            localShouldUpdate = true;
        }
    }

    setWorldScreenShouldUpdate(localShouldUpdate);
}

void WorldMapHolder::markUnitMoveTutorialComplete(const view::MapUnitView& unitView) {
    if (!UncivGame::isCurrentInitialized()) {
        return;
    }
    const std::string key = unitView.isAirUnit() ? "Move an air unit" : "Move unit";
    UncivGame::current().settings.addCompletedTutorialTask(key);
}

void WorldMapHolder::moveUnitToTargetTile(const std::vector<view::MapUnitView>& selectedUnits,
                                          const view::TileView& targetTileView) {
    // Unit moves execute sequentially one unit at a time so subsequent units recompute
    // paths after earlier units arrive at the destination.
    if (selectedUnits.empty()) {
        return;
    }

    const view::MapUnitView selectedUnitView = selectedUnits.front();
    markUnitMoveTutorialComplete(selectedUnitView);

    utils::Concurrency::run(
        std::string_view("TileToMoveTo"),
        [this, selectedUnits, selectedUnitView, targetTileView](utils::CoroutineScope& scope) {
            std::shared_ptr<view::TileView> tileToMoveToPtr;
            std::optional<std::vector<view::TileView>> pathToTileViews;
            try {
                tileToMoveToPtr = selectedUnitView.getTileToMoveToThisTurn(targetTileView);
                if (!tileToMoveToPtr) {
                    return;
                }
                if (!selectedUnitView.isAirUnit() && !selectedUnitView.isPreparingParadrop()) {
                    const auto rawPath = selectedUnitView.getPathToTile(*tileToMoveToPtr);
                    std::vector<view::TileView> pathVec;
                    pathVec.reserve(rawPath.size());
                    for (const auto& tp : rawPath) {
                        if (tp) {
                            pathVec.push_back(*tp);
                        }
                    }
                    pathToTileViews = std::move(pathVec);
                }
            } catch (const logic::map::mapunit::movement::UnitMovement::UnreachableDestinationException&) {
                // Normal e.g. when selecting an air unit and right-clicking an empty tile,
                // or telling a ship to move onto a coastal land tile.
                return;
            } catch (const std::exception& ex) {
                utils::Log::error("Exception in getTileToMoveToThisTurn", ex);
                return;
            }

            recordUndoCheckpoint();

            const view::TileView tileToMoveToView = *tileToMoveToPtr;
            utils::launchOnGLThread(
                scope,
                [this,
                 selectedUnits,
                 unitView = selectedUnitView,
                 targetTileView,
                 tileToMoveToView,
                 pathToTileViews]() mutable {
                    try {
                        const auto prevTilePtr = unitView.getTile();
                        if (!prevTilePtr) {
                            return;
                        }
                        const view::TileView previousTileView = *prevTilePtr;
                        unitView.tryMoveToTile(tileToMoveToView);

                        // If sending a unit to a tile it cannot get nearer to, treat as a no-op
                        const auto afterTilePtr = unitView.getTile();
                        if (afterTilePtr && previousTileView == *afterTilePtr) {
                            removeUnitActionOverlay();
                            return;
                        }

                        if (unitView.isExploring() || unitView.isMoving()) {
                            unitView.tryResetAction(); // remove explore on manual move
                        }
                        audio::SoundPlayer::play(models::UncivSound::Whoosh);
                        if (!afterTilePtr || *afterTilePtr != targetTileView) {
                            unitView.trySetMoveToAction(targetTileView);
                        }
                        if (unitView.hasMovement()) {
                            selectUnit(unitView, false);
                        }

                        setWorldScreenShouldUpdate(true);

                        if (pathToTileViews.has_value()) {
                            animateMovement(
                                previousTileView, unitView, tileToMoveToView, *pathToTileViews);
                            if (unitView.isEscorting()) {
                                if (auto otherEscort = unitView.getOtherEscortUnit();
                                    otherEscort.has_value()) {
                                    animateMovement(previousTileView,
                                                    *otherEscort,
                                                    tileToMoveToView,
                                                    *pathToTileViews);
                                }
                            }
                        }

                        if (selectedUnits.size() > 1) {
                            std::vector<view::MapUnitView> remaining(selectedUnits.begin() + 1,
                                                                     selectedUnits.end());
                            moveUnitToTargetTile(remaining, targetTileView);
                        } else {
                            removeUnitActionOverlay();
                        }

                        if (UncivGame::isCurrentInitialized() &&
                            UncivGame::current().settings.autoUnitCycle && !unitView.hasMovement()) {
                            switchToNextUnit();
                        }
                    } catch (const std::exception& ex) {
                        utils::Log::error("Exception in moveUnitToTargetTile", ex);
                    }
                });
        });
}

void WorldMapHolder::animateMovement(const view::TileView& previousTileView,
                                     const view::MapUnitView& selectedUnit,
                                     const view::TileView& targetTileView,
                                     const std::vector<view::TileView>& pathToTile) {
    const auto prevIt = tileGroups.find(previousTileView);
    if (prevIt == tileGroups.end() || !prevIt->second || !prevIt->second->layerUnitArt ||
        !tileGroupMap_) {
        return;
    }
    const auto& tileGroup = prevIt->second;

    // Steal the current sprites into a temporary group
    auto unitSpriteAndIcon = std::make_shared<gdx::Group>();
    unitSpriteAndIcon->setPosition(tileGroup->getX(), tileGroup->getY());

    const auto unitSpriteSlot = tileGroup->layerUnitArt->getSpriteSlot(selectedUnit);
    if (!unitSpriteSlot || !unitSpriteSlot->spriteGroup) {
        return;
    }

    // Copy children list before moving because addActor removes actors from previous parent
    const auto spriteChildren = unitSpriteSlot->spriteGroup->getChildren();
    for (const auto& spriteImage : spriteChildren) {
        if (spriteImage) {
            unitSpriteAndIcon->addActor(spriteImage);
        }
    }
    tileGroupMap_->addActor(unitSpriteAndIcon);

    std::vector<std::shared_ptr<gdx::Action>> sequenceActions;
    sequenceActions.reserve(pathToTile.size() + 3);

    sequenceActions.push_back(gdx::Actions::run([this, targetTileView, selectedUnit]() {
        // Hide the final tile sprite while animating so images do not overlap
        const auto targetIt = tileGroups.find(targetTileView);
        if (targetIt != tileGroups.end() && targetIt->second && targetIt->second->layerUnitArt) {
            if (auto targetSlot = targetIt->second->layerUnitArt->getSpriteSlot(selectedUnit);
                targetSlot && targetSlot->spriteGroup) {
                targetSlot->spriteGroup->setVisible(false);
            }
        }
    }));

    if (!pathToTile.empty()) {
        const float stepDuration = 0.5f / static_cast<float>(pathToTile.size());
        for (const auto& stepTileView : pathToTile) {
            const auto stepIt = tileGroups.find(stepTileView);
            if (stepIt != tileGroups.end() && stepIt->second) {
                sequenceActions.push_back(gdx::Actions::moveTo(
                    stepIt->second->getX(), stepIt->second->getY(), stepDuration));
            }
        }
    }

    sequenceActions.push_back(gdx::Actions::run([this, targetTileView, selectedUnit]() {
        // Re-enable the final tile sprite
        const auto targetIt = tileGroups.find(targetTileView);
        if (targetIt != tileGroups.end() && targetIt->second && targetIt->second->layerUnitArt) {
            if (auto targetSlot = targetIt->second->layerUnitArt->getSpriteSlot(selectedUnit);
                targetSlot && targetSlot->spriteGroup) {
                targetSlot->spriteGroup->setVisible(true);
            }
        }
        setWorldScreenShouldUpdate(true);
    }));

    sequenceActions.push_back(gdx::Actions::removeActor());

    unitSpriteAndIcon->addAction(gdx::Actions::sequence(std::move(sequenceActions)));
}

void WorldMapHolder::swapMoveUnitToTargetTile(view::MapUnitView selectedUnitView,
                                              const view::TileView& targetTileView) {
    markUnitMoveTutorialComplete(selectedUnitView);
    selectedUnitView.trySwapMoveToTile(targetTileView, true);

    if (selectedUnitView.isExploring() || selectedUnitView.isMoving()) {
        selectedUnitView.tryResetAction(); // remove explore on manual swap-move
    }

    // Play swap sound
    audio::SoundPlayer::play(models::UncivSound::Swap);

    if (selectedUnitView.hasMovement()) {
        selectUnit(selectedUnitView, false);
    }

    setWorldScreenShouldUpdate(true);
    removeUnitActionOverlay();
}

void WorldMapHolder::addTileOverlaysWithUnitMovement(
    const std::vector<view::MapUnitView>& selectedUnits,
    const view::TileView& tileView) {
    utils::Concurrency::run(
        std::string_view("TurnsToGetThere"),
        [this, selectedUnits, tileView](utils::CoroutineScope& scope) {
            // Keep all UI editing on the GL thread; only pathfinding runs on the worker thread.
            std::unordered_map<view::MapUnitView, int> unitToTurnsToTile;
            std::unordered_map<view::MapUnitView, std::vector<view::TileView>> computedPaths;

            for (const auto& unitView : selectedUnits) {
                std::vector<view::TileView> shortestPath;
                int turnsToGetThere = 0;
                if (unitView.isAirUnit()) {
                    turnsToGetThere = unitView.canReach(tileView) ? 1 : 0;
                } else if (unitView.isPreparingParadrop()) {
                    turnsToGetThere = unitView.canReach(tileView) ? 1 : 0;
                } else {
                    const auto rawPath = unitView.getShortestPath(tileView);
                    shortestPath.reserve(rawPath.size());
                    for (const auto& tp : rawPath) {
                        if (tp) {
                            shortestPath.push_back(*tp);
                        }
                    }
                    turnsToGetThere = static_cast<int>(shortestPath.size());
                }
                computedPaths[unitView] = std::move(shortestPath);
                unitToTurnsToTile[unitView] = turnsToGetThere;
            }

            utils::launchOnGLThread(
                scope,
                [this,
                 tileView,
                 unitToTurnsToTile = std::move(unitToTurnsToTile),
                 computedPaths = std::move(computedPaths)]() mutable {
                    for (auto& [unit, path] : computedPaths) {
                        unitMovementPaths[unit] = std::move(path);
                    }

                    std::unordered_map<view::MapUnitView, int> unitsWhoCanMoveThere;
                    for (const auto& [unit, turns] : unitToTurnsToTile) {
                        if (turns != 0) {
                            unitsWhoCanMoveThere.emplace(unit, turns);
                        }
                    }

                    if (unitsWhoCanMoveThere.empty()) {
                        // Give the regular tile overlays with no unit movement
                        addTileOverlays(tileView);
                        setWorldScreenShouldUpdate(true);
                        return;
                    }

                    auto it = unitsWhoCanMoveThere.begin();
                    int turnsToGetThere = it->second;
                    for (++it; it != unitsWhoCanMoveThere.end(); ++it) {
                        if (it->second > turnsToGetThere) {
                            turnsToGetThere = it->second;
                        }
                    }

                    if (UncivGame::isCurrentInitialized() &&
                        UncivGame::current().settings.singleTapMove && turnsToGetThere == 1) {
                        // Single turn instant move
                        const view::MapUnitView selectedUnitView =
                            unitsWhoCanMoveThere.begin()->first;
                        for (auto& [unitKey, turns] : unitsWhoCanMoveThere) {
                            (void)turns;
                            view::MapUnitView mutableUnit = unitKey;
                            mutableUnit.tryHeadTowards(tileView);
                        }
                        // Keep moved unit selected
                        selectUnit(selectedUnitView, false);
                    } else {
                        // Add "move to" button if there is a path to tile
                        auto moveHereButtonDto = std::make_shared<MoveHereOverlayButtonData>(
                            std::move(unitsWhoCanMoveThere), tileView);
                        addTileOverlays(tileView, moveHereButtonDto);
                    }
                    setWorldScreenShouldUpdate(true);
                });
        });
}

void WorldMapHolder::addTileOverlaysWithUnitSwapping(const view::MapUnitView& selectedUnitView,
                                                     const view::TileView& tileView) {
    if (!selectedUnitView.canSwapTo(tileView)) {
        // Give the regular tile overlays with no unit swapping
        addTileOverlays(tileView);
        setWorldScreenShouldUpdate(true);
        return;
    }
    if (UncivGame::isCurrentInitialized() && UncivGame::current().settings.singleTapMove) {
        swapMoveUnitToTargetTile(selectedUnitView, tileView);
    } else {
        // Add "swap with" button
        auto swapWithButtonDto =
            std::make_shared<SwapWithOverlayButtonData>(selectedUnitView, tileView);
        addTileOverlays(tileView, swapWithButtonDto);
    }
    setWorldScreenShouldUpdate(true);
}

void WorldMapHolder::addTileOverlaysWithUnitRoadConnecting(
    const view::MapUnitView& selectedUnitView,
    const view::TileView& tileView) {
    utils::Concurrency::run(
        std::string_view("ConnectRoad"),
        [this, selectedUnitView, tileView](utils::CoroutineScope& scope) {
            const bool validTile = tileView.isLand() && !tileView.isImpassible() &&
                                   selectedUnitView.civ().hasExplored(tileView);

            if (validTile) {
                const auto rawRoadPath = selectedUnitView.getRoadPath(tileView);
                std::optional<std::vector<view::TileView>> roadPath;
                if (rawRoadPath.has_value()) {
                    std::vector<view::TileView> converted;
                    converted.reserve(rawRoadPath->size());
                    for (const auto& tp : *rawRoadPath) {
                        if (tp) {
                            converted.push_back(*tp);
                        }
                    }
                    roadPath = std::move(converted);
                }

                utils::launchOnGLThread(
                    scope,
                    [this,
                     selectedUnitView,
                     tileView,
                     roadPath = std::move(roadPath)]() mutable {
                        if (!roadPath.has_value()) {
                            // Give the regular tile overlays with no road connection
                            addTileOverlays(tileView);
                            setWorldScreenShouldUpdate(true);
                            return;
                        }
                        unitConnectRoadPaths[selectedUnitView] = std::move(*roadPath);
                        auto connectRoadButtonDto =
                            std::make_shared<ConnectRoadOverlayButtonData>(
                                selectedUnitView, tileView);
                        addTileOverlays(tileView, connectRoadButtonDto);
                        setWorldScreenShouldUpdate(true);
                    });
            }
        });
}

void WorldMapHolder::addMovingSpyOverlay(const view::SpyView& spyView,
                                         const view::TileView& tileView) {
    const std::optional<view::ForeignCityView> cityView = tileView.owningCity();
    std::optional<view::ForeignCityView> targetCityView;
    if (tileView.isCityCenter() && cityView.has_value() && spyView.canMoveTo(*cityView)) {
        targetCityView = cityView;
    }
    addTileOverlays(tileView, std::make_shared<MoveSpyOverlayButtonData>(spyView, targetCityView));
    setWorldScreenShouldUpdate(true);
}

void WorldMapHolder::addTileOverlays(const view::TileView& tileView,
                                     const std::shared_ptr<OverlayButtonData>& buttonDto) {
    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(10.0f);

    if (buttonDto && canWorldScreenChangeState()) {
        table->add(buttonDto->createButton(*this));
    }

    std::vector<view::MapUnitView> visibleOwnedUnits;
    for (const auto& foreignUnit : tileView.getVisibleUnits()) {
        if (auto ownUnit = foreignUnit.tryGetMapUnitView(); ownUnit.has_value()) {
            visibleOwnedUnits.push_back(*ownUnit);
        }
    }

    const bool hasAirUnit = std::any_of(
        visibleOwnedUnits.begin(),
        visibleOwnedUnits.end(),
        [](const view::MapUnitView& unit) { return unit.isAirUnit(); });

    std::vector<view::MapUnitView> unitList;
    if (tileView.isCityCenter() || hasAirUnit) {
        unitList = visibleOwnedUnits;
    }

    gdx::Color circleGray = gdx::Color::GRAY.cpy();
    circleGray.a = 0.5f;

    for (const auto& unitView : unitList) {
        auto rawUnitIcon =
            std::make_shared<components::widgets::UnitIconGroup>(unitView.getUnit(), 48.0f, true);
        auto unitIconGroup =
            components::extensions::surroundWithCircle(rawUnitIcon, 68.0f, false, circleGray);
        if (!unitView.hasMovement()) {
            unitIconGroup->getColor().a = 0.66f;
        }
        auto clickableCircle = std::make_shared<components::input::ClickableCircle>(68.0f);
        components::input::onClickSuppressive(*clickableCircle, [this, unitView]() {
            const bool shiftPressed =
                gdx::Gdx::isInitialized() &&
                components::extensions::isShiftKeyPressed(gdx::Gdx::input());
            selectUnit(unitView, shiftPressed);
            setWorldScreenShouldUpdate(true);
            removeUnitActionOverlay();
        });
        unitIconGroup->addActor(clickableCircle);
        table->add(unitIconGroup);
    }

    const auto tgIt = tileGroups.find(tileView);
    if (tgIt != tileGroups.end() && tgIt->second) {
        addOverlayOnTileGroup(*tgIt->second, table);
    }

    if (UncivGame::isCurrentInitialized() &&
        UncivGame::current().settings.unitMovementButtonAnimation) {
        table->getColor().a = 0.0f;
        table->addAction(std::make_shared<InterpolatedMoveByAction>(
            0.0f, 48.0f, 0.15f, gdx::Interpolation::smooth));
        table->addAction(
            std::make_shared<InterpolatedAlphaAction>(1.0f, 0.15f, gdx::Interpolation::smooth));
    } else {
        table->moveBy(0.0f, 48.0f);
    }
}

void WorldMapHolder::addActorToTileGroupMap(std::shared_ptr<gdx::Actor> actor) {
    if (tileGroupMap_ && actor) {
        tileGroupMap_->addActor(std::move(actor));
    }
}

void WorldMapHolder::addOverlayOnTileGroup(const components::tilegroups::TileGroup& group,
                                           std::shared_ptr<gdx::Actor> actor) {
    if (!actor || !tileGroupMap_) {
        return;
    }
    components::extensions::center(*actor, group);
    actor->setX(actor->getX() + group.getX());
    actor->setY(actor->getY() + group.getY());
    // Add directly to TileGroupMap so toFront() places it above all layer groups
    tileGroupMap_->addActor(actor);
    actor->toFront();

    actor->setY(actor->getY() + actor->getHeight());
    actor->setOrigin(gdx::Align::bottom);
    unitActionOverlays.push_back(std::move(actor));
}

void WorldMapHolder::resetArrows() {
    for (auto& [tile, group] : tileGroups) {
        (void)tile;
        if (group && group->layerMisc) {
            group->layerMisc->resetArrows();
        }
    }
}

void WorldMapHolder::addArrow(const view::TileView& fromTileView,
                              view::TileView& toTileView,
                              const components::MapArrowType& arrowType) {
    const auto it = tileGroups.find(fromTileView);
    if (it != tileGroups.end() && it->second && it->second->layerMisc) {
        it->second->layerMisc->addArrow(toTileView, arrowType);
    }
}

void WorldMapHolder::addArrow(const view::TileView& fromTileView,
                              view::TileView& toTileView,
                              components::UnitMovementMemoryType arrowType) {
    const auto it = tileGroups.find(fromTileView);
    if (it != tileGroups.end() && it->second && it->second->layerMisc) {
        it->second->layerMisc->addArrow(toTileView, arrowType);
    }
}

void WorldMapHolder::addArrow(const view::TileView& fromTileView,
                              view::TileView& toTileView,
                              components::MiscArrowTypes arrowType) {
    const auto it = tileGroups.find(fromTileView);
    if (it != tileGroups.end() && it->second && it->second->layerMisc) {
        it->second->layerMisc->addArrow(toTileView, arrowType);
    }
}

void WorldMapHolder::addArrow(const view::TileView& fromTileView,
                              view::TileView& toTileView,
                              const components::MapArrowVariant& arrowType) {
    const auto it = tileGroups.find(fromTileView);
    if (it != tileGroups.end() && it->second && it->second->layerMisc) {
        it->second->layerMisc->addArrow(toTileView, arrowType);
    }
}

void WorldMapHolder::updateMovementOverlay(
    const view::GameView& gameView,
    const std::vector<view::MapUnitView>& targetVisibleUnits) {
    const view::TileMapView& tileMapView = gameView.tileMapView;
    const std::optional<view::MapUnitView> selectedUnit = getSelectedUnit();

    for (const auto& unitView : gameView.getUnitsWithVisibleMovementHistory()) {
        const auto& movementMemories = unitView.getMovementMemories();
        if (movementMemories.empty()) {
            continue;
        }
        // When selecting a unit, show only arrows of that unit
        if (selectedUnit.has_value() && *selectedUnit != unitView) {
            continue;
        }

        auto stepIter = movementMemories.begin();
        auto previous = *stepIter;
        for (++stepIter; stepIter != movementMemories.end(); ++stepIter) {
            const auto& next = *stepIter;
            view::TileView* fromTileView = tileMapView.getTile(previous.position);
            view::TileView* toTileView = tileMapView.getTile(next.position);
            if (fromTileView != nullptr && toTileView != nullptr) {
                addArrow(*fromTileView, *toTileView, next.type);
            }
            previous = next;
        }

        view::TileView* fromTileView = tileMapView.getTile(previous.position);
        const auto currentTilePtr = unitView.getTile();
        view::TileView* unitTileView =
            currentTilePtr ? tileMapView.getTile(currentTilePtr->position()) : nullptr;
        if (fromTileView != nullptr && unitTileView != nullptr) {
            addArrow(*fromTileView, *unitTileView, unitView.getMostRecentMoveType());
        }
    }

    for (const auto& unitView : targetVisibleUnits) {
        if (!unitView.isMoving()) {
            continue;
        }
        std::shared_ptr<view::TileView> toTileView = unitView.getMovementDestination();
        const auto unitTilePtr = unitView.getTile();
        if (!toTileView || !unitTilePtr) {
            continue;
        }
        view::TileView* fromTileView = tileMapView.getTile(unitTilePtr->position());
        if (fromTileView == nullptr) {
            continue;
        }
        addArrow(*fromTileView, *toTileView, components::MiscArrowTypes::UnitMoving);
    }

    for (const auto& [from, to] : gameView.getVisibleAttacks()) {
        if (selectedUnit.has_value()) {
            const auto selTilePtr = selectedUnit->getTile();
            if (selTilePtr && selTilePtr->position() != from && selTilePtr->position() != to) {
                continue;
            }
        }
        view::TileView* fromTileView = tileMapView.getTile(from);
        view::TileView* toTileView = tileMapView.getTile(to);
        if (fromTileView == nullptr || toTileView == nullptr) {
            continue;
        }
        addArrow(*fromTileView, *toTileView, components::MiscArrowTypes::UnitHasAttacked);
    }
}

bool WorldMapHolder::setCenterPosition(
    const logic::map::HexCoord& vector,
    bool immediately,
    bool selectUnitFlag,
    const std::optional<view::MapUnitView>& forceSelectUnit) {
    std::shared_ptr<components::tilegroups::WorldTileGroup> tileGroup;
    for (const auto& [tile, group] : tileGroups) {
        if (tile.position() == vector) {
            tileGroup = group;
            break;
        }
    }
    if (!tileGroup || tileGroup->tileView() == nullptr) {
        return false;
    }

    selectedTile = *tileGroup->tileView();
    if (selectUnitFlag || forceSelectUnit.has_value()) {
        unitTableTileSelected(*selectedTile, forceSelectUnit);
    }

    // The Y axis of scrollY is inverted - when at 0 we're at the top, not bottom - so invert it back.
    if (!scrollTo(tileGroup->getX() + tileGroup->getWidth() / 2.0f,
                  getMaxY() - (tileGroup->getY() + tileGroup->getWidth() / 2.0f),
                  immediately)) {
        return false;
    }

    // Remove previous blink action so we do not stack multiple blinks at once
    removeAction(blinkAction);
    auto seq = gdx::Actions::sequence({
        gdx::Actions::run([tileGroup]() {
            if (tileGroup->layerOverlay) {
                tileGroup->layerOverlay->hideHighlight();
            }
        }),
        gdx::Actions::delay(0.3f),
        gdx::Actions::run([tileGroup]() {
            if (tileGroup->layerOverlay) {
                tileGroup->layerOverlay->showHighlight();
            }
        }),
        gdx::Actions::delay(0.3f),
    });
    blinkAction = std::make_shared<components::input::RepeatAction>(std::move(seq), 3);
    // Attach to the map holder because the TileGroup itself does not run act()
    addAction(blinkAction);

    setWorldScreenShouldUpdate(true);
    return true;
}

void WorldMapHolder::zoom(float zoomScale) {
    ZoomableScrollPane::zoom(zoomScale);
    clampCityButtonSize();
}

void WorldMapHolder::clampCityButtonSize() {
    // Use scaleX instead of zoomScale itself because zoomScale may have been clamped
    if (getScaleX() <= 0.0f) {
        return;
    }
    const float clampedCityButtonZoom = 1.0f / getScaleX();
    if (clampedCityButtonZoom >= 1.0f) {
        for (auto& [tile, tileGroup] : tileGroups) {
            (void)tile;
            if (tileGroup && tileGroup->layerCityButton) {
                // Save rendering time at normal zoom
                tileGroup->layerCityButton->setButtonTransform(false);
            }
        }
    } else if (clampedCityButtonZoom >= minZoom) {
        for (auto& [tile, tileGroup] : tileGroups) {
            (void)tile;
            if (tileGroup && tileGroup->layerCityButton) {
                // ONLY set those groups that have active city buttons as transformable!
                if (tileGroup->layerCityButton->hasButton()) {
                    tileGroup->layerCityButton->setButtonTransform(true);
                }
                tileGroup->layerCityButton->setButtonScale(clampedCityButtonZoom);
            }
        }
    }
}

void WorldMapHolder::removeUnitActionOverlay() {
    for (const auto& overlay : unitActionOverlays) {
        if (overlay) {
            overlay->remove();
        }
    }
    unitActionOverlays.clear();
}

void WorldMapHolder::reloadMaxZoom() {
    const float maxWorldZoomOut =
        UncivGame::isCurrentInitialized() ? UncivGame::current().settings.maxWorldZoomOut : 2.0f;
    const int mapRadius = tileMap.mapParameters.mapSize.radius;

    // Limit max zoom out by the map width
    const bool enableZoomLimit =
        (mapRadius < 21 && maxWorldZoomOut < 3.0f) || (mapRadius > 20 && maxWorldZoomOut < 4.0f);

    if (enableZoomLimit && mapRadius > 0 && getMaxX() > 0.0f && maxWorldZoomOut > 0.0f) {
        // For world-wrap we limit minimal possible zoom to content width + some extra offset
        // to hide one column of tiles so the player doesn't see it teleporting from side to side.
        const float pad =
            continuousScrollingX ? (getWidth() / static_cast<float>(mapRadius) * 0.7f) : 0.0f;
        minZoom = (std::max)((getWidth() + pad) * getScaleX() / getMaxX(), 1.0f / maxWorldZoomOut);

        // If the window becomes too wide and minZoom > maxZoom, ensure zooming remains possible
        maxZoom = (std::max)(2.0f * minZoom, maxWorldZoomOut);
    } else {
        ZoomableScrollPane::reloadMaxZoom();
    }
}

float WorldMapHolder::restrictX(float deltaX) const {
    float result = getScrollX() - deltaX;
    view::GameView* gameView = getSelectedGameView();
    if (gameView == nullptr || gameView->spectatorMode()) {
        return result;
    }

    logic::civilization::ExploredRegion& exploredRegion =
        gameView->civView.getCiv().exploredRegion;
    if (exploredRegion.shouldRecalculateCoords()) {
        exploredRegion.calculateStageCoords(getMaxX(), getMaxY());
    }
    if (!exploredRegion.shouldRestrictX()) {
        return result;
    }

    const float leftX = exploredRegion.getLeftX();
    const float rightX = exploredRegion.getRightX();

    if (deltaX < 0.0f && getScrollX() <= rightX && result > rightX) {
        result = rightX;
    } else if (deltaX > 0.0f && getScrollX() >= leftX && result < leftX) {
        result = leftX;
    }

    return result;
}

float WorldMapHolder::restrictY(float deltaY) const {
    float result = getScrollY() + deltaY;
    view::GameView* gameView = getSelectedGameView();
    if (gameView == nullptr || gameView->spectatorMode()) {
        return result;
    }

    logic::civilization::ExploredRegion& exploredRegion =
        gameView->civView.getCiv().exploredRegion;
    if (exploredRegion.shouldRecalculateCoords()) {
        exploredRegion.calculateStageCoords(getMaxX(), getMaxY());
    }

    const float topY = exploredRegion.getTopY();
    const float bottomY = exploredRegion.getBottomY();

    if (result < topY) {
        result = topY;
    } else if (result > bottomY) {
        result = bottomY;
    }

    return result;
}

void WorldMapHolder::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    ZoomableScrollPane::draw(batch, parentAlpha);
}

void WorldMapHolder::act(float delta) {
    ZoomableScrollPane::act(delta);
}

void WorldMapHolder::clear() {
    clearChildren();
    clearActions();
    clearListeners();
}

// --- WorldScreen / UnitTable bridge helpers ---

logic::GameInfo* WorldMapHolder::getWorldScreenGameInfo() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.getGameInfo) {
        return hooks.getGameInfo(worldScreen);
    }
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().gameInfo.get();
    }
    return nullptr;
}

UncivGame* WorldMapHolder::getWorldScreenGame() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.getGame) {
        return hooks.getGame(worldScreen);
    }
    if (UncivGame::isCurrentInitialized()) {
        return &UncivGame::current();
    }
    return nullptr;
}

gdx::Stage* WorldMapHolder::getWorldScreenStage() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.getStage) {
        return hooks.getStage(worldScreen);
    }
    return getStage();
}

view::GameView* WorldMapHolder::getSelectedGameView() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.getSelectedGameView) {
        return hooks.getSelectedGameView(worldScreen);
    }
    return nullptr;
}

logic::civilization::Civilization* WorldMapHolder::getSelectedCiv() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.getSelectedCiv) {
        return hooks.getSelectedCiv(worldScreen);
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.getWorldScreenSelectedCiv) {
        return guiHooks.getWorldScreenSelectedCiv(worldScreen);
    }
    return nullptr;
}

bool WorldMapHolder::isWorldScreenPlayersTurn() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.isPlayersTurn) {
        return hooks.isPlayersTurn(worldScreen);
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.isWorldScreenPlayersTurn) {
        return guiHooks.isWorldScreenPlayersTurn(worldScreen);
    }
    return false;
}

bool WorldMapHolder::canWorldScreenChangeState() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.canChangeState) {
        return hooks.canChangeState(worldScreen);
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.canWorldScreenChangeState) {
        return guiHooks.canWorldScreenChangeState(worldScreen);
    }
    return false;
}

bool WorldMapHolder::getWorldScreenShouldUpdate() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.getShouldUpdate) {
        return hooks.getShouldUpdate(worldScreen);
    }
    return false;
}

void WorldMapHolder::setWorldScreenShouldUpdate(bool shouldUpdate) {
    const auto hooks = getRuntimeHooks();
    if (hooks.setShouldUpdate) {
        hooks.setShouldUpdate(worldScreen, shouldUpdate);
        return;
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(worldScreen, shouldUpdate);
    }
}

void WorldMapHolder::switchToNextUnit() {
    const auto hooks = getRuntimeHooks();
    if (hooks.switchToNextUnit) {
        hooks.switchToNextUnit(worldScreen);
    }
}

void WorldMapHolder::recordUndoCheckpoint() {
    const auto hooks = getRuntimeHooks();
    if (hooks.recordUndoCheckpoint) {
        hooks.recordUndoCheckpoint(worldScreen);
    }
}

void WorldMapHolder::battleAnimationDeferred(std::shared_ptr<view::CombatantView> attacker,
                                             int damageToAttacker,
                                             std::shared_ptr<view::CombatantView> defender,
                                             int damageToDefender) {
    const auto hooks = getRuntimeHooks();
    if (hooks.battleAnimationDeferred) {
        hooks.battleAnimationDeferred(worldScreen,
                                      std::move(attacker),
                                      damageToAttacker,
                                      std::move(defender),
                                      damageToDefender);
    }
}

std::optional<view::MapUnitView> WorldMapHolder::getSelectedUnit() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.getSelectedUnit) {
        return hooks.getSelectedUnit(worldScreen);
    }
    return std::nullopt;
}

std::vector<view::MapUnitView> WorldMapHolder::getSelectedUnits() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.getSelectedUnits) {
        return hooks.getSelectedUnits(worldScreen);
    }
    return {};
}

std::optional<view::ForeignCityView> WorldMapHolder::getSelectedCity() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.getSelectedCity) {
        return hooks.getSelectedCity(worldScreen);
    }
    return std::nullopt;
}

std::optional<view::SpyView> WorldMapHolder::getSelectedSpy() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.getSelectedSpy) {
        return hooks.getSelectedSpy(worldScreen);
    }
    return std::nullopt;
}

bool WorldMapHolder::isSelectedUnitSwapping() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.isSelectedUnitSwapping) {
        return hooks.isSelectedUnitSwapping(worldScreen);
    }
    return false;
}

bool WorldMapHolder::isSelectedUnitConnectingRoad() const {
    const auto hooks = getRuntimeHooks();
    if (hooks.isSelectedUnitConnectingRoad) {
        return hooks.isSelectedUnitConnectingRoad(worldScreen);
    }
    return false;
}

void WorldMapHolder::setSelectedUnitIsConnectingRoad(bool connectingRoad) {
    const auto hooks = getRuntimeHooks();
    if (hooks.setSelectedUnitConnectingRoad) {
        hooks.setSelectedUnitConnectingRoad(worldScreen, connectingRoad);
    }
}

void WorldMapHolder::unitTableTileSelected(
    const view::TileView& tileView,
    const std::optional<view::MapUnitView>& forceSelectUnit) {
    const auto hooks = getRuntimeHooks();
    if (hooks.tileSelected) {
        hooks.tileSelected(worldScreen, tileView, forceSelectUnit);
    }
}

void WorldMapHolder::unitTableCitySelected(const view::ForeignCityView& city) {
    const auto hooks = getRuntimeHooks();
    if (hooks.citySelected) {
        hooks.citySelected(worldScreen, city);
    }
}

void WorldMapHolder::selectUnit(const std::optional<view::MapUnitView>& unit, bool append) {
    const auto hooks = getRuntimeHooks();
    if (hooks.selectUnit) {
        hooks.selectUnit(worldScreen, unit, append);
    }
}

void WorldMapHolder::selectSpy(const std::optional<view::SpyView>& spy) {
    const auto hooks = getRuntimeHooks();
    if (hooks.selectSpy) {
        hooks.selectSpy(worldScreen, spy);
    }
}

} // namespace unciv::ui::screens::worldscreen::worldmap
