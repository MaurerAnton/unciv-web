#include "unciv/ui/screens/worldscreen/unit/IdleUnitButton.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/worldscreen/unit/UnitTable.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/TileView.hpp"

#include <algorithm>
#include <iterator>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen::unit {

namespace {

std::mutex& idleUnitButtonHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

IdleUnitButton::RuntimeHooks& idleUnitButtonHooksSlot() {
    static IdleUnitButton::RuntimeHooks hooks;
    return hooks;
}

} // namespace

void IdleUnitButton::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(idleUnitButtonHooksMutex());
    idleUnitButtonHooksSlot() = std::move(hooks);
}

IdleUnitButton::RuntimeHooks IdleUnitButton::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(idleUnitButtonHooksMutex());
    return idleUnitButtonHooksSlot();
}

void IdleUnitButton::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(idleUnitButtonHooksMutex());
    idleUnitButtonHooksSlot() = RuntimeHooks{};
}

IdleUnitButton::IdleUnitButton(UnitTable& unitTableRef,
                               worldmap::WorldMapHolder* tileMapHolderPtr,
                               bool isPrevious,
                               components::input::KeyboardBinding keyShortcutBind)
    : previous(isPrevious),
      image(images::ImageGetter::getImage("OtherIcons/BackArrow")),
      unitTable_(unitTableRef),
      tileMapHolder_(tileMapHolderPtr) {
    constexpr float imageSize = 25.0f;
    if (!previous && image) {
        image->setSize(imageSize, imageSize);
        image->setOrigin(gdx::Align::center);
        image->setRotation(image->getRotation() + 180.0f);
    }
    components::extensions::pad(add(image).size(imageSize), 10.0f, 20.0f);
    enable();
    components::input::keyShortcuts(*this).add(keyShortcutBind);
    components::input::onActivation(*this, keyShortcutBind, [this]() {
        view::GameView* gameView = unitTable_.getWorldScreenSelectedGameView();
        if (gameView == nullptr) {
            return;
        }

        const std::vector<view::MapUnitView> allUnits = gameView->civView.getUnits();
        std::vector<view::MapUnitView> idleUnits;
        idleUnits.reserve(allUnits.size());
        for (const auto& unit : allUnits) {
            if (unit.isIdle()) {
                idleUnits.push_back(unit);
            }
        }
        if (idleUnits.empty()) {
            return;
        }

        const std::optional<view::MapUnitView> selectedUnit = unitTable_.selectedUnit();
        auto foundIt = selectedUnit.has_value()
                           ? std::find(idleUnits.begin(), idleUnits.end(), *selectedUnit)
                           : idleUnits.end();

        const view::MapUnitView* unitToSelect = nullptr;
        if (!selectedUnit.has_value() || foundIt == idleUnits.end()) {
            unitToSelect = &idleUnits.front();
        } else {
            int index = static_cast<int>(std::distance(idleUnits.begin(), foundIt));
            if (previous) {
                --index;
            } else {
                ++index;
            }
            const int idleCount = static_cast<int>(idleUnits.size());
            index += idleCount;
            index %= idleCount; // for looping
            unitToSelect = &idleUnits[static_cast<std::size_t>(index)];
        }

        if (const auto tile = unitToSelect->getTile()) {
            centerMapOn(tile->position());
        }
        unitTable_.selectUnit(*unitToSelect);
        unitTable_.setWorldScreenShouldUpdate(true);
    });
}

IdleUnitButton::IdleUnitButton(UnitTable& unitTableRef,
                               worldmap::WorldMapHolder& tileMapHolderRef,
                               bool isPrevious,
                               components::input::KeyboardBinding keyShortcutBind)
    : IdleUnitButton(unitTableRef, &tileMapHolderRef, isPrevious, keyShortcutBind) {}

void IdleUnitButton::centerMapOn(const logic::map::HexCoord& coord) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (tileMapHolder_ != nullptr && hooks.setCenterPosition) {
        hooks.setCenterPosition(*tileMapHolder_, coord);
        return;
    }
    unitTable_.setWorldScreenMapCenterPosition(coord, false, true);
}

void IdleUnitButton::enable() {
    if (image) {
        image->setColor(gdx::Color::WHITE);
    }
    setTouchable(gdx::Touchable::enabled);
}

void IdleUnitButton::disable() {
    if (image) {
        image->setColor(gdx::Color::GRAY);
    }
    setTouchable(gdx::Touchable::disabled);
}

} // namespace unciv::ui::screens::worldscreen::unit
