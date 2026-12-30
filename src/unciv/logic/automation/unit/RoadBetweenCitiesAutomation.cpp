#include "unciv/logic/automation/unit/RoadBetweenCitiesAutomation.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapPathing.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

namespace {

using unciv::logic::city::City;
using map::BFS;
using map::HexCoord;
using map::HexMath;
using map::MapPathing;
using map::mapunit::MapUnit;
using map::mapunit::movement::UnitMovement;
using map::pathingmap::PathingMap;
using map::pathingmap::RouteNode;
using map::tile::RoadStatus;
using map::tile::RoadStatusUtil;
using map::tile::Tile;
using models::ruleset::tile::TileImprovement;
using unciv::logic::civilization::Civilization;

std::mutex& roadBetweenCitiesHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

RoadBetweenCitiesAutomation::RuntimeHooks& roadBetweenCitiesHooksSlot() {
    static RoadBetweenCitiesAutomation::RuntimeHooks hooks;
    return hooks;
}

RoadBetweenCitiesAutomation::RuntimeHooks currentRoadBetweenCitiesHooks() {
    std::lock_guard<std::mutex> lock(roadBetweenCitiesHooksMutex());
    return roadBetweenCitiesHooksSlot();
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

bool shouldUseAStarPathfinding() {
    return UncivGame::isCurrentInitialized() && UncivGame::current().settings.useAStarPathfinding;
}

} // namespace

// ============================================================================
// RoadPlan
// ============================================================================

RoadBetweenCitiesAutomation::RoadPlan::RoadPlan(std::vector<Tile*> tilesVal,
                                                float priorityVal,
                                                City* fromCityPtr,
                                                City* toCityPtr,
                                                RoadStatus bestRoadVal)
    : tiles(std::move(tilesVal)),
      priority(priorityVal),
      fromCity(fromCityPtr),
      toCity(toCityPtr),
      bestRoadAvailable(bestRoadVal) {}

int RoadBetweenCitiesAutomation::RoadPlan::numberOfRoadsToBuild() const {
    if (!numberOfRoadsToBuildCache_.has_value()) {
        int count = 0;
        for (const Tile* tile : tiles) {
            if (tile != nullptr && tile->getUnpillagedRoad() != bestRoadAvailable) {
                ++count;
            }
        }
        numberOfRoadsToBuildCache_ = count;
    }
    return *numberOfRoadsToBuildCache_;
}

// ============================================================================
// RoadBetweenCitiesAutomation
// ============================================================================

void RoadBetweenCitiesAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(roadBetweenCitiesHooksMutex());
    roadBetweenCitiesHooksSlot() = std::move(hooks);
}

RoadBetweenCitiesAutomation::RuntimeHooks RoadBetweenCitiesAutomation::getRuntimeHooks() {
    return currentRoadBetweenCitiesHooks();
}

void RoadBetweenCitiesAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(roadBetweenCitiesHooksMutex());
    roadBetweenCitiesHooksSlot() = RuntimeHooks{};
}

RoadBetweenCitiesAutomation::RoadBetweenCitiesAutomation(
    Civilization& civInfoRef,
    int cachedForTurnVal,
    const RoadBetweenCitiesAutomation* cloningSource)
    : civInfo(civInfoRef),
      cachedForTurn_(cachedForTurnVal) {
    if (cloningSource != nullptr) {
        bestRoadAvailable = cloningSource->bestRoadAvailable;
    } else {
        const bool autoBuildingRoads =
            UncivGame::isCurrentInitialized() ? UncivGame::current().settings.autoBuildingRoads
                                              : true;
        const RuntimeHooks hooks = currentRoadBetweenCitiesHooks();
        const std::optional<bool> fullAutoPlayAI =
            hooks.isAutoPlayingAndFullAutoPlayAI ? hooks.isAutoPlayingAndFullAutoPlayAI()
                                                 : std::nullopt;
        // Player can choose not to auto-build roads & railroads when not in full AutoPlay AI
        if (civInfo.isHuman() && !autoBuildingRoads &&
            fullAutoPlayAI.has_value() && !(*fullAutoPlayAI)) {
            bestRoadAvailable = RoadStatus::None;
        } else {
            bestRoadAvailable = civInfo.tech.getBestRoadAvailable();
        }
    }
}

const std::vector<Tile*>& RoadBetweenCitiesAutomation::getTilesOfConnectedCities() {
    if (tilesOfConnectedCitiesCache_.has_value()) {
        return *tilesOfConnectedCitiesCache_;
    }

    std::vector<Tile*> result;
    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr) {
            continue;
        }
        if (cityPtr->isCapital() ||
            cityPtr->cityStats.getRoadTypeOfConnectionToCapital() >= bestRoadAvailable) {
            result.push_back(&cityPtr->getCenterTile());
        }
    }

    const utils::Tag logTag("RoadBetweenCitiesAutomation");
    if (utils::Log::shouldLog(logTag)) {
        utils::Log::debug(logTag,
                          "Turn %s - civ %s: workerAutomation tilesOfConnectedCities are:",
                          cachedForTurn_,
                          civInfo.civName);
        if (result.empty()) {
            utils::Log::debug(logTag, "\tempty");
        } else {
            for (const Tile* tile : result) {
                if (tile != nullptr) {
                    utils::Log::debug(logTag, "\t%s", tile->toString());
                }
            }
        }
    }

    tilesOfConnectedCitiesCache_ = std::move(result);
    return *tilesOfConnectedCitiesCache_;
}

const std::vector<RoadBetweenCitiesAutomation::RoadPlan>&
RoadBetweenCitiesAutomation::getRoadsToBuildFromCity(
    City& city,
    automation::civilization::AutomationCache* cache) {
    if (const auto it = roadsToBuildByCitiesCache_.find(&city);
        it != roadsToBuildByCitiesCache_.end()) {
        return it->second;
    }

    const RoadStatus roadToCapitalStatus = city.cityStats.getRoadTypeOfConnectionToCapital();

    // Returns rank 0, 1, or 2 of how important it is to build best available road to capital
    auto rankRoadCapitalPriority = [this](RoadStatus roadStatus) -> float {
        switch (roadStatus) {
            case RoadStatus::None:
                return bestRoadAvailable != RoadStatus::None ? 2.0f : 0.0f;
            case RoadStatus::Road:
                return bestRoadAvailable != RoadStatus::Road ? 1.0f : 0.0f;
            default:
                return 0.0f;
        }
    };

    const float basePriority = rankRoadCapitalPriority(roadToCapitalStatus);
    std::vector<RoadPlan> roadPlans;

    for (City* closeCity : resolveNeighboringOwnCities(city, 8, cache)) {
        if (closeCity == nullptr) {
            continue;
        }

        // Reuse existing plan if the neighboring city already planned a road to this city
        if (const auto closeIt = roadsToBuildByCitiesCache_.find(closeCity);
            closeIt != roadsToBuildByCitiesCache_.end()) {
            const RoadPlan* existingPlan = nullptr;
            for (const RoadPlan& plan : closeIt->second) {
                if (plan.fromCity == &city || plan.toCity == &city) {
                    existingPlan = &plan;
                    break;
                }
            }
            if (existingPlan != nullptr) {
                roadPlans.push_back(*existingPlan);
                continue;
            }
        }

        if (roadToCapitalStatus == bestRoadAvailable) {
            // Avoid invoking road pathfinding when already connected with best available road
            continue;
        }

        std::optional<std::vector<Tile*>> roadPath =
            resolveRoadPath(city.getCenterTile(), closeCity->getCenterTile(), cache);
        if (!roadPath.has_value()) {
            continue;
        }

        const RoadStatus worstRoadStatus = getWorstRoadTypeInPath(*roadPath);
        if (worstRoadStatus == bestRoadAvailable) {
            continue;
        }

        // Take into account the neighboring city's connection needs as well
        const RoadStatus closeCityRoadStatus =
            closeCity->cityStats.getRoadTypeOfConnectionToCapital();
        float roadPriority =
            std::max(basePriority, rankRoadCapitalPriority(closeCityRoadStatus));
        if (worstRoadStatus == RoadStatus::None) {
            // A completely unroaded connection is a strategic task, not just another improvement.
            // Give it enough extra weight to compete with ordinary farms/mines while preserving
            // the normal offset for routes that already have some road infrastructure.
            roadPriority += 4.0f;
        } else if (worstRoadStatus == RoadStatus::Road &&
                   bestRoadAvailable == RoadStatus::Railroad) {
            roadPriority += 1.0f;
        }
        if (closeCityRoadStatus > roadToCapitalStatus) {
            roadPriority += 1.0f;
        }

        const float totalPriority =
            roadPriority +
            static_cast<float>(city.population.population + closeCity->population.population) /
                4.0f;
        roadPlans.emplace_back(
            std::move(*roadPath), totalPriority, &city, closeCity, bestRoadAvailable);
    }

    std::optional<RoadPlan> bestPlan = chooseBestPlan(roadPlans);
    if (bestPlan.has_value()) {
        roadPlans.clear();
        roadPlans.push_back(*bestPlan);
    }
    // Only if we have no roads to build to nearby cities do we check a direct road to the capital.
    // Checking !city.isConnectedToCapital() avoids expensive BFS for road-connected cities when
    // railroads are unlocked.
    else if (roadPlans.empty() && roadToCapitalStatus < bestRoadAvailable &&
             !city.isConnectedToCapital()) {
        auto roadToCapital = getRoadToConnectCityToCapital(city, cache);
        if (roadToCapital.has_value()) {
            const RoadStatus worstRoadStatus = getWorstRoadTypeInPath(roadToCapital->second);
            float roadPriority = basePriority;
            roadPriority += (worstRoadStatus == RoadStatus::None) ? 2.0f : 1.0f;

            bestPlan = RoadPlan(
                std::move(roadToCapital->second),
                roadPriority + static_cast<float>(city.population.population) / 2.0f,
                &city,
                roadToCapital->first,
                bestRoadAvailable);
            roadPlans.push_back(*bestPlan);
        }
    }

    if (bestPlan.has_value()) {
        for (Tile* tile : bestPlan->tiles) {
            if (tile == nullptr) {
                continue;
            }
            const auto tileIt = tilesOfRoadsMap.find(tile);
            if (tileIt == tilesOfRoadsMap.end() || tileIt->second.priority < bestPlan->priority) {
                tilesOfRoadsMap[tile] = *bestPlan;
            }
        }
    }

    auto [insertedIt, inserted] =
        roadsToBuildByCitiesCache_.emplace(&city, std::move(roadPlans));
    (void)inserted;
    return insertedIt->second;
}

std::optional<RoadBetweenCitiesAutomation::RoadPlan>
RoadBetweenCitiesAutomation::chooseBestPlan(std::vector<RoadPlan>& planList) const {
    if (planList.size() < 2) {
        if (planList.empty()) {
            return std::nullopt;
        }
        return planList.front();
    }

    auto shortestPlan = [](const std::vector<RoadPlan>& plans) -> std::optional<RoadPlan> {
        const RoadPlan* best = nullptr;
        int minRoads = std::numeric_limits<int>::max();
        for (const RoadPlan& plan : plans) {
            const int roadsNeeded = plan.numberOfRoadsToBuild();
            if (best == nullptr || roadsNeeded < minRoads) {
                minRoads = roadsNeeded;
                best = &plan;
            }
        }
        if (best == nullptr) {
            return std::nullopt;
        }
        return *best;
    };

    // Prioritize plans between closer cities when breaking shortest-distance ties
    std::stable_sort(
        planList.begin(),
        planList.end(),
        [](const RoadPlan& lhs, const RoadPlan& rhs) {
            const int lhsDist =
                (lhs.fromCity != nullptr && lhs.toCity != nullptr)
                    ? lhs.fromCity->getCenterTile().aerialDistanceTo(lhs.toCity->getCenterTile())
                    : std::numeric_limits<int>::max();
            const int rhsDist =
                (rhs.fromCity != nullptr && rhs.toCity != nullptr)
                    ? rhs.fromCity->getCenterTile().aerialDistanceTo(rhs.toCity->getCenterTile())
                    : std::numeric_limits<int>::max();
            return lhsDist < rhsDist;
        });

    if (bestRoadAvailable != RoadStatus::Railroad) {
        return shortestPlan(planList);
    }

    std::vector<RoadPlan> existingRoadPlans;
    for (const RoadPlan& roadPlan : planList) {
        bool allHaveRoad = true;
        for (const Tile* tile : roadPlan.tiles) {
            if (tile == nullptr || !(tile->roadStatus > RoadStatus::None || tile->roadIsPillaged)) {
                allHaveRoad = false;
                break;
            }
        }
        if (allHaveRoad) {
            existingRoadPlans.push_back(roadPlan);
        }
    }

    if (existingRoadPlans.empty()) {
        return shortestPlan(planList);
    }
    return shortestPlan(existingRoadPlans);
}

RoadStatus RoadBetweenCitiesAutomation::getWorstRoadTypeInPath(
    const std::vector<Tile*>& path) const {
    RoadStatus worstRoadTile = RoadStatus::Railroad;
    for (const Tile* tile : path) {
        if (tile == nullptr) {
            continue;
        }
        const RoadStatus unpillagedRoad = tile->getUnpillagedRoad();
        if (unpillagedRoad < worstRoadTile) {
            worstRoadTile = unpillagedRoad;
            if (worstRoadTile == RoadStatus::None) {
                return RoadStatus::None;
            }
        }
    }
    return worstRoadTile;
}

std::optional<std::pair<City*, std::vector<Tile*>>>
RoadBetweenCitiesAutomation::getRoadToConnectCityToCapital(
    City& city,
    automation::civilization::AutomationCache* cache) {
    const std::vector<Tile*>& tilesOfConnectedCities = getTilesOfConnectedCities();
    if (tilesOfConnectedCities.empty()) {
        return std::nullopt; // In mods with no capital city indicator, there are no connected cities
    }

    Tile& toConnectTile = city.getCenterTile();
    std::unordered_set<Tile*> cityTilesToSeek(
        tilesOfConnectedCities.begin(), tilesOfConnectedCities.end());

    if (shouldUseAStarPathfinding()) {
        std::optional<std::vector<Tile*>> pathToCity = resolveRoadPathToAny(
            toConnectTile, cityTilesToSeek, WorkerAutomationConst::maxBfsReachPadding, cache);
        if (!pathToCity.has_value() || pathToCity->empty() ||
            pathToCity->back() == nullptr || pathToCity->back()->getCity() == nullptr) {
            return std::nullopt;
        }
        City* targetCity = pathToCity->back()->getCity();
        return std::make_pair(targetCity, std::move(*pathToCity));
    }

    const HexCoord startPos = toConnectTile.position;
    auto bfsIt = bfsCache_.find(startPos);
    if (bfsIt == bfsCache_.end()) {
        BFS bfs(&toConnectTile, [this](Tile* tile) {
            return tile != nullptr && tile->isExplored(civInfo) && tile->isLand &&
                   MapPathing::isValidRoadPathTile(civInfo, *tile);
        });
        int minDistance = std::numeric_limits<int>::max();
        for (const Tile* connectedTile : tilesOfConnectedCities) {
            if (connectedTile != nullptr) {
                const int dist = connectedTile->aerialDistanceTo(toConnectTile);
                if (dist < minDistance) {
                    minDistance = dist;
                }
            }
        }
        if (minDistance == std::numeric_limits<int>::max()) {
            minDistance = 0;
        }
        bfs.maxSize = HexMath::getNumberOfTilesInHexagon(
            WorkerAutomationConst::maxBfsReachPadding + minDistance);
        auto [insertedIt, inserted] = bfsCache_.emplace(startPos, std::move(bfs));
        (void)inserted;
        bfsIt = insertedIt;
    }

    BFS& bfs = bfsIt->second;
    Tile* nextTile = bfs.nextStep();
    while (nextTile != nullptr) {
        if (cityTilesToSeek.find(nextTile) != cityTilesToSeek.end()) {
            // We have a winner
            std::vector<Tile*> pathToCity = bfs.getPathTo(nextTile);
            if (City* targetCity = nextTile->getCity()) {
                return std::make_pair(targetCity, std::move(pathToCity));
            }
        }
        nextTile = bfs.nextStep();
    }

    return std::nullopt;
}

std::vector<City*> RoadBetweenCitiesAutomation::getNearbyCitiesToConnect(
    const MapUnit& unit,
    automation::civilization::AutomationCache& cache) {
    return getNearbyCitiesToConnect(unit, &cache);
}

std::vector<City*> RoadBetweenCitiesAutomation::getNearbyCitiesToConnect(
    const MapUnit& unit,
    automation::civilization::AutomationCache* cache) {
    if (bestRoadAvailable == RoadStatus::None) {
        return {};
    }
    const Tile& unitTile = unit.getTile();
    std::vector<City*> candidateCities;
    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr) {
            continue;
        }
        // Cities that are too far away make canReach() calculations prohibitively expensive
        if (cityPtr->getCenterTile().aerialDistanceTo(unitTile) < 20 &&
            !getRoadsToBuildFromCity(*cityPtr, cache).empty()) {
            candidateCities.push_back(cityPtr.get());
        }
    }
    return candidateCities;
}

bool RoadBetweenCitiesAutomation::tryConnectingCities(
    MapUnit& unit,
    const std::vector<City*>& candidateCities,
    automation::civilization::AutomationCache& cache) {
    return tryConnectingCities(unit, candidateCities, &cache);
}

bool RoadBetweenCitiesAutomation::tryConnectingCities(
    MapUnit& unit,
    const std::vector<City*>& candidateCities,
    automation::civilization::AutomationCache* cache) {
    if (bestRoadAvailable == RoadStatus::None || candidateCities.empty()) {
        return false;
    }

    Tile& unitStartingTile = unit.getTile();
    UnitMovement& movement = getUnitMovement(unit);

    std::vector<City*> sortedCities = candidateCities;
    std::stable_sort(
        sortedCities.begin(),
        sortedCities.end(),
        [&unit](const City* lhs, const City* rhs) {
            const Tile& currentTile = unit.getTile();
            const int lhsDist =
                lhs != nullptr ? lhs->getCenterTile().aerialDistanceTo(currentTile)
                               : std::numeric_limits<int>::max();
            const int rhsDist =
                rhs != nullptr ? rhs->getCenterTile().aerialDistanceTo(currentTile)
                               : std::numeric_limits<int>::max();
            return lhsDist < rhsDist;
        });

    // Search through all candidate cities for the closest tile to build a road on
    for (City* toConnectCity : sortedCities) {
        if (toConnectCity == nullptr) {
            continue;
        }
        std::vector<std::pair<Tile*, float>> tilesSorted;
        for (const RoadPlan& roadPlan : getRoadsToBuildFromCity(*toConnectCity, cache)) {
            for (Tile* tile : roadPlan.tiles) {
                if (tile != nullptr &&
                    !tile->isMarkedForCreatesOneImprovement() &&
                    tile->getUnpillagedRoad() < bestRoadAvailable) {
                    tilesSorted.emplace_back(tile, roadPlan.priority);
                }
            }
        }

        std::stable_sort(
            tilesSorted.begin(),
            tilesSorted.end(),
            [&unitStartingTile](const std::pair<Tile*, float>& lhs,
                                const std::pair<Tile*, float>& rhs) {
                const float lhsScore =
                    static_cast<float>(lhs.first->aerialDistanceTo(unitStartingTile)) -
                    (lhs.second / 10.0f);
                const float rhsScore =
                    static_cast<float>(rhs.first->aerialDistanceTo(unitStartingTile)) -
                    (rhs.second / 10.0f);
                return lhsScore < rhsScore;
            });

        Tile* bestTile = nullptr;
        for (const auto& [tile, priority] : tilesSorted) {
            (void)priority;
            if (&unitStartingTile == tile || (movement.canMoveTo(*tile) && movement.canReach(*tile))) {
                bestTile = tile;
                break;
            }
        }
        if (bestTile == nullptr) {
            continue; // Apparently we cannot reach any of these tiles at all
        }

        if (bestTile != &unitStartingTile && unit.hasMovement()) {
            movement.headTowards(*bestTile);
        }
        if (unit.hasMovement() && bestTile == &unit.getTile() &&
            bestTile->getImprovementInProgress() != RoadStatusUtil::name(bestRoadAvailable)) {
            if (civInfo.gameInfo != nullptr) {
                const TileImprovement* improvement =
                    RoadStatusUtil::improvement(bestRoadAvailable, civInfo.gameInfo->ruleset);
                if (improvement != nullptr) {
                    unit.getTile().startWorkingOnImprovement(*improvement, civInfo, unit);
                }
            }
        }
        return true;
    }

    return false;
}

std::vector<City*> RoadBetweenCitiesAutomation::resolveNeighboringOwnCities(
    const City& city,
    int maxDistance,
    automation::civilization::AutomationCache* cache) {
    const RuntimeHooks hooks = currentRoadBetweenCitiesHooks();
    if (cache != nullptr && hooks.getNeighboringOwnCities) {
        return hooks.getNeighboringOwnCities(*cache, city, maxDistance);
    }

    if (const auto it = localNeighboringOwnCitiesCache_.find(&city);
        it != localNeighboringOwnCitiesCache_.end()) {
        return it->second;
    }

    std::vector<City*> ownNeighbors;
    for (City* neighbor : city.getNeighboringCities(maxDistance)) {
        if (neighbor != nullptr && neighbor->civ == city.civ) {
            ownNeighbors.push_back(neighbor);
        }
    }
    localNeighboringOwnCitiesCache_[&city] = ownNeighbors;
    return ownNeighbors;
}

std::optional<std::vector<Tile*>> RoadBetweenCitiesAutomation::resolveRoadPath(
    Tile& startTile,
    Tile& destination,
    automation::civilization::AutomationCache* cache) {
    const RuntimeHooks hooks = currentRoadBetweenCitiesHooks();
    if (cache != nullptr && hooks.getRoadPath) {
        return hooks.getRoadPath(*cache, civInfo, startTile, destination);
    }

    if (shouldUseAStarPathfinding()) {
        return getOrCreateLocalRoadPathingMap(startTile).getShortestPath(destination);
    }

    // Always run from the lower-indexed tile so both directions produce the same road
    if (startTile.zeroBasedIndex < destination.zeroBasedIndex) {
        return MapPathing::getRoadPath(civInfo, startTile, destination);
    }
    return MapPathing::getRoadPath(civInfo, destination, startTile);
}

std::optional<std::vector<Tile*>> RoadBetweenCitiesAutomation::resolveRoadPathToAny(
    Tile& startTile,
    const std::unordered_set<Tile*>& destinations,
    int maxBfsReachPadding,
    automation::civilization::AutomationCache* cache) {
    const RuntimeHooks hooks = currentRoadBetweenCitiesHooks();
    if (cache != nullptr && hooks.getRoadPathToAny) {
        return hooks.getRoadPathToAny(*cache, civInfo, startTile, destinations, maxBfsReachPadding);
    }

    if (destinations.empty()) {
        return std::nullopt;
    }

    int minDistance = std::numeric_limits<int>::max();
    for (const Tile* dest : destinations) {
        if (dest != nullptr) {
            const int dist = dest->aerialDistanceTo(startTile);
            if (dist < minDistance) {
                minDistance = dist;
            }
        }
    }
    if (minDistance == std::numeric_limits<int>::max()) {
        return std::nullopt;
    }

    const int maxTurns = maxBfsReachPadding + minDistance;
    PathingMap& pathingMap = getOrCreateLocalRoadPathingMap(startTile);
    Tile* otherCityTile = pathingMap.bfsUntilMatchingTile(
        maxTurns,
        [&destinations](Tile& tile, RouteNode) {
            return destinations.find(&tile) != destinations.end();
        });
    if (otherCityTile == nullptr) {
        return std::nullopt;
    }
    return pathingMap.getShortestPath(*otherCityTile);
}

PathingMap& RoadBetweenCitiesAutomation::getOrCreateLocalRoadPathingMap(Tile& startTile) {
    auto it = localRoadPathingMaps_.find(&startTile);
    if (it == localRoadPathingMaps_.end()) {
        auto created = std::make_shared<PathingMap>(
            PathingMap::createRoadPathingMap(civInfo, startTile));
        auto [insertedIt, inserted] = localRoadPathingMaps_.emplace(&startTile, std::move(created));
        (void)inserted;
        it = insertedIt;
    }
    return *it->second;
}

} // namespace unciv::logic::automation::unit
