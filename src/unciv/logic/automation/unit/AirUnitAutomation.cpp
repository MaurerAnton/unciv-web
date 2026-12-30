#include "unciv/logic/automation/unit/AirUnitAutomation.hpp"

#include "unciv/logic/automation/civilization/AutomationCache.hpp"
#include "unciv/logic/automation/civilization/ThreatManager.hpp"
#include "unciv/logic/automation/unit/BattleHelper.hpp"
#include "unciv/logic/automation/unit/HeadTowardsEnemyCityAutomation.hpp"
#include "unciv/logic/automation/unit/WorkerAutomation.hpp"
#include "unciv/logic/battle/AirInterception.hpp"
#include "unciv/logic/battle/AttackableTile.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/battle/Nuke.hpp"
#include "unciv/logic/battle/TargetHelper.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

namespace {

using automation::civilization::AutomationCache;
using automation::civilization::ThreatManager;
using battle::AirInterception;
using battle::AttackableTile;
using battle::Battle;
using battle::MapUnitCombatant;
using battle::Nuke;
using battle::TargetHelper;
using unciv::logic::city::City;
using map::mapunit::MapUnit;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueType;
using unciv::logic::civilization::Civilization;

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

std::vector<MapUnit*> getVisibleUnits(const Tile& tile, const Civilization& viewer) {
    std::vector<MapUnit*> visible;
    for (MapUnit* u : tile.getUnits()) {
        if (u != nullptr && isUnitVisibleTo(*u, viewer)) {
            visible.push_back(u);
        }
    }
    return visible;
}

} // namespace

void AirUnitAutomation::automateFighter(MapUnit& unit, AutomationCache& cache) {
    if (unit.health < 75) {
        return; // Wait and heal
    }

    Civilization& civ = unit.getCiv();
    Tile& unitTile = unit.getTile();
    const int unitRange = unit.getRange();

    const std::vector<Tile*> tilesWithEnemyUnitsInRange =
        ThreatManager::getTilesWithEnemyUnitsInDistance(civ, cache, unitTile, unitRange);

    std::vector<MapUnit*> friendlyAirUnitsInRange;
    for (Tile* tile : unitTile.getTilesInDistance(unitRange)) {
        if (tile == nullptr || !tile->isExplored(civ)) {
            continue;
        }
        for (MapUnit* visibleUnit : getVisibleUnits(*tile, civ)) {
            if (visibleUnit->getBaseUnit().isAirUnit() && &visibleUnit->getCiv() == &civ) {
                friendlyAirUnitsInRange.push_back(visibleUnit);
            }
        }
    }

    // Find all visible enemy air units
    int enemyAirUnitsInRangeCount = 0;
    for (Tile* tile : tilesWithEnemyUnitsInRange) {
        if (tile == nullptr) {
            continue;
        }
        for (MapUnit* visibleUnit : getVisibleUnits(*tile, civ)) {
            if (visibleUnit->getBaseUnit().isAirUnit() && visibleUnit->getCiv().isAtWarWith(civ)) {
                ++enemyAirUnitsInRangeCount;
            }
        }
    }

    const int enemyFighters = enemyAirUnitsInRangeCount / 2; // Assume half the planes are fighters
    int friendlyUnusedFighterCount = 0;
    int friendlyUsedFighterCount = 0;
    for (const MapUnit* friendlyUnit : friendlyAirUnitsInRange) {
        if (friendlyUnit->canAttack()) {
            ++friendlyUnusedFighterCount;
        } else {
            ++friendlyUsedFighterCount;
        }
    }

    // We need to be on standby in case they attack
    if (friendlyUnusedFighterCount < enemyFighters) {
        return;
    }

    if (friendlyUsedFighterCount <= enemyFighters) {
        auto airSweepDamagePercentBonus = [&unit]() -> int {
            int bonus = 0;
            for (const Unique* unique : unit.getMatchingUniques(UniqueType::StrengthWhenAirsweep)) {
                if (unique != nullptr && !unique->params.empty()) {
                    bonus += gdx::str::toIntOrNull(unique->params[0]).value_or(0);
                }
            }
            return bonus;
        };

        // If we are outnumbered, don't heal after attacking and don't have an Air Sweep bonus,
        // then we shouldn't speed the air battle by killing our fighters; instead focus on defending.
        if (friendlyUsedFighterCount + friendlyUnusedFighterCount < enemyFighters &&
            !unit.hasUnique(UniqueType::HealsEvenAfterAction) &&
            airSweepDamagePercentBonus() <= 0) {
            return;
        }
        if (tryAirSweep(unit, tilesWithEnemyUnitsInRange)) {
            return;
        }
    }

    if (unit.health < 80) {
        return; // Wait and heal up; no point moving closer to battle if we aren't healed
    }

    if (BattleHelper::tryAttackNearbyEnemy(unit)) {
        return;
    }

    if (unit.cache.cannotMove) {
        return; // From here on it's all "try to move somewhere else"
    }

    if (tryRelocateToCitiesWithEnemyNearBy(unit)) {
        return;
    }

    const gdx::OrderedMap<Tile*, std::vector<Tile*>> pathsToCities = getAerialPathsToCities(unit);
    if (pathsToCities.empty()) {
        return; // Can't actually move anywhere else
    }

    const int movementRange = unit.getAirUnitMovementRange();
    gdx::OrderedMap<int, std::vector<Tile*>> citiesByNearbyAirUnits;
    for (const auto& [cityTile, path] : pathsToCities) {
        (void)path;
        if (cityTile == nullptr) {
            continue;
        }
        int nearbyEnemyAirCount = 0;
        for (Tile* tile : cityTile->getTilesInDistance(movementRange)) {
            if (tile == nullptr || !tile->isExplored(civ)) {
                continue;
            }
            const MapUnit* firstAirUnit = nullptr;
            for (const MapUnit* visibleUnit : getVisibleUnits(*tile, civ)) {
                if (visibleUnit->getBaseUnit().isAirUnit()) {
                    firstAirUnit = visibleUnit;
                    break;
                }
            }
            if (firstAirUnit != nullptr && firstAirUnit->getCiv().isAtWarWith(civ)) {
                ++nearbyEnemyAirCount;
            }
        }
        citiesByNearbyAirUnits[nearbyEnemyAirCount].push_back(cityTile);
    }

    bool anyNeedsDefense = false;
    int maxNeedKey = std::numeric_limits<int>::min();
    const std::vector<Tile*>* citiesWithMostNeed = nullptr;
    for (const auto& [needCount, cityTiles] : citiesByNearbyAirUnits) {
        if (needCount != 0) {
            anyNeedsDefense = true;
        }
        if (citiesWithMostNeed == nullptr || needCount > maxNeedKey) {
            maxNeedKey = needCount;
            citiesWithMostNeed = &cityTiles;
        }
    }

    if (anyNeedsDefense && citiesWithMostNeed != nullptr && !citiesWithMostNeed->empty()) {
        Tile* chosenCity = nullptr;
        std::size_t minPathSize = std::numeric_limits<std::size_t>::max();
        for (Tile* cityTile : *citiesWithMostNeed) {
            const auto* pathPtr = pathsToCities.getPtr(cityTile);
            if (pathPtr != nullptr && !pathPtr->empty() && pathPtr->size() < minPathSize) {
                minPathSize = pathPtr->size();
                chosenCity = cityTile;
            }
        }
        if (chosenCity != nullptr) {
            Tile* firstStepInPath = pathsToCities.at(chosenCity).front();
            if (firstStepInPath != nullptr) {
                getUnitMovement(unit).moveToTile(*firstStepInPath);
            }
            return;
        }
    }

    // No city needs fighters to defend, so attack targets from the closest possible location
    tryMoveToCitiesToAerialAttackFrom(pathsToCities, unit);
}

bool AirUnitAutomation::tryAirSweep(MapUnit& unit,
                                    const std::vector<Tile*>& tilesWithEnemyUnitsInRange) {
    Civilization& unitCiv = unit.getCiv();
    const Tile& unitTile = unit.getTile();

    Tile* targetTile = nullptr;
    int bestDistance = std::numeric_limits<int>::max();

    for (Tile* tile : tilesWithEnemyUnitsInRange) {
        if (tile == nullptr) {
            continue;
        }
        bool hasHostileTarget = false;
        for (const MapUnit* visibleUnit : getVisibleUnits(*tile, unitCiv)) {
            if (visibleUnit->getCiv().isAtWarWith(unitCiv)) {
                hasHostileTarget = true;
                break;
            }
        }
        if (!hasHostileTarget) {
            const City* city = tile->getCity();
            if (city != nullptr && city->civ != nullptr && city->civ->isAtWarWith(unitCiv)) {
                hasHostileTarget = true;
            }
        }
        if (!hasHostileTarget) {
            continue;
        }

        const int distance = tile->aerialDistanceTo(unitTile);
        if (targetTile == nullptr || distance < bestDistance) {
            bestDistance = distance;
            targetTile = tile;
        }
    }

    if (targetTile == nullptr) {
        return false;
    }

    AirInterception::airSweep(MapUnitCombatant(unit), *targetTile);
    return !unit.hasMovement();
}

void AirUnitAutomation::automateBomber(MapUnit& unit) {
    if (unit.health < 75) {
        return; // Wait and heal
    }

    if (BattleHelper::tryAttackNearbyEnemy(unit)) {
        return;
    }

    if (unit.health <= 90 || (unit.health < 100 && !unit.getCiv().isAtWar())) {
        return; // Wait and heal
    }

    if (unit.cache.cannotMove) {
        return; // From here on it's all "try to move somewhere else"
    }

    if (tryRelocateToCitiesWithEnemyNearBy(unit)) {
        return;
    }

    const gdx::OrderedMap<Tile*, std::vector<Tile*>> pathsToCities = getAerialPathsToCities(unit);
    if (pathsToCities.empty()) {
        return; // Can't actually move anywhere else
    }
    tryMoveToCitiesToAerialAttackFrom(pathsToCities, unit);
}

void AirUnitAutomation::tryMoveToCitiesToAerialAttackFrom(
    const gdx::OrderedMap<Tile*, std::vector<Tile*>>& pathsToCities,
    MapUnit& airUnit) {
    const Civilization& civ = airUnit.getCiv();
    const Tile& unitTile = airUnit.getTile();
    const int range = airUnit.getRange();
    const MapUnitCombatant combatant(airUnit);

    std::vector<Tile*> citiesThatCanAttackFrom;
    for (const auto& [destinationCity, path] : pathsToCities) {
        (void)path;
        if (destinationCity == nullptr || destinationCity == &unitTile) {
            continue;
        }
        bool canAttackSomething = false;
        for (Tile* tile : destinationCity->getTilesInDistance(range)) {
            if (tile != nullptr && tile->isExplored(civ) &&
                TargetHelper::containsAttackableEnemy(*tile, combatant)) {
                canAttackSomething = true;
                break;
            }
        }
        if (canAttackSomething) {
            citiesThatCanAttackFrom.push_back(destinationCity);
        }
    }

    if (citiesThatCanAttackFrom.empty()) {
        return;
    }

    Tile* closestCityThatCanAttackFrom = nullptr;
    std::size_t minPathSize = std::numeric_limits<std::size_t>::max();
    for (Tile* cityTile : citiesThatCanAttackFrom) {
        const auto* pathPtr = pathsToCities.getPtr(cityTile);
        if (pathPtr != nullptr && !pathPtr->empty() && pathPtr->size() < minPathSize) {
            minPathSize = pathPtr->size();
            closestCityThatCanAttackFrom = cityTile;
        }
    }

    if (closestCityThatCanAttackFrom != nullptr) {
        Tile* firstStepInPath = pathsToCities.at(closestCityThatCanAttackFrom).front();
        if (firstStepInPath != nullptr) {
            getUnitMovement(airUnit).moveToTile(*firstStepInPath);
        }
    }
}

void AirUnitAutomation::automateNukes(MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    if (!civ.isAtWar()) {
        return;
    }

    // We should almost never want to nuke our own city, so don't consider distance < 2
    if (unit.getBaseUnit().isAirUnit()) {
        Tile* bestTile = nullptr;
        int bestValue = std::numeric_limits<int>::min();
        const int range = unit.getRange();
        Tile& unitTile = unit.getTile();

        for (int dist = 2; dist <= range; ++dist) {
            for (Tile* tile : unitTile.getTilesAtDistance(dist)) {
                if (tile == nullptr || !tile->isExplored(civ)) {
                    continue;
                }
                const int value = getNukeLocationValue(unit, *tile);
                if (bestTile == nullptr || value > bestValue) {
                    bestTile = tile;
                    bestValue = value;
                }
            }
        }

        if (bestTile != nullptr && bestValue > 0) {
            Nuke::NUKE(MapUnitCombatant(unit), *bestTile);
        }

        tryRelocateMissileToNearbyAttackableCities(unit);
    } else {
        UnitMovement& movement = getUnitMovement(unit);
        const std::vector<AttackableTile> attackableTiles =
            TargetHelper::getAttackableEnemies(unit, movement.getDistanceToTiles());

        std::optional<AttackableTile> bestTarget;
        int bestValue = std::numeric_limits<int>::min();
        for (const AttackableTile& candidate : attackableTiles) {
            const int value = getNukeLocationValue(unit, candidate.getTileToAttack());
            if (!bestTarget.has_value() || value > bestValue) {
                bestTarget = candidate;
                bestValue = value;
            }
        }

        if (bestTarget.has_value() && bestValue > 0) {
            MapUnitCombatant attacker(unit);
            if (Battle::movePreparingAttack(attacker, *bestTarget, true)) {
                Battle::attackOrNuke(attacker, *bestTarget);
            }
        }

        HeadTowardsEnemyCityAutomation::tryHeadTowardsEnemyCity(unit);
    }
}

int AirUnitAutomation::getNukeLocationValue(MapUnit& nuke, Tile& tile) {
    const Civilization& civ = nuke.getCiv();
    if (!Nuke::mayUseNuke(MapUnitCombatant(nuke), tile)) {
        return std::numeric_limits<int>::min();
    }

    const int blastRadius = nuke.getNukeBlastRadius();
    std::vector<Tile*> tilesInBlastRadius;
    for (Tile* t : tile.getTilesInDistance(blastRadius)) {
        if (t != nullptr && t->isExplored(civ)) {
            tilesInBlastRadius.push_back(t);
        }
    }

    std::vector<const Civilization*> civsInBlastRadius;
    civsInBlastRadius.reserve(tilesInBlastRadius.size() * 2);
    for (const Tile* t : tilesInBlastRadius) {
        if (const Civilization* owner = t->getOwner()) {
            civsInBlastRadius.push_back(owner);
        }
    }
    for (const Tile* t : tilesInBlastRadius) {
        const std::vector<MapUnit*> visibleUnits = getVisibleUnits(*t, civ);
        if (!visibleUnits.empty()) {
            civsInBlastRadius.push_back(&visibleUnits.front()->getCiv());
        }
    }

    // Don't nuke if it means we will be declaring war on someone
    for (const Civilization* hitCiv : civsInBlastRadius) {
        if (hitCiv != &civ && !hitCiv->isAtWarWith(civ)) {
            return -100000;
        }
    }

    // If there are no enemies to hit, don't nuke
    bool hitsEnemy = false;
    for (const Civilization* hitCiv : civsInBlastRadius) {
        if (hitCiv->isAtWarWith(civ)) {
            hitsEnemy = true;
            break;
        }
    }
    if (!hitsEnemy) {
        return -100000;
    }

    // Launching a Nuke uses resources, therefore don't launch it by default
    int explosionValue = -500;

    // Returns either ourValue or theirValue depending on whether targetCiv matches the nuke's civ
    auto evaluateCivValue = [&civ](const Civilization& targetCiv,
                                   int ourValue,
                                   int theirValue) noexcept -> int {
        return (&targetCiv == &civ) ? ourValue : theirValue;
    };

    for (const Tile* targetTile : tilesInBlastRadius) {
        // We can only account for visible units
        if (targetTile->isVisible(civ)) {
            for (const MapUnit* targetUnit : getVisibleUnits(*targetTile, civ)) {
                // If we are nuking a unit at ground zero, it is more likely to be destroyed
                const int tileExplosionValue = (targetTile == &tile) ? 80 : 50;

                if (targetUnit->isMilitary()) {
                    explosionValue += (targetTile == &tile)
                                          ? evaluateCivValue(targetUnit->getCiv(), -200,
                                                             tileExplosionValue)
                                          : evaluateCivValue(targetUnit->getCiv(), -150, 50);
                } else if (targetUnit->isCivilian()) {
                    explosionValue +=
                        evaluateCivValue(targetUnit->getCiv(), -100, tileExplosionValue / 2);
                }
            }
        }

        // Never nuke our own Civ; prefer not to nuke cities that we are about to take
        const City* city = targetTile->getCity();
        const City* owningCity = targetTile->owningCity;
        bool aboutToCaptureCity = false;
        if (targetTile->isCityCenter() && city != nullptr && city->health <= 50) {
            for (const Tile* neighbor : targetTile->neighbors()) {
                if (neighbor == nullptr || !neighbor->isExplored(civ)) {
                    continue;
                }
                const MapUnit* milUnit = getVisibleMilitaryUnit(*neighbor, civ);
                if (milUnit != nullptr && &milUnit->getCiv() == &civ) {
                    aboutToCaptureCity = true;
                    break;
                }
            }
        }

        if (targetTile->isCityCenter() && city != nullptr && !aboutToCaptureCity) {
            if (city->civ != nullptr) {
                explosionValue += evaluateCivValue(*city->civ, -100000, 250);
            }
        } else if (owningCity != nullptr && owningCity->civ != nullptr) {
            const Civilization& owningCiv = *owningCity->civ;
            // If there is a tile to add fallout to there is a 50% chance it will get fallout
            if (!(targetTile->isWater || targetTile->isImpassible() ||
                  WorkerAutomation::hasFalloutEquivalent(*targetTile))) {
                explosionValue += evaluateCivValue(owningCiv, -40, 10);
            }
            // If there is an improvement to pillage
            if (targetTile->improvement.has_value() && !targetTile->improvementIsPillaged) {
                explosionValue += evaluateCivValue(owningCiv, -40, 20);
            }
        }

        // If the value is too low end the search early
        if (explosionValue < -1000) {
            return explosionValue;
        }
    }

    return explosionValue;
}

void AirUnitAutomation::automateMissile(MapUnit& unit) {
    if (BattleHelper::tryAttackNearbyEnemy(unit)) {
        return;
    }
    tryRelocateMissileToNearbyAttackableCities(unit);
}

void AirUnitAutomation::tryRelocateMissileToNearbyAttackableCities(MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    UnitMovement& movement = getUnitMovement(unit);
    const int range = unit.getRange();

    std::vector<Tile*> immediatelyReachableCities;
    for (Tile* tile : unit.getTile().getTilesInDistance(range)) {
        if (tile != nullptr && tile->isExplored(civ) && movement.canMoveTo(*tile)) {
            immediatelyReachableCities.push_back(tile);
        }
    }

    for (Tile* cityTile : immediatelyReachableCities) {
        for (const Tile* target : cityTile->getTilesInDistance(range)) {
            if (target != nullptr && target->isExplored(civ) && target->isCityCenter()) {
                const Civilization* owner = target->getOwner();
                if (owner != nullptr && owner->isAtWarWith(civ)) {
                    movement.moveToTile(*cityTile);
                    return;
                }
            }
        }
    }

    const gdx::OrderedMap<Tile*, std::vector<Tile*>> pathsToCities = getAerialPathsToCities(unit);
    if (pathsToCities.empty()) {
        return; // Can't actually move anywhere else
    }
    tryMoveToCitiesToAerialAttackFrom(pathsToCities, unit);
}

bool AirUnitAutomation::tryRelocateToCitiesWithEnemyNearBy(MapUnit& unit) {
    if (!unit.getBaseUnit().isAirUnit()) {
        return false;
    }
    const int movementRange = unit.getAirUnitMovementRange();
    const Civilization& civ = unit.getCiv();
    UnitMovement& movement = getUnitMovement(unit);

    std::vector<Tile*> immediatelyReachableCitiesAndCarriers;
    for (Tile* tile : unit.getTile().getTilesInDistance(movementRange)) {
        if (tile != nullptr && tile->isExplored(civ) && movement.canMoveTo(*tile)) {
            immediatelyReachableCitiesAndCarriers.push_back(tile);
        }
    }

    const int attackRange = unit.getRange();
    const MapUnitCombatant combatant(unit);
    for (Tile* cityTile : immediatelyReachableCitiesAndCarriers) {
        for (const Tile* target : cityTile->getTilesInDistance(attackRange)) {
            if (target != nullptr && target->isExplored(civ) &&
                target->isVisible(civ) &&
                TargetHelper::containsAttackableEnemy(*target, combatant)) {
                movement.moveToTile(*cityTile);
                return true;
            }
        }
    }

    return false;
}

gdx::OrderedMap<Tile*, std::vector<Tile*>> AirUnitAutomation::getAerialPathsToCities(
    MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    const UnitMovement& movement = getUnitMovement(unit);
    const int range = unit.getRange();

    std::vector<Tile*> tilesToCheck;
    // Each tile reached points to its parent tile, where we got to it from
    gdx::OrderedMap<Tile*, Tile*> tilesReached;

    Tile* startingTile = &unit.getTile();
    tilesToCheck.push_back(startingTile);
    tilesReached.insertOrAssign(startingTile, startingTile);

    while (!tilesToCheck.empty()) {
        std::vector<Tile*> newTilesToCheck;
        for (Tile* currentTileToCheck : tilesToCheck) {
            for (Tile* reachableTile : currentTileToCheck->getTilesInDistance(range)) {
                if (reachableTile == nullptr || !reachableTile->isExplored(civ) ||
                    !movement.canMoveTo(*reachableTile)) {
                    continue;
                }
                if (!tilesReached.contains(reachableTile)) {
                    tilesReached.insertOrAssign(reachableTile, currentTileToCheck);
                    newTilesToCheck.push_back(reachableTile);
                }
            }
        }
        tilesToCheck = std::move(newTilesToCheck);
    }

    gdx::OrderedMap<Tile*, std::vector<Tile*>> pathsToCities;
    for (const auto& [cityTile, parentTile] : tilesReached) {
        (void)parentTile;
        std::vector<Tile*> path;
        Tile* currentCity = cityTile;
        while (currentCity != startingTile) { // We don't add the starting tile to the path
            path.push_back(currentCity);
            currentCity = tilesReached.at(currentCity); // Go to parent
        }
        std::reverse(path.begin(), path.end());
        pathsToCities.insertOrAssign(cityTile, std::move(path));
    }

    pathsToCities.erase(startingTile);
    return pathsToCities;
}

} // namespace unciv::logic::automation::unit
