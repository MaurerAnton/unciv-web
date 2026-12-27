#include "unciv/view/MapUnitView.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/civilization/NextTurnAutomation.hpp"
#include "unciv/logic/automation/civilization/ThreatManager.hpp"
#include "unciv/logic/battle/AirInterception.hpp"
#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/battle/Nuke.hpp"
#include "unciv/logic/battle/TargetHelper.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/map/MapPathing.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActions.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsFromUniques.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsPillage.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/utils/Randomness.hpp"
#include "unciv/view/CityConstructionsView.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/ForeignCivView.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::view {

namespace {

std::mutex& mapUnitViewHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapUnitView::RuntimeHooks& mapUnitViewHooksSlot() {
    static MapUnitView::RuntimeHooks hooks;
    return hooks;
}

MapUnitView::RuntimeHooks currentMapUnitViewHooks() {
    std::lock_guard<std::mutex> lock(mapUnitViewHooksMutex());
    return mapUnitViewHooksSlot();
}

logic::map::mapunit::actions::UnitActionType toActionEnum(models::UnitActionType type) noexcept {
    return static_cast<logic::map::mapunit::actions::UnitActionType>(static_cast<int>(type));
}

models::UnitActionType fromActionEnum(
    logic::map::mapunit::actions::UnitActionType type) noexcept {
    return static_cast<models::UnitActionType>(static_cast<int>(type));
}

std::optional<models::UnitActionConfirmation> convertConfirmation(
    const std::optional<logic::map::mapunit::actions::UnitActionConfirmation>& confirmation) {
    if (!confirmation.has_value()) {
        return std::nullopt;
    }
    return models::UnitActionConfirmation(confirmation->question, confirmation->confirmText);
}

CivView wrapCiv(GameView* gameView,
                logic::civilization::Civilization& civ,
                logic::civilization::Civilization* viewer,
                bool spectatorMode) {
    const auto hooks = currentMapUnitViewHooks();
    if (hooks.getCivView) {
        return hooks.getCivView(gameView, civ, viewer, spectatorMode);
    }
    const auto foreignCityHooks = ForeignCityView::getRuntimeHooks();
    if (foreignCityHooks.getCivView) {
        return foreignCityHooks.getCivView(gameView, civ, viewer, spectatorMode);
    }
    return CivView(&civ, viewer, spectatorMode, gameView);
}

MapUnitView wrapMapUnit(GameView* gameView,
                        logic::map::mapunit::MapUnit& unit,
                        logic::civilization::Civilization* viewer,
                        bool spectatorMode) {
    const auto hooks = currentMapUnitViewHooks();
    if (hooks.getMapUnitView) {
        return hooks.getMapUnitView(gameView, unit, viewer, spectatorMode);
    }
    const auto foreignUnitHooks = ForeignMapUnitView::getRuntimeHooks();
    if (foreignUnitHooks.getMapUnitView) {
        return foreignUnitHooks.getMapUnitView(gameView, unit, viewer, spectatorMode);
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
    const auto hooks = currentMapUnitViewHooks();
    if (hooks.getTileView) {
        return hooks.getTileView(gameView, tile, viewer, spectatorMode);
    }
    const auto foreignUnitHooks = ForeignMapUnitView::getRuntimeHooks();
    if (foreignUnitHooks.getTileView) {
        return foreignUnitHooks.getTileView(gameView, tile, viewer, spectatorMode);
    }
    const auto foreignCityHooks = ForeignCityView::getRuntimeHooks();
    if (foreignCityHooks.getTileView) {
        return foreignCityHooks.getTileView(gameView, tile, viewer, spectatorMode);
    }
    const auto cityHooks = CityView::getRuntimeHooks();
    if (cityHooks.getTileView) {
        return cityHooks.getTileView(gameView, tile, viewer, spectatorMode);
    }
    throw std::logic_error("MapUnitView::RuntimeHooks::getTileView is not registered");
}

logic::map::tile::Tile* tryUnwrapTile(const TileView& tileView) {
    const auto hooks = currentMapUnitViewHooks();
    if (hooks.unwrapTileView) {
        if (auto* tile = hooks.unwrapTileView(tileView); tile != nullptr) {
            return tile;
        }
    }
    const auto cityHooks = CityView::getRuntimeHooks();
    if (cityHooks.unwrapTileView) {
        if (auto* tile = cityHooks.unwrapTileView(tileView); tile != nullptr) {
            return tile;
        }
    }
    const auto ccHooks = CityConstructionsView::getRuntimeHooks();
    if (ccHooks.unwrapTileView) {
        if (auto* tile = ccHooks.unwrapTileView(tileView); tile != nullptr) {
            return tile;
        }
    }
    const auto civHooks = CivView::getRuntimeHooks();
    if (civHooks.unwrapTileView) {
        if (const auto* tile = civHooks.unwrapTileView(tileView); tile != nullptr) {
            return const_cast<logic::map::tile::Tile*>(tile);
        }
    }
    const auto autoHooks = logic::automation::Automation::getRuntimeHooks();
    if (autoHooks.getTileViewTile) {
        if (const auto* tile = autoHooks.getTileViewTile(tileView); tile != nullptr) {
            return const_cast<logic::map::tile::Tile*>(tile);
        }
    }
    const auto threatHooks = logic::automation::civilization::ThreatManager::getRuntimeHooks();
    if (threatHooks.getTileViewTile) {
        if (const auto* tile = threatHooks.getTileViewTile(tileView); tile != nullptr) {
            return const_cast<logic::map::tile::Tile*>(tile);
        }
    }
    return nullptr;
}

logic::map::tile::Tile& requireUnwrappedTile(const TileView& tileView) {
    if (auto* tile = tryUnwrapTile(tileView); tile != nullptr) {
        return *tile;
    }
    throw std::logic_error("MapUnitView::RuntimeHooks::unwrapTileView is not registered");
}

logic::map::HexCoord resolveTileViewPosition(const TileView& tileView) {
    const auto hooks = currentMapUnitViewHooks();
    if (hooks.getTileViewPosition) {
        return hooks.getTileViewPosition(tileView);
    }
    const auto foreignCityHooks = ForeignCityView::getRuntimeHooks();
    if (foreignCityHooks.getTileViewPosition) {
        return foreignCityHooks.getTileViewPosition(tileView);
    }
    return requireUnwrappedTile(tileView).position;
}

const logic::battle::AttackableTile& requireUnwrappedAttackableTile(
    const AttackableTileView& attackableTileView) {
    const auto hooks = currentMapUnitViewHooks();
    if (hooks.unwrapAttackableTileView) {
        if (const auto* attackable = hooks.unwrapAttackableTileView(attackableTileView);
            attackable != nullptr) {
            return *attackable;
        }
    }
    const auto cityHooks = CityView::getRuntimeHooks();
    if (cityHooks.unwrapAttackableTileView) {
        if (const auto* attackable = cityHooks.unwrapAttackableTileView(attackableTileView);
            attackable != nullptr) {
            return *attackable;
        }
    }
    throw std::logic_error("MapUnitView::RuntimeHooks::unwrapAttackableTileView is not registered");
}

/**
 * Invokes [fn] with the unit's live `UnitMovement` implementation.
 * If `MapUnit::movement.getImpl()` is null (e.g., before `UnitMovement::registerRuntimeHooks`),
 * binds a temporary `UnitMovement` directly to [unit] so pathfinding and movement always work.
 */
template <typename Fn>
decltype(auto) withUnitMovement(logic::map::mapunit::MapUnit& unit, Fn&& fn) {
    if (auto* impl = unit.movement.getImpl(); impl != nullptr) {
        return std::forward<Fn>(fn)(*impl);
    }
    logic::map::mapunit::movement::UnitMovement localMovement(unit);
    return std::forward<Fn>(fn)(localMovement);
}

} // namespace

// ============================================================================
// UnitActionView JSON serialization
// ============================================================================

nlohmann::json UnitActionView::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["type"] = models::UnitActionTypeUtil::toJson(type);
    if (id.has_value()) {
        j["id"] = *id;
    } else {
        j["id"] = nullptr;
    }
    j["available"] = available;
    j["title"] = title;
    j["isCurrentAction"] = isCurrentAction;
    if (confirmation.has_value()) {
        j["confirmation"] = confirmation->toJson();
    } else {
        j["confirmation"] = nullptr;
    }
    if (priority.has_value()) {
        j["priority"] = *priority;
    } else {
        j["priority"] = nullptr;
    }
    return j;
}

UnitActionView UnitActionView::fromJson(const nlohmann::json& j) {
    UnitActionView result;
    if (j.contains("type") && !j["type"].is_null()) {
        result.type = models::UnitActionTypeUtil::fromJson(j["type"]);
    }
    if (j.contains("id") && j["id"].is_string()) {
        result.id = j["id"].get<std::string>();
    }
    if (j.contains("available") && j["available"].is_boolean()) {
        result.available = j["available"].get<bool>();
    }
    if (j.contains("title") && j["title"].is_string()) {
        result.title = j["title"].get<std::string>();
    }
    if (j.contains("isCurrentAction") && j["isCurrentAction"].is_boolean()) {
        result.isCurrentAction = j["isCurrentAction"].get<bool>();
    }
    if (j.contains("confirmation") && j["confirmation"].is_object()) {
        result.confirmation = models::UnitActionConfirmation::fromJson(j["confirmation"]);
    }
    if (j.contains("priority") && j["priority"].is_number()) {
        result.priority = j["priority"].get<float>();
    }
    return result;
}

void to_json(nlohmann::json& j, const UnitActionView& action) {
    j = action.toJson();
}

void from_json(const nlohmann::json& j, UnitActionView& action) {
    action = UnitActionView::fromJson(j);
}

// ============================================================================
// MapUnitView lifecycle
// ============================================================================

MapUnitView::MapUnitView(logic::map::mapunit::MapUnit& unit,
                         logic::civilization::Civilization& viewer,
                         bool spectatorMode,
                         GameView* gameView)
    : ForeignMapUnitView(unit, viewer, spectatorMode, gameView) {}

MapUnitView::MapUnitView(logic::map::mapunit::MapUnit* unit,
                         logic::civilization::Civilization* viewer,
                         bool spectatorMode,
                         GameView* gameView)
    : ForeignMapUnitView(unit, viewer, spectatorMode, gameView) {}

// ============================================================================
// Properties & promotions
// ============================================================================

bool MapUnitView::due() const {
    return requireUnit().due;
}

int MapUnitView::xp() const {
    return requireUnit().promotions.XP;
}

bool MapUnitView::isDestroyed() const {
    return requireUnit().isDestroyed;
}

int MapUnitView::xpForNextPromotion() const {
    return requireUnit().promotions.xpForNextPromotion();
}

bool MapUnitView::canBePromoted() const {
    return requireUnit().promotions.canBePromoted();
}

const gdx::OrderedSet<std::string>& MapUnitView::getPromotionNames() const {
    return requireUnit().promotions.promotions;
}

std::vector<const models::ruleset::unit::Promotion*> MapUnitView::getPromotions() const {
    return requireUnit().promotions.getPromotions(true);
}

std::vector<logic::map::mapunit::PossibleUpgrade> MapUnitView::getPossibleUpgrades() const {
    return requireUnit().upgrade.getUpgradesOfKind(false);
}

bool MapUnitView::canUpgradeTo(const models::ruleset::unit::BaseUnit& baseUnit) const {
    const auto& unit = requireUnit();
    for (const auto& candidate : getPossibleUpgrades()) {
        if (candidate.upgradedUnit != nullptr && *candidate.upgradedUnit == baseUnit &&
            unit.upgrade.canPerformUpgrade(candidate, false)) {
            return true;
        }
    }
    return false;
}

bool MapUnitView::tryUpgradeTo(const models::ruleset::unit::BaseUnit& baseUnit) {
    auto& unit = requireUnit();
    for (const auto& candidate : getPossibleUpgrades()) {
        if (candidate.upgradedUnit != nullptr && *candidate.upgradedUnit == baseUnit &&
            unit.upgrade.canPerformUpgrade(candidate, false)) {
            unit.upgrade.performUpgrade(candidate, false);
            return true;
        }
    }
    return false;
}

std::vector<logic::map::mapunit::AvailablePromotion> MapUnitView::getAvailablePromotions() const {
    return requireUnit().promotions.getPromotionTreeCandidates();
}

int MapUnitView::numberOfPromotions() const {
    return requireUnit().promotions.numberOfPromotions;
}

bool MapUnitView::canIntercept() const {
    return requireUnit().canIntercept();
}

bool MapUnitView::canAffordPromotions(int count) const {
    return requireUnit().promotions.canAffordPromotions(count);
}

bool MapUnitView::canSaveDefaultPromotions() const {
    const auto& unit = requireUnit();
    if (unit.currentTile == nullptr) {
        return false;
    }
    const auto* city = unit.currentTile->getCity();
    if (city == nullptr) {
        return false;
    }
    return city->civ == unit.civ && !city->isPuppet;
}

// ============================================================================
// Navigation
// ============================================================================

CivView MapUnitView::civ() const {
    return wrapCiv(gameView_, requireUnitCiv(), viewer_, spectatorMode_);
}

ForeignCivView MapUnitView::foreignCiv() const {
    return civ();
}

std::optional<MapUnitView> MapUnitView::getOtherEscortUnit() const {
    auto* other = requireUnit().getOtherEscortUnit();
    if (other == nullptr) {
        return std::nullopt;
    }
    return wrapMapUnit(gameView_, *other, viewer_, spectatorMode_);
}

std::string MapUnitView::getMovementString() const {
    return requireUnit().getMovementString();
}

std::shared_ptr<TileView> MapUnitView::getMovementDestination() const {
    return wrapTile(gameView_, requireUnit().getMovementDestination(), viewer_, spectatorMode_);
}

const std::optional<std::string>& MapUnitView::action() const {
    return requireUnit().action;
}

bool MapUnitView::isEscorting() const {
    return requireUnit().isEscorting();
}

bool MapUnitView::isAutomated() const {
    return requireUnit().isAutomated();
}

bool MapUnitView::canBuildImprovement(const models::ruleset::tile::TileImprovement& improvement,
                                      const TileView* tile) const {
    const auto& unit = requireUnit();
    if (tile == nullptr) {
        return unit.canBuildImprovement(improvement);
    }
    return unit.canBuildImprovement(improvement, requireUnwrappedTile(*tile));
}

bool MapUnitView::canBuildImprovement(const models::ruleset::tile::TileImprovement& improvement,
                                      const TileView& tile) const {
    return requireUnit().canBuildImprovement(improvement, requireUnwrappedTile(tile));
}

int MapUnitView::getRepairTurns() const {
    return logic::map::mapunit::actions::UnitActionsFromUniques::getRepairTurns(requireUnit());
}

int MapUnitView::getTurnsToBuild(
    const models::ruleset::tile::TileImprovement& improvement) const {
    return improvement.getTurnsToBuild(requireUnitCiv(), requireUnit());
}

models::Counter<std::string> MapUnitView::getStockpiledResourceRequirements(
    const models::ruleset::tile::TileImprovement& improvement) const {
    return improvement.getStockpiledResourceRequirements(requireUnit().cache.state);
}

bool MapUnitView::hasDisappeared() const {
    const auto& unit = requireUnit();
    const auto unitsOnTile = unit.getTile().getUnits();
    return std::find(unitsOnTile.begin(), unitsOnTile.end(), &unit) == unitsOnTile.end();
}

// ============================================================================
// Movement & pathfinding queries
// ============================================================================

std::shared_ptr<TileView> MapUnitView::getTileToMoveToThisTurn(
    const TileView& targetTileView) const {
    auto& targetTile = requireUnwrappedTile(targetTileView);
    auto& nextTile = withUnitMovement(
        requireUnit(),
        [&targetTile](logic::map::mapunit::movement::UnitMovement& movement)
            -> logic::map::tile::Tile& {
            return movement.getTileToMoveToThisTurn(targetTile);
        });
    return wrapTile(gameView_, nextTile, viewer_, spectatorMode_);
}

gdx::OrderedMap<std::shared_ptr<TileView>, float> MapUnitView::getDistanceToTiles(
    const TileView* startingTile,
    std::optional<float> movementBudget) const {
    auto& unit = requireUnit();
    const auto paths = withUnitMovement(
        unit,
        [&unit, startingTile, movementBudget](
            logic::map::mapunit::movement::UnitMovement& movement) {
            if (startingTile != nullptr || movementBudget.has_value()) {
                const logic::map::HexCoord originPos =
                    (startingTile != nullptr) ? requireUnwrappedTile(*startingTile).position
                                              : unit.getTile().position;
                const float budget =
                    movementBudget.has_value() ? *movementBudget : unit.currentMovement;
                return movement.getMovementToTilesAtPosition(originPos, budget);
            }
            return movement.getDistanceToTiles();
        });

    gdx::OrderedMap<std::shared_ptr<TileView>, float> result;
    for (const auto& [tilePtr, entry] : paths) {
        if (tilePtr != nullptr) {
            result[wrapTile(gameView_, *tilePtr, viewer_, spectatorMode_)] = entry.totalMovement;
        }
    }
    return result;
}

std::vector<std::shared_ptr<TileView>> MapUnitView::getPathToTile(const TileView& tileView) const {
    auto& targetTile = requireUnwrappedTile(tileView);
    const auto rawPath = withUnitMovement(
        requireUnit(),
        [&targetTile](logic::map::mapunit::movement::UnitMovement& movement) {
            return movement.getDistanceToTiles().getPathToTile(targetTile);
        });
    std::vector<std::shared_ptr<TileView>> result;
    result.reserve(rawPath.size());
    for (auto* tile : rawPath) {
        if (tile != nullptr) {
            result.push_back(wrapTile(gameView_, *tile, viewer_, spectatorMode_));
        }
    }
    return result;
}

std::optional<std::vector<std::shared_ptr<TileView>>> MapUnitView::getRoadPath(
    const TileView& tileView) const {
    auto& targetTile = requireUnwrappedTile(tileView);
    const auto rawPath = withUnitMovement(
        requireUnit(),
        [&targetTile](logic::map::mapunit::movement::UnitMovement& movement) {
            return movement.getRoadPath(targetTile);
        });
    if (!rawPath.has_value()) {
        return std::nullopt;
    }
    std::vector<std::shared_ptr<TileView>> result;
    result.reserve(rawPath->size());
    for (auto* tile : *rawPath) {
        if (tile != nullptr) {
            result.push_back(wrapTile(gameView_, *tile, viewer_, spectatorMode_));
        }
    }
    return result;
}

bool MapUnitView::canPassThrough(const TileView& tileView) const {
    const auto& tile = requireUnwrappedTile(tileView);
    return withUnitMovement(
        requireUnit(), [&tile](logic::map::mapunit::movement::UnitMovement& movement) {
            return movement.canPassThrough(tile);
        });
}

bool MapUnitView::canReach(const TileView& tileView) const {
    const auto& tile = requireUnwrappedTile(tileView);
    return withUnitMovement(
        requireUnit(), [&tile](logic::map::mapunit::movement::UnitMovement& movement) {
            return movement.canReach(tile);
        });
}

std::vector<std::shared_ptr<TileView>> MapUnitView::getShortestPath(
    const TileView& tileView) const {
    auto& targetTile = requireUnwrappedTile(tileView);
    const auto rawPath = withUnitMovement(
        requireUnit(), [&targetTile](logic::map::mapunit::movement::UnitMovement& movement) {
            return movement.getShortestPath(targetTile);
        });
    std::vector<std::shared_ptr<TileView>> result;
    result.reserve(rawPath.size());
    for (auto* tile : rawPath) {
        if (tile != nullptr) {
            result.push_back(wrapTile(gameView_, *tile, viewer_, spectatorMode_));
        }
    }
    return result;
}

bool MapUnitView::canSwapTo(const TileView& tileView) const {
    const auto& tile = requireUnwrappedTile(tileView);
    return withUnitMovement(
        requireUnit(), [&tile](logic::map::mapunit::movement::UnitMovement& movement) {
            return movement.canUnitSwapTo(tile);
        });
}

bool MapUnitView::canMoveTo(const TileView& tileView) const {
    const auto& tile = requireUnwrappedTile(tileView);
    return withUnitMovement(
        requireUnit(), [&tile](logic::map::mapunit::movement::UnitMovement& movement) {
            return movement.canMoveTo(tile);
        });
}

int MapUnitView::getDamageFromTerrain(const TileView& tileView) const {
    return requireUnit().getDamageFromTerrain(requireUnwrappedTile(tileView));
}

bool MapUnitView::isUnknownTileWeShouldAssumeToBePassable(const TileView& tileView) const {
    const auto& tile = requireUnwrappedTile(tileView);
    return withUnitMovement(
        requireUnit(), [&tile](logic::map::mapunit::movement::UnitMovement& movement) {
            return movement.isUnknownTileWeShouldAssumeToBePassable(tile);
        });
}

bool MapUnitView::containsAttackableEnemy(const TileView& tileView) const {
    return logic::battle::TargetHelper::containsAttackableEnemy(
        requireUnwrappedTile(tileView), logic::battle::MapUnitCombatant(requireUnit()));
}

int MapUnitView::maxAttacksPerTurn() const {
    return requireUnit().maxAttacksPerTurn();
}

bool MapUnitView::cannotMove() const {
    return requireUnit().cache.cannotMove;
}

std::vector<std::shared_ptr<TileView>> MapUnitView::getReachableTilesInCurrentTurn() const {
    const auto rawTiles = withUnitMovement(
        requireUnit(), [](logic::map::mapunit::movement::UnitMovement& movement) {
            return movement.getReachableTilesInCurrentTurn();
        });
    std::vector<std::shared_ptr<TileView>> result;
    result.reserve(rawTiles.size());
    for (auto* tile : rawTiles) {
        if (tile != nullptr) {
            result.push_back(wrapTile(gameView_, *tile, viewer_, spectatorMode_));
        }
    }
    return result;
}

float MapUnitView::getDefensiveBonusOn(const TileView& tile, bool includeImprovementBonus) const {
    return requireUnwrappedTile(tile).getDefensiveBonus(includeImprovementBonus, &requireUnit());
}

int MapUnitView::getVisibilityRange() const {
    return requireUnit().getVisibilityRange();
}

std::vector<std::shared_ptr<TileView>> MapUnitView::getViewableTiles() const {
    const auto& unit = requireUnit();
    std::vector<std::shared_ptr<TileView>> result;
    result.reserve(unit.viewableTiles.size());
    for (auto* tile : unit.viewableTiles) {
        if (tile != nullptr) {
            result.push_back(wrapTile(gameView_, *tile, viewer_, spectatorMode_));
        }
    }
    return result;
}

int MapUnitView::healingAmountForTile(const TileView& tile, bool noTerrainDamage) const {
    return requireUnit().healingAmountForTile(requireUnwrappedTile(tile), noTerrainDamage);
}

std::vector<std::shared_ptr<TileView>> MapUnitView::getUnitSwappableTiles() const {
    const auto rawTiles = withUnitMovement(
        requireUnit(), [](logic::map::mapunit::movement::UnitMovement& movement) {
            return movement.getUnitSwappableTiles();
        });
    std::vector<std::shared_ptr<TileView>> result;
    result.reserve(rawTiles.size());
    for (auto* tile : rawTiles) {
        if (tile != nullptr) {
            result.push_back(wrapTile(gameView_, *tile, viewer_, spectatorMode_));
        }
    }
    return result;
}

std::vector<std::shared_ptr<TileView>> MapUnitView::getValidRoadConnectionTiles() const {
    const auto& civRef = requireUnitCiv();
    if (civRef.gameInfo == nullptr) {
        return {};
    }
    const auto& tileList = civRef.gameInfo->tileMap.tileList;
    std::vector<std::shared_ptr<TileView>> result;
    for (const auto& tilePtr : tileList) {
        if (tilePtr && logic::map::MapPathing::isValidRoadPathTile(civRef, *tilePtr)) {
            result.push_back(wrapTile(gameView_, *tilePtr, viewer_, spectatorMode_));
        }
    }
    return result;
}

std::vector<std::shared_ptr<TileView>> MapUnitView::getTilesInAttackRange() const {
    const auto& unit = requireUnit();
    const auto tiles = unit.getTile().getTilesInDistanceRange(1, unit.getRange());
    std::vector<std::shared_ptr<TileView>> result;
    result.reserve(tiles.size());
    for (auto* tile : tiles) {
        if (tile != nullptr) {
            result.push_back(wrapTile(gameView_, *tile, viewer_, spectatorMode_));
        }
    }
    return result;
}

std::vector<std::shared_ptr<AttackableTileView>> MapUnitView::getAttackableEnemies(
    bool stayOnTile,
    const TileView* startingTile,
    std::optional<float> movementBudget,
    std::optional<int> tileRadius) const {
    auto& unit = requireUnit();
    const auto paths = withUnitMovement(
        unit,
        [&unit, startingTile, movementBudget](
            logic::map::mapunit::movement::UnitMovement& movement) {
            if (startingTile != nullptr || movementBudget.has_value()) {
                const logic::map::HexCoord originPos =
                    (startingTile != nullptr) ? requireUnwrappedTile(*startingTile).position
                                              : unit.getTile().position;
                const float budget =
                    movementBudget.has_value() ? *movementBudget : unit.currentMovement;
                return movement.getMovementToTilesAtPosition(originPos, budget);
            }
            return movement.getDistanceToTiles();
        });

    std::vector<logic::map::tile::Tile*> tilesToCheckStorage;
    const std::vector<logic::map::tile::Tile*>* tilesToCheckPtr = nullptr;
    if (tileRadius.has_value()) {
        tilesToCheckStorage = unit.getTile().getTilesInDistance(*tileRadius);
        tilesToCheckPtr = &tilesToCheckStorage;
    }

    const auto attackables = logic::battle::TargetHelper::getAttackableEnemies(
        unit, paths, tilesToCheckPtr, stayOnTile);

    const auto hooks = currentMapUnitViewHooks();
    if (!attackables.empty() && !hooks.createAttackableTileView) {
        throw std::logic_error(
            "MapUnitView::RuntimeHooks::createAttackableTileView is not registered");
    }

    std::vector<std::shared_ptr<AttackableTileView>> result;
    result.reserve(attackables.size());
    for (const auto& attackable : attackables) {
        result.push_back(
            hooks.createAttackableTileView(attackable, viewer_, spectatorMode_, gameView_));
    }
    return result;
}

std::shared_ptr<TileView> MapUnitView::getAutomatedRoadConnectionDestination() const {
    const auto& unit = requireUnit();
    if (!unit.automatedRoadConnectionDestination.has_value()) {
        return nullptr;
    }
    auto& civRef = requireUnitCiv();
    if (civRef.gameInfo == nullptr) {
        return nullptr;
    }
    auto& destTile = civRef.gameInfo->tileMap[*unit.automatedRoadConnectionDestination];
    return wrapTile(gameView_, destTile, viewer_, spectatorMode_);
}

bool MapUnitView::canReachInCurrentTurn(const TileView& tileView) const {
    const auto& tile = requireUnwrappedTile(tileView);
    return withUnitMovement(
        requireUnit(), [&tile](logic::map::mapunit::movement::UnitMovement& movement) {
            return movement.canReachInCurrentTurn(tile);
        });
}

// ============================================================================
// Actions
// ============================================================================

bool MapUnitView::trySwapMoveToTile(const TileView& tileView, bool keepEscorting) {
    auto& targetTile = requireUnwrappedTile(tileView);
    withUnitMovement(requireUnit(),
                     [&targetTile, keepEscorting](
                         logic::map::mapunit::movement::UnitMovement& movement) {
                         movement.swapMoveToTile(targetTile, keepEscorting);
                     });
    return true;
}

bool MapUnitView::tryStopWorkingOnImprovement() {
    requireUnit().getTile().stopWorkingOnImprovement();
    return true;
}

bool MapUnitView::tryStartWorkingOnImprovement(
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::tile::TileImprovement* queuedImprovement) {
    auto& unit = requireUnit();
    auto& civRef = requireUnitCiv();
    auto& tile = unit.getTile();
    tile.startWorkingOnImprovement(improvement, civRef, unit);
    if (queuedImprovement != nullptr) {
        tile.queueImprovement(*queuedImprovement, civRef, unit);
    }
    return true;
}

bool MapUnitView::trySetInstanceName(const std::optional<std::string>& name) {
    requireUnit().instanceName = name;
    return true;
}

bool MapUnitView::tryAddPromotion(const std::string& promotionName) {
    requireUnit().promotions.addPromotion(promotionName);
    return true;
}

bool MapUnitView::trySaveDefaultPromotions() {
    auto& unit = requireUnit();
    if (unit.currentTile == nullptr) {
        return false;
    }
    auto* city = unit.currentTile->getCity();
    if (city == nullptr) {
        return false;
    }
    const std::string& baseUnitName = unit.getBaseUnit().name;
    city->unitShouldUseSavedPromotion[baseUnitName] = true;
    city->unitToPromotions[baseUnitName] = unit.promotions;
    return true;
}

bool MapUnitView::tryAddNotification(const std::string& text,
                                     logic::civilization::NotificationCategory category,
                                     std::vector<std::string> notificationIcons) {
    auto& unit = requireUnit();
    auto actionPtr = std::make_shared<logic::civilization::MapUnitAction>(unit);
    requireUnitCiv().addNotification(text, std::move(actionPtr), category,
                                     std::move(notificationIcons));
    return true;
}

bool MapUnitView::tryStopAutomation() {
    auto& unit = requireUnit();
    unit.automated = false;
    unit.action = std::nullopt;
    unit.automatedRoadConnectionDestination = std::nullopt;
    return true;
}

bool MapUnitView::tryStartRoadConnection(const TileView& tileView) {
    auto& unit = requireUnit();
    unit.automatedRoadConnectionDestination = resolveTileViewPosition(tileView);
    unit.action = std::string(Constants::connectRoadAction);
    unit.automated = true;
    return true;
}

bool MapUnitView::tryDisband() {
    requireUnit().disband();
    return true;
}

bool MapUnitView::tryResetAction() {
    requireUnit().action = std::nullopt;
    return true;
}

bool MapUnitView::tryHeadTowards(const TileView& tileView) {
    auto& targetTile = requireUnwrappedTile(tileView);
    withUnitMovement(requireUnit(),
                     [&targetTile](logic::map::mapunit::movement::UnitMovement& movement) {
                         (void)movement.headTowards(targetTile);
                     });
    return true;
}

bool MapUnitView::tryDoAction() {
    requireUnit().doAction();
    return true;
}

bool MapUnitView::trySetMoveToAction(const TileView& tileView) {
    const logic::map::HexCoord position = resolveTileViewPosition(tileView);
    requireUnit().action =
        "moveTo " + std::to_string(position.x) + "," + std::to_string(position.y);
    return true;
}

bool MapUnitView::tryMovePreparingAttack(const AttackableTileView& attackableTileView,
                                         bool tryHealPillage) {
    return logic::battle::Battle::movePreparingAttack(
        logic::battle::MapUnitCombatant(requireUnit()),
        requireUnwrappedAttackableTile(attackableTileView), tryHealPillage);
}

logic::battle::Battle::DamageDealt MapUnitView::attackOrNuke(
    const AttackableTileView& attackableTileView) {
    logic::battle::MapUnitCombatant combatant(requireUnit());
    return logic::battle::Battle::attackOrNuke(
        combatant, requireUnwrappedAttackableTile(attackableTileView));
}

bool MapUnitView::mayUseNuke(const TileView& targetTileView) const {
    return logic::battle::Nuke::mayUseNuke(
        logic::battle::MapUnitCombatant(requireUnit()), requireUnwrappedTile(targetTileView));
}

bool MapUnitView::tryNuke(const TileView& targetTileView) {
    logic::battle::Nuke::NUKE(
        logic::battle::MapUnitCombatant(requireUnit()), requireUnwrappedTile(targetTileView));
    return true;
}

bool MapUnitView::tryAirSweep(const TileView& targetTileView) {
    logic::battle::AirInterception::airSweep(
        logic::battle::MapUnitCombatant(requireUnit()), requireUnwrappedTile(targetTileView));
    return true;
}

bool MapUnitView::canInvokeUnitAction(models::UnitActionType unitActionType,
                                      const TileView* tile) const {
    auto& unit = requireUnit();
    auto& targetTile = (tile != nullptr) ? requireUnwrappedTile(*tile) : unit.getTile();
    const auto actions = logic::map::mapunit::actions::UnitActions::getUnitActions(
        unit, toActionEnum(unitActionType), targetTile);
    for (const auto& item : actions) {
        if (item.action) {
            return true;
        }
    }
    return false;
}

bool MapUnitView::canInvokeUnitAction(models::UnitActionType unitActionType,
                                      const TileView& tile) const {
    return canInvokeUnitAction(unitActionType, &tile);
}

std::vector<UnitActionView> MapUnitView::getActions() const {
    auto& unit = requireUnit();
    const auto rawActions = logic::map::mapunit::actions::UnitActions::getUnitActions(unit);
    std::vector<UnitActionView> result;
    result.reserve(rawActions.size());
    for (const auto& item : rawActions) {
        const models::ruleset::unique::Unique* uniquePtr =
            item.associatedUnique.has_value() ? &(*item.associatedUnique) : nullptr;
        const std::optional<float> priority =
            logic::map::mapunit::actions::UnitActionModifiers::getActionPriority(&unit, uniquePtr);
        result.emplace_back(fromActionEnum(item.type), item.id, static_cast<bool>(item.action),
                            item.title, item.isCurrentAction,
                            convertConfirmation(item.confirmation), priority);
    }
    return result;
}

bool MapUnitView::tryInvokeUnitAction(models::UnitActionType unitActionType,
                                      const std::optional<std::string>& id) {
    return logic::map::mapunit::actions::UnitActions::invokeUnitAction(
        requireUnit(), toActionEnum(unitActionType), id);
}

bool MapUnitView::canPillage(const TileView& tile) const {
    return logic::map::mapunit::actions::UnitActionsPillage::canPillage(
        requireUnit(), requireUnwrappedTile(tile));
}

bool MapUnitView::tryInvokeTriggerUniqueAction(models::ruleset::unique::UniqueType uniqueType) {
    auto& unit = requireUnit();
    const auto actions = logic::map::mapunit::actions::UnitActions::getUnitActions(
        unit, logic::map::mapunit::actions::UnitActionType::TriggerUnique);
    for (const auto& item : actions) {
        if (item.action && item.associatedUnique.has_value() &&
            item.associatedUnique->type == uniqueType) {
            item.action();
            return true;
        }
    }
    return false;
}

bool MapUnitView::maySpreadReligion() const {
    return requireUnitCiv().religionManager.maySpreadReligionAtAll(requireUnit());
}

bool MapUnitView::canUseUnitActionUnique(const models::ruleset::unique::Unique& unique) const {
    return logic::map::mapunit::actions::UnitActionModifiers::canUse(requireUnit(), unique);
}

bool MapUnitView::tryActivateUnitActionUnique(const models::ruleset::unique::Unique& unique) {
    auto& unit = requireUnit();
    models::ruleset::unique::UniqueTriggerActivation::triggerUnique(
        unique, requireUnitCiv(), nullptr, &unit,
        std::optional<logic::map::tile::Tile*>(unit.currentTile));
    logic::map::mapunit::actions::UnitActionModifiers::activateSideEffects(unit, unique);
    return true;
}

bool MapUnitView::tryFortifyIfCan() {
    requireUnit().fortifyIfCan();
    return true;
}

bool MapUnitView::tryMoveToTile(const TileView& tileView) {
    auto& targetTile = requireUnwrappedTile(tileView);
    withUnitMovement(requireUnit(),
                     [&targetTile](logic::map::mapunit::movement::UnitMovement& movement) {
                         movement.moveToTile(targetTile);
                     });
    return true;
}

bool MapUnitView::setDue(bool value) {
    requireUnit().due = value;
    return true;
}

models::Counter<std::string> MapUnitView::getAirSweepAttackModifiers() const {
    return logic::battle::BattleDamage::getAirSweepAttackModifiers(
        logic::battle::MapUnitCombatant(requireUnit()));
}

// ============================================================================
// Convenience helpers (methods + free functions mirroring Kotlin extensions)
// ============================================================================

gdx::Random MapUnitView::stateBasedRandom(std::string_view caller, int seed) const {
    return unciv::view::stateBasedRandom(*this, caller, seed);
}

bool MapUnitView::isActionUntilHealed() const {
    return unciv::view::isActionUntilHealed(*this);
}

bool MapUnitView::isSleeping() const {
    return unciv::view::isSleeping(*this);
}

bool MapUnitView::isSleepingUntilHealed() const {
    return unciv::view::isSleepingUntilHealed(*this);
}

bool MapUnitView::isFortifyingUntilHealed() const {
    return unciv::view::isFortifyingUntilHealed(*this);
}

bool MapUnitView::isMoving() const {
    return unciv::view::isMoving(*this);
}

bool MapUnitView::isExploring() const {
    return unciv::view::isExploring(*this);
}

bool MapUnitView::isAutomatingRoadConnection() const {
    return unciv::view::isAutomatingRoadConnection(*this);
}

bool MapUnitView::isPreparingParadrop() const {
    return unciv::view::isPreparingParadrop(*this);
}

bool MapUnitView::isPreparingAirSweep() const {
    return unciv::view::isPreparingAirSweep(*this);
}

std::optional<std::vector<std::shared_ptr<TileView>>>
MapUnitView::getFutureAutomatedRoadConnectionTiles() const {
    return unciv::view::getFutureAutomatedRoadConnectionTiles(*this);
}

std::optional<std::string> MapUnitView::getImprovementInProgress() const {
    return unciv::view::getImprovementInProgress(*this);
}

bool MapUnitView::canBuildCurrentImprovement() const {
    return unciv::view::canBuildCurrentImprovement(*this);
}

std::optional<int> MapUnitView::getAirUnitMovementRange() const {
    return unciv::view::getAirUnitMovementRange(*this);
}

bool MapUnitView::isNuclearWeapon() const {
    return unciv::view::isNuclearWeapon(*this);
}

int MapUnitView::getNukeBlastRadius() const {
    return unciv::view::getNukeBlastRadius(*this);
}

gdx::Random stateBasedRandom(const MapUnitView& unitView, std::string_view caller, int seed) {
    const auto hooks = currentMapUnitViewHooks();
    logic::map::HexCoord position = logic::map::HexCoord::Zero;
    if (hooks.getTileView && hooks.getTileViewPosition) {
        auto tileViewPtr = unitView.getTile();
        if (tileViewPtr) {
            position = hooks.getTileViewPosition(*tileViewPtr);
        } else {
            position = unitView.unwrap().getTile().position;
        }
    } else {
        position = unitView.unwrap().getTile().position;
    }

    int turn = 0;
    if (hooks.getGameViewTurn) {
        turn = hooks.getGameViewTurn(unitView.gameView());
    } else {
        const auto& civRef = unitView.unwrap().getCiv();
        turn = (civRef.gameInfo != nullptr) ? civRef.gameInfo->turns : 0;
    }

    const float scaledMovement = 17.0f * unitView.currentMovement();
    const std::int32_t movementHash = std::bit_cast<std::int32_t>(scaledMovement);
    const std::int32_t combinedHash = utils::hashOf(
        models::ruleset::unique::GameContext::javaStringHashCode(caller),
        static_cast<std::int32_t>(seed),
        models::ruleset::unique::GameContext::javaStringHashCode(unitView.civ().civID()),
        models::ruleset::unique::GameContext::javaStringHashCode(unitView.name()),
        static_cast<std::int32_t>(position.x),
        static_cast<std::int32_t>(position.y),
        movementHash,
        static_cast<std::int32_t>(turn));
    return gdx::Random(static_cast<std::int64_t>(combinedHash));
}

bool isActionUntilHealed(const MapUnitView& unitView) {
    const auto& act = unitView.action();
    return act.has_value() && gdx::str::endsWith(*act, "until healed");
}

bool isSleeping(const MapUnitView& unitView) {
    const auto& act = unitView.action();
    return act.has_value() &&
           gdx::str::startsWith(*act, models::UnitActionTypeUtil::value(models::UnitActionType::Sleep));
}

bool isSleepingUntilHealed(const MapUnitView& unitView) {
    return isSleeping(unitView) && isActionUntilHealed(unitView);
}

bool isFortifyingUntilHealed(const MapUnitView& unitView) {
    return unitView.isFortified() && isActionUntilHealed(unitView);
}

bool isMoving(const MapUnitView& unitView) {
    const auto& act = unitView.action();
    return act.has_value() && gdx::str::startsWith(*act, "moveTo");
}

bool isExploring(const MapUnitView& unitView) {
    const auto& act = unitView.action();
    return act.has_value() &&
           *act == models::UnitActionTypeUtil::value(models::UnitActionType::Explore);
}

bool isAutomatingRoadConnection(const MapUnitView& unitView) {
    const auto& act = unitView.action();
    return act.has_value() && *act == Constants::connectRoadAction;
}

bool isPreparingParadrop(const MapUnitView& unitView) {
    const auto& act = unitView.action();
    return act.has_value() &&
           *act == models::UnitActionTypeUtil::value(models::UnitActionType::Paradrop);
}

bool isPreparingAirSweep(const MapUnitView& unitView) {
    const auto& act = unitView.action();
    return act.has_value() &&
           *act == models::UnitActionTypeUtil::value(models::UnitActionType::AirSweep);
}

std::optional<std::vector<std::shared_ptr<TileView>>> getFutureAutomatedRoadConnectionTiles(
    const MapUnitView& unitView) {
    auto destination = unitView.getAutomatedRoadConnectionDestination();
    if (!destination) {
        return std::nullopt;
    }
    auto path = unitView.getRoadPath(*destination);
    if (!path.has_value()) {
        return std::nullopt;
    }
    auto currentTileView = unitView.getTile();
    const logic::map::tile::Tile* currentTilePtr = &unitView.unwrap().getTile();

    std::size_t currTileIndex = path->size();
    for (std::size_t i = 0; i < path->size(); ++i) {
        const auto& elem = (*path)[i];
        if (elem == currentTileView) {
            currTileIndex = i;
            break;
        }
        if (elem != nullptr) {
            if (const auto* elemTile = tryUnwrapTile(*elem); elemTile == currentTilePtr) {
                currTileIndex = i;
                break;
            }
        }
    }
    if (currTileIndex >= path->size()) {
        return std::vector<std::shared_ptr<TileView>>{};
    }
    return std::vector<std::shared_ptr<TileView>>(
        path->begin() + static_cast<std::ptrdiff_t>(currTileIndex + 1), path->end());
}

std::optional<std::string> getImprovementInProgress(const MapUnitView& unitView) {
    const auto hooks = currentMapUnitViewHooks();
    if (hooks.getTileView && hooks.getTileViewImprovementInProgress) {
        auto tileViewPtr = unitView.getTile();
        if (tileViewPtr) {
            return hooks.getTileViewImprovementInProgress(*tileViewPtr);
        }
    }
    return unitView.unwrap().getTile().getImprovementInProgress();
}

bool canBuildCurrentImprovement(const MapUnitView& unitView) {
    const auto hooks = currentMapUnitViewHooks();
    if (hooks.getTileView && hooks.getTileViewImprovementInProgress && hooks.getTileViewRuleset) {
        auto tileViewPtr = unitView.getTile();
        if (!tileViewPtr) {
            return false;
        }
        const auto improvementName = hooks.getTileViewImprovementInProgress(*tileViewPtr);
        if (!improvementName.has_value()) {
            return false;
        }
        const auto* rs = hooks.getTileViewRuleset(*tileViewPtr);
        if (rs == nullptr) {
            return false;
        }
        const auto* impPtr = rs->tileImprovements.getPtr(*improvementName);
        if (impPtr == nullptr || !(*impPtr)) {
            return false;
        }
        return unitView.canBuildImprovement(**impPtr);
    }

    const auto& tile = unitView.unwrap().getTile();
    const auto improvementName = tile.getImprovementInProgress();
    if (!improvementName.has_value()) {
        return false;
    }
    const auto* rs = tile.ruleset;
    if (rs == nullptr) {
        rs = unitView.unwrap().getRulesetOrNull();
    }
    if (rs == nullptr) {
        return false;
    }
    const auto* impPtr = rs->tileImprovements.getPtr(*improvementName);
    if (impPtr == nullptr || !(*impPtr)) {
        return false;
    }
    return unitView.canBuildImprovement(**impPtr);
}

std::optional<int> getAirUnitMovementRange(const MapUnitView& unitView) {
    if (!unitView.isAirUnit()) {
        return std::nullopt;
    }
    return unitView.getRange() * 2;
}

bool isNuclearWeapon(const MapUnitView& unitView) {
    return unitView.hasUnique(models::ruleset::unique::UniqueType::NuclearWeapon);
}

int getNukeBlastRadius(const MapUnitView& unitView) {
    const auto uniques = unitView.getMatchingUniques(models::ruleset::unique::UniqueType::BlastRadius);
    if (!uniques.empty() && uniques.front() != nullptr && !uniques.front()->params.empty()) {
        if (const auto parsed = gdx::str::toIntOrNull(uniques.front()->params[0]);
            parsed.has_value()) {
            return *parsed;
        }
    }
    return 2;
}

// ============================================================================
// RuntimeHooks
// ============================================================================

void MapUnitView::registerRuntimeHooks() {
    CivView::registerRuntimeHooks();

    {
        auto hooks = logic::automation::civilization::ThreatManager::getRuntimeHooks();
        if (!hooks.getMapUnitViewUnit) {
            hooks.getMapUnitViewUnit =
                [](const MapUnitView& view) -> const logic::map::mapunit::MapUnit* {
                return view.unwrapPtr();
            };
            logic::automation::civilization::ThreatManager::setRuntimeHooks(std::move(hooks));
        }
    }
    {
        auto hooks = logic::automation::civilization::NextTurnAutomation::getRuntimeHooks();
        if (!hooks.getMapUnitViewUnit) {
            hooks.getMapUnitViewUnit = [](MapUnitView& view) -> logic::map::mapunit::MapUnit* {
                return view.unwrapPtr();
            };
        }
        if (!hooks.getMapUnitViewUnitConst) {
            hooks.getMapUnitViewUnitConst =
                [](const MapUnitView& view) -> const logic::map::mapunit::MapUnit* {
                return view.unwrapPtr();
            };
        }
        logic::automation::civilization::NextTurnAutomation::setRuntimeHooks(std::move(hooks));
    }
}

void MapUnitView::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapUnitViewHooksMutex());
    mapUnitViewHooksSlot() = std::move(hooks);
}

MapUnitView::RuntimeHooks MapUnitView::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapUnitViewHooksMutex());
    return mapUnitViewHooksSlot();
}

void MapUnitView::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapUnitViewHooksMutex());
    mapUnitViewHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::view
