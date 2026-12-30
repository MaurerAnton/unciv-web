#include "unciv/logic/automation/unit/HeadTowardsEnemyCityAutomation.hpp"

#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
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
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

namespace {

using battle::BattleDamage;
using battle::CityCombatant;
using battle::MapUnitCombatant;
using unciv::logic::city::City;
using map::mapunit::MapUnit;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueType;
using unciv::logic::civilization::Civilization;

std::mutex& headTowardsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

HeadTowardsEnemyCityAutomation::RuntimeHooks& headTowardsHooksSlot() {
    static HeadTowardsEnemyCityAutomation::RuntimeHooks hooks;
    return hooks;
}

HeadTowardsEnemyCityAutomation::RuntimeHooks currentHeadTowardsHooks() {
    std::lock_guard<std::mutex> lock(headTowardsHooksMutex());
    return headTowardsHooksSlot();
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

/**
 * Mirrors `ForeignCivView.cities()`: returns cities of [foreignCiv] whose center tile
 * has been explored by [viewer].
 */
std::vector<City*> getExploredCitiesOf(const Civilization& foreignCiv, const Civilization& viewer) {
    std::vector<City*> result;
    result.reserve(foreignCiv.cities.size());
    for (const auto& cityPtr : foreignCiv.cities) {
        if (cityPtr && cityPtr->getCenterTile().isExplored(viewer)) {
            result.push_back(cityPtr.get());
        }
    }
    return result;
}

} // namespace

void HeadTowardsEnemyCityAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(headTowardsHooksMutex());
    headTowardsHooksSlot() = std::move(hooks);
}

HeadTowardsEnemyCityAutomation::RuntimeHooks HeadTowardsEnemyCityAutomation::getRuntimeHooks() {
    return currentHeadTowardsHooks();
}

void HeadTowardsEnemyCityAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(headTowardsHooksMutex());
    headTowardsHooksSlot() = RuntimeHooks{};
}

bool HeadTowardsEnemyCityAutomation::tryHeadTowardsEnemyCity(MapUnit& unit) {
    const RuntimeHooks hooks = currentHeadTowardsHooks();
    bool result = false;
    auto body = [&]() {
        if (unit.getCiv().cities.empty()) {
            result = false;
            return;
        }

        // Naval units cannot enter city centers - path to water tiles they can attack from instead
        if (unit.getBaseUnit().isWaterUnit()) {
            result = tryHeadTowardsEnemyNaval(unit);
            return;
        }

        // Only focus on attacking 1 enemy at a time to avoid splitting forces on two fronts
        UnitMovement& movement = getUnitMovement(unit);
        City* closestReachableEnemyCity = nullptr;
        for (City* candidate : getEnemyCitiesByPriority(unit)) {
            if (candidate != nullptr && movement.canReach(candidate->getCenterTile())) {
                closestReachableEnemyCity = candidate;
                break;
            }
        }
        if (closestReachableEnemyCity == nullptr) {
            result = false; // No enemy city reachable
            return;
        }

        Tile& centerTile = closestReachableEnemyCity->getCenterTile();
        result = headTowardsEnemyCity(
            unit,
            centerTile,
            // Cached after the canReach call above
            movement.getShortestPath(centerTile));
    };

    if (hooks.timeThis) {
        hooks.timeThis("tryHeadTowardsEnemyCity", body);
    } else {
        body();
    }
    return result;
}

bool HeadTowardsEnemyCityAutomation::tryHeadTowardsEnemyNaval(MapUnit& unit) {
    if (unit.hasUnique(UniqueType::CannotAttack)) {
        return false;
    }

    bool waterOnlyAttacks = false;
    for (const Unique* unique : unit.getMatchingUniques(UniqueType::CanOnlyAttackTiles)) {
        if (unique != nullptr && !unique->params.empty() && unique->params[0] == "Water") {
            waterOnlyAttacks = true;
            break;
        }
    }

    Tile* bestDest = nullptr;
    int bestAerial = std::numeric_limits<int>::max();
    Tile& unitTile = unit.getTile();

    // Every station is within this distance of its target
    const int attackRange =
        unit.getBaseUnit().isMelee() ? 1 : std::max(unit.getRange(), 1);

    auto considerTarget = [&](Tile& targetTile) {
        // No station of this target can be closer than the best one found, so skip path searches
        const int closestPossibleStation = targetTile.aerialDistanceTo(unitTile) - attackRange;
        if (closestPossibleStation >= bestAerial) {
            return;
        }
        Tile* station = findReachableNavalAttackStation(unit, targetTile);
        if (station == nullptr) {
            return;
        }
        const int aerial = station->aerialDistanceTo(unitTile);
        if (aerial < bestAerial) {
            bestAerial = aerial;
            bestDest = station;
        }
    };

    if (!waterOnlyAttacks) {
        const std::vector<City*> enemyCities = getEnemyCitiesByPriority(unit);
        const std::size_t cityLimit = std::min<std::size_t>(enemyCities.size(), 8);
        for (std::size_t i = 0; i < cityLimit; ++i) {
            if (enemyCities[i] != nullptr) {
                considerTarget(enemyCities[i]->getCenterTile());
            }
        }
    }

    const Civilization& civ = unit.getCiv();
    std::vector<MapUnit*> enemyUnits;
    for (Civilization* otherCiv : civ.getKnownCivs()) {
        if (otherCiv == nullptr || !civ.isAtWarWith(*otherCiv)) {
            continue;
        }
        for (MapUnit* enemyUnit : otherCiv->units.getCivUnits()) {
            if (enemyUnit != nullptr && enemyUnit->hasTile() && enemyUnit->isMilitary()) {
                enemyUnits.push_back(enemyUnit);
            }
        }
    }

    std::stable_sort(
        enemyUnits.begin(),
        enemyUnits.end(),
        [&unitTile](const MapUnit* lhs, const MapUnit* rhs) {
            return lhs->getTile().aerialDistanceTo(unitTile) <
                   rhs->getTile().aerialDistanceTo(unitTile);
        });

    const std::size_t unitLimit = std::min<std::size_t>(enemyUnits.size(), 15);
    for (std::size_t i = 0; i < unitLimit; ++i) {
        considerTarget(enemyUnits[i]->getTile());
    }

    if (bestDest == nullptr) {
        return false;
    }
    if (bestDest == &unitTile) {
        return true;
    }
    getUnitMovement(unit).headTowards(*bestDest);
    return true;
}

Tile* HeadTowardsEnemyCityAutomation::findReachableNavalAttackStation(MapUnit& unit,
                                                                      Tile& targetTile) {
    const bool melee = unit.getBaseUnit().isMelee();
    const int range = melee ? 1 : std::max(unit.getRange(), 1);
    const Tile& unitTile = unit.getTile();
    const Civilization& civ = unit.getCiv();
    UnitMovement& movement = getUnitMovement(unit);

    const std::vector<Tile*> rawTiles =
        melee ? targetTile.neighbors() : targetTile.getTilesInDistance(range);

    std::vector<Tile*> candidates;
    candidates.reserve(rawTiles.size());
    for (Tile* tile : rawTiles) {
        if (tile == nullptr || !tile->isExplored(civ)) {
            continue;
        }
        if (tile->isWater && (movement.canMoveTo(*tile) || tile == &unitTile)) {
            candidates.push_back(tile);
        }
    }

    std::stable_sort(
        candidates.begin(),
        candidates.end(),
        [&targetTile, &unitTile](const Tile* lhs, const Tile* rhs) {
            const int lhsTargetDist = lhs->aerialDistanceTo(targetTile);
            const int rhsTargetDist = rhs->aerialDistanceTo(targetTile);
            if (lhsTargetDist != rhsTargetDist) {
                return lhsTargetDist > rhsTargetDist; // Stay at max range
            }
            return lhs->aerialDistanceTo(unitTile) < rhs->aerialDistanceTo(unitTile);
        });

    for (Tile* candidate : candidates) {
        if (movement.canReach(*candidate)) {
            return candidate;
        }
    }
    return nullptr;
}

std::vector<City*> HeadTowardsEnemyCityAutomation::getEnemyCitiesByPriority(const MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    // Matches `CivView.getCapital()` = `cities().firstOrNull { it.isCapital() }`
    const City* capital = civ.getCapital(false);
    if (capital == nullptr) {
        return {};
    }
    const Tile& capitalTile = capital->getCenterTile();

    City* closestEnemyCity = nullptr;
    int closestEnemyCityDist = std::numeric_limits<int>::max();

    for (Civilization* otherCiv : civ.getKnownCivs()) {
        if (otherCiv == nullptr || !civ.isAtWarWith(*otherCiv)) {
            continue;
        }
        const std::vector<City*> exploredCities = getExploredCitiesOf(*otherCiv, civ);
        if (exploredCities.empty()) {
            continue;
        }

        City* enemyClosest = nullptr;
        int enemyClosestDist = std::numeric_limits<int>::max();
        for (City* city : exploredCities) {
            const int dist = city->getCenterTile().aerialDistanceTo(capitalTile);
            if (dist < enemyClosestDist) {
                enemyClosestDist = dist;
                enemyClosest = city;
            }
        }
        if (enemyClosest != nullptr && enemyClosestDist < closestEnemyCityDist) {
            closestEnemyCityDist = enemyClosestDist;
            closestEnemyCity = enemyClosest;
        }
    }

    if (closestEnemyCity == nullptr || closestEnemyCity->civ == nullptr) {
        return {}; // No attackable cities found
    }

    const Tile& targetCenter = closestEnemyCity->getCenterTile();
    const std::vector<City*> targetCivCities =
        getExploredCitiesOf(*closestEnemyCity->civ, civ);

    // Our main attack target is the closest city, with bounded deviation up to 10 tiles
    std::vector<std::pair<City*, int>> citiesWithDistance;
    citiesWithDistance.reserve(targetCivCities.size());
    for (City* city : targetCivCities) {
        const int dist = city->getCenterTile().aerialDistanceTo(targetCenter);
        if (dist <= 10) { // Anything farther than 10 tiles away from the target is irrelevant
            citiesWithDistance.emplace_back(city, dist);
        }
    }

    std::stable_sort(
        citiesWithDistance.begin(),
        citiesWithDistance.end(),
        [](const std::pair<City*, int>& lhs, const std::pair<City*, int>& rhs) {
            return lhs.second < rhs.second; // Closeness to target - least is best
        });

    const bool isRanged = unit.getBaseUnit().isRanged();
    std::vector<City*> result;
    result.reserve(citiesWithDistance.size());
    for (const auto& [city, dist] : citiesWithDistance) {
        (void)dist;
        // Ranged units don't harm capturable 1-HP cities, which would waste a turn
        if (isRanged && city->health == 1) {
            continue;
        }
        result.push_back(city);
    }
    return result;
}

bool HeadTowardsEnemyCityAutomation::headTowardsEnemyCity(
    MapUnit& unit,
    Tile& closestReachableEnemyCity,
    const std::vector<Tile*>& shortestPath) {
    const int unitRange = unit.getRange();
    City* city = closestReachableEnemyCity.getCity();
    if (city == nullptr) {
        throw std::runtime_error("closestReachableEnemyCity does not contain a city");
    }

    if (unitRange > city->getBombardRange()) {
        // Long-ranged unit should never step into a bombardable position
        return headTowardsEnemyCityLongRange(closestReachableEnemyCity, unitRange, unit);
    }

    if (shortestPath.empty() || shortestPath.front() == nullptr) {
        return false;
    }

    Tile* nextTileInPath = shortestPath.front();
    UnitMovement& movement = getUnitMovement(unit);

    // Short-circuit when still far away from the city for performance
    if (unit.getTile().aerialDistanceTo(closestReachableEnemyCity) >
            MAX_DISTANCE_FROM_CITY_TO_CONSIDER_FOR_LANDING_AREA &&
        static_cast<int>(shortestPath.size()) >
            MIN_DISTANCE_FROM_CITY_TO_CONSIDER_FOR_LANDING_AREA) {
        movement.headTowards(*nextTileInPath);
        return true;
    }

    const Civilization& civ = unit.getCiv();
    std::vector<MapUnit*> ourUnitsAroundEnemyCity;
    for (Tile* tile : closestReachableEnemyCity.getTilesInDistance(6)) {
        if (tile == nullptr || !tile->isExplored(civ)) {
            continue;
        }
        for (MapUnit* visibleUnit : tile->getUnits()) {
            if (visibleUnit != nullptr && isUnitVisibleTo(*visibleUnit, civ) &&
                visibleUnit->isMilitary() && &visibleUnit->getCiv() == &civ) {
                ourUnitsAroundEnemyCity.push_back(visibleUnit);
            }
        }
    }

    if (cannotTakeCitySoon(ourUnitsAroundEnemyCity, *city)) {
        return headToLandingGrounds(closestReachableEnemyCity, unit);
    }

    // A multi-turn path waypoint can be outside this turn's reachable tiles
    movement.headTowards(*nextTileInPath); // Resolve how far we can actually move
    return true;
}

bool HeadTowardsEnemyCityAutomation::cannotTakeCitySoon(
    const std::vector<MapUnit*>& ourUnitsAroundEnemyCity,
    City& city) {
    const CityCombatant cityCombatant(city);
    int expectedDamagePerTurn = 0;
    for (MapUnit* friendlyUnit : ourUnitsAroundEnemyCity) {
        if (friendlyUnit != nullptr) {
            const MapUnitCombatant unitCombatant(*friendlyUnit);
            expectedDamagePerTurn +=
                BattleDamage::calculateDamageToDefender(unitCombatant, cityCombatant);
        }
    }

    constexpr int cityHealingPerTurn = 20;
    return expectedDamagePerTurn < city.health && // Cannot take immediately
           (expectedDamagePerTurn <= cityHealingPerTurn || // No lasting damage
            city.health / (expectedDamagePerTurn - cityHealingPerTurn) > 5); // Takes > 5 turns
}

bool HeadTowardsEnemyCityAutomation::headToLandingGrounds(Tile& closestReachableEnemyCity,
                                                          MapUnit& unit) {
    const Tile& unitTile = unit.getTile();
    const Civilization& civ = unit.getCiv();
    UnitMovement& movement = getUnitMovement(unit);

    // Head to safe land staging tiles rather than staying embarked around the target city
    std::vector<Tile*> candidates;
    for (int dist = MIN_DISTANCE_FROM_CITY_TO_CONSIDER_FOR_LANDING_AREA;
         dist <= MAX_DISTANCE_FROM_CITY_TO_CONSIDER_FOR_LANDING_AREA;
         ++dist) {
        for (Tile* tile : closestReachableEnemyCity.getTilesAtDistance(dist)) {
            if (tile != nullptr && tile->isExplored(civ) &&
                tile->isLand && unit.getDamageFromTerrain(*tile) <= 0) {
                candidates.push_back(tile);
            }
        }
    }

    std::stable_sort(
        candidates.begin(),
        candidates.end(),
        [&unitTile](const Tile* lhs, const Tile* rhs) {
            return lhs->aerialDistanceTo(unitTile) < rhs->aerialDistanceTo(unitTile);
        });

    Tile* tileToHeadTo = nullptr;
    for (Tile* candidate : candidates) {
        if ((movement.canMoveTo(*candidate) || candidate == &unitTile) &&
            movement.canReach(*candidate)) {
            tileToHeadTo = candidate;
            break;
        }
    }

    if (tileToHeadTo != nullptr) {
        movement.headTowards(*tileToHeadTo);
    }
    return true;
}

bool HeadTowardsEnemyCityAutomation::headTowardsEnemyCityLongRange(Tile& closestReachableEnemyCity,
                                                                   int unitRange,
                                                                   MapUnit& unit) {
    // If already in fire range without sight, hold position; with sight, attacks happen earlier
    if (closestReachableEnemyCity.aerialDistanceTo(unit.getTile()) <= unitRange) {
        return true;
    }

    const Civilization& civ = unit.getCiv();
    std::unordered_set<Tile*> tilesInBombardRange;
    for (Tile* tile : closestReachableEnemyCity.getTilesInDistance(2)) {
        if (tile != nullptr && tile->isExplored(civ)) {
            tilesInBombardRange.insert(tile);
        }
    }

    UnitMovement& movement = getUnitMovement(unit);
    const auto distanceToTiles = movement.getDistanceToTiles();

    std::vector<std::pair<Tile*, float>> candidateTiles;
    candidateTiles.reserve(distanceToTiles.size());
    for (const auto& [tilePtr, entry] : distanceToTiles) {
        if (tilePtr == nullptr) {
            continue;
        }
        if (tilePtr->aerialDistanceTo(closestReachableEnemyCity) >= unitRange &&
            tilesInBombardRange.find(tilePtr) == tilesInBombardRange.end() &&
            unit.getDamageFromTerrain(*tilePtr) <= 0 &&
            movement.canMoveTo(*tilePtr)) {
            candidateTiles.emplace_back(tilePtr, entry.totalMovement);
        }
    }

    if (candidateTiles.empty()) {
        return false;
    }

    // Sort by closest distance to target city, then by least movement needed to reach it
    std::stable_sort(
        candidateTiles.begin(),
        candidateTiles.end(),
        [&closestReachableEnemyCity](const std::pair<Tile*, float>& lhs,
                                     const std::pair<Tile*, float>& rhs) {
            const int lhsDist = lhs.first->aerialDistanceTo(closestReachableEnemyCity);
            const int rhsDist = rhs.first->aerialDistanceTo(closestReachableEnemyCity);
            if (lhsDist != rhsDist) {
                return lhsDist < rhsDist;
            }
            return lhs.second < rhs.second;
        });

    // Move into position far enough away so city bombardment does not hurt this unit
    movement.headTowards(*candidateTiles.front().first);
    return true;
}

} // namespace unciv::logic::automation::unit
