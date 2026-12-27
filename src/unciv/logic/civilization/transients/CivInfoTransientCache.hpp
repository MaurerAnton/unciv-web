#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/transients/CapitalConnectionsFinder.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Additional forward declaration mirroring com.unciv.logic.civilization.Proximity
// (default underlying type `int`: 0=None, 1=Neighbors, 2=Close, 3=Far, 4=Distant).
namespace unciv::logic::civilization {
enum class Proximity;
} // namespace unciv::logic::civilization

namespace unciv::logic::civilization::transients {

/**
 * Holds and updates transient caches for a [Civilization]:
 * - Unique buildings, improvements, and units
 * - Last era each strategic resource is used for buildings/units
 * - Owned and neighboring tiles, viewable tiles, invisible-unit detection tiles, last-seen improvements
 * - Natural Wonder discovery, bonuses, and triggers
 * - Active enemy movement penalty flags and uniques
 * - Cities connected to capital and their transport mediums
 * - City-State friend/ally bonus UniqueMaps
 * - Detailed and summarized civ resource supplies and resource UniqueMap
 * - Inter-civilization proximity cache
 *
 * Mirrors `com.unciv.logic.civilization.transients.CivInfoTransientCache` 1:1.
 * All fields are transient and excluded from save-file serialization.
 */
class CivInfoTransientCache {
public:
    using CapitalConnectionMedium = CapitalConnectionsFinder::CapitalConnectionMedium;
    using MediumSet = CapitalConnectionsFinder::MediumSet;
    using ConnectionMap = CapitalConnectionsFinder::ConnectionMap;

    /**
     * Optional runtime callbacks decoupling `CivInfoTransientCache` from complete
     * higher-layer definitions (`Civilization`, `GameInfo`, `DiplomacyManager`,
     * `DiplomacyFunctions`, `CityStateFunctions`, `Timers`) so header dependencies
     * remain strictly acyclic.
     *
     * Overlapping callbacks automatically fall back to lower-layer registries
     * (`City::RuntimeHooks`, `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`,
     * `TechManager::RuntimeHooks`, `ReligionManager::RuntimeHooks`,
     * `EspionageManager::RuntimeHooks`, `GreatPersonManager::RuntimeHooks`,
     * `PopupAlert::RuntimeHooks`, `Unique::RuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, `GameContext::RuntimeHooks`)
     * when left unset here.
     */
    struct RuntimeHooks {
        // --- Profiling ---
        /** Mirrors `Timers.timeThis(name, block)`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;

        // --- GameInfo ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;

        /** Mirrors `&gameInfo.tileMap`. */
        std::function<map::TileMap*(GameInfo&)> getGameInfoTileMap;

        /** Mirrors `gameInfo.civilizations`. */
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoCivilizations;

        /** Mirrors `gameInfo.getAliveMajorCivs()`. */
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoAliveMajorCivs;

        // --- Civilization identity & flags ---
        /** Mirrors `civ.civID`. */
        std::function<std::string(const Civilization&)> getCivId;

        /** Mirrors `civ.civName`. */
        std::function<std::string(const Civilization&)> getCivName;

        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `civ.state = newState`. */
        std::function<void(Civilization&, models::ruleset::unique::GameContext)> setCivState;

        /** Mirrors `civ.playerType`. */
        std::function<PlayerType(const Civilization&)> getCivPlayerType;

        /** Mirrors `civ.isMajorCiv`. */
        std::function<bool(const Civilization&)> isCivMajor;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const Civilization&)> isCivCityState;

        /** Mirrors `civ.isBarbarian`. */
        std::function<bool(const Civilization&)> isCivBarbarian;

        /** Mirrors `civ.isSpectator`. */
        std::function<bool(const Civilization&)> isCivSpectator;

        /** Mirrors `civ.hasSpectatorVision()`. */
        std::function<bool(const Civilization&)> civHasSpectatorVision;

        /** Mirrors `civ.isDefeated()`. */
        std::function<bool(const Civilization&)> isCivDefeated;

        /** Mirrors `civ.matchesFilter(filter)`. */
        std::function<bool(const Civilization&,
                           std::string_view filter,
                           const models::ruleset::unique::GameContext& state)>
            civMatchesFilter;

        // --- Civilization ruleset equivalents ---
        /** Mirrors `&civ.getEquivalentBuilding(building)`. */
        std::function<const models::ruleset::Building*(const Civilization&,
                                                       const models::ruleset::Building&)>
            getCivEquivalentBuilding;

        /** Mirrors `&civ.getEquivalentUnit(unit)`. */
        std::function<const models::ruleset::unit::BaseUnit*(
            const Civilization&, const models::ruleset::unit::BaseUnit&)>
            getCivEquivalentUnit;

        // --- Civilization cities, units, vision & natural wonders ---
        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `civ.getCapital()`. */
        std::function<city::City*(const Civilization&)> getCivCapital;

        /** Mirrors `civ.units.getCivUnits()`. */
        std::function<std::vector<map::mapunit::MapUnit*>(const Civilization&)> getCivUnits;

        /** Mirrors `civ.viewableTiles`. */
        std::function<std::unordered_set<map::tile::Tile*>(const Civilization&)>
            getCivViewableTiles;

        /** Mirrors `civ.viewableTiles = newTiles`. */
        std::function<void(Civilization&, std::unordered_set<map::tile::Tile*>)>
            setCivViewableTiles;

        /** Mirrors `civ.viewableInvisibleUnitsTiles = newMap`. */
        std::function<void(
            Civilization&,
            std::unordered_map<map::tile::Tile*, std::unordered_set<std::string>>)>
            setCivViewableInvisibleUnitsTiles;

        /** Mirrors `civ.setLastSeenImprovement(position, improvement)`. */
        std::function<void(Civilization&,
                           const map::HexCoord& position,
                           const std::optional<std::string>& improvement)>
            setCivLastSeenImprovement;

        /** Mirrors `civ.espionageManager.getTilesVisibleViaSpies()`. */
        std::function<std::vector<map::tile::Tile*>(const Civilization&)>
            getCivTilesVisibleViaSpies;

        /** Mirrors `civ.naturalWonders`. */
        std::function<std::vector<std::string>(const Civilization&)> getCivNaturalWonders;

        /** Mirrors `civ.naturalWonders.contains(wonderName)`. */
        std::function<bool(const Civilization&, std::string_view wonderName)>
            civHasDiscoveredNaturalWonder;

        /** Mirrors `civ.naturalWonders.add(wonderName)`. */
        std::function<void(Civilization&, const std::string& wonderName)>
            addCivNaturalWonder;

        // --- Civilization stats, uniques & movement penalty ---
        /** Mirrors `civ.hasUnique(uniqueType)`. */
        std::function<bool(const Civilization&, models::ruleset::unique::UniqueType)> civHasUnique;

        /** Mirrors `civ.getMatchingUniques(uniqueType, state)`. */
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&)>
            getCivMatchingUniques;

        /** Mirrors `civ.forEachMatchingUnique(uniqueType, state, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;

        /** Mirrors `civ.forEachTriggeredUnique(trigger, state, ignoreCities, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            bool ignoreCities,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivTriggeredUnique;

        /** Mirrors `civ.hasActiveEnemyMovementPenalty = value`. */
        std::function<void(Civilization&, bool value)> setCivHasActiveEnemyMovementPenalty;

        /** Mirrors `civ.enemyMovementPenaltyUniques = uniques`. */
        std::function<void(Civilization&,
                           std::vector<const models::ruleset::unique::Unique*> uniques)>
            setCivEnemyMovementPenaltyUniques;

        /** Mirrors `civ.addStats(stats)`. */
        std::function<void(Civilization&, const models::stats::Stats&)> addCivStats;

        /** Mirrors `civ.updateStatsForNextTurn()`. */
        std::function<void(Civilization&)> updateCivStatsForNextTurn;

        /** Mirrors `civ.addNotification(text, actions, category, *icons)`. */
        std::function<void(Civilization&,
                           const std::string& text,
                           const std::vector<std::shared_ptr<NotificationAction>>& actions,
                           NotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivNotification;

        // --- Civilization diplomacy, city-states, resources & proximity ---
        /** Mirrors `civ.getKnownCivs()`. */
        std::function<std::vector<Civilization*>(const Civilization&)> getCivKnownCivs;

        /** Mirrors `civ.allyCiv`. */
        std::function<Civilization*(const Civilization&)> getCivAllyCiv;

        /** Mirrors `civ.diplomacy.containsKey(otherCivId)`. */
        std::function<bool(const Civilization&, const std::string& otherCivId)>
            civDiplomacyContainsKey;

        /** Mirrors `civ.diplomacy.values.map { it.otherCiv }`. */
        std::function<std::vector<Civilization*>(const Civilization&)> getCivDiplomacyOtherCivs;

        /** Mirrors `civ.diplomacyFunctions.makeCivilizationsMeet(metCiv)`. */
        std::function<void(Civilization&, Civilization& metCiv)> makeCivilizationsMeet;

        /** Mirrors `cityState.getDiplomacyManager(civ)!!.getInfluence()`. */
        std::function<float(const Civilization& cityState, const Civilization& civ)>
            getCityStateInfluence;

        /** Mirrors `&cityState.cityStateType`. */
        std::function<const models::ruleset::nation::CityStateType*(const Civilization& cityState)>
            getCivCityStateType;

        /** Mirrors `cityState.cityStateFunctions.getCityStateResourcesForAlly()`. */
        std::function<models::ruleset::tile::ResourceSupplyList(const Civilization& cityState)>
            getCityStateResourcesForAlly;

        /** Mirrors `civ.getResourceModifier(resource)`. */
        std::function<float(const Civilization&, const models::ruleset::tile::TileResource&)>
            getCivResourceModifier;

        /** Mirrors aggregated `civ.diplomacy.values.forEach { newDetailed.add(it.resourcesFromTrade()) }`. */
        std::function<models::ruleset::tile::ResourceSupplyList(const Civilization&)>
            getCivResourcesFromAllTrades;

        /** Mirrors `civ.detailedCivResources`. */
        std::function<models::ruleset::tile::ResourceSupplyList(const Civilization&)>
            getCivDetailedResources;

        /**
         * Mirrors:
         * `civ.detailedCivResources = detailed`
         * `civ.summarizedCivResourceSupply = summarized`
         * `civ.civResourcesUniqueMap = resourceUniqueMap`
         */
        std::function<void(Civilization&,
                           models::ruleset::tile::ResourceSupplyList detailed,
                           models::ruleset::tile::ResourceSupplyList summarized,
                           models::ruleset::unique::UniqueMap resourceUniqueMap)>
            setCivResourceCaches;

        /** Mirrors `civ.proximity[otherCivId] = proximity`. */
        std::function<void(Civilization&, const std::string& otherCivId, Proximity proximity)>
            setCivProximity;
    };

    // --- Transient public fields ---

    /** Non-owning pointer to the owning [Civilization] (`val civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    gdx::OrderedMap<std::string, int> lastEraResourceUsedForBuilding;
    gdx::OrderedMap<std::string, int> lastEraResourceUsedForUnit;

    /** Easy way to look up a Civilization's unique units, improvements, and buildings. */
    gdx::OrderedSet<const models::ruleset::unit::BaseUnit*> uniqueUnits;
    gdx::OrderedSet<const models::ruleset::tile::TileImprovement*> uniqueImprovements;
    gdx::OrderedSet<const models::ruleset::Building*> uniqueBuildings;

    /** Contains mapping of cities to travel mediums from ALL civilizations connected by trade routes to the capital. */
    ConnectionMap citiesConnectedToCapitalToMediums;

    /** Cached owned tiles and their immediate neighbors to avoid recalculating on unit moves. */
    std::unordered_set<map::tile::Tile*> ourTilesAndNeighboringTiles;

    // --- Lifecycle ---

    CivInfoTransientCache() = default;
    explicit CivInfoTransientCache(Civilization& civInfoRef) noexcept : civInfo(&civInfoRef) {}
    explicit CivInfoTransientCache(Civilization* civInfoPtr) noexcept : civInfo(civInfoPtr) {}
    CivInfoTransientCache(const CivInfoTransientCache&) = default;
    CivInfoTransientCache& operator=(const CivInfoTransientCache&) = default;
    CivInfoTransientCache(CivInfoTransientCache&&) noexcept = default;
    CivInfoTransientCache& operator=(CivInfoTransientCache&&) noexcept = default;
    ~CivInfoTransientCache() = default;

    void setCivInfo(Civilization& civInfoRef) noexcept { civInfo = &civInfoRef; }
    void setCivInfo(Civilization* civInfoPtr) noexcept { civInfo = civInfoPtr; }

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /** Ally/friend city-state bonus UniqueMaps (`var cityStateBonusUniqueMaps private set`). */
    const std::vector<std::shared_ptr<models::ruleset::unique::UniqueMap>>&
    cityStateBonusUniqueMaps() const noexcept {
        return cityStateBonusUniqueMaps_;
    }
    const std::vector<std::shared_ptr<models::ruleset::unique::UniqueMap>>&
    getCityStateBonusUniqueMaps() const noexcept {
        return cityStateBonusUniqueMaps_;
    }

    // --- Cache update methods ---

    /** Mirrors `fun updateState()`. */
    void updateState();

    /** Mirrors `fun setTransients()`. */
    void setTransients();

    /** Mirrors `fun updateSightAndResources()`. */
    void updateSightAndResources();

    /** Mirrors `fun updateViewableTiles(explorerPosition: HexCoord? = null)`. */
    void updateViewableTiles(std::optional<map::HexCoord> explorerPosition = std::nullopt);

    /**
     * Recomputes [ourTilesAndNeighboringTiles], then refreshes viewable tiles and civ resources.
     * Mirrors `fun updateOurTiles()`.
     */
    void updateOurTiles();

    /**
     * Discovers Natural Wonders in `civInfo.viewableTiles`.
     * Mirrors default argument of `fun discoverNaturalWonders(tiles: Iterable<Tile> = civInfo.viewableTiles)`.
     */
    void discoverNaturalWonders();

    /**
     * Discovers Natural Wonders in [tiles]. Used by sight updates, "Reveals the entire map",
     * and DevConsole.
     */
    void discoverNaturalWonders(const std::vector<map::tile::Tile*>& tiles);
    void discoverNaturalWonders(const std::unordered_set<map::tile::Tile*>& tiles);

    /** Mirrors `fun updateHasActiveEnemyMovementPenalty()`. */
    void updateHasActiveEnemyMovementPenalty();

    /** Mirrors `fun updateCitiesConnectedToCapital(initialSetup: Boolean = false)`. */
    void updateCitiesConnectedToCapital(bool initialSetup = false);

    /** Mirrors `fun updateCivResources()`. */
    void updateCivResources();

    /** Mirrors `fun updateProximity(otherCiv: Civilization, preCalculated: Proximity? = null): Proximity`. */
    Proximity updateProximity(Civilization& otherCiv,
                              std::optional<Proximity> preCalculated = std::nullopt);

    // --- Runtime hook management ---

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void updateViewableInvisibleTiles();
    void setNewViewableTiles();
    void updateLastSeenImprovements();
    void updateCityStateBonuses();

    std::vector<std::shared_ptr<models::ruleset::unique::UniqueMap>> cityStateBonusUniqueMaps_;
};

} // namespace unciv::logic::civilization::transients
