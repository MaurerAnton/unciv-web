#include "unciv/view/AttackableTileView.hpp"

#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CombatantView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/ForeignMapUnitView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/TileView.hpp"

#include <cstdint>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::view {

namespace {

void ensureAttackableTileViewHooksRegisteredOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { AttackableTileView::registerRuntimeHooks(); });
}

struct AttackableTileViewAutoRegistrar {
    AttackableTileViewAutoRegistrar() { AttackableTileView::registerRuntimeHooks(); }
};

[[maybe_unused]] const AttackableTileViewAutoRegistrar kAttackableTileViewAutoRegistrar{};

} // namespace

AttackableTileView::AttackableTileView(const logic::battle::AttackableTile& attackableTile,
                                       logic::civilization::Civilization& viewer,
                                       bool isSpectatorMode,
                                       GameView& gameViewRef)
    : AttackableTileView(
          attackableTile, std::addressof(viewer), isSpectatorMode, std::addressof(gameViewRef)) {}

AttackableTileView::AttackableTileView(const logic::battle::AttackableTile& attackableTile,
                                       logic::civilization::Civilization& viewer,
                                       GameView& gameViewRef)
    : AttackableTileView(attackableTile, viewer, false, gameViewRef) {}

AttackableTileView::AttackableTileView(const logic::battle::AttackableTile& attackableTile,
                                       logic::civilization::Civilization* viewer,
                                       bool isSpectatorMode,
                                       GameView* gameViewPtr)
    : GameBasedView<logic::battle::AttackableTile>(
          static_cast<logic::battle::AttackableTile*>(nullptr),
          viewer,
          isSpectatorMode,
          gameViewPtr),
      ownedAttackableTile_(std::make_shared<logic::battle::AttackableTile>(attackableTile)) {
    wrapped_ = ownedAttackableTile_.get();
    ensureAttackableTileViewHooksRegisteredOnce();
}

AttackableTileView::AttackableTileView(logic::battle::AttackableTile&& attackableTile,
                                       logic::civilization::Civilization* viewer,
                                       bool isSpectatorMode,
                                       GameView* gameViewPtr)
    : GameBasedView<logic::battle::AttackableTile>(
          static_cast<logic::battle::AttackableTile*>(nullptr),
          viewer,
          isSpectatorMode,
          gameViewPtr),
      ownedAttackableTile_(
          std::make_shared<logic::battle::AttackableTile>(std::move(attackableTile))) {
    wrapped_ = ownedAttackableTile_.get();
    ensureAttackableTileViewHooksRegisteredOnce();
}

const logic::battle::AttackableTile& AttackableTileView::requireAttackableTile() const {
    if (wrapped_ == nullptr) {
        throw std::logic_error("AttackableTileView wraps a null AttackableTile");
    }
    return *wrapped_;
}

logic::battle::AttackableTile& AttackableTileView::unwrap() {
    if (wrapped_ == nullptr) {
        throw std::logic_error("AttackableTileView wraps a null AttackableTile");
    }
    return *wrapped_;
}

const logic::battle::AttackableTile& AttackableTileView::unwrap() const {
    return requireAttackableTile();
}

bool AttackableTileView::equals(const AttackableTileView& other) const noexcept {
    if (wrapped_ == other.wrapped_) {
        return true;
    }
    if (wrapped_ == nullptr || other.wrapped_ == nullptr) {
        return false;
    }
    return wrapped_->equals(*other.wrapped_);
}

std::size_t AttackableTileView::hashCode() const noexcept {
    if (wrapped_ == nullptr) {
        return 0U;
    }
    return static_cast<std::size_t>(static_cast<std::uint32_t>(wrapped_->hashCode()));
}

TileView& AttackableTileView::getTileToAttackFrom() const {
    return getGameView().getTile(requireAttackableTile().getTileToAttackFrom());
}

TileView& AttackableTileView::getTileToAttack() const {
    return getGameView().getTile(requireAttackableTile().getTileToAttack());
}

float AttackableTileView::getMovementLeftAfterMovingToAttackTile() const noexcept {
    return wrapped_ != nullptr ? wrapped_->movementLeftAfterMovingToAttackTile : 0.0f;
}

std::shared_ptr<CombatantView> AttackableTileView::getCombatant() const {
    const auto& attackable = requireAttackableTile();
    const logic::battle::ICombatant* combatant = attackable.combatant.get();
    if (combatant == nullptr) {
        return nullptr;
    }

    if (const auto* unitCombatant =
            dynamic_cast<const logic::battle::MapUnitCombatant*>(combatant)) {
        logic::map::mapunit::MapUnit& unit = unitCombatant->getUnit();
        if (gameView != nullptr) {
            if (const auto unitView = gameView->getForeignMapUnitView(unit)) {
                return unitView->asCombatant();
            }
        }
        ForeignMapUnitView fallbackUnitView(&unit, viewerPtr(), spectatorMode, gameView);
        return std::make_shared<MapUnitCombatantView>(
            std::move(fallbackUnitView), unit, viewerPtr(), spectatorMode, gameView);
    }

    if (const auto* cityCombatant = dynamic_cast<const logic::battle::CityCombatant*>(combatant)) {
        logic::city::City& city = cityCombatant->getCity();
        if (gameView != nullptr) {
            if (const auto cityView = gameView->getForeignCityView(city)) {
                return cityView->asCombatant();
            }
        }
        ForeignCityView fallbackCityView(&city, viewerPtr(), spectatorMode, gameView);
        return std::make_shared<CityCombatantView>(
            std::move(fallbackCityView), city, viewerPtr(), spectatorMode, gameView);
    }

    return nullptr;
}

void AttackableTileView::registerRuntimeHooks() {
    {
        auto hooks = MapUnitView::getRuntimeHooks();
        bool changed = false;
        if (!hooks.createAttackableTileView) {
            hooks.createAttackableTileView =
                [](const logic::battle::AttackableTile& attackableTile,
                   logic::civilization::Civilization* viewer,
                   bool spectatorMode,
                   GameView* gameView) -> std::shared_ptr<AttackableTileView> {
                return std::make_shared<AttackableTileView>(
                    attackableTile, viewer, spectatorMode, gameView);
            };
            changed = true;
        }
        if (!hooks.unwrapAttackableTileView) {
            hooks.unwrapAttackableTileView =
                [](const AttackableTileView& view) -> const logic::battle::AttackableTile* {
                return view.unwrapPtr();
            };
            changed = true;
        }
        if (changed) {
            MapUnitView::setRuntimeHooks(std::move(hooks));
        }
    }
    {
        auto hooks = CityView::getRuntimeHooks();
        if (!hooks.unwrapAttackableTileView) {
            hooks.unwrapAttackableTileView =
                [](const AttackableTileView& view) -> const logic::battle::AttackableTile* {
                return view.unwrapPtr();
            };
            CityView::setRuntimeHooks(std::move(hooks));
        }
    }
}

} // namespace unciv::view
