#include "unciv/view/TileView.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/civilization/ThreatManager.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/MapPathing.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/utils/DebugUtils.hpp"
#include "unciv/view/CityConstructionsView.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/ForeignMapUnitView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/PathingMapView.hpp"
#include "unciv/view/RoadPathingCache.hpp"
#include "unciv/view/TileMapView.hpp"

#include <algorithm>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::view {

namespace {

std::mutex& tileViewHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileView::RuntimeHooks& tileViewHooksSlot() {
    static TileView::RuntimeHooks hooks;
    return hooks;
}

TileView::RuntimeHooks currentTileViewHooks() {
    std::lock_guard<std::mutex> lock(tileViewHooksMutex());
    return tileViewHooksSlot();
}

void ensureTileViewRuntimeHooksOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { TileView::registerRuntimeHooks(); });
}

std::shared_ptr<TileView> makeSharedTileView(GameView* gameView,
                                             logic::map::tile::Tile& tile,
                                             logic::civilization::Civilization* viewer,
                                             bool spectatorMode) {
    if (gameView != nullptr) {
        return std::make_shared<TileView>(gameView->tileMapView.getTile(tile));
    }
    (void)viewer;
    (void)spectatorMode;
    return std::make_shared<TileView>(TileView::forSingleTile(tile));
}

} // namespace

void TileView::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tileViewHooksMutex());
    tileViewHooksSlot() = std::move(hooks);
}

TileView::RuntimeHooks TileView::getRuntimeHooks() {
    return currentTileViewHooks();
}

void TileView::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tileViewHooksMutex());
    tileViewHooksSlot() = RuntimeHooks{};
}

void TileView::registerRuntimeHooks() {
    {
        auto autoHooks = logic::automation::Automation::getRuntimeHooks();
        if (!autoHooks.getTileViewTile) {
            autoHooks.getTileViewTile = [](const TileView& tv) -> const logic::map::tile::Tile* {
                return static_cast<const logic::map::tile::Tile*>(tv.wrappedIdentity());
            };
            logic::automation::Automation::setRuntimeHooks(std::move(autoHooks));
        }
    }
    {
        auto threatHooks = logic::automation::civilization::ThreatManager::getRuntimeHooks();
        if (!threatHooks.getTileViewTile) {
            threatHooks.getTileViewTile = [](const TileView& tv) -> logic::map::tile::Tile* {
                return const_cast<logic::map::tile::Tile*>(
                    static_cast<const logic::map::tile::Tile*>(tv.wrappedIdentity()));
            };
            logic::automation::civilization::ThreatManager::setRuntimeHooks(std::move(threatHooks));
        }
    }
    {
        auto civHooks = CivView::getRuntimeHooks();
        if (!civHooks.unwrapTileView) {
            civHooks.unwrapTileView = [](const TileView& tv) -> const logic::map::tile::Tile* {
                return static_cast<const logic::map::tile::Tile*>(tv.wrappedIdentity());
            };
            CivView::setRuntimeHooks(std::move(civHooks));
        }
    }
    {
        auto cityHooks = CityView::getRuntimeHooks();
        if (!cityHooks.getTileView) {
            cityHooks.getTileView = makeSharedTileView;
        }
        if (!cityHooks.unwrapTileView) {
            cityHooks.unwrapTileView = [](const TileView& tv) -> logic::map::tile::Tile* {
                return const_cast<logic::map::tile::Tile*>(
                    static_cast<const logic::map::tile::Tile*>(tv.wrappedIdentity()));
            };
        }
        if (!cityHooks.getTileViewExploredTilesInDistance) {
            cityHooks.getTileViewExploredTilesInDistance =
                [](const TileView& tv, int distance) -> std::vector<std::shared_ptr<TileView>> {
                const auto explored = tv.getExploredTilesInDistance(distance);
                std::vector<std::shared_ptr<TileView>> out;
                out.reserve(explored.size());
                for (const auto& t : explored) {
                    out.push_back(std::make_shared<TileView>(t));
                }
                return out;
            };
        }
        if (!cityHooks.getTileViewOwner) {
            cityHooks.getTileViewOwner =
                [](const TileView& tv) -> std::optional<ForeignCivView> {
                ForeignCivView* owner = tv.getOwner();
                if (owner == nullptr) {
                    return std::nullopt;
                }
                return *owner;
            };
        }
        CityView::setRuntimeHooks(std::move(cityHooks));
    }
    {
        auto ccHooks = CityConstructionsView::getRuntimeHooks();
        if (!ccHooks.getTileView) {
            ccHooks.getTileView = makeSharedTileView;
        }
        if (!ccHooks.unwrapTileView) {
            ccHooks.unwrapTileView = [](const TileView& tv) -> logic::map::tile::Tile* {
                return const_cast<logic::map::tile::Tile*>(
                    static_cast<const logic::map::tile::Tile*>(tv.wrappedIdentity()));
            };
        }
        CityConstructionsView::setRuntimeHooks(std::move(ccHooks));
    }
    {
        auto fcHooks = ForeignCityView::getRuntimeHooks();
        if (!fcHooks.getTileView) {
            fcHooks.getTileView = makeSharedTileView;
        }
        if (!fcHooks.getTileViewPosition) {
            fcHooks.getTileViewPosition = [](const TileView& tv) -> logic::map::HexCoord {
                return tv.position();
            };
        }
        ForeignCityView::setRuntimeHooks(std::move(fcHooks));
    }
    {
        auto fmuHooks = ForeignMapUnitView::getRuntimeHooks();
        if (!fmuHooks.getTileView) {
            fmuHooks.getTileView = makeSharedTileView;
        }
        ForeignMapUnitView::setRuntimeHooks(std::move(fmuHooks));
    }
    {
        auto muHooks = MapUnitView::getRuntimeHooks();
        if (!muHooks.getTileView) {
            muHooks.getTileView = makeSharedTileView;
        }
        if (!muHooks.unwrapTileView) {
            muHooks.unwrapTileView = [](const TileView& tv) -> logic::map::tile::Tile* {
                return const_cast<logic::map::tile::Tile*>(
                    static_cast<const logic::map::tile::Tile*>(tv.wrappedIdentity()));
            };
        }
        if (!muHooks.getTileViewPosition) {
            muHooks.getTileViewPosition = [](const TileView& tv) -> logic::map::HexCoord {
                return tv.position();
            };
        }
        if (!muHooks.getTileViewImprovementInProgress) {
            muHooks.getTileViewImprovementInProgress =
                [](const TileView& tv) -> std::optional<std::string> {
                return tv.improvementInProgress();
            };
        }
        if (!muHooks.getGameViewTurn) {
            muHooks.getGameViewTurn = [](const GameView* gv) -> int {
                return gv != nullptr ? gv->getTurn() : 0;
            };
        }
        MapUnitView::setRuntimeHooks(std::move(muHooks));
    }
}

TileView::TileView(logic::map::tile::Tile& tile,
                   TileMapView& tileMapViewRef,
                   logic::civilization::Civilization* viewer,
                   bool spectatorModeVal)
    : View<logic::map::tile::Tile>(tile, viewer, spectatorModeVal),
      tile_(&tile),
      tileMapView_(&tileMapViewRef) {
    ensureTileViewRuntimeHooksOnce();
}

TileView::TileView(std::shared_ptr<logic::map::tile::Tile> ownedTile,
                   TileMapView& tileMapViewRef,
                   logic::civilization::Civilization* viewer,
                   bool spectatorModeVal)
    : View<logic::map::tile::Tile>(std::move(ownedTile), viewer, spectatorModeVal),
      tile_(wrappedPtr()),
      tileMapView_(&tileMapViewRef) {
    ensureTileViewRuntimeHooksOnce();
}

CivView* TileView::getCivView() const {
    auto* gameView = tileMapView_->gameView();
    return gameView != nullptr ? &gameView->civView : nullptr;
}

std::optional<ForeignCityView> TileView::toForeignCityView(logic::city::City& city) const {
    auto* viewer = viewerPtr();
    if (viewer == nullptr) {
        return std::nullopt;
    }
    auto* gameView = tileMapView_->gameView();
    if (gameView == nullptr) {
        return std::nullopt;
    }
    return ForeignCityView(city, *viewer, spectatorMode, gameView);
}

std::optional<ForeignCityView> TileView::owningCity() const {
    if (tile_->owningCity == nullptr) {
        return std::nullopt;
    }
    return toForeignCityView(*tile_->owningCity);
}

std::optional<ForeignCityView> TileView::getCity() const {
    auto* city = tile_->getCity();
    if (city == nullptr) {
        return std::nullopt;
    }
    return toForeignCityView(*city);
}

std::optional<ForeignCityView> TileView::getWorkingCity() const {
    auto* city = tile_->getWorkingCity();
    if (city == nullptr) {
        return std::nullopt;
    }
    return toForeignCityView(*city);
}

ForeignCivView* TileView::getOwner() const {
    auto* owner = tile_->getOwner();
    if (owner == nullptr || viewerPtr() == nullptr) {
        return nullptr;
    }
    auto* gameView = tileMapView_->gameView();
    if (gameView == nullptr) {
        return nullptr;
    }
    return &gameView->getForeignCivView(*owner);
}

bool TileView::isVisible(const logic::map::mapunit::MapUnit& unit) const {
    auto* viewer = viewerPtr();
    if (viewer == nullptr) {
        return false;
    }
    return utils::DebugUtils::VISIBLE_MAP || unit.isVisibleTo(*viewer);
}

ForeignMapUnitView TileView::toForeignMapUnitView(logic::map::mapunit::MapUnit& unit) const {
    auto* gameView = tileMapView_->gameView();
    if (gameView == nullptr) {
        throw std::logic_error("TileView::toForeignMapUnitView requires non-null GameView");
    }
    return gameView->getForeignMapUnitView(unit);
}

std::optional<ForeignMapUnitView> TileView::civilianUnit() const {
    auto* unit = tile_->civilianUnit.get();
    if (unit == nullptr || !isVisible(*unit)) {
        return std::nullopt;
    }
    return toForeignMapUnitView(*unit);
}

std::optional<ForeignMapUnitView> TileView::militaryUnit() const {
    auto* unit = tile_->militaryUnit.get();
    if (unit == nullptr || !isVisible(*unit)) {
        return std::nullopt;
    }
    return toForeignMapUnitView(*unit);
}

std::vector<ForeignMapUnitView> TileView::getVisibleUnits() const {
    std::vector<ForeignMapUnitView> result;
    if (viewerPtr() == nullptr) {
        return result;
    }
    for (auto* unit : tile_->getUnits()) {
        if (unit != nullptr && isVisible(*unit)) {
            result.push_back(toForeignMapUnitView(*unit));
        }
    }
    return result;
}

std::shared_ptr<CombatantView> TileView::getCombatant() const {
    if (viewerPtr() == nullptr || !isExplored()) {
        return nullptr;
    }
    auto* gameView = tileMapView_->gameView();
    if (gameView == nullptr) {
        return nullptr;
    }
    const RuntimeHooks hooks = currentTileViewHooks();

    if (tile_->isCityCenter()) {
        auto* city = tile_->getCity();
        if (city == nullptr) {
            return nullptr;
        }
        auto cityCombatant = gameView->getForeignCityView(*city).asCombatant();
        if (!cityCombatant) {
            return nullptr;
        }
        if (hooks.cityCombatantToCombatantView) {
            return hooks.cityCombatantToCombatantView(cityCombatant);
        }
        throw std::logic_error(
            "TileView::RuntimeHooks::cityCombatantToCombatantView is not registered");
    }

    auto* mil = tile_->militaryUnit.get();
    if (mil != nullptr && isVisible(*mil)) {
        auto unitCombatant = toForeignMapUnitView(*mil).asCombatant();
        if (!unitCombatant) {
            return nullptr;
        }
        if (hooks.unitCombatantToCombatantView) {
            return hooks.unitCombatantToCombatantView(unitCombatant);
        }
        throw std::logic_error(
            "TileView::RuntimeHooks::unitCombatantToCombatantView is not registered");
    }
    auto* civ = tile_->civilianUnit.get();
    if (civ != nullptr && isVisible(*civ)) {
        auto unitCombatant = toForeignMapUnitView(*civ).asCombatant();
        if (!unitCombatant) {
            return nullptr;
        }
        if (hooks.unitCombatantToCombatantView) {
            return hooks.unitCombatantToCombatantView(unitCombatant);
        }
        throw std::logic_error(
            "TileView::RuntimeHooks::unitCombatantToCombatantView is not registered");
    }
    return nullptr;
}

logic::map::HexCoord TileView::position() const {
    return tile_->position;
}

bool TileView::isExplored() const {
    auto* viewer = viewerPtr();
    return viewer == nullptr || tile_->isExplored(*viewer);
}

bool TileView::isVisible() const {
    auto* viewer = viewerPtr();
    return viewer == nullptr || tile_->isVisible(*viewer);
}

bool TileView::isForceVisible() const {
    if (viewerPtr() == nullptr || utils::DebugUtils::VISIBLE_MAP) {
        return true;
    }
    const auto* civView = getCivView();
    return civView != nullptr && civView->isMapRevealed();
}

std::vector<TileView*> TileView::getNeighbors() const {
    std::vector<TileView*> result;
    auto* viewer = viewerPtr();
    const auto& rawNeighbors = tile_->neighbors();
    result.reserve(rawNeighbors.size());
    for (auto* neighbor : rawNeighbors) {
        if (neighbor != nullptr && (viewer == nullptr || neighbor->isExplored(*viewer))) {
            result.push_back(&tileMapView_->getTile(*neighbor));
        }
    }
    return result;
}

int TileView::getNeighborClockPosition(const TileView& neighbor) const {
    if (tile_->tileMap == nullptr) {
        throw std::logic_error("TileView::getNeighborClockPosition: tileMap is null");
    }
    return tile_->tileMap->getNeighborTileClockPosition(*tile_, unwrapView(neighbor));
}

const gdx::OrderedSet<std::string>& TileView::getCachedTerrainNameSet() const {
    return tile_->cachedTerrainData().terrainNameSet;
}

std::vector<TileView> TileView::getExploredTilesAtDistance(int distance) const {
    std::vector<TileView> result;
    auto* viewer = viewerPtr();
    for (auto* t : tile_->getTilesAtDistance(distance)) {
        if (t != nullptr && (viewer == nullptr || t->isExplored(*viewer))) {
            result.push_back(tileMapView_->getTile(*t));
        }
    }
    return result;
}

int TileView::estimateUnexploredTilesAtDistance(int distance) const {
    const int exploredCount = static_cast<int>(getExploredTilesAtDistance(distance).size());
    return (std::max)(0, 6 * distance - exploredCount);
}

std::vector<TileView> TileView::getExploredTilesInDistance(int distance) const {
    std::vector<TileView> result;
    auto* viewer = viewerPtr();
    for (auto* t : tile_->getTilesInDistance(distance)) {
        if (t != nullptr && (viewer == nullptr || t->isExplored(*viewer))) {
            result.push_back(tileMapView_->getTile(*t));
        }
    }
    return result;
}

int TileView::countUnexploredNeighbors() const {
    auto* viewer = viewerPtr();
    if (viewer == nullptr || !tile_->isExplored(*viewer)) {
        return 0;
    }
    int count = 0;
    for (const auto* neighbor : tile_->neighbors()) {
        if (neighbor != nullptr && !neighbor->isExplored(*viewer)) {
            ++count;
        }
    }
    return count;
}

bool TileView::isCityCenter() const {
    return tile_->isCityCenter();
}

int TileView::getContinent() const {
    return tile_->getContinent();
}

bool TileView::isAdjacentToRiver() const {
    return tile_->isAdjacentToRiver();
}

bool TileView::hasConnection() const {
    auto* viewer = viewerPtr();
    return viewer != nullptr && tile_->hasConnection(*viewer);
}

bool TileView::isValidRoadPathTile() const {
    auto* viewer = viewerPtr();
    return viewer != nullptr && logic::map::MapPathing::isValidRoadPathTile(*viewer, *tile_);
}

PathingMapView TileView::getRoadPathingMap(logic::civilization::Civilization& viewerRef,
                                           RoadPathingCache& cache) const {
    return cache.getOrPut(*this, [&]() {
        return PathingMapView(
            logic::map::pathingmap::PathingMap::createRoadPathingMap(viewerRef, *tile_),
            *tileMapView_,
            &viewerRef);
    });
}

std::optional<std::vector<TileView>> TileView::getRoadPath(const TileView& destination,
                                                           RoadPathingCache& cache) const {
    auto* viewer = viewerPtr();
    if (viewer == nullptr) {
        return std::nullopt;
    }
    if (UncivGame::isCurrentInitialized() && UncivGame::Current->settings.useAStarPathfinding) {
        return getRoadPathingMap(*viewer, cache).getShortestPath(destination);
    }
    const bool thisFirst = tile_->zeroBasedIndex < destination.tile_->zeroBasedIndex;
    auto* startTile = thisFirst ? tile_ : destination.tile_;
    auto* endTile = thisFirst ? destination.tile_ : tile_;
    const auto rawPath = logic::map::MapPathing::getRoadPath(*viewer, *startTile, *endTile);
    if (!rawPath.has_value()) {
        return std::nullopt;
    }
    std::vector<TileView> result;
    result.reserve(rawPath->size());
    for (auto* t : *rawPath) {
        if (t != nullptr) {
            result.push_back(tileMapView_->getTile(*t));
        }
    }
    return result;
}

std::optional<std::vector<TileView>> TileView::getRoadPathToAny(
    const std::unordered_set<TileView>& destinations,
    int maxBfsReachPadding,
    RoadPathingCache& cache) const {
    auto* viewer = viewerPtr();
    if (viewer == nullptr || destinations.empty()) {
        return std::nullopt;
    }
    int minDist = (std::numeric_limits<int>::max)();
    for (const auto& dest : destinations) {
        minDist = (std::min)(minDist, dest.aerialDistanceTo(*this));
    }
    const int maxTurns = maxBfsReachPadding + minDist;
    const PathingMapView pathingMap = getRoadPathingMap(*viewer, cache);
    const auto otherCity = pathingMap.bfsUntilMatchingTile(
        maxTurns, [&](const TileView& candidate) { return destinations.count(candidate) > 0U; });
    if (!otherCity.has_value()) {
        return std::nullopt;
    }
    return pathingMap.getShortestPath(*otherCity);
}

std::optional<std::vector<TileView>> TileView::getRoadPathToAny(
    const gdx::OrderedSet<TileView>& destinations,
    int maxBfsReachPadding,
    RoadPathingCache& cache) const {
    std::unordered_set<TileView> destSet;
    destSet.reserve(destinations.size());
    for (const auto& dest : destinations) {
        destSet.insert(dest);
    }
    return getRoadPathToAny(destSet, maxBfsReachPadding, cache);
}

bool TileView::isWorked() const {
    return tile_->isWorked();
}

bool TileView::isBlockaded() const {
    return tile_->isBlockaded();
}

bool TileView::providesYield() const {
    return tile_->providesYield();
}

bool TileView::isLocked() const {
    return tile_->isLocked();
}

bool TileView::isImpassible() const {
    return tile_->isImpassible();
}

bool TileView::canPillageTileImprovement() const {
    return tile_->canPillageTileImprovement();
}

bool TileView::canPillageRoad() const {
    return tile_->canPillageRoad();
}

ForeignCivView* TileView::getRoadOwner() const {
    auto* owner = tile_->getRoadOwner();
    if (owner == nullptr || viewerPtr() == nullptr) {
        return nullptr;
    }
    auto* gameView = tileMapView_->gameView();
    if (gameView == nullptr) {
        return nullptr;
    }
    return &gameView->getForeignCivView(*owner);
}

bool TileView::isBarbarianEncampment() const {
    return tile_->isBarbarianEncampment();
}

bool TileView::isFriendlyTerritory() const {
    auto* viewer = viewerPtr();
    return viewer != nullptr && tile_->isFriendlyTerritory(*viewer);
}

bool TileView::isAdjacentTo(std::string_view terrainFilter) const {
    return tile_->isAdjacentTo(terrainFilter);
}

float TileView::getDefensiveBonus() const {
    return tile_->getDefensiveBonus();
}

int TileView::aerialDistanceTo(const TileView& other) const {
    return tile_->aerialDistanceTo(unwrapView(other));
}

std::optional<std::string> TileView::getShownImprovement() const {
    return tile_->getShownImprovement(viewerPtr());
}

const std::string& TileView::baseTerrain() const {
    return tile_->baseTerrain;
}

const std::vector<std::string>& TileView::terrainFeatures() const {
    return tile_->terrainFeatures;
}

const models::ruleset::tile::TileResource* TileView::getViewableResource(
    const CivView* viewingCiv) const {
    const auto* resourceObj = tile_->tileResource();
    if (resourceObj == nullptr) {
        return nullptr;
    }
    return (viewingCiv == nullptr || viewingCiv->canSeeResource(*resourceObj)) ? resourceObj
                                                                               : nullptr;
}

const std::optional<std::string>& TileView::resource() const {
    return tile_->resource;
}

int TileView::resourceAmount() const {
    return tile_->resourceAmount;
}

const std::optional<std::string>& TileView::naturalWonder() const {
    return tile_->naturalWonder;
}

logic::map::tile::RoadStatus TileView::roadStatus() const {
    return tile_->roadStatus;
}

bool TileView::roadIsPillaged() const {
    return tile_->roadIsPillaged;
}

bool TileView::improvementIsPillaged() const {
    return tile_->improvementIsPillaged;
}

std::optional<std::string> TileView::improvementInProgress() const {
    return tile_->improvementInProgress();
}

const std::optional<std::string>& TileView::improvement() const {
    return tile_->improvement;
}

int TileView::turnsToImprovement() const {
    return tile_->turnsToImprovement();
}

int TileView::tileHeight() const {
    return tile_->tileHeight;
}

const models::ruleset::tile::TileImprovement* TileView::getImprovementToRepair() const {
    return tile_->getImprovementToRepair();
}

bool TileView::isMarkedForCreatesOneImprovement() const {
    return tile_->isMarkedForCreatesOneImprovement();
}

bool TileView::isLand() const {
    return tile_->isLand;
}

bool TileView::isWater() const {
    return tile_->isWater;
}

bool TileView::hasBottomRightRiver() const {
    return tile_->hasBottomRightRiver;
}

bool TileView::hasBottomRiver() const {
    return tile_->hasBottomRiver;
}

bool TileView::hasBottomLeftRiver() const {
    return tile_->hasBottomLeftRiver;
}

const models::ruleset::Ruleset& TileView::getRuleset() const {
    if (tile_->ruleset == nullptr) {
        throw std::logic_error("TileView::getRuleset: tile ruleset is null");
    }
    return *tile_->ruleset;
}

models::stats::Stats TileView::getTileStats(const CivView* viewingCiv,
                                            const CityView* cityView) const {
    const auto* city = cityView != nullptr ? unwrapViewPtr(cityView) : tile_->getCity();
    const auto* civ = unwrapViewPtr(viewingCiv);
    return tile_->stats.getTileStats(city, civ);
}

std::vector<std::pair<std::string, models::stats::Stats>> TileView::getTileStatsBreakdown(
    const CivView* viewingCiv,
    const CityView* cityView) const {
    const auto* city = cityView != nullptr ? unwrapViewPtr(cityView) : tile_->getCity();
    const auto* civ = unwrapViewPtr(viewingCiv);
    return tile_->stats.getTileStatsBreakdown(city, civ);
}

std::vector<const models::ruleset::tile::Terrain*> TileView::getAllTerrains() const {
    return tile_->allTerrains;
}

gdx::OrderedSet<logic::map::tile::ImprovementBuildingProblem>
TileView::getImprovementBuildingProblems(const models::ruleset::tile::TileImprovement& improvement,
                                         const MapUnitView& unitView,
                                         bool pretendLastTerrainRemoved) const {
    const auto& unitState = unwrapView(unitView).cache.state;
    std::vector<logic::map::tile::ImprovementBuildingProblem> problems;
    if (pretendLastTerrainRemoved) {
        const logic::map::tile::Tile tileToCheck = getTileWithoutLastTerrain();
        problems = tileToCheck.improvementFunctions.getImprovementBuildingProblems(improvement,
                                                                                   unitState);
    } else {
        problems =
            tile_->improvementFunctions.getImprovementBuildingProblems(improvement, unitState);
    }
    gdx::OrderedSet<logic::map::tile::ImprovementBuildingProblem> result;
    for (const auto problem : problems) {
        result.insert(problem);
    }
    return result;
}

bool TileView::canBuildImprovement(const models::ruleset::tile::TileImprovement& improvement,
                                   const MapUnitView* unitView) const {
    if (unitView == nullptr) {
        auto* viewer = viewerPtr();
        return viewer != nullptr &&
               tile_->improvementFunctions.canBuildImprovement(improvement, viewer->state);
    }
    auto* unitPtr = unwrapViewPtr(unitView);
    models::ruleset::unique::GameContext::Params params;
    params.civInfo = unitPtr->civ;
    params.unit = unitPtr;
    params.tile = tile_;
    const models::ruleset::unique::GameContext context(params);
    return tile_->improvementFunctions.canBuildImprovement(improvement, context);
}

TileView TileView::withRemovals(const std::optional<std::string>& removeTerrainFeature,
                                bool removeImprovement) const {
    auto alternative = std::make_shared<logic::map::tile::Tile>(tile_->clone(false));
    alternative->setTerrainTransients();
    if (removeTerrainFeature.has_value()) {
        alternative->removeTerrainFeature(*removeTerrainFeature);
    }
    if (removeImprovement) {
        alternative->removeImprovement();
    }
    return TileView(std::move(alternative), *tileMapView_, viewerPtr(), spectatorMode);
}

logic::map::tile::Tile TileView::getTileWithoutLastTerrain() const {
    logic::map::tile::Tile newTile = tile_->clone(false);
    newTile.setTerrainTransients();
    if (newTile.lastTerrain != nullptr) {
        newTile.removeTerrainFeature(newTile.lastTerrain->name);
    }
    return newTile;
}

models::stats::Stats TileView::getStatDiffForAlternative(
    const std::optional<std::string>& removeTerrainFeature,
    bool removeImprovement,
    const models::ruleset::tile::TileImprovement* setImprovement,
    const models::stats::Stats* currentTileStats) const {
    auto* civ = viewerPtr();
    if (civ == nullptr) {
        return models::stats::Stats();
    }
    const auto* city = tile_->getCity();
    const models::stats::Stats currentStats =
        currentTileStats != nullptr ? *currentTileStats : tile_->stats.getTileStats(city, civ);

    logic::map::tile::Tile alternative = tile_->clone(false);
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
    const models::stats::Stats futureStats = alternative.stats.getTileStats(city, civ);
    return futureStats.minus(currentStats);
}

models::stats::Stats TileView::getImprovementMaintenance(
    const models::ruleset::tile::TileImprovement& improvement,
    const CivView& civView) const {
    auto* civPtr = unwrapViewPtr(civView);
    auto& civ = *civPtr;
    models::stats::Stats maintenance;
    const auto noMaintenanceUniques = civ.getMatchingUniques(
        models::ruleset::unique::UniqueType::NoImprovementMaintenanceInSpecificTiles);
    for (const auto* unique : noMaintenanceUniques) {
        if (unique != nullptr && !unique->params.empty() &&
            tile_->matchesFilter(unique->params[0], &civ)) {
            return maintenance;
        }
    }

    models::ruleset::unique::GameContext::Params params;
    params.civInfo = &civ;
    params.tile = tile_;
    const models::ruleset::unique::GameContext context(params);

    std::vector<const models::ruleset::unique::Unique*> maintenanceUniques =
        improvement.getMatchingUniques(
            models::ruleset::unique::UniqueType::ImprovementAllMaintenance, context);
    if (tile_->getOwner() == &civ) {
        const auto localUniques = improvement.getMatchingUniques(
            models::ruleset::unique::UniqueType::ImprovementMaintenance, context);
        maintenanceUniques.insert(
            maintenanceUniques.end(), localUniques.begin(), localUniques.end());
    }
    for (const auto* maintenanceUnique : maintenanceUniques) {
        if (maintenanceUnique == nullptr || maintenanceUnique->params.size() < 2U) {
            continue;
        }
        const float amount = std::stof(maintenanceUnique->params[0]);
        const auto statName = models::stats::StatUtil::safeValueOf(maintenanceUnique->params[1]);
        if (!statName.has_value()) {
            continue;
        }
        maintenance.add(*statName, -amount);
    }

    civ.forEachMatchingUnique(
        models::ruleset::unique::UniqueType::RoadMaintenance,
        [&maintenance](const models::ruleset::unique::Unique& unique) {
            if (!unique.params.empty()) {
                const float multiplier = 1.0f + std::stof(unique.params[0]) / 100.0f;
                maintenance.timesInPlace(multiplier);
            }
        });
    return maintenance;
}

bool TileView::providesResources(const CivView& viewingCiv) const {
    return tile_->providesResources(unwrapView(viewingCiv));
}

TileMapView& TileView::getTileMap() const {
    if (tileMapView_ == nullptr) {
        throw std::logic_error("TileView::getTileMap: tileMapView is null");
    }
    return *tileMapView_;
}

TileView TileView::forSingleTile(logic::map::tile::Tile tile) {
    auto ownedMap = std::make_shared<logic::map::TileMap>(1);
    auto tilePtr = std::make_shared<logic::map::tile::Tile>(std::move(tile));
    tilePtr->tileMap = ownedMap.get();
    tilePtr->zeroBasedIndex = 0;
    ownedMap->tileList.push_back(tilePtr);
    auto ownedMapView = std::make_shared<TileMapView>(*ownedMap, nullptr, false, nullptr);
    TileView view = ownedMapView->getTile(*tilePtr);
    view.ownedTileMap_ = std::move(ownedMap);
    view.ownedTileMapView_ = std::move(ownedMapView);
    return view;
}

// Extension helpers mirroring TileView.kt 1:1.

const models::ruleset::tile::Terrain& getBaseTerrain(const TileView& tileView) {
    return tileView.getRuleset().terrains.at(tileView.baseTerrain());
}

logic::map::tile::RoadStatus getUnpillagedRoad(const TileView& tileView) {
    return tileView.roadIsPillaged() ? logic::map::tile::RoadStatus::None : tileView.roadStatus();
}

bool isHill(const TileView& tileView) {
    for (const auto* terrain : tileView.getAllTerrains()) {
        if (terrain != nullptr && terrain->isHill()) {
            return true;
        }
    }
    return false;
}

bool isAdjacentToCoast(const TileView& tileView) {
    if (!tileView.isLand()) {
        return false;
    }
    for (const auto* neighbor : tileView.getNeighbors()) {
        if (neighbor != nullptr && getBaseTerrain(*neighbor).isCoast()) {
            return true;
        }
    }
    return false;
}

bool isNaturalWonder(const TileView& tileView) {
    return tileView.naturalWonder().has_value();
}

bool terrainHasUnique(const TileView& tileView, models::ruleset::unique::UniqueType uniqueType) {
    for (const auto* terrain : tileView.getAllTerrains()) {
        if (terrain != nullptr && terrain->hasUnique(uniqueType)) {
            return true;
        }
    }
    return false;
}

std::vector<const models::ruleset::unique::Unique*> getTerrainMatchingUniques(
    const TileView& tileView, models::ruleset::unique::UniqueType uniqueType) {
    std::vector<const models::ruleset::unique::Unique*> result;
    for (const auto* terrain : tileView.getAllTerrains()) {
        if (terrain == nullptr) {
            continue;
        }
        const auto uniques = terrain->getMatchingUniques(uniqueType);
        result.insert(result.end(), uniques.begin(), uniques.end());
    }
    return result;
}

bool hasUnexploredNeighbor(const TileView& tileView) {
    return tileView.countUnexploredNeighbors() > 0;
}

} // namespace unciv::view
