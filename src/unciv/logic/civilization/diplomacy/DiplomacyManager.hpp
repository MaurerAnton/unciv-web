#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/CityStatePersonality.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/utils/EnumLookup.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::diplomacy {

// Forward declarations within unciv::logic::civilization::diplomacy to keep headers acyclic.
enum class Demand;
enum class WarType;
class DeclareWarReason;
class DiplomacyFunctions;
class CityStateFunctions;
class DiplomacyTurnManager;
class DeclareWar;

/**
 * Qualitative diplomatic standing between two civilizations (or a city-state and a major civ).
 *
 * Underlying type intentionally remains default `int` to match forward declarations in
 * `TradeEvaluation.hpp`, `RouteNode.hpp`, and `PathingMap.hpp`.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.RelationshipLevel` 1:1.
 */
enum class RelationshipLevel {
    // DiplomaticStatus.War is tested separately for the Diplomacy Screen. Colored RED.
    // DiplomaticStatus.DefensivePact - similar. Colored PURPLE.
    Unforgivable,
    Enemy,
    Afraid,
    Competitor,
    Neutral,
    Favorable,
    Friend,
    Ally
};

inline constexpr std::size_t RELATIONSHIP_LEVEL_COUNT = 8;

/**
 * Companion utilities, color mapping, ordinal arithmetic, and JSON serialization
 * for [RelationshipLevel].
 */
class RelationshipLevelUtil {
public:
    static const std::array<RelationshipLevel, RELATIONSHIP_LEVEL_COUNT>& entries();
    static const std::array<RelationshipLevel, RELATIONSHIP_LEVEL_COUNT>& values();

    static const std::string& name(RelationshipLevel level);
    static const gdx::Color& color(RelationshipLevel level);
    static int ordinal(RelationshipLevel level);

    /** Mirrors Kotlin `operator fun plus(delta: Int): RelationshipLevel`. */
    static RelationshipLevel plus(RelationshipLevel level, int delta) noexcept;

    static RelationshipLevel valueOf(std::string_view levelName);
    static std::optional<RelationshipLevel> safeValueOf(std::string_view levelName);
    static bool isValid(std::string_view levelName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(RelationshipLevel level);
    static RelationshipLevel fromJson(const nlohmann::json& j);
};

RelationshipLevel operator+(RelationshipLevel level, int delta) noexcept;
const std::string& relationshipLevelName(RelationshipLevel level);
const gdx::Color& relationshipLevelColor(RelationshipLevel level);
int relationshipLevelOrdinal(RelationshipLevel level);
RelationshipLevel relationshipLevelValueOf(std::string_view levelName);
std::optional<RelationshipLevel> relationshipLevelSafeValueOf(std::string_view levelName);
std::ostream& operator<<(std::ostream& os, RelationshipLevel level);
void to_json(nlohmann::json& j, RelationshipLevel level);
void from_json(const nlohmann::json& j, RelationshipLevel& level);

/**
 * Timed state flags persisted on a [DiplomacyManager] in `flagsCountdown`.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.DiplomacyFlags` 1:1 in exact declaration order.
 */
enum class DiplomacyFlags {
    DeclinedLuxExchange,
    DeclinedPeace,
    DeclinedResearchAgreement,
    DeclinedEmbassy,
    DeclinedOpenBorders,
    DeclaredWar,
    DeclarationOfFriendship,
    DeclinedDeclarationOfFriendship,
    DefensivePact,
    DeclinedDefensivePact,
    DeclinedJoinWarOffer,
    ResearchAgreement,
    BorderConflict,
    TilesStolen,

    SettledCitiesNearUs,
    AgreedToNotSettleNearUs,
    IgnoreThemSettlingNearUs,

    SpreadReligionInOurCities,
    AgreedToNotSpreadReligion,
    IgnoreThemSpreadingReligion,

    DiscoveredSpiesInOurCities,
    AgreedToNotSendSpies,
    IgnoreThemSendingSpies,

    AgreedToNotAttackUs,
    MilitaryPresenceNearBorderOrAttackedUsDespitePromise,
    IgnoreMilitaryPresenceNearBorder,

    ProvideMilitaryUnit,
    MarriageCooldown,
    NotifiedAfraid,
    RecentlyPledgedProtection,
    RecentlyWithdrewProtection,
    AngerFreeIntrusion,

    RememberDestroyedProtectedMinor,
    RememberAttackedProtectedMinor,
    RememberBulliedProtectedMinor,
    RememberSidedWithProtectedMinor,

    Denunciation,
    WaryOf,
    Bullied,
    RecentlyAttacked,
    ResourceTradesCutShort
};

inline constexpr std::size_t DIPLOMACY_FLAGS_COUNT = 41;

/** Companion utilities, lookup helpers, and JSON serialization for [DiplomacyFlags]. */
class DiplomacyFlagsUtil {
public:
    static const std::array<DiplomacyFlags, DIPLOMACY_FLAGS_COUNT>& entries();
    static const std::array<DiplomacyFlags, DIPLOMACY_FLAGS_COUNT>& values();

    static const std::string& name(DiplomacyFlags flag);
    static int ordinal(DiplomacyFlags flag);

    static DiplomacyFlags valueOf(std::string_view flagName);
    static std::optional<DiplomacyFlags> safeValueOf(std::string_view flagName);
    static bool isValid(std::string_view flagName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(DiplomacyFlags flag);
    static DiplomacyFlags fromJson(const nlohmann::json& j);
};

const std::string& diplomacyFlagsName(DiplomacyFlags flag);
int diplomacyFlagsOrdinal(DiplomacyFlags flag);
DiplomacyFlags diplomacyFlagsValueOf(std::string_view flagName);
std::optional<DiplomacyFlags> diplomacyFlagsSafeValueOf(std::string_view flagName);
std::ostream& operator<<(std::ostream& os, DiplomacyFlags flag);
void to_json(nlohmann::json& j, DiplomacyFlags flag);
void from_json(const nlohmann::json& j, DiplomacyFlags& flag);

/**
 * Opinion modifier keys tracked on a [DiplomacyManager] in `diplomaticModifiers`.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.DiplomaticModifiers` 1:1 in exact declaration order.
 */
enum class DiplomaticModifiers {
    // Negative
    DeclaredWarOnUs,
    WarMongerer,
    CapturedOurCities,
    DeclaredFriendshipWithOurEnemies,
    BetrayedDeclarationOfFriendship,
    SignedDefensivePactWithOurEnemies,
    BetrayedDefensivePact,
    Denunciation,
    DenouncedOurAllies,
    RefusedToNotSettleCitiesNearUs,
    RefusedToNotSpreadReligionToUs,
    RefusedToNotSendingSpiesToUs,
    RefusedToPromiseNotToAttackUs,
    BetrayedPromiseToNotSettleCitiesNearUs,
    BetrayedPromiseToNotSpreadReligionToUs,
    BetrayedPromiseToNotSendingSpiesToUs,
    BetrayedPromiseToNotAttackUs,
    BetrayedPromiseToNotAttackOtherCiv,

    UnacceptableDemands,
    UsedNuclearWeapons,
    StealingTerritory,
    DestroyedProtectedMinor,
    AttackedProtectedMinor,
    AttackedAlliedMinor,
    BulliedProtectedMinor,
    SidedWithProtectedMinor,
    SpiedOnUs,
    StoleOurAlly,

    // Positive
    EstablishedEmbassy,
    ReceivedEmbassy,
    SharedEmbassies,
    YearsOfPeace,
    SharedEnemy,
    LiberatedCity,
    DeclarationOfFriendship,
    DeclaredFriendshipWithOurAllies,
    DefensivePact,
    SignedDefensivePactWithOurAllies,
    DenouncedOurEnemies,
    OpenBorders,
    FulfilledPromiseToNotSettleCitiesNearUs,
    FulfilledPromiseToNotSpreadReligion,
    FulfilledPromiseToNotSpy,
    FulfilledPromiseToNotAttackUs,
    GaveUsUnits,
    GaveUsGifts,
    ReturnedCapturedUnits,
    BelieveSameReligion
};

inline constexpr std::size_t DIPLOMATIC_MODIFIERS_COUNT = 48;

/**
 * Companion utilities, [utils::EnumLookup] bridge, text metadata, and JSON serialization
 * for [DiplomaticModifiers].
 */
class DiplomaticModifiersUtil {
public:
    static const std::array<DiplomaticModifiers, DIPLOMATIC_MODIFIERS_COUNT>& entries();
    static const std::array<DiplomaticModifiers, DIPLOMATIC_MODIFIERS_COUNT>& values();

    static const utils::EnumLookup<DiplomaticModifiers>& lookup();

    static const std::string& name(DiplomaticModifiers modifier);
    static const std::string& text(DiplomaticModifiers modifier);
    static int ordinal(DiplomaticModifiers modifier);

    static DiplomaticModifiers valueOf(std::string_view modifierName);
    static std::optional<DiplomaticModifiers> safeValueOf(std::string_view modifierName);
    static bool isValid(std::string_view modifierName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(DiplomaticModifiers modifier);
    static DiplomaticModifiers fromJson(const nlohmann::json& j);
};

const std::string& diplomaticModifiersName(DiplomaticModifiers modifier);
const std::string& diplomaticModifiersText(DiplomaticModifiers modifier);
int diplomaticModifiersOrdinal(DiplomaticModifiers modifier);
DiplomaticModifiers diplomaticModifiersValueOf(std::string_view modifierName);
std::optional<DiplomaticModifiers> diplomaticModifiersSafeValueOf(std::string_view modifierName);
std::ostream& operator<<(std::ostream& os, DiplomaticModifiers modifier);
void to_json(nlohmann::json& j, DiplomaticModifiers modifier);
void from_json(const nlohmann::json& j, DiplomaticModifiers& modifier);

/**
 * Proximity bucket mirroring `com.unciv.logic.civilization.Proximity` ordinals without
 * colliding with the future definition in `Civilization.hpp`.
 */
enum class DiplomacyProximity : int {
    None = 0,
    Neighbors = 1,
    Close = 2,
    Far = 3,
    Distant = 4
};

/**
 * Bilateral diplomatic relationship record from [civInfo] toward [otherCivName].
 * Stores active trades, diplomatic status, timed flags, opinion modifiers, city-state
 * influence (stored on the city-state -> major civ manager), Research Agreement science
 * accumulation, and exponential moving average (EMA) smoothed opinion for denunciation logic.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.DiplomacyManager : IsPartOfGameInfoSerialization` 1:1.
 */
class DiplomacyManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** The value city-state influence cannot go below. */
    static constexpr float MINIMUM_INFLUENCE = -60.0f;

    /**
     * Smoothing period used in denounce automation, before adjusting for game speed.
     * Higher values make denunciations more likely.
     */
    static constexpr float EMA_PERIOD = 30.0f;

    /**
     * In old savefiles, if we have already met a civ, but the smoothed opinion value has
     * not been set, apply a very low initial value to prevent sudden mass denunciations.
     */
    static constexpr float OLD_SAVEFILE_INITIAL_SMOOTHED_OPINION = -250.0f;

    /** How upset should the AI be when they are denounced for the first time? */
    static constexpr float INITIAL_OPINION_CHANGE_WHEN_DENOUNCED = -35.0f;

    /**
     * Central runtime callbacks decoupling `DiplomacyManager`, `Demand`, `DeclareWar`,
     * `DiplomacyFunctions`, `DiplomacyTurnManager`, and `CityStateFunctions` from
     * incomplete higher-layer definitions (`Civilization`, `GameInfo`, `QuestManager`,
     * `CityCombatant`, `NextTurnAutomation`, `Timers`, `UncivGame`).
     *
     * Overlapping callbacks automatically fall back to lower-layer registries
     * (`City::RuntimeHooks`, `PopupAlert::RuntimeHooks`, `Tile::RuntimeHooks`,
     * `MapUnit::RuntimeHooks`, `TradeLogic::RuntimeHooks`, `TradeEvaluation::RuntimeHooks`,
     * `ReligionManager::RuntimeHooks`, `TechManager::RuntimeHooks`, `UnitManager::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, `GameContext::RuntimeHooks`) when unset here.
     */
    struct RuntimeHooks {
        // --- Profiling & Global Settings ---
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;
        std::function<void(const std::string& tutorialTask)> addCompletedTutorialTask;

        // --- GameInfo queries ---
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;
        std::function<const models::ruleset::Speed*(const GameInfo&)> getGameInfoSpeed;
        std::function<const models::ruleset::nation::Difficulty*(const GameInfo&)>
            getGameInfoDifficulty;
        std::function<const models::metadata::GameParameters*(const GameInfo&)>
            getGameInfoParameters;
        std::function<map::TileMap*(const GameInfo&)> getGameInfoTileMap;
        std::function<int(const GameInfo&)> getGameInfoTurns;
        std::function<bool(const GameInfo&)> isGameInfoEspionageEnabled;
        std::function<bool(const GameInfo&)> isGameInfoReligionEnabled;
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoCivilizations;
        std::function<Civilization*(GameInfo&, const std::string& civId)> getGameInfoCivilization;
        std::function<std::vector<Civilization*>(
            const GameInfo&,
            bool includeCityStates,
            bool includeDefeated,
            const std::function<bool(const Civilization&)>& filter)>
            getGameInfoCivsSorted;
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoAliveMajorCivs;
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoAliveCityStates;
        std::function<std::vector<city::City*>(const GameInfo&)> getGameInfoCities;

        // --- Civilization read queries ---
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;
        std::function<std::string(const Civilization&)> getCivId;
        std::function<std::string(const Civilization&)> getCivName;
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;
        std::function<const models::ruleset::nation::Nation*(const Civilization&)> getCivNation;
        std::function<const models::ruleset::nation::Personality*(const Civilization&)>
            getCivPersonality;
        std::function<const models::ruleset::tech::Era*(const Civilization&)> getCivEra;
        std::function<PlayerType(const Civilization&)> getCivPlayerType;
        std::function<bool(const Civilization&)> isCivHuman;
        std::function<bool(const Civilization&)> isCivAIOrAutoPlaying;
        std::function<bool(const Civilization&)> isCivCurrentPlayer;
        std::function<bool(const Civilization&)> isCivMajor;
        std::function<bool(const Civilization&)> isCivCityState;
        std::function<bool(const Civilization&)> isCivBarbarian;
        std::function<bool(const Civilization&)> isCivSpectator;
        std::function<bool(const Civilization&)> isCivAlive;
        std::function<bool(const Civilization&)> isCivDefeated;
        std::function<bool(const Civilization&, const Civilization&)> isCivAtWarWith;
        std::function<bool(const Civilization&, const Civilization&)> civKnowsCiv;
        std::function<std::vector<Civilization*>(const Civilization&)> getCivKnownCivs;
        std::function<std::vector<Civilization*>(const Civilization&)>
            getCivKnownCivsWithSpectators;
        std::function<int(const Civilization&)> getCivGold;
        std::function<float(const Civilization&)> getCivScienceForNextTurn;
        std::function<models::ruleset::tile::ResourceSupplyList(const Civilization&)>
            getCivResourceSupply;
        std::function<int(const Civilization&, const std::string& resourceName)>
            getCivResourceAmount;
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;
        std::function<city::City*(const Civilization&)> getCivCapital;
        std::function<managers::UnitManager*(Civilization&)> getCivUnitManager;
        std::function<std::vector<map::mapunit::MapUnit*>(const Civilization&)> getCivUnits;
        std::function<managers::TechManager*(Civilization&)> getCivTechManager;
        std::function<const managers::TechManager*(const Civilization&)> getCivTechManagerConst;
        std::function<const managers::ReligionManager*(const Civilization&)> getCivReligionManager;
        std::function<DiplomacyFunctions*(Civilization&)> getCivDiplomacyFunctions;
        std::function<const DiplomacyFunctions*(const Civilization&)> getCivDiplomacyFunctionsConst;
        std::function<CityStateFunctions*(Civilization&)> getCivCityStateFunctions;
        std::function<const CityStateFunctions*(const Civilization&)> getCivCityStateFunctionsConst;
        std::function<std::vector<DiplomacyManager*>(const Civilization&)> getCivDiplomacyValues;
        std::function<DiplomacyManager*(const Civilization& civ, const Civilization& otherCiv)>
            getCivDiplomacyManager;
        std::function<DiplomacyManager*(Civilization& civ, Civilization& otherCiv)>
            getCivDiplomacyManagerOrMeet;
        std::function<DiplomacyManager*(
            Civilization& civ, const std::string& otherCivId, DiplomacyManager manager)>
            putCivDiplomacyManager;
        std::function<CityStatePersonality(const Civilization&)> getCivCityStatePersonality;
        std::function<void(Civilization&, CityStatePersonality)> setCivCityStatePersonality;
        std::function<void(Civilization&, const std::optional<std::string>&)>
            setCivCityStateResource;
        std::function<std::optional<std::string>(const Civilization&)> getCivCityStateUniqueUnit;
        std::function<void(Civilization&, const std::optional<std::string>&)>
            setCivCityStateUniqueUnit;
        std::function<const models::ruleset::nation::CityStateType*(const Civilization&)>
            getCivCityStateType;
        std::function<Civilization*(const Civilization&)> getCivAllyCiv;
        std::function<void(Civilization&, Civilization*)> setCivAllyCiv;
        std::function<bool(const Civilization&)> isCivMinorCivAggressor;
        std::function<bool(const Civilization&)> isCivMinorCivWarmonger;
        std::function<void(Civilization&, int delta)> incrementCivNumMinorCivsAttacked;
        std::function<std::optional<int>(const Civilization&)> getCivRecentBullyingCountdown;
        std::function<int(const Civilization&, RankingType)> getCivStatForRanking;
        std::function<DiplomacyProximity(const Civilization&, const Civilization&)>
            getCivProximity;
        std::function<std::vector<const models::ruleset::unique::UniqueMap*>(const Civilization&)>
            getCivCityStateBonusUniqueMaps;
        std::function<bool(const Civilization&,
                           std::string_view filter,
                           const models::ruleset::unique::GameContext& state,
                           bool multiFilter)>
            civMatchesFilter;
        std::function<bool(const Civilization&, models::ruleset::unique::UniqueType)> civHasUnique;
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&)>
            getCivMatchingUniques;
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<bool(const models::ruleset::unique::Unique&)>&)>
            getCivTriggeredUniques;
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
            bool ignoreCities,
            const std::function<void(const models::ruleset::unique::Unique&)>& op)>
            forEachCivTriggeredUnique;

        // --- Civilization mutations & side effects ---
        std::function<void(Civilization&, const PopupAlert&)> addCivPopupAlert;
        std::function<bool(const Civilization&, AlertType, std::string_view value)>
            hasCivPopupAlert;
        std::function<void(
            Civilization&,
            const std::string& text,
            const std::vector<std::shared_ptr<NotificationAction>>& actions,
            NotificationCategory category,
            const std::vector<std::string>& icons)>
            addCivNotification;
        std::function<void(Civilization&, std::string_view requestingCivId)>
            removeCivTradeRequestsFrom;
        std::function<void(Civilization&, int amount)> addCivGold;
        std::function<void(Civilization&, models::stats::Stat, int amount)> addCivStat;
        std::function<void(Civilization&, const std::string& flagName, int count)> addCivFlag;
        std::function<void(Civilization&)> updateCivResources;
        std::function<void(Civilization&)> updateCivViewableTiles;
        std::function<void(Civilization&)> updateCivStatsForNextTurn;
        std::function<void(Civilization&, const std::optional<map::HexCoord>& notificationLocation)>
            destroyCiv;

        // --- QuestManager callbacks ---
        std::function<void(Civilization& cityState, Civilization& otherCiv)> questManagerJustMet;
        std::function<float(const Civilization& cityState, const Civilization& donorCiv)>
            questManagerGetInvestmentMultiplier;
        std::function<void(Civilization& cityState, Civilization& donorCiv)>
            questManagerReceivedGoldGift;
        std::function<void(Civilization& observerCityState,
                           Civilization& bulliedCityState,
                           Civilization& bully)>
            questManagerCityStateBullied;
        std::function<void(Civilization& cityState, Civilization& attacker)>
            questManagerWasAttackedBy;
        std::function<bool(const Civilization& cityState, const std::string& targetCivId)>
            questManagerWantsDead;
        std::function<void(Civilization& observerCityState,
                           Civilization& conqueredCityState,
                           Civilization& attacker)>
            questManagerCityStateConquered;

        // --- CityCombatant & NextTurnAutomation hooks ---
        /** Optional override mirroring `CityCombatant(city).getDefendingStrength()`. */
        std::function<int(const city::City& city)> getCityDefendingStrength;
        /** Optional override mirroring `NextTurnAutomation.getForeignCityNearCapital(capital, foreignCiv)?.city`. */
        std::function<city::City*(const city::City* capital, const Civilization& foreignCiv)>
            getForeignCityNearCapital;
    };

    // --- Transient fields ---

    /** Transient back-pointer to the owning [Civilization] (`@Transient lateinit var civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    /**
     * Can `civInfo` enter `otherCiv`'s tiles?
     * Cached as transient since this is checked frequently during unit movement.
     */
    bool hasOpenBorders = false;

    // --- Serialized fields ---

    std::string otherCivName;
    std::vector<trade::Trade> trades;
    DiplomaticStatus diplomaticStatus = DiplomaticStatus::War;

    /**
     * Contains various flags (declared war, promised to not settle, declined luxury trade)
     * and the number of turns in which they will expire, keyed by [DiplomacyFlags] name.
     */
    gdx::OrderedMap<std::string, int> flagsCountdown;

    /**
     * For AI. Positive is good relations, negative is bad.
     * Baseline is 1 point for each turn of peace, keyed by [DiplomaticModifiers] name.
     */
    gdx::OrderedMap<std::string, float> diplomaticModifiers;

    /** Total of each turn Science during Research Agreement. */
    int totalOfScienceDuringRA = 0;

    // --- Constructors & rule of 5 ---

    DiplomacyManager() = default;

    /** Called when we meet a new civ by ID (`constructor(civilization: Civilization, otherCivName: String)`). */
    DiplomacyManager(Civilization& civilization, std::string otherCivNameVal);

    /** Called when we meet a new civ directly (`constructor(civilization: Civilization, otherCiv: Civilization)`). */
    DiplomacyManager(Civilization& civilization, Civilization& otherCivRef);

    DiplomacyManager(const DiplomacyManager&) = default;
    DiplomacyManager& operator=(const DiplomacyManager&) = default;
    DiplomacyManager(DiplomacyManager&&) noexcept = default;
    DiplomacyManager& operator=(DiplomacyManager&&) noexcept = default;
    ~DiplomacyManager() = default;

    // --- Cached / derived property accessors ---

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /** Lazily resolves `otherCiv` via `civInfo.gameInfo.getCivilization(otherCivName)`. */
    Civilization& otherCiv() const;
    Civilization& getOtherCiv() const { return otherCiv(); }
    Civilization* getOtherCivOrNull() const;

    /** Lazily creates and caches `GameContext(civInfo, otherCiv)`. */
    const models::ruleset::unique::GameContext& state() const;
    const models::ruleset::unique::GameContext& getState() const { return state(); }

    /** Clears transient cached `otherCiv` and `state` references (e.g. after rebinding). */
    void invalidateTransientCaches() const noexcept;

    /** Returns raw persisted influence (bypassing the at-war override). Mirrors `internal var influence`. */
    float rawInfluence() const noexcept { return influence_; }

    /** The smoothed opinion perpetually converges with the actual opinion, updated each turn. */
    float smoothedOpinionOfOtherCiv() const noexcept { return smoothedOpinionOfOtherCiv_; }
    float getSmoothedOpinionOfOtherCiv() const noexcept { return smoothedOpinionOfOtherCiv_; }

    /** Updates EMA smoothed opinion from previous turn's cached value (`internal fun saveSmoothedOpinionOfOtherCiv`). */
    void saveSmoothedOpinionOfOtherCiv();

    /** How much has our opinion of the other civ changed recently? */
    float smoothedOpinionDelta() const;

    /** Deep-clones serialized fields (without transients). Mirrors `fun clone(): DiplomacyManager`. */
    DiplomacyManager clone() const;

    // --- Pure / readonly functions ---

    DiplomacyManager& otherCivDiplomacy() const;

    int turnsToPeaceTreaty() const;

    /**
     * Reflects how we perceive the other civ, and affects willingness to trade, declare war, etc.
     * The other civ can view this number in the diplomacy screen.
     */
    float opinionOfOtherCiv() const;

    bool isRelationshipLevelEQ(RelationshipLevel level) const;
    bool isRelationshipLevelLT(RelationshipLevel level) const;
    bool isRelationshipLevelGT(RelationshipLevel level) const;
    bool isRelationshipLevelLE(RelationshipLevel level) const;
    bool isRelationshipLevelGE(RelationshipLevel level) const;

    /**
     * Careful: cheap unless this is a City-State and influence is in `[0, 30)`,
     * where the distinction Neutral/Afraid requires tribute willingness calculation.
     */
    RelationshipLevel relationshipLevel() const;

    /** Same as [relationshipLevel] but omits the Neutral/Afraid distinction, which is much cheaper. */
    RelationshipLevel relationshipIgnoreAfraid() const;

    /** Returns the number of turns to degrade from Ally or from Friend. */
    int getTurnsToRelationshipChange() const;

    void addInfluence(float amount);

    /**
     * Reduces the influence toward zero, or if they have negative influence does nothing.
     * @param amount A positive value to subtract from the influence.
     */
    void reduceInfluence(float amount);

    /**
     * Runs [action] and refreshes `otherCiv.cache.updateCivResources()` if city-state Friend
     * status changed without changing the ally (which already updates caches).
     */
    void withCityStateBonusCacheUpdate(const std::function<void(DiplomacyManager&)>& action);

    void setInfluence(float amount);

    void setInfluenceWithoutSideEffects(float amount) noexcept { influence_ = amount; }

    float getInfluence() const;

    /**
     * To be run from City-State `DiplomacyManager`, which holds the influence.
     * Resting point for every major civ can be different.
     */
    float getCityStateInfluenceRestingPoint() const;

    float getCityStateInfluenceDegrade() const;

    bool canDeclareWar() const;

    void declareWar();
    void declareWar(const DeclareWarReason& declareWarReason);

    void declareWarForCityState(Civilization& cityState, WarType warType);

    /** Used for nuke (`@Readonly fun canAttack() = turnsToPeaceTreaty() == 0`). */
    bool canAttack() const { return turnsToPeaceTreaty() == 0; }

    int goldPerTurn() const;

    models::ruleset::tile::ResourceSupplyList resourcesFromTrade() const;

    /** Returns the civilizations that know about both sides (`civInfo` and `otherCiv`). */
    gdx::OrderedSet<Civilization*> getCommonKnownCivs() const;

    gdx::OrderedSet<Civilization*> getCommonKnownCivsWithSpectators() const;

    /**
     * Returns true when `civInfo`'s territory is considered allied for `otherCiv`.
     * This includes friendly and allied city-states and open border treaties.
     */
    bool isConsideredFriendlyTerritory() const;

    // --- State-changing functions ---

    /** For performance reasons we cache open borders instead of scanning trades per tile move. */
    void updateHasOpenBorders();

    /** Adds a symmetric Peace Treaty trade offer to both sides so neither can immediately re-declare war. */
    void addPeaceTreaty();

    void makePeace();

    bool hasFlag(DiplomacyFlags flag) const;
    void setFlag(DiplomacyFlags flag, int amount, bool adjustWithGameSpeed = false);

    /** `0` indicates 'flag does not exist'. */
    int getFlag(DiplomacyFlags flag) const;
    void removeFlag(DiplomacyFlags flag);

    void addModifier(DiplomaticModifiers modifier,
                     float amount,
                     std::optional<float> limit = std::nullopt);
    void setModifier(DiplomaticModifiers modifier, float amount);

    /**
     * Allows repeatedly adding to a modifier without worrying that it will reach ridiculous levels.
     * Add 20 to 0 -> 20 (+20), add 20 to 20 -> 30 (+10), add 20 to 60 -> 65 (+5).
     * Works for both positive and negative values.
     */
    void addDiminishingModifier(DiplomaticModifiers modifier, float amount);

    float getModifier(DiplomaticModifiers modifier) const;
    void removeModifier(DiplomaticModifiers modifier);
    bool hasModifier(DiplomaticModifiers modifier) const;

    void replaceModifier(DiplomaticModifiers oldModifier,
                         DiplomaticModifiers newModifier,
                         float amount);

    void signDeclarationOfFriendship();
    void setFriendshipBasedModifier();

    void signDefensivePact(int duration);
    void setDefensivePactBasedModifier();

    void setReligionBasedModifier();

    void denounce();

    void agreeToDemand(Demand demand);
    void refuseDemand(Demand demand);

    void sideWithCityState();

    void becomeWary();

    /**
     * Resolves the otherCiv giving gifts to this civ with negative gold values.
     * Prioritises reducing gifts given to the other civ before increasing our gift value.
     * Does not take the gold from either civ's stockpile.
     */
    void giftGold(int gold, bool isPureGift);

    /**
     * Adds a gift from the other civilization of value [gold] that deteriorates over time.
     * Preserves upstream method spelling `recieveGoldGifts`.
     */
    void recieveGoldGifts(int gold);

    /** Returns the total value of the gold gifts the other civilization has given us. */
    int getGoldGifts() const;

    // --- Equality & JSON serialization ---

    bool equals(const DiplomacyManager& other) const;
    bool operator==(const DiplomacyManager& other) const { return equals(other); }
    bool operator!=(const DiplomacyManager& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static DiplomacyManager fromJson(const nlohmann::json& j);

    // --- Runtime hook management ---

    /**
     * Registers diplomacy-backed callbacks into lower-layer hook registries
     * (`PopupAlert::RuntimeHooks`) while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    friend class DiplomacyTurnManager;
    friend class DeclareWar;
    friend class CityStateFunctions;

    float smoothedOpinionEmaPeriod() const;
    bool compareRelationshipLevel(RelationshipLevel level, int comparesAs) const;
    bool believesSameReligion() const;
    void makePeaceOneSide();
    void activateDenounceEffects();
    void queueOtherCivPopupIfUnique(const PopupAlert& popup);

    mutable Civilization* otherCivCache_ = nullptr;
    mutable std::optional<models::ruleset::unique::GameContext> contextCache_;

    float influence_ = 0.0f;
    float smoothedOpinionOfOtherCiv_ = OLD_SAVEFILE_INITIAL_SMOOTHED_OPINION;
    float cachedSmoothedOpinionOfOtherCiv_ = OLD_SAVEFILE_INITIAL_SMOOTHED_OPINION;
};

// nlohmann::json ADL serialization hooks for DiplomacyManager.
void to_json(nlohmann::json& j, const DiplomacyManager& manager);
void from_json(const nlohmann::json& j, DiplomacyManager& manager);

} // namespace unciv::logic::civilization::diplomacy
