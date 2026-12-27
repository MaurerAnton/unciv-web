#include "unciv/logic/automation/unit/WorkerAutomation.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/Timers.hpp"
#include "unciv/logic/automation/city/ConstructionAutomation.hpp"
#include "unciv/logic/automation/civilization/AutomationCache.hpp"
#include "unciv/logic/automation/unit/UnitAutomation.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActions.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsFromUniques.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/utils/DebugUtils.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

using unciv::logic::city::City;

namespace {

using automation::Automation;
using automation::Timers;
using automation::city::ConstructionAutomation;
using automation::civilization::AutomationCache;
using map::mapunit::MapUnit;
using map::mapunit::actions::UnitActions;
using map::mapunit::actions::UnitActionsFromUniques;
using map::mapunit::actions::UnitActionType;
using map::mapunit::movement::UnitMovement;
using map::tile::RoadStatus;
using map::tile::RoadStatusUtil;
using map::tile::Tile;
using models::ruleset::Ruleset;
using models::ruleset::tile::ResourceType;
using models::ruleset::tile::Terrain;
using models::ruleset::tile::TileImprovement;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueType;
using models::stats::Stat;
using models::stats::Stats;
using unciv::logic::civilization::Civilization;
using unciv::logic::civilization::MapUnitAction;
using unciv::logic::civilization::NotificationAction;
using unciv::logic::civilization::NotificationCategory;

const utils::Tag kWorkerLogTag("WorkerAutomation");

std::mutex& workerAutomationHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

WorkerAutomation::RuntimeHooks& workerAutomationHooksSlot() {
    static WorkerAutomation::RuntimeHooks hooks;
    return hooks;
}

WorkerAutomation::RuntimeHooks currentWorkerAutomationHooks() {
    std::lock_guard<std::mutex> lock(workerAutomationHooksMutex());
    return workerAutomationHooksSlot();
}

std::optional<bool> resolveIsAutoPlayingAndFullAutoPlayAI() {
    const WorkerAutomation::RuntimeHooks hooks = currentWorkerAutomationHooks();
    if (hooks.isAutoPlayingAndFullAutoPlayAI) {
        return hooks.isAutoPlayingAndFullAutoPlayAI();
    }
    const auto roadHooks = RoadBetweenCitiesAutomation::getRuntimeHooks();
    if (roadHooks.isAutoPlayingAndFullAutoPlayAI) {
        return roadHooks.isAutoPlayingAndFullAutoPlayAI();
    }
    return std::nullopt;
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

std::vector<MapUnit*> getVisibleUnits(const Tile& tile, const Civilization& viewer) {
    std::vector<MapUnit*> visible;
    for (MapUnit* u : tile.getUnits()) {
        if (u != nullptr && isUnitVisibleTo(*u, viewer)) {
            visible.push_back(u);
        }
    }
    return visible;
}

bool isExploredNeighbor(const Tile& fromTile, const Tile& targetTile, const Civilization& viewer) {
    for (const Tile* neighbor : fromTile.neighbors()) {
        if (neighbor == &targetTile && neighbor->isExplored(viewer)) {
            return true;
        }
    }
    return false;
}

const TileResource* getViewableResource(const Tile& tile, const Civilization& viewingCiv) {
    const TileResource* resource = tile.getTileResource();
    if (resource == nullptr) {
        return nullptr;
    }
    return viewingCiv.canSeeResource(resource) ? resource : nullptr;
}

/** The ruleset resource on [tile], whether or not the viewer can see it. */
const TileResource* getRawResource(const Tile& tile) {
    if (!tile.resource.has_value() || tile.ruleset == nullptr) {
        return nullptr;
    }
    return tile.ruleset->tileResources.getPtr(*tile.resource);
}

/**
 * Mirrors `TileView.getStatDiffForAlternative` 1:1:
 * evaluates the stat difference between [tile] and a cloned alternative with optional feature
 * removal, improvement removal, and/or replacement improvement applied without game side effects.
 */
Stats getStatDiffForAlternative(const Tile& tile,
                                const Civilization& viewer,
                                const std::optional<std::string>& removeTerrainFeature,
                                bool removeImprovement,
                                const TileImprovement* setImprovement,
                                const Stats* currentTileStats = nullptr) {
    const City* city = tile.getCity();
    const Stats currentStats =
        (currentTileStats != nullptr) ? *currentTileStats : tile.stats.getTileStats(city, &viewer);

    Tile alternative = tile.clone(false);
    alternative.setTerrainTransients();
    if (removeTerrainFeature.has_value()) {
        alternative.removeTerrainFeature(*removeTerrainFeature);
    }
    if (removeImprovement) {
        alternative.removeImprovement();
    }
    if (setImprovement != nullptr) {
        alternative.setImprovement(setImprovement->name);
    }
    const Stats futureStats = alternative.stats.getTileStats(city, &viewer);
    return futureStats.minus(currentStats);
}

const Ruleset& requireRuleset(const Civilization& civInfo) {
    if (civInfo.gameInfo == nullptr) {
        throw std::logic_error("WorkerAutomation requires Civilization::gameInfo to be initialized");
    }
    return civInfo.gameInfo->ruleset;
}

} // namespace

// ============================================================================
// Static constants & RuntimeHooks
// ============================================================================

const std::vector<const TileImprovement*> WorkerAutomation::NO_IGNORED_IMPROVEMENTS = {};

const std::vector<const TileImprovement*>& WorkerAutomation::noIgnoredImprovements() noexcept {
    static const std::vector<const TileImprovement*> kEmpty;
    return kEmpty;
}

void WorkerAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(workerAutomationHooksMutex());
    workerAutomationHooksSlot() = std::move(hooks);
}

WorkerAutomation::RuntimeHooks WorkerAutomation::getRuntimeHooks() {
    return currentWorkerAutomationHooks();
}

void WorkerAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(workerAutomationHooksMutex());
    workerAutomationHooksSlot() = RuntimeHooks{};
}

void WorkerAutomation::registerRuntimeHooks() {
    auto civHooks = Civilization::getRuntimeHooks();
    if (!civHooks.createWorkerAutomation) {
        civHooks.createWorkerAutomation = [](Civilization& civ,
                                             int currentTurn) -> std::shared_ptr<void> {
            return std::make_shared<WorkerAutomation>(civ, currentTurn);
        };
    }
    if (!civHooks.getWorkerAutomationCachedTurn) {
        civHooks.getWorkerAutomationCachedTurn = [](const std::shared_ptr<void>& ptr) -> int {
            return ptr ? static_cast<const WorkerAutomation*>(ptr.get())->cachedForTurn : -1;
        };
    }
    Civilization::setRuntimeHooks(std::move(civHooks));

    auto constructionHooks = ConstructionAutomation::getRuntimeHooks();
    if (!constructionHooks.hasWorkableSeaResource) {
        constructionHooks.hasWorkableSeaResource = &WorkerAutomation::hasWorkableSeaResource;
    }
    if (!constructionHooks.isNotBonusResourceOrWorkable) {
        constructionHooks.isNotBonusResourceOrWorkable =
            &WorkerAutomation::isNotBonusResourceOrWorkable;
    }
    ConstructionAutomation::setRuntimeHooks(std::move(constructionHooks));
}

std::shared_ptr<WorkerAutomation> WorkerAutomation::getForCiv(Civilization& civ) {
    if (civ.gameInfo == nullptr) {
        throw std::logic_error("WorkerAutomation::getForCiv requires Civilization::gameInfo");
    }
    auto cached = civ.getWorkerAutomationAs<WorkerAutomation>();
    if (cached) {
        return cached;
    }
    registerRuntimeHooks();
    cached = civ.getWorkerAutomationAs<WorkerAutomation>();
    if (cached) {
        return cached;
    }
    return std::make_shared<WorkerAutomation>(civ, civ.gameInfo->turns);
}

// ============================================================================
// Construction
// ============================================================================

WorkerAutomation::WorkerAutomation(Civilization& civInfoRef,
                                   int cachedForTurnVal,
                                   const WorkerAutomation* cloningSource)
    : civInfo(civInfoRef),
      cachedForTurn(cachedForTurnVal),
      roadToAutomation(civInfoRef),
      roadBetweenCitiesAutomation(
          civInfoRef,
          cachedForTurnVal,
          cloningSource != nullptr ? &cloningSource->roadBetweenCitiesAutomation : nullptr),
      ruleSet_(requireRuleset(civInfoRef)) {}

// ============================================================================
// Worker automation entry points
// ============================================================================

void WorkerAutomation::automateWorkerAction(MapUnit& unit,
                                            const std::unordered_set<Tile*>& dangerousTiles,
                                            AutomationCache* cache) {
    if (cache != nullptr) {
        automateWorkerAction(unit, dangerousTiles, *cache);
        return;
    }
    AutomationCache localCache;
    automateWorkerAction(unit, dangerousTiles, localCache);
}

void WorkerAutomation::automateWorkerAction(MapUnit& unit,
                                            const std::unordered_set<Tile*>& dangerousTiles,
                                            AutomationCache& cache) {
    Timers::timeThis("automateWorkerAction", [&]() {
        Tile& currentTile = unit.getTile();
        const bool currentTileIsCreatesOneImprovementMarker =
            currentTile.isMarkedForCreatesOneImprovement();
        // Must be called before any getPriority checks so the local road cache is populated
        const std::vector<City*> citiesToConnect =
            roadBetweenCitiesAutomation.getNearbyCitiesToConnect(unit, cache);

        // Shortcut: if working a suitable tile, finish it to minimize wasted worker-turns
        if (!currentTileIsCreatesOneImprovementMarker &&
            currentTile.getImprovementInProgress().has_value() &&
            dangerousTiles.find(&unit.getTile()) == dangerousTiles.end() &&
            getFullPriority(unit.getTile(), unit) >= 2.0f) {
            return;
        }

        Tile* tileToWork = findTileToWork(unit, dangerousTiles);

        if (tileToWork != &currentTile && tileToWork != nullptr) {
            headTowardsTileToWork(unit, *tileToWork);
            return;
        }

        if (!currentTileIsCreatesOneImprovementMarker &&
            currentTile.getImprovementInProgress().has_value()) {
            return; // We're working!
        }

        if (tileToWork == &currentTile && tileHasWorkToDo(unit.getTile(), unit)) {
            startWorkOnCurrentTile(unit);
            return;
        }

        // Support workers that also have the "May create improvements on water resources" unique
        if (unit.hasUnique(UniqueType::CreateWaterImprovements) && automateWorkBoats(unit)) {
            return;
        }

        if (tryHeadTowardsUndevelopedCity(unit, unit.getTile(), dangerousTiles)) {
            return;
        }

        // Nothing to do, try again to connect cities
        if (roadBetweenCitiesAutomation.tryConnectingCities(unit, citiesToConnect, cache)) {
            return;
        }

        utils::Log::debug(kWorkerLogTag, "WorkerAutomation: %s -> nothing to do", unit);
        unit.getCiv().addNotification(
            unit.shortDisplayName() + " has no work to do.",
            std::shared_ptr<NotificationAction>(std::make_shared<MapUnitAction>(unit)),
            NotificationCategory::Units,
            {unit.name, "OtherIcons/Sleep"});

        // Idle CS units should wander so they don't obstruct players so much
        if (unit.getCiv().isCityState) {
            UnitAutomation::wander(unit, true, dangerousTiles);
        }
    });
}

City* WorkerAutomation::closestCity(const MapUnit& unit) {
    const Tile& tile = unit.getTile();
    if (tile.owningCity != nullptr) {
        return tile.owningCity;
    }
    City* best = nullptr;
    int bestDist = std::numeric_limits<int>::max();
    for (const auto& cityPtr : unit.getCiv().cities) {
        if (!cityPtr) {
            continue;
        }
        const int dist = tile.aerialDistanceTo(cityPtr->getCenterTile());
        if (best == nullptr || dist < bestDist) {
            bestDist = dist;
            best = cityPtr.get();
        }
    }
    return best;
}

void WorkerAutomation::fillWorkersPerCity(const MapUnit& unit) {
    if (!workersPerCity_.isEmpty()) {
        return;
    }
    for (const MapUnit* civUnit : unit.getCiv().units.getCivUnits()) {
        if (civUnit != nullptr && civUnit->hasUnique(UniqueType::BuildImprovements)) {
            if (City* city = closestCity(*civUnit)) {
                workersPerCity_.add(city, 1);
            }
        }
    }
}

bool WorkerAutomation::tileNeedsWorkerInCity(Tile& tile,
                                             MapUnit& unit,
                                             const Tile& currentTile,
                                             const std::unordered_set<Tile*>& dangerousTiles) {
    if (!tile.isLand || &tile == &currentTile) {
        return false;
    }
    if (!isAutomationWorkableTile(tile, dangerousTiles, currentTile, unit)) {
        return false;
    }
    for (const MapUnit* visibleUnit : getVisibleUnits(tile, unit.getCiv())) {
        if (visibleUnit->hasUnique(UniqueType::BuildImprovements)) {
            return false;
        }
    }
    return tile.improvementIsPillaged || tile.roadIsPillaged || tileHasWorkToDo(tile, unit);
}

bool WorkerAutomation::tryHeadTowardsUndevelopedCity(
    MapUnit& unit,
    const Tile& currentTile,
    const std::unordered_set<Tile*>& dangerousTiles) {
    return Timers::timeThis("WorkerAutomation.tryHeadTowardsUndevelopedCity", [&]() -> bool {
        Civilization& civ = unit.getCiv();
        if (civ.cities.empty()) {
            return false;
        }

        // First check if the worker's own city has a reachable unimproved tile beyond 3-tile radius
        const int currentContinent = currentTile.getContinent();
        std::optional<std::unordered_set<int>> unreachableContinents;
        City* owningCity = currentTile.owningCity;
        UnitMovement& movement = getUnitMovement(unit);

        if (owningCity != nullptr) {
            for (Tile* tile : owningCity->getTiles()) {
                if (tile == nullptr || tile->aerialDistanceTo(currentTile) <= 3) {
                    continue;
                }
                const int continent = tile->getContinent();
                if (unreachableContinents.has_value() &&
                    unreachableContinents->find(continent) != unreachableContinents->end()) {
                    continue;
                }
                if (!tileNeedsWorkerInCity(*tile, unit, currentTile, dangerousTiles)) {
                    continue;
                }
                if (!movement.canReach(*tile)) {
                    if (continent != currentContinent) {
                        if (!unreachableContinents.has_value()) {
                            unreachableContinents.emplace();
                        }
                        unreachableContinents->insert(continent);
                    }
                    continue;
                }
                utils::Log::debug(kWorkerLogTag,
                                  "WorkerAutomation: %s -> head towards distant tile %s in %s",
                                  unit, *tile, owningCity->name);
                Tile* previousTile = &unit.getTile();
                movement.headTowards(*tile);
                if (unit.hasMovement() && &unit.getTile() != previousTile) {
                    unit.doAction();
                }
                return true;
            }
        }

        std::lock_guard<std::recursive_mutex> lock(workersPerCityMutex_);
        fillWorkersPerCity(unit);
        City* currentClosestCity = closestCity(unit);

        // Prefer cities with fewer workers nearby, then closer cities
        std::vector<City*> candidateCities;
        candidateCities.reserve(civ.cities.size());
        for (const auto& cityPtr : civ.cities) {
            if (cityPtr && cityPtr.get() != owningCity) {
                candidateCities.push_back(cityPtr.get());
            }
        }

        std::stable_sort(
            candidateCities.begin(),
            candidateCities.end(),
            [this, &currentTile](City* lhs, City* rhs) {
                const int lhsWorkers = workersPerCity_.get(lhs);
                const int rhsWorkers = workersPerCity_.get(rhs);
                if (lhsWorkers != rhsWorkers) {
                    return lhsWorkers < rhsWorkers;
                }
                return lhs->getCenterTile().aerialDistanceTo(currentTile) <
                       rhs->getCenterTile().aerialDistanceTo(currentTile);
            });

        std::optional<bool> canLeaveCurrentContinent;
        for (City* city : candidateCities) {
            if (workersPerCity_.get(city) >= MAX_WORKERS_PER_UNDEVELOPED_CITY) {
                continue;
            }
            const int cityContinent = city->getCenterTile().getContinent();
            if (unreachableContinents.has_value() &&
                unreachableContinents->find(cityContinent) != unreachableContinents->end()) {
                continue;
            }
            if (cityContinent != currentContinent && currentContinent != -1) {
                if (!canLeaveCurrentContinent.has_value()) {
                    int citiesOnContinent = 0;
                    for (const auto& c : civ.cities) {
                        if (c && c->getCenterTile().getContinent() == currentContinent) {
                            ++citiesOnContinent;
                        }
                    }
                    const int reserve = std::max((citiesOnContinent + 1) / 2, 1);
                    int workersByCity = 0;
                    for (const auto& [c, count] : workersPerCity_) {
                        if (c != nullptr && c->getCenterTile().getContinent() == currentContinent) {
                            workersByCity += count;
                        }
                    }
                    int workersOnLand = 0;
                    for (const MapUnit* civUnit : civ.units.getCivUnits()) {
                        if (civUnit != nullptr &&
                            civUnit->hasUnique(UniqueType::BuildImprovements) &&
                            civUnit->getTile().getContinent() == currentContinent) {
                            ++workersOnLand;
                        }
                    }
                    canLeaveCurrentContinent = (std::min(workersByCity, workersOnLand) > reserve);
                }
                if (!(*canLeaveCurrentContinent)) {
                    continue;
                }
            }

            const int neededWorkTiles = workersPerCity_.get(city) * 2 + 1;
            int workTilesFound = 0;
            Tile* targetTile = nullptr;
            int targetDist = std::numeric_limits<int>::max();
            for (Tile* tile : city->getTiles()) {
                if (tile == nullptr ||
                    !tileNeedsWorkerInCity(*tile, unit, currentTile, dangerousTiles)) {
                    continue;
                }
                ++workTilesFound;
                const int dist = tile->aerialDistanceTo(currentTile);
                if (dist < targetDist) {
                    targetTile = tile;
                    targetDist = dist;
                }
                if (workTilesFound >= neededWorkTiles) {
                    break;
                }
            }
            if (workTilesFound < neededWorkTiles || targetTile == nullptr) {
                continue;
            }

            const int targetContinent = targetTile->getContinent();
            if (unreachableContinents.has_value() &&
                unreachableContinents->find(targetContinent) != unreachableContinents->end()) {
                continue;
            }
            if (!movement.canReach(*targetTile)) {
                if (targetContinent != currentContinent) {
                    if (!unreachableContinents.has_value()) {
                        unreachableContinents.emplace();
                    }
                    unreachableContinents->insert(targetContinent);
                }
                continue;
            }

            utils::Log::debug(kWorkerLogTag,
                              "WorkerAutomation: %s -> head towards undeveloped city %s (%s)",
                              unit, city->name, *targetTile);
            if (currentClosestCity != nullptr) {
                workersPerCity_.add(currentClosestCity, -1);
            }
            workersPerCity_.add(city, +1);
            Tile* previousTile = &unit.getTile();
            movement.headTowards(*targetTile);
            // Re-trigger automation if we've arrived close
            if (unit.hasMovement() && &unit.getTile() != previousTile) {
                unit.doAction();
            }
            return true;
        }

        return false;
    });
}

void WorkerAutomation::startWorkOnCurrentTile(MapUnit& unit) {
    Tile& currentTile = unit.getTile();
    const TileImprovementRank& tileRanking = tileRankings_.at(&currentTile);
    if (tileRanking.repairImprovment == true) {
        utils::Log::debug(kWorkerLogTag, "WorkerAutomation: %s -> repairs %s", unit, currentTile);
        UnitActions::invokeUnitAction(unit, UnitActionType::Repair);
        return;
    }

    if (tileRanking.bestImprovement != nullptr) {
        utils::Log::debug(kWorkerLogTag, "WorkerAutomation: %s -> start improving %s",
                          unit, currentTile);
        currentTile.startWorkingOnImprovement(*tileRanking.bestImprovement, unit.getCiv(), unit);
    } else {
        throw std::logic_error(
            "We didn't find anything to improve on this tile even though there was supposed to be "
            "something to improve!");
    }
}

void WorkerAutomation::headTowardsTileToWork(MapUnit& unit, Tile& tileToWork) {
    utils::Log::debug(kWorkerLogTag, "WorkerAutomation: %s -> head towards %s", unit, tileToWork);
    Tile& currentTile = unit.getTile();
    UnitMovement& movement = getUnitMovement(unit);
    movement.headTowards(tileToWork);
    Tile* reachedTile = &unit.getTile();

    if (isExploredNeighbor(*reachedTile, tileToWork, unit.getCiv()) &&
        movement.canUnitSwapTo(tileToWork) &&
        !movement.canMoveTo(tileToWork)) {
        // There must be a unit on the target tile; swap with it
        movement.swapMoveToTile(tileToWork);
    }

    // Guard against infinite recursion when movement made no progress
    if (reachedTile != &currentTile) {
        unit.doAction();
    }

    // If we have reached a fort tile that is in progress and shouldn't be there, cancel it
    const auto reachedInProgress = reachedTile->getImprovementInProgress();
    if (reachedTile == &tileToWork && reachedInProgress.has_value() &&
        *reachedInProgress == Constants::fort) {
        utils::Log::debug(kWorkerLogTag, "Replacing fort in progress with new improvement");
        unit.getTile().stopWorkingOnImprovement();
    }

    if (!unit.hasMovement() || reachedTile != &tileToWork) {
        return;
    }

    // If movement remains and this is still a tile we want to work, perform action
    if (tileHasWorkToDo(unit.getTile(), unit)) {
        startWorkOnCurrentTile(unit);
    }
}

Tile* WorkerAutomation::findTileToWork(MapUnit& unit,
                                       const std::unordered_set<Tile*>& tilesToAvoid) {
    return Timers::timeThis("findTileToWork", [&]() -> Tile* {
        Tile& currentTile = unit.getTile();
        const Civilization& civ = unit.getCiv();

        if (isAutomationWorkableTile(currentTile, tilesToAvoid, currentTile, unit) &&
            getBasePriority(currentTile, unit) >= 3.0f &&
            (currentTile.improvementIsPillaged || currentTile.roadIsPillaged ||
             hasFalloutEquivalent(currentTile) || tileHasWorkToDo(currentTile, unit))) {
            return &currentTile;
        }

        // Group workable tiles within distance 3 by descending selection priority
        std::map<float, std::vector<Tile*>, std::greater<float>> workableTilesPrioritized;
        for (Tile* tile : currentTile.getTilesInDistance(3)) {
            if (tile == nullptr || !tile->isExplored(civ)) {
                continue;
            }
            const Civilization* owner = tile->getOwner();
            if (!(owner == nullptr || owner == &civ || owner->isCityState)) {
                continue;
            }
            if (!isAutomationWorkableTile(*tile, tilesToAvoid, currentTile, unit)) {
                continue;
            }
            const float selectionPriority = getTileSelectionPriority(*tile, unit);
            if (selectionPriority < 0.0f) {
                continue;
            }
            workableTilesPrioritized[selectionPriority].push_back(tile);
        }

        UnitMovement& movement = getUnitMovement(unit);

        // Search through each priority group from highest to lowest
        for (auto& [priorityKey, groupTiles] : workableTilesPrioritized) {
            (void)priorityKey;
            std::stable_sort(
                groupTiles.begin(),
                groupTiles.end(),
                [&currentTile](const Tile* lhs, const Tile* rhs) {
                    return currentTile.aerialDistanceTo(*lhs) < currentTile.aerialDistanceTo(*rhs);
                });

            Tile* bestTile = nullptr;
            for (Tile* tileInGroup : groupTiles) {
                // Expensive checks applied only after filtering
                if (!tileHasWorkToDo(*tileInGroup, unit)) {
                    continue;
                }
                if (&currentTile == tileInGroup) {
                    return &currentTile;
                }
                if (!movement.canReach(*tileInGroup)) {
                    continue;
                }
                if (bestTile == nullptr ||
                    getFullPriority(*tileInGroup, unit) > getFullPriority(*bestTile, unit)) {
                    bestTile = tileInGroup;
                }
            }
            if (bestTile != nullptr) {
                return bestTile;
            }
        }

        return nullptr;
    });
}

float WorkerAutomation::getTileSelectionPriority(Tile& tile, MapUnit& unit) {
    const float basePriority = getBasePriority(tile, unit);
    const auto roadIt = roadBetweenCitiesAutomation.tilesOfRoadsMap.find(&tile);
    if (roadIt == roadBetweenCitiesAutomation.tilesOfRoadsMap.end()) {
        return basePriority;
    }
    const RoadStatus bestRoad = roadBetweenCitiesAutomation.bestRoadAvailable;
    const TileImprovement* roadImprovement = RoadStatusUtil::improvement(bestRoad, ruleSet_);
    if (roadImprovement == nullptr) {
        return basePriority;
    }

    if (static_cast<int>(tile.getUnpillagedRoad()) >= static_cast<int>(bestRoad) ||
        !unit.canBuildImprovement(*roadImprovement, tile)) {
        return basePriority;
    }

    return std::max(basePriority, roadIt->second.priority);
}

bool WorkerAutomation::isAutomationWorkableTile(const Tile& tile,
                                                const std::unordered_set<Tile*>& tilesToAvoid,
                                                const Tile& currentTile,
                                                const MapUnit& unit) const {
    const Civilization& civ = unit.getCiv();
    if (tilesToAvoid.find(const_cast<Tile*>(&tile)) != tilesToAvoid.end()) {
        return false;
    }
    if (tile.isMarkedForCreatesOneImprovement()) {
        return false;
    }

    const MapUnit* tileCivUnit = getVisibleCivilianUnit(tile, civ);
    const MapUnit* tileMilUnit = getVisibleMilitaryUnit(tile, civ);
    const bool tileSlotAvailable =
        (&tile == &currentTile) ||
        (unit.getBaseUnit().isCivilian() &&
         (tileCivUnit == nullptr || !tileCivUnit->hasUnique(UniqueType::BuildImprovements))) ||
        (unit.getBaseUnit().isMilitary() &&
         (tileMilUnit == nullptr || !tileMilUnit->hasUnique(UniqueType::BuildImprovements)));
    if (!tileSlotAvailable) {
        return false;
    }

    if (tile.owningCity != nullptr && tile.getOwner() != &civ) {
        return false;
    }
    if (tile.isCityCenter()) {
        return false;
    }
    if (roadBetweenCitiesAutomation.tilesOfRoadsMap.find(const_cast<Tile*>(&tile)) !=
        roadBetweenCitiesAutomation.tilesOfRoadsMap.end()) {
        return true;
    }

    // Don't try to improve tiles we can't benefit from at all
    const Ruleset* tileRuleset = (tile.ruleset != nullptr) ? tile.ruleset : &ruleSet_;
    const int cityWorkRange = tileRuleset->modOptions.constants.cityWorkRange;
    if (getViewableResource(tile, civ) == nullptr) {
        bool withinAnyCityRange = false;
        for (const auto& cityPtr : civ.cities) {
            if (cityPtr && cityPtr->getCenterTile().aerialDistanceTo(tile) <= cityWorkRange) {
                withinAnyCityRange = true;
                break;
            }
        }
        if (!withinAnyCityRange) {
            return false;
        }
    }

    if (tile.improvement.has_value()) {
        const TileImprovement* imp = tileRuleset->tileImprovements.getPtr(*tile.improvement);
        if (imp != nullptr && imp->hasUnique(UniqueType::AutomatedUnitsWillNotReplace) &&
            !tile.improvementIsPillaged) {
            return false;
        }
    }
    return true;
}

float WorkerAutomation::getBasePriority(const Tile& tile, const MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    const float clampedDist =
        std::clamp(static_cast<float>(tile.aerialDistanceTo(unit.getTile())) / 2.0f, 0.0f, 2.0f);
    const float unitSpecificPriority = 2.0f - clampedDist * 3.0f;

    if (const auto it = tileRankings_.find(&tile); it != tileRankings_.end()) {
        return it->second.tilePriority + unitSpecificPriority;
    }

    float priority = 0.0f;
    if (tile.getOwner() == &civ) {
        priority += 1.0f; // Inside our borders means we can do something
        if (tile.providesYield()) {
            priority += 2.0f;
        }
        if (hasFalloutEquivalent(tile)) {
            priority += 1.0f;
        }
        if (!tile.terrainFeatures.empty() && !tile.allTerrains.empty() &&
            tile.allTerrains.back() != nullptr) {
            const Terrain& lastTerrain = *tile.allTerrains.back();
            if (lastTerrain.hasUnique(UniqueType::ProductionBonusWhenRemoved)) {
                priority += 0.5f;
            } else if (lastTerrain.hasUnique(UniqueType::Vegetation)) {
                priority -= 0.3f;
            }
        } // Removing forests is good for tempo, jungles not as much

        for (const Terrain* terrain : tile.allTerrains) {
            if (terrain != nullptr && terrain->hasUnique(UniqueType::FreshWater)) {
                priority += 1.0f; // Want farms up when unlocking Civil Service
                break;
            }
        }
    }

    if (const TileResource* resource = getViewableResource(tile, civ)) {
        priority += 1.0f;
        if (resource->resourceType == ResourceType::Luxury) {
            priority += 5.0f; // Luxuries are more important than other resource types
        }
    }

    tileRankings_.insert_or_assign(&tile, TileImprovementRank(priority));
    return priority + unitSpecificPriority;
}

float WorkerAutomation::getImprovementPriority(Tile& tile, MapUnit& unit) {
    return Timers::timeThis("getImprovementPriority", [&]() -> float {
        const Civilization& civ = unit.getCiv();
        getBasePriority(tile, unit);
        TileImprovementRank& rank = tileRankings_.at(&tile);
        if (!rank.improvementPriority.has_value()) {
            // All values of rank have to be initialized
            rank.improvementPriority = -100.0f;
            rank.bestImprovement = nullptr;
            rank.repairImprovment = false;

            const TileImprovement* bestImprovement = chooseImprovement(unit, tile);
            if (bestImprovement != nullptr) {
                rank.bestImprovement = bestImprovement;
                // Increased priority if the improvement has been worked on longer
                const auto inProgress = tile.getImprovementInProgress();
                const int timeSpentPriority =
                    (inProgress.has_value() && *inProgress == bestImprovement->name)
                        ? (bestImprovement->getTurnsToBuild(civ, unit) -
                           tile.getTurnsToImprovement())
                        : 0;
                rank.improvementPriority =
                    getImprovementRanking(tile, unit, *bestImprovement) +
                    static_cast<float>(timeSpentPriority);
            }

            const TileImprovement* currentImprovement =
                tile.improvement.has_value()
                    ? ruleSet_.tileImprovements.getPtr(*tile.improvement)
                    : nullptr;
            if (currentImprovement != nullptr &&
                (tile.improvementIsPillaged || tile.roadIsPillaged) &&
                tile.owningCity != nullptr) {
                // Value repairing higher when it is quicker and already in progress
                const TileImprovement* impToRepair = tile.getImprovementToRepair();
                const int repairTurns = UnitActionsFromUniques::getRepairTurns(unit);
                int repairBonusPriority =
                    (impToRepair != nullptr ? impToRepair->getTurnsToBuild(civ, unit) : 0) -
                    repairTurns;
                const auto repairInProgress = tile.getImprovementInProgress();
                if (repairInProgress.has_value() && *repairInProgress == Constants::repair) {
                    repairBonusPriority += repairTurns - tile.getTurnsToImprovement();
                }

                const Stats repairStatDiff = getStatDiffForAlternative(
                    tile, civ, std::nullopt, false, currentImprovement);
                const float repairPriority =
                    static_cast<float>(repairBonusPriority) +
                    Automation::rankStatsValue(repairStatDiff, civ);
                if (repairPriority > *rank.improvementPriority) {
                    rank.improvementPriority = repairPriority;
                    rank.bestImprovement = nullptr;
                    rank.repairImprovment = true;
                }
            }
        }

        // A better tile than this unit can build might have been stored in the cache
        if (!rank.repairImprovment.value_or(false) &&
            (rank.bestImprovement == nullptr ||
             !unit.canBuildImprovement(*rank.bestImprovement, tile))) {
            return -100.0f;
        }
        return *rank.improvementPriority;
    });
}

float WorkerAutomation::getFullPriority(Tile& tile, MapUnit& unit) {
    return getBasePriority(tile, unit) + getImprovementPriority(tile, unit);
}

bool WorkerAutomation::tileHasWorkToDo(Tile& tile, MapUnit& unit) {
    return Timers::timeThis("tileHasWorkToDo", [&]() -> bool {
        if (getImprovementPriority(tile, unit) <= 0.0f) {
            return false;
        }
        const TileImprovementRank& tileRanking = tileRankings_.at(&tile);
        if (!(tileRanking.bestImprovement != nullptr ||
              tileRanking.repairImprovment.value_or(false))) {
            throw std::logic_error("There was an improvementPriority > 0 and nothing to do");
        }
        return true;
    });
}

const TileImprovement* WorkerAutomation::chooseImprovement(
    MapUnit& unit,
    Tile& tile,
    const std::vector<const TileImprovement*>& ignoreImprovements) {
    return Timers::timeThis("chooseImprovement", [&]() -> const TileImprovement* {
        Civilization& civ = unit.getCiv();
        if (tile.isMarkedForCreatesOneImprovement()) {
            return nullptr;
        }
        // Keep working on half-built improvements, even if unique to another civ
        if (const auto inProgress = tile.getImprovementInProgress(); inProgress.has_value()) {
            return ruleSet_.tileImprovements.getPtr(*inProgress);
        }

        const TileImprovement* currentImprovement =
            tile.improvement.has_value()
                ? ruleSet_.tileImprovements.getPtr(*tile.improvement)
                : nullptr;

        const bool stopRemoveVegetation =
            UncivGame::isCurrentInitialized() &&
            UncivGame::current().settings.stopAutomatedWorkersRemoveVegetation;
        bool tileHasVegetation = false;
        for (const Terrain* terrain : tile.allTerrains) {
            if (terrain != nullptr && terrain->hasUnique(UniqueType::Vegetation)) {
                tileHasVegetation = true;
                break;
            }
        }

        const GameContext tileUnitContext(GameContext::Params{
            .civInfo = &civ,
            .unit = &unit,
            .tile = &tile});

        gdx::OrderedMap<std::string, const TileImprovement*> potentialTileImprovements;
        for (const auto& [impName, impObj] : ruleSet_.tileImprovements) {
            const bool isIgnored =
                std::find(ignoreImprovements.begin(), ignoreImprovements.end(), &impObj) !=
                ignoreImprovements.end();
            if (isIgnored) {
                continue;
            }
            if (!unit.canBuildImprovement(impObj, tile)) {
                continue;
            }
            if (!tile.improvementFunctions.canBuildImprovement(impObj, tileUnitContext)) {
                continue;
            }
            // Properly exclude removing forest and jungle tiles for human automated workers
            if (stopRemoveVegetation && tileHasVegetation &&
                gdx::str::startsWith(impObj.name, Constants::remove) && civ.isHuman()) {
                continue;
            }
            potentialTileImprovements.insertOrAssign(impName, &impObj);
        }

        if (potentialTileImprovements.empty()) {
            return nullptr;
        }

        std::vector<const TileImprovement*> nextIgnoreImprovements;
        nextIgnoreImprovements.reserve(ignoreImprovements.size() +
                                       potentialTileImprovements.size());
        nextIgnoreImprovements.insert(nextIgnoreImprovements.end(),
                                      ignoreImprovements.begin(),
                                      ignoreImprovements.end());
        for (const auto& [impName, impPtr] : potentialTileImprovements) {
            (void)impName;
            nextIgnoreImprovements.push_back(impPtr);
        }

        const Stats currentTileStats = tile.stats.getTileStats(tile.getCity(), &civ);
        const TileImprovement* bestBuildableImprovement = nullptr;
        float bestBuildableRanking = 0.0f;

        for (const auto& [impName, impPtr] : potentialTileImprovements) {
            (void)impName;
            const float ranking = getImprovementRanking(
                tile, unit, *impPtr, &currentTileStats, nextIgnoreImprovements);
            if (ranking > 0.0f &&
                (bestBuildableImprovement == nullptr || ranking > bestBuildableRanking)) {
                bestBuildableRanking = ranking;
                bestBuildableImprovement = impPtr;
            }
        }

        const Terrain* lastTerrain =
            !tile.allTerrains.empty() ? tile.allTerrains.back() : nullptr;
        const TileImprovement* removeNullifyYields = nullptr;
        if (lastTerrain != nullptr && lastTerrain->hasUnique(UniqueType::NullifyYields)) {
            if (auto* ptr = potentialTileImprovements.getPtr(
                    std::string(Constants::remove) + lastTerrain->name)) {
                removeNullifyYields = *ptr;
            }
        }

        const bool automatedWorkersReplaceImprovements =
            UncivGame::isCurrentInitialized()
                ? UncivGame::current().settings.automatedWorkersReplaceImprovements
                : true;
        const std::optional<bool> fullAutoPlayAI = resolveIsAutoPlayingAndFullAutoPlayAI();
        if (currentImprovement != nullptr && civ.isHuman() &&
            !automatedWorkersReplaceImprovements &&
            fullAutoPlayAI.has_value() && !(*fullAutoPlayAI)) {
            // Removing fallout restores the tile without replacing its improvement
            bestBuildableImprovement = removeNullifyYields;
        }

        auto isRemovable = [&potentialTileImprovements](const Terrain& terrain) -> bool {
            return potentialTileImprovements.contains(std::string(Constants::remove) + terrain.name);
        };

        const TileResource* resource = getViewableResource(tile, civ);
        const TileImprovement* improvementForResource = nullptr;
        if (resource != nullptr) {
            if (!tile.terrainFeatures.empty() && lastTerrain != nullptr &&
                lastTerrain->unbuildable && isRemovable(*lastTerrain) &&
                !tile.providesResources(civ) &&
                !isResourceImprovementAllowedOnFeature(tile, *resource, potentialTileImprovements)) {
                if (auto* ptr = potentialTileImprovements.getPtr(
                        std::string(Constants::remove) + lastTerrain->name)) {
                    improvementForResource = *ptr;
                }
            } else {
                float bestResourceImpRank = -std::numeric_limits<float>::infinity();
                for (const std::string& resImpName : resource->getImprovements()) {
                    const TileImprovement* const* impPtrPtr =
                        potentialTileImprovements.getPtr(resImpName);
                    if (impPtrPtr == nullptr || *impPtrPtr == nullptr) {
                        continue;
                    }
                    const TileImprovement* candidate = *impPtrPtr;
                    const float rankVal = getImprovementRanking(
                        tile, unit, *candidate, nullptr, nextIgnoreImprovements);
                    if (improvementForResource == nullptr || rankVal > bestResourceImpRank) {
                        bestResourceImpRank = rankVal;
                        improvementForResource = candidate;
                    }
                }
            }
        }

        // Conduct the improvement selection hierarchy in one place
        if (bestBuildableImprovement != nullptr && bestBuildableImprovement->isRoad()) {
            return bestBuildableImprovement;
        }

        // For bonus resources we want the highest-yield improvement, not necessarily resource-specific
        if (improvementForResource != nullptr && resource != nullptr &&
            resource->resourceType != ResourceType::Bonus) {
            return (improvementForResource == currentImprovement) ? removeNullifyYields
                                                                  : improvementForResource;
        }

        // If this is a non-bonus resource with improvements we can see, but can't build, don't overwrite
        if (resource != nullptr && resource->resourceType != ResourceType::Bonus &&
            !resource->getImprovements().empty()) {
            return removeNullifyYields;
        }

        if (bestBuildableImprovement == nullptr) {
            return nullptr;
        }

        if (tile.improvement.has_value()) {
            const TileImprovement* existingImp =
                ruleSet_.tileImprovements.getPtr(*tile.improvement);
            if (existingImp != nullptr &&
                getImprovementRanking(tile, unit, *existingImp, nullptr, nextIgnoreImprovements) >
                    getImprovementRanking(tile, unit, *bestBuildableImprovement, nullptr,
                                          nextIgnoreImprovements)) {
                return nullptr; // What we have is better, even if pillaged we should repair it
            }
        }

        if (lastTerrain != nullptr && isRemovable(*lastTerrain) &&
            (Automation::rankStatsValue(*lastTerrain, civ) < 0.0f ||
             lastTerrain->hasUnique(UniqueType::NullifyYields))) {
            if (auto* ptr = potentialTileImprovements.getPtr(
                    std::string(Constants::remove) + lastTerrain->name)) {
                return *ptr;
            }
        }

        return bestBuildableImprovement;
    });
}

float WorkerAutomation::getImprovementRanking(
    Tile& tile,
    MapUnit& unit,
    const TileImprovement& improvement,
    const Stats* currentTileStats,
    const std::vector<const TileImprovement*>& ignoreImprovements) {
    Civilization& civ = unit.getCiv();

    // Add the value of roads if we want to build it here
    if (improvement.isRoad() &&
        RoadStatusUtil::improvement(roadBetweenCitiesAutomation.bestRoadAvailable, ruleSet_) ==
            &improvement) {
        const auto roadIt = roadBetweenCitiesAutomation.tilesOfRoadsMap.find(&tile);
        if (roadIt != roadBetweenCitiesAutomation.tilesOfRoadsMap.end()) {
            const float value =
                roadIt->second.priority - WorkerAutomationConst::connectRoadPriorityOffset;
            return value;
        }
    }

    // If this tile is not in our territory or neighboring it, it has no value
    if (tile.getOwner() != &civ) {
        bool allowedOutsideBorders = false;
        if (improvement.hasUnique(UniqueType::CanBuildOutsideBorders)) {
            const Ruleset* tileRuleset = (tile.ruleset != nullptr) ? tile.ruleset : &ruleSet_;
            const int cityWorkRange = tileRuleset->modOptions.constants.cityWorkRange;
            for (const Tile* neighbor : tile.neighbors()) {
                if (neighbor == nullptr || !neighbor->isExplored(civ)) {
                    continue;
                }
                const City* owningCity = neighbor->owningCity;
                if (neighbor->getOwner() == &civ && owningCity != nullptr &&
                    tile.aerialDistanceTo(owningCity->getCenterTile()) <= cityWorkRange) {
                    allowedOutsideBorders = true;
                    break;
                }
            }
        }
        if (!allowedOutsideBorders) {
            return 0.0f;
        }
    }

    Stats stats = getStatDiffForAlternative(
        tile, civ, std::nullopt, false, &improvement, currentTileStats);

    improvement.forEachMatchingUnique(
        UniqueType::ImprovementStatsForAdjacencies,
        GameContext::emptyState(),
        [&](const Unique& unique) {
            if (unique.params.size() >= 2 && unique.params[1] == improvement.name) {
                // For Moai-like improvements, add the yields of future self-adjacencies
                int eligibleNeighbors = 0;
                for (const Tile* neighbor : tile.neighbors()) {
                    if (neighbor != nullptr && neighbor->isExplored(civ) &&
                        neighbor->improvement != improvement.name &&
                        neighbor->improvementFunctions.canBuildImprovement(improvement, civ.state)) {
                        ++eligibleNeighbors;
                    }
                }
                stats.add(unique.stats().times(static_cast<float>(eligibleNeighbors)));
            }
        });

    const TileResource* viewableResource = getViewableResource(tile, civ);
    bool isResourceImprovedByNewImprovement =
        (viewableResource != nullptr && viewableResource->isImprovedBy(improvement.name));

    if (gdx::str::startsWith(improvement.name, Constants::remove)) {
        // Look beyond the removal at the final improvement that will be built on this tile
        const std::string removalObject =
            gdx::str::replaceAll(improvement.name, Constants::remove, "");
        std::optional<std::string> removedFeature;
        for (const std::string& feature : tile.terrainFeatures) {
            if (feature == removalObject) {
                removedFeature = feature;
                break;
            }
        }
        const bool removeExistingImprovement =
            (tile.improvement.has_value() && *tile.improvement == removalObject);

        if (removedFeature.has_value() || removeExistingImprovement) {
            Tile newTile = tile.clone(false);
            newTile.setTerrainTransients();
            if (removedFeature.has_value()) {
                newTile.removeTerrainFeature(*removedFeature);
            }
            if (removeExistingImprovement) {
                newTile.removeImprovement();
            }

            const TileImprovement* wantedFinalImprovement =
                chooseImprovement(unit, newTile, ignoreImprovements);
            if (wantedFinalImprovement != nullptr) {
                const Stats statDiff = getStatDiffForAlternative(
                    newTile, civ, std::nullopt, false, wantedFinalImprovement);
                stats.add(statDiff);
                // Account for the resource potentially being improved by the final improvement
                const TileResource* rawRes = getRawResource(newTile);
                isResourceImprovedByNewImprovement =
                    (rawRes != nullptr && rawRes->isImprovedBy(wantedFinalImprovement->name));
                if (!tile.terrainFeatures.empty() && !tile.allTerrains.empty() &&
                    tile.allTerrains.back() != nullptr &&
                    tile.allTerrains.back()->hasUnique(UniqueType::ProductionBonusWhenRemoved)) {
                    // Gaining tempo by chopping the forest
                    stats.add(Stat::Production, 0.5f);
                }
            }
        }
    }

    // Upstream Kotlin calls non-mutating `stats.div(3f)` without reassigning `stats`;
    // preserve exact upstream evaluation behavior.
    if (tile.getOwner() != &civ) {
        static_cast<void>(stats.div(3.0f));
    }

    float value = Automation::rankStatsValue(stats, civ);

    // Calculate the bonus from gaining resources, which isn't included in stats above
    const TileResource* resource = getRawResource(tile);
    const TileImprovement* currentImprovement =
        tile.improvement.has_value() ? ruleSet_.tileImprovements.getPtr(*tile.improvement)
                                     : nullptr;
    if (resource != nullptr) {
        if (resource->resourceType != ResourceType::Bonus) {
            // Always build resource-specific improvements for luxuries and strategics
            if (currentImprovement != nullptr && resource->isImprovedBy(*currentImprovement)) {
                value -= 2.0f;
            }
            if (isResourceImprovedByNewImprovement) {
                value += 2.0f;
            }
        } else {
            // For bonus resources, build just enough resource-specific improvements to unlock
            // buildings like Stone Works / Stable, otherwise farms are preferred
            if (currentImprovement != nullptr && resource->isImprovedBy(*currentImprovement)) {
                value -= 0.3f;
            }
            if (isResourceImprovedByNewImprovement) {
                bool anySameImpNearby = false;
                for (const Tile* nearby : tile.getTilesInDistance(4)) {
                    if (nearby != nullptr && nearby->isExplored(civ) &&
                        nearby->improvement == improvement.name) {
                        anySameImpNearby = true;
                        break;
                    }
                }
                if (!anySameImpNearby) {
                    value += 0.3f;
                }
            }
        }
    }

    if (currentImprovement != nullptr && isImprovementProbablyAFort(*currentImprovement)) {
        // Replace/build improvements on other tiles before replacing existing forts
        value /= 2.0f;
    }

    return value;
}

float WorkerAutomation::getImprovementRanking(Tile& tile,
                                              MapUnit& unit,
                                              const std::string& improvementName,
                                              const Stats* currentTileStats) {
    return Timers::timeThis("getImprovementRanking", [&]() -> float {
        const TileImprovement& improvement = ruleSet_.tileImprovements.at(improvementName);
        return getImprovementRanking(tile, unit, improvement, currentTileStats);
    });
}

bool WorkerAutomation::isResourceImprovementAllowedOnFeature(
    const Tile& tile,
    const TileResource& resource,
    const gdx::OrderedMap<std::string, const TileImprovement*>& potentialTileImprovements) {
    if (tile.ruleset == nullptr) {
        return false;
    }
    for (const std::string& resourceImprovementName : resource.getImprovements()) {
        const TileImprovement* const* impPtrPtr =
            potentialTileImprovements.getPtr(resourceImprovementName);
        if (impPtrPtr == nullptr || *impPtrPtr == nullptr) {
            continue;
        }
        const TileImprovement& resourceImprovement = **impPtrPtr;
        for (const std::string& featureName : tile.terrainFeatures) {
            const Terrain* feature = tile.ruleset->terrains.getPtr(featureName);
            if (feature != nullptr && resourceImprovement.isAllowedOnFeature(*feature)) {
                return true;
            }
        }
    }
    return false;
}

bool WorkerAutomation::isImprovementProbablyAFort(const TileImprovement& improvement) const {
    return improvement.hasUnique(UniqueType::DefensiveBonus);
}

bool WorkerAutomation::automateWorkBoats(MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    const Tile& unitTile = unit.getTile();
    UnitMovement& movement = getUnitMovement(unit);

    std::vector<Tile*> candidates;
    for (const auto& cityPtr : civ.cities) {
        if (!cityPtr) {
            continue;
        }
        for (Tile* tile : cityPtr->getTiles()) {
            if (tile != nullptr && hasWorkableSeaResource(*tile, civ) &&
                (&unitTile == tile || movement.canMoveTo(*tile))) {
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

    Tile* closestReachableResource = nullptr;
    for (Tile* tile : candidates) {
        if (movement.canReach(*tile) && isNotBonusResourceOrWorkable(*tile, civ)) {
            closestReachableResource = tile;
            break;
        }
    }
    if (closestReachableResource == nullptr) {
        return false;
    }

    movement.headTowards(*closestReachableResource);
    if (&unit.getTile() != closestReachableResource) {
        return true; // Moving counts as progress
    }

    return UnitActions::invokeUnitAction(unit, UnitActionType::CreateImprovement);
}

// ============================================================================
// Companion static helpers
// ============================================================================

bool WorkerAutomation::hasFalloutEquivalent(const Tile& tile) {
    if (tile.ruleset == nullptr) {
        return tile.hasFalloutEquivalent();
    }
    for (const std::string& featureName : tile.terrainFeatures) {
        const Terrain* terrain = tile.ruleset->terrains.getPtr(featureName);
        if (terrain != nullptr && terrain->hasUnique(UniqueType::NullifyYields)) {
            return true;
        }
    }
    return false;
}

bool WorkerAutomation::hasWorkableSeaResource(const Tile& tile, const Civilization& civ) {
    const TileResource* resource = getViewableResource(tile, civ);
    if (resource == nullptr || !tile.isWater) {
        return false;
    }
    if (tile.improvement.has_value() && resource->isImprovedBy(*tile.improvement)) {
        return false;
    }
    if (tile.ruleset == nullptr) {
        return false;
    }
    for (const std::string& impName : resource->getImprovements()) {
        const TileImprovement* imp = tile.ruleset->tileImprovements.getPtr(impName);
        if (imp != nullptr && tile.improvementFunctions.canBuildImprovement(*imp, civ.state)) {
            return true;
        }
    }
    return false;
}

bool WorkerAutomation::isNotBonusResourceOrWorkable(const Tile& tile, const Civilization& civ) {
    const TileResource* resource = getViewableResource(tile, civ);
    if (resource == nullptr) {
        throw std::logic_error("isNotBonusResourceOrWorkable called on tile without a viewable resource");
    }
    if (resource->resourceType != ResourceType::Bonus) {
        return true;
    }
    Tile* nonConstTile = const_cast<Tile*>(&tile);
    for (const auto& cityPtr : civ.cities) {
        if (cityPtr && cityPtr->tilesInRange.contains(nonConstTile)) {
            return true;
        }
    }
    return false;
}

} // namespace unciv::logic::automation::unit
