#include "unciv/ui/screens/worldscreen/minimap/MinimapHolder.hpp"

#include "gdx/Math.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ScalingTableWrapper.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace unciv::ui::screens::worldscreen::minimap {

namespace {

std::mutex& minimapHolderHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MinimapHolder::RuntimeHooks& minimapHolderHooksSlot() {
    static MinimapHolder::RuntimeHooks hooks;
    return hooks;
}

MinimapHolder::RuntimeHooks currentMinimapHolderHooks() {
    std::lock_guard<std::mutex> lock(minimapHolderHooksMutex());
    return minimapHolderHooksSlot();
}

WorldScreen* resolveWorldScreen(worldmap::WorldMapHolder& mapHolder) {
    const auto hooks = currentMinimapHolderHooks();
    if (hooks.getWorldScreen) {
        return hooks.getWorldScreen(mapHolder);
    }
    return nullptr;
}

} // namespace

// ============================================================================
// MinimapHolder RuntimeHooks
// ============================================================================

void MinimapHolder::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(minimapHolderHooksMutex());
    minimapHolderHooksSlot() = std::move(hooks);
}

MinimapHolder::RuntimeHooks MinimapHolder::getRuntimeHooks() {
    return currentMinimapHolderHooks();
}

void MinimapHolder::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(minimapHolderHooksMutex());
    minimapHolderHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// MinimapHolder::ResizeDragListener
// ============================================================================

MinimapHolder::ResizeDragListener::ResizeDragListener(MinimapHolder& holder,
                                                      logic::civilization::Civilization* civ)
    : civInfo(civ), holder_(holder) {}

bool MinimapHolder::ResizeDragListener::touchDown(gdx::InputEvent& event,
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

void MinimapHolder::ResizeDragListener::touchDragged(gdx::InputEvent& event,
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
    if (!dragging_ || holder_.maximized_) {
        return;
    }
    dragged_ = true;
    gdx::Stage* st = holder_.getStage();
    if (st == nullptr || !holder_.minimap) {
        return;
    }
    const gdx::Vector2 targetSize(st->getWidth() - event.stageX, event.stageY);
    const int newMinimapSize = holder_.minimap->getClosestMinimapSize(targetSize);
    if (newMinimapSize == holder_.minimapSize_) {
        return;
    }

    holder_.minimapSize_ = newMinimapSize;
    auto alive = holder_.aliveToken_;
    logic::civilization::Civilization* civ = civInfo;
    MinimapHolder* holderPtr = &holder_;
    utils::Concurrency::runOnGLThread([holderPtr, alive, civ]() {
        if (!*alive) {
            return;
        }
        // Can take a while, avoid ANR if it takes too long
        holderPtr->rebuildAndUpdateMap(civ);
    });
}

void MinimapHolder::ResizeDragListener::touchUp(gdx::InputEvent& event,
                                                float x,
                                                float y,
                                                int pointer,
                                                int button) {
    (void)event;
    (void)x;
    (void)y;
    (void)button;
    if (pointer == pressedPointer_) {
        dragging_ = false;
        pressedPointer_ = -1;
    }
    if (dragged_) {
        dragged_ = false;
        holder_.getSettings().minimapSize = holder_.minimapSize_;
        GUI::setUpdateWorldOnNextRender(); // full update
    }
}

// ============================================================================
// MinimapHolder
// ============================================================================

MinimapHolder::MinimapHolder(worldmap::WorldMapHolder& mapHolderRef)
    : mapHolder(mapHolderRef),
      movementsImageButton(std::make_shared<MapOverlayToggleButton>(
          "TileIcons/MapOverlayToggleMovement",
          []() {
              return UncivGame::isCurrentInitialized()
                  ? UncivGame::current().settings.showUnitMovements
                  : false;
          },
          [](bool value) {
              if (UncivGame::isCurrentInitialized()) {
                  UncivGame::current().settings.showUnitMovements = value;
              }
          })),
      yieldImageButton(std::make_shared<MapOverlayToggleButton>(
          "TileIcons/MapOverlayToggleYields",
          // This is a use in the UI that has little to do with the stat... These buttons have
          // more in common with each other than they do with other uses of getStatIcon().
          []() {
              return UncivGame::isCurrentInitialized()
                  ? UncivGame::current().settings.showTileYields
                  : false;
          },
          [](bool value) {
              if (UncivGame::isCurrentInitialized()) {
                  UncivGame::current().settings.showTileYields = value;
              }
          })),
      populationImageButton(std::make_shared<MapOverlayToggleButton>(
          "TileIcons/MapOverlayToggleWorkedTiles",
          []() {
              return UncivGame::isCurrentInitialized()
                  ? UncivGame::current().settings.showWorkedTiles
                  : false;
          },
          [](bool value) {
              if (UncivGame::isCurrentInitialized()) {
                  UncivGame::current().settings.showWorkedTiles = value;
              }
          })),
      resourceImageButton(std::make_shared<MapOverlayToggleButton>(
          "TileIcons/MapOverlayToggleResources",
          []() {
              return UncivGame::isCurrentInitialized()
                  ? UncivGame::current().settings.showResourcesAndImprovements
                  : true;
          },
          [](bool value) {
              if (UncivGame::isCurrentInitialized()) {
                  UncivGame::current().settings.showResourcesAndImprovements = value;
              }
          })),
      improvementsImageButton(std::make_shared<MapOverlayToggleButton>(
          "TileIcons/MapOverlayToggleImprovements",
          []() {
              return UncivGame::isCurrentInitialized()
                  ? UncivGame::current().settings.showPixelImprovements
                  : true;
          },
          [](bool value) {
              if (UncivGame::isCurrentInitialized()) {
                  UncivGame::current().settings.showPixelImprovements = value;
              }
          })),
      buttons{
          movementsImageButton,
          yieldImageButton,
          populationImageButton,
          resourceImageButton,
          improvementsImageButton
      },
      worldScreen_(resolveWorldScreen(mapHolderRef)),
      aliveToken_(std::make_shared<bool>(true)) {}

MinimapHolder::~MinimapHolder() {
    if (aliveToken_) {
        *aliveToken_ = false;
    }
}

bool MinimapHolder::isSpectatorMode() const {
    if (worldScreen_ == nullptr) {
        return false;
    }
    const auto hooks = currentMinimapHolderHooks();
    if (hooks.isSpectatorMode) {
        return hooks.isSpectatorMode(*worldScreen_);
    }
    return false;
}

models::metadata::GameSettings& MinimapHolder::getSettings() const {
    const auto hooks = currentMinimapHolderHooks();
    if (worldScreen_ != nullptr && hooks.getWorldScreenGame) {
        if (UncivGame* game = hooks.getWorldScreenGame(*worldScreen_)) {
            return game->settings;
        }
    }
    if (UncivGame* current = UncivGame::currentOrNull()) {
        return current->settings;
    }
    static models::metadata::GameSettings fallbackSettings;
    return fallbackSettings;
}

void MinimapHolder::notifyViewportChanged() {
    const auto hooks = currentMinimapHolderHooks();
    if (hooks.onViewportChanged) {
        hooks.onViewportChanged(mapHolder);
    }
}

void MinimapHolder::rebuildIfStale(logic::civilization::Civilization& civInfo) {
    // Refresh worldScreen_ pointer in case hooks were registered after construction
    if (worldScreen_ == nullptr) {
        worldScreen_ = resolveWorldScreen(mapHolder);
    }
    // For Spectator should not restrict minimap
    logic::civilization::Civilization* civ = isSpectatorMode() ? nullptr : &civInfo;
    const auto& settings = getSettings();
    const int newMinimapSize = settings.minimapSize;
    const bool cutoutSetting = settings.androidCutout;
    const bool shouldUpdateExplored = civ != nullptr && civ->exploredRegion.shouldUpdateMinimap();
    if (newMinimapSize == minimapSize_ && !shouldUpdateExplored &&
        cutoutSetting == lastCutoutSetting_) {
        return;
    }
    lastCutoutSetting_ = cutoutSetting;
    minimapSize_ = newMinimapSize;
    maximized_ = false;
    rebuild(civ);
}

void MinimapHolder::rebuild(logic::civilization::Civilization* civInfo) {
    clearChildren();
    clearActions();
    clearListeners();

    minimap = std::make_shared<Minimap>(mapHolder, minimapSize_, civInfo);
    auto wrappedMinimap = getWrappedMinimap();
    add(getToggleIcons(wrappedMinimap->getHeight())).bottom().padRight(5.0f);

    auto stack = std::make_shared<gdx::Stack>();
    stack->addActor(wrappedMinimap);
    components::extensions::addInTable(*stack, getCornerHandleIcon())
        .size(20.0f)
        .pad(8.0f)
        .top()
        .left();
    const int alignment =
        getSettings().androidCutout ? gdx::Align::topRight : gdx::Align::bottomRight;
    components::extensions::addInTable(*stack, getMaximizeToggleButton(civInfo, alignment))
        .size(40.0f)
        .align(alignment); // more click area
    add(stack).bottom();

    pack();
    if (gdx::Stage* st = getStage()) {
        setX(st->getWidth() - getWidth());
    }

    addListener(std::make_shared<ResizeDragListener>(*this, civInfo));
}

void MinimapHolder::rebuildAndUpdateMap(logic::civilization::Civilization* civInfo) {
    rebuild(civInfo); // re-create views
    if (civInfo != nullptr && minimap) {
        minimap->update(*civInfo); // update map
    }
    notifyViewportChanged(); // update scroll position
}

std::shared_ptr<gdx::Actor> MinimapHolder::getMaximizeToggleButton(
    logic::civilization::Civilization* civInfo, int alignment) {
    // When maximized, collapse map when a location was clicked
    if (maximized_ && minimap) {
        components::input::onClick(*minimap, [this]() { maximized_ = false; });
    }

    auto toggle = [this, civInfo]() {
        maximized_ = !maximized_;
        if (maximized_ && getStage() != nullptr && minimap) {
            minimapSize_ = minimap->getClosestMinimapSize(
                gdx::Vector2(getStage()->getWidth(), getStage()->getHeight()), true);
        } else {
            minimapSize_ = getSettings().minimapSize;
        }
        rebuildAndUpdateMap(civInfo);
    };

    auto table = std::make_shared<gdx::Table>();
    if (shouldShowMapButtons()) {
        // Table provides larger click area; we want the resize icon to be small to not cover the map
        const std::string name = maximized_ ? "Reduce" : "Increase";
        auto image = images::ImageGetter::getImage(std::string("OtherIcons/") + name);
        table->add(image).expand().size(20.0f).pad(8.0f).align(alignment);
        table->setTouchable(gdx::Touchable::enabled);
        components::input::onActivation(*table, toggle);
    } else {
        // Map is really small: use whole MinimapHolder as click area to maximize map
        table->setVisible(false);
        if (minimap) {
            minimap->setTouchable(gdx::Touchable::disabled);
        }
        setTouchable(gdx::Touchable::enabled);
        components::input::onActivation(*this, toggle);
    }
    return table;
}

std::shared_ptr<gdx::Image> MinimapHolder::getCornerHandleIcon() const {
    auto icon = images::ImageGetter::getImage("OtherIcons/Corner");
    if (icon) {
        icon->setTouchable(gdx::Touchable::disabled);
        icon->setVisible(!maximized_ && shouldShowMapButtons());
    }
    return icon;
}

bool MinimapHolder::shouldShowMapButtons() const {
    return minimapSize_ > 0 && minimap &&
           (minimap->getWidth() > 100.0f || minimap->getHeight() > 100.0f);
}

std::shared_ptr<gdx::Table> MinimapHolder::getWrappedMinimap() const {
    auto internalMinimapWrapper = std::make_shared<gdx::Table>();
    internalMinimapWrapper->add(minimap);
    internalMinimapWrapper->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/Minimap/Background",
        std::nullopt,
        gdx::Color::GRAY));
    internalMinimapWrapper->pack();

    auto externalMinimapWrapper = std::make_shared<gdx::Table>();
    externalMinimapWrapper->add(internalMinimapWrapper).pad(5.0f);
    externalMinimapWrapper->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/Minimap/Border",
        std::nullopt,
        gdx::Color::WHITE));
    externalMinimapWrapper->pack();

    return externalMinimapWrapper;
}

std::shared_ptr<gdx::Group> MinimapHolder::getToggleIcons(float minimapHeight) const {
    auto toggleIconTable = std::make_shared<components::widgets::ScalingTableWrapper>();

    double totalButtonHeight = 0.0;
    for (const auto& button : buttons) {
        if (button) {
            totalButtonHeight += static_cast<double>(button->getHeight());
        }
    }
    const float availableForPadding = minimapHeight - static_cast<float>(totalButtonHeight);
    const float paddingBetweenElements = std::clamp(availableForPadding / 3.0f, 0.0f, 5.0f);

    toggleIconTable->defaults().space(paddingBetweenElements);

    for (const auto& button : buttons) {
        toggleIconTable->add(button).row();
    }

    toggleIconTable->scaleToHeight(minimapHeight);
    return toggleIconTable;
}

void MinimapHolder::update(logic::civilization::Civilization& civInfo) {
    rebuildIfStale(civInfo);
    const bool show = UncivGame::isCurrentInitialized()
        ? UncivGame::current().settings.showMinimap
        : getSettings().showMinimap;
    setVisible(show);
    if (isVisible()) {
        if (minimap) {
            minimap->update(civInfo);
        }
        for (const auto& button : buttons) {
            if (button) {
                button->update();
            }
        }
    }
}

void MinimapHolder::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    gdx::Table::draw(batch, parentAlpha);
}

gdx::Actor* MinimapHolder::hit(float x, float y, bool touchable) {
    return gdx::Table::hit(x, y, touchable);
}

void MinimapHolder::act(float delta) {
    (void)delta; // No actions
}

} // namespace unciv::ui::screens::worldscreen::minimap
