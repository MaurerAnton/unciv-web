#include "unciv/ui/screens/worldscreen/bottombar/TileInfoTable.hpp"

#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerTerrain.hpp"
#include "unciv/ui/screens/worldscreen/bottombar/BattleTable.hpp"
#include "unciv/ui/screens/worldscreen/bottombar/BattleTableHelpers.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <cmath>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace unciv::ui::screens::worldscreen::bottombar {

namespace {

std::mutex& tileInfoTableHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileInfoTable::RuntimeHooks& tileInfoTableHooksSlot() {
    static TileInfoTable::RuntimeHooks hooks;
    return hooks;
}

TileInfoTable::RuntimeHooks currentTileInfoTableHooks() {
    std::lock_guard<std::mutex> lock(tileInfoTableHooksMutex());
    return tileInfoTableHooksSlot();
}

} // namespace

// ============================================================================
// RuntimeHooks
// ============================================================================

void TileInfoTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tileInfoTableHooksMutex());
    tileInfoTableHooksSlot() = std::move(hooks);
}

TileInfoTable::RuntimeHooks TileInfoTable::getRuntimeHooks() {
    return currentTileInfoTableHooks();
}

void TileInfoTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tileInfoTableHooksMutex());
    tileInfoTableHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// MoveDragListener
// ============================================================================

TileInfoTable::MoveDragListener::MoveDragListener(TileInfoTable& table)
    : table_(table) {}

bool TileInfoTable::MoveDragListener::touchDown(gdx::InputEvent& event,
                                                float x,
                                                float y,
                                                int pointer,
                                                int button) {
    (void)event;
    if (pressedPointer_ != -1) {
        return false;
    }
    if (pointer == 0 && button_ != -1 && button != button_) {
        return false;
    }
    pressedPointer_ = pointer;
    touchDownX_ = x;
    touchDownY_ = y;
    dragging_ = false;
    dragged_ = false;
    return true;
}

void TileInfoTable::MoveDragListener::touchDragged(gdx::InputEvent& event,
                                                   float x,
                                                   float y,
                                                   int pointer) {
    if (pointer != pressedPointer_) {
        return;
    }
    if (!dragging_ &&
        (std::fabs(touchDownX_ - x) > kTapSquareSize ||
         std::fabs(touchDownY_ - y) > kTapSquareSize)) {
        dragging_ = true;
    }
    if (!dragging_) {
        return;
    }
    dragged_ = true;
    table_.setPosition(event.stageX, event.stageY, gdx::Align::center);
}

void TileInfoTable::MoveDragListener::touchUp(gdx::InputEvent& event,
                                              float x,
                                              float y,
                                              int pointer,
                                              int button) {
    (void)x;
    (void)y;
    (void)button;
    if (dragged_) {
        event.stop();
    }
    if (pointer == pressedPointer_) {
        dragging_ = false;
        pressedPointer_ = -1;
    }
    if (dragged_) {
        dragged_ = false;
        gdx::Stage* st = table_.getStage();
        const float stageWidth = st != nullptr ? st->getWidth() : 0.0f;
        table_.setTileInfoPosition(
            event.stageY > stageWidth - event.stageX
                ? models::metadata::GameSettings::WidgetPosition::Right
                : models::metadata::GameSettings::WidgetPosition::Bottom);
        table_.setPosition();
        // Full update so the notification scroll can adapt
        table_.setWorldScreenShouldUpdate(true);
    }
}

// ============================================================================
// TileInfoTable
// ============================================================================

basescreen::BaseScreen* TileInfoTable::resolveBaseScreen(WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentTileInfoTableHooks();
    if (hooks.asBaseScreen) {
        return hooks.asBaseScreen(worldScreen);
    }
    return nullptr;
}

view::CivView* TileInfoTable::resolveDefaultCivView(WorldScreen& worldScreen,
                                                    view::CivView* explicitCivView) {
    if (explicitCivView != nullptr) {
        return explicitCivView;
    }
    const RuntimeHooks hooks = currentTileInfoTableHooks();
    if (hooks.getSelectedCivView) {
        return hooks.getSelectedCivView(worldScreen);
    }
    return nullptr;
}

TileInfoTable::TileInfoTable(WorldScreen& worldScreen, view::CivView* civView)
    : components::widgets::BasicTileInfo(
          resolveBaseScreen(worldScreen),
          resolveDefaultCivView(worldScreen, civView),
          nullptr,
          false,
          "WorldScreen/TileInfoTable",
          1.0f,
          "WorldScreen/TileInfoTableBorder"),
      worldScreen_(worldScreen) {
    setTouchable(gdx::Touchable::enabled);
    addListener(std::make_shared<MoveDragListener>(*this));
}

models::metadata::GameSettings& TileInfoTable::getSettings() const {
    const RuntimeHooks hooks = currentTileInfoTableHooks();
    if (hooks.getWorldScreenGame) {
        if (UncivGame* game = hooks.getWorldScreenGame(worldScreen_)) {
            return game->settings;
        }
    }
    if (UncivGame* current = UncivGame::currentOrNull()) {
        return current->settings;
    }
    static models::metadata::GameSettings fallbackSettings;
    return fallbackSettings;
}

components::tilegroups::WorldTileGroup* TileInfoTable::getTileGroup(
    const view::TileView& tileView) const {
    const RuntimeHooks hooks = currentTileInfoTableHooks();
    if (hooks.getTileGroup) {
        return hooks.getTileGroup(worldScreen_, tileView);
    }
    const auto battleHooks = BattleTable::getRuntimeHooks();
    if (battleHooks.getTileGroup) {
        return battleHooks.getTileGroup(worldScreen_, tileView);
    }
    const auto helperHooks = BattleTableHelpers::getRuntimeHooks();
    if (helperHooks.getTileGroup) {
        return helperHooks.getTileGroup(worldScreen_, tileView);
    }
    return nullptr;
}

gdx::Actor* TileInfoTable::getMinimapWrapper() const {
    const RuntimeHooks hooks = currentTileInfoTableHooks();
    if (hooks.getMinimapWrapper) {
        return hooks.getMinimapWrapper(worldScreen_);
    }
    return nullptr;
}

void TileInfoTable::setWorldScreenShouldUpdate(bool shouldUpdate) {
    const RuntimeHooks hooks = currentTileInfoTableHooks();
    if (hooks.setShouldUpdate) {
        hooks.setShouldUpdate(worldScreen_, shouldUpdate);
        return;
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(worldScreen_, shouldUpdate);
    }
}

models::metadata::GameSettings::WidgetPosition TileInfoTable::getTileInfoPosition() const {
    return getSettings().tileInfoPosition;
}

void TileInfoTable::setTileInfoPosition(
    models::metadata::GameSettings::WidgetPosition newPosition) {
    getSettings().tileInfoPosition = newPosition;
}

bool TileInfoTable::getShowMinimap() const {
    return getSettings().showMinimap;
}

bool TileInfoTable::shouldBeVisible(const view::TileView& tileView) const {
    if (utils::DebugUtils::VISIBLE_MAP) {
        return true;
    }
    const view::CivView* currentCivView = getCivView();
    return currentCivView != nullptr && currentCivView->hasExplored(tileView);
}

void TileInfoTable::addAdditionalContent(gdx::Table& targetTable, const view::TileView& tileView) {
    if (utils::DebugUtils::VISIBLE_MAP) {
        targetTable.add(components::extensions::toLabel(tileView.position().toPrettyString()))
            .colspan(2)
            .pad(5.0f);
    }
    if (utils::DebugUtils::SHOW_TILE_IMAGE_LOCATIONS) {
        std::string imagesString = "Images: ";
        if (auto* tileGroup = getTileGroup(tileView);
            tileGroup != nullptr && tileGroup->layerTerrain != nullptr) {
            bool first = true;
            for (const auto& img : tileGroup->layerTerrain->tileBaseImages) {
                if (!first) {
                    imagesString += ", ";
                }
                first = false;
                imagesString += "\n";
                if (img) {
                    imagesString += img->getName();
                }
            }
        }
        targetTable.add(components::extensions::toLabel(imagesString));
    }
}

void TileInfoTable::setPosition() {
    gdx::Stage* st = getStage();
    if (st == nullptr) {
        return;
    }
    const bool isBottom =
        getTileInfoPosition() == models::metadata::GameSettings::WidgetPosition::Bottom;
    float x = 0.0f;
    float y = 0.0f;
    if (getShowMinimap()) {
        const gdx::Actor* minimapWrapper = getMinimapWrapper();
        const float minimapWidth = minimapWrapper != nullptr ? minimapWrapper->getWidth() : 0.0f;
        const float minimapHeight = minimapWrapper != nullptr ? minimapWrapper->getHeight() : 0.0f;
        x = st->getWidth() - (isBottom ? (minimapWidth + 5.0f) : 0.0f);
        y = isBottom ? 0.0f : (minimapHeight + 5.0f);
    } else {
        x = st->getWidth();
        y = 0.0f;
    }
    gdx::Actor::setPosition(x, y, gdx::Align::bottomRight);
}

float TileInfoTable::getCoveredNotificationsBottom() const {
    if (getTileInfoPosition() == models::metadata::GameSettings::WidgetPosition::Right) {
        return getHeight() + getY();
    }
    if (getShowMinimap()) {
        const gdx::Actor* minimapWrapper = getMinimapWrapper();
        return minimapWrapper != nullptr ? minimapWrapper->getHeight() : 0.0f;
    }
    return getHeight();
}

void TileInfoTable::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    components::widgets::BasicTileInfo::draw(batch, parentAlpha);
}

} // namespace unciv::ui::screens::worldscreen::bottombar
