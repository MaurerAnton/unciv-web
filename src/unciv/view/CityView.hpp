#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityFocus.hpp"
#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/city/CityStats.hpp"
#include "unciv/logic/city/GreatPersonPointsBreakdown.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/view/AttackableTileView.hpp"
#include "unciv/view/CityConstructionsView.hpp"
#include "unciv/view/ForeignCityView.hpp"

#include <optional>
#include <string>
#include <vector>

namespace unciv::view {

class CivView;
class GameView;
class MapUnitView;
class TileView;

/**
 * View of a [logic::city::City] from the perspective of the viewer's [gameView].
 * Used only for cities the viewer can inspect as if owned: own cities, spied cities, or spectator.
 *
 * Mirrors `com.unciv.view.CityView` 1:1.
 */
class CityView : public ForeignCityView {
public:
    CityView(logic::city::City& city,
             logic::civilization::Civilization& viewer,
             bool spectatorModeVal,
             GameView& gameView);

    CityView(logic::city::City& city,
             logic::civilization::Civilization& viewer,
             GameView& gameView);

    CityView(logic::city::City& city,
             logic::civilization::Civilization* viewer,
             bool spectatorModeVal,
             GameView* gameView);

    CityView(const CityView&) = default;
    CityView& operator=(const CityView&) = default;
    CityView(CityView&&) noexcept = default;
    CityView& operator=(CityView&&) noexcept = default;
    ~CityView() override = default;

    // Navigation
    /** The viewing player's full CivView (always a self-view). For the city's owning civ, use [owningCiv]. */
    CivView& viewingCiv() const;

    /** Cities the viewer can page through in CityScreen: own cities normally, or spy-visited cities when spying. */
    std::vector<CityView> getViewableCities() const;

    // Data retrieval
    /** Cities of the same civ within [maxDistance] of this city. */
    std::vector<CityView> getNeighboringOwnCities(int maxDistance = 12) const;
    logic::map::tile::RoadStatus getRoadTypeOfConnectionToCapital() const;
    bool isInRange(const TileView& tileView) const;

    [[deprecated("Scheduled for removal")]]
    TileView tileView(logic::map::tile::Tile& tile) const;

    int getWorkRange() const;
    bool isWorked(const TileView& tileView) const;
    bool canBuyTile(const TileView& tileView) const;
    int getGoldCostOfTile(const TileView& tileView, int extraTiles = 0) const;

    // Population
    int getFreePopulation() const;
    int getFoodStored() const;
    int getFoodToNextPopulation() const;
    models::Counter<std::string> getMaxSpecialists() const;
    const models::Counter<std::string>& getNewSpecialists() const;
    bool manualSpecialists() const;
    std::optional<int> getNumTurnsToStarvation() const;
    std::optional<int> getNumTurnsToNewPopulation() const;
    int foodForNextTurn() const;
    models::stats::Stats getStatsOfSpecialist(const std::string& specialistName) const;

    // City state
    const std::string& demandedResource() const;
    int getFlag(logic::city::CityFlags flag) const;
    logic::city::CityFocus getCityFocus() const;
    bool avoidGrowth() const;
    const models::ruleset::unique::GameContext& getState() const;

    // Stats
    const models::stats::Stats& getCurrentCityStats() const;
    const gdx::OrderedMap<std::string, float>& getHappinessList() const;
    const logic::city::StatTreeNode& getBaseStatTree() const;
    const logic::city::StatTreeNode& getStatPercentBonusTree() const;
    const models::stats::StatMap& getFinalStatList() const;

    // Expansion
    bool hasChoosableTiles() const;
    int getCultureToNextTile() const;
    int getCultureStored() const;

    // Constructions
    CityConstructionsView constructions() const;
    std::vector<const models::ruleset::Building*> getBuiltBuildings() const;
    bool hasMatchingUnique(models::ruleset::unique::UniqueType uniqueType) const;
    const gdx::OrderedSet<std::string>& getDisabledConstructions() const;
    bool isStatRelated(models::stats::Stat stat, const models::ruleset::Building& building) const;
    std::string getProductionTooltip(const models::ruleset::PerpetualConstruction& construction) const;
    models::Counter<std::string> getResourceRequirementsPerTurn(
        const models::ruleset::IConstruction& construction) const;
    models::Counter<std::string> getStockpiledResourceRequirements(
        const models::ruleset::IConstruction& construction) const;
    int getConstructionProductionCost(
        const models::ruleset::INonPerpetualConstruction& construction) const;
    std::string getUnitDescription(const models::ruleset::unit::BaseUnit& unit) const;
    std::string getBuildingDescription(const models::ruleset::Building& building) const;
    int getConversionRate(
        const models::ruleset::PerpetualConstruction::StatConversion& statConversion) const;
    int getGoldForSellingBuilding(const std::string& buildingName) const;
    bool hasSoldBuildingThisTurn() const;
    bool isGodModeEnabled() const;
    std::optional<bool> getUnitShouldUseSavedPromotion(const std::string& baseUnit) const;
    std::optional<MapUnitView> getGarrison() const;
    using ForeignCityView::canBeDestroyed;
    bool canBeDestroyed() const;
    int getExpandRange() const;
    std::optional<TileView> chooseNewTileToOwn() const;
    const models::ruleset::tile::TileImprovement* getImprovementToCreate(
        const models::ruleset::Building& construction) const;
    bool hasFreeBuilding(const models::ruleset::Building& building) const;

    // Resources/misc
    const models::Counter<std::string>& getResourceStockpiles() const;
    models::ruleset::tile::ResourceSupplyList getCityResourcesAvailableToCity() const;
    logic::city::GreatPersonPointsBreakdown getGreatPersonPointsBreakdown() const;
    const models::ruleset::Ruleset& getRuleset() const;
    models::stats::Stats getBuildingStats(const models::ruleset::Building& building) const;

    int getStatReserve(models::stats::Stat stat) const;
    bool canBePurchasedWithAnyStat(
        const models::ruleset::INonPerpetualConstruction& construction) const;
    bool canBePurchasedWithStat(const models::ruleset::INonPerpetualConstruction& construction,
                                models::stats::Stat stat) const;

    bool isOwnedTile(const TileView& tileView) const;

    // Actions
    bool tryLockTile(const TileView& tileView);
    bool tryUnlockTile(const TileView& tileView);
    bool tryBuyTile(const TileView& tileView);
    bool tryWorkTile(const TileView& tileView);
    bool tryStopWorkingTile(const TileView& tileView);
    bool tryAddToQueue(const std::string& name);
    bool tryRemoveFromQueue(int index, bool automatic);
    std::optional<int> tryRaisePriority(int index);
    std::optional<int> tryLowerPriority(int index);
    bool updateTileStats();
    bool updateCityStats();
    bool tryRenameCity(const std::string& name);
    bool tryAnnexCity();
    bool trySetRazing(bool raze);
    bool tryAddToQueueWithTile(const models::ruleset::IConstruction& construction,
                               const TileView& tileView);
    bool trySetUnitShouldUseSavedPromotion(const std::string& baseUnit, bool value);
    bool trySellBuilding(const models::ruleset::Building& construction);
    bool tryMoveEntryToTop(int index);
    bool tryMoveEntryToEnd(int index);
    bool tryAddToQueueConstruction(const models::ruleset::IConstruction& construction,
                                   bool addToTop = false);
    bool tryRemoveAllByName(const std::string& name);
    bool tryDisableConstruction(const std::string& name);
    bool tryEnableConstruction(const std::string& name);
    bool tryReassignPopulation(bool resetLocked = false);
    bool tryToggleAvoidGrowth();
    bool tryEnableManualSpecialists();
    bool tryDisableManualSpecialists();
    bool tryAssignSpecialist(const std::string& specialistName);
    bool tryUnassignSpecialist(const std::string& specialistName);
    bool trySetCityFocus(logic::city::CityFocus focus);

    /** Meant to be called only after all prerequisite checks (e.g. [canBombard]/[getBombardableTiles]). */
    logic::battle::Battle::DamageDealt tryBombard(const AttackableTileView& attackableTileView);

private:
    logic::map::tile::Tile& getTile(const TileView& tileView) const;
    bool canChangeState() const;
};

// Helpers built on top of the view API, mirroring CityView.kt 1:1.
bool isStarving(const CityView& cityView);
bool isGrowing(const CityView& cityView);
std::string currentConstructionName(const CityView& cityView);
/** Explored tiles in work range that belong to this city's civ and could be worked. */
std::vector<TileView> getWorkableTiles(const CityView& cityView);

} // namespace unciv::view
