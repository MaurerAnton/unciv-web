#include "unciv/ui/screens/mapeditorscreen/EditorMapHolder.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/input/KeyboardPanningListener.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerOverlay.hpp"
#include "unciv/ui/screens/basescreen/UncivStage.hpp"
#include "unciv/ui/screens/mapeditorscreen/MapEditorMainTabs.hpp"
#include "unciv/ui/screens/mapeditorscreen/MapEditorScreen.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/view/TileView.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen {

namespace {

/**
 * Tap gesture listener mirroring LibGDX `ActorGestureListener(20f, 0.25f, 1.1f, Int.MAX_VALUE.toFloat())`
 * for `EditorMapHolder::addClickListener`.
 */
class TileTapGestureListener final : public gdx::InputListener {
public:
    static constexpr float kHalfTapSquareSize = 20.0f;
    static constexpr std::int64_t kLongPressDurationMs = 1100;

    TileTapGestureListener(EditorMapHolder& holder,
                           std::function<void(float x, float y)> onTap)
        : holder_(holder), onTap_(std::move(onTap)) {}

    bool touchDown(gdx::InputEvent& event, float x, float y, int pointer, int button) override {
        (void)event;
        (void)button;
        if (pointer != 0) {
            return false;
        }
        tracking_ = true;
        movedOutsideTapSquare_ = false;
        downX_ = x;
        downY_ = y;
        downTimeMs_ = gdx::currentTimeMillis();
        return true;
    }

    void touchDragged(gdx::InputEvent& event, float x, float y, int pointer) override {
        (void)event;
        if (!tracking_ || pointer != 0) {
            return;
        }
        if (std::fabs(x - downX_) > kHalfTapSquareSize ||
            std::fabs(y - downY_) > kHalfTapSquareSize) {
            movedOutsideTapSquare_ = true;
        }
    }

    void touchUp(gdx::InputEvent& event, float x, float y, int pointer, int button) override {
        (void)event;
        (void)button;
        if (!tracking_ || pointer != 0) {
            return;
        }
        tracking_ = false;
        const std::int64_t elapsedMs = gdx::currentTimeMillis() - downTimeMs_;
        const bool withinTapSquare =
            !movedOutsideTapSquare_ &&
            std::fabs(x - downX_) <= kHalfTapSquareSize &&
            std::fabs(y - downY_) <= kHalfTapSquareSize;
        if (withinTapSquare && elapsedMs < kLongPressDurationMs && !holder_.isPanning() &&
            !holder_.isZooming()) {
            if (onTap_) {
                onTap_(x, y);
            }
        }
    }

private:
    EditorMapHolder& holder_;
    std::function<void(float x, float y)> onTap_;
    bool tracking_ = false;
    bool movedOutsideTapSquare_ = false;
    float downX_ = 0.0f;
    float downY_ = 0.0f;
    std::int64_t downTimeMs_ = 0;
};

/**
 * Capture-phase drag-paint listener mirroring `EditorMapHolder::getDragPaintListener`.
 * Holding a touch for more than 400ms before dragging switches from panning to brush painting.
 */
class DragPaintInputListener final : public gdx::InputListener {
public:
    static constexpr std::int64_t kPaintHoldThresholdMs = 400;

    explicit DragPaintInputListener(EditorMapHolder& holder)
        : holder_(holder), touchDownTime_(gdx::currentTimeMillis()) {}

    bool touchDown(gdx::InputEvent& event, float x, float y, int pointer, int button) override {
        (void)event;
        (void)x;
        (void)y;
        (void)pointer;
        (void)button;
        touchDownTime_ = gdx::currentTimeMillis();
        return true;
    }

    void touchDragged(gdx::InputEvent& event, float x, float y, int pointer) override {
        (void)x;
        (void)y;
        (void)pointer;
        if (!isDragging_ && !holder_.isPanning()) {
            isDragging_ = true;
            const std::int64_t deltaTime = gdx::currentTimeMillis() - touchDownTime_;
            if (deltaTime > kPaintHoldThresholdMs) {
                isPainting_ = true;
                // Suppress scroll/pan listeners for the duration of this paint drag
                // (mirrors `stage.cancelTouchFocusExcept(this, this@EditorMapHolder)`).
                event.stop();
            }
        }
        if (!isPainting_) {
            return;
        }

        event.stop();
        if (holder_.editorScreen == nullptr) {
            return;
        }
        holder_.editorScreen->hideSelection();

        const auto contentActor = holder_.getActor();
        if (!contentActor) {
            return;
        }
        const gdx::Vector2 stageCoords =
            contentActor->stageToLocalCoordinates(gdx::Vector2(event.stageX, event.stageY));
        logic::map::tile::Tile* centerTileInfo = holder_.getClosestTileTo(stageCoords);
        if (centerTileInfo == nullptr) {
            return;
        }
        if (holder_.editorScreen->tabs) {
            holder_.editorScreen->tabs->paintTilesWithBrush(*centerTileInfo);
        }
    }

    void touchUp(gdx::InputEvent& event, float x, float y, int pointer, int button) override {
        (void)x;
        (void)y;
        (void)pointer;
        (void)button;
        // Reset the whole map after completing a paint stroke
        if (isPainting_) {
            holder_.updateTileGroups();
            holder_.setTransients();
            event.stop();
        }
        isDragging_ = false;
        isPainting_ = false;
    }

private:
    EditorMapHolder& holder_;
    bool isDragging_ = false;
    bool isPainting_ = false;
    std::int64_t touchDownTime_ = 0;
};

} // namespace

EditorMapHolder::EditorMapHolder(basescreen::BaseScreen& parentScreen,
                                 logic::map::TileMap& tileMapRef,
                                 std::function<void(logic::map::tile::Tile&)> onTileClick)
    : components::widgets::ZoomableScrollPane(20.0f, 20.0f),
      editorScreen(dynamic_cast<MapEditorScreen*>(&parentScreen)),
      tileMap(tileMapRef),
      onTileClick_(std::move(onTileClick)) {
    allTileGroups_.reserve(tileMap.values().size());

    if (editorScreen == nullptr) {
        setTouchable(gdx::Touchable::disabled);
    }
    continuousScrollingX = tileMap.mapParameters.worldWrap;
    addTiles(parentScreen.getStage());
    if (editorScreen != nullptr) {
        addCaptureListener(getDragPaintListener());
        addClickListener();
        setupZoomPanListeners();
    }
    reloadMaxZoom();
}

void EditorMapHolder::addCaptureListener(std::shared_ptr<gdx::EventListener> listener) {
    if (!listener) {
        return;
    }
    if (std::find(captureListeners_.begin(), captureListeners_.end(), listener) ==
        captureListeners_.end()) {
        captureListeners_.push_back(std::move(listener));
    }
}

bool EditorMapHolder::fire(gdx::Event& event) {
    if (event.target == nullptr) {
        event.target = this;
    }
    event.listenerActor = this;

    // Capture phase mirrors LibGDX Actor.captureListeners running before regular listeners.
    const auto captureSnapshot = captureListeners_;
    for (const auto& listener : captureSnapshot) {
        if (listener) {
            listener->handle(event);
            if (event.stopped) {
                return event.cancelled;
            }
        }
    }

    return components::widgets::ZoomableScrollPane::fire(event);
}

void EditorMapHolder::setupZoomPanListeners() {
    auto setActHit = [this]() {
        const bool isEnabled = !isZooming() && !isPanning_;
        if (auto* uncivStage = dynamic_cast<basescreen::UncivStage*>(getStage())) {
            uncivStage->performPointerEnterExitEvents = isEnabled;
        }
        if (tileGroupMap_) {
            tileGroupMap_->shouldAct = isEnabled;
            tileGroupMap_->shouldHit = isEnabled;
        }
    };

    onPanStartListener = [this, setActHit]() {
        isPanning_ = true;
        setActHit();
    };
    onPanStopListener = [this, setActHit]() {
        isPanning_ = false;
        setActHit();
    };
    onZoomStartListener = [setActHit]() { setActHit(); };
    onZoomStopListener = [setActHit]() { setActHit(); };
}

void EditorMapHolder::addClickListener() {
    if (!tileGroupMap_) {
        return;
    }
    auto listener = std::make_shared<TileTapGestureListener>(
        *this, [this](float x, float y) {
            if (!tileGroupMap_) {
                return;
            }
            gdx::Actor* child = tileGroupMap_->hit(x, y, true);
            auto* tileGroup = dynamic_cast<components::tilegroups::TileGroup*>(child);
            if (tileGroup == nullptr) {
                return;
            }
            utils::Concurrency::runOnGLThread(std::string_view("Sound"), []() {
                audio::SoundPlayer::play(models::UncivSound::Click);
            });
            if (onTileClick_) {
                const logic::map::HexCoord pos = tileGroup->getTilePosition();
                if (tileMap.contains(pos)) {
                    onTileClick_(tileMap[pos]);
                }
            }
        });
    tileGroupMap_->addListener(std::move(listener));
}

void EditorMapHolder::addTiles(gdx::Stage& stage) {
    std::shared_ptr<components::tilegroups::TileSetStrings> tileSetStrings;
    if (editorScreen != nullptr &&
        (editorScreen->game != nullptr || UncivGame::isCurrentInitialized())) {
        tileSetStrings = std::make_shared<components::tilegroups::TileSetStrings>(
            editorScreen->ruleset, editorScreen->getGame().settings);
    } else {
        tileSetStrings = std::make_shared<components::tilegroups::TileSetStrings>();
    }

    tileMapView_ = std::make_shared<view::TileMapView>(tileMap, nullptr);

    std::vector<std::shared_ptr<components::tilegroups::TileGroup>> daTileGroups;
    daTileGroups.reserve(tileMap.values().size());
    for (const auto& tilePtr : tileMap.values()) {
        if (!tilePtr) {
            continue;
        }
        view::TileView& tileView = tileMapView_->getTile(*tilePtr);
        daTileGroups.push_back(
            std::make_shared<components::tilegroups::TileGroup>(&tileView, tileSetStrings));
    }

    tileGroupMap_ =
        std::make_shared<components::tilegroups::TileGroupMap<components::tilegroups::TileGroup>>(
            this, daTileGroups, continuousScrollingX);
    setActor(tileGroupMap_);

    allTileGroups_.clear();
    allTileGroups_.reserve(daTileGroups.size());
    tileGroups.clear();
    tileGroups.reserve(daTileGroups.size());

    for (const auto& tileGroup : daTileGroups) {
        allTileGroups_.push_back(tileGroup);
        const logic::map::HexCoord pos = tileGroup->getTilePosition();
        if (tileMap.contains(pos)) {
            tileGroups[&tileMap[pos]] = tileGroup;
        }
    }

    for (const auto& tileGroup : allTileGroups_) {
        tileGroup->update();
    }

    setSize(stage.getWidth(), stage.getHeight());
    layout();

    // Mirrors `scrollPercentX = .5f; scrollPercentY = .5f; updateVisualScroll()`
    setScrollX(getMaxX() * 0.5f);
    setScrollY(getMaxY() * 0.5f);
    updateVisualScroll();
}

void EditorMapHolder::updateTileGroups() {
    for (const auto& tileGroup : allTileGroups_) {
        if (tileGroup) {
            tileGroup->update();
        }
    }
}

void EditorMapHolder::setTransients() {
    for (auto& [tileInfo, tileGroup] : tileGroups) {
        (void)tileGroup;
        if (tileInfo != nullptr) {
            tileInfo->setTerrainTransients();
        }
    }
}

logic::map::tile::Tile* EditorMapHolder::getTileOrNull(const gdx::Vector2& pos) {
    const int x = static_cast<int>(pos.x);
    const int y = static_cast<int>(pos.y);
    if (tileMap.contains(x, y)) {
        return &tileMap.get(x, y);
    }
    return nullptr;
}

void EditorMapHolder::setCenterPosition(const logic::map::HexCoord& vector, bool blink) {
    std::shared_ptr<components::tilegroups::TileGroup> targetGroup;
    for (const auto& tileGroup : allTileGroups_) {
        if (tileGroup && tileGroup->getTilePosition() == vector) {
            targetGroup = tileGroup;
            break;
        }
    }
    if (!targetGroup) {
        return;
    }

    // The Y axis of scrollY is inverted (0 is at the top, not bottom) - so we invert it back.
    if (!scrollTo(targetGroup->getX() + targetGroup->getWidth() / 2.0f,
                  getMaxY() - (targetGroup->getY() + targetGroup->getWidth() / 2.0f))) {
        return;
    }

    if (!blink) {
        return;
    }

    removeAction(blinkAction_); // Avoid stacking multiple blink animations
    auto blinkCycle = gdx::Actions::sequence({
        gdx::Actions::run([targetGroup]() {
            if (targetGroup->layerOverlay) {
                targetGroup->layerOverlay->hideHighlight();
            }
        }),
        gdx::Actions::delay(0.3f),
        gdx::Actions::run([targetGroup]() {
            if (targetGroup->layerOverlay) {
                targetGroup->layerOverlay->showHighlight();
            }
        }),
        gdx::Actions::delay(0.3f)
    });
    blinkAction_ = std::make_shared<components::input::RepeatAction>(std::move(blinkCycle), 3);
    addAction(blinkAction_); // Attached to the holder because tileGroup is actionless
}

void EditorMapHolder::killListeners() {
    savedCaptureListeners_ = captureListeners_;
    savedListeners_ = getListeners();
    captureListeners_.clear();
    clearListeners();
}

void EditorMapHolder::resurrectListeners() {
    auto captureListenersToAdd = std::move(savedCaptureListeners_);
    savedCaptureListeners_.clear();
    auto listenersToAdd = std::move(savedListeners_);
    savedListeners_.clear();

    for (auto& listener : listenersToAdd) {
        addListener(std::move(listener));
    }
    for (auto& listener : captureListenersToAdd) {
        addCaptureListener(std::move(listener));
    }
}

std::shared_ptr<gdx::InputListener> EditorMapHolder::getDragPaintListener() {
    return std::make_shared<DragPaintInputListener>(*this);
}

logic::map::tile::Tile* EditorMapHolder::getClosestTileTo(const gdx::Vector2& stageCoords) {
    if (!tileGroupMap_) {
        return nullptr;
    }
    const gdx::Vector2 positionalCoords = tileGroupMap_->getPositionalVector(stageCoords);
    const gdx::Vector2 hexPosition = logic::map::HexMath::world2HexCoords(positionalCoords);
    const gdx::Vector2 rounded = logic::map::HexMath::roundHexCoords(hexPosition);

    if (!tileMap.mapParameters.worldWrap) {
        return getTileOrNull(rounded);
    }

    const gdx::Vector2 wrapped = logic::map::HexMath::getUnwrappedNearestTo(
        logic::map::toHexCoord(rounded), logic::map::HexCoord::Zero, tileMap.maxLongitude());
    if (logic::map::tile::Tile* wrappedTile = getTileOrNull(wrapped)) {
        return wrappedTile;
    }
    return getTileOrNull(rounded);
}

} // namespace unciv::ui::screens::mapeditorscreen
