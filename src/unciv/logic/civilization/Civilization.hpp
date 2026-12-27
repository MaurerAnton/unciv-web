#pragma once

#include <array>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/json/LastSeenImprovement.hpp"
#include "unciv/logic/Versioning.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/CivConstructions.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/ExploredRegion.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/CityStatePersonality.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/civilization/managers/EspionageManager.hpp"
#include "unciv/logic/civilization/managers/GoldenAgeManager.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/PolicyManager.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/RuinsManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/civilization/transients/CivInfoStatsForNextTurn.hpp"
#include "unciv/logic/civilization/transients/CivInfoTransientCache.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/TemporaryUnique.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/GameResource.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/stats/SubStat.hpp"

namespace unciv::logic::civilization {

class CivilizationInfoPreview;

/**
 * Spatial proximity classification between two civilizations.
 *
 * Mirrors `com.unciv.logic.civilization.Proximity` 1:1.
 * Note: Uses default underlying type `int` to match forward declarations in
 * `CivInfoTransientCache.hpp`.
 */
enum class Proximity {
    None,      // i.e. no cities
    Neighbors,
    Close,
    Far,
    Distant
};

inline constexpr std::size_t PROXIMITY_COUNT = 5;

class ProximityUtil {
public:
    static constexpr bool isPartOfGameInfoSerialization = true;

    static const std::array<Proximity, PROXIMITY_COUNT>& entries();
    static const std::array<Proximity, PROXIMITY_COUNT>& values();
    static const std::string& name(Proximity value);
    static int ordinal(Proximity value) noexcept;
    static Proximity valueOf(std::string_view valueName);
    static std::optional<Proximity> safeValueOf(std::string_view valueName);
    static bool isValid(std::string_view valueName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(Proximity value);
    static Proximity fromJson(const nlohmann::json& j);
};

std::ostream& operator<<(std::ostream& os, Proximity value);
void to_json(nlohmann::json& j, Proximity value);
void from_json(const nlohmann::json& j, Proximity& value);

/**
 * Named countdown flags stored in `Civilization::flagsCountdown`.
 *
 * Mirrors `com.unciv.logic.civilization.CivFlags` 1:1.
 */
enum class CivFlags {
    CityStateGreatPersonGift,
    TurnsTillCityStateElection,
    TurnsTillNextDiplomaticVote,
    ShowDiplomaticVotingResults,
    ShouldResetDiplomaticVotes,
    RecentlyBullied,
    TurnsTillCallForBarbHelp,
    RevoltSpawning
};

inline constexpr std::size_t CIV_FLAGS_COUNT = 8;

class CivFlagsUtil {
public:
    static const std::array<CivFlags, CIV_FLAGS_COUNT>& entries();
    static const std::array<CivFlags, CIV_FLAGS_COUNT>& values();
    static const std::string& name(CivFlags flag);
    static int ordinal(CivFlags flag) noexcept;
    static CivFlags valueOf(std::string_view flagName);
    static std::optional<CivFlags> safeValueOf(std::string_view flagName);
    static bool isValid(std::string_view flagName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(CivFlags flag);
    static CivFlags fromJson(const nlohmann::json& j);
};

std::ostream& operator<<(std::ostream& os, CivFlags flag);
void to_json(nlohmann::json& j, CivFlags flag);
void from_json(const nlohmann::json& j, CivFlags& flag);

/**
 * Full runtime and persisted state for a civilization (major civ, city-state,
 * barbarian, or spectator).
 *
 * Mirrors `com.unciv.logic.civilization.Civilization` 1:1.
 */
class Civilization : public std::enable_shared_from_this<Civilization> {
public:
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Archived notifications recorded for a single historical turn.
     * Mirrors `Civilization.NotificationsLog`.
     */
    class NotificationsLog {
    public:
        static constexpr bool isPartOfGameInfoSerialization = true;

        int turn = 0;
        std::vector<Notification> notifications;

        NotificationsLog() = default;
        explicit NotificationsLog(int turnValue) noexcept : turn(turnValue) {}
        NotificationsLog(int turnValue, std::vector<Notification> notificationsValue)
            : turn(turnValue), notifications(std::move(notificationsValue)) {}

        NotificationsLog clone() const;

        bool operator==(const NotificationsLog& other) const;
        bool operator!=(const NotificationsLog& other) const { return !(*this == other); }

        nlohmann::json toJson() const;
        static NotificationsLog fromJson(const nlohmann::json& j);
    };

    /**
     * Container representing a historical attack recently performed by this civilization.
     *
     * Mirrors `Civilization.HistoricalAttackMemory`.
     */
    class HistoricalAttackMemory {
    public:
        static constexpr bool isPartOfGameInfoSerialization = true;

        std::optional<std::string> attackingUnit = std::nullopt;
        map::HexCoord source = map::HexCoord::Zero;
        map::HexCoord target = map::HexCoord::Zero;

        HistoricalAttackMemory() = default;
        HistoricalAttackMemory(std::optional<std::string> attackingUnitName,
                               map::HexCoord sourcePos,
                               map::HexCoord targetPos)
            : attackingUnit(std::move(attackingUnitName)),
              source(sourcePos),
              target(targetPos) {}

        HistoricalAttackMemory clone() const;

        bool operator==(const HistoricalAttackMemory& other) const;
        bool operator!=(const HistoricalAttackMemory& other) const { return !(*this == other); }

        nlohmann::json toJson() const;
        static HistoricalAttackMemory fromJson(const nlohmann::json& j);
    };

    /**
     * Runtime hooks decoupling `Civilization` from not-yet-translated modules
     * (`WorkerAutomation`, `Timers`, `WorldScreen` AutoPlay).
     */
    struct RuntimeHooks {
        /** Mirrors `Timers.timeThis(name, block)`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;

        /** Mirrors `WorkerAutomation(civ, currentTurn)`. */
        std::function<std::shared_ptr<void>(Civilization&, int currentTurn)> createWorkerAutomation;

        /** Mirrors `workerAutomation.cachedForTurn`. */
        std::function<int(const std::shared_ptr<void>&)> getWorkerAutomationCachedTurn;

        /**
         * Mirrors:
         * `val worldScreen = UncivGame.Current.worldScreen ?: return false`
         * `worldScreen.selectedGameView.civView.getCiv() == this && worldScreen.autoPlay.isAutoPlaying()`
         */
        std::function<bool(const Civilization&)> isWorldScreenAutoPlayingForCiv;
    };

    // --- Transient fields ---

    GameInfo* gameInfo = nullptr;

    // Constant per nation, cached by setNation() / setNationTransient()
    bool isMajorCiv = false;
    bool isMinorCiv = false;
    bool isCityState = false;
    bool isBarbarian = false;
    bool isSpectator = false;

    models::ruleset::unique::GameContext state = models::ruleset::unique::GameContext::EmptyState;

    managers::UnitManager units;
    diplomacy::DiplomacyFunctions diplomacyFunctions;

    gdx::OrderedSet<map::tile::Tile*> viewableTiles;

    /**
     * For each tile some detector unit of ours can see, the unit filters
     * (`UniqueType::CanSeeInvisibleUnits`) it could detect there.
     */
    gdx::OrderedMap<map::tile::Tile*, gdx::OrderedSet<std::string>> viewableInvisibleUnitsTiles;

    /** Performance cache used by movement calculation. */
    bool hasActiveEnemyMovementPenalty = false;

    /** Performance cache of active enemy movement penalty uniques. */
    std::optional<std::vector<const models::ruleset::unique::Unique*>> enemyMovementPenaltyUniques;

    models::ruleset::tile::ResourceSupplyList detailedCivResources;
    models::ruleset::tile::ResourceSupplyList summarizedCivResourceSupply;
    models::ruleset::unique::UniqueMap civResourcesUniqueMap;

    diplomacy::CityStateFunctions cityStateFunctions;

    /** Cached boolean equal to `!passableImpassables.empty()`. */
    bool passThroughImpassableUnlocked = false;

    gdx::OrderedSet<map::HexCoord> neutralRoads;

    transients::CivInfoStatsForNextTurn stats;
    transients::CivInfoTransientCache cache;

    bool hasLongCountDisplayUnique = false;

    // --- Serialized fields ---

    PlayerType playerType = PlayerType::AI;

    /** Used in online multiplayer for human players. */
    std::string playerId;

    /** Online multiplayer inactivity threshold (in minutes) before forced resign. */
    int playerMinutesBeforeForceResign = 3 * 24 * 60;

    /** Total number of seconds spent on turns. Recorded at the end of each turn. */
    int totalTurnTimeSeconds = 0;

    /** Count of turns played while controlled by a human. */
    int turnsPlayedAsHuman = 0;

    std::optional<Version> lastTurnProcessedWithVersion = std::nullopt;

    /** The civ's gold reserves. Prefer `addGold()` for overflow-safe mutation. */
    int gold = 0;

    /** The civ's name (matches `Nation::name` outside unit tests). */
    std::string civName;

    /** The civ's unique JSON key (defaulted to `Nation::name`). */
    std::string civID;

    managers::TechManager tech;
    managers::PolicyManager policies;
    CivConstructions civConstructions;
    managers::quests::QuestManager questManager;
    managers::ReligionManager religionManager;
    managers::GoldenAgeManager goldenAges;
    managers::GreatPersonManager greatPeople;
    managers::EspionageManager espionageManager;
    managers::VictoryManager victoryManager;
    managers::RuinsManager ruinsManager;
    gdx::OrderedMap<std::string, diplomacy::DiplomacyManager> diplomacy;
    gdx::OrderedMap<std::string, Proximity> proximity;
    std::vector<PopupAlert> popupAlerts;
    std::vector<std::string> naturalWonders;

    std::vector<Notification> notifications;
    std::optional<int> notificationCountAtStartTurn = std::nullopt;
    std::vector<NotificationsLog> notificationsLog;

    /** For trades here, ourOffers is this civ's offers, theirOffers is the requester's offers. */
    std::vector<trade::TradeRequest> tradeRequests;

    /** Countdown flags keyed by flag name. */
    gdx::OrderedMap<std::string, int> flagsCountdown;

    models::Counter<std::string> resourceStockpiles;
    std::vector<models::ruleset::unique::TemporaryUnique> temporaryUniques;

    std::vector<std::shared_ptr<city::City>> cities;
    int citiesCreated = 0;

    /** Constructions disabled when a new city is founded. */
    gdx::OrderedSet<std::string> disabledCityConstructions;

    ExploredRegion exploredRegion;
    json::LastSeenImprovement lastSeenImprovement;

    bool hasEverOwnedOriginalCapital = false;
    gdx::OrderedSet<std::string> passableImpassables;

    int numMinorCivsAttacked = 0;
    int totalCultureForContests = 0;
    int totalFaithForContests = 0;

    /** Optional title pattern for the leader (e.g. `"King [leaderName]"`). */
    std::string leaderTitle;

    std::vector<HistoricalAttackMemory> attacksSinceTurnStart;
    bool hasMovedAutomatedUnits = false;
    CivRankingHistory statsHistory;

    diplomacy::CityStatePersonality cityStatePersonality = diplomacy::CityStatePersonality::Neutral;
    std::optional<std::string> cityStateResource = std::nullopt;
    std::optional<std::string> cityStateUniqueUnit = std::nullopt;

    // --- Constructors & special members ---

    Civilization();
    explicit Civilization(std::string civNameValue);
    explicit Civilization(const models::ruleset::nation::Nation& nationValue);
    Civilization(std::string civNameValue, std::string civIdValue);
    Civilization(const models::ruleset::nation::Nation& nationValue, std::string civIdValue);

    Civilization(const Civilization& other);
    Civilization& operator=(const Civilization& other);
    Civilization(Civilization&& other) noexcept;
    Civilization& operator=(Civilization&& other) noexcept;
    ~Civilization() = default;

    // --- Clone ---

    Civilization clone() const;
    std::shared_ptr<Civilization> cloneShared() const;

    // --- WorkerAutomation & start bias context ---

    /**
     * Returns an instance of WorkerAutomation valid for the duration of the current turn
     * (via `RuntimeHooks::createWorkerAutomation`).
     */
    std::shared_ptr<void> getWorkerAutomation();

    template <typename T>
    std::shared_ptr<T> getWorkerAutomationAs() {
        return std::static_pointer_cast<T>(getWorkerAutomation());
    }

    /** Context for `UniqueType::StartBias` during map gen / start placement. */
    models::ruleset::unique::GameContext getGameContextForStartBias() const;

    bool isGameInfoInitialized() const noexcept { return gameInfo != nullptr; }

    // --- Nation & ModConstants accessors ---

    const models::ruleset::nation::Nation& nation() const;
    const models::ruleset::nation::Nation& getNation() const { return nation(); }
    const models::ruleset::nation::Nation* getNationOrNull() const noexcept { return nationPtr_; }
    bool isNationInitialized() const noexcept { return nationPtr_ != nullptr; }

    const models::ModConstants& modConstants() const;
    const models::ModConstants& getModConstants() const { return modConstants(); }

    /** Convenience view returning non-owning `City*` pointers for all owned cities. */
    std::vector<city::City*> getCityPointers() const;

    // --- Pure / readonly queries ---

    bool hasExplored(const map::tile::Tile& tile) const;

    const models::ruleset::nation::Difficulty& getDifficulty() const;

    /** Makes this civilization meet `civInfo` if needed and returns the DiplomacyManager. */
    diplomacy::DiplomacyManager& getDiplomacyManagerOrMeet(Civilization& civInfo);

    diplomacy::DiplomacyManager* getDiplomacyManager(const Civilization& civInfo);
    const diplomacy::DiplomacyManager* getDiplomacyManager(const Civilization& civInfo) const;
    diplomacy::DiplomacyManager* getDiplomacyManager(const std::string& civId);
    const diplomacy::DiplomacyManager* getDiplomacyManager(const std::string& civId) const;

    Proximity getProximity(const Civilization& civInfo) const;
    Proximity getProximity(const std::string& civId) const;

    /** Returns undefeated, non-spectator known civs. */
    std::vector<Civilization*> getKnownCivs() const;

    /** Returns undefeated known civs including spectators. */
    std::vector<Civilization*> getKnownCivsWithSpectators() const;

    void forEachKnownCiv(bool withSpectators,
                         const std::function<void(Civilization&)>& op) const;
    void forEachKnownCiv(const std::function<void(Civilization&)>& op) const {
        forEachKnownCiv(false, op);
    }

    bool knows(const std::string& otherCivId) const;
    bool knows(const Civilization& otherCiv) const { return knows(otherCiv.civID); }

    city::City* getCapital(bool firstCityIfNoCapital = true) const;

    bool isHuman() const noexcept { return playerType == PlayerType::Human; }
    bool isAI() const noexcept { return playerType == PlayerType::AI; }
    bool isAIOrAutoPlaying() const;
    bool isOneCityChallenger() const;
    bool isCurrentPlayer() const;
    bool isAlive() const { return !isDefeated(); }
    bool hasSpectatorVision() const;

    const models::ruleset::nation::CityStateType& cityStateType() const;
    const models::ruleset::nation::CityStateType& getCityStateType() const {
        return cityStateType();
    }

    bool hasMetCivTerritory(const Civilization& otherCiv) const;
    int getCompletedPolicyBranchesCount() const;
    std::vector<std::string> getPreferredVictoryTypes() const;
    const models::ruleset::nation::Personality& getPersonality() const;

    void updateStatsForNextTurn();
    int getHappiness() const noexcept { return stats.happiness; }

    bool canSeeResource(const models::ruleset::tile::TileResource* resource) const;
    bool canSeeResource(const models::ruleset::tile::TileResource& resource) const {
        return canSeeResource(&resource);
    }

    const models::ruleset::tile::ResourceSupplyList& getCivResourceSupply() const noexcept {
        return summarizedCivResourceSupply;
    }

    models::ruleset::tile::ResourceSupplyList getPerTurnResourcesWithOriginsForTrade() const;
    models::ruleset::tile::ResourceSupplyList getStockpiledResourcesForTrade() const;

    bool isCapitalConnectedToCity(const city::City& city) const;
    bool isCapitalConnectedToCity(const city::City* city) const;

    gdx::OrderedMap<std::string, int> getCivResourcesByName() const;
    int getResourceAmount(const std::string& resourceName) const;
    int getResourceAmount(const models::ruleset::tile::TileResource& resource) const;
    float getResourceModifier(const models::ruleset::tile::TileResource& resource) const;
    bool hasResource(const std::string& resourceName) const {
        return getResourceAmount(resourceName) > 0;
    }
    bool hasResource(const models::ruleset::tile::TileResource& resource) const {
        return getResourceAmount(resource) > 0;
    }

    bool hasUnique(models::ruleset::unique::UniqueType uniqueType) const {
        return hasUnique(uniqueType, state);
    }
    bool hasUnique(models::ruleset::unique::UniqueType uniqueType,
                   const models::ruleset::unique::GameContext& gameContext) const;

    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType) const {
        return getMatchingUniques(uniqueType, state);
    }
    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext) const;

    void forEachMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const {
        forEachMatchingUnique(uniqueType, state, op);
    }
    void forEachMatchingUnique(
        models::ruleset::unique::UniqueType uniqueType,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    std::vector<const models::ruleset::unique::Unique*> getTriggeredUniques(
        models::ruleset::unique::UniqueType trigger) const {
        return getTriggeredUniques(trigger, state, {}, false);
    }
    std::vector<const models::ruleset::unique::Unique*> getTriggeredUniques(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter = {},
        bool ignoreCities = false) const;

    void forEachTriggeredUnique(
        models::ruleset::unique::UniqueType trigger,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const {
        forEachTriggeredUnique(trigger, state, {}, false, op);
    }
    void forEachTriggeredUnique(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const {
        forEachTriggeredUnique(trigger, gameContext, triggerFilter, false, op);
    }
    void forEachTriggeredUnique(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
        bool ignoreCities,
        const std::function<void(const models::ruleset::unique::Unique&)>& op) const;

    bool matchesFilter(std::string_view filter, bool multiFilter = true) const {
        return matchesFilter(filter, &state, multiFilter);
    }
    bool matchesFilter(std::string_view filter,
                       const models::ruleset::unique::GameContext* context,
                       bool multiFilter = true) const;
    bool matchesFilter(std::string_view filter,
                       const models::ruleset::unique::GameContext& context,
                       bool multiFilter = true) const {
        return matchesFilter(filter, &context, multiFilter);
    }

    bool matchesSingleFilter(std::string_view filter) const {
        return matchesSingleFilter(filter, &state);
    }
    bool matchesSingleFilter(std::string_view filter,
                             const models::ruleset::unique::GameContext* context) const;
    bool matchesSingleFilter(std::string_view filter,
                             const models::ruleset::unique::GameContext& context) const {
        return matchesSingleFilter(filter, &context);
    }

    bool shouldOpenTechPicker() const;

    const models::ruleset::Building& getEquivalentBuilding(const std::string& buildingName) const;
    const models::ruleset::Building& getEquivalentBuilding(
        const models::ruleset::Building& baseBuilding) const;

    const models::ruleset::tile::TileImprovement& getEquivalentTileImprovement(
        const std::string& tileImprovementName) const;
    const models::ruleset::tile::TileImprovement& getEquivalentTileImprovement(
        const models::ruleset::tile::TileImprovement& tileImprovement) const;

    const models::ruleset::unit::BaseUnit& getEquivalentUnit(const std::string& baseUnitName) const;
    const models::ruleset::unit::BaseUnit& getEquivalentUnit(
        const models::ruleset::unit::BaseUnit& baseUnit) const;

    const models::ruleset::Building* capitalCityIndicator(const city::City* city = nullptr) const;

    std::string toString() const { return civID; }

    bool isDefeated() const;

    const models::ruleset::tech::Era& getEra() const noexcept { return tech.era; }
    int getEraNumber() const noexcept;

    bool isAtWarWith(const Civilization& otherCiv) const;
    bool isAtWar() const;
    std::vector<Civilization*> getCivsAtWarWith() const;

    std::string getLeaderDisplayName() const;
    int getStatForRanking(RankingType category) const;

    int getMilitaryMight() const;
    void resetMilitaryMightCache() noexcept { cachedMilitaryMight_ = -1; }

    bool isMinorCivAggressor() const noexcept { return numMinorCivsAttacked >= 2; }
    bool isMinorCivWarmonger() const noexcept { return numMinorCivsAttacked >= 4; }

    bool isLongCountActive() const;
    bool isLongCountDisplay() const;

    gdx::OrderedMap<std::string, double> calculateScoreBreakdown() const;
    double calculateTotalScore() const;

    // --- State-changing functions ---

    void setNameForUnitTests(std::string name) { civName = std::move(name); }

    void setNationTransient();
    void setNation(const models::ruleset::nation::Nation& nationValue);
    void setTransients();

    void addFlag(const std::string& flag, int count);
    void addFlag(CivFlags flag, int count);
    void removeFlag(const std::string& flag);
    void removeFlag(CivFlags flag);
    bool hasFlag(const std::string& flag) const;
    bool hasFlag(CivFlags flag) const;

    int getTurnsBetweenDiplomaticVotes() const;
    std::optional<int> getTurnsTillNextDiplomaticVote() const;
    std::optional<int> getRecentBullyingCountdown() const;
    std::optional<int> getTurnsTillCallForBarbHelp() const;

    bool mayVoteForDiplomaticVictory() const;
    void diplomaticVoteForCiv(const std::optional<std::string>& chosenCivID);
    bool shouldShowDiplomaticVotingResults() const;

    /** Modify gold by `delta` with exact 32-bit signed saturation (no UB). */
    void addGold(int delta) noexcept;

    bool hasStatToBuy(models::stats::Stat stat, int price) const;
    void addStats(const models::stats::Stats& statsToAdd);
    void addStat(models::stats::Stat stat, int amount);
    void addGameResource(const models::stats::GameResource& resource, int amount);
    void addGameResource(models::stats::Stat stat, int amount) { addStat(stat, amount); }
    void addGameResource(models::stats::SubStat subStat, int amount);
    void addGameResource(const models::ruleset::tile::TileResource& resource, int amount);

    int getGameResource(const models::stats::GameResource& gameResource) const;
    int getGameResource(models::stats::Stat stat) const { return getStatReserve(stat); }
    int getGameResource(models::stats::SubStat subStat) const;
    int getGameResource(const models::ruleset::tile::TileResource& resource) const {
        return getResourceAmount(resource);
    }

    void gainStockpiledResource(const models::ruleset::tile::TileResource& resource, int amount);
    int getStatReserve(models::stats::Stat stat) const;

    // --- Notifications ---

    void addNotification(const std::string& text,
                         NotificationCategory category,
                         std::vector<std::string> notificationIcons = {});

    void addNotification(const std::string& text,
                         map::HexCoord location,
                         NotificationCategory category,
                         std::vector<std::string> notificationIcons = {});

    void addNotification(const std::string& text,
                         std::shared_ptr<NotificationAction> action,
                         NotificationCategory category,
                         std::vector<std::string> notificationIcons = {});

    void addNotification(const std::string& text,
                         const NotificationAction& action,
                         NotificationCategory category,
                         std::vector<std::string> notificationIcons = {});

    void addNotification(const std::string& text,
                         std::vector<std::shared_ptr<NotificationAction>> actions,
                         NotificationCategory category,
                         std::vector<std::string> notificationIcons = {});

    // --- Cities, destruction, capitals ---

    city::City& addCity(map::HexCoord location, map::mapunit::MapUnit* unit = nullptr);
    std::shared_ptr<city::City> addCityShared(map::HexCoord location,
                                              map::mapunit::MapUnit* unit = nullptr);

    void destroy(std::optional<map::HexCoord> notificationLocation = std::nullopt);
    void revealMapWhenDefeated();

    Proximity updateProximity(Civilization& otherCiv,
                              std::optional<Proximity> preCalculated = std::nullopt);

    void moveCapitalTo(city::City* city, city::City* oldCapital);
    void moveCapitalToNextLargest(city::City* oldCapital);

    // --- Ally civ (city-states) ---

    Civilization* getAllyCiv() const;
    void setAllyCiv(Civilization* value);
    const std::optional<std::string>& getAllyCivName() const noexcept { return allyCivName_; }
    void setAllyCivName(std::optional<std::string> value) {
        allyCivName_ = std::move(value);
        allyCivCache_ = nullptr;
    }

    bool shouldHideCivCount() const;
    CivilizationInfoPreview asPreview() const;

    std::optional<std::string> getLastSeenImprovement(map::HexCoord position) const;
    void setLastSeenImprovement(map::HexCoord position,
                                const std::optional<std::string>& improvement);

    // --- Serialization ---

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static Civilization fromJson(const nlohmann::json& j);
    static std::shared_ptr<Civilization> fromJsonShared(const nlohmann::json& j);

    // --- RuntimeHooks ---

    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void rebindInternalPointers() noexcept;
    int calculateMilitaryMight() const;
    std::vector<map::HexCoord> getCivTerritory() const;

    const models::ruleset::nation::Nation* nationPtr_ = nullptr;
    std::optional<models::ruleset::nation::Nation> ownedNation_ = std::nullopt;

    std::optional<std::string> allyCivName_ = std::nullopt;
    mutable Civilization* allyCivCache_ = nullptr;
    mutable const models::ruleset::nation::CityStateType* cityStateTypeCache_ = nullptr;
    mutable int cachedMilitaryMight_ = -1;

    mutable std::shared_ptr<void> workerAutomationCache_;
    mutable int workerAutomationCachedTurn_ = -1;
};

void to_json(nlohmann::json& j, const Civilization::NotificationsLog& log);
void from_json(const nlohmann::json& j, Civilization::NotificationsLog& log);
void to_json(nlohmann::json& j, const Civilization::HistoricalAttackMemory& mem);
void from_json(const nlohmann::json& j, Civilization::HistoricalAttackMemory& mem);
void to_json(nlohmann::json& j, const Civilization& civ);
void from_json(const nlohmann::json& j, Civilization& civ);

/**
 * Reduced variant of Civilization used for load previews.
 *
 * Mirrors `com.unciv.logic.civilization.CivilizationInfoPreview` 1:1.
 */
class CivilizationInfoPreview {
public:
    static constexpr bool isPartOfGameInfoSerialization = true;

    std::string civName;
    std::string civID;
    PlayerType playerType = PlayerType::AI;
    std::string playerId;
    int playerMinutesBeforeForceResign = 60 * 24 * 3;
    int totalTurnTimeSeconds = 0;
    int turnsPlayedAsHuman = 0;
    std::optional<bool> isAlive = std::nullopt;

    CivilizationInfoPreview() = default;
    explicit CivilizationInfoPreview(const Civilization& civilization);

    bool isPlayerCivilization() const noexcept { return playerType == PlayerType::Human; }

    CivilizationInfoPreview clone() const { return *this; }

    bool operator==(const CivilizationInfoPreview& other) const = default;
    bool operator!=(const CivilizationInfoPreview& other) const = default;

    nlohmann::json toJson() const;
    static CivilizationInfoPreview fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const CivilizationInfoPreview& preview);
void from_json(const nlohmann::json& j, CivilizationInfoPreview& preview);

} // namespace unciv::logic::civilization
