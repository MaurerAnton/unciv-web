#include "unciv/view/CombatantView.hpp"

#include "unciv/logic/battle/AttackableTile.hpp"
#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/view/AttackableTileView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/TileView.hpp"

#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::view {

namespace {

void ensureCombatantViewHooksRegisteredOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { CombatantView::registerRuntimeHooks(); });
}

struct CombatantViewAutoRegistrar {
    CombatantViewAutoRegistrar() { CombatantView::registerRuntimeHooks(); }
};

[[maybe_unused]] const CombatantViewAutoRegistrar kCombatantViewAutoRegistrar{};

} // namespace

// ============================================================================
// CombatantView
// ============================================================================

CombatantView::CombatantView(std::shared_ptr<logic::battle::ICombatant> combatant,
                             logic::civilization::Civilization& viewer,
                             bool isSpectatorMode,
                             GameView& gameViewRef)
    : GameBasedView<logic::battle::ICombatant>(
          combatant.get(), std::addressof(viewer), isSpectatorMode, std::addressof(gameViewRef)),
      ownedCombatant_(std::move(combatant)) {
    ensureCombatantViewHooksRegisteredOnce();
}

CombatantView::CombatantView(std::shared_ptr<logic::battle::ICombatant> combatant,
                             logic::civilization::Civilization* viewer,
                             bool isSpectatorMode,
                             GameView* gameViewPtr)
    : GameBasedView<logic::battle::ICombatant>(
          combatant.get(), viewer, isSpectatorMode, gameViewPtr),
      ownedCombatant_(std::move(combatant)) {
    ensureCombatantViewHooksRegisteredOnce();
}

logic::battle::ICombatant& CombatantView::requireCombatant() const {
    if (wrapped_ == nullptr) {
        throw std::logic_error("CombatantView wraps a null ICombatant");
    }
    return *wrapped_;
}

logic::battle::ICombatant& CombatantView::unwrap() {
    return requireCombatant();
}

const logic::battle::ICombatant& CombatantView::unwrap() const {
    return requireCombatant();
}

ForeignCivView CombatantView::getCivInfo() const {
    logic::civilization::Civilization& civ = requireCombatant().getCivInfo();
    if (gameView != nullptr) {
        if (const auto foreignView = gameView->getForeignCivView(civ)) {
            return *foreignView;
        }
    }
    return ForeignCivView(&civ, viewerPtr(), spectatorMode, gameView);
}

TileView& CombatantView::getTile() const {
    return getGameView().getTile(requireCombatant().getTile());
}

std::string CombatantView::getCombatantName() const {
    return requireCombatant().getName();
}

int CombatantView::getHealth() const {
    return requireCombatant().getHealth();
}

int CombatantView::getMaxHealth() const {
    return requireCombatant().getMaxHealth();
}

const models::ruleset::unit::UnitType& CombatantView::getUnitType() const {
    return requireCombatant().getUnitType();
}

int CombatantView::getAttackingStrength(const CombatantView* defender) const {
    const logic::battle::ICombatant* defenderPtr =
        defender != nullptr ? unwrapPtr(defender) : nullptr;
    return requireCombatant().getAttackingStrength(defenderPtr);
}

int CombatantView::getAttackingStrength(const CombatantView& defender) const {
    return getAttackingStrength(&defender);
}

int CombatantView::getDefendingStrength(const CombatantView* attacker) const {
    const logic::battle::ICombatant* attackerPtr =
        attacker != nullptr ? unwrapPtr(attacker) : nullptr;
    return requireCombatant().getDefendingStrength(attackerPtr);
}

int CombatantView::getDefendingStrength(const CombatantView& attacker) const {
    return getDefendingStrength(&attacker);
}

bool CombatantView::isDefeated() const {
    return requireCombatant().isDefeated();
}

bool CombatantView::canAttack() const {
    return requireCombatant().canAttack();
}

models::UncivSound CombatantView::getAttackSound() const {
    return requireCombatant().getAttackSound();
}

bool CombatantView::isRanged() const {
    return requireCombatant().isRanged();
}

bool CombatantView::isCity() const {
    return requireCombatant().isCity();
}

models::Counter<std::string> CombatantView::getAttackModifiers(
    const CombatantView& defender,
    const TileView& tileToAttackFrom) const {
    return logic::battle::BattleDamage::getAttackModifiers(
        requireCombatant(), View<logic::battle::ICombatant>::unwrap(defender),
        View<logic::battle::ICombatant>::unwrap(tileToAttackFrom));
}

models::Counter<std::string> CombatantView::getDefenceModifiers(
    const CombatantView& attacker,
    const TileView& tileToAttackFrom) const {
    return logic::battle::BattleDamage::getDefenceModifiers(
        View<logic::battle::ICombatant>::unwrap(attacker), requireCombatant(),
        View<logic::battle::ICombatant>::unwrap(tileToAttackFrom));
}

float CombatantView::getFinalAttackingStrength(const CombatantView& defender,
                                               const TileView& tileToAttackFrom) const {
    return logic::battle::BattleDamage::getAttackingStrength(
        requireCombatant(), View<logic::battle::ICombatant>::unwrap(defender),
        View<logic::battle::ICombatant>::unwrap(tileToAttackFrom));
}

float CombatantView::getFinalDefendingStrength(const CombatantView& attacker,
                                               const TileView& tileToAttackFrom) const {
    return logic::battle::BattleDamage::getDefendingStrength(
        View<logic::battle::ICombatant>::unwrap(attacker), requireCombatant(),
        View<logic::battle::ICombatant>::unwrap(tileToAttackFrom));
}

int CombatantView::calculateDamageToDefender(const CombatantView& defender,
                                             const TileView& tileToAttackFrom,
                                             std::optional<float> randomnessFactor) const {
    const logic::battle::ICombatant& defenderRaw =
        View<logic::battle::ICombatant>::unwrap(defender);
    const float resolvedRandomness = randomnessFactor.value_or(
        logic::battle::BattleDamage::getRandomness(defenderRaw));
    return logic::battle::BattleDamage::calculateDamageToDefender(
        requireCombatant(), defenderRaw, View<logic::battle::ICombatant>::unwrap(tileToAttackFrom),
        resolvedRandomness);
}

int CombatantView::calculateDamageToDefender(const CombatantView& defender,
                                             std::optional<float> randomnessFactor) const {
    return calculateDamageToDefender(defender, defender.getTile(), randomnessFactor);
}

int CombatantView::calculateDamageToAttacker(const CombatantView& defender,
                                             const TileView& tileToAttackFrom,
                                             std::optional<float> randomnessFactor) const {
    const logic::battle::ICombatant& attackerRaw = requireCombatant();
    const float resolvedRandomness = randomnessFactor.value_or(
        logic::battle::BattleDamage::getRandomness(attackerRaw));
    return logic::battle::BattleDamage::calculateDamageToAttacker(
        attackerRaw, View<logic::battle::ICombatant>::unwrap(defender),
        View<logic::battle::ICombatant>::unwrap(tileToAttackFrom), resolvedRandomness);
}

int CombatantView::calculateDamageToAttacker(const CombatantView& defender,
                                             std::optional<float> randomnessFactor) const {
    return calculateDamageToAttacker(defender, defender.getTile(), randomnessFactor);
}

void CombatantView::registerRuntimeHooks() {
    {
        auto hooks = ForeignMapUnitView::getRuntimeHooks();
        if (!hooks.createMapUnitCombatantView) {
            hooks.createMapUnitCombatantView =
                [](const ForeignMapUnitView& unitView,
                   logic::map::mapunit::MapUnit& unit,
                   logic::civilization::Civilization* viewer,
                   bool spectatorMode,
                   GameView* gameView) -> std::shared_ptr<MapUnitCombatantView> {
                return std::make_shared<MapUnitCombatantView>(
                    unitView, unit, viewer, spectatorMode, gameView);
            };
            ForeignMapUnitView::setRuntimeHooks(std::move(hooks));
        }
    }
    {
        auto hooks = ForeignCityView::getRuntimeHooks();
        if (!hooks.createCityCombatantView) {
            hooks.createCityCombatantView =
                [](const ForeignCityView& cityView,
                   logic::city::City& city,
                   logic::civilization::Civilization* viewer,
                   bool spectatorMode,
                   GameView* gameView) -> std::shared_ptr<CityCombatantView> {
                return std::make_shared<CityCombatantView>(
                    cityView, city, viewer, spectatorMode, gameView);
            };
            ForeignCityView::setRuntimeHooks(std::move(hooks));
        }
    }
}

// ============================================================================
// MapUnitCombatantView
// ============================================================================

MapUnitCombatantView::MapUnitCombatantView(ForeignMapUnitView unitView,
                                           logic::map::mapunit::MapUnit& unit,
                                           logic::civilization::Civilization& viewer,
                                           bool isSpectatorMode,
                                           GameView& gameViewRef)
    : CombatantView(std::make_shared<logic::battle::MapUnitCombatant>(unit),
                    viewer,
                    isSpectatorMode,
                    gameViewRef),
      unitView_(std::move(unitView)),
      unit_(std::addressof(unit)) {}

MapUnitCombatantView::MapUnitCombatantView(ForeignMapUnitView unitView,
                                           logic::map::mapunit::MapUnit& unit,
                                           logic::civilization::Civilization& viewer,
                                           GameView& gameViewRef)
    : MapUnitCombatantView(std::move(unitView), unit, viewer, false, gameViewRef) {}

MapUnitCombatantView::MapUnitCombatantView(ForeignMapUnitView unitView,
                                           logic::map::mapunit::MapUnit& unit,
                                           logic::civilization::Civilization* viewer,
                                           bool isSpectatorMode,
                                           GameView* gameViewPtr)
    : CombatantView(std::make_shared<logic::battle::MapUnitCombatant>(unit),
                    viewer,
                    isSpectatorMode,
                    gameViewPtr),
      unitView_(std::move(unitView)),
      unit_(std::addressof(unit)) {}

bool MapUnitCombatantView::hasUnique(models::ruleset::unique::UniqueType uniqueType) const {
    return unitView_.hasUnique(uniqueType);
}

std::pair<int, int> MapUnitCombatantView::getExtraRangedAttackBonusDamage(
    const CombatantView& defender,
    const TileView& tileToAttackFrom) const {
    if (unit_ == nullptr) {
        throw std::logic_error("MapUnitCombatantView::unit is null");
    }
    return logic::battle::BattleDamage::getExtraRangedAttackBonusDamage(
        logic::battle::MapUnitCombatant(*unit_),
        View<logic::battle::ICombatant>::unwrap(defender),
        View<logic::battle::ICombatant>::unwrap(tileToAttackFrom));
}

// ============================================================================
// CityCombatantView
// ============================================================================

CityCombatantView::CityCombatantView(ForeignCityView cityView,
                                     logic::city::City& city,
                                     logic::civilization::Civilization& viewer,
                                     bool isSpectatorMode,
                                     GameView& gameViewRef)
    : CombatantView(std::make_shared<logic::battle::CityCombatant>(city),
                    viewer,
                    isSpectatorMode,
                    gameViewRef),
      cityView_(std::move(cityView)),
      city_(std::addressof(city)) {}

CityCombatantView::CityCombatantView(ForeignCityView cityView,
                                     logic::city::City& city,
                                     logic::civilization::Civilization& viewer,
                                     GameView& gameViewRef)
    : CityCombatantView(std::move(cityView), city, viewer, false, gameViewRef) {}

CityCombatantView::CityCombatantView(ForeignCityView cityView,
                                     logic::city::City& city,
                                     logic::civilization::Civilization* viewer,
                                     bool isSpectatorMode,
                                     GameView* gameViewPtr)
    : CombatantView(std::make_shared<logic::battle::CityCombatant>(city),
                    viewer,
                    isSpectatorMode,
                    gameViewPtr),
      cityView_(std::move(cityView)),
      city_(std::addressof(city)) {}

AttackableTileView CityCombatantView::buildBombardAttackableTile(
    const TileView& toTile,
    const CombatantView& defender) const {
    logic::map::tile::Tile& centerTile = cityView_.unwrap().getCenterTile();
    logic::map::tile::Tile& targetTile = View<logic::battle::ICombatant>::unwrap(toTile);
    std::shared_ptr<logic::battle::ICombatant> defenderCombatant = defender.unwrapShared();
    if (!defenderCombatant) {
        // Non-owning aliasing shared_ptr fallback if a CombatantView wraps an external instance.
        defenderCombatant = std::shared_ptr<logic::battle::ICombatant>(
            std::shared_ptr<void>{}, const_cast<logic::battle::ICombatant*>(&defender.unwrap()));
    }
    logic::battle::AttackableTile rawAttackable(
        centerTile, targetTile, 0.0f, std::move(defenderCombatant));
    return AttackableTileView(
        std::move(rawAttackable), viewerPtr(), spectatorMode, gameView);
}

} // namespace unciv::view
