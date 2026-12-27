#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapunit/MapUnitCache.hpp"
#include "unciv/logic/map/mapunit/UnitPromotions.hpp"
#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"

#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

// Forward declaration for UnitMovement in its exact upstream package namespace
// (`com.unciv.logic.map.mapunit.movement.UnitMovement`).
namespace unciv::logic::map::mapunit::movement {
class UnitMovement;
} // namespace unciv::logic::map::mapunit::movement

namespace unciv::logic::map::mapunit {

/**
 * Enum constants describing how/why a unit changed position, used in movement arrow overlay.
 *
 * Mirrors `com.unciv.ui.components.UnitMovementMemoryType` without cross-layer UI header coupling.
 */
enum class UnitMovementMemoryType {
    UnitMoved,
    UnitAttacked,   // For when attacked, killed, and moved into tile.
    UnitWithdrew,   // Caravel, destroyer, etc.
    UnitTeleported  // Paradrop, open borders end, air rebase, etc.
};

const std::string& unitMovementMemoryTypeName(UnitMovementMemoryType type);
UnitMovementMemoryType unitMovementMemoryTypeValueOf(std::string_view name);
std::optional<UnitMovementMemoryType> unitMovementMemoryTypeSafeValueOf(std::string_view name);
std::ostream& operator<<(std::ostream& os, UnitMovementMemoryType type);
void to_json(nlohmann::json& j, UnitMovementMemoryType type);
void from_json(const nlohmann::json& j, UnitMovementMemoryType& type);

/**
 * The immutable properties and mutable game state of an individual unit present on the map.
 *
 * Mirrors `com.unciv.logic.map.mapunit.MapUnit : IsPartOfGameInfoSerialization` 1:1.
 */
class MapUnit : public std::enable_shared_from_this<MapUnit> {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Sentinel invalid unit ID mirroring `Constants.NO_ID`. */
    static constexpr int NO_ID = -1;

    /** Fuzzy movement-exhaustion threshold mirroring `Constants.minimumMovementEpsilon`. */
    static constexpr float MINIMUM_MOVEMENT_EPSILON = 0.05f;

    /**
     * Timed status effect attached to a [MapUnit], sourcing uniques from a matching [Promotion].
     *
     * Mirrors `MapUnit.UnitStatus : IsPartOfGameInfoSerialization` 1:1.
     */
    class UnitStatus {
    public:
        static constexpr bool isPartOfGameInfoSerialization = true;

        std::string name;
        /** Decreases at *start of next turn* so defensive statuses persist on enemy turns. */
        int turnsLeft = 1;

        /** Transient resolved uniques from `ruleset.unitPromotions[name]?.uniqueObjects`. */
        std::vector<models::ruleset::unique::Unique> uniques;

        UnitStatus() = default;
        UnitStatus(std::string statusName, int turns)
            : name(std::move(statusName)), turnsLeft(turns) {}

        void setTransients(const MapUnit& unit);
        void setTransients(const models::ruleset::Ruleset& ruleset);

        UnitStatus clone() const { return UnitStatus(name, turnsLeft); }

        bool operator==(const UnitStatus& other) const {
            return name == other.name && turnsLeft == other.turnsLeft;
        }
        bool operator!=(const UnitStatus& other) const { return !(*this == other); }

        nlohmann::json toJson() const;
        static UnitStatus fromJson(const nlohmann::json& j);
    };

    /**
     * Container class representing a single instant in a [MapUnit]'s recent movement history.
     *
     * Mirrors `MapUnit.UnitMovementMemory : IsPartOfGameInfoSerialization` 1:1.
     */
    class UnitMovementMemory {
    public:
        static constexpr bool isPartOfGameInfoSerialization = true;

        HexCoord position = HexCoord::Zero;
        UnitMovementMemoryType type = UnitMovementMemoryType::UnitMoved;

        UnitMovementMemory() = default;
        UnitMovementMemory(HexCoord pos, UnitMovementMemoryType moveType) noexcept
            : position(pos), type(moveType) {}

        UnitMovementMemory clone() const noexcept { return UnitMovementMemory(position, type); }

        std::string toString() const;

        bool operator==(const UnitMovementMemory& other) const noexcept = default;
        bool operator!=(const UnitMovementMemory& other) const noexcept = default;

        nlohmann::json toJson() const;
        static UnitMovementMemory fromJson(const nlohmann::json& j);
    };

    /**
     * Lightweight movement facade mirroring `@Transient val movement = UnitMovement(this)`
     * while keeping `MapUnit.hpp` decoupled from complete `UnitMovement` pathfinding headers.
     */
    class MovementProxy {
    public:
        explicit MovementProxy(MapUnit& unitRef) noexcept : unit_(&unitRef) {}
        explicit MovementProxy(MapUnit* unitPtr) noexcept : unit_(unitPtr) {}
        MovementProxy(const MovementProxy& other) noexcept : unit_(other.unit_) {}
        MovementProxy& operator=(const MovementProxy& other) noexcept {
            if (this != &other) {
                unit_ = other.unit_;
                impl_.reset();
            }
            return *this;
        }
        MovementProxy(MovementProxy&& other) noexcept
            : unit_(other.unit_), impl_(std::move(other.impl_)) {}
        MovementProxy& operator=(MovementProxy&& other) noexcept {
            if (this != &other) {
                unit_ = other.unit_;
                impl_ = std::move(other.impl_);
            }
            return *this;
        }
        ~MovementProxy() = default;

        void rebindUnit(MapUnit& unitRef) noexcept {
            unit_ = &unitRef;
            impl_.reset();
        }

        /** Returns the lazily instantiated `movement::UnitMovement*` when hooked, else `nullptr`. */
        movement::UnitMovement* getImpl() const;
        void setImpl(std::shared_ptr<movement::UnitMovement> impl) noexcept {
            impl_ = std::move(impl);
        }

        void clearPathfindingCache();
        bool canMoveTo(const tile::Tile& tile, bool allowSwap = false) const;
        std::string getCannotMoveToReason(const tile::Tile& tile) const;
        bool canPassThrough(const tile::Tile& tile) const;
        bool canReach(const tile::Tile& tile) const;
        tile::Tile& headTowards(tile::Tile& destination);
        void moveToTile(tile::Tile& destination, bool considerZoneOfControl = true);
        void teleportToClosestMoveableTile();
        std::vector<tile::Tile*> getDistanceToTilesKeys() const;

    private:
        MapUnit* unit_ = nullptr;
        mutable std::shared_ptr<movement::UnitMovement> impl_;
    };

    /**
     * Optional runtime callbacks decoupling `MapUnit`, `MapUnitCache`, `UnitPromotions`,
     * `UnitTurnManager`, and `UnitUpgradeManager` from complete higher-layer definitions
     * (`GameInfo`, `Civilization`, `City`, `UnitMovement`, `BattleUnitCapture`,
     * `UnitAutomation`, `UncivGame`) so header dependencies remain acyclic.
     *
     * Callbacks overlapping with lower-layer registries (`Tile::RuntimeHooks`,
     * `TileMap::RuntimeHooks`, `GameContext::RuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `Unique::RuntimeHooks`, `UniqueTriggerActivation::RuntimeHooks`,
     * `BaseUnit::RuntimeHooks`, `IConstruction::RuntimeHooks`) automatically fall back
     * to those registries when left unset here.
     */
    struct RuntimeHooks {
        // --- Profiling & Global Settings ---
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;
        std::function<const models::metadata::GameSettings*()> getGameSettings;

        // --- GameInfo ---
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;
        std::function<civilization::Civilization*(GameInfo&, const std::string& civName)>
            getGameInfoCivilization;
        std::function<std::vector<civilization::Civilization*>(const GameInfo&)>
            getGameInfoAliveCityStates;
        std::function<std::optional<std::string>(const GameInfo&, const std::string& religionName)>
            getGameInfoReligionDisplayName;
        std::function<int(GameInfo&)> getGameInfoNextUnitId;
        std::function<float(const GameInfo&)> getGameInfoSpeedModifier;
        std::function<float(const GameInfo&)> getGameInfoSpeedGoldCostModifier;
        std::function<MapUnit*(GameInfo&, tile::Tile& tile, civilization::Civilization& forCiv)>
            spawnBarbarian;

        // --- Civilization ---
        std::function<std::string(const civilization::Civilization&)> getCivId;
        std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;
        std::function<models::ruleset::unique::GameContext(const civilization::Civilization&)>
            getCivState;
        std::function<const models::ruleset::nation::Nation*(const civilization::Civilization&)>
            getCivNation;
        std::function<bool(const civilization::Civilization&)> civIgnoreHillMovementCost;
        std::function<bool(const civilization::Civilization&)> isCivSpectator;
        std::function<bool(const civilization::Civilization&)> isCivBarbarian;
        std::function<bool(const civilization::Civilization&)> isCivCityState;
        std::function<bool(const civilization::Civilization&)> isCivMajor;
        std::function<bool(const civilization::Civilization&)> isCivDefeated;
        std::function<void(civilization::Civilization&)> destroyCiv;
        std::function<const civilization::Civilization*(const civilization::Civilization&)>
            getCivAllyCiv;
        std::function<int(const civilization::Civilization&)> getCivGold;
        std::function<void(civilization::Civilization&, int amount)> addCivGold;
        std::function<int(const civilization::Civilization&)>
            getCivDifficultyClearBarbarianCampReward;
        std::function<std::vector<city::City*>(const civilization::Civilization&)> getCivCities;
        std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
            isCivAtWarWith;
        std::function<bool(const civilization::Civilization& passingCiv,
                           const civilization::Civilization& tileOwner)>
            canCivPassThroughTiles;
        std::function<bool(const civilization::Civilization&,
                           std::string_view filter,
                           const models::ruleset::unique::GameContext& state,
                           bool multiFilter)>
            civMatchesFilter;
        std::function<bool(const civilization::Civilization&, const tile::Tile&)>
            civViewableTilesContains;
        std::function<std::vector<std::string>(const civilization::Civilization&,
                                               const tile::Tile&)>
            getCivViewableInvisibleUnitFilters;
        std::function<bool(const civilization::Civilization&, const tile::Tile&)>
            civOurTilesAndNeighboringTilesContains;
        std::function<void(civilization::Civilization&,
                           const std::optional<HexCoord>& explorerPosition)>
            updateCivViewableTiles;
        std::function<void(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;
        std::function<void(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
            const std::function<void(const models::ruleset::unique::Unique&)>& op)>
            forEachCivTriggeredUnique;
        std::function<const models::ruleset::unit::BaseUnit*(
            const civilization::Civilization&, const std::string& unitName)>
            getCivEquivalentUnit;
        std::function<void(civilization::Civilization&, MapUnit& unit, bool updateCivInfo)>
            addUnitToCiv;
        std::function<void(civilization::Civilization&, MapUnit& unit, bool updateCivInfo)>
            removeUnitFromCiv;
        std::function<MapUnit*(civilization::Civilization&,
                               const HexCoord& location,
                               const models::ruleset::unit::BaseUnit& baseUnit,
                               std::optional<int> unitId,
                               MapUnit* copiedFrom)>
            placeUnitNearTile;
        std::function<void(civilization::Civilization&,
                           const std::string& unitName,
                           const HexCoord& source,
                           const HexCoord& target)>
            addCivHistoricalAttackMemory;
        std::function<void(civilization::Civilization&, MapUnit& unit)> selectNextRuinsReward;
        std::function<void(civilization::Civilization& cityState,
                           civilization::Civilization& clearingCiv,
                           const HexCoord& position)>
            notifyCityStateBarbarianCampCleared;
        std::function<void(
            civilization::Civilization&,
            const std::string& text,
            const std::vector<models::ruleset::unique::TriggerNotificationAction>& actions,
            models::ruleset::unique::TriggerNotificationCategory category,
            const std::vector<std::string>& icons)>
            addCivNotification;

        // --- City ---
        std::function<civilization::Civilization*(const city::City&)> getCityCiv;
        std::function<tile::Tile*(const city::City&)> getCityCenterTile;
        std::function<models::ruleset::unique::GameContext(const city::City&)> getCityState;
        std::function<void(
            const city::City&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCityMatchingUnique;
        std::function<int(const city::City&)> getCityMaxAirUnits;
        std::function<void(city::City&)> setCityShouldReassignPopulation;

        // --- UnitMovement ---
        std::function<std::shared_ptr<movement::UnitMovement>(MapUnit&)> createUnitMovement;
        std::function<void(MapUnit&)> clearUnitPathfindingCache;
        std::function<bool(const MapUnit&, const tile::Tile&, bool allowSwap)> canUnitMoveTo;
        std::function<std::string(const MapUnit&, const tile::Tile&)> getCannotMoveToReason;
        std::function<bool(const MapUnit&, const tile::Tile&)> canUnitPassThrough;
        std::function<bool(const MapUnit&, const tile::Tile&)> canUnitReach;
        std::function<tile::Tile&(MapUnit&, tile::Tile& destination)> headUnitTowards;
        std::function<void(MapUnit&, tile::Tile& destination, bool considerZoneOfControl)>
            moveUnitToTile;
        std::function<void(MapUnit&)> teleportUnitToClosestMoveableTile;
        std::function<std::vector<tile::Tile*>(const MapUnit&)> getUnitDistanceToTilesKeys;

        // --- Battle & Automation ---
        std::function<void(MapUnit& attacker, MapUnit& civilian)> captureCivilianUnit;
        std::function<void(MapUnit& unit)> automateUnitMoves;
        std::function<void(MapUnit& unit)> automatedExplore;
    };

    // --- Persisted fields ---

    /** civName / civID owning the unit. */
    std::string owner;

    /** civName of original owner - relevant for returning captured workers from barbarians. */
    std::optional<std::string> originalOwner;

    /** Name key of the unit, used for serialization. */
    std::string name;

    /** Name of this individual unit, usually resulting from promotion. */
    std::optional<std::string> instanceName;

    /** Should not be changed directly - instead use [useMovementPoints]. */
    float currentMovement = 0.0f;
    int health = 100;
    int id = NO_ID;

    // Work, automation, fortifying, ...
    // Connect roads implies automated is true. It is specified by the action type.
    std::optional<std::string> action;
    bool automated = false;

    std::optional<HexCoord> automatedRoadConnectionDestination;

    int attacksThisTurn = 0;
    UnitPromotions promotions;

    /** Indicates if unit should be located with 'next unit' action. */
    bool due = true;

    bool isTransported = false;
    int turnsFortified = 0;

    // Track only *how many have been used*; derive max from uniques (left = max - used).
    gdx::OrderedMap<std::string, int> abilityToTimesUsed;

    std::optional<std::string> religion;
    int religiousStrengthLost = 0;

    /**
     * FIFO list of this unit's past positions (at most two items).
     * New item added once at end of turn and once at start. Used in movement arrow overlay.
     */
    std::vector<UnitMovementMemory> movementMemories;

    /** The most recent type of position change this unit has experienced. */
    UnitMovementMemoryType mostRecentMoveType = UnitMovementMemoryType::UnitMoved;

    /** All tiles that this unit has attacked since the start of its most recent turn. */
    std::vector<HexCoord> attacksSinceTurnStart;

    gdx::OrderedMap<std::string, UnitStatus> statusMap;

    // --- Transient fields ---

    civilization::Civilization* civ = nullptr;
    const models::ruleset::unit::BaseUnit* baseUnit = nullptr;
    tile::Tile* currentTile = nullptr;

    MovementProxy movement;
    UnitUpgradeManager upgrade;
    bool isDestroyed = false;
    MapUnitCache cache;

    /** Cached viewable tiles for this unit. */
    std::unordered_set<tile::Tile*> viewableTiles;

    // --- Lifecycle ---

    MapUnit();
    MapUnit(const MapUnit& other);
    MapUnit& operator=(const MapUnit& other);
    MapUnit(MapUnit&& other) noexcept;
    MapUnit& operator=(MapUnit&& other) noexcept;
    ~MapUnit() = default;

    // --- Initialization & pointer accessors ---

    bool hasTile() const noexcept { return currentTile != nullptr; }
    bool hasBaseUnit() const noexcept { return baseUnit != nullptr; }
    bool hasCiv() const noexcept { return civ != nullptr; }

    const models::ruleset::unit::BaseUnit& getBaseUnit() const;
    civilization::Civilization& getCiv() const;

    /** Resolves the active [Ruleset] from `civ`, `baseUnit`, `currentTile`, or `setTransients`. */
    const models::ruleset::Ruleset* getRulesetOrNull() const;

    /** Lazily resolved civilization of [originalOwner], or `nullptr`. */
    civilization::Civilization* originalOwningCiv() const;
    civilization::Civilization* getOriginalOwningCiv() const { return originalOwningCiv(); }

    // --- Pure / readonly queries ---

    /** Debug helper mirroring `override fun toString() = "$name - $owner"`. */
    std::string toString() const;

    /** Untranslated display name combining `instanceName`, `name`, and `religion`. */
    std::string displayName() const;

    /** Short untranslated display name (`"[$instanceName]"` or `"[$name]"`). */
    std::string shortDisplayName() const;

    /** Clones all persisted fields and unit/civ/baseUnit references (unplaced on map). */
    MapUnit clone() const;
    std::shared_ptr<MapUnit> cloneShared() const;

    const models::ruleset::unit::UnitType& type() const { return getBaseUnit().type(); }
    const models::ruleset::unit::UnitType& getType() const { return type(); }

    /** Locale-formatted `"currentMovement/maxMovement"` string. */
    std::string getMovementString() const;

    tile::Tile& getTile();
    const tile::Tile& getTile() const;

    city::City* getClosestCity() const;

    bool isMilitary() const { return getBaseUnit().isMilitary(); }
    bool isCivilian() const { return getBaseUnit().isCivilian(); }

    bool isActionUntilHealed() const;

    bool isFortified() const;
    bool isGuarding() const;
    bool isFortifyingUntilHealed() const;
    int getFortificationTurns() const;

    bool isSleeping() const;
    bool isSleepingUntilHealed() const;

    bool isMoving() const;
    tile::Tile& getMovementDestination() const;

    bool isAutomated() const noexcept { return automated; }

    bool isAutomatingRoadConnection() const;
    bool isExploring() const;
    bool isPreparingParadrop() const;
    bool isPreparingAirSweep() const;
    bool isSetUpForSiege() const;

    /**
     * @param includeOtherEscortUnit Whether to also check if the paired escort unit is idle.
     */
    bool isIdle(bool includeOtherEscortUnit = true) const;

    std::vector<const models::ruleset::unique::Unique*> getUniques() const;

    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType) const;
    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType,
        bool checkCivInfoUniques) const;
    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        bool checkCivInfoUniques = false) const;

    void forEachMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;
    void forEachMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        bool checkCivInfoUniques,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;
    void forEachMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;
    void forEachMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        bool checkCivInfoUniques,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    bool hasUnique(models::ruleset::unique::UniqueType uniqueType) const;
    bool hasUnique(models::ruleset::unique::UniqueType uniqueType,
                   bool checkCivInfoUniques) const;
    bool hasUnique(models::ruleset::unique::UniqueType uniqueType,
                   const models::ruleset::unique::GameContext& gameContext,
                   bool checkCivInfoUniques = false) const;

    std::vector<const models::ruleset::unique::Unique*> getTriggeredUniques(
        models::ruleset::unique::UniqueType trigger,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter = {})
        const;
    std::vector<const models::ruleset::unique::Unique*> getTriggeredUniques(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter = {})
        const;

    /** Gets *per turn* resource requirements - excludes immediate costs for stockpiled resources. */
    models::Counter<std::string> getResourceRequirementsPerTurn() const;

    bool requiresResource(const std::string& resource) const;

    bool hasMovement() const noexcept { return currentMovement > 0.0f; }

    int getMaxMovement(bool ignoreOtherUnit = false) const;

    bool hasUnitMovedThisTurn() const;

    /** Determines this unit's current maximum vision range from unit, civ, and tile uniques. */
    int getVisibilityRange() const;

    int maxAttacksPerTurn() const;

    bool canAttack() const;

    int getRange() const;

    /** How many tiles away this air unit can relocate to or reach in one move. */
    int getAirUnitMovementRange() const { return getRange() * 2; }

    bool isEmbarked() const;

    /** Whether this unit would be embarked if it were standing on [tile]. */
    bool isEmbarkedAt(const tile::Tile& tile) const;

    /**
     * Whether this unit currently has an invisibility unique that hides it from [to]
     * (ignores fog of war, own-civ exemption, and detection).
     */
    bool hasActiveInvisibilityUnique(const civilization::Civilization& to) const;

    /** Whether [civParam] can currently see this unit on the map, accounting for fog and invisibility. */
    bool isVisibleTo(const civilization::Civilization& civParam) const;

    bool canFortify(bool ignoreAlreadyFortified = false) const;

    int getHealAmountForCurrentTile() const;

    /** Returns the health points this [MapUnit] will receive if healing on [tile]. */
    int healingAmountForTile(const tile::Tile& tile, bool noTerrainDamage = false) const;

    /** Only military land units can truly garrison. */
    bool canGarrison() const { return isMilitary() && getBaseUnit().isLandUnit(); }

    bool isGreatPerson() const { return getBaseUnit().isGreatPerson(); }
    bool isGreatPersonOfType(std::string_view typeName) const {
        return getBaseUnit().isGreatPersonOfType(typeName);
    }

    bool canIntercept(const tile::Tile& attackedTile) const;
    int getInterceptionRange() const;
    bool canIntercept() const;
    int interceptChance() const;
    int interceptDamagePercentBonus() const;
    float receivedInterceptDamageFactor() const;

    int getDamageFromTerrain() const;
    int getDamageFromTerrain(const tile::Tile& tile) const;

    bool isTransportTypeOf(const MapUnit& mapUnit) const;

    /**
     * Returns the free capacity of this carrier for [unit] or units matching the same Unique filters.
     */
    int checkCarryCapacity(const MapUnit& unit) const;
    int checkCarryCapacity(const MapUnit& unit,
                           const std::vector<const MapUnit*>& carriedUnits) const;

    bool canTransport(const MapUnit& unit) const;

    /** Gets a Nuke's blast radius from the `BlastRadius` unique, defaulting to 2. */
    int getNukeBlastRadius() const;

    /** Implements `UniqueParameterType.MapUnitFilter` with optional MultiFilter support. */
    bool matchesFilter(
        std::string_view filter,
        bool multiFilter = true,
        const models::ruleset::unique::GameContext& state =
            models::ruleset::unique::GameContext::emptyState()) const;

    bool canBuildImprovement(const models::ruleset::tile::TileImprovement& improvement) const;
    bool canBuildImprovement(const models::ruleset::tile::TileImprovement& improvement,
                             const tile::Tile& tile) const;

    std::optional<std::string> getReligionDisplayName() const;

    int getForceEvaluation() const;

    MapUnit* getOtherEscortUnit() const;

    bool isEscorting() const;

    bool threatensCiv(const civilization::Civilization& civInfo) const;

    bool isNuclearWeapon() const;

    // --- State-changing functions ---

    void setTransients(const models::ruleset::Ruleset& ruleset);

    void updateUniques();

    void copyStatisticsTo(MapUnit& newUnit);

    /** Updates this unit's cache of viewable tiles and its civ's viewable tiles. */
    void updateVisibleTiles(bool updateCivViewableTiles = true,
                            std::optional<HexCoord> explorerPosition = std::nullopt);

    /** Can accept a negative number to gain movement points. */
    void useMovementPoints(float amount);

    void fortify();
    void fortifyUntilHealed();
    void fortifyIfCan();

    void doAction();

    void healBy(int amount);

    void takeDamage(int amount);

    void destroy(bool destroyTransportedUnit = true);

    void gift(civilization::Civilization& recipient);

    /** Destroys the unit and triggers `TriggerUponExpendingUnit` uniques. */
    void consume();

    void removeFromTile();

    void moveThroughTile(tile::Tile& tile);

    void putInTile(tile::Tile& tile);

    void startEscorting();
    void stopEscorting();

    void disband();

    /**
     * Assigns ownership to [civInfo], updating its unit manager and our [cache].
     * Used during game load to rebuild transient unit lists from Tile data.
     */
    void assignOwner(civilization::Civilization& civInfo, bool updateCivInfo = true);

    void capturedBy(civilization::Civilization& captor);

    /** Adds current position and most recent movement type to [movementMemories] (max 2 entries). */
    void addMovementMemory();

    UnitStatus* getStatus(std::string_view statusName);
    const UnitStatus* getStatus(std::string_view statusName) const;
    bool hasStatus(std::string_view statusName) const;
    void setStatus(const std::string& statusName, int turns);
    void removeStatus(const std::string& statusName);

    // --- Shared helper hooks used by companion classes (UnitPromotions / UnitTurnManager / UnitUpgradeManager) ---

    /** Helper invoking `civ.forEachMatchingUnique(uniqueType, gameContext, op)` via RuntimeHooks. */
    void forEachCivMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    /** Helper invoking `civ.forEachMatchingUnique(uniqueType, civ.state, op)` via RuntimeHooks. */
    void forEachCivMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    // --- JSON serialization ---

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static MapUnit fromJson(const nlohmann::json& j);
    static std::shared_ptr<MapUnit> fromJsonShared(const nlohmann::json& j);

    // --- Runtime hook management ---

    /**
     * Registers MapUnit-backed callbacks on lower-layer hook registries (`GameContext`,
     * `Conditionals`, `UniqueTriggerActivation`, `BaseUnit`, `TileImprovement`, `Tile`,
     * `TileMap`, `CarrierSlotMatcher`, `MapVisualization`) while preserving any hooks
     * already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    int adjacentHealingBonus() const;
    bool cannotCarry(const MapUnit& unit) const;
    bool isAlly(const civilization::Civilization& otherCiv) const;
    bool matchesSingleFilter(std::string_view filter,
                             const models::ruleset::unique::GameContext& state) const;
    static MapUnit* getUnguardedCivilian(const tile::Tile& tile, const MapUnit& attacker);
    void clearEncampment(tile::Tile& tile);
    void getAncientRuinBonus(tile::Tile& tile);
    std::shared_ptr<MapUnit> selfSharedPtr();

    // Private persisted cache field
    mutable bool escorting_ = false;

    // Private transient fields
    models::ruleset::unique::UniqueMap tempUniquesMap_;
    /** Temp map excluding unit uniques (only promotions and statuses). */
    models::ruleset::unique::UniqueMap nonUnitUniquesMap_;
    const models::ruleset::Ruleset* rulesetHint_ = nullptr;

    mutable bool originalOwningCivComputed_ = false;
    mutable std::optional<std::string> cachedOriginalOwner_;
    mutable civilization::Civilization* originalOwningCivCache_ = nullptr;
};

std::ostream& operator<<(std::ostream& os, const MapUnit::UnitMovementMemory& memory);
std::ostream& operator<<(std::ostream& os, const MapUnit& unit);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const MapUnit::UnitStatus& status);
void from_json(const nlohmann::json& j, MapUnit::UnitStatus& status);
void to_json(nlohmann::json& j, const MapUnit::UnitMovementMemory& memory);
void from_json(const nlohmann::json& j, MapUnit::UnitMovementMemory& memory);
void to_json(nlohmann::json& j, const MapUnit& unit);
void from_json(const nlohmann::json& j, MapUnit& unit);

} // namespace unciv::logic::map::mapunit
