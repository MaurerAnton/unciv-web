#include "unciv/view/ForeignMapUnitView.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <functional>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::view {

namespace {

std::mutex& foreignMapUnitViewHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ForeignMapUnitView::RuntimeHooks& foreignMapUnitViewHooksSlot() {
    static ForeignMapUnitView::RuntimeHooks hooks;
    return hooks;
}

ForeignMapUnitView::RuntimeHooks currentForeignMapUnitViewHooks() {
    std::lock_guard<std::mutex> lock(foreignMapUnitViewHooksMutex());
    return foreignMapUnitViewHooksSlot();
}

ForeignCivView wrapForeignCiv(GameView* gameView,
                              logic::civilization::Civilization& civ,
                              logic::civilization::Civilization* viewer,
                              bool spectatorMode) {
    const auto hooks = currentForeignMapUnitViewHooks();
    if (hooks.getForeignCivView) {
        return hooks.getForeignCivView(gameView, civ, viewer, spectatorMode);
    }
    const auto civHooks = ForeignCivView::getRuntimeHooks();
    if (civHooks.getForeignCivView) {
        return civHooks.getForeignCivView(gameView, civ, viewer, spectatorMode);
    }
    return ForeignCivView(&civ, viewer, spectatorMode, gameView);
}

MapUnitView wrapMapUnit(GameView* gameView,
                        logic::map::mapunit::MapUnit& unit,
                        logic::civilization::Civilization* viewer,
                        bool spectatorMode) {
    const auto hooks = currentForeignMapUnitViewHooks();
    if (hooks.getMapUnitView) {
        return hooks.getMapUnitView(gameView, unit, viewer, spectatorMode);
    }
    const auto unitHooks = MapUnitView::getRuntimeHooks();
    if (unitHooks.getMapUnitView) {
        return unitHooks.getMapUnitView(gameView, unit, viewer, spectatorMode);
    }
    const auto civHooks = CivView::getRuntimeHooks();
    if (civHooks.getMapUnitView) {
        return civHooks.getMapUnitView(gameView, unit, viewer, spectatorMode);
    }
    return MapUnitView(&unit, viewer, spectatorMode, gameView);
}

std::shared_ptr<TileView> wrapTile(GameView* gameView,
                                   logic::map::tile::Tile& tile,
                                   logic::civilization::Civilization* viewer,
                                   bool spectatorMode) {
    const auto hooks = currentForeignMapUnitViewHooks();
    if (hooks.getTileView) {
        return hooks.getTileView(gameView, tile, viewer, spectatorMode);
    }
    const auto unitHooks = MapUnitView::getRuntimeHooks();
    if (unitHooks.getTileView) {
        return unitHooks.getTileView(gameView, tile, viewer, spectatorMode);
    }
    const auto foreignCityHooks = ForeignCityView::getRuntimeHooks();
    if (foreignCityHooks.getTileView) {
        return foreignCityHooks.getTileView(gameView, tile, viewer, spectatorMode);
    }
    const auto cityHooks = CityView::getRuntimeHooks();
    if (cityHooks.getTileView) {
        return cityHooks.getTileView(gameView, tile, viewer, spectatorMode);
    }
    throw std::logic_error("ForeignMapUnitView::RuntimeHooks::getTileView is not registered");
}

} // namespace

// ============================================================================
// Lifecycle & base contract
// ============================================================================

ForeignMapUnitView::ForeignMapUnitView(logic::map::mapunit::MapUnit& unit,
                                       logic::civilization::Civilization& viewer,
                                       bool spectatorMode,
                                       GameView* gameView)
    : unit_(&unit), viewer_(&viewer), spectatorMode_(spectatorMode), gameView_(gameView) {}

ForeignMapUnitView::ForeignMapUnitView(logic::map::mapunit::MapUnit* unit,
                                       logic::civilization::Civilization* viewer,
                                       bool spectatorMode,
                                       GameView* gameView)
    : unit_(unit), viewer_(viewer), spectatorMode_(spectatorMode), gameView_(gameView) {}

logic::map::mapunit::MapUnit& ForeignMapUnitView::requireUnit() const {
    if (unit_ == nullptr) {
        throw std::logic_error("ForeignMapUnitView has a null MapUnit pointer");
    }
    return *unit_;
}

logic::civilization::Civilization& ForeignMapUnitView::requireUnitCiv() const {
    return requireUnit().getCiv();
}

logic::civilization::Civilization& ForeignMapUnitView::requireViewer() const {
    if (viewer_ == nullptr) {
        throw std::logic_error("ForeignMapUnitView has a null viewer Civilization pointer");
    }
    return *viewer_;
}

logic::civilization::Civilization& ForeignMapUnitView::owner() {
    return requireUnitCiv();
}

const logic::civilization::Civilization& ForeignMapUnitView::owner() const {
    return requireUnitCiv();
}

bool ForeignMapUnitView::isOwnedByViewer() const noexcept {
    return unit_ != nullptr && unit_->civ != nullptr && unit_->civ == viewer_;
}

logic::map::mapunit::MapUnit& ForeignMapUnitView::unwrap() {
    return requireUnit();
}

const logic::map::mapunit::MapUnit& ForeignMapUnitView::unwrap() const {
    return requireUnit();
}

std::size_t ForeignMapUnitView::hashCode() const noexcept {
    return std::hash<const logic::map::mapunit::MapUnit*>{}(unit_);
}

// ============================================================================
// Properties
// ============================================================================

const std::string& ForeignMapUnitView::name() const {
    return requireUnit().name;
}

const std::string& ForeignMapUnitView::civName() const {
    return requireUnitCiv().civName;
}

int ForeignMapUnitView::unitHealth() const {
    return requireUnit().health;
}

int ForeignMapUnitView::religiousStrengthLost() const {
    return requireUnit().religiousStrengthLost;
}

const std::optional<std::string>& ForeignMapUnitView::religion() const {
    return requireUnit().religion;
}

int ForeignMapUnitView::id() const {
    return requireUnit().id;
}

const std::optional<std::string>& ForeignMapUnitView::instanceName() const {
    return requireUnit().instanceName;
}

float ForeignMapUnitView::currentMovement() const {
    return requireUnit().currentMovement;
}

int ForeignMapUnitView::attacksThisTurn() const {
    return requireUnit().attacksThisTurn;
}

// ============================================================================
// Navigation
// ============================================================================

logic::map::mapunit::MapUnit& ForeignMapUnitView::getUnit() {
    return requireUnit();
}

const logic::map::mapunit::MapUnit& ForeignMapUnitView::getUnit() const {
    return requireUnit();
}

ForeignCivView ForeignMapUnitView::foreignCiv() const {
    return wrapForeignCiv(gameView_, requireUnitCiv(), viewer_, spectatorMode_);
}

ForeignCivView ForeignMapUnitView::civ() const {
    return foreignCiv();
}

std::optional<ForeignCivView> ForeignMapUnitView::getOriginalOwningCiv() const {
    auto* origCiv = requireUnit().originalOwningCiv();
    if (origCiv == nullptr) {
        return std::nullopt;
    }
    return wrapForeignCiv(gameView_, *origCiv, viewer_, spectatorMode_);
}

std::optional<MapUnitView> ForeignMapUnitView::tryGetMapUnitView() const {
    auto& unit = requireUnit();
    const auto& viewerCiv = requireViewer();
    if (unit.civ != viewer_ && !viewerCiv.isSpectator) {
        return std::nullopt;
    }
    return wrapMapUnit(gameView_, unit, viewer_, spectatorMode_);
}

std::shared_ptr<TileView> ForeignMapUnitView::getTile() const {
    return wrapTile(gameView_, requireUnit().getTile(), viewer_, spectatorMode_);
}

std::shared_ptr<MapUnitCombatantView> ForeignMapUnitView::asCombatant() const {
    const auto hooks = currentForeignMapUnitViewHooks();
    if (!hooks.createMapUnitCombatantView) {
        throw std::logic_error(
            "ForeignMapUnitView::RuntimeHooks::createMapUnitCombatantView is not registered");
    }
    return hooks.createMapUnitCombatantView(
        *this, requireUnit(), viewer_, spectatorMode_, gameView_);
}

// ============================================================================
// Data retrieval
// ============================================================================

bool ForeignMapUnitView::canAttack() const {
    return requireUnit().canAttack();
}

bool ForeignMapUnitView::isEmbarked() const {
    return requireUnit().isEmbarked();
}

std::string ForeignMapUnitView::displayName() const {
    return requireUnit().displayName();
}

bool ForeignMapUnitView::isTransportTypeOf(const ForeignMapUnitView& other) const {
    return requireUnit().isTransportTypeOf(other.requireUnit());
}

const models::ruleset::unit::BaseUnit& ForeignMapUnitView::getBaseUnit() const {
    return requireUnit().getBaseUnit();
}

int ForeignMapUnitView::getRange() const {
    return requireUnit().getRange();
}

int ForeignMapUnitView::getMaxMovement() const {
    return requireUnit().getMaxMovement();
}

int ForeignMapUnitView::getInterceptionRange() const {
    return requireUnit().getInterceptionRange();
}

const gdx::OrderedMap<std::string, logic::map::mapunit::MapUnit::UnitStatus>&
ForeignMapUnitView::getStatusMap() const {
    return requireUnit().statusMap;
}

const std::vector<logic::map::mapunit::MapUnit::UnitMovementMemory>&
ForeignMapUnitView::getMovementMemories() const {
    return requireUnit().movementMemories;
}

logic::map::mapunit::UnitMovementMemoryType ForeignMapUnitView::getMostRecentMoveType() const {
    return requireUnit().mostRecentMoveType;
}

bool ForeignMapUnitView::hasUnique(models::ruleset::unique::UniqueType uniqueType,
                                   bool ignoreConditionals) const {
    const auto& unit = requireUnit();
    if (ignoreConditionals) {
        return unit.hasUnique(uniqueType,
                              models::ruleset::unique::GameContext::ignoreConditionalsContext());
    }
    return unit.hasUnique(uniqueType);
}

std::vector<const models::ruleset::unique::Unique*> ForeignMapUnitView::getMatchingUniques(
    models::ruleset::unique::UniqueType uniqueType,
    bool ignoreConditionals) const {
    const auto& unit = requireUnit();
    if (ignoreConditionals) {
        return unit.getMatchingUniques(
            uniqueType, models::ruleset::unique::GameContext::ignoreConditionalsContext());
    }
    return unit.getMatchingUniques(uniqueType);
}

bool ForeignMapUnitView::hasReachedMaxXPFromBarbarians() const {
    const auto& unit = requireUnit();
    const auto& civ = requireUnitCiv();
    const models::ruleset::Ruleset* ruleset =
        (civ.gameInfo != nullptr) ? &civ.gameInfo->ruleset : unit.getRulesetOrNull();
    const int maxXp =
        (ruleset != nullptr) ? ruleset->modOptions.constants.maxXPfromBarbarians : 30;
    return unit.promotions.totalXpProduced() >= maxXp;
}

// ============================================================================
// Rendering (icons/flags)
// ============================================================================

bool ForeignMapUnitView::isIdle() const {
    return requireUnit().isIdle();
}

bool ForeignMapUnitView::isFortified() const {
    return requireUnit().isFortified();
}

bool ForeignMapUnitView::isGuarding() const {
    return requireUnit().isGuarding();
}

// ============================================================================
// Convenience helpers (methods + free functions mirroring Kotlin extensions)
// ============================================================================

std::string ForeignMapUnitView::shortDisplayName() const {
    return unciv::view::shortDisplayName(*this);
}

bool ForeignMapUnitView::isAirUnit() const {
    return unciv::view::isAirUnit(*this);
}

bool ForeignMapUnitView::isCivilian() const {
    return unciv::view::isCivilian(*this);
}

bool ForeignMapUnitView::isMilitary() const {
    return unciv::view::isMilitary(*this);
}

bool ForeignMapUnitView::hasMovement() const {
    return unciv::view::hasMovement(*this);
}

std::string shortDisplayName(const ForeignMapUnitView& unitView) {
    const auto& inst = unitView.instanceName();
    if (inst.has_value()) {
        return "[" + *inst + "]";
    }
    return "[" + unitView.name() + "]";
}

bool isAirUnit(const ForeignMapUnitView& unitView) {
    return unitView.getBaseUnit().isAirUnit();
}

bool isCivilian(const ForeignMapUnitView& unitView) {
    return unitView.getBaseUnit().isCivilian();
}

bool isMilitary(const ForeignMapUnitView& unitView) {
    return unitView.getBaseUnit().isMilitary();
}

bool hasMovement(const ForeignMapUnitView& unitView) {
    return unitView.currentMovement() > 0.0f;
}

// ============================================================================
// RuntimeHooks
// ============================================================================

void ForeignMapUnitView::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(foreignMapUnitViewHooksMutex());
    foreignMapUnitViewHooksSlot() = std::move(hooks);
}

ForeignMapUnitView::RuntimeHooks ForeignMapUnitView::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(foreignMapUnitViewHooksMutex());
    return foreignMapUnitViewHooksSlot();
}

void ForeignMapUnitView::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(foreignMapUnitViewHooksMutex());
    foreignMapUnitViewHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::view
