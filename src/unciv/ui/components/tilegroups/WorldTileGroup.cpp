#include "unciv/ui/components/tilegroups/WorldTileGroup.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::components::tilegroups {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

WorldTileGroupHooks& hooksSlot() {
    static WorldTileGroupHooks hooks;
    return hooks;
}

WorldTileGroupHooks currentWorldHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

std::shared_ptr<gdx::Image> fetchTileIcon(const std::string& path) {
    const auto sceneHooks = extensions::getScene2dExtensionsHooks();
    if (sceneHooks.getImage) {
        auto img = sceneHooks.getImage(path);
        if (img) return img;
    }
    auto fallback = std::make_shared<gdx::Image>(
        std::make_shared<gdx::ColorDrawable>(gdx::Color::WHITE));
    fallback->setName(path);
    return fallback;
}

} // namespace

void WorldTileGroup::setWorldHooks(WorldTileGroupHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

WorldTileGroupHooks WorldTileGroup::getWorldHooks() {
    return currentWorldHooks();
}

void WorldTileGroup::resetWorldHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = WorldTileGroupHooks{};
}

WorldTileGroup::WorldTileGroup(view::TileView* tileView,
                               std::shared_ptr<TileSetStrings> tileSetStringsPtr)
    : TileGroup(tileView, std::move(tileSetStringsPtr)) {}

WorldTileGroup::WorldTileGroup(view::TileView* tileView, TileSetStrings& tileSetStringsRef)
    : TileGroup(tileView, tileSetStringsRef) {}

void WorldTileGroup::update(view::CivView* viewingCiv) {
    TileGroup::update(viewingCiv);

    if (viewingCiv == nullptr) {
        throw std::invalid_argument("WorldTileGroup::update requires non-null viewingCiv");
    }
    updateWorkedIcon(*viewingCiv);
}

void WorldTileGroup::updateWorkedIcon(const view::CivView& viewingCiv) {
    removeWorkedIcon();

    if (tileView_ == nullptr) return;

    const bool showWorkedTiles = UncivGame::isCurrentInitialized()
        ? UncivGame::current().settings.showWorkedTiles
        : false;
    const auto hooks = currentWorldHooks();
    const bool ownedByViewer =
        hooks.tileOwningCityOwnedByViewer && hooks.tileOwningCityOwnedByViewer(*tileView_);
    const bool worked = hooks.tileIsWorked && hooks.tileIsWorked(*tileView_);

    const bool shouldShowWorkedIcon =
        showWorkedTiles              // Overlay enabled
        && isViewable(viewingCiv)    // We see tile
        && ownedByViewer             // Tile belongs to us
        && worked;                   // Tile is worked

    if (!shouldShowWorkedIcon) {
        return;
    }

    const bool locked = hooks.tileIsLocked && hooks.tileIsLocked(*tileView_);
    const bool providesYield = hooks.tileProvidesYield && hooks.tileProvidesYield(*tileView_);

    std::shared_ptr<gdx::Image> icon;
    if (locked) {
        icon = fetchTileIcon("TileIcons/Locked");
        icon->setColor(extensions::darken(gdx::Color::WHITE, 0.5f));
    } else if (worked && providesYield) {
        icon = fetchTileIcon("TileIcons/Worked");
        icon->setColor(extensions::darken(gdx::Color::WHITE, 0.5f));
    }

    if (icon) {
        icon->setSize(20.0f, 20.0f);
        // Position absolutely: tile origin (x,y) + tile-local centre + rightward offset.
        icon->setX(getX() + (getWidth() - 20.0f) / 2.0f + 20.0f);
        icon->setY(getY() + (getHeight() - 20.0f) / 2.0f);
        addWorkedIcon(std::move(icon));
    }
}

} // namespace unciv::ui::components::tilegroups
