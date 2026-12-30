#include "unciv/logic/automation/unit/CivilianUnitAutomation.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/unit/ReligiousUnitAutomation.hpp"
#include "unciv/logic/automation/unit/RoadToAutomation.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActions.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

namespace {

using unciv::logic::city::City;
using map::mapunit::MapUnit;
using map::mapunit::actions::UnitActionData;
using map::mapunit::actions::UnitActionModifiers;
using map::mapunit::actions::UnitActions;
using map::mapunit::actions::UnitActionType;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using unciv::logic::civilization::Civilization;

std::mutex& civilianAutomationHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CivilianUnitAutomation::RuntimeHooks& civilianAutomationHooksSlot() {
    static CivilianUnitAutomation::RuntimeHooks hooks;
    return hooks;
}

CivilianUnitAutomation::RuntimeHooks currentCivilianAutomationHooks() {
    std::lock_guard<std::mutex> lock(civilianAutomationHooksMutex());
    return civilianAutomationHooksSlot();
}

UnitMovement& getUnitMovement(MapUnit& unit) {
    if (auto* impl = unit.movement.getImpl()) {
        return *impl;
    }
    auto created = std::make_shared<UnitMovement>(unit);
    UnitMovement* raw = created.get();
    unit.movement.setImpl(std::move(created));
    return *raw;
}

bool isUnitVisibleTo(const MapUnit& targetUnit, const Civilization& viewer) {
    return utils::DebugUtils::VISIBLE_MAP || targetUnit.isVisibleTo(viewer);
}

MapUnit* getVisibleMilitaryUnit(const Tile& tile, const Civilization& viewer) {
    if (!tile.militaryUnit || !isUnitVisibleTo(*tile.militaryUnit, viewer)) {
        return nullptr;
    }
    return tile.militaryUnit.get();
}

MapUnit* getVisibleCivilianUnit(const Tile& tile, const Civilization& viewer) {
    if (!tile.civilianUnit || !isUnitVisibleTo(*tile.civilianUnit, viewer)) {
        return nullptr;
    }
    return tile.civilianUnit.get();
}

/**
 * Built-in fallback mirroring `ThreatManager.doesTileHaveMilitaryEnemy(civ, tile)` 1:1.
 */
bool defaultDoesTileHaveMilitaryEnemy(const Civilization& civ, const Tile& tile) {
    if (!tile.isExplored(civ)) {
        return false;
    }
    if (tile.isCityCenter()) {
        const City* city = tile.getCity();
        if (city != nullptr && city->civ != nullptr && city->civ->isAtWarWith(civ)) {
            return true;
        }
    }
    if (!tile.isVisible(civ)) {
        return false;
    }
    for (MapUnit* u : tile.getUnits()) {
        if (u != nullptr && isUnitVisibleTo(*u, civ) &&
            u->isMilitary() && u->getCiv().isAtWarWith(civ)) {
            return true;
        }
    }
    return false;
}

/**
 * Built-in fallback mirroring `ThreatManager.getEnemyUnitsOnTiles(civ, tiles)` 1:1.
 */
std::vector<MapUnit*> defaultGetEnemyUnitsOnTiles(const Civilization& civ,
                                                  const std::vector<Tile*>& tiles) {
    std::vector<MapUnit*> result;
    for (Tile* tile : tiles) {
        if (tile == nullptr) {
            continue;
        }
        for (MapUnit* u : tile->getUnits()) {
            if (u != nullptr && isUnitVisibleTo(*u, civ) &&
                u->isMilitary() && civ.isAtWarWith(u->getCiv())) {
                result.push_back(u);
            }
        }
    }
    return result;
}

/**
 * Built-in fallback mirroring `ThreatManager.getDangerousTiles(cache, unit, distance = 3)` 1:1.
 */
std::unordered_set<Tile*> defaultGetDangerousTiles(MapUnit& unit, int distance = 3) {
    const Civilization& civ = unit.getCiv();
    const Tile& unitTile = unit.getTile();

    std::vector<Tile*> tilesWithEnemyUnits;
    for (int d = 1; d <= distance; ++d) {
        for (Tile* searchTile : unitTile.getTilesAtDistance(d)) {
            if (searchTile != nullptr && searchTile->isExplored(civ) &&
                defaultDoesTileHaveMilitaryEnemy(civ, *searchTile)) {
                tilesWithEnemyUnits.push_back(searchTile);
            }
        }
    }

    std::unordered_set<Tile*> dangerousTiles;
    const std::vector<MapUnit*> nearbyRangedEnemyUnits =
        defaultGetEnemyUnitsOnTiles(civ, tilesWithEnemyUnits);

    for (MapUnit* enemyUnit : nearbyRangedEnemyUnits) {
        if (enemyUnit == nullptr || !enemyUnit->hasTile()) {
            continue;
        }
        for (Tile* t : enemyUnit->getTile().getTilesInDistance(enemyUnit->getRange())) {
            if (t != nullptr && t->isExplored(civ)) {
                dangerousTiles.insert(t);
            }
        }
    }

    for (Tile* enemyTile : tilesWithEnemyUnits) {
        if (enemyTile != nullptr && enemyTile->isCityCenter()) {
            const City* enemyCity = enemyTile->getCity();
            if (enemyCity != nullptr && enemyCity->civ != nullptr &&
                enemyCity->civ->isAtWarWith(civ)) {
                for (Tile* t : enemyTile->getTilesInDistance(enemyCity->getBombardRange())) {
                    if (t != nullptr && t->isExplored(civ)) {
                        dangerousTiles.insert(t);
                    }
                }
            }
        }
    }

    for (Tile* t : unitTile.getTilesInDistance(distance)) {
        if (t != nullptr && t->isExplored(civ) && unit.getDamageFromTerrain(*t) > 0) {
            dangerousTiles.insert(t);
        }
    }

    return dangerousTiles;
}

bool invokeDoesTileHaveMilitaryEnemy(const CivilianUnitAutomation::RuntimeHooks& hooks,
                                     const Civilization& civ,
                                     const Tile& tile) {
    if (hooks.doesTileHaveMilitaryEnemy) {
        return hooks.doesTileHaveMilitaryEnemy(civ, tile);
    }
    return defaultDoesTileHaveMilitaryEnemy(civ, tile);
}

std::vector<MapUnit*> invokeGetEnemyUnitsOnTiles(const CivilianUnitAutomation::RuntimeHooks& hooks,
                                                 const Civilization& civ,
                                                 const std::vector<Tile*>& tiles) {
    if (hooks.getEnemyUnitsOnTiles) {
        return hooks.getEnemyUnitsOnTiles(civ, tiles);
    }
    return defaultGetEnemyUnitsOnTiles(civ, tiles);
}

std::unordered_set<Tile*> invokeGetDangerousTiles(
    const CivilianUnitAutomation::RuntimeHooks& hooks,
    automation::civilization::AutomationCache* cache,
    MapUnit& unit,
    int distance = 3) {
    if (hooks.getDangerousTiles) {
        return hooks.getDangerousTiles(cache, unit, distance);
    }
    return defaultGetDangerousTiles(unit, distance);
}

/**
 * Mirrors `MapUnitView.tryInvokeTriggerUniqueAction(uniqueType)`.
 */
bool tryInvokeTriggerUniqueAction(MapUnit& unit, UniqueType uniqueType) {
    const std::vector<UnitActionData> actions =
        UnitActions::getUnitActions(unit, UnitActionType::TriggerUnique);
    for (const UnitActionData& actionData : actions) {
        if (actionData.action && actionData.associatedUnique.has_value() &&
            actionData.associatedUnique->type == uniqueType) {
            actionData.action();
            return true;
        }
    }
    return false;
}

} // namespace

void CivilianUnitAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(civilianAutomationHooksMutex());
    civilianAutomationHooksSlot() = std::move(hooks);
}

CivilianUnitAutomation::RuntimeHooks CivilianUnitAutomation::getRuntimeHooks() {
    return currentCivilianAutomationHooks();
}

void CivilianUnitAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(civilianAutomationHooksMutex());
    civilianAutomationHooksSlot() = RuntimeHooks{};
}

bool CivilianUnitAutomation::shouldClearTileForAddInCapitalUnits(const MapUnit& unit,
                                                                 const Tile& tile) {
    if (!tile.isCityCenter() || tile.getCity() == nullptr || !tile.getCity()->isCapital()) {
        return false;
    }
    if (unit.hasUnique(UniqueType::AddInCapital)) {
        return false;
    }
    for (const MapUnit* civUnit : unit.getCiv().units.getCivUnits()) {
        if (civUnit != nullptr && civUnit->hasUnique(UniqueType::AddInCapital)) {
            return true;
        }
    }
    return false;
}

void CivilianUnitAutomation::automateCivilianUnit(
    MapUnit& unit,
    const std::unordered_set<Tile*>& dangerousTiles,
    automation::civilization::AutomationCache& cache) {
    automateCivilianUnit(unit, dangerousTiles, &cache);
}

void CivilianUnitAutomation::automateCivilianUnit(
    MapUnit& unit,
    const std::unordered_set<Tile*>& dangerousTiles,
    automation::civilization::AutomationCache* cache) {
    const RuntimeHooks hooks = currentCivilianAutomationHooks();
    auto runBody = [&]() {
        Civilization& civ = unit.getCiv();

        // Slightly modified getUsableUnitActionUniques() to allow for settlers with conditional
        // settling uniques and to handle limited-use "found city" actions
        auto hasSettlerAction = [&unit](UniqueType uniqueType) -> bool {
            for (const Unique* unique :
                 unit.getMatchingUniques(uniqueType, GameContext::ignoreConditionalsContext())) {
                if (unique != nullptr &&
                    !unique->hasModifier(UniqueType::UnitActionExtraLimitedTimes) &&
                    UnitActionModifiers::canUse(unit, *unique)) {
                    return true;
                }
            }
            return false;
        };

        const bool hasSettlerUnique =
            hasSettlerAction(UniqueType::FoundCity) ||
            hasSettlerAction(UniqueType::FoundPuppetCity);

        if (hasSettlerUnique && !(civ.isCityState && unit.isMilitary())) {
            if (hooks.automateSettlerActions) {
                hooks.automateSettlerActions(unit, dangerousTiles, cache);
            }
            return;
        }

        if (tryRunAwayIfNeccessary(unit, cache)) {
            return;
        }

        if (shouldClearTileForAddInCapitalUnits(unit, unit.getTile())) {
            // First get out of the way, then decide if we actually want to do something else
            UnitMovement& movement = getUnitMovement(unit);
            const auto distanceToTiles = movement.getDistanceToTiles();
            Tile* bestTile = nullptr;
            float bestMovement = std::numeric_limits<float>::infinity();
            for (const auto& [tilePtr, entry] : distanceToTiles) {
                if (tilePtr != nullptr && movement.canMoveTo(*tilePtr) &&
                    entry.totalMovement < bestMovement) {
                    bestMovement = entry.totalMovement;
                    bestTile = tilePtr;
                }
            }
            if (bestTile != nullptr) {
                movement.moveToTile(*bestTile);
            }
        }

        if (unit.isAutomatingRoadConnection()) {
            if (hooks.automateConnectRoad) {
                hooks.automateConnectRoad(unit, dangerousTiles);
            } else {
                RoadToAutomation roadToAutomation(civ);
                roadToAutomation.automateConnectRoad(unit, dangerousTiles);
            }
            return;
        }

        if (unit.hasUnique(UniqueType::BuildImprovements)) {
            if (hooks.automateWorkerAction) {
                hooks.automateWorkerAction(unit, dangerousTiles, cache);
            }
            return;
        }

        if (unit.hasUnique(UniqueType::CreateWaterImprovements)) {
            const bool didWorkBoatAction =
                hooks.automateWorkBoats ? hooks.automateWorkBoats(unit) : false;
            if (!didWorkBoatAction && hooks.tryExplore) {
                hooks.tryExplore(unit, cache);
            }
            return;
        }

        if (unit.hasUnique(UniqueType::MayFoundReligion) &&
            civ.religionManager.mayFoundReligionAtAll()) {
            ReligiousUnitAutomation::foundReligion(unit);
            return;
        }

        if (unit.hasUnique(UniqueType::MayFoundReligion) && civ.isCityState) {
            // City-states cannot found religions; disband so it stops costing upkeep
            unit.disband();
            return;
        }

        if (unit.hasUnique(UniqueType::MayEnhanceReligion) &&
            civ.religionManager.mayEnhanceReligionAtAll()) {
            ReligiousUnitAutomation::enhanceReligion(unit);
            return;
        }

        // Try to add any AddInCapital unit (e.g. spaceship parts for science victory)
        if (unit.hasUnique(UniqueType::AddInCapital)) {
            if (hooks.automateAddInCapital) {
                hooks.automateAddInCapital(unit);
            }
            return;
        }

        // Support Great General aura and citadel abilities independently for modded units
        if (unit.hasUnique(UniqueType::StrengthBonusInRadius,
                           GameContext::ignoreConditionalsContext()) &&
            hooks.automateGreatGeneral && hooks.automateGreatGeneral(unit)) {
            return;
        }
        if (unit.hasUnique(UniqueType::ConstructImprovementInstantly) &&
            hooks.automateCitadelPlacer && hooks.automateCitadelPlacer(unit)) {
            return;
        }

        if (civ.religionManager.maySpreadReligionAtAll(unit)) {
            ReligiousUnitAutomation::automateMissionary(unit, dangerousTiles);
            return;
        }

        if (unit.hasUnique(UniqueType::PreventSpreadingReligion) ||
            unit.hasUnique(UniqueType::CanRemoveHeresy)) {
            ReligiousUnitAutomation::automateInquisitor(unit, dangerousTiles);
            return;
        }

        const bool lateGame = isLateGame(civ);
        // Great scientist -> Hurry research if late game
        // Great writer -> Hurry policy if late game
        if (lateGame) {
            if (UnitActions::invokeUnitAction(unit, UnitActionType::HurryResearch)) {
                return;
            }
            if (UnitActions::invokeUnitAction(unit, UnitActionType::HurryPolicy)) {
                return;
            }
        }

        // Great merchant -> Conduct trade mission if late game
        if (unit.hasUnique(UniqueType::CanTradeWithCityStateForGoldAndInfluence) && lateGame) {
            if (hooks.conductTradeMission && hooks.conductTradeMission(unit)) {
                return;
            }
        }

        // Great engineer -> Try to speed up wonder construction
        if (unit.hasUnique(UniqueType::CanSpeedupConstruction) ||
            unit.hasUnique(UniqueType::CanSpeedupWonderConstruction)) {
            if (hooks.speedupWonderConstruction && hooks.speedupWonderConstruction(unit)) {
                return;
            }
        }

        if (unit.hasUnique(UniqueType::GainFreeBuildings)) {
            const std::vector<const Unique*> gainUniques =
                unit.getMatchingUniques(UniqueType::GainFreeBuildings);
            if (!gainUniques.empty() && gainUniques.front() != nullptr &&
                !gainUniques.front()->params.empty()) {
                const Unique& unique = *gainUniques.front();
                const std::string& buildingName = unique.params[0];
                UnitMovement& movement = getUnitMovement(unit);

                // Choose the city closest in path length that does not have the building constructed
                City* cityToGainBuilding = nullptr;
                std::size_t bestPathSize = std::numeric_limits<std::size_t>::max();
                for (const auto& cityPtr : civ.cities) {
                    if (!cityPtr) {
                        continue;
                    }
                    City& candidateCity = *cityPtr;
                    Tile& centerTile = candidateCity.getCenterTile();
                    if (candidateCity.cityConstructions.containsBuildingOrEquivalent(buildingName)) {
                        continue;
                    }
                    if (!movement.canMoveTo(centerTile) && &unit.getTile() != &centerTile) {
                        continue;
                    }
                    const std::vector<Tile*> path = movement.getShortestPath(centerTile);
                    if (!path.empty() && path.size() < bestPathSize) {
                        bestPathSize = path.size();
                        cityToGainBuilding = &candidateCity;
                    }
                }

                if (cityToGainBuilding != nullptr) {
                    if (&unit.getTile() == &cityToGainBuilding->getCenterTile()) {
                        UniqueTriggerActivation::triggerUnique(
                            unique, civ, nullptr, &unit, unit.currentTile);
                        UnitActionModifiers::activateSideEffects(unit, unique);
                        return;
                    }
                    movement.headTowards(cityToGainBuilding->getCenterTile());
                }
            }
            return;
        }

        if (hooks.automateImprovementPlacer && hooks.automateImprovementPlacer(unit)) {
            return;
        }

        if (tryInvokeTriggerUniqueAction(unit, UniqueType::OneTimeEnterGoldenAge)) {
            return;
        }
        if (tryInvokeTriggerUniqueAction(unit, UniqueType::OneTimeEnterGoldenAgeTurns)) {
            return;
        }

        // Unknown civilian units take no action
    };

    if (hooks.timeThis) {
        hooks.timeThis("automateCivilianUnit", runBody);
    } else {
        runBody();
    }
}

bool CivilianUnitAutomation::isLateGame(const Civilization& civ) {
    if (civ.gameInfo == nullptr) {
        return false;
    }
    const auto& technologies = civ.gameInfo->ruleset.technologies;
    if (technologies.empty()) {
        return false;
    }
    int researchedCount = 0;
    for (const auto& [techName, techPtr] : technologies) {
        (void)techPtr;
        if (civ.tech.isResearched(techName)) {
            ++researchedCount;
        }
    }
    const float researchCompletePercent =
        static_cast<float>(researchedCount) * 1.0f / static_cast<float>(technologies.size());
    return researchCompletePercent >= 0.55f;
}

bool CivilianUnitAutomation::tryRunAwayIfNeccessary(
    MapUnit& unit,
    automation::civilization::AutomationCache& cache) {
    return tryRunAwayIfNeccessary(unit, &cache);
}

bool CivilianUnitAutomation::tryRunAwayIfNeccessary(
    MapUnit& unit,
    automation::civilization::AutomationCache* cache) {
    const RuntimeHooks hooks = currentCivilianAutomationHooks();
    const Civilization& civ = unit.getCiv();
    const auto distanceToTiles = getUnitMovement(unit).getDistanceToTiles();

    // Run if an enemy is within walking distance (cheaper than computing all enemy attack ranges)
    bool hasEnemyInWalkingDistance = false;
    for (const auto& [tilePtr, entry] : distanceToTiles) {
        (void)entry;
        if (tilePtr != nullptr && invokeDoesTileHaveMilitaryEnemy(hooks, civ, *tilePtr)) {
            hasEnemyInWalkingDistance = true;
            break;
        }
    }

    if (hasEnemyInWalkingDistance && !unit.getBaseUnit().isMilitary() &&
        getVisibleMilitaryUnit(unit.getTile(), civ) == nullptr &&
        !unit.getTile().isCityCenter()) {
        runAway(unit, cache);
        return true;
    }

    return false;
}

void CivilianUnitAutomation::runAway(MapUnit& unit,
                                     automation::civilization::AutomationCache* cache) {
    const RuntimeHooks hooks = currentCivilianAutomationHooks();
    const Civilization& civ = unit.getCiv();
    UnitMovement& movement = getUnitMovement(unit);
    const auto reachableTiles = movement.getDistanceToTiles();

    for (const auto& [tilePtr, entry] : reachableTiles) {
        (void)entry;
        if (tilePtr != nullptr && tilePtr->isCityCenter() && movement.canMoveTo(*tilePtr)) {
            movement.moveToTile(*tilePtr);
            return;
        }
    }

    for (const auto& [tilePtr, entry] : reachableTiles) {
        (void)entry;
        if (tilePtr == nullptr) {
            continue;
        }
        const MapUnit* militaryUnit = getVisibleMilitaryUnit(*tilePtr, civ);
        if (militaryUnit != nullptr && &militaryUnit->getCiv() == &civ &&
            getVisibleCivilianUnit(*tilePtr, civ) == nullptr) {
            movement.moveToTile(*tilePtr);
            return;
        }
    }

    const std::unordered_set<Tile*> dangerousTiles =
        invokeGetDangerousTiles(hooks, cache, unit, 3);
    Tile& unitTile = unit.getTile();

    // Prioritize capture threat over ranged attack, then closest distance to unitTile
    std::vector<Tile*> dangerousList(dangerousTiles.begin(), dangerousTiles.end());
    std::stable_sort(
        dangerousList.begin(),
        dangerousList.end(),
        [&](Tile* lhs, Tile* rhs) {
            const bool lhsHasEnemy =
                lhs != nullptr && !invokeGetEnemyUnitsOnTiles(hooks, civ, {lhs}).empty();
            const bool rhsHasEnemy =
                rhs != nullptr && !invokeGetEnemyUnitsOnTiles(hooks, civ, {rhs}).empty();
            return lhsHasEnemy && !rhsHasEnemy;
        });

    Tile* tileClosestToDanger = &unitTile;
    int closestDangerDist = std::numeric_limits<int>::max();
    for (Tile* tile : dangerousList) {
        if (tile == nullptr) {
            continue;
        }
        const int dist = tile->aerialDistanceTo(unitTile);
        if (dist < closestDangerDist) {
            closestDangerDist = dist;
            tileClosestToDanger = tile;
        }
    }

    std::vector<Tile*> safeEscapeTiles;
    for (const auto& [tilePtr, entry] : reachableTiles) {
        (void)entry;
        if (tilePtr != nullptr &&
            movement.canMoveTo(*tilePtr) &&
            unit.getDamageFromTerrain(*tilePtr) < unit.health &&
            dangerousTiles.find(tilePtr) == dangerousTiles.end()) {
            safeEscapeTiles.push_back(tilePtr);
        }
    }

    if (safeEscapeTiles.empty()) {
        return; // Can't move anywhere
    }

    std::stable_sort(
        safeEscapeTiles.begin(),
        safeEscapeTiles.end(),
        [&](const Tile* lhs, const Tile* rhs) {
            const int lhsDist = lhs->aerialDistanceTo(*tileClosestToDanger);
            const int rhsDist = rhs->aerialDistanceTo(*tileClosestToDanger);
            if (lhsDist != rhsDist) {
                return lhsDist > rhsDist; // As far away from threat as possible
            }
            const bool lhsFriendly = lhs->isFriendlyTerritory(civ);
            const bool rhsFriendly = rhs->isFriendlyTerritory(civ);
            return lhsFriendly && !rhsFriendly; // Prioritize friendly territory
        });

    movement.moveToTile(*safeEscapeTiles.front());
}

} // namespace unciv::logic::automation::unit
