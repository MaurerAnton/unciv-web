#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/city/CityFocus.hpp"
#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/city/CityStats.hpp"
#include "unciv/logic/city/GreatPersonPointsBreakdown.hpp"
#include "unciv/logic/city/managers/CityEspionageManager.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapunit/UnitPromotions.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/GameResource.hpp"
#include "unciv/models/stats/INamed.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/SubStat.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

// Forward declaration for PathingMap in its upstream package namespace.
namespace unciv::logic::map::pathingmap {
class PathingMap;
} // namespace unciv::logic::map::pathingmap

namespace unciv::logic::city {

/**
 * Timed state flags persisted on a [City] via `City::flagsCountdown`.
 *
 * Mirrors `com.unciv.logic.city.CityFlags` 1:1.
 */
enum class CityFlags {
    WeLoveTheKing = 0,
    ResourceDemand = 1,
    Resistance = 2
};

inline constexpr std::size_t CITY_FLAGS_COUNT = 3;

/** Companion utilities and JSON serialization helpers for [CityFlags]. */
class CityFlagsUtil {
public:
    static const std::array<CityFlags, CITY_FLAGS_COUNT>& entries();
    static const std::array<CityFlags, CITY_FLAGS_COUNT>& values();
    static const std::string& name(CityFlags flag);
    static int ordinal(CityFlags flag);
    static CityFlags valueOf(std::string_view flagName);
    static std::optional<CityFlags> safeValueOf(std::string_view flagName);
    static bool isValid(std::string_view flagName);
    static const gdx::OrderedSet<std::string>& names();
    static nlohmann::json toJson(CityFlags flag);
    static CityFlags fromJson(const nlohmann::json& j);
};

const std::string& cityFlagsName(CityFlags flag);
CityFlags cityFlagsValueOf(std::string_view flagName);
std::optional<CityFlags> cityFlagsSafeValueOf(std::string_view flagName);
std::ostream& operator<<(std::ostream& os, CityFlags flag);
void to_json(nlohmann::json& j, CityFlags flag);
void from_json(const nlohmann::json& j, CityFlags& flag);

/**
 * Medium by which a city is connected to its civilization's capital.
 *
 * Mirrors `com.unciv.logic.civilization.transients.CapitalConnectionsFinder.CapitalConnectionMedium` 1:1
 * without introducing a circular city -> civilization header dependency.
 */
enum class CapitalConnectionMedium {
    Unknown = 0,
    Start = 1,
    Road = 2,
    Railroad = 3,
    Harbor = 4,
    HarborFromRoad = 5,
    HarborFromRailroad = 6
};

inline constexpr std::size_t CAPITAL_CONNECTION_MEDIUM_COUNT = 7;

/** Returns the [map::tile::RoadStatus] associated with [medium] (`CapitalConnectionMedium.roadType`). */
map::tile::RoadStatus capitalConnectionMediumRoadType(CapitalConnectionMedium medium) noexcept;

/** Returns whether [medium] propagates railroad checks (`CapitalConnectionMedium.checkRailroad`). */
bool capitalConnectionMediumCheckRailroad(CapitalConnectionMedium medium) noexcept;

/** Canonical enum constant name of [medium]. */
const std::string& capitalConnectionMediumName(CapitalConnectionMedium medium);

/**
 * Represents a city on the map, aggregating population, constructions, border expansion,
 * religion, espionage, stats, tile ownership/work assignments, flags, attack path caches,
 * city filter matching, and local/civ unique resolution.
 *
 * Mirrors `com.unciv.logic.city.City : IsPartOfGameInfoSerialization, INamed` 1:1.
 */
class City : public virtual models::stats::INamed,
             public std::enable_shared_from_this<City> {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Default uninitialized city UUID sentinel (`City.Companion.NO_ID`). */
    static constexpr const char* NO_ID = "00000000-0000-0000-0000-000000000000";

    /** Mirrors `PathingMap.MAX_VALID_TURNS` (1000) without requiring `PathingMap.hpp` here. */
    static constexpr std::int32_t DEFAULT_MAX_ATTACK_PATH_TURNS = 1000;

    /**
     * Central runtime callbacks decoupling `City`, `CityStats`, `CityConstructions`,
     * `CityFounder`, `CityConquestFunctions`, and `CityTurnManager` from higher-layer
     * definitions (`Civilization`, `GameInfo`, `DiplomacyManager`, `Battle`, `Automation`,
     * `ConstructionAutomation`, `UncivGame`, `GUI`).
     *
     * Overlapping callbacks automatically fall back to lower-layer registries
     * (`Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`, `Building::RuntimeHooks`,
     * `BaseUnit::RuntimeHooks`, `PopupAlert::RuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, `GameContext::RuntimeHooks`) when unset here.
     */
    struct RuntimeHooks {
        // --- Profiling, Global Settings, AutoPlay & GUI ---
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;
        std::function<const models::metadata::GameSettings*()> getGameSettings;
        std::function<bool()> isFullAutoPlayAI;
        std::function<void()> setUpdateWorldOnNextRender;

        // --- GameInfo ---
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;
        std::function<map::TileMap*(GameInfo&)> getGameInfoTileMap;
        std::function<const models::metadata::GameParameters*(const GameInfo&)>
            getGameInfoParameters;
        std::function<const models::ruleset::Speed*(const GameInfo&)> getGameInfoSpeed;
        std::function<const models::ruleset::nation::Difficulty*(const GameInfo&)>
            getGameInfoDifficulty;
        std::function<int(const GameInfo&)> getGameInfoTurns;
        std::function<bool(const GameInfo&)> isGameInfoReligionEnabled;
        std::function<bool(const GameInfo&)> isGameInfoUsersTurn;
        std::function<std::vector<civilization::Civilization*>(const GameInfo&)>
            getGameInfoCivilizations;
        std::function<civilization::Civilization*(GameInfo&, const std::string& civId)>
            getGameInfoCivilization;
        std::function<std::vector<civilization::Civilization*>(const GameInfo&)>
            getGameInfoAliveMajorCivs;
        std::function<std::vector<civilization::Civilization*>(const GameInfo&)>
            getGameInfoAliveCityStates;
        std::function<std::vector<City*>(const GameInfo&)> getGameInfoCities;
        std::function<models::InternationalProject*(GameInfo&, const std::string& projectName)>
            getGameInfoInternationalProject;
        std::function<models::InternationalProject*(GameInfo&, const std::string& projectName)>
            getOrCreateGameInfoInternationalProject;

        // --- Civilization read queries ---
        std::function<std::string(const civilization::Civilization&)> getCivId;
        std::function<std::string(const civilization::Civilization&)> getCivName;
        std::function<std::string(const civilization::Civilization&)> getCivPlayerId;
        std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;
        std::function<models::ruleset::unique::GameContext(const civilization::Civilization&)>
            getCivState;
        std::function<const models::ruleset::nation::Nation*(const civilization::Civilization&)>
            getCivNation;
        std::function<const models::ruleset::nation::Difficulty*(const civilization::Civilization&)>
            getCivDifficulty;
        std::function<bool(const civilization::Civilization&)> isCivHuman;
        std::function<bool(const civilization::Civilization&)> isCivAI;
        std::function<bool(const civilization::Civilization&)> isCivCurrentPlayer;
        std::function<bool(const civilization::Civilization&)> isCivMajor;
        std::function<bool(const civilization::Civilization&)> isCivCityState;
        std::function<bool(const civilization::Civilization&)> isCivAlive;
        std::function<bool(const civilization::Civilization&)> isCivDefeated;
        std::function<std::vector<City*>(const civilization::Civilization&)> getCivCities;
        std::function<City*(const civilization::Civilization&)> getCivCapital;
        std::function<gdx::OrderedSet<std::string>(const civilization::Civilization&)>
            getCivDisabledCityConstructions;
        std::function<std::optional<gdx::OrderedSet<CapitalConnectionMedium>>(
            const civilization::Civilization&, const City&)>
            getCivCityCapitalConnectionMediums;
        std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
            isCivAtWarWith;
        std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
            civKnowsCiv;
        std::function<std::vector<civilization::Civilization*>(const civilization::Civilization&)>
            getCivKnownCivs;
        std::function<bool(const civilization::Civilization&, const map::tile::Tile&)>
            civHasExplored;
        std::function<bool(const civilization::Civilization&,
                           std::string_view filter,
                           const models::ruleset::unique::GameContext& state,
                           bool multiFilter)>
            civMatchesFilter;
        std::function<bool(const civilization::Civilization&,
                           models::ruleset::unique::UniqueType)>
            civHasUnique;
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&)>
            getCivMatchingUniques;
        std::function<void(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<bool(const models::ruleset::unique::Unique&)>&)>
            getCivTriggeredUniques;
        std::function<void(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
            bool ignoreCities,
            const std::function<void(const models::ruleset::unique::Unique&)>& op)>
            forEachCivTriggeredUnique;
        std::function<const models::Religion*(const civilization::Civilization&)> getCivReligion;
        std::function<models::ruleset::unique::TriggerReligionState(
            const civilization::Civilization&)>
            getCivReligionState;
        std::function<int(const civilization::Civilization&)> getCivHappiness;
        std::function<bool(const civilization::Civilization&)> isCivInGoldenAge;
        std::function<int(const civilization::Civilization&)> getCivUnitSupplyDeficit;
        std::function<float(const civilization::Civilization&)> getCivUnitSupplyProductionPenalty;
        std::function<float(const civilization::Civilization&)>
            getCivGoldPercentConvertedToScience;
        std::function<int(const civilization::Civilization&, models::stats::Stat)>
            getCivStatReserve;
        std::function<int(const civilization::Civilization&, const models::stats::GameResource&)>
            getCivGameResource;
        std::function<bool(const civilization::Civilization&,
                           const models::ruleset::tile::TileResource&)>
            civHasResource;
        std::function<gdx::OrderedMap<std::string, int>(const civilization::Civilization&)>
            getCivResourcesByName;
        std::function<gdx::OrderedSet<std::string>(const civilization::Civilization&, const City&)>
            getCivFreeBuildingNames;
        std::function<const models::ruleset::Building*(const civilization::Civilization&,
                                                       const City*)>
            getCivCapitalCityIndicator;
        std::function<const models::ruleset::Building*(const civilization::Civilization&,
                                                       const models::ruleset::Building&)>
            getCivEquivalentBuilding;
        std::function<const models::ruleset::unit::BaseUnit*(
            const civilization::Civilization&, const models::ruleset::unit::BaseUnit&)>
            getCivEquivalentUnit;
        std::function<bool(const civilization::Civilization&, std::string_view techName)>
            civIsTechResearched;
        std::function<bool(const civilization::Civilization&, const std::string& techName)>
            civCanResearchTech;
        std::function<int(const civilization::Civilization&, const std::string& techName)>
            civCostOfTech;
        std::function<int(const civilization::Civilization&)> getCivCitiesCreated;
        std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
            isCivProximityNeighbors;

        // --- Civilization mutations ---
        std::function<void(civilization::Civilization&, const std::shared_ptr<City>& city)>
            addCivCity;
        std::function<void(civilization::Civilization&, City& city)> removeCivCity;
        std::function<void(civilization::Civilization&)> incrementCivCitiesCreated;
        std::function<void(civilization::Civilization&, bool value)>
            setCivHasEverOwnedOriginalCapital;
        std::function<void(civilization::Civilization&, bool value)>
            setCivShouldOpenPolicyPicker;
        std::function<void(civilization::Civilization&,
                           const models::ruleset::tile::TileResource&,
                           int amount)>
            civGainStockpiledResource;
        std::function<void(civilization::Civilization&, models::stats::Stat, int amount)>
            addCivStat;
        std::function<void(civilization::Civilization&,
                           const models::stats::GameResource&,
                           int amount)>
            addCivGameResource;
        std::function<void(civilization::Civilization&, int amount)> addCivGold;
        std::function<void(civilization::Civilization&, int amount)> addCivScience;
        std::function<void(civilization::Civilization&, const City* cityToExclude)>
            moveCivCapitalToNextLargest;
        std::function<void(civilization::Civilization&, City& newCapital, const City* oldCapital)>
            moveCivCapitalTo;
        std::function<void(civilization::Civilization&)> updateCivStatsForNextTurn;
        std::function<void(civilization::Civilization&)> updateCivResources;
        std::function<void(civilization::Civilization&)> updateCivOurTiles;
        std::function<void(civilization::Civilization&, bool initialUpdate)>
            updateCivCitiesConnectedToCapital;
        std::function<void(civilization::Civilization&)> updateCivHasActiveEnemyMovementPenalty;
        /** Mirrors `civ.updateProximity(otherCiv, otherCiv.updateProximity(civ))`. */
        std::function<void(civilization::Civilization&, civilization::Civilization&)>
            updateCivProximityBothWays;
        std::function<void(civilization::Civilization&)> civTryAddFreeBuildings;
        std::function<void(civilization::Civilization&,
                           const std::string& constructionName,
                           int delta)>
            incrementCivBuiltItemsWithIncreasingCost;
        std::function<void(civilization::Civilization&,
                           const std::string& constructionName,
                           int delta)>
            incrementCivBoughtItemsWithIncreasingPrice;
        std::function<void(civilization::Civilization&, const civilization::PopupAlert& alert)>
            addCivPopupAlert;
        std::function<void(
            civilization::Civilization&,
            const std::string& text,
            const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
            civilization::NotificationCategory category,
            const std::vector<std::string>& icons)>
            addCivNotification;

        // --- Diplomacy, Battle & Automation ---
        std::function<void(civilization::Civilization&, civilization::Civilization&)>
            makeCivilizationsMeet;
        std::function<void(civilization::Civilization& civ,
                           civilization::Civilization& otherCiv,
                           std::string_view flagName,
                           int amount,
                           bool adjustWithGameSpeed)>
            setDiplomacyFlag;
        std::function<void(civilization::Civilization& civ,
                           civilization::Civilization& otherCiv,
                           std::string_view modifierName,
                           float amount)>
            addDiplomacyModifier;
        std::function<void(civilization::Civilization& civ,
                           civilization::Civilization& otherCiv,
                           std::string_view modifierName,
                           float amount)>
            addDiplomacyModifierOrMeet;
        /**
         * Mirrors CityConquestFunctions.diplomaticRepercussionsForLiberatingCity resurrection reset:
         * for every DiplomacyManager on [resurrectedCiv], makes peace if at War and clears
         * `flagsCountdown` and `diplomaticModifiers` on both sides.
         */
        std::function<void(civilization::Civilization& resurrectedCiv)>
            resetResurrectedCivDiplomacy;
        /**
         * Returns current influence values of every alive major civ (other than [excludingCiv])
         * that has a diplomacy entry on [cityState].
         */
        std::function<std::vector<float>(const civilization::Civilization& cityState,
                                         const civilization::Civilization& excludingCiv)>
            getCityStateOtherAliveMajorInfluences;
        /** Mirrors `cityState.getDiplomacyManagerOrMeet(majorCiv).getInfluence()`. */
        std::function<float(civilization::Civilization& cityState,
                            civilization::Civilization& majorCiv)>
            getCityStateDiplomacyInfluenceOrMeet;
        /** Mirrors `cityState.getDiplomacyManagerOrMeet(majorCiv).setInfluence(newInfluence)`. */
        std::function<void(civilization::Civilization& cityState,
                           civilization::Civilization& majorCiv,
                           float newInfluence)>
            setCityStateDiplomacyInfluenceOrMeet;
        /** Returns all alive civs currently at War with [civ] in `civ.diplomacy.values`. */
        std::function<std::vector<civilization::Civilization*>(
            const civilization::Civilization& civ)>
            getCivAliveWarOpponents;
        /** Mirrors `Battle.destroyIfDefeated(conqueredCiv, conqueringCiv, location)`. */
        std::function<void(civilization::Civilization& conqueredCiv,
                           civilization::Civilization& conqueringCiv,
                           const map::HexCoord& location)>
            battleDestroyIfDefeated;
        /** Mirrors `ConstructionAutomation(cityConstructions).chooseNextConstruction()`. */
        std::function<void(CityConstructions& cityConstructions)> chooseNextConstructionForAI;
        /** Mirrors `Automation.getTileForConstructionImprovement(city, improvement)`. */
        std::function<map::tile::Tile*(
            const City& city,
            const models::ruleset::tile::TileImprovement& improvement)>
            getTileForConstructionImprovement;
    };

    // --- Transient Fields ---

    civilization::Civilization* civ = nullptr;
    map::TileMap* tileMap = nullptr;
    gdx::OrderedSet<map::tile::Tile*> tilesInRange;
    models::ruleset::unique::GameContext state =
        models::ruleset::unique::GameContext::emptyState();

    /** So military units can enter the city even before deciding what to do with it. */
    bool hasJustBeenConquered = false;

    /** Transient manager carrying no persisted fields. */
    managers::CityEspionageManager espionage;

    /** Transient stats calculator bound to `*this`. */
    CityStats cityStats;

    /** Temporary variable saved for `rankSpecialist()`. */
    int currentGPPBonus = 0;

    // --- Serialized Fields (`name` inherited from `stats::INamed`) ---

    map::HexCoord location = map::HexCoord::Zero;
    std::string id = NO_ID;

    /** So cities in resistance that are recaptured are no longer in resistance. */
    std::string previousOwner;
    int turnAcquired = 0;
    int health = 200;

    managers::CityPopulationManager population;
    CityConstructions cityConstructions;
    managers::CityExpansionManager expansion;
    managers::CityReligionManager religion;

    models::Counter<std::string> resourceStockpiles;

    /** All tiles that this city controls. */
    gdx::OrderedSet<map::HexCoord> tiles;

    /** Tiles that have population assigned to them. */
    gdx::OrderedSet<map::HexCoord> workedTiles;

    /** Tiles that the population in them will not be reassigned. */
    gdx::OrderedSet<map::HexCoord> lockedTiles;

    bool manualSpecialists = false;
    bool isBeingRazed = false;
    bool attackedThisTurn = false;
    bool hasSoldBuildingThisTurn = false;
    bool isPuppet = false;
    /** Flag so that on `startTurn()` we reassign population. */
    bool shouldReassignPopulation = false;

    gdx::OrderedMap<std::string, bool> unitShouldUseSavedPromotion;
    gdx::OrderedMap<std::string, map::mapunit::UnitPromotions> unitToPromotions;

    bool avoidGrowth = false;

    /**
     * The very first founded city is the _original_ capital, while the _current_ capital can be
     * any other city after the original is captured. Cannot be razed and defines Domination Victory.
     */
    bool isOriginalCapital = false;

    /** Resource demanded for We Love the King Day. */
    std::string demandedResource;

    /** Internal timed flag countdowns keyed by [CityFlags] name. */
    gdx::OrderedMap<std::string, int> flagsCountdown;

    /** Persisted connected-to-capital status to allow "disconnected" notifications after loading. */
    bool connectedToCapitalStatus = false;

    // --- Lifecycle ---

    City();
    City(const City& other);
    City& operator=(const City& other);
    City(City&& other) noexcept;
    City& operator=(City&& other) noexcept;
    ~City() override = default;

    // --- Accessors for private-set & derived properties ---

    /** Effect: moved to disabled section in construction list, and not built during automation. */
    const gdx::OrderedSet<std::string>& disabledConstructions() const noexcept {
        return disabledConstructions_;
    }
    gdx::OrderedSet<std::string>& disabledConstructionsMutable() noexcept {
        return disabledConstructions_;
    }
    void resetDisabledConstructions();

    void resetSpecialistsControl();

    /** Neighboring explored cities within [maxDistance] tiles. */
    std::vector<City*> getNeighboringCities(int maxDistance = 12) const;

    CityFocus getCityFocus() const;
    void setCityFocus(CityFocus cityFocus);

    /**
     * Civ object for the original founder of this city.
     * Setting this also sets its backing serialization string `foundingCiv`.
     */
    civilization::Civilization* getFoundingCivObject() const;
    void setFoundingCivObject(civilization::Civilization* value);

    const std::string& getFoundingCivName() const noexcept { return foundingCiv_; }
    void setFoundingCivName(std::string civId);

    bool hasDiplomaticMarriage() const;

    // --- Pure / readonly functions ---

    City clone() const;
    std::shared_ptr<City> cloneShared() const;

    bool canBombard() const;

    map::tile::Tile& getCenterTile();
    const map::tile::Tile& getCenterTile() const;
    map::tile::Tile* getCenterTileOrNull() noexcept { return centerTile_; }
    const map::tile::Tile* getCenterTileOrNull() const noexcept { return centerTile_; }

    std::vector<map::tile::Tile*> getTiles() const;
    std::vector<map::tile::Tile*> getWorkableTiles() const;
    std::vector<map::tile::Tile*> getWorkedTiles() const;
    bool isWorked(const map::tile::Tile& tile) const;

    bool isCapital() const;
    bool isCoastal() const;
    bool isNaval() const;

    int getBombardRange() const;
    int getWorkRange() const;
    int getExpandRange() const;

    bool isConnectedToCapital() const;
    bool isConnectedToCapital(
        const std::function<bool(const gdx::OrderedSet<CapitalConnectionMedium>&)>&
            connectionTypePredicate) const;

    std::optional<std::vector<map::tile::Tile*>> getLandAttackPath(
        const City& destination,
        std::int32_t maxTurns = DEFAULT_MAX_ATTACK_PATH_TURNS) const;
    std::optional<std::vector<map::tile::Tile*>> getAmphibiousAttackPath(
        const City& destination,
        std::int32_t maxTurns = DEFAULT_MAX_ATTACK_PATH_TURNS) const;

    bool isGarrisoned() const;
    map::mapunit::MapUnit* getGarrison() const;

    bool hasFlag(CityFlags flag) const;
    int getFlag(CityFlags flag) const;

    bool isWeLoveTheKingDayActive() const;
    bool isInResistance() const;
    bool isBlockaded() const;

    const models::ruleset::Ruleset& getRuleset() const;
    const models::ruleset::Ruleset* getRulesetOrNull() const;

    models::ruleset::tile::ResourceSupplyList getResourcesGeneratedByCity() const;
    int getAvailableResourceAmount(const std::string& resourceName) const;
    int getAvailableResourceAmount(const models::ruleset::tile::TileResource& resource) const;

    bool isGrowing() const;
    bool isStarving() const;
    int foodForNextTurn() const;

    bool containsBuildingUnique(models::ruleset::unique::UniqueType uniqueType) const;
    bool containsBuildingUnique(models::ruleset::unique::UniqueType uniqueType,
                                const models::ruleset::unique::GameContext& stateArg) const;

    int getGreatPersonPercentageBonus() const;
    models::Counter<std::string> getGreatPersonPoints() const;

    void gainStockpiledResource(const models::ruleset::tile::TileResource& resource, int amount);

    void addStat(models::stats::Stat stat, int amount);

    int getGameResource(const models::stats::GameResource& gameResource) const;
    int getGameResource(models::stats::Stat stat) const;
    int getGameResource(models::stats::SubStat subStat) const;

    void addGameResource(const models::stats::GameResource& stat, int amount);
    void addGameResource(models::stats::Stat stat, int amount);
    void addGameResource(models::stats::SubStat subStat, int amount);

    int getStatReserve(models::stats::Stat stat) const;

    bool hasStatToBuy(models::stats::Stat stat, int price) const;

    int getMaxHealth() const;
    float getStrength() const;

    /** Gets max air units that can remain in the city untransported. */
    int getMaxAirUnits() const;

    std::string toString() const { return name; }

    bool isHolyCity() const;
    bool isHolyCityOf(const std::optional<std::string>& religionName) const;
    bool isHolyCityOf(std::string_view religionName) const;

    bool canBeDestroyed(bool justCaptured = false) const;

    // --- State-changing functions ---

    bool lockTile(const map::tile::Tile& tile);
    bool unlockTile(const map::tile::Tile& tile);

    bool workTile(const map::tile::Tile& tile);
    bool stopWorkingTile(const map::tile::Tile& tile);
    void clearWorkedTiles();

    void setTransients(civilization::Civilization& civInfo);
    void setTransients(civilization::Civilization* civInfo);

    void setFlag(CityFlags flag, int amount, bool adjustWithGameSpeed = false);
    void removeFlag(CityFlags flag);
    void resetWLTKD();

    /** Reassigns all specialists and unlocks all tiles (puppets, just captured, automated). */
    void reassignAllPopulation();

    /** Applies worked tiles optimization (aka CityFocus). */
    void reassignPopulation(bool resetLocked = false);

    /** Applies worked tiles optimization immediately for active human, or defers to `startTurn`. */
    void reassignPopulationDeferred();

    void destroyCity(bool overrideSafeties = false);

    void annexCity();
    void puppetCity(civilization::Civilization& conqueringCiv);
    void liberateCity(civilization::Civilization& conqueringCiv);
    void moveToCiv(civilization::Civilization& newCivInfo);

    void tryUpdateRoadStatus();

    int getGoldForSellingBuilding(const std::string& buildingName) const;
    void sellBuilding(const std::string& buildingName);
    void sellBuilding(const models::ruleset::Building& building);

    bool canPlaceNewUnit(const models::ruleset::unit::BaseUnit& construction) const;

    // --- Filter matching ---

    /** Implements `UniqueParameterType.CityFilter` with MultiFilter support. */
    bool matchesFilter(std::string_view filter,
                       bool multiFilter = true) const;
    bool matchesFilter(std::string_view filter,
                       const civilization::Civilization* viewingCiv,
                       bool multiFilter = true) const;

    /** Implements `UniqueParameterType.InCityFilter` ("in X" city filter). */
    bool matchesInFilter(std::string_view filter) const;
    bool matchesInFilter(std::string_view filter,
                         const civilization::Civilization* viewingCiv) const;

    // --- Unique queries ---

    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType) const;
    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        bool includeCivUniques = true) const;

    void forEachMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;
    void forEachMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;
    void forEachMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        bool includeCivUniques,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    std::vector<const models::ruleset::unique::Unique*> getLocalMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType) const;
    std::vector<const models::ruleset::unique::Unique*> getLocalMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext) const;

    void forEachLocalMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;
    void forEachLocalMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    std::vector<const models::ruleset::unique::Unique*> getMatchingUniquesWithNonLocalEffects(
        models::ruleset::unique::UniqueType uniqueType) const;
    std::vector<const models::ruleset::unique::Unique*> getMatchingUniquesWithNonLocalEffects(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext) const;

    void forEachMatchingUniqueWithNonLocalEffects(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    void forEachAffectingMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;
    void forEachAffectingMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    void clearCaches();

    std::vector<const models::ruleset::unique::Unique*> getTriggeredUniques(
        models::ruleset::unique::UniqueType trigger,
        bool includeCivUniques = true) const;
    std::vector<const models::ruleset::unique::Unique*> getTriggeredUniques(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter = {},
        bool includeCivUniques = true) const;

    void forEachTriggeredUnique(
        models::ruleset::unique::UniqueType trigger,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;
    void forEachTriggeredUnique(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
        bool includeCivUniques,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    std::vector<const models::ruleset::unique::Unique*> getLocalTriggeredUniques(
        models::ruleset::unique::UniqueType trigger) const;
    std::vector<const models::ruleset::unique::Unique*> getLocalTriggeredUniques(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter = {}) const;

    void forEachLocalTriggeredUnique(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;
    void forEachLocalTriggeredUnique(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    // --- Companion helpers ---

    static std::string pseudoRandomId(const civilization::Civilization& civ);

    static bool isLocalUniqueFilter(const models::ruleset::unique::Unique& unique) noexcept {
        return unique.isLocalEffect && !unique.isTimedTriggerable;
    }
    static bool nonLocalUniqueFilter(const models::ruleset::unique::Unique& unique) noexcept {
        return !unique.isLocalEffect;
    }
    static bool isTimedUniqueFilter(const models::ruleset::unique::Unique& unique) noexcept {
        return !unique.isTimedTriggerable;
    }

    // --- JSON serialization ---

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static City fromJson(const nlohmann::json& j);
    static std::shared_ptr<City> fromJsonShared(const nlohmann::json& j);

    // --- Runtime hook management ---

    /**
     * Registers `City`, `CityStats`, `CityConstructions`, and all city-manager callbacks
     * into Stage 1 city managers and Phase 2/3 lower-layer hook registries while preserving
     * any callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void rebindManagerPointers() noexcept;
    bool matchesSingleFilter(std::string_view filter,
                             const civilization::Civilization* viewingCiv) const;
    std::vector<const models::ruleset::tile::TileResource*> getLocalResources() const;

    map::tile::Tile* centerTile_ = nullptr;
    std::string foundingCiv_;
    mutable civilization::Civilization* foundingCivObjectCache_ = nullptr;
    gdx::OrderedSet<std::string> disabledConstructions_;
    std::string cityAIFocus_;

    mutable std::mutex pathingMutex_;
    mutable std::unordered_map<const civilization::Civilization*,
                               std::shared_ptr<map::pathingmap::PathingMap>>
        landAttackPathing_;
    mutable std::unordered_map<const civilization::Civilization*,
                               std::shared_ptr<map::pathingmap::PathingMap>>
        amphibiousAttackPathing_;
};

std::ostream& operator<<(std::ostream& os, const City& city);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const City& city);
void from_json(const nlohmann::json& j, City& city);

} // namespace unciv::logic::city
