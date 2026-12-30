#include "unciv/logic/civilization/Civilization.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

#include "gdx/Math.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/MultiFilter.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/city/managers/CityFounder.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/InternationalProject.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

namespace unciv::logic::civilization {

namespace {

std::mutex& civHooksMutex() {
    static std::mutex mutex;
    return mutex;
}

Civilization::RuntimeHooks& civHooksStorage() {
    static Civilization::RuntimeHooks hooks;
    return hooks;
}

void runTimed(std::string_view spanName, const std::function<void()>& body) {
    Civilization::RuntimeHooks hooks = Civilization::getRuntimeHooks();
    if (hooks.timeThis) {
        hooks.timeThis(spanName, body);
    } else {
        body();
    }
}

gdx::Vector2 hexToVec2(map::HexCoord pos) noexcept {
    return gdx::Vector2(static_cast<float>(pos.x), static_cast<float>(pos.y));
}

int roundHalfUp(float value) noexcept {
    return static_cast<int>(std::lround(value));
}

} // namespace

// ============================================================================
// ProximityUtil
// ============================================================================

const std::array<Proximity, PROXIMITY_COUNT>& ProximityUtil::entries() {
    static const std::array<Proximity, PROXIMITY_COUNT> kEntries = {
        Proximity::None,
        Proximity::Neighbors,
        Proximity::Close,
        Proximity::Far,
        Proximity::Distant
    };
    return kEntries;
}

const std::array<Proximity, PROXIMITY_COUNT>& ProximityUtil::values() {
    return entries();
}

const std::string& ProximityUtil::name(Proximity value) {
    static const std::array<std::string, PROXIMITY_COUNT> kNames = {
        "None",
        "Neighbors",
        "Close",
        "Far",
        "Distant"
    };
    const int idx = ordinal(value);
    if (idx < 0 || idx >= static_cast<int>(PROXIMITY_COUNT)) {
        return kNames[0];
    }
    return kNames[static_cast<std::size_t>(idx)];
}

int ProximityUtil::ordinal(Proximity value) noexcept {
    return static_cast<int>(value);
}

Proximity ProximityUtil::valueOf(std::string_view valueName) {
    if (auto parsed = safeValueOf(valueName); parsed.has_value()) {
        return *parsed;
    }
    throw std::invalid_argument("Unknown Proximity: " + std::string(valueName));
}

std::optional<Proximity> ProximityUtil::safeValueOf(std::string_view valueName) {
    if (valueName == "None") return Proximity::None;
    if (valueName == "Neighbors") return Proximity::Neighbors;
    if (valueName == "Close") return Proximity::Close;
    if (valueName == "Far") return Proximity::Far;
    if (valueName == "Distant") return Proximity::Distant;
    return std::nullopt;
}

bool ProximityUtil::isValid(std::string_view valueName) {
    return safeValueOf(valueName).has_value();
}

const gdx::OrderedSet<std::string>& ProximityUtil::names() {
    static const gdx::OrderedSet<std::string> kNameSet = [] {
        gdx::OrderedSet<std::string> set;
        for (Proximity value : entries()) {
            set.insert(name(value));
        }
        return set;
    }();
    return kNameSet;
}

nlohmann::json ProximityUtil::toJson(Proximity value) {
    return nlohmann::json(name(value));
}

Proximity ProximityUtil::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return valueOf(j.get<std::string>());
    }
    if (j.is_number_integer()) {
        const int ord = j.get<int>();
        if (ord >= 0 && ord < static_cast<int>(PROXIMITY_COUNT)) {
            return entries()[static_cast<std::size_t>(ord)];
        }
    }
    return Proximity::None;
}

std::ostream& operator<<(std::ostream& os, Proximity value) {
    return os << ProximityUtil::name(value);
}

void to_json(nlohmann::json& j, Proximity value) {
    j = ProximityUtil::toJson(value);
}

void from_json(const nlohmann::json& j, Proximity& value) {
    value = ProximityUtil::fromJson(j);
}

// ============================================================================
// CivFlagsUtil
// ============================================================================

const std::array<CivFlags, CIV_FLAGS_COUNT>& CivFlagsUtil::entries() {
    static const std::array<CivFlags, CIV_FLAGS_COUNT> kEntries = {
        CivFlags::CityStateGreatPersonGift,
        CivFlags::TurnsTillCityStateElection,
        CivFlags::TurnsTillNextDiplomaticVote,
        CivFlags::ShowDiplomaticVotingResults,
        CivFlags::ShouldResetDiplomaticVotes,
        CivFlags::RecentlyBullied,
        CivFlags::TurnsTillCallForBarbHelp,
        CivFlags::RevoltSpawning
    };
    return kEntries;
}

const std::array<CivFlags, CIV_FLAGS_COUNT>& CivFlagsUtil::values() {
    return entries();
}

const std::string& CivFlagsUtil::name(CivFlags flag) {
    static const std::array<std::string, CIV_FLAGS_COUNT> kNames = {
        "CityStateGreatPersonGift",
        "TurnsTillCityStateElection",
        "TurnsTillNextDiplomaticVote",
        "ShowDiplomaticVotingResults",
        "ShouldResetDiplomaticVotes",
        "RecentlyBullied",
        "TurnsTillCallForBarbHelp",
        "RevoltSpawning"
    };
    const int idx = ordinal(flag);
    if (idx < 0 || idx >= static_cast<int>(CIV_FLAGS_COUNT)) {
        return kNames[0];
    }
    return kNames[static_cast<std::size_t>(idx)];
}

int CivFlagsUtil::ordinal(CivFlags flag) noexcept {
    return static_cast<int>(flag);
}

CivFlags CivFlagsUtil::valueOf(std::string_view flagName) {
    if (auto parsed = safeValueOf(flagName); parsed.has_value()) {
        return *parsed;
    }
    throw std::invalid_argument("Unknown CivFlags: " + std::string(flagName));
}

std::optional<CivFlags> CivFlagsUtil::safeValueOf(std::string_view flagName) {
    if (flagName == "CityStateGreatPersonGift") return CivFlags::CityStateGreatPersonGift;
    if (flagName == "TurnsTillCityStateElection") return CivFlags::TurnsTillCityStateElection;
    if (flagName == "TurnsTillNextDiplomaticVote") return CivFlags::TurnsTillNextDiplomaticVote;
    if (flagName == "ShowDiplomaticVotingResults") return CivFlags::ShowDiplomaticVotingResults;
    if (flagName == "ShouldResetDiplomaticVotes") return CivFlags::ShouldResetDiplomaticVotes;
    if (flagName == "RecentlyBullied") return CivFlags::RecentlyBullied;
    if (flagName == "TurnsTillCallForBarbHelp") return CivFlags::TurnsTillCallForBarbHelp;
    if (flagName == "RevoltSpawning") return CivFlags::RevoltSpawning;
    return std::nullopt;
}

bool CivFlagsUtil::isValid(std::string_view flagName) {
    return safeValueOf(flagName).has_value();
}

const gdx::OrderedSet<std::string>& CivFlagsUtil::names() {
    static const gdx::OrderedSet<std::string> kNameSet = [] {
        gdx::OrderedSet<std::string> set;
        for (CivFlags flag : entries()) {
            set.insert(name(flag));
        }
        return set;
    }();
    return kNameSet;
}

nlohmann::json CivFlagsUtil::toJson(CivFlags flag) {
    return nlohmann::json(name(flag));
}

CivFlags CivFlagsUtil::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return valueOf(j.get<std::string>());
    }
    if (j.is_number_integer()) {
        const int ord = j.get<int>();
        if (ord >= 0 && ord < static_cast<int>(CIV_FLAGS_COUNT)) {
            return entries()[static_cast<std::size_t>(ord)];
        }
    }
    throw std::invalid_argument("Invalid JSON for CivFlags");
}

std::ostream& operator<<(std::ostream& os, CivFlags flag) {
    return os << CivFlagsUtil::name(flag);
}

void to_json(nlohmann::json& j, CivFlags flag) {
    j = CivFlagsUtil::toJson(flag);
}

void from_json(const nlohmann::json& j, CivFlags& flag) {
    flag = CivFlagsUtil::fromJson(j);
}

// ============================================================================
// Civilization::NotificationsLog
// ============================================================================

Civilization::NotificationsLog Civilization::NotificationsLog::clone() const {
    NotificationsLog copy(turn);
    copy.notifications.reserve(notifications.size());
    for (const auto& notification : notifications) {
        copy.notifications.push_back(notification.clone());
    }
    return copy;
}

bool Civilization::NotificationsLog::operator==(const NotificationsLog& other) const {
    if (turn != other.turn || notifications.size() != other.notifications.size()) {
        return false;
    }
    for (std::size_t i = 0; i < notifications.size(); ++i) {
        if (notifications[i].toJson() != other.notifications[i].toJson()) {
            return false;
        }
    }
    return true;
}

nlohmann::json Civilization::NotificationsLog::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (turn != 0) {
        j["turn"] = turn;
    }
    if (!notifications.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& notification : notifications) {
            arr.push_back(notification.toJson());
        }
        j["notifications"] = std::move(arr);
    }
    return j;
}

Civilization::NotificationsLog Civilization::NotificationsLog::fromJson(const nlohmann::json& j) {
    NotificationsLog log;
    if (!j.is_object()) {
        return log;
    }
    if (j.contains("turn") && j["turn"].is_number_integer()) {
        log.turn = j["turn"].get<int>();
    }
    if (j.contains("notifications") && j["notifications"].is_array()) {
        log.notifications.reserve(j["notifications"].size());
        for (const auto& elem : j["notifications"]) {
            log.notifications.push_back(Notification::fromJson(elem));
        }
    }
    return log;
}

void to_json(nlohmann::json& j, const Civilization::NotificationsLog& log) {
    j = log.toJson();
}

void from_json(const nlohmann::json& j, Civilization::NotificationsLog& log) {
    log = Civilization::NotificationsLog::fromJson(j);
}

// ============================================================================
// Civilization::HistoricalAttackMemory
// ============================================================================

Civilization::HistoricalAttackMemory Civilization::HistoricalAttackMemory::clone() const {
    return HistoricalAttackMemory(attackingUnit, source, target);
}

bool Civilization::HistoricalAttackMemory::operator==(const HistoricalAttackMemory& other) const {
    return attackingUnit == other.attackingUnit && source == other.source && target == other.target;
}

nlohmann::json Civilization::HistoricalAttackMemory::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (attackingUnit.has_value()) {
        j["attackingUnit"] = *attackingUnit;
    }
    j["source"] = source.toJson();
    j["target"] = target.toJson();
    return j;
}

Civilization::HistoricalAttackMemory Civilization::HistoricalAttackMemory::fromJson(
    const nlohmann::json& j) {
    HistoricalAttackMemory mem;
    if (!j.is_object()) {
        return mem;
    }
    if (j.contains("attackingUnit") && j["attackingUnit"].is_string()) {
        mem.attackingUnit = j["attackingUnit"].get<std::string>();
    }
    if (j.contains("source")) {
        mem.source = map::HexCoord::fromJson(j["source"]);
    }
    if (j.contains("target")) {
        mem.target = map::HexCoord::fromJson(j["target"]);
    }
    return mem;
}

void to_json(nlohmann::json& j, const Civilization::HistoricalAttackMemory& mem) {
    j = mem.toJson();
}

void from_json(const nlohmann::json& j, Civilization::HistoricalAttackMemory& mem) {
    mem = Civilization::HistoricalAttackMemory::fromJson(j);
}

// ============================================================================
// Civilization constructors, copy/move, rebind, clone
// ============================================================================

Civilization::Civilization()
    : units(*this),
      diplomacyFunctions(*this),
      cityStateFunctions(*this),
      stats(*this),
      cache(*this) {}

Civilization::Civilization(std::string civNameValue)
    : Civilization() {
    civName = civNameValue;
    civID = std::move(civNameValue);
}

Civilization::Civilization(const models::ruleset::nation::Nation& nationValue)
    : Civilization() {
    setNation(nationValue);
    civName = nationValue.name;
    civID = nationValue.name;
}

Civilization::Civilization(std::string civNameValue, std::string civIdValue)
    : Civilization() {
    civName = std::move(civNameValue);
    civID = std::move(civIdValue);
}

Civilization::Civilization(const models::ruleset::nation::Nation& nationValue,
                           std::string civIdValue)
    : Civilization() {
    setNation(nationValue);
    civName = nationValue.name;
    civID = std::move(civIdValue);
}

Civilization::Civilization(const Civilization& other)
    : std::enable_shared_from_this<Civilization>(),
      gameInfo(other.gameInfo),
      isMajorCiv(other.isMajorCiv),
      isMinorCiv(other.isMinorCiv),
      isCityState(other.isCityState),
      isBarbarian(other.isBarbarian),
      isSpectator(other.isSpectator),
      state(other.state),
      units(other.units),
      diplomacyFunctions(other.diplomacyFunctions),
      viewableTiles(other.viewableTiles),
      viewableInvisibleUnitsTiles(other.viewableInvisibleUnitsTiles),
      hasActiveEnemyMovementPenalty(other.hasActiveEnemyMovementPenalty),
      enemyMovementPenaltyUniques(other.enemyMovementPenaltyUniques),
      detailedCivResources(other.detailedCivResources),
      summarizedCivResourceSupply(other.summarizedCivResourceSupply),
      civResourcesUniqueMap(other.civResourcesUniqueMap),
      cityStateFunctions(other.cityStateFunctions),
      passThroughImpassableUnlocked(other.passThroughImpassableUnlocked),
      neutralRoads(other.neutralRoads),
      stats(other.stats),
      cache(other.cache),
      hasLongCountDisplayUnique(other.hasLongCountDisplayUnique),
      playerType(other.playerType),
      playerId(other.playerId),
      playerMinutesBeforeForceResign(other.playerMinutesBeforeForceResign),
      totalTurnTimeSeconds(other.totalTurnTimeSeconds),
      turnsPlayedAsHuman(other.turnsPlayedAsHuman),
      lastTurnProcessedWithVersion(other.lastTurnProcessedWithVersion),
      gold(other.gold),
      civName(other.civName),
      civID(other.civID),
      tech(other.tech),
      policies(other.policies),
      civConstructions(other.civConstructions),
      questManager(other.questManager),
      religionManager(other.religionManager),
      goldenAges(other.goldenAges),
      greatPeople(other.greatPeople),
      espionageManager(other.espionageManager),
      victoryManager(other.victoryManager),
      ruinsManager(other.ruinsManager),
      diplomacy(other.diplomacy),
      proximity(other.proximity),
      popupAlerts(other.popupAlerts),
      naturalWonders(other.naturalWonders),
      notifications(other.notifications),
      notificationCountAtStartTurn(other.notificationCountAtStartTurn),
      notificationsLog(other.notificationsLog),
      tradeRequests(other.tradeRequests),
      flagsCountdown(other.flagsCountdown),
      resourceStockpiles(other.resourceStockpiles),
      temporaryUniques(other.temporaryUniques),
      cities(other.cities),
      citiesCreated(other.citiesCreated),
      disabledCityConstructions(other.disabledCityConstructions),
      exploredRegion(other.exploredRegion),
      lastSeenImprovement(other.lastSeenImprovement),
      hasEverOwnedOriginalCapital(other.hasEverOwnedOriginalCapital),
      passableImpassables(other.passableImpassables),
      numMinorCivsAttacked(other.numMinorCivsAttacked),
      totalCultureForContests(other.totalCultureForContests),
      totalFaithForContests(other.totalFaithForContests),
      leaderTitle(other.leaderTitle),
      attacksSinceTurnStart(other.attacksSinceTurnStart),
      hasMovedAutomatedUnits(other.hasMovedAutomatedUnits),
      statsHistory(other.statsHistory),
      cityStatePersonality(other.cityStatePersonality),
      cityStateResource(other.cityStateResource),
      cityStateUniqueUnit(other.cityStateUniqueUnit),
      nationPtr_(other.nationPtr_),
      ownedNation_(other.ownedNation_),
      allyCivName_(other.allyCivName_),
      allyCivCache_(other.allyCivCache_),
      cityStateTypeCache_(other.cityStateTypeCache_),
      cachedMilitaryMight_(other.cachedMilitaryMight_) {
    rebindInternalPointers();
}

Civilization& Civilization::operator=(const Civilization& other) {
    if (this == &other) {
        return *this;
    }
    Civilization copy(other);
    *this = std::move(copy);
    return *this;
}

Civilization::Civilization(Civilization&& other) noexcept
    : std::enable_shared_from_this<Civilization>(),
      gameInfo(other.gameInfo),
      isMajorCiv(other.isMajorCiv),
      isMinorCiv(other.isMinorCiv),
      isCityState(other.isCityState),
      isBarbarian(other.isBarbarian),
      isSpectator(other.isSpectator),
      state(std::move(other.state)),
      units(std::move(other.units)),
      diplomacyFunctions(std::move(other.diplomacyFunctions)),
      viewableTiles(std::move(other.viewableTiles)),
      viewableInvisibleUnitsTiles(std::move(other.viewableInvisibleUnitsTiles)),
      hasActiveEnemyMovementPenalty(other.hasActiveEnemyMovementPenalty),
      enemyMovementPenaltyUniques(std::move(other.enemyMovementPenaltyUniques)),
      detailedCivResources(std::move(other.detailedCivResources)),
      summarizedCivResourceSupply(std::move(other.summarizedCivResourceSupply)),
      civResourcesUniqueMap(std::move(other.civResourcesUniqueMap)),
      cityStateFunctions(std::move(other.cityStateFunctions)),
      passThroughImpassableUnlocked(other.passThroughImpassableUnlocked),
      neutralRoads(std::move(other.neutralRoads)),
      stats(std::move(other.stats)),
      cache(std::move(other.cache)),
      hasLongCountDisplayUnique(other.hasLongCountDisplayUnique),
      playerType(other.playerType),
      playerId(std::move(other.playerId)),
      playerMinutesBeforeForceResign(other.playerMinutesBeforeForceResign),
      totalTurnTimeSeconds(other.totalTurnTimeSeconds),
      turnsPlayedAsHuman(other.turnsPlayedAsHuman),
      lastTurnProcessedWithVersion(std::move(other.lastTurnProcessedWithVersion)),
      gold(other.gold),
      civName(std::move(other.civName)),
      civID(std::move(other.civID)),
      tech(std::move(other.tech)),
      policies(std::move(other.policies)),
      civConstructions(std::move(other.civConstructions)),
      questManager(std::move(other.questManager)),
      religionManager(std::move(other.religionManager)),
      goldenAges(std::move(other.goldenAges)),
      greatPeople(std::move(other.greatPeople)),
      espionageManager(std::move(other.espionageManager)),
      victoryManager(std::move(other.victoryManager)),
      ruinsManager(std::move(other.ruinsManager)),
      diplomacy(std::move(other.diplomacy)),
      proximity(std::move(other.proximity)),
      popupAlerts(std::move(other.popupAlerts)),
      naturalWonders(std::move(other.naturalWonders)),
      notifications(std::move(other.notifications)),
      notificationCountAtStartTurn(other.notificationCountAtStartTurn),
      notificationsLog(std::move(other.notificationsLog)),
      tradeRequests(std::move(other.tradeRequests)),
      flagsCountdown(std::move(other.flagsCountdown)),
      resourceStockpiles(std::move(other.resourceStockpiles)),
      temporaryUniques(std::move(other.temporaryUniques)),
      cities(std::move(other.cities)),
      citiesCreated(other.citiesCreated),
      disabledCityConstructions(std::move(other.disabledCityConstructions)),
      exploredRegion(std::move(other.exploredRegion)),
      lastSeenImprovement(std::move(other.lastSeenImprovement)),
      hasEverOwnedOriginalCapital(other.hasEverOwnedOriginalCapital),
      passableImpassables(std::move(other.passableImpassables)),
      numMinorCivsAttacked(other.numMinorCivsAttacked),
      totalCultureForContests(other.totalCultureForContests),
      totalFaithForContests(other.totalFaithForContests),
      leaderTitle(std::move(other.leaderTitle)),
      attacksSinceTurnStart(std::move(other.attacksSinceTurnStart)),
      hasMovedAutomatedUnits(other.hasMovedAutomatedUnits),
      statsHistory(std::move(other.statsHistory)),
      cityStatePersonality(other.cityStatePersonality),
      cityStateResource(std::move(other.cityStateResource)),
      cityStateUniqueUnit(std::move(other.cityStateUniqueUnit)),
      nationPtr_(other.nationPtr_),
      ownedNation_(std::move(other.ownedNation_)),
      allyCivName_(std::move(other.allyCivName_)),
      allyCivCache_(other.allyCivCache_),
      cityStateTypeCache_(other.cityStateTypeCache_),
      cachedMilitaryMight_(other.cachedMilitaryMight_),
      workerAutomationCache_(std::move(other.workerAutomationCache_)),
      workerAutomationCachedTurn_(other.workerAutomationCachedTurn_) {
    rebindInternalPointers();
}

Civilization& Civilization::operator=(Civilization&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    gameInfo = other.gameInfo;
    isMajorCiv = other.isMajorCiv;
    isMinorCiv = other.isMinorCiv;
    isCityState = other.isCityState;
    isBarbarian = other.isBarbarian;
    isSpectator = other.isSpectator;
    state = std::move(other.state);
    units = std::move(other.units);
    diplomacyFunctions = std::move(other.diplomacyFunctions);
    viewableTiles = std::move(other.viewableTiles);
    viewableInvisibleUnitsTiles = std::move(other.viewableInvisibleUnitsTiles);
    hasActiveEnemyMovementPenalty = other.hasActiveEnemyMovementPenalty;
    enemyMovementPenaltyUniques = std::move(other.enemyMovementPenaltyUniques);
    detailedCivResources = std::move(other.detailedCivResources);
    summarizedCivResourceSupply = std::move(other.summarizedCivResourceSupply);
    civResourcesUniqueMap = std::move(other.civResourcesUniqueMap);
    cityStateFunctions = std::move(other.cityStateFunctions);
    passThroughImpassableUnlocked = other.passThroughImpassableUnlocked;
    neutralRoads = std::move(other.neutralRoads);
    stats = std::move(other.stats);
    cache = std::move(other.cache);
    hasLongCountDisplayUnique = other.hasLongCountDisplayUnique;
    playerType = other.playerType;
    playerId = std::move(other.playerId);
    playerMinutesBeforeForceResign = other.playerMinutesBeforeForceResign;
    totalTurnTimeSeconds = other.totalTurnTimeSeconds;
    turnsPlayedAsHuman = other.turnsPlayedAsHuman;
    lastTurnProcessedWithVersion = std::move(other.lastTurnProcessedWithVersion);
    gold = other.gold;
    civName = std::move(other.civName);
    civID = std::move(other.civID);
    tech = std::move(other.tech);
    policies = std::move(other.policies);
    civConstructions = std::move(other.civConstructions);
    questManager = std::move(other.questManager);
    religionManager = std::move(other.religionManager);
    goldenAges = std::move(other.goldenAges);
    greatPeople = std::move(other.greatPeople);
    espionageManager = std::move(other.espionageManager);
    victoryManager = std::move(other.victoryManager);
    ruinsManager = std::move(other.ruinsManager);
    diplomacy = std::move(other.diplomacy);
    proximity = std::move(other.proximity);
    popupAlerts = std::move(other.popupAlerts);
    naturalWonders = std::move(other.naturalWonders);
    notifications = std::move(other.notifications);
    notificationCountAtStartTurn = other.notificationCountAtStartTurn;
    notificationsLog = std::move(other.notificationsLog);
    tradeRequests = std::move(other.tradeRequests);
    flagsCountdown = std::move(other.flagsCountdown);
    resourceStockpiles = std::move(other.resourceStockpiles);
    temporaryUniques = std::move(other.temporaryUniques);
    cities = std::move(other.cities);
    citiesCreated = other.citiesCreated;
    disabledCityConstructions = std::move(other.disabledCityConstructions);
    exploredRegion = std::move(other.exploredRegion);
    lastSeenImprovement = std::move(other.lastSeenImprovement);
    hasEverOwnedOriginalCapital = other.hasEverOwnedOriginalCapital;
    passableImpassables = std::move(other.passableImpassables);
    numMinorCivsAttacked = other.numMinorCivsAttacked;
    totalCultureForContests = other.totalCultureForContests;
    totalFaithForContests = other.totalFaithForContests;
    leaderTitle = std::move(other.leaderTitle);
    attacksSinceTurnStart = std::move(other.attacksSinceTurnStart);
    hasMovedAutomatedUnits = other.hasMovedAutomatedUnits;
    statsHistory = std::move(other.statsHistory);
    cityStatePersonality = other.cityStatePersonality;
    cityStateResource = std::move(other.cityStateResource);
    cityStateUniqueUnit = std::move(other.cityStateUniqueUnit);
    nationPtr_ = other.nationPtr_;
    ownedNation_ = std::move(other.ownedNation_);
    allyCivName_ = std::move(other.allyCivName_);
    allyCivCache_ = other.allyCivCache_;
    cityStateTypeCache_ = other.cityStateTypeCache_;
    cachedMilitaryMight_ = other.cachedMilitaryMight_;
    workerAutomationCache_ = std::move(other.workerAutomationCache_);
    workerAutomationCachedTurn_ = other.workerAutomationCachedTurn_;
    rebindInternalPointers();
    return *this;
}

void Civilization::rebindInternalPointers() noexcept {
    units.setCivInfo(*this);
    diplomacyFunctions.setCivInfo(*this);
    cityStateFunctions.setCivInfo(*this);
    stats.setCivInfo(*this);
    cache.setCivInfo(*this);
    if (tech.civInfo != nullptr) tech.civInfo = this;
    if (policies.civInfo != nullptr) policies.civInfo = this;
    if (civConstructions.civInfo != nullptr) civConstructions.civInfo = this;
    if (questManager.isCivInitialized()) {
        try {
            questManager.setTransients(this);
        } catch (...) {
            // Preserve noexcept contract if GameInfo/runtime hooks are unavailable during rebinding.
        }
    }
    if (religionManager.civInfo != nullptr) religionManager.civInfo = this;
    if (goldenAges.civInfo != nullptr) goldenAges.civInfo = this;
    if (greatPeople.civInfo != nullptr) greatPeople.civInfo = this;
    if (espionageManager.civInfo != nullptr) espionageManager.civInfo = this;
    if (victoryManager.civInfo != nullptr) victoryManager.civInfo = this;
    if (ruinsManager.civInfo != nullptr) ruinsManager.civInfo = this;
    for (auto& [key, dm] : diplomacy) {
        if (dm.civInfo != nullptr) dm.civInfo = this;
    }
    for (auto& cityPtr : cities) {
        if (cityPtr && cityPtr->civ != nullptr) {
            cityPtr->civ = this;
        }
    }
    if (state.civInfo != nullptr) {
        state.civInfo = this;
    }
    if (ownedNation_.has_value()) {
        nationPtr_ = &(*ownedNation_);
    }
}

Civilization Civilization::clone() const {
    Civilization toReturn;
    toReturn.gold = gold;
    toReturn.playerType = playerType;
    toReturn.playerId = playerId;
    toReturn.playerMinutesBeforeForceResign = playerMinutesBeforeForceResign;
    toReturn.totalTurnTimeSeconds = totalTurnTimeSeconds;
    toReturn.turnsPlayedAsHuman = turnsPlayedAsHuman;
    toReturn.lastTurnProcessedWithVersion = lastTurnProcessedWithVersion;
    toReturn.civName = civName;
    toReturn.civID = civID;
    toReturn.tech = tech.clone();
    toReturn.policies = policies.clone();
    toReturn.civConstructions = civConstructions.clone();
    toReturn.civConstructions.setTransients(toReturn);
    toReturn.religionManager = religionManager.clone();
    toReturn.questManager = questManager.clone();
    toReturn.goldenAges = goldenAges.clone();
    toReturn.greatPeople = greatPeople.clone();
    toReturn.ruinsManager = ruinsManager.clone();
    toReturn.espionageManager = espionageManager.clone();
    toReturn.victoryManager = victoryManager.clone();
    toReturn.allyCivName_ = allyCivName_;
    for (const auto& [key, dm] : diplomacy) {
        diplomacy::DiplomacyManager clonedDm = dm.clone();
        const std::string mapKey = clonedDm.otherCivName;
        toReturn.diplomacy.insertOrAssign(mapKey, std::move(clonedDm));
    }
    for (const auto& [key, prox] : proximity) {
        toReturn.proximity.insertOrAssign(key, prox);
    }
    toReturn.cities.reserve(cities.size());
    for (const auto& cityPtr : cities) {
        if (cityPtr) {
            toReturn.cities.push_back(cityPtr->cloneShared());
        }
    }
    toReturn.neutralRoads = neutralRoads;
    for (const auto& disabled : disabledCityConstructions) {
        toReturn.disabledCityConstructions.insert(disabled);
    }
    toReturn.exploredRegion = exploredRegion.clone();
    toReturn.lastSeenImprovement.putAll(lastSeenImprovement);
    toReturn.leaderTitle = leaderTitle;
    toReturn.notifications.reserve(notifications.size());
    for (const auto& n : notifications) {
        toReturn.notifications.push_back(n.clone());
    }
    toReturn.notificationsLog.reserve(notificationsLog.size());
    for (const auto& logEntry : notificationsLog) {
        toReturn.notificationsLog.push_back(logEntry.clone());
    }
    toReturn.notificationCountAtStartTurn = notificationCountAtStartTurn;
    toReturn.citiesCreated = citiesCreated;
    toReturn.popupAlerts = popupAlerts;
    toReturn.tradeRequests.reserve(tradeRequests.size());
    for (const auto& req : tradeRequests) {
        toReturn.tradeRequests.emplace_back(req.requestingCiv, req.trade.clone());
    }
    toReturn.naturalWonders = naturalWonders;
    toReturn.cityStatePersonality = cityStatePersonality;
    toReturn.cityStateResource = cityStateResource;
    toReturn.cityStateUniqueUnit = cityStateUniqueUnit;
    for (const auto& [flag, count] : flagsCountdown) {
        toReturn.flagsCountdown.insertOrAssign(flag, count);
    }
    toReturn.temporaryUniques.reserve(temporaryUniques.size());
    for (const auto& tempUnique : temporaryUniques) {
        toReturn.temporaryUniques.push_back(tempUnique.clone());
    }
    toReturn.hasEverOwnedOriginalCapital = hasEverOwnedOriginalCapital;
    for (const auto& impassable : passableImpassables) {
        toReturn.passableImpassables.insert(impassable);
    }
    toReturn.numMinorCivsAttacked = numMinorCivsAttacked;
    toReturn.totalCultureForContests = totalCultureForContests;
    toReturn.totalFaithForContests = totalFaithForContests;
    toReturn.attacksSinceTurnStart.reserve(attacksSinceTurnStart.size());
    for (const auto& mem : attacksSinceTurnStart) {
        toReturn.attacksSinceTurnStart.push_back(mem.clone());
    }
    toReturn.hasMovedAutomatedUnits = hasMovedAutomatedUnits;
    toReturn.statsHistory = statsHistory.clone();
    toReturn.resourceStockpiles = resourceStockpiles.clone();
    return toReturn;
}

std::shared_ptr<Civilization> Civilization::cloneShared() const {
    return std::make_shared<Civilization>(clone());
}

// ============================================================================
// WorkerAutomation, start bias, nation, modConstants
// ============================================================================

std::shared_ptr<void> Civilization::getWorkerAutomation() {
    if (gameInfo == nullptr) {
        throw std::runtime_error("Civilization::gameInfo is not initialized");
    }
    const int currentTurn = gameInfo->turns;
    RuntimeHooks hooks = getRuntimeHooks();
    const int cachedTurn =
        (workerAutomationCache_ && hooks.getWorkerAutomationCachedTurn)
            ? hooks.getWorkerAutomationCachedTurn(workerAutomationCache_)
            : workerAutomationCachedTurn_;

    if (!workerAutomationCache_ || cachedTurn != currentTurn) {
        if (hooks.createWorkerAutomation) {
            workerAutomationCache_ = hooks.createWorkerAutomation(*this, currentTurn);
        }
        workerAutomationCachedTurn_ = currentTurn;
    }
    return workerAutomationCache_;
}

models::ruleset::unique::GameContext Civilization::getGameContextForStartBias() const {
    if (gameInfo != nullptr) {
        models::ruleset::unique::GameContext::Params params;
        params.gameInfo = gameInfo;
        return models::ruleset::unique::GameContext(params);
    }
    return models::ruleset::unique::GameContext::IgnoreConditionals;
}

const models::ruleset::nation::Nation& Civilization::nation() const {
    if (nationPtr_ == nullptr) {
        throw std::runtime_error("Civilization::nation is not initialized for civ '" + civID + "'");
    }
    return *nationPtr_;
}

const models::ModConstants& Civilization::modConstants() const {
    if (gameInfo == nullptr) {
        throw std::runtime_error("Civilization::gameInfo is not initialized");
    }
    return gameInfo->ruleset.modOptions.constants;
}

std::vector<city::City*> Civilization::getCityPointers() const {
    std::vector<city::City*> result;
    result.reserve(cities.size());
    for (const auto& cityPtr : cities) {
        if (cityPtr) {
            result.push_back(cityPtr.get());
        }
    }
    return result;
}

// ============================================================================
// Pure / readonly functions
// ============================================================================

bool Civilization::hasExplored(const map::tile::Tile& tile) const {
    return tile.isExplored(*this);
}

const models::ruleset::nation::Difficulty& Civilization::getDifficulty() const {
    if (gameInfo == nullptr) {
        throw std::runtime_error("Civilization::gameInfo is not initialized");
    }
    if (isHuman()) {
        return gameInfo->getDifficulty();
    }
    const auto& aiLevel = gameInfo->getDifficulty().aiDifficultyLevel;
    if (aiLevel.has_value()) {
        if (const auto* diff = gameInfo->ruleset.difficulties.getPtr(*aiLevel)) {
            return *diff;
        }
    }
    if (const auto* chieftain = gameInfo->ruleset.difficulties.getPtr("Chieftain")) {
        return *chieftain;
    }
    if (gameInfo->ruleset.difficulties.empty()) {
        throw std::runtime_error("Ruleset contains no difficulties");
    }
    return gameInfo->ruleset.difficulties.begin()->second;
}

diplomacy::DiplomacyManager& Civilization::getDiplomacyManagerOrMeet(Civilization& civInfo) {
    if (!knows(civInfo)) {
        diplomacyFunctions.makeCivilizationsMeet(civInfo);
    }
    diplomacy::DiplomacyManager* dm = getDiplomacyManager(civInfo.civID);
    if (dm == nullptr) {
        throw std::runtime_error("Failed to obtain DiplomacyManager for civ '" + civInfo.civID + "'");
    }
    return *dm;
}

diplomacy::DiplomacyManager* Civilization::getDiplomacyManager(const Civilization& civInfo) {
    return getDiplomacyManager(civInfo.civID);
}

const diplomacy::DiplomacyManager* Civilization::getDiplomacyManager(
    const Civilization& civInfo) const {
    return getDiplomacyManager(civInfo.civID);
}

diplomacy::DiplomacyManager* Civilization::getDiplomacyManager(const std::string& civId) {
    return diplomacy.getPtr(civId);
}

const diplomacy::DiplomacyManager* Civilization::getDiplomacyManager(
    const std::string& civId) const {
    return diplomacy.getPtr(civId);
}

Proximity Civilization::getProximity(const Civilization& civInfo) const {
    return getProximity(civInfo.civID);
}

Proximity Civilization::getProximity(const std::string& civId) const {
    if (const auto* prox = proximity.getPtr(civId)) {
        return *prox;
    }
    return Proximity::None;
}

std::vector<Civilization*> Civilization::getKnownCivs() const {
    std::vector<Civilization*> result;
    result.reserve(diplomacy.size());
    for (const auto& [key, dm] : diplomacy) {
        Civilization& other = dm.otherCiv();
        if (!other.isDefeated() && !other.isSpectator) {
            result.push_back(&other);
        }
    }
    return result;
}

std::vector<Civilization*> Civilization::getKnownCivsWithSpectators() const {
    std::vector<Civilization*> result;
    result.reserve(diplomacy.size());
    for (const auto& [key, dm] : diplomacy) {
        Civilization& other = dm.otherCiv();
        if (!other.isDefeated()) {
            result.push_back(&other);
        }
    }
    return result;
}

void Civilization::forEachKnownCiv(bool withSpectators,
                                   const std::function<void(Civilization&)>& op) const {
    if (!op) {
        return;
    }
    for (const auto& [key, dm] : diplomacy) {
        Civilization& other = dm.otherCiv();
        if (!other.isDefeated() && (withSpectators || !other.isSpectator)) {
            op(other);
        }
    }
}

bool Civilization::knows(const std::string& otherCivId) const {
    return diplomacy.contains(otherCivId);
}

city::City* Civilization::getCapital(bool firstCityIfNoCapital) const {
    for (const auto& cityPtr : cities) {
        if (cityPtr && cityPtr->isCapital()) {
            return cityPtr.get();
        }
    }
    if (firstCityIfNoCapital && !cities.empty()) {
        return cities.front().get();
    }
    return nullptr;
}

bool Civilization::isAIOrAutoPlaying() const {
    if (playerType == PlayerType::AI) {
        return true;
    }
    if (gameInfo != nullptr && gameInfo->isSimulation()) {
        return true;
    }
    RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.isWorldScreenAutoPlayingForCiv) {
        return hooks.isWorldScreenAutoPlayingForCiv(*this);
    }
    return false;
}

bool Civilization::isOneCityChallenger() const {
    return playerType == PlayerType::Human && gameInfo != nullptr &&
           gameInfo->gameParameters.oneCityChallenge;
}

bool Civilization::isCurrentPlayer() const {
    return gameInfo != nullptr && gameInfo->currentPlayerCiv == this;
}

bool Civilization::hasSpectatorVision() const {
    return isSpectator ||
           (isDefeated() && isCurrentPlayer() && gameInfo != nullptr &&
            !gameInfo->gameParameters.isOnlineMultiplayer && gameInfo->turns > 0);
}

const models::ruleset::nation::CityStateType& Civilization::cityStateType() const {
    if (cityStateTypeCache_ == nullptr) {
        const auto& n = nation();
        if (!n.cityStateType.has_value()) {
            throw std::runtime_error("Nation '" + n.name + "' does not have a cityStateType");
        }
        if (gameInfo == nullptr) {
            throw std::runtime_error("Civilization::gameInfo is not initialized");
        }
        const auto* csType = gameInfo->ruleset.cityStateTypes.getPtr(*n.cityStateType);
        if (csType == nullptr) {
            throw std::runtime_error("CityStateType '" + *n.cityStateType + "' not found in ruleset");
        }
        cityStateTypeCache_ = csType;
    }
    return *cityStateTypeCache_;
}

std::vector<map::HexCoord> Civilization::getCivTerritory() const {
    std::vector<map::HexCoord> result;
    for (const auto& cityPtr : cities) {
        if (!cityPtr) {
            continue;
        }
        for (const auto& pos : cityPtr->tiles) {
            result.push_back(pos);
        }
    }
    return result;
}

bool Civilization::hasMetCivTerritory(const Civilization& otherCiv) const {
    if (gameInfo == nullptr) {
        return false;
    }
    for (const auto& cityPtr : otherCiv.cities) {
        if (!cityPtr) {
            continue;
        }
        for (const auto& pos : cityPtr->tiles) {
            if (gameInfo->tileMap[pos].isExplored(*this)) {
                return true;
            }
        }
    }
    return false;
}

int Civilization::getCompletedPolicyBranchesCount() const {
    int count = 0;
    for (const auto& policyName : policies.adoptedPolicies) {
        if (models::ruleset::Policy::isBranchCompleteByName(policyName)) {
            ++count;
        }
    }
    return count;
}

std::vector<std::string> Civilization::getPreferredVictoryTypes() const {
    const auto available = victoryManager.getAvailableVictories();
    std::vector<std::string> victoryTypes;
    victoryTypes.reserve(available.size());
    for (const auto* victory : available) {
        if (victory != nullptr) {
            victoryTypes.push_back(victory->name);
        }
    }
    if (victoryTypes.size() == 1) {
        return {victoryTypes.front()};
    }

    std::vector<std::string> preferred;
    const std::string candidates[2] = {
        nation().preferredVictoryType,
        getPersonality().preferredVictoryType
    };
    for (const auto& candidate : candidates) {
        if (std::find(victoryTypes.begin(), victoryTypes.end(), candidate) != victoryTypes.end()) {
            preferred.push_back(candidate);
        }
    }
    if (preferred.empty()) {
        return {std::string(Constants::neutralVictoryType)};
    }
    return preferred;
}

const models::ruleset::nation::Personality& Civilization::getPersonality() const {
    if (isAIOrAutoPlaying() && gameInfo != nullptr) {
        const auto& n = nation();
        if (n.personality.has_value()) {
            if (const auto* p = gameInfo->ruleset.personalities.getPtr(*n.personality)) {
                return *p;
            }
        }
    }
    return models::ruleset::nation::Personality::neutralPersonality();
}

void Civilization::updateStatsForNextTurn() {
    runTimed("Civilization.updateStatsForNextTurn", [this]() {
        const int previousHappiness = stats.happiness;
        const auto happinessBreakdown = stats.getHappinessBreakdown();
        float totalHappiness = 0.0f;
        for (const auto& [source, amount] : happinessBreakdown) {
            totalHappiness += amount;
        }
        stats.happiness = roundHalfUp(totalHappiness);

        if (stats.happiness != previousHappiness && gameInfo != nullptr) {
            const auto& levels = gameInfo->ruleset.allHappinessLevelsThatAffectUniques();
            bool crossedThreshold = false;
            for (int level : levels) {
                if ((stats.happiness < level) != (previousHappiness < level)) {
                    crossedThreshold = true;
                    break;
                }
            }
            if (crossedThreshold) {
                for (auto& cityPtr : cities) {
                    if (cityPtr) {
                        cityPtr->cityStats.update(nullptr, true, false);
                    }
                }
            }
        }

        const auto statMapForNextTurn = stats.getStatMapForNextTurn();
        models::stats::Stats newStats;
        for (const auto& [source, s] : statMapForNextTurn) {
            newStats.add(s);
        }
        stats.statsForNextTurn = newStats;
    });
}

bool Civilization::canSeeResource(const models::ruleset::tile::TileResource* resource) const {
    if (resource == nullptr) {
        return false;
    }
    return tech.isRevealed(*resource);
}

models::ruleset::tile::ResourceSupplyList
Civilization::getPerTurnResourcesWithOriginsForTrade() const {
    models::ruleset::tile::ResourceSupplyList newResourceSupplyList(/*keepZeroAmounts=*/true);

    for (const auto& resourceSupply : detailedCivResources) {
        if (resourceSupply.resource.isStockpiled()) {
            continue;
        }
        if (resourceSupply.resource.hasUnique(models::ruleset::unique::UniqueType::CannotBeTraded,
                                              state)) {
            continue;
        }
        if (resourceSupply.isCityStateOrTradeOrigin()) {
            newResourceSupplyList.add(resourceSupply.copy());
            newResourceSupplyList.add(resourceSupply.resource, std::string(Constants::tradable), 0);
        } else {
            newResourceSupplyList.add(resourceSupply.resource,
                                      std::string(Constants::tradable),
                                      resourceSupply.amount);
        }
    }
    return newResourceSupplyList;
}

models::ruleset::tile::ResourceSupplyList Civilization::getStockpiledResourcesForTrade() const {
    models::ruleset::tile::ResourceSupplyList newResourceSupplyList(/*keepZeroAmounts=*/false);

    for (const auto& resourceSupply : detailedCivResources) {
        const auto& resource = resourceSupply.resource;
        if (!resource.isStockpiled()) {
            continue;
        }
        if (resource.hasUnique(models::ruleset::unique::UniqueType::CannotBeTraded, state)) {
            continue;
        }
        if (!resource.hasUnique(models::ruleset::unique::UniqueType::AiWillSellAt, state) &&
            !resource.hasUnique(models::ruleset::unique::UniqueType::AiWillBuyAt, state)) {
            continue;
        }
        newResourceSupplyList.add(resource, std::string(Constants::tradable), resourceSupply.amount);
    }
    return newResourceSupplyList;
}

bool Civilization::isCapitalConnectedToCity(const city::City& city) const {
    return isCapitalConnectedToCity(&city);
}

bool Civilization::isCapitalConnectedToCity(const city::City* city) const {
    if (city == nullptr) {
        return false;
    }
    return cache.citiesConnectedToCapitalToMediums.contains(const_cast<city::City*>(city));
}

gdx::OrderedMap<std::string, int> Civilization::getCivResourcesByName() const {
    gdx::OrderedMap<std::string, int> result;
    if (gameInfo != nullptr) {
        for (const auto& [resourceName, resource] : gameInfo->ruleset.tileResources) {
            result.insertOrAssign(resourceName, 0);
        }
    }
    for (const auto& entry : getCivResourceSupply()) {
        if (!entry.resource.isStockpiled()) {
            result.insertOrAssign(entry.resource.name, entry.amount);
        }
    }
    for (const auto& [key, value] : resourceStockpiles) {
        result.insertOrAssign(key, value);
    }
    return result;
}

int Civilization::getResourceAmount(const std::string& resourceName) const {
    const int stockpileValue = resourceStockpiles.get(resourceName);
    if (stockpileValue != 0) {
        return stockpileValue;
    }
    for (const auto& entry : getCivResourceSupply()) {
        if (!entry.resource.isStockpiled() && entry.resource.name == resourceName) {
            return entry.amount;
        }
    }
    return 0;
}

int Civilization::getResourceAmount(const models::ruleset::tile::TileResource& resource) const {
    if (resource.isStockpiled()) {
        return resourceStockpiles.get(resource.name);
    }
    for (const auto& entry : getCivResourceSupply()) {
        if (entry.resource == resource) {
            return entry.amount;
        }
    }
    return 0;
}

float Civilization::getResourceModifier(const models::ruleset::tile::TileResource& resource) const {
    float finalModifier = 1.0f;
    forEachMatchingUnique(
        models::ruleset::unique::UniqueType::PercentResourceProduction,
        state,
        [&](const models::ruleset::unique::Unique& unique) {
            if (unique.params.size() >= 2 && resource.matchesFilter(unique.params[1])) {
                finalModifier += std::stof(unique.params[0]) / 100.0f;
            }
        });
    return finalModifier;
}

bool Civilization::hasUnique(models::ruleset::unique::UniqueType uniqueType,
                             const models::ruleset::unique::GameContext& gameContext) const {
    bool found = false;
    auto markFound = [&found](const models::ruleset::unique::Unique&) { found = true; };

    if (nationPtr_ != nullptr) {
        nationPtr_->forEachMatchingUnique(uniqueType, gameContext, markFound);
        if (found) return true;
    }
    for (const auto& cityPtr : cities) {
        if (!cityPtr) continue;
        cityPtr->forEachMatchingUniqueWithNonLocalEffects(uniqueType, gameContext, markFound);
        if (found) return true;
    }
    policies.policyUniques.forEachMatchingUnique(uniqueType, gameContext, markFound);
    if (found) return true;
    tech.techUniques.forEachMatchingUnique(uniqueType, gameContext, markFound);
    if (found) return true;
    models::ruleset::unique::forEachMatchingUniqueTyped(
        temporaryUniques, uniqueType, gameContext, markFound);
    if (found) return true;
    getEra().forEachMatchingUnique(uniqueType, gameContext, markFound);
    if (found) return true;
    cityStateFunctions.forEachUniqueProvidedByCityStates(uniqueType, gameContext, markFound);
    if (found) return true;
    if (religionManager.religion != nullptr) {
        religionManager.religion->founderBeliefUniqueMap.forEachMatchingUnique(
            uniqueType, gameContext, markFound);
        if (found) return true;
    }
    civResourcesUniqueMap.forEachMatchingUnique(uniqueType, gameContext, markFound);
    if (found) return true;
    if (gameInfo != nullptr) {
        gameInfo->getGlobalUniques().forEachMatchingUnique(uniqueType, gameContext, markFound);
        if (found) return true;
        for (const auto& [name, project] : gameInfo->internationalProjects) {
            if (project.isConstructed()) {
                project.projectUniqueMap.forEachMatchingUnique(uniqueType, gameContext, markFound);
                if (found) return true;
            }
        }
    }
    return false;
}

std::vector<const models::ruleset::unique::Unique*> Civilization::getMatchingUniques(
    models::ruleset::unique::UniqueType uniqueType,
    const models::ruleset::unique::GameContext& gameContext) const {
    std::vector<const models::ruleset::unique::Unique*> result;
    auto appendAll = [&result](const std::vector<const models::ruleset::unique::Unique*>& items) {
        result.insert(result.end(), items.begin(), items.end());
    };

    if (nationPtr_ != nullptr) {
        appendAll(nationPtr_->getMatchingUniques(uniqueType, gameContext));
    }
    for (const auto& cityPtr : cities) {
        if (cityPtr) {
            appendAll(cityPtr->getMatchingUniquesWithNonLocalEffects(uniqueType, gameContext));
        }
    }
    appendAll(policies.policyUniques.getMatchingUniques(uniqueType, gameContext));
    appendAll(tech.techUniques.getMatchingUniques(uniqueType, gameContext));
    appendAll(models::ruleset::unique::getMatchingTagUniquesTyped(
        temporaryUniques, uniqueType, gameContext));
    appendAll(getEra().getMatchingUniques(uniqueType, gameContext));
    appendAll(cityStateFunctions.getUniquesProvidedByCityStates(uniqueType, gameContext));
    if (religionManager.religion != nullptr) {
        appendAll(religionManager.religion->founderBeliefUniqueMap.getMatchingUniques(
            uniqueType, gameContext));
    }
    appendAll(civResourcesUniqueMap.getMatchingUniques(uniqueType, gameContext));
    if (gameInfo != nullptr) {
        appendAll(gameInfo->getGlobalUniques().getMatchingUniques(uniqueType, gameContext));
        for (const auto& [name, project] : gameInfo->internationalProjects) {
            if (project.isConstructed()) {
                appendAll(project.projectUniqueMap.getMatchingUniques(uniqueType, gameContext));
            }
        }
    }
    return result;
}

void Civilization::forEachMatchingUnique(
    models::ruleset::unique::UniqueType uniqueType,
    const models::ruleset::unique::GameContext& gameContext,
    const std::function<void(const models::ruleset::unique::Unique&)>& op) const {
    if (!op) {
        return;
    }
    if (nationPtr_ != nullptr) {
        nationPtr_->forEachMatchingUnique(uniqueType, gameContext, op);
    }
    for (std::size_t i = 0; i < cities.size(); ++i) {
        if (cities[i]) {
            cities[i]->forEachMatchingUniqueWithNonLocalEffects(uniqueType, gameContext, op);
        }
    }
    policies.policyUniques.forEachMatchingUnique(uniqueType, gameContext, op);
    tech.techUniques.forEachMatchingUnique(uniqueType, gameContext, op);
    models::ruleset::unique::forEachMatchingUniqueTyped(
        temporaryUniques, uniqueType, gameContext, op);
    getEra().forEachMatchingUnique(uniqueType, gameContext, op);
    cityStateFunctions.forEachUniqueProvidedByCityStates(uniqueType, gameContext, op);
    if (religionManager.religion != nullptr) {
        religionManager.religion->founderBeliefUniqueMap.forEachMatchingUnique(
            uniqueType, gameContext, op);
    }
    civResourcesUniqueMap.forEachMatchingUnique(uniqueType, gameContext, op);
    if (gameInfo != nullptr) {
        gameInfo->getGlobalUniques().forEachMatchingUnique(uniqueType, gameContext, op);
        for (const auto& [name, project] : gameInfo->internationalProjects) {
            if (project.isConstructed()) {
                project.projectUniqueMap.forEachMatchingUnique(uniqueType, gameContext, op);
            }
        }
    }
}

std::vector<const models::ruleset::unique::Unique*> Civilization::getTriggeredUniques(
    models::ruleset::unique::UniqueType trigger,
    const models::ruleset::unique::GameContext& gameContext,
    const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
    bool ignoreCities) const {
    // Snapshot pointers first before evaluating conditionals, matching Kotlin's `.toList()`.
    std::vector<const models::ruleset::unique::Unique*> gathered;
    gathered.reserve(100);
    auto appendAll = [&gathered](const std::vector<const models::ruleset::unique::Unique*>& items) {
        gathered.insert(gathered.end(), items.begin(), items.end());
    };

    if (nationPtr_ != nullptr) {
        appendAll(nationPtr_->uniqueMap().getAllUniques());
    }
    if (!ignoreCities) {
        for (const auto& cityPtr : cities) {
            if (cityPtr) {
                appendAll(cityPtr->cityConstructions.builtBuildingUniqueMap.getAllUniques());
            }
        }
    }
    if (religionManager.religion != nullptr) {
        appendAll(religionManager.religion->founderBeliefUniqueMap.getAllUniques());
    }
    appendAll(policies.policyUniques.getAllUniques());
    appendAll(tech.techUniques.getAllUniques());
    appendAll(getEra().uniqueMap().getAllUniques());
    for (const auto& csMap : cache.cityStateBonusUniqueMaps()) {
        if (csMap) {
            appendAll(csMap->getAllUniques());
        }
    }
    if (gameInfo != nullptr) {
        appendAll(gameInfo->getGlobalUniques().uniqueMap().getAllUniques());
        for (const auto& [name, project] : gameInfo->internationalProjects) {
            if (project.isConstructed()) {
                appendAll(project.projectUniqueMap.getAllUniques());
            }
        }
    }

    std::vector<const models::ruleset::unique::Unique*> result;
    for (const auto* uniquePtr : gathered) {
        if (uniquePtr == nullptr) {
            continue;
        }
        const auto& modifiers = uniquePtr->getModifiers(trigger);
        bool modifierMatched = false;
        for (const auto& mod : modifiers) {
            if (!triggerFilter || triggerFilter(mod)) {
                modifierMatched = true;
                break;
            }
        }
        if (modifierMatched && uniquePtr->conditionalsApply(gameContext)) {
            const auto multiplied = uniquePtr->getMultiplied(gameContext);
            result.insert(result.end(), multiplied.begin(), multiplied.end());
        }
    }
    return result;
}

void Civilization::forEachTriggeredUnique(
    models::ruleset::unique::UniqueType trigger,
    const models::ruleset::unique::GameContext& gameContext,
    const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
    bool ignoreCities,
    const std::function<void(const models::ruleset::unique::Unique&)>& op) const {
    if (!op) {
        return;
    }

    // Snapshot matching Unique objects by value first since trigger callbacks may mutate
    // city buildings / unique maps during iteration.
    auto uniqueFilter = [&](const models::ruleset::unique::Unique& unique) -> bool {
        const auto& modifiers = unique.getModifiers(trigger);
        bool modifierMatched = false;
        for (const auto& mod : modifiers) {
            if (!triggerFilter || triggerFilter(mod)) {
                modifierMatched = true;
                break;
            }
        }
        return modifierMatched && unique.conditionalsApply(gameContext);
    };

    std::vector<models::ruleset::unique::Unique> uniqueList;
    uniqueList.reserve(100);
    auto listOp = [&uniqueList](const models::ruleset::unique::Unique& unique) {
        uniqueList.push_back(unique);
    };

    if (nationPtr_ != nullptr) {
        nationPtr_->uniqueMap().forEachUnique(uniqueFilter, listOp);
    }
    if (!ignoreCities) {
        for (const auto& cityPtr : cities) {
            if (cityPtr) {
                cityPtr->cityConstructions.builtBuildingUniqueMap.forEachUnique(
                    uniqueFilter, listOp);
            }
        }
    }
    if (religionManager.religion != nullptr) {
        religionManager.religion->founderBeliefUniqueMap.forEachUnique(uniqueFilter, listOp);
    }
    policies.policyUniques.forEachUnique(uniqueFilter, listOp);
    tech.techUniques.forEachUnique(uniqueFilter, listOp);
    getEra().uniqueMap().forEachUnique(uniqueFilter, listOp);
    for (const auto& csMap : cache.cityStateBonusUniqueMaps()) {
        if (csMap) {
            csMap->forEachUnique(uniqueFilter, listOp);
        }
    }
    if (gameInfo != nullptr) {
        gameInfo->getGlobalUniques().uniqueMap().forEachUnique(uniqueFilter, listOp);
        for (const auto& [name, project] : gameInfo->internationalProjects) {
            if (project.isConstructed()) {
                project.projectUniqueMap.forEachUnique(uniqueFilter, listOp);
            }
        }
    }

    for (const auto& unique : uniqueList) {
        unique.forEachMultiplied(gameContext, op);
    }
}

bool Civilization::matchesFilter(std::string_view filter,
                                 const models::ruleset::unique::GameContext* context,
                                 bool multiFilter) const {
    if (multiFilter) {
        return MultiFilter::multiFilter(
            filter, [this, context](std::string_view single) {
                return matchesSingleFilter(single, context);
            });
    }
    return matchesSingleFilter(filter, context);
}

bool Civilization::matchesSingleFilter(std::string_view filter,
                                       const models::ruleset::unique::GameContext* context) const {
    if (filter == Constants::humanPlayer) {
        return isHuman();
    }
    if (filter == Constants::aiPlayer) {
        return isAI();
    }
    if (filter == "Open Borders") {
        if (context == nullptr || context->civInfo == nullptr) {
            return false;
        }
        const auto* dm = context->civInfo->getDiplomacyManager(civID);
        return dm != nullptr && dm->hasOpenBorders;
    }
    if (filter == "Friendly") {
        if (context == nullptr || context->civInfo == nullptr) {
            return false;
        }
        if (context->civInfo->civID == civID) {
            return true;
        }
        const auto* dm = context->civInfo->getDiplomacyManager(civID);
        return dm != nullptr && dm->isRelationshipLevelGE(diplomacy::RelationshipLevel::Friend);
    }
    if (filter == "Hostile") {
        if (context == nullptr || context->civInfo == nullptr) {
            return false;
        }
        return isAtWarWith(*context->civInfo);
    }
    if (filter == "Known") {
        if (context == nullptr || context->civInfo == nullptr) {
            return false;
        }
        return context->civInfo == this || knows(*context->civInfo);
    }
    return nation().matchesFilter(filter, context, /*multiFilter=*/false);
}

bool Civilization::shouldOpenTechPicker() const {
    if (!tech.canResearchTech()) {
        return false;
    }
    if (tech.freeTechs != 0) {
        return true;
    }
    return tech.currentTechnology() == nullptr && !cities.empty();
}

const models::ruleset::Building& Civilization::getEquivalentBuilding(
    const std::string& buildingName) const {
    if (gameInfo == nullptr) {
        throw std::runtime_error("Civilization::gameInfo is not initialized");
    }
    const auto* building = gameInfo->ruleset.buildings.getPtr(buildingName);
    if (building == nullptr) {
        throw std::runtime_error("No building by the name of " + buildingName + " exists!");
    }
    return getEquivalentBuilding(*building);
}

const models::ruleset::Building& Civilization::getEquivalentBuilding(
    const models::ruleset::Building& baseBuilding) const {
    if (baseBuilding.replaces.has_value() && gameInfo != nullptr &&
        gameInfo->ruleset.buildings.contains(*baseBuilding.replaces)) {
        return getEquivalentBuilding(*baseBuilding.replaces);
    }
    for (const auto* building : cache.uniqueBuildings) {
        if (building != nullptr && building->replaces.has_value() &&
            *building->replaces == baseBuilding.name) {
            return *building;
        }
    }
    return baseBuilding;
}

const models::ruleset::tile::TileImprovement& Civilization::getEquivalentTileImprovement(
    const std::string& tileImprovementName) const {
    if (gameInfo == nullptr) {
        throw std::runtime_error("Civilization::gameInfo is not initialized");
    }
    const auto* improvement = gameInfo->ruleset.tileImprovements.getPtr(tileImprovementName);
    if (improvement == nullptr) {
        throw UncivShowableException("Improvement " + tileImprovementName +
                                     " doesn't seem to exist!");
    }
    return getEquivalentTileImprovement(*improvement);
}

const models::ruleset::tile::TileImprovement& Civilization::getEquivalentTileImprovement(
    const models::ruleset::tile::TileImprovement& tileImprovement) const {
    if (tileImprovement.replaces.has_value()) {
        return getEquivalentTileImprovement(*tileImprovement.replaces);
    }
    for (const auto* improvement : cache.uniqueImprovements) {
        if (improvement != nullptr && improvement->replaces.has_value() &&
            *improvement->replaces == tileImprovement.name) {
            return *improvement;
        }
    }
    return tileImprovement;
}

const models::ruleset::unit::BaseUnit& Civilization::getEquivalentUnit(
    const std::string& baseUnitName) const {
    if (gameInfo == nullptr) {
        throw std::runtime_error("Civilization::gameInfo is not initialized");
    }
    const auto* baseUnit = gameInfo->ruleset.units.getPtr(baseUnitName);
    if (baseUnit == nullptr) {
        throw UncivShowableException("Unit " + baseUnitName + " doesn't seem to exist!");
    }
    return getEquivalentUnit(*baseUnit);
}

const models::ruleset::unit::BaseUnit& Civilization::getEquivalentUnit(
    const models::ruleset::unit::BaseUnit& baseUnit) const {
    if (baseUnit.replaces.has_value() && gameInfo != nullptr &&
        gameInfo->ruleset.units.contains(*baseUnit.replaces)) {
        return getEquivalentUnit(*baseUnit.replaces);
    }
    for (const auto* unit : cache.uniqueUnits) {
        if (unit != nullptr && unit->replaces.has_value() && *unit->replaces == baseUnit.name) {
            return *unit;
        }
    }
    return baseUnit;
}

const models::ruleset::Building* Civilization::capitalCityIndicator(const city::City* city) const {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    models::ruleset::unique::GameContext gameContext;
    if (city != nullptr && city->civ == this) {
        gameContext = city->state;
    } else if (city == nullptr) {
        gameContext = state;
    } else {
        models::ruleset::unique::GameContext::Params params;
        params.civInfo = const_cast<Civilization*>(this);
        params.city = const_cast<city::City*>(city);
        gameContext = models::ruleset::unique::GameContext(params);
    }

    const models::ruleset::Building* firstIndicator = nullptr;
    for (const auto& [name, building] : gameInfo->ruleset.buildings) {
        if (!building.hasUnique(models::ruleset::unique::UniqueType::IndicatesCapital,
                                gameContext)) {
            continue;
        }
        if (firstIndicator == nullptr) {
            firstIndicator = &building;
        }
        if (building.uniqueTo.has_value() && matchesFilter(*building.uniqueTo, &gameContext)) {
            return &building;
        }
    }
    return firstIndicator;
}

bool Civilization::isDefeated() const {
    if (isBarbarian || isSpectator) {
        return false;
    }
    if (hasEverOwnedOriginalCapital) {
        return cities.empty();
    }
    return units.getCivUnitsSize() == 0;
}

int Civilization::getEraNumber() const noexcept {
    return getEra().eraNumber;
}

bool Civilization::isAtWarWith(const Civilization& otherCiv) const {
    return diplomacyFunctions.isAtWarWith(otherCiv);
}

bool Civilization::isAtWar() const {
    for (const auto& [key, dm] : diplomacy) {
        if (dm.diplomaticStatus == diplomacy::DiplomaticStatus::War && !dm.otherCiv().isDefeated()) {
            return true;
        }
    }
    return false;
}

std::vector<Civilization*> Civilization::getCivsAtWarWith() const {
    std::vector<Civilization*> result;
    for (const auto& [key, dm] : diplomacy) {
        if (dm.diplomaticStatus == diplomacy::DiplomaticStatus::War) {
            Civilization& other = dm.otherCiv();
            if (!other.isDefeated()) {
                result.push_back(&other);
            }
        }
    }
    return result;
}

std::string Civilization::getLeaderDisplayName() const {
    int humanCount = 0;
    bool online = false;
    if (gameInfo != nullptr) {
        for (const auto& civPtr : gameInfo->civilizations) {
            if (civPtr && civPtr->playerType == PlayerType::Human) {
                ++humanCount;
            }
        }
        online = gameInfo->gameParameters.isOnlineMultiplayer;
    }
    const bool severalHumans = humanCount > 1;
    std::string base =
        models::translations::tr(nation().getLeaderDisplayName(leaderTitle), /*hideIcons=*/true);

    if (!online && !severalHumans) {
        return base;
    }
    if (playerType == PlayerType::AI) {
        return base + " (" + models::translations::tr("AI") + ")";
    }
    if (online) {
        return base + " (" + models::translations::tr("Human") + " - " +
               models::translations::tr("Multiplayer") + ")";
    }
    return base + " (" + models::translations::tr("Human") + " - " +
           models::translations::tr("Hotseat") + ")";
}

int Civilization::getStatForRanking(RankingType category) const {
    if (isDefeated()) {
        return 0;
    }
    switch (category) {
        case RankingType::Score:
            return static_cast<int>(calculateTotalScore());
        case RankingType::Population: {
            int sum = 0;
            for (const auto& cityPtr : cities) {
                if (cityPtr) {
                    sum += cityPtr->population.population;
                }
            }
            return sum;
        }
        case RankingType::Growth:
            return roundHalfUp(stats.statsForNextTurn.food);
        case RankingType::Production:
            return roundHalfUp(stats.statsForNextTurn.production);
        case RankingType::Gold:
            return gold;
        case RankingType::Territory: {
            int sum = 0;
            for (const auto& cityPtr : cities) {
                if (cityPtr) {
                    sum += static_cast<int>(cityPtr->tiles.size());
                }
            }
            return sum;
        }
        case RankingType::Force:
            return getMilitaryMight();
        case RankingType::Happiness:
            return getHappiness();
        case RankingType::Technologies:
            return static_cast<int>(tech.researchedTechnologies.size());
        case RankingType::Culture: {
            int count = 0;
            for (const auto& policyName : policies.adoptedPolicies) {
                if (!models::ruleset::Policy::isBranchCompleteByName(policyName)) {
                    ++count;
                }
            }
            return count;
        }
        case RankingType::TilesExplored: {
            if (gameInfo == nullptr) {
                return 0;
            }
            int count = 0;
            for (const auto& tilePtr : gameInfo->tileMap.values()) {
                if (tilePtr && tilePtr->isExplored(*this)) {
                    ++count;
                }
            }
            return count;
        }
    }
    return 0;
}

int Civilization::getMilitaryMight() const {
    if (cachedMilitaryMight_ < 0) {
        cachedMilitaryMight_ = calculateMilitaryMight();
    }
    return cachedMilitaryMight_;
}

int Civilization::calculateMilitaryMight() const {
    int sum = 1; // minimum value, so we never end up with 0
    for (const auto* unit : units.getCivUnits()) {
        if (unit == nullptr) {
            continue;
        }
        if (unit->hasBaseUnit() && unit->baseUnit->isWaterUnit()) {
            sum += unit->getForceEvaluation() / 2;
        } else {
            sum += unit->getForceEvaluation();
        }
    }
    // Mirrors `sqrt(max(0f, gold.toFloat())).toPercent()`, where `x.toPercent() == 1f + x / 100f`
    const float goldBonus = 1.0f + std::sqrt(std::max(0.0f, static_cast<float>(gold))) / 100.0f;
    sum = static_cast<int>(static_cast<float>(sum) * std::min(goldBonus, 2.0f));
    return sum;
}

bool Civilization::isLongCountActive() const {
    const auto matches =
        getMatchingUniques(models::ruleset::unique::UniqueType::MayanGainGreatPerson);
    if (matches.empty() || matches.front() == nullptr || matches.front()->params.size() < 2) {
        return false;
    }
    return tech.isResearched(matches.front()->params[1]);
}

bool Civilization::isLongCountDisplay() const {
    return hasLongCountDisplayUnique && isLongCountActive();
}

gdx::OrderedMap<std::string, double> Civilization::calculateScoreBreakdown() const {
    gdx::OrderedMap<std::string, double> scoreBreakdown;
    if (gameInfo == nullptr) {
        return scoreBreakdown;
    }
    const double numTiles = static_cast<double>(gameInfo->tileMap.mapParameters.numberOfTiles());
    double mapSizeModifier = (numTiles > 0.0) ? (1276.0 / numTiles) : 1.0;
    if (mapSizeModifier > 1.0) {
        mapSizeModifier = (mapSizeModifier - 1.0) / 3.0 + 1.0;
    }

    const auto& constants = gameInfo->ruleset.modOptions.constants;
    int totalPop = 0;
    int totalLandTiles = 0;
    int totalWonders = 0;
    for (const auto& cityPtr : cities) {
        if (!cityPtr) {
            continue;
        }
        totalPop += cityPtr->population.population;
        for (const auto* tile : cityPtr->getTiles()) {
            if (tile != nullptr && !tile->isWater) {
                ++totalLandTiles;
            }
        }
        for (const auto* building : cityPtr->cityConstructions.getBuiltBuildings()) {
            if (building != nullptr &&
                building->type() == models::ruleset::Building::BuildingType::Wonder) {
                ++totalWonders;
            }
        }
    }

    scoreBreakdown.insertOrAssign(
        "Cities", static_cast<double>(cities.size()) * 10.0 * mapSizeModifier);
    scoreBreakdown.insertOrAssign(
        "Population",
        static_cast<double>(totalPop) * static_cast<double>(constants.scoreFromPopulation) *
            mapSizeModifier);
    scoreBreakdown.insertOrAssign(
        "Tiles", static_cast<double>(totalLandTiles) * 1.0 * mapSizeModifier);
    scoreBreakdown.insertOrAssign(
        "Wonders",
        static_cast<double>(constants.scoreFromWonders) * static_cast<double>(totalWonders));
    scoreBreakdown.insertOrAssign(
        "Technologies", static_cast<double>(tech.techsResearched.size()) * 4.0);
    scoreBreakdown.insertOrAssign(
        "Future Tech", static_cast<double>(tech.repeatingTechsResearched) * 10.0);

    return scoreBreakdown;
}

double Civilization::calculateTotalScore() const {
    const auto breakdown = calculateScoreBreakdown();
    double total = 0.0;
    for (const auto& [label, score] : breakdown) {
        total += score;
    }
    return total;
}

// ============================================================================
// State-changing functions
// ============================================================================

void Civilization::setNationTransient() {
    if (gameInfo == nullptr) {
        throw std::runtime_error("Civilization::gameInfo is not initialized");
    }
    const auto* rulesetNation = gameInfo->ruleset.nations.getPtr(civName);
    if (rulesetNation == nullptr) {
        throw MissingNationException("Nation " + civName + " is not found!",
                                     gameInfo->ruleset.mods);
    }
    setNation(*rulesetNation);
}

void Civilization::setNation(const models::ruleset::nation::Nation& nationValue) {
    if (gameInfo != nullptr && gameInfo->ruleset.nations.getPtr(nationValue.name) == &nationValue) {
        ownedNation_.reset();
        nationPtr_ = &nationValue;
    } else {
        ownedNation_ = nationValue;
        nationPtr_ = &(*ownedNation_);
    }
    cityStateTypeCache_ = nullptr;
    isMajorCiv = nationPtr_->isMajorCiv();
    isCityState = nationPtr_->isCityState();
    isBarbarian = nationPtr_->isBarbarian();
    isSpectator = nationPtr_->isSpectator();
    isMinorCiv = isCityState || isBarbarian;
}

void Civilization::setTransients() {
    runTimed("Civilization.setTransients", [this]() {
        goldenAges.civInfo = this;
        greatPeople.civInfo = this;
        civConstructions.setTransients(*this);
        policies.setTransients(*this);
        questManager.setTransients(*this);
        religionManager.setTransients(*this); // must be before tech
        tech.setTransients(*this);
        ruinsManager.setTransients(*this);
        espionageManager.setTransients(*this);
        victoryManager.civInfo = this;
        cityStateTypeCache_ = nullptr;
        allyCivCache_ = nullptr;
        workerAutomationCache_.reset();

        for (auto& [key, dm] : diplomacy) {
            dm.civInfo = this;
            dm.invalidateTransientCaches();
            dm.updateHasOpenBorders();
        }

        for (auto& cityPtr : cities) {
            if (cityPtr) {
                cityPtr->setTransients(*this);
            }
        }

        // Clean "worked" tiles that are not under this civ's control
        for (auto& cityPtr : cities) {
            if (!cityPtr) {
                continue;
            }
            const auto workedTiles = cityPtr->getWorkedTiles();
            for (auto* tile : workedTiles) {
                if (tile != nullptr && tile->getOwner() != this) {
                    cityPtr->stopWorkingTile(*tile);
                }
            }
        }

        passThroughImpassableUnlocked = !passableImpassables.empty();
        hasLongCountDisplayUnique =
            hasUnique(models::ruleset::unique::UniqueType::MayanCalendarDisplay);

        cache.setTransients();
    });
}

void Civilization::addFlag(const std::string& flag, int count) {
    flagsCountdown.insertOrAssign(flag, count);
}

void Civilization::addFlag(CivFlags flag, int count) {
    addFlag(CivFlagsUtil::name(flag), count);
}

void Civilization::removeFlag(const std::string& flag) {
    flagsCountdown.erase(flag);
}

void Civilization::removeFlag(CivFlags flag) {
    removeFlag(CivFlagsUtil::name(flag));
}

bool Civilization::hasFlag(const std::string& flag) const {
    return flagsCountdown.contains(flag);
}

bool Civilization::hasFlag(CivFlags flag) const {
    return hasFlag(CivFlagsUtil::name(flag));
}

int Civilization::getTurnsBetweenDiplomaticVotes() const {
    if (gameInfo == nullptr) {
        return 15;
    }
    return static_cast<int>(15.0f * gameInfo->speed.modifier);
}

std::optional<int> Civilization::getTurnsTillNextDiplomaticVote() const {
    if (const auto* val = flagsCountdown.getPtr(
            CivFlagsUtil::name(CivFlags::TurnsTillNextDiplomaticVote))) {
        return *val;
    }
    return std::nullopt;
}

std::optional<int> Civilization::getRecentBullyingCountdown() const {
    if (const auto* val = flagsCountdown.getPtr(CivFlagsUtil::name(CivFlags::RecentlyBullied))) {
        return *val;
    }
    return std::nullopt;
}

std::optional<int> Civilization::getTurnsTillCallForBarbHelp() const {
    if (const auto* val = flagsCountdown.getPtr(
            CivFlagsUtil::name(CivFlags::TurnsTillCallForBarbHelp))) {
        return *val;
    }
    return std::nullopt;
}

bool Civilization::mayVoteForDiplomaticVictory() const {
    if (isSpectator || gameInfo == nullptr) {
        return false;
    }
    const auto turnsTill = getTurnsTillNextDiplomaticVote();
    if (!turnsTill.has_value() || *turnsTill != 0) {
        return false;
    }
    if (gameInfo->diplomaticVictoryVotesCast.contains(civID)) {
        return false;
    }
    for (const auto& civPtr : gameInfo->civilizations) {
        if (civPtr && civPtr->isMajorCiv && !civPtr->isDefeated() && civPtr.get() != this) {
            return true;
        }
    }
    return false;
}

void Civilization::diplomaticVoteForCiv(const std::optional<std::string>& chosenCivID) {
    if (gameInfo == nullptr) {
        return;
    }
    gameInfo->diplomaticVictoryVotesCast.insertOrAssign(civID, chosenCivID);
}

bool Civilization::shouldShowDiplomaticVotingResults() const {
    if (gameInfo == nullptr) {
        return false;
    }
    const auto* val = flagsCountdown.getPtr(
        CivFlagsUtil::name(CivFlags::ShowDiplomaticVotingResults));
    if (val == nullptr || *val != 0) {
        return false;
    }
    for (const auto& civPtr : gameInfo->civilizations) {
        if (civPtr && civPtr->isMajorCiv && !civPtr->isDefeated() && civPtr.get() != this) {
            return true;
        }
    }
    return false;
}

void Civilization::addGold(int delta) noexcept {
    constexpr int kMax = std::numeric_limits<int>::max();
    constexpr int kMin = std::numeric_limits<int>::min();
    if (delta > 0 && gold > kMax - delta) {
        gold = kMax;
    } else if (delta < 0 && gold < kMin - delta) {
        gold = kMin;
    } else {
        gold += delta;
    }
}

bool Civilization::hasStatToBuy(models::stats::Stat stat, int price) const {
    if (gameInfo != nullptr && gameInfo->gameParameters.godMode) {
        return true;
    }
    if (price == 0) {
        return true;
    }
    return getStatReserve(stat) >= price;
}

void Civilization::addStats(const models::stats::Stats& statsToAdd) {
    for (const auto& entry : statsToAdd.asSequence()) {
        addStat(entry.key, static_cast<int>(entry.value));
    }
}

void Civilization::addStat(models::stats::Stat stat, int amount) {
    switch (stat) {
        case models::stats::Stat::Culture:
            policies.addCulture(amount);
            if (amount > 0) {
                totalCultureForContests += amount;
            }
            break;
        case models::stats::Stat::Science:
            tech.addScience(amount);
            break;
        case models::stats::Stat::Gold:
            addGold(amount);
            break;
        case models::stats::Stat::Faith:
            religionManager.storedFaith += amount;
            if (amount > 0) {
                totalFaithForContests += amount;
            }
            break;
        default:
            break;
    }
}

void Civilization::addGameResource(const models::stats::GameResource& resource, int amount) {
    if (const auto* tileRes =
            dynamic_cast<const models::ruleset::tile::TileResource*>(&resource)) {
        if (tileRes->isStockpiled()) {
            gainStockpiledResource(*tileRes, amount);
        }
        return;
    }
    if (const auto stat = resource.asStat(); stat.has_value()) {
        addStat(*stat, amount);
        return;
    }
    if (const auto subStat = resource.asSubStat(); subStat.has_value()) {
        addGameResource(*subStat, amount);
    }
}

void Civilization::addGameResource(models::stats::SubStat subStat, int amount) {
    if (subStat == models::stats::SubStat::GoldenAgePoints) {
        goldenAges.addHappiness(amount);
    }
}

void Civilization::addGameResource(const models::ruleset::tile::TileResource& resource,
                                   int amount) {
    if (resource.isStockpiled()) {
        gainStockpiledResource(resource, amount);
    }
}

int Civilization::getGameResource(const models::stats::GameResource& gameResource) const {
    if (const auto* tileRes =
            dynamic_cast<const models::ruleset::tile::TileResource*>(&gameResource)) {
        return getResourceAmount(*tileRes);
    }
    if (const auto stat = gameResource.asStat(); stat.has_value()) {
        return getStatReserve(*stat);
    }
    if (const auto subStat = gameResource.asSubStat(); subStat.has_value()) {
        return getGameResource(*subStat);
    }
    throw std::runtime_error("Unrecognized gameResource " + gameResource.getName());
}

int Civilization::getGameResource(models::stats::SubStat subStat) const {
    if (subStat == models::stats::SubStat::GoldenAgePoints) {
        return goldenAges.storedHappiness;
    }
    throw std::runtime_error("Unrecognized gameResource " +
                             models::stats::SubStatUtil::text(subStat));
}

void Civilization::gainStockpiledResource(const models::ruleset::tile::TileResource& resource,
                                          int amount) {
    if (resource.isCityWide()) {
        return;
    }
    resourceStockpiles.add(resource.name, amount);
}

int Civilization::getStatReserve(models::stats::Stat stat) const {
    switch (stat) {
        case models::stats::Stat::Culture:
            return policies.storedCulture;
        case models::stats::Stat::Science: {
            const auto* currentTech = tech.currentTechnology();
            if (currentTech == nullptr) {
                return 0;
            }
            return tech.researchOfTech(currentTech->name);
        }
        case models::stats::Stat::Gold:
            return gold;
        case models::stats::Stat::Faith:
            return religionManager.storedFaith;
        case models::stats::Stat::Happiness:
            return stats.happiness;
        default:
            return 0;
    }
}

// ============================================================================
// Notifications
// ============================================================================

void Civilization::addNotification(const std::string& text,
                                   NotificationCategory category,
                                   std::vector<std::string> notificationIcons) {
    addNotification(text,
                    std::vector<std::shared_ptr<NotificationAction>>{},
                    category,
                    std::move(notificationIcons));
}

void Civilization::addNotification(const std::string& text,
                                   map::HexCoord location,
                                   NotificationCategory category,
                                   std::vector<std::string> notificationIcons) {
    addNotification(text,
                    std::make_shared<LocationAction>(location),
                    category,
                    std::move(notificationIcons));
}

void Civilization::addNotification(const std::string& text,
                                   std::shared_ptr<NotificationAction> action,
                                   NotificationCategory category,
                                   std::vector<std::string> notificationIcons) {
    std::vector<std::shared_ptr<NotificationAction>> actions;
    if (action) {
        actions.push_back(std::move(action));
    }
    addNotification(text, std::move(actions), category, std::move(notificationIcons));
}

void Civilization::addNotification(const std::string& text,
                                   const NotificationAction& action,
                                   NotificationCategory category,
                                   std::vector<std::string> notificationIcons) {
    addNotification(text, action.clone(), category, std::move(notificationIcons));
}

void Civilization::addNotification(const std::string& text,
                                   std::vector<std::shared_ptr<NotificationAction>> actions,
                                   NotificationCategory category,
                                   std::vector<std::string> notificationIcons) {
    if (playerType == PlayerType::AI) {
        return; // no point in lengthening the saved game info if no one will read it
    }
    notifications.emplace_back(
        text, std::move(notificationIcons), std::move(actions), category);
}

// ============================================================================
// Cities, destruction, capitals
// ============================================================================

city::City& Civilization::addCity(map::HexCoord location, map::mapunit::MapUnit* unit) {
    return *addCityShared(location, unit);
}

std::shared_ptr<city::City> Civilization::addCityShared(map::HexCoord location,
                                                        map::mapunit::MapUnit* unit) {
    auto newCity = city::managers::CityFounder().foundCity(*this, location, unit);
    newCity->cityConstructions.chooseNextConstruction();
    return newCity;
}

void Civilization::destroy(std::optional<map::HexCoord> notificationLocation) {
    revealMapWhenDefeated();
    const std::string destructionText =
        isMajorCiv ? ("The civilization of [" + civName + "] has been destroyed!")
                   : ("The City-State of [" + civName + "] has been destroyed!");

    if (gameInfo != nullptr) {
        for (const auto& civPtr : gameInfo->civilizations) {
            if (!civPtr || civPtr->isDefeated()) {
                continue;
            }
            std::vector<std::shared_ptr<NotificationAction>> actions;
            if (notificationLocation.has_value()) {
                const auto& tile = gameInfo->tileMap[*notificationLocation];
                const auto shownImp = tile.getShownImprovement(civPtr.get());
                if (tile.isVisible(*civPtr) ||
                    (tile.isExplored(*civPtr) && shownImp.has_value() &&
                     *shownImp == Constants::cityCenter)) {
                    actions.push_back(std::make_shared<LocationAction>(*notificationLocation));
                }
            }
            civPtr->addNotification(
                destructionText,
                std::move(actions),
                NotificationCategory::General,
                {civName, std::string(NotificationIcon::Death)});
        }
    }

    const auto civUnits = units.getCivUnits();
    for (auto* unit : civUnits) {
        if (unit != nullptr) {
            unit->destroy();
        }
    }
    tradeRequests.clear();

    for (auto& [key, dm] : diplomacy) {
        dm.trades.clear();
        dm.otherCivDiplomacy().trades.clear();
        auto& otherRequests = dm.otherCiv().tradeRequests;
        otherRequests.erase(
            std::remove_if(otherRequests.begin(),
                           otherRequests.end(),
                           [this](const trade::TradeRequest& req) {
                               return req.requestingCiv == civID;
                           }),
            otherRequests.end());
    }

    if (gameInfo != nullptr && gameInfo->isEspionageEnabled()) {
        espionageManager.removeAllSpies();
    }
}

void Civilization::revealMapWhenDefeated() {
    if (gameInfo == nullptr || gameInfo->gameParameters.isOnlineMultiplayer || !isCurrentPlayer()) {
        return;
    }
    for (auto& tilePtr : gameInfo->tileMap.values()) {
        if (tilePtr) {
            tilePtr->setExplored(*this, true);
        }
    }
}

Proximity Civilization::updateProximity(Civilization& otherCiv,
                                        std::optional<Proximity> preCalculated) {
    return cache.updateProximity(otherCiv, preCalculated);
}

void Civilization::moveCapitalTo(city::City* city, city::City* oldCapital) {
    // Add new capital first so the civ doesn't get stuck with cities but no capital
    const models::ruleset::Building* newCapitalIndicator =
        (city == nullptr) ? nullptr : capitalCityIndicator(city);
    if (newCapitalIndicator != nullptr && city != nullptr) {
        city->cityConstructions.addBuilding(*newCapitalIndicator);
        city->isBeingRazed = false;

        if (oldCapital != nullptr) {
            gdx::OrderedSet<const models::ruleset::Building*> buildingsToMove;
            for (const auto* building : oldCapital->cityConstructions.getBuiltBuildings()) {
                if (building != nullptr &&
                    building->hasUnique(models::ruleset::unique::UniqueType::MovesToNewCapital)) {
                    buildingsToMove.insert(building);
                }
            }
            for (const auto* building : buildingsToMove) {
                oldCapital->cityConstructions.removeBuilding(*building);
            }
            for (const auto* building : buildingsToMove) {
                city->cityConstructions.addBuilding(*building);
            }
        }
    }

    const models::ruleset::Building* oldCapitalIndicator =
        (oldCapital == nullptr) ? nullptr : capitalCityIndicator(oldCapital);
    if (oldCapitalIndicator != nullptr && oldCapital != nullptr) {
        oldCapital->cityConstructions.removeBuilding(*oldCapitalIndicator);
    }
}

void Civilization::moveCapitalToNextLargest(city::City* oldCapital) {
    std::vector<city::City*> availableCities;
    availableCities.reserve(cities.size());
    for (const auto& cityPtr : cities) {
        if (cityPtr && !cityPtr->isCapital()) {
            availableCities.push_back(cityPtr.get());
        }
    }
    if (availableCities.empty()) {
        moveCapitalTo(nullptr, oldCapital);
        return;
    }

    city::City* newCapital = nullptr;
    for (auto* candidate : availableCities) {
        if (candidate->isPuppet) {
            continue;
        }
        if (newCapital == nullptr ||
            candidate->population.population > newCapital->population.population) {
            newCapital = candidate;
        }
    }

    if (newCapital == nullptr) {
        for (auto* candidate : availableCities) {
            if (newCapital == nullptr ||
                candidate->population.population > newCapital->population.population) {
                newCapital = candidate;
            }
        }
        if (newCapital != nullptr) {
            newCapital->annexCity();
        }
    }

    city::City* currentCapital = getCapital();
    if (isCityState && currentCapital != nullptr && currentCapital->isOriginalCapital &&
        civName == currentCapital->name && newCapital != nullptr) {
        newCapital->name =
            "New [" + civName + "]\n(formerly known as [" + newCapital->name + "])";
    }

    moveCapitalTo(newCapital, oldCapital);
}

// ============================================================================
// Ally civ, preview, last seen improvement
// ============================================================================

Civilization* Civilization::getAllyCiv() const {
    if (allyCivCache_ == nullptr && allyCivName_.has_value() && gameInfo != nullptr) {
        allyCivCache_ = &gameInfo->getCivilization(*allyCivName_);
    }
    return allyCivCache_;
}

void Civilization::setAllyCiv(Civilization* value) {
    if (value != nullptr) {
        allyCivName_ = value->civID;
    } else {
        allyCivName_.reset();
    }
    allyCivCache_ = value;
}

bool Civilization::shouldHideCivCount() const {
    if (gameInfo == nullptr || !gameInfo->gameParameters.randomNumberOfPlayers) {
        return false;
    }
    int knownMajorCivs = 1;
    for (const auto* civ : getKnownCivs()) {
        if (civ != nullptr && civ->isMajorCiv) {
            ++knownMajorCivs;
        }
    }
    if (knownMajorCivs >= gameInfo->gameParameters.maxNumberOfPlayers) {
        return false;
    }
    if (hasUnique(models::ruleset::unique::UniqueType::OneTimeRevealEntireMap)) {
        return false;
    }
    return true;
}

CivilizationInfoPreview Civilization::asPreview() const {
    return CivilizationInfoPreview(*this);
}

std::optional<std::string> Civilization::getLastSeenImprovement(map::HexCoord position) const {
    if (isAI() || isSpectator) {
        return std::nullopt;
    }
    return lastSeenImprovement.get(hexToVec2(position));
}

void Civilization::setLastSeenImprovement(map::HexCoord position,
                                          const std::optional<std::string>& improvement) {
    if (isAI() || isSpectator) {
        return;
    }
    const gdx::Vector2 key = hexToVec2(position);
    if (!improvement.has_value()) {
        lastSeenImprovement.remove(key);
    } else {
        lastSeenImprovement.put(key, *improvement);
    }
}

// ============================================================================
// JSON serialization
// ============================================================================

nlohmann::json Civilization::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    if (playerType != PlayerType::AI) {
        j["playerType"] = PlayerTypeUtil::toJson(playerType);
    }
    if (!playerId.empty()) {
        j["playerId"] = playerId;
    }
    if (playerMinutesBeforeForceResign != 3 * 24 * 60) {
        j["playerMinutesBeforeForceResign"] = playerMinutesBeforeForceResign;
    }
    if (totalTurnTimeSeconds != 0) {
        j["totalTurnTimeSeconds"] = totalTurnTimeSeconds;
    }
    if (turnsPlayedAsHuman != 0) {
        j["turnsPlayedAsHuman"] = turnsPlayedAsHuman;
    }
    if (lastTurnProcessedWithVersion.has_value()) {
        j["lastTurnProcessedWithVersion"] = lastTurnProcessedWithVersion->toJson();
    }
    if (gold != 0) {
        j["gold"] = gold;
    }
    if (!civName.empty()) {
        j["civName"] = civName;
    }
    if (!civID.empty()) {
        j["civID"] = civID;
    }

    j["tech"] = tech.toJson();
    j["policies"] = policies.toJson();
    j["civConstructions"] = civConstructions.toJson();
    j["questManager"] = questManager.toJson();
    j["religionManager"] = religionManager.toJson();
    j["goldenAges"] = goldenAges.toJson();
    j["greatPeople"] = greatPeople.toJson();
    j["espionageManager"] = espionageManager.toJson();
    j["victoryManager"] = victoryManager.toJson();
    j["ruinsManager"] = ruinsManager.toJson();

    if (!diplomacy.empty()) {
        nlohmann::json dipObj = nlohmann::json::object();
        for (const auto& [key, dm] : diplomacy) {
            dipObj[key] = dm.toJson();
        }
        j["diplomacy"] = std::move(dipObj);
    }
    if (!proximity.empty()) {
        nlohmann::json proxObj = nlohmann::json::object();
        for (const auto& [key, prox] : proximity) {
            proxObj[key] = ProximityUtil::toJson(prox);
        }
        j["proximity"] = std::move(proxObj);
    }
    if (!popupAlerts.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& alert : popupAlerts) {
            arr.push_back(alert.toJson());
        }
        j["popupAlerts"] = std::move(arr);
    }
    if (allyCivName_.has_value()) {
        j["allyCivName"] = *allyCivName_;
    }
    if (!naturalWonders.empty()) {
        j["naturalWonders"] = naturalWonders;
    }
    if (!notifications.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& n : notifications) {
            arr.push_back(n.toJson());
        }
        j["notifications"] = std::move(arr);
    }
    if (notificationCountAtStartTurn.has_value()) {
        j["notificationCountAtStartTurn"] = *notificationCountAtStartTurn;
    }
    if (!notificationsLog.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& entry : notificationsLog) {
            arr.push_back(entry.toJson());
        }
        j["notificationsLog"] = std::move(arr);
    }
    if (!tradeRequests.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& req : tradeRequests) {
            arr.push_back(req.toJson());
        }
        j["tradeRequests"] = std::move(arr);
    }
    if (!flagsCountdown.empty()) {
        nlohmann::json flagsObj = nlohmann::json::object();
        for (const auto& [flag, count] : flagsCountdown) {
            flagsObj[flag] = count;
        }
        j["flagsCountdown"] = std::move(flagsObj);
    }
    if (!resourceStockpiles.empty()) {
        j["resourceStockpiles"] = resourceStockpiles.toJson();
    }
    if (!temporaryUniques.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& tu : temporaryUniques) {
            arr.push_back(tu.toJson());
        }
        j["temporaryUniques"] = std::move(arr);
    }
    if (!cities.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& cityPtr : cities) {
            if (cityPtr) {
                arr.push_back(cityPtr->toJson());
            }
        }
        j["cities"] = std::move(arr);
    }
    if (citiesCreated != 0) {
        j["citiesCreated"] = citiesCreated;
    }
    if (!disabledCityConstructions.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& name : disabledCityConstructions) {
            arr.push_back(name);
        }
        j["disabledCityConstructions"] = std::move(arr);
    }

    j["exploredRegion"] = exploredRegion.toJson();
    if (!lastSeenImprovement.empty()) {
        j["lastSeenImprovement"] = lastSeenImprovement.toJson();
    }
    if (hasEverOwnedOriginalCapital) {
        j["hasEverOwnedOriginalCapital"] = hasEverOwnedOriginalCapital;
    }
    if (!passableImpassables.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& name : passableImpassables) {
            arr.push_back(name);
        }
        j["passableImpassables"] = std::move(arr);
    }
    if (numMinorCivsAttacked != 0) {
        j["numMinorCivsAttacked"] = numMinorCivsAttacked;
    }
    if (totalCultureForContests != 0) {
        j["totalCultureForContests"] = totalCultureForContests;
    }
    if (totalFaithForContests != 0) {
        j["totalFaithForContests"] = totalFaithForContests;
    }
    if (!leaderTitle.empty()) {
        j["leaderTitle"] = leaderTitle;
    }
    if (!attacksSinceTurnStart.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& mem : attacksSinceTurnStart) {
            arr.push_back(mem.toJson());
        }
        j["attacksSinceTurnStart"] = std::move(arr);
    }
    if (hasMovedAutomatedUnits) {
        j["hasMovedAutomatedUnits"] = hasMovedAutomatedUnits;
    }
    if (!statsHistory.empty()) {
        j["statsHistory"] = statsHistory.toJson();
    }
    if (cityStatePersonality != diplomacy::CityStatePersonality::Neutral) {
        j["cityStatePersonality"] =
            diplomacy::CityStatePersonalityUtil::toJson(cityStatePersonality);
    }
    if (cityStateResource.has_value()) {
        j["cityStateResource"] = *cityStateResource;
    }
    if (cityStateUniqueUnit.has_value()) {
        j["cityStateUniqueUnit"] = *cityStateUniqueUnit;
    }

    return j;
}

void Civilization::loadFromJson(const nlohmann::json& j) {
    if (!j.is_object()) {
        return;
    }
    if (j.contains("playerType") && !j["playerType"].is_null()) {
        playerType = PlayerTypeUtil::fromJson(j["playerType"]);
    }
    if (j.contains("playerId") && j["playerId"].is_string()) {
        playerId = j["playerId"].get<std::string>();
    }
    if (j.contains("playerMinutesBeforeForceResign") &&
        j["playerMinutesBeforeForceResign"].is_number_integer()) {
        playerMinutesBeforeForceResign = j["playerMinutesBeforeForceResign"].get<int>();
    }
    if (j.contains("totalTurnTimeSeconds") && j["totalTurnTimeSeconds"].is_number_integer()) {
        totalTurnTimeSeconds = j["totalTurnTimeSeconds"].get<int>();
    }
    if (j.contains("turnsPlayedAsHuman") && j["turnsPlayedAsHuman"].is_number_integer()) {
        turnsPlayedAsHuman = j["turnsPlayedAsHuman"].get<int>();
    }
    if (j.contains("lastTurnProcessedWithVersion") &&
        !j["lastTurnProcessedWithVersion"].is_null()) {
        lastTurnProcessedWithVersion = Version::fromJson(j["lastTurnProcessedWithVersion"]);
    } else {
        lastTurnProcessedWithVersion.reset();
    }
    if (j.contains("gold") && j["gold"].is_number_integer()) {
        gold = j["gold"].get<int>();
    }
    if (j.contains("civName") && j["civName"].is_string()) {
        civName = j["civName"].get<std::string>();
    }
    if (j.contains("civID") && j["civID"].is_string()) {
        civID = j["civID"].get<std::string>();
    }
    if (j.contains("tech") && !j["tech"].is_null()) {
        tech = managers::TechManager::fromJson(j["tech"]);
    }
    if (j.contains("policies") && !j["policies"].is_null()) {
        policies = managers::PolicyManager::fromJson(j["policies"]);
    }
    if (j.contains("civConstructions") && !j["civConstructions"].is_null()) {
        civConstructions = CivConstructions::fromJson(j["civConstructions"]);
    }
    if (j.contains("questManager") && !j["questManager"].is_null()) {
        questManager = managers::quests::QuestManager::fromJson(j["questManager"]);
    }
    if (j.contains("religionManager") && !j["religionManager"].is_null()) {
        religionManager = managers::ReligionManager::fromJson(j["religionManager"]);
    }
    if (j.contains("goldenAges") && !j["goldenAges"].is_null()) {
        goldenAges = managers::GoldenAgeManager::fromJson(j["goldenAges"]);
    }
    if (j.contains("greatPeople") && !j["greatPeople"].is_null()) {
        greatPeople = managers::GreatPersonManager::fromJson(j["greatPeople"]);
    }
    if (j.contains("espionageManager") && !j["espionageManager"].is_null()) {
        espionageManager = managers::EspionageManager::fromJson(j["espionageManager"]);
    }
    if (j.contains("victoryManager") && !j["victoryManager"].is_null()) {
        victoryManager = managers::VictoryManager::fromJson(j["victoryManager"]);
    }
    if (j.contains("ruinsManager") && !j["ruinsManager"].is_null()) {
        ruinsManager = managers::RuinsManager::fromJson(j["ruinsManager"]);
    }

    diplomacy.clear();
    if (j.contains("diplomacy") && j["diplomacy"].is_object()) {
        for (const auto& [key, val] : j["diplomacy"].items()) {
            diplomacy.insertOrAssign(key, diplomacy::DiplomacyManager::fromJson(val));
        }
    }

    proximity.clear();
    if (j.contains("proximity") && j["proximity"].is_object()) {
        for (const auto& [key, val] : j["proximity"].items()) {
            proximity.insertOrAssign(key, ProximityUtil::fromJson(val));
        }
    }

    popupAlerts.clear();
    if (j.contains("popupAlerts") && j["popupAlerts"].is_array()) {
        popupAlerts.reserve(j["popupAlerts"].size());
        for (const auto& elem : j["popupAlerts"]) {
            popupAlerts.push_back(PopupAlert::fromJson(elem));
        }
    }

    if (j.contains("allyCivName") && j["allyCivName"].is_string()) {
        allyCivName_ = j["allyCivName"].get<std::string>();
    } else {
        allyCivName_.reset();
    }
    allyCivCache_ = nullptr;

    naturalWonders.clear();
    if (j.contains("naturalWonders") && j["naturalWonders"].is_array()) {
        for (const auto& elem : j["naturalWonders"]) {
            if (elem.is_string()) {
                naturalWonders.push_back(elem.get<std::string>());
            }
        }
    }

    notifications.clear();
    if (j.contains("notifications") && j["notifications"].is_array()) {
        notifications.reserve(j["notifications"].size());
        for (const auto& elem : j["notifications"]) {
            notifications.push_back(Notification::fromJson(elem));
        }
    }

    if (j.contains("notificationCountAtStartTurn") &&
        j["notificationCountAtStartTurn"].is_number_integer()) {
        notificationCountAtStartTurn = j["notificationCountAtStartTurn"].get<int>();
    } else {
        notificationCountAtStartTurn.reset();
    }

    notificationsLog.clear();
    if (j.contains("notificationsLog") && j["notificationsLog"].is_array()) {
        notificationsLog.reserve(j["notificationsLog"].size());
        for (const auto& elem : j["notificationsLog"]) {
            notificationsLog.push_back(NotificationsLog::fromJson(elem));
        }
    }

    tradeRequests.clear();
    if (j.contains("tradeRequests") && j["tradeRequests"].is_array()) {
        tradeRequests.reserve(j["tradeRequests"].size());
        for (const auto& elem : j["tradeRequests"]) {
            tradeRequests.push_back(trade::TradeRequest::fromJson(elem));
        }
    }

    flagsCountdown.clear();
    if (j.contains("flagsCountdown") && j["flagsCountdown"].is_object()) {
        for (const auto& [key, val] : j["flagsCountdown"].items()) {
            if (val.is_number_integer()) {
                flagsCountdown.insertOrAssign(key, val.get<int>());
            }
        }
    }

    if (j.contains("resourceStockpiles") && !j["resourceStockpiles"].is_null()) {
        resourceStockpiles = models::Counter<std::string>::fromJson(j["resourceStockpiles"]);
    } else {
        resourceStockpiles.clear();
    }

    temporaryUniques.clear();
    if (j.contains("temporaryUniques") && j["temporaryUniques"].is_array()) {
        temporaryUniques.reserve(j["temporaryUniques"].size());
        for (const auto& elem : j["temporaryUniques"]) {
            temporaryUniques.push_back(models::ruleset::unique::TemporaryUnique::fromJson(elem));
        }
    }

    cities.clear();
    if (j.contains("cities") && j["cities"].is_array()) {
        cities.reserve(j["cities"].size());
        for (const auto& elem : j["cities"]) {
            cities.push_back(city::City::fromJsonShared(elem));
        }
    }

    if (j.contains("citiesCreated") && j["citiesCreated"].is_number_integer()) {
        citiesCreated = j["citiesCreated"].get<int>();
    }

    disabledCityConstructions.clear();
    if (j.contains("disabledCityConstructions") && j["disabledCityConstructions"].is_array()) {
        for (const auto& elem : j["disabledCityConstructions"]) {
            if (elem.is_string()) {
                disabledCityConstructions.insert(elem.get<std::string>());
            }
        }
    }

    if (j.contains("exploredRegion") && !j["exploredRegion"].is_null()) {
        exploredRegion = ExploredRegion::fromJson(j["exploredRegion"]);
    }

    if (j.contains("lastSeenImprovement") && !j["lastSeenImprovement"].is_null()) {
        lastSeenImprovement = json::LastSeenImprovement::fromJson(j["lastSeenImprovement"]);
    } else {
        lastSeenImprovement.clear();
    }

    if (j.contains("hasEverOwnedOriginalCapital") &&
        j["hasEverOwnedOriginalCapital"].is_boolean()) {
        hasEverOwnedOriginalCapital = j["hasEverOwnedOriginalCapital"].get<bool>();
    }

    passableImpassables.clear();
    if (j.contains("passableImpassables") && j["passableImpassables"].is_array()) {
        for (const auto& elem : j["passableImpassables"]) {
            if (elem.is_string()) {
                passableImpassables.insert(elem.get<std::string>());
            }
        }
    }

    if (j.contains("numMinorCivsAttacked") && j["numMinorCivsAttacked"].is_number_integer()) {
        numMinorCivsAttacked = j["numMinorCivsAttacked"].get<int>();
    }
    if (j.contains("totalCultureForContests") && j["totalCultureForContests"].is_number_integer()) {
        totalCultureForContests = j["totalCultureForContests"].get<int>();
    }
    if (j.contains("totalFaithForContests") && j["totalFaithForContests"].is_number_integer()) {
        totalFaithForContests = j["totalFaithForContests"].get<int>();
    }
    if (j.contains("leaderTitle") && j["leaderTitle"].is_string()) {
        leaderTitle = j["leaderTitle"].get<std::string>();
    }

    attacksSinceTurnStart.clear();
    if (j.contains("attacksSinceTurnStart") && j["attacksSinceTurnStart"].is_array()) {
        attacksSinceTurnStart.reserve(j["attacksSinceTurnStart"].size());
        for (const auto& elem : j["attacksSinceTurnStart"]) {
            attacksSinceTurnStart.push_back(HistoricalAttackMemory::fromJson(elem));
        }
    }

    if (j.contains("hasMovedAutomatedUnits") && j["hasMovedAutomatedUnits"].is_boolean()) {
        hasMovedAutomatedUnits = j["hasMovedAutomatedUnits"].get<bool>();
    }
    if (j.contains("statsHistory") && !j["statsHistory"].is_null()) {
        statsHistory = CivRankingHistory::fromJson(j["statsHistory"]);
    }
    if (j.contains("cityStatePersonality") && !j["cityStatePersonality"].is_null()) {
        cityStatePersonality =
            diplomacy::CityStatePersonalityUtil::fromJson(j["cityStatePersonality"]);
    }
    if (j.contains("cityStateResource") && j["cityStateResource"].is_string()) {
        cityStateResource = j["cityStateResource"].get<std::string>();
    } else {
        cityStateResource.reset();
    }
    if (j.contains("cityStateUniqueUnit") && j["cityStateUniqueUnit"].is_string()) {
        cityStateUniqueUnit = j["cityStateUniqueUnit"].get<std::string>();
    } else {
        cityStateUniqueUnit.reset();
    }
}

Civilization Civilization::fromJson(const nlohmann::json& j) {
    Civilization civ;
    civ.loadFromJson(j);
    return civ;
}

std::shared_ptr<Civilization> Civilization::fromJsonShared(const nlohmann::json& j) {
    auto civ = std::make_shared<Civilization>();
    civ->loadFromJson(j);
    return civ;
}

void to_json(nlohmann::json& j, const Civilization& civ) {
    j = civ.toJson();
}

void from_json(const nlohmann::json& j, Civilization& civ) {
    civ = Civilization::fromJson(j);
}

// ============================================================================
// RuntimeHooks
// ============================================================================

void Civilization::registerRuntimeHooks() {
    GameInfo::registerRuntimeHooks();
}

void Civilization::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(civHooksMutex());
    civHooksStorage() = std::move(hooks);
}

Civilization::RuntimeHooks Civilization::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(civHooksMutex());
    return civHooksStorage();
}

void Civilization::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(civHooksMutex());
    civHooksStorage() = RuntimeHooks{};
}

// ============================================================================
// CivilizationInfoPreview
// ============================================================================

CivilizationInfoPreview::CivilizationInfoPreview(const Civilization& civilization)
    : civName(civilization.civName),
      civID(civilization.civID),
      playerType(civilization.playerType),
      playerId(civilization.playerId),
      playerMinutesBeforeForceResign(civilization.playerMinutesBeforeForceResign),
      totalTurnTimeSeconds(civilization.totalTurnTimeSeconds),
      turnsPlayedAsHuman(civilization.turnsPlayedAsHuman),
      isAlive(civilization.isAlive()) {}

nlohmann::json CivilizationInfoPreview::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!civName.empty()) {
        j["civName"] = civName;
    }
    if (!civID.empty()) {
        j["civID"] = civID;
    }
    if (playerType != PlayerType::AI) {
        j["playerType"] = PlayerTypeUtil::toJson(playerType);
    }
    if (!playerId.empty()) {
        j["playerId"] = playerId;
    }
    if (playerMinutesBeforeForceResign != 60 * 24 * 3) {
        j["playerMinutesBeforeForceResign"] = playerMinutesBeforeForceResign;
    }
    if (totalTurnTimeSeconds != 0) {
        j["totalTurnTimeSeconds"] = totalTurnTimeSeconds;
    }
    if (turnsPlayedAsHuman != 0) {
        j["turnsPlayedAsHuman"] = turnsPlayedAsHuman;
    }
    if (isAlive.has_value()) {
        j["isAlive"] = *isAlive;
    }
    return j;
}

CivilizationInfoPreview CivilizationInfoPreview::fromJson(const nlohmann::json& j) {
    CivilizationInfoPreview preview;
    if (!j.is_object()) {
        return preview;
    }
    if (j.contains("civName") && j["civName"].is_string()) {
        preview.civName = j["civName"].get<std::string>();
    }
    if (j.contains("civID") && j["civID"].is_string()) {
        preview.civID = j["civID"].get<std::string>();
    }
    if (j.contains("playerType") && !j["playerType"].is_null()) {
        preview.playerType = PlayerTypeUtil::fromJson(j["playerType"]);
    }
    if (j.contains("playerId") && j["playerId"].is_string()) {
        preview.playerId = j["playerId"].get<std::string>();
    }
    if (j.contains("playerMinutesBeforeForceResign") &&
        j["playerMinutesBeforeForceResign"].is_number_integer()) {
        preview.playerMinutesBeforeForceResign = j["playerMinutesBeforeForceResign"].get<int>();
    }
    if (j.contains("totalTurnTimeSeconds") && j["totalTurnTimeSeconds"].is_number_integer()) {
        preview.totalTurnTimeSeconds = j["totalTurnTimeSeconds"].get<int>();
    }
    if (j.contains("turnsPlayedAsHuman") && j["turnsPlayedAsHuman"].is_number_integer()) {
        preview.turnsPlayedAsHuman = j["turnsPlayedAsHuman"].get<int>();
    }
    if (j.contains("isAlive") && j["isAlive"].is_boolean()) {
        preview.isAlive = j["isAlive"].get<bool>();
    }
    return preview;
}

void to_json(nlohmann::json& j, const CivilizationInfoPreview& preview) {
    j = preview.toJson();
}

void from_json(const nlohmann::json& j, CivilizationInfoPreview& preview) {
    preview = CivilizationInfoPreview::fromJson(j);
}

} // namespace unciv::logic::civilization
