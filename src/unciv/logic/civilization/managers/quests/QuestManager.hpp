#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/diplomacy/CityStatePersonality.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/civilization/managers/quests/AssignedQuest.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/ruleset/Quest.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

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

namespace unciv::logic::civilization::managers::quests {

/**
 * Ordinal-compatible proximity classification mirroring `com.unciv.logic.civilization.Proximity`
 * without introducing a circular dependency or ODR conflict with `Civilization.hpp`.
 */
enum class QuestProximity : int {
    None = 0, // ie no cities
    Neighbors = 1,
    Close = 2,
    Far = 3,
    Distant = 4
};

inline constexpr std::size_t QUEST_PROXIMITY_COUNT = 5;

const std::string& questProximityName(QuestProximity proximity);
int questProximityOrdinal(QuestProximity proximity) noexcept;
QuestProximity questProximityValueOf(std::string_view name);
std::optional<QuestProximity> questProximitySafeValueOf(std::string_view name);

/**
 * Manages global quests, individual quests, barbarian-invasion assistance calls,
 * and war-with-major pseudo-quests dispatched by a City-State [Civilization].
 *
 * Mirrors `com.unciv.logic.civilization.managers.quests.QuestManager : IsPartOfGameInfoSerialization` 1:1.
 */
class QuestManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Alias for ergonomic use in quest hooks and callers. */
    using Proximity = QuestProximity;

    // --- Companion constants mirroring `QuestManager.Companion` ---

    static constexpr int UNSET = -1;

    static constexpr int GLOBAL_QUEST_FIRST_POSSIBLE_TURN = 30;
    static constexpr int INDIVIDUAL_QUEST_FIRST_POSSIBLE_TURN = 30;

    static constexpr int GLOBAL_QUEST_FIRST_POSSIBLE_TURN_RAND = 20;
    static constexpr int INDIVIDUAL_QUEST_FIRST_POSSIBLE_TURN_RAND = 20;

    static constexpr int GLOBAL_QUEST_MIN_TURNS_BETWEEN = 40;
    static constexpr int INDIVIDUAL_QUEST_MIN_TURNS_BETWEEN = 20;

    static constexpr int GLOBAL_QUEST_RAND_TURNS_BETWEEN = 25;
    static constexpr int INDIVIDUAL_QUEST_RAND_TURNS_BETWEEN = 25;

    static constexpr int GLOBAL_QUEST_MAX_ACTIVE = 1;
    static constexpr int INDIVIDUAL_QUEST_MAX_ACTIVE = 2;

    /**
     * Central runtime callbacks decoupling `QuestManager`, `AssignedQuest`,
     * `QuestTargetHelpers`, `QuestImplementation`, and `IQuestImplementation` from
     * complete higher-layer definitions (`Civilization`, `GameInfo`, `DiplomacyManager`,
     * `CityStateFunctions`, `GUI`) so header dependencies stay strictly acyclic.
     *
     * Overlapping callbacks automatically fall back to lower-layer registries
     * (`City::RuntimeHooks`, `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`,
     * `UnitManager::RuntimeHooks`, `TechManager::RuntimeHooks`,
     * `GreatPersonManager::RuntimeHooks`, `ReligionManager::RuntimeHooks`,
     * `EspionageManager::RuntimeHooks`, `VictoryManager::RuntimeHooks`,
     * `PopupAlert::RuntimeHooks`, `NotificationAction::RuntimeHooks`,
     * `Religion::RuntimeHooks`, `Building::RuntimeHooks`, `BaseUnit::RuntimeHooks`,
     * `CityReligionManager::RuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, `GameContext::RuntimeHooks`) when unset here.
     */
    struct RuntimeHooks {
        // --- GUI ---
        /** Mirrors `GUI.resetToWorldScreen()`. */
        std::function<void()> guiResetToWorldScreen;

        /** Mirrors `GUI.getMap().setCenterPosition(position, selectUnit = selectUnit)`. */
        std::function<void(const map::HexCoord& position, bool selectUnit)> guiMapSetCenterPosition;

        // --- GameInfo ---
        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;

        /** Mirrors `gameInfo.turns`. */
        std::function<int(const GameInfo&)> getGameInfoTurns;

        /** Mirrors `&gameInfo.speed`. */
        std::function<const models::ruleset::Speed*(const GameInfo&)> getGameInfoSpeed;

        /** Mirrors `gameInfo.speed.modifier`. */
        std::function<float(const GameInfo&)> getGameInfoSpeedModifier;

        /** Mirrors `&gameInfo.tileMap`. */
        std::function<map::TileMap*(const GameInfo&)> getGameInfoTileMap;

        /** Mirrors `gameInfo.isReligionEnabled()`. */
        std::function<bool(const GameInfo&)> isGameInfoReligionEnabled;

        /** Mirrors `gameInfo.getCivilization(civID)`. */
        std::function<Civilization*(const GameInfo&, const std::string& civId)>
            getGameInfoCivilization;

        /** Mirrors `gameInfo.getCivilizationOrNull(civID)`. */
        std::function<Civilization*(const GameInfo&, const std::string& civId)>
            getGameInfoCivilizationOrNull;

        /** Mirrors `gameInfo.civilizations`. */
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoCivilizations;

        /** Mirrors `gameInfo.getAliveCityStates()`. */
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoAliveCityStates;

        /** Mirrors `gameInfo.getAliveMajorCivs()`. */
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoAliveMajorCivs;

        /** Mirrors `gameInfo.getCities()`. */
        std::function<std::vector<city::City*>(const GameInfo&)> getGameInfoCities;

        /** Mirrors `gameInfo.religions.values`. */
        std::function<std::vector<models::Religion*>(const GameInfo&)> getGameInfoReligions;

        /** Mirrors `gameInfo.religions[religionName]`. */
        std::function<const models::Religion*(const GameInfo&, const std::string& religionName)>
            getGameInfoReligionByName;

        // --- Civilization ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `civ.civID`. */
        std::function<std::string(const Civilization&)> getCivId;

        /** Mirrors `civ.civName`. */
        std::function<std::string(const Civilization&)> getCivName;

        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `&civ.nation`. */
        std::function<const models::ruleset::nation::Nation*(const Civilization&)> getCivNation;

        /** Mirrors `civ.playerType`. */
        std::function<PlayerType(const Civilization&)> getCivPlayerType;

        /** Mirrors `civ.isDefeated()`. */
        std::function<bool(const Civilization&)> isCivDefeated;

        /** Mirrors `civ.isAlive()`. */
        std::function<bool(const Civilization&)> isCivAlive;

        /** Mirrors `civ.isMajorCiv`. */
        std::function<bool(const Civilization&)> isCivMajor;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const Civilization&)> isCivCityState;

        /** Mirrors `civ.knows(otherCiv)`. */
        std::function<bool(const Civilization&, const Civilization&)> civKnowsCiv;

        /** Mirrors `civ.isAtWarWith(otherCiv)`. */
        std::function<bool(const Civilization&, const Civilization&)> isCivAtWarWith;

        /** Mirrors `civ.getKnownCivs()`. */
        std::function<std::vector<Civilization*>(const Civilization&)> getCivKnownCivs;

        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `civ.getCapital(firstCityIfNoCapital)`. */
        std::function<city::City*(const Civilization&, bool firstCityIfNoCapital)> getCivCapital;

        /** Mirrors `civ.isCapitalConnectedToCity(city)`. */
        std::function<bool(const Civilization&, const city::City&)> isCivCapitalConnectedToCity;

        /** Mirrors `civ.detailedCivResources`. */
        std::function<models::ruleset::tile::ResourceSupplyList(const Civilization&)>
            getCivDetailedResources;

        /** Mirrors `civ.canSeeResource(resource)`. */
        std::function<bool(const Civilization&, const models::ruleset::tile::TileResource*)>
            canCivSeeResource;

        /** Mirrors `civ.naturalWonders`. */
        std::function<std::vector<std::string>(const Civilization&)> getCivNaturalWonders;

        /** Mirrors `civ.hasMetCivTerritory(otherCiv)`. */
        std::function<bool(const Civilization&, const Civilization&)> civHasMetCivTerritory;

        /** Mirrors `civ.proximity[otherCivId]`, returning `std::nullopt` if absent. */
        std::function<std::optional<QuestProximity>(const Civilization&,
                                                    const std::string& otherCivId)>
            getCivProximity;

        /** Mirrors `civ.cityStatePersonality`. */
        std::function<diplomacy::CityStatePersonality(const Civilization&)>
            getCivCityStatePersonality;

        /** Mirrors `&civ.cityStateType`. */
        std::function<const models::ruleset::nation::CityStateType*(const Civilization&)>
            getCivCityStateType;

        /** Optional direct override mirroring `civ.cityStateType.name`. */
        std::function<std::string(const Civilization&)> getCivCityStateTypeName;

        /** Mirrors `civ.totalCultureForContests`. */
        std::function<int(const Civilization&)> getCivTotalCultureForContests;

        /** Mirrors `civ.totalFaithForContests`. */
        std::function<int(const Civilization&)> getCivTotalFaithForContests;

        /** Mirrors `&civ.tech`. */
        std::function<const TechManager*(const Civilization&)> getCivTechManager;

        /** Mirrors `civ.tech.isResearched(construction)`. */
        std::function<bool(const Civilization&, const models::ruleset::INonPerpetualConstruction&)>
            isCivConstructionResearched;

        /** Mirrors `civ.tech.isResearched(techName)`. */
        std::function<bool(const Civilization&, std::string_view techName)> isCivTechResearched;

        /** Mirrors `civ.tech.getNumberOfTechsResearched()`. */
        std::function<int(const Civilization&)> getCivNumberOfTechsResearched;

        /** Mirrors `&civ.units`. */
        std::function<const UnitManager*(const Civilization&)> getCivUnitManager;

        /** Mirrors `civ.units.getCivUnits()`. */
        std::function<std::vector<map::mapunit::MapUnit*>(const Civilization&)> getCivUnits;

        /** Mirrors `civ.units.getCivGreatPeople()`. */
        std::function<std::vector<map::mapunit::MapUnit*>(const Civilization&)>
            getCivGreatPeopleUnits;

        /** Mirrors `&civ.greatPeople`. */
        std::function<const GreatPersonManager*(const Civilization&)> getCivGreatPersonManager;

        /** Mirrors `civ.greatPeople.getGreatPeople()`. */
        std::function<std::vector<const models::ruleset::unit::BaseUnit*>(const Civilization&)>
            getCivGreatPeopleTypes;

        /** Mirrors `civ.getTurnsTillCallForBarbHelp()`. */
        std::function<std::optional<int>(const Civilization&)> getCivTurnsTillCallForBarbHelp;

        /** Mirrors `civ.addFlag(flag, count)`. */
        std::function<void(Civilization&, const std::string& flagName, int count)> addCivFlag;

        /** Mirrors `civ.addNotification(text, actions, category, *icons)`. */
        std::function<void(Civilization&,
                           const std::string& text,
                           const std::vector<std::shared_ptr<NotificationAction>>& actions,
                           NotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivNotification;

        // --- Diplomacy & CityStateFunctions ---
        /** Mirrors `civ.diplomacy.values`. */
        std::function<std::vector<diplomacy::DiplomacyManager*>(const Civilization&)>
            getCivDiplomacyManagers;

        /** Mirrors `civ.getDiplomacyManager(otherCiv)`. */
        std::function<diplomacy::DiplomacyManager*(const Civilization&, const Civilization&)>
            getCivDiplomacyManager;

        /** Mirrors `civ.getDiplomacyManager(civID)`. */
        std::function<diplomacy::DiplomacyManager*(const Civilization&,
                                                   const std::string& otherCivId)>
            getCivDiplomacyManagerById;

        /** Mirrors `diplomacyManager.state`. */
        std::function<models::ruleset::unique::GameContext(const diplomacy::DiplomacyManager&)>
            getDiplomacyState;

        /** Mirrors `diplomacyManager.otherCivName`. */
        std::function<std::string(const diplomacy::DiplomacyManager&)> getDiplomacyOtherCivName;

        /** Mirrors `diplomacyManager.diplomaticStatus`. */
        std::function<diplomacy::DiplomaticStatus(const diplomacy::DiplomacyManager&)>
            getDiplomacyStatus;

        /** Mirrors `diplomacyManager.hasFlag(DiplomacyFlags.<flagName>)`. */
        std::function<bool(const diplomacy::DiplomacyManager&, std::string_view flagName)>
            diplomacyHasFlag;

        /** Mirrors `diplomacyManager.getFlag(DiplomacyFlags.<flagName>)`. */
        std::function<int(const diplomacy::DiplomacyManager&, std::string_view flagName)>
            diplomacyGetFlag;

        /** Mirrors `diplomacyManager.addInfluence(amount)`. */
        std::function<void(diplomacy::DiplomacyManager&, float amount)> addDiplomacyInfluence;

        /** Mirrors `civ.cityStateFunctions.getProtectorCivs()`. */
        std::function<std::vector<Civilization*>(const Civilization&)> getCityStateProtectorCivs;

        /** Mirrors `civ.cityStateFunctions.getNumThreateningBarbarians()`. */
        std::function<int(const Civilization&)> getCityStateNumThreateningBarbarians;
    };

    // --- Lifecycle ---

    QuestManager() = default;
    QuestManager(const QuestManager&) = default;
    QuestManager& operator=(const QuestManager&) = default;
    QuestManager(QuestManager&&) noexcept = default;
    QuestManager& operator=(QuestManager&&) noexcept = default;
    ~QuestManager() = default;

    bool isCivInitialized() const noexcept { return civ_ != nullptr; }
    Civilization& getCiv();
    const Civilization& getCiv() const;
    Civilization* getCivPtr() const noexcept { return civ_; }

    /** Deep-clones all serialized fields without copying transient references. */
    QuestManager clone() const;

    /** Binds owning [civ] and initializes transients on every quest in [assignedQuests]. */
    void setTransients(Civilization& civRef);
    void setTransients(Civilization* civPtr);

    /** Debug visualization only. Mirrors `override fun toString()`. */
    std::string toString() const;

    // --- Public API mirroring `QuestManager.kt` ---

    /** Returns `true` if `civ` has active quests for [challenger]. */
    bool haveQuestsFor(const Civilization& challenger) const;

    /** Access all assigned Quests for [civName]. */
    std::vector<const AssignedQuest*> getAssignedQuestsFor(std::string_view civName) const;

    /** Access all assigned Quests for [targetCiv]. */
    std::vector<const AssignedQuest*> getAssignedQuestsFor(const Civilization& targetCiv) const;

    /** Returns `true` if `civ` has asked anyone to conquer [target]. */
    bool wantsDead(std::string_view target) const;

    /**
     * Returns the influence multiplier for [donor] from an Investment quest that `civ` might have
     * (assumes only one), or `1.0f` if none is active.
     */
    float getInvestmentMultiplier(const Civilization& donor) const;

    /** Processes quest countdowns, completions, expirations, new quest starts, and invasions. */
    void endTurn();

    /** Evaluates all active individual quests and removes completed, obsolete, or expired ones. */
    void handleIndividualQuests();

    /** Removes all quests for [targetCiv] without side effects, for console `civ remove`. */
    void removeQuestsFor(const Civilization& targetCiv);

    /** Notifies and removes any assigned quest that has become obsolete. */
    void handleObsoleteGlobalQuests();

    /** Assigns [quest] to each civilization in [assignees], storing data and notifying them. */
    void assignNewQuest(const models::ruleset::Quest& quest,
                        const std::vector<Civilization*>& assignees);

    /** Returns `true` if `civ` can assign a quest to [challenger]. */
    bool canAssignAQuestTo(const Civilization& challenger) const;

    /**
     * Returns a formatted competition-status string showing current leader(s) and, if not
     * leading, the inquiring assignee's own score.
     */
    std::string getScoreStringForGlobalQuest(const AssignedQuest& inquiringAssignedQuest) const;

    /**
     * Gets notified that a barbarian camp at [location] has been cleared by [civInfo].
     * Rewards [civInfo] if assigned the matching quest and removes all matching global quests.
     */
    void barbarianCampCleared(Civilization& civInfo, const map::HexCoord& location);

    /** Gets notified that [cityState] was just conquered by [attacker]. */
    void cityStateConquered(const Civilization& cityState, const Civilization& attacker);

    /** Gets notified that [cityState] was just bullied by [bully]. */
    void cityStateBullied(const Civilization& cityState, Civilization& bully);

    /** Gets notified when `civ` is attacked, starting the war-with-major pseudo-quest. */
    void wasAttackedBy(const Civilization& attacker);

    /** Gets notified when [killed]'s military unit was killed by [killer]. */
    void militaryUnitKilledBy(Civilization& killer, const Civilization& killed);

    /** Called when a major civ meets the City-State for the first time. */
    void justMet(Civilization& otherCiv);

    bool isWarWithMajorActive(const Civilization& target) const;
    int unitsToKill(const Civilization& target) const;
    int unitsKilledSoFar(const Civilization& target, const Civilization& viewingCiv) const;

    /** Gets notified when given gold by [donorCiv]. */
    void receivedGoldGift(const Civilization& donorCiv);

    // --- Read-only state accessors (for diagnostics, UI, and tests) ---

    const std::vector<AssignedQuest>& getAssignedQuests() const noexcept { return assignedQuests_; }
    int getGlobalQuestCountdown() const noexcept { return globalQuestCountdown_; }
    const gdx::OrderedMap<std::string, int>& getIndividualQuestCountdown() const noexcept {
        return individualQuestCountdown_;
    }
    const gdx::OrderedMap<std::string, int>& getUnitsToKillForCiv() const noexcept {
        return unitsToKillForCiv_;
    }
    const gdx::OrderedMap<std::string, gdx::OrderedMap<std::string, int>>&
    getUnitsKilledFromCiv() const noexcept {
        return unitsKilledFromCiv_;
    }

    // --- Equality & JSON serialization ---

    bool equals(const QuestManager& other) const;
    bool operator==(const QuestManager& other) const { return equals(other); }
    bool operator!=(const QuestManager& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static QuestManager fromJson(const nlohmann::json& j);

    // --- Runtime hook management ---

    /**
     * Registers quest-logic callbacks (`QuestImplementation::registerRuntimeHooks()`) into
     * `models::ruleset::QuestNameUtil::RuntimeHooks`.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /**
     * Evaluates a contest-type global quest into tied [winners], [losers], and [maxScore].
     * Mirrors `private inner class WinnersAndLosers(questName: QuestName)` 1:1.
     */
    class WinnersAndLosers {
    public:
        std::vector<AssignedQuest> winners;
        std::vector<AssignedQuest> losers;

        WinnersAndLosers(const QuestManager& manager, models::ruleset::QuestName questName);

        int getMaxScore() const noexcept { return maxScore_; }
        int maxScore() const noexcept { return maxScore_; }

    private:
        int maxScore_ = -1;
    };

    const models::ruleset::Ruleset& getRuleset() const;
    GameInfo& requireGameInfo() const;

    void addQuestNotification(
        Civilization& recipient,
        const std::string& text,
        const std::vector<std::shared_ptr<NotificationAction>>& actions) const;
    void addDiplomacyNotification(Civilization& recipient, const std::string& text) const;
    void addQuestNotificationAtCapital(Civilization& recipient, const std::string& text) const;
    void addQuestNotificationAtLocation(Civilization& recipient,
                                        const std::string& text,
                                        const std::optional<map::HexCoord>& location) const;

    std::vector<const AssignedQuest*> getAssignedQuestsOfName(
        models::ruleset::QuestName questName) const;

    void decrementQuestCountdowns();
    void seedGlobalQuestCountdown();
    void seedIndividualQuestsCountdowns();
    void seedIndividualQuestsCountdown(const Civilization& challenger);

    std::vector<const models::ruleset::Quest*> getQuests(
        const std::function<bool(const models::ruleset::Quest&)>& predicate) const;

    void tryStartNewGlobalQuest();
    void tryStartNewIndividualQuests();
    void tryBarbarianInvasion();
    void handleGlobalQuests();
    void handleGlobalQuest(models::ruleset::QuestName questName);
    bool handleIndividualQuest(const AssignedQuest& assignedQuest);

    bool isQuestValid(const models::ruleset::Quest& quest, const Civilization& challenger) const;
    bool isComplete(const AssignedQuest& assignedQuest) const;
    bool isObsolete(const AssignedQuest& assignedQuest) const;

    void giveReward(const AssignedQuest& assignedQuest);
    void notifyExpired(const AssignedQuest& assignedQuest,
                       const std::vector<AssignedQuest>& winners = {});

    int getScoreForQuest(const AssignedQuest& assignedQuest) const;

    void notifyAskForAssistance(Civilization& assignee,
                                const std::string& attackerName,
                                int unitsToKillCount,
                                const std::optional<map::HexCoord>& location) const;

    void tryEndWarWithMajorQuests();
    void endWarWithMajorQuest(const Civilization& attacker);

    float getQuestWeight(const std::string& questName) const;

    // --- Serialized fields ---

    /** List of active quests, both global and individual ones. */
    std::vector<AssignedQuest> assignedQuests_;

    /** Number of turns left before starting a new global quest. */
    int globalQuestCountdown_ = UNSET;

    /** Number of turns left before this city-state can start a new individual quest (key: major civID). */
    gdx::OrderedMap<std::string, int> individualQuestCountdown_;

    /** Target number of units to kill for this war, for war-with-major pseudo-quest. */
    gdx::OrderedMap<std::string, int> unitsToKillForCiv_;

    /** For this attacker, number of units killed by each civ. */
    gdx::OrderedMap<std::string, gdx::OrderedMap<std::string, int>> unitsKilledFromCiv_;

    // --- Transient fields ---

    /** Civilization object holding and dispatching quests. */
    Civilization* civ_ = nullptr;
};

std::ostream& operator<<(std::ostream& os, const QuestManager& manager);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const QuestManager& manager);
void from_json(const nlohmann::json& j, QuestManager& manager);

} // namespace unciv::logic::civilization::managers::quests
