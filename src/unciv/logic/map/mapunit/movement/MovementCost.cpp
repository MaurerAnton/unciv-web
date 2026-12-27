#include "unciv/logic/map/mapunit/movement/MovementCost.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"

#include <algorithm>
#include <functional>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit::movement {

namespace {

using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;

std::mutex& movementCostHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MovementCost::RuntimeHooks& movementCostHooksSlot() {
    static MovementCost::RuntimeHooks hooks;
    return hooks;
}

MovementCost::RuntimeHooks currentMovementCostHooks() {
    std::lock_guard<std::mutex> lock(movementCostHooksMutex());
    return movementCostHooksSlot();
}

void ensureMovementCostRuntimeHooksOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { MovementCost::registerRuntimeHooks(); });
}

using TimerCallback = std::function<void(std::string_view, const std::function<void()>&)>;

TimerCallback resolveTimerCallback(const MovementCost::RuntimeHooks& hooks) {
    if (hooks.timeThis) {
        return hooks.timeThis;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.timeThis) {
        return mapUnitHooks.timeThis;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.timeThis) {
        return tileHooks.timeThis;
    }
    const auto uniqueHooks = Unique::getRuntimeHooks();
    if (uniqueHooks.timeThis) {
        return uniqueHooks.timeThis;
    }
    return {};
}

template <typename Fn>
auto runTimed(const MovementCost::RuntimeHooks& hooks, std::string_view spanName, Fn&& fn)
    -> decltype(fn()) {
    using ResultT = decltype(fn());
    const TimerCallback timer = resolveTimerCallback(hooks);
    if (timer) {
        if constexpr (std::is_void_v<ResultT>) {
            timer(spanName, [&]() { fn(); });
            return;
        } else {
            std::optional<ResultT> result;
            timer(spanName, [&]() { result.emplace(fn()); });
            return std::move(*result);
        }
    }
    return fn();
}

bool resolveIsCivAtWarWith(const MovementCost::RuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const civilization::Civilization& other) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.isCivAtWarWith) {
        return mapUnitHooks.isCivAtWarWith(civ, other);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, other);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivAtWarWith) {
        return triggerHooks.isCivAtWarWith(&civ, &other);
    }
    return false;
}

bool resolveCivHasActiveEnemyMovementPenalty(const MovementCost::RuntimeHooks& hooks,
                                             const civilization::Civilization& civ) {
    if (hooks.civHasActiveEnemyMovementPenalty) {
        return hooks.civHasActiveEnemyMovementPenalty(civ);
    }
    if (hooks.getCivEnemyMovementPenaltyUniques) {
        return !hooks.getCivEnemyMovementPenaltyUniques(civ).empty();
    }
    return false;
}

bool resolveCivTechRoadsConnectAcrossRivers(const MovementCost::RuntimeHooks& hooks,
                                            const civilization::Civilization& civ) {
    if (hooks.civTechRoadsConnectAcrossRivers) {
        return hooks.civTechRoadsConnectAcrossRivers(civ);
    }
    return false;
}

float resolveCivTechMovementSpeedOnRoads(const MovementCost::RuntimeHooks& hooks,
                                         const civilization::Civilization& civ) {
    if (hooks.civTechMovementSpeedOnRoads) {
        return hooks.civTechMovementSpeedOnRoads(civ);
    }
    return 1.0f;
}

bool resolveCivIgnoreHillMovementCost(const MovementCost::RuntimeHooks& hooks,
                                      const civilization::Civilization& civ) {
    if (hooks.civIgnoreHillMovementCost) {
        return hooks.civIgnoreHillMovementCost(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.civIgnoreHillMovementCost) {
        return mapUnitHooks.civIgnoreHillMovementCost(civ);
    }
    if (mapUnitHooks.getCivNation) {
        if (const auto* nation = mapUnitHooks.getCivNation(civ)) {
            return nation->ignoreHillMovementCost;
        }
    }
    return false;
}

} // namespace

float MovementCost::getMovementCostBetweenAdjacentTilesEscort(const MapUnit& unit,
                                                              const tile::Tile& from,
                                                              const tile::Tile& to,
                                                              bool considerZoneOfControl,
                                                              bool includeEscortUnit) {
    ensureMovementCostRuntimeHooksOnce();
    const RuntimeHooks hooks = currentMovementCostHooks();
    return runTimed(hooks, "MovementCost.getMovementCostBetweenAdjacentTilesEscort", [&]() -> float {
        float movementCost = 0.0f;
        if (includeEscortUnit && unit.isEscorting()) {
            const MapUnit* otherEscortUnit = unit.getOtherEscortUnit();
            if (otherEscortUnit == nullptr) {
                throw std::runtime_error("Escorting unit has no escort partner");
            }
            movementCost = std::max(
                getMovementCostBetweenAdjacentTiles(unit, from, to, considerZoneOfControl),
                getMovementCostBetweenAdjacentTiles(
                    *otherEscortUnit, from, to, considerZoneOfControl));
        } else {
            movementCost =
                getMovementCostBetweenAdjacentTiles(unit, from, to, considerZoneOfControl);
        }
        if (movementCost < 0.0f) {
            throw std::runtime_error("Got a negative movement cost?!");
        }
        return movementCost;
    });
}

float MovementCost::getMovementCostBetweenAdjacentTiles(const MapUnit& unit,
                                                        const tile::Tile& from,
                                                        const tile::Tile& to,
                                                        bool considerZoneOfControl) {
    ensureMovementCostRuntimeHooksOnce();
    const RuntimeHooks hooks = currentMovementCostHooks();
    const civilization::Civilization* civ = unit.civ;

    if (unit.cache.cannotMove) {
        return 100.0f;
    }

    if (from.isLand != to.isLand && unit.getBaseUnit().isLandUnit() && !unit.cache.canMoveOnWater) {
        if (from.isWater && to.isLand) {
            return unit.cache.costToDisembark.value_or(100.0f);
        }
        return unit.cache.costToEmbark.value_or(100.0f);
    }

    // If the movement is affected by a Zone of Control, all movement points are expended
    if (considerZoneOfControl && isMovementAffectedByZoneOfControl(unit, from, to, hooks)) {
        return 100.0f;
    }

    // Land units will still spend all movement points to embark even with this unique
    if (unit.cache.allTilesCosts1) {
        return 1.0f;
    }

    const civilization::Civilization* toOwner = to.getOwner();

    const float extraCost =
        (toOwner != nullptr && civ != nullptr &&
         resolveCivHasActiveEnemyMovementPenalty(hooks, *toOwner) &&
         resolveIsCivAtWarWith(hooks, *civ, *toOwner))
            ? getEnemyMovementPenalty(*toOwner, unit, hooks)
            : 0.0f;

    if (from.getUnpillagedRoad() == tile::RoadStatus::Railroad &&
        to.getUnpillagedRoad() == tile::RoadStatus::Railroad) {
        return tile::RoadStatusUtil::movement(tile::RoadStatus::Railroad) + extraCost;
    }

    // Each of these two function calls checks UniqueType::CityStateTerritoryAlwaysFriendly
    // when entering territory of a city state
    const bool areConnectedByRoad =
        (civ != nullptr) && from.hasConnection(*civ) && to.hasConnection(*civ);

    // isAdjacentToRiver values are cached per tile, whereas isConnectedByRiver is not -
    // this short-circuit is an efficiency optimization
    const bool areConnectedByRiver =
        from.isAdjacentToRiver() && to.isAdjacentToRiver() && from.isConnectedByRiver(to);

    if (areConnectedByRoad &&
        (!areConnectedByRiver || resolveCivTechRoadsConnectAcrossRivers(hooks, *civ))) {
        return resolveCivTechMovementSpeedOnRoads(hooks, *civ) + extraCost;
    }

    if (unit.cache.ignoresTerrainCost) {
        return 1.0f + extraCost;
    }
    if (areConnectedByRiver) {
        return 100.0f; // Rivers take the entire turn to cross
    }

    // Cities reduce terrain cost to 1
    const float terrainCost =
        to.isCityCenter()
            ? 1.0f
            : (to.lastTerrain != nullptr ? static_cast<float>(to.lastTerrain->movementCost) : 1.0f);

    if (unit.cache.noTerrainMovementUniques) {
        return terrainCost + extraCost;
    }

    GameContext::Params ctxParams;
    ctxParams.civInfo = unit.civ;
    ctxParams.unit = const_cast<MapUnit*>(&unit);
    ctxParams.tile = const_cast<tile::Tile*>(&to);
    const GameContext gameContext(ctxParams);

    for (const std::string& feature : to.terrainFeatures) {
        if (hasDoubleMovement(
                unit, feature, MapUnitCache::DoubleMovementTerrainTarget::Feature, gameContext)) {
            return terrainCost * 0.5f + extraCost;
        }
    }

    if (unit.cache.roughTerrainPenalty && to.isRoughTerrain()) {
        // Units that have to spend all movement in rough terrain spend all movement here.
        // Placement of this 'if' based on testing, see #4232.
        return 100.0f;
    }

    if (civ != nullptr && resolveCivIgnoreHillMovementCost(hooks, *civ) && to.isHill()) {
        return 1.0f + extraCost; // usually hills take 2 movements, so here it is 1
    }

    if (unit.cache.noBaseTerrainOrHillDoubleMovementUniques) {
        return terrainCost + extraCost;
    }

    if (hasDoubleMovement(
            unit, to.baseTerrain, MapUnitCache::DoubleMovementTerrainTarget::Base, gameContext)) {
        return terrainCost * 0.5f + extraCost;
    }

    const models::ruleset::tile::Terrain* hillTerrain = to.getHillTerrain();
    if (hillTerrain != nullptr &&
        hasDoubleMovement(
            unit, hillTerrain->name, MapUnitCache::DoubleMovementTerrainTarget::Hill, gameContext)) {
        return terrainCost * 0.5f + extraCost;
    }

    if (unit.cache.noFilteredDoubleMovementUniques) {
        return terrainCost + extraCost;
    }

    for (const auto& [filterKey, doubleMovement] : unit.cache.doubleMovementInTerrain) {
        if (hasDoubleMovement(
                doubleMovement, MapUnitCache::DoubleMovementTerrainTarget::Filter, gameContext) &&
            to.matchesFilter(filterKey)) {
            return terrainCost * 0.5f + extraCost;
        }
    }

    return terrainCost + extraCost; // no road or other movement cost reduction
}

bool MovementCost::hasDoubleMovement(const MapUnitCache::DoubleMovement& doubleMovement,
                                     MapUnitCache::DoubleMovementTerrainTarget target,
                                     const GameContext& gameContext) {
    if (doubleMovement.terrainTarget != target) {
        return false;
    }
    if (!doubleMovement.unique.modifiers.empty() &&
        !doubleMovement.unique.conditionalsApply(gameContext)) {
        return false;
    }
    return true;
}

bool MovementCost::hasDoubleMovement(const MapUnit& unit,
                                     const std::string& terrainName,
                                     MapUnitCache::DoubleMovementTerrainTarget target,
                                     const GameContext& gameContext) {
    const auto it = unit.cache.doubleMovementInTerrain.find(terrainName);
    if (it == unit.cache.doubleMovementInTerrain.end()) {
        return false;
    }
    return hasDoubleMovement(it->second, target, gameContext);
}

float MovementCost::getEnemyMovementPenalty(const civilization::Civilization& civInfo,
                                            const MapUnit& enemyUnit,
                                            const RuntimeHooks& hooks) {
    auto penaltyForUnique = [&](const Unique& unique) -> int {
        if (unique.type == UniqueType::EnemyUnitsSpendExtraMovement &&
            unique.params.size() >= 2U &&
            enemyUnit.matchesFilter(unique.params[0])) {
            if (const auto parsed = gdx::str::toIntOrNull(unique.params[1])) {
                return *parsed;
            }
        }
        return 0;
    };

    if (hooks.getCivEnemyMovementPenaltyUniques) {
        const auto penaltyUniques = hooks.getCivEnemyMovementPenaltyUniques(civInfo);
        if (!penaltyUniques.empty()) {
            int totalPenalty = 0;
            for (const Unique* unique : penaltyUniques) {
                if (unique != nullptr) {
                    totalPenalty += penaltyForUnique(*unique);
                }
            }
            return static_cast<float>(totalPenalty);
        }
        return 0.0f; // should not reach this point
    }

    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.forEachCivMatchingUnique) {
        int totalPenalty = 0;
        const GameContext state =
            mapUnitHooks.getCivState
                ? mapUnitHooks.getCivState(civInfo)
                : GameContext(const_cast<civilization::Civilization*>(&civInfo));
        mapUnitHooks.forEachCivMatchingUnique(
            civInfo, UniqueType::EnemyUnitsSpendExtraMovement, state,
            [&](const Unique& u) { totalPenalty += penaltyForUnique(u); });
        return static_cast<float>(totalPenalty);
    }

    return 0.0f; // should not reach this point
}

bool MovementCost::isMovementAffectedByZoneOfControl(const MapUnit& unit,
                                                     const tile::Tile& from,
                                                     const tile::Tile& to,
                                                     const RuntimeHooks& hooks) {
    // Sources:
    // - https://civilization.fandom.com/wiki/Zone_of_control_(Civ5)
    // - https://forums.civfanatics.com/resources/understanding-the-zone-of-control-vanilla.25582/
    //
    // Enemy military units exert a Zone of Control over the tiles surrounding them. Moving from
    // one tile in the ZoC of an enemy unit to another tile in the same unit's ZoC expends all
    // movement points. Land units only exert a ZoC against land units. Sea units exert a ZoC
    // against both land and sea units. Cities exert a ZoC as well, and it also affects both
    // land and sea units. Embarked land units do not exert a ZoC. Finally, units that can move
    // after attacking are not affected by zone of control if the movement is caused by killing
    // a unit. This last case is handled in the movement-after-attacking code instead of here.
    //
    // We only need to check the two shared neighbors of [from] and [to]. Using a hex-math-based
    // "commonAdjacentTiles" function is less efficient than the neighbor-intersection approach
    // (see #4085).
    if (!anyTilesExertingZoneOfControl(unit, from, to, hooks)) {
        return false;
    }

    // Even though this is a very fast check, we perform it last. Very few units ignore zone of
    // control, so the previous check has a much higher chance of yielding an early "false".
    if (unit.cache.ignoresZoneOfControl) {
        return false;
    }
    return true;
}

bool MovementCost::anyTilesExertingZoneOfControl(const MapUnit& unit,
                                                 const tile::Tile& from,
                                                 const tile::Tile& to,
                                                 const RuntimeHooks& hooks) {
    if (unit.civ == nullptr) {
        return false;
    }
    for (const tile::Tile* neighbor : from.neighbors()) {
        if (neighbor == nullptr) {
            continue;
        }
        if (neighbor->isCityCenter()) {
            const civilization::Civilization* neighborOwner = neighbor->getOwner();
            if (neighbor->aerialDistanceTo(to) == 1 && neighborOwner != nullptr &&
                resolveIsCivAtWarWith(hooks, *unit.civ, *neighborOwner)) {
                return true;
            }
        } else if (neighbor->militaryUnit != nullptr) {
            const MapUnit& neighborUnit = *neighbor->militaryUnit;
            if (neighbor->aerialDistanceTo(to) == 1 &&
                (neighborUnit.type().isWaterUnit() ||
                 (unit.type().isLandUnit() && !neighborUnit.isEmbarked())) &&
                neighborUnit.civ != nullptr &&
                resolveIsCivAtWarWith(hooks, *unit.civ, *neighborUnit.civ)) {
                return true;
            }
        }
    }
    return false;
}

void MovementCost::registerRuntimeHooks() {
    auto hooks = pathingmap::PathingMap::getRuntimeHooks();
    if (!hooks.getMovementCostBetweenAdjacentTilesEscort) {
        hooks.getMovementCostBetweenAdjacentTilesEscort =
            [](const MapUnit& unit,
               const tile::Tile& from,
               const tile::Tile& to,
               bool considerZoneOfControl,
               bool includeEscortUnit) {
                return MovementCost::getMovementCostBetweenAdjacentTilesEscort(
                    unit, from, to, considerZoneOfControl, includeEscortUnit);
            };
    }
    pathingmap::PathingMap::setRuntimeHooks(std::move(hooks));
}

void MovementCost::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(movementCostHooksMutex());
    movementCostHooksSlot() = std::move(hooks);
}

MovementCost::RuntimeHooks MovementCost::getRuntimeHooks() {
    return currentMovementCostHooks();
}

void MovementCost::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(movementCostHooksMutex());
    movementCostHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::map::mapunit::movement
