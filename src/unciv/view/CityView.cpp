#include "unciv/view/CityView.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/TileMapView.hpp"
#include "unciv/view/TileView.hpp"

#include <utility>

namespace unciv::view {

CityView::CityView(logic::city::City& city,
                   logic::civilization::Civilization& viewer,
                   bool spectatorModeVal,
                   GameView& gameView)
    : ForeignCityView(city, viewer, spectatorModeVal, gameView) {}

CityView::CityView(logic::city::City& city,
                   logic::civilization::Civilization& viewer,
                   GameView& gameView)
    : ForeignCityView(city, viewer, false, gameView) {}

CityView::CityView(logic::city::City& city,
                   logic::civilization::Civilization* viewer,
                   bool spectatorModeVal,
                   GameView* gameView)
    : ForeignCityView(city, viewer, spectatorModeVal, gameView) {}

CivView& CityView::viewingCiv() const {
    return gameView().civView;
}

std::vector<CityView> CityView::getViewableCities() const {
    const auto& v = viewer();
    const bool isSpying = city_->civ != &v &&
                          v.gameInfo != nullptr &&
                          v.gameInfo->isEspionageEnabled() &&
                          !v.isSpectator;
    std::vector<CityView> result;
    if (isSpying) {
        const auto spiedCities = v.espionageManager.getCitiesWithOurSpies();
        for (auto* c : spiedCities) {
            if (c != nullptr && c->civ != &v) {
                result.push_back(gameView().getCityView(*c));
            }
        }
    } else {
        const auto& ownCities = owner().cities;
        result.reserve(ownCities.size());
        for (const auto& c : ownCities) {
            if (c != nullptr) {
                result.push_back(gameView().getCityView(*c));
            }
        }
    }
    return result;
}

std::vector<CityView> CityView::getNeighboringOwnCities(int maxDistance) const {
    const auto neighbors = city_->getNeighboringCities(maxDistance);
    std::vector<CityView> result;
    for (auto* neighbor : neighbors) {
        if (neighbor != nullptr && neighbor->civ == city_->civ) {
            result.push_back(gameView().getCityView(*neighbor));
        }
    }
    return result;
}

logic::map::tile::RoadStatus CityView::getRoadTypeOfConnectionToCapital() const {
    return city_->cityStats.getRoadTypeOfConnectionToCapital();
}

bool CityView::isInRange(const TileView& tileView) const {
    return city_->tilesInRange.contains(&unwrapView(tileView));
}

TileView CityView::tileView(logic::map::tile::Tile& tile) const {
    return gameView().tileMapView.getTile(tile);
}

int CityView::getWorkRange() const {
    return city_->getWorkRange();
}

bool CityView::isWorked(const TileView& tileView) const {
    return city_->isWorked(getTile(tileView));
}

bool CityView::canBuyTile(const TileView& tileView) const {
    return city_->expansion.canBuyTile(getTile(tileView));
}

int CityView::getGoldCostOfTile(const TileView& tileView, int extraTiles) const {
    return city_->expansion.getGoldCostOfTile(getTile(tileView), extraTiles);
}

int CityView::getFreePopulation() const {
    return city_->population.getFreePopulation();
}

int CityView::getFoodStored() const {
    return city_->population.foodStored;
}

int CityView::getFoodToNextPopulation() const {
    return city_->population.getFoodToNextPopulation();
}

models::Counter<std::string> CityView::getMaxSpecialists() const {
    return city_->population.getMaxSpecialists();
}

const models::Counter<std::string>& CityView::getNewSpecialists() const {
    return city_->population.getNewSpecialists();
}

bool CityView::manualSpecialists() const {
    return city_->manualSpecialists;
}

std::optional<int> CityView::getNumTurnsToStarvation() const {
    return city_->population.getNumTurnsToStarvation();
}

std::optional<int> CityView::getNumTurnsToNewPopulation() const {
    return city_->population.getNumTurnsToNewPopulation();
}

int CityView::foodForNextTurn() const {
    return city_->foodForNextTurn();
}

models::stats::Stats CityView::getStatsOfSpecialist(const std::string& specialistName) const {
    return city_->cityStats.getStatsOfSpecialist(specialistName);
}

const std::string& CityView::demandedResource() const {
    return city_->demandedResource;
}

int CityView::getFlag(logic::city::CityFlags flag) const {
    return city_->getFlag(flag);
}

logic::city::CityFocus CityView::getCityFocus() const {
    return city_->getCityFocus();
}

bool CityView::avoidGrowth() const {
    return city_->avoidGrowth;
}

const models::ruleset::unique::GameContext& CityView::getState() const {
    return city_->state;
}

const models::stats::Stats& CityView::getCurrentCityStats() const {
    return city_->cityStats.currentCityStats;
}

const gdx::OrderedMap<std::string, float>& CityView::getHappinessList() const {
    return city_->cityStats.happinessList;
}

const logic::city::StatTreeNode& CityView::getBaseStatTree() const {
    return city_->cityStats.baseStatTree;
}

const logic::city::StatTreeNode& CityView::getStatPercentBonusTree() const {
    return city_->cityStats.statPercentBonusTree;
}

const models::stats::StatMap& CityView::getFinalStatList() const {
    return city_->cityStats.finalStatList;
}

bool CityView::hasChoosableTiles() const {
    return !city_->expansion.getChoosableTiles().empty();
}

int CityView::getCultureToNextTile() const {
    return city_->expansion.getCultureToNextTile();
}

int CityView::getCultureStored() const {
    return city_->expansion.cultureStored;
}

CityConstructionsView CityView::constructions() const {
    return CityConstructionsView(city_->cityConstructions, gameView(), viewer(), spectatorMode);
}

std::vector<const models::ruleset::Building*> CityView::getBuiltBuildings() const {
    return city_->cityConstructions.getBuiltBuildings();
}

bool CityView::hasMatchingUnique(models::ruleset::unique::UniqueType uniqueType) const {
    return !city_->getMatchingUniques(uniqueType).empty();
}

const gdx::OrderedSet<std::string>& CityView::getDisabledConstructions() const {
    return city_->disabledConstructions();
}

bool CityView::isStatRelated(models::stats::Stat stat,
                             const models::ruleset::Building& building) const {
    return building.isStatRelated(stat, *city_);
}

std::string CityView::getProductionTooltip(
    const models::ruleset::PerpetualConstruction& construction) const {
    return construction.getProductionTooltip(*city_);
}

models::Counter<std::string> CityView::getResourceRequirementsPerTurn(
    const models::ruleset::IConstruction& construction) const {
    if (dynamic_cast<const models::ruleset::unit::BaseUnit*>(&construction) != nullptr) {
        return construction.getResourceRequirementsPerTurn(owner().state);
    }
    return construction.getResourceRequirementsPerTurn(city_->state);
}

models::Counter<std::string> CityView::getStockpiledResourceRequirements(
    const models::ruleset::IConstruction& construction) const {
    return construction.getStockpiledResourceRequirements(city_->state);
}

int CityView::getConstructionProductionCost(
    const models::ruleset::INonPerpetualConstruction& construction) const {
    return construction.getProductionCost(owner(), city_);
}

std::string CityView::getUnitDescription(const models::ruleset::unit::BaseUnit& unit) const {
    return unit.getDescription(*city_);
}

std::string CityView::getBuildingDescription(const models::ruleset::Building& building) const {
    return building.getDescription(*city_, true);
}

int CityView::getConversionRate(
    const models::ruleset::PerpetualConstruction::StatConversion& statConversion) const {
    return statConversion.getConversionRate(*city_);
}

int CityView::getGoldForSellingBuilding(const std::string& buildingName) const {
    return city_->getGoldForSellingBuilding(buildingName);
}

bool CityView::hasSoldBuildingThisTurn() const {
    return city_->hasSoldBuildingThisTurn;
}

bool CityView::isGodModeEnabled() const {
    auto* info = owner().gameInfo;
    return info != nullptr && info->gameParameters.godMode;
}

std::optional<bool> CityView::getUnitShouldUseSavedPromotion(const std::string& baseUnit) const {
    const auto* value = city_->unitShouldUseSavedPromotion.getPtr(baseUnit);
    if (value == nullptr) {
        return std::nullopt;
    }
    return *value;
}

std::optional<MapUnitView> CityView::getGarrison() const {
    auto* garrison = city_->getGarrison();
    if (garrison == nullptr) {
        return std::nullopt;
    }
    return gameView().getMapUnitView(*garrison);
}

bool CityView::canBeDestroyed() const {
    return city_->canBeDestroyed();
}

int CityView::getExpandRange() const {
    return city_->getExpandRange();
}

std::optional<TileView> CityView::chooseNewTileToOwn() const {
    auto* tile = city_->expansion.chooseNewTileToOwn();
    if (tile == nullptr) {
        return std::nullopt;
    }
    return gameView().tileMapView.getTile(*tile);
}

const models::ruleset::tile::TileImprovement* CityView::getImprovementToCreate(
    const models::ruleset::Building& construction) const {
    return construction.getImprovementToCreate(city_->getRuleset(), owner());
}

bool CityView::hasFreeBuilding(const models::ruleset::Building& building) const {
    return owner().civConstructions.hasFreeBuilding(*city_, building);
}

const models::Counter<std::string>& CityView::getResourceStockpiles() const {
    return city_->resourceStockpiles;
}

models::ruleset::tile::ResourceSupplyList CityView::getCityResourcesAvailableToCity() const {
    return logic::city::CityResources::getCityResourcesAvailableToCity(*city_);
}

logic::city::GreatPersonPointsBreakdown CityView::getGreatPersonPointsBreakdown() const {
    return logic::city::GreatPersonPointsBreakdown(*city_);
}

const models::ruleset::Ruleset& CityView::getRuleset() const {
    return city_->getRuleset();
}

models::stats::Stats CityView::getBuildingStats(const models::ruleset::Building& building) const {
    return building.getStats(*city_);
}

int CityView::getStatReserve(models::stats::Stat stat) const {
    return city_->getStatReserve(stat);
}

bool CityView::canBePurchasedWithAnyStat(
    const models::ruleset::INonPerpetualConstruction& construction) const {
    return construction.canBePurchasedWithAnyStat(*city_);
}

bool CityView::canBePurchasedWithStat(
    const models::ruleset::INonPerpetualConstruction& construction,
    models::stats::Stat stat) const {
    return construction.canBePurchasedWithStat(city_, stat);
}

bool CityView::isOwnedTile(const TileView& tileView) const {
    return unwrapView(tileView).getCity() == city_;
}

logic::map::tile::Tile& CityView::getTile(const TileView& tileView) const {
    return unwrapView(tileView);
}

bool CityView::canChangeState() const {
    const auto& v = viewer();
    return city_->civ == &v && v.isCurrentPlayer();
}

bool CityView::tryLockTile(const TileView& tileView) {
    if (!canChangeState()) {
        return false;
    }
    if (!isWorked(tileView)) {
        return false;
    }
    return city_->lockTile(getTile(tileView));
}

bool CityView::tryUnlockTile(const TileView& tileView) {
    if (!canChangeState()) {
        return false;
    }
    return city_->unlockTile(getTile(tileView));
}

bool CityView::tryBuyTile(const TileView& tileView) {
    if (!canChangeState()) {
        return false;
    }
    if (!city_->expansion.canBuyTile(getTile(tileView))) {
        return false;
    }
    city_->expansion.buyTile(getTile(tileView));
    return true;
}

bool CityView::tryWorkTile(const TileView& tileView) {
    if (!canChangeState()) {
        return false;
    }
    return city_->workTile(getTile(tileView));
}

bool CityView::tryStopWorkingTile(const TileView& tileView) {
    if (!canChangeState()) {
        return false;
    }
    return city_->stopWorkingTile(getTile(tileView));
}

bool CityView::tryAddToQueue(const std::string& name) {
    if (!canChangeState()) {
        return false;
    }
    city_->cityConstructions.addToQueue(name);
    return true;
}

bool CityView::tryRemoveFromQueue(int index, bool automatic) {
    if (!canChangeState()) {
        return false;
    }
    city_->cityConstructions.removeFromQueue(index, automatic);
    return true;
}

std::optional<int> CityView::tryRaisePriority(int index) {
    if (!canChangeState()) {
        return std::nullopt;
    }
    return city_->cityConstructions.raisePriority(index);
}

std::optional<int> CityView::tryLowerPriority(int index) {
    if (!canChangeState()) {
        return std::nullopt;
    }
    return city_->cityConstructions.lowerPriority(index);
}

bool CityView::updateTileStats() {
    city_->cityStats.updateTileStats();
    return true;
}

bool CityView::updateCityStats() {
    city_->cityStats.update();
    return true;
}

bool CityView::tryRenameCity(const std::string& name) {
    if (!canChangeState()) {
        return false;
    }
    city_->name = name;
    return true;
}

bool CityView::tryAnnexCity() {
    if (!canChangeState()) {
        return false;
    }
    city_->annexCity();
    return true;
}

bool CityView::trySetRazing(bool raze) {
    if (!canChangeState()) {
        return false;
    }
    city_->isBeingRazed = raze;
    return true;
}

bool CityView::tryAddToQueueWithTile(const models::ruleset::IConstruction& construction,
                                     const TileView& tileView) {
    if (!canChangeState()) {
        return false;
    }
    city_->cityConstructions.addToQueue(construction, false, &unwrapView(tileView));
    return true;
}

bool CityView::trySetUnitShouldUseSavedPromotion(const std::string& baseUnit, bool value) {
    if (!canChangeState()) {
        return false;
    }
    city_->unitShouldUseSavedPromotion[baseUnit] = value;
    return true;
}

bool CityView::trySellBuilding(const models::ruleset::Building& construction) {
    if (!canChangeState()) {
        return false;
    }
    city_->sellBuilding(construction);
    return true;
}

bool CityView::tryMoveEntryToTop(int index) {
    if (!canChangeState()) {
        return false;
    }
    city_->cityConstructions.moveEntryToTop(index);
    return true;
}

bool CityView::tryMoveEntryToEnd(int index) {
    if (!canChangeState()) {
        return false;
    }
    city_->cityConstructions.moveEntryToEnd(index);
    return true;
}

bool CityView::tryAddToQueueConstruction(const models::ruleset::IConstruction& construction,
                                         bool addToTop) {
    if (!canChangeState()) {
        return false;
    }
    city_->cityConstructions.addToQueue(construction, addToTop);
    return true;
}

bool CityView::tryRemoveAllByName(const std::string& name) {
    if (!canChangeState()) {
        return false;
    }
    city_->cityConstructions.removeAllByName(name);
    return true;
}

bool CityView::tryDisableConstruction(const std::string& name) {
    if (!canChangeState()) {
        return false;
    }
    city_->disabledConstructionsMutable().insert(name);
    return true;
}

bool CityView::tryEnableConstruction(const std::string& name) {
    if (!canChangeState()) {
        return false;
    }
    city_->disabledConstructionsMutable().erase(name);
    return true;
}

bool CityView::tryReassignPopulation(bool resetLocked) {
    if (!canChangeState()) {
        return false;
    }
    city_->reassignPopulation(resetLocked);
    return true;
}

bool CityView::tryToggleAvoidGrowth() {
    if (!canChangeState()) {
        return false;
    }
    city_->avoidGrowth = !city_->avoidGrowth;
    city_->reassignPopulation();
    return true;
}

bool CityView::tryEnableManualSpecialists() {
    if (!canChangeState()) {
        return false;
    }
    city_->manualSpecialists = true;
    return true;
}

bool CityView::tryDisableManualSpecialists() {
    if (!canChangeState()) {
        return false;
    }
    city_->manualSpecialists = false;
    city_->reassignPopulation();
    return true;
}

bool CityView::tryAssignSpecialist(const std::string& specialistName) {
    if (!canChangeState()) {
        return false;
    }
    city_->population.specialistAllocations.add(specialistName, 1);
    city_->manualSpecialists = true;
    city_->cityStats.update();
    return true;
}

bool CityView::tryUnassignSpecialist(const std::string& specialistName) {
    if (!canChangeState()) {
        return false;
    }
    city_->population.specialistAllocations.add(specialistName, -1);
    city_->manualSpecialists = true;
    city_->cityStats.update();
    return true;
}

bool CityView::trySetCityFocus(logic::city::CityFocus focus) {
    if (!canChangeState()) {
        return false;
    }
    city_->setCityFocus(focus);
    city_->reassignPopulation();
    return true;
}

logic::battle::Battle::DamageDealt CityView::tryBombard(
    const AttackableTileView& attackableTileView) {
    logic::battle::CityCombatant combatant(*city_);
    return logic::battle::Battle::attackOrNuke(combatant, unwrapView(attackableTileView));
}

// Helpers built on top of the view API, mirroring CityView.kt 1:1.

bool isStarving(const CityView& cityView) {
    return cityView.foodForNextTurn() < 0;
}

bool isGrowing(const CityView& cityView) {
    return cityView.foodForNextTurn() > 0;
}

std::string currentConstructionName(const CityView& cityView) {
    return cityView.constructions().currentConstructionName();
}

std::vector<TileView> getWorkableTiles(const CityView& cityView) {
    std::vector<TileView> result;
    const auto& ownerCiv = cityView.owningCiv();
    for (auto tile : cityView.getCenterTile().getExploredTilesInDistance(cityView.getWorkRange())) {
        const auto* tileOwner = tile.getOwner();
        if (tileOwner != nullptr && *tileOwner == ownerCiv) {
            result.push_back(std::move(tile));
        }
    }
    return result;
}

} // namespace unciv::view
