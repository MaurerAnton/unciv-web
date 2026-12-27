#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models {

class Spy;

/**
 * Current assignment / mission state of a [Spy].
 *
 * Mirrors `com.unciv.models.SpyAction` 1:1 in exact declaration order.
 */
enum class SpyAction {
    None,
    Moving,
    EstablishNetwork,
    Surveillance,
    StealingTech,
    RiggingElections,
    Coup,
    CounterIntelligence,
    Dead
};

inline constexpr std::size_t SPY_ACTION_COUNT = 9;

/** Static metadata describing a [SpyAction] enumerator. */
struct SpyActionMetadata {
    SpyAction action;
    /** Canonical Kotlin enum constant name (e.g. `"EstablishNetwork"`). */
    std::string name;
    /** Untranslated UI display string (e.g. `"Establishing Network"`). */
    std::string displayString;
    bool hasCountdownTurns;
    bool showTurns;
    bool isSetUp;
    bool defaultIsDoingWork;
};

/**
 * Companion utilities, metadata accessors, and JSON helpers for [SpyAction].
 */
class SpyActionUtil {
public:
    static const std::array<SpyAction, SPY_ACTION_COUNT>& entries();
    static const std::array<SpyAction, SPY_ACTION_COUNT>& values();
    static const SpyActionMetadata& metadata(SpyAction action);

    static const std::string& name(SpyAction action);
    static const std::string& displayString(SpyAction action);
    static bool hasCountdownTurns(SpyAction action);
    static bool showTurns(SpyAction action);
    static bool isSetUp(SpyAction action);
    static bool isDoingWork(SpyAction action, const Spy& spy);
    static int ordinal(SpyAction action);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static SpyAction valueOf(std::string_view enumName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<SpyAction> safeValueOf(std::string_view enumName);

    /** Case-insensitive lookup by `displayString`, returning `std::nullopt` if absent. */
    static std::optional<SpyAction> fromDisplayString(std::string_view displayStr);

    static bool isValid(std::string_view enumName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(SpyAction action);
    static SpyAction fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models` for ergonomic ADL access.
const SpyActionMetadata& spyActionMetadata(SpyAction action);
const std::string& spyActionName(SpyAction action);
const std::string& spyActionDisplayString(SpyAction action);
bool spyActionHasCountdownTurns(SpyAction action);
bool spyActionShowTurns(SpyAction action);
bool spyActionIsSetUp(SpyAction action);
bool spyActionIsDoingWork(SpyAction action, const Spy& spy);
SpyAction spyActionValueOf(std::string_view enumName);
std::optional<SpyAction> spyActionSafeValueOf(std::string_view enumName);

std::ostream& operator<<(std::ostream& os, SpyAction action);
void to_json(nlohmann::json& j, SpyAction action);
void from_json(const nlohmann::json& j, SpyAction& action);

/**
 * Espionage agent owned by a [Civilization], capable of surveillance, stealing technology,
 * rigging city-state elections, staging coups, and counter-intelligence.
 *
 * Mirrors `com.unciv.models.Spy : IsPartOfGameInfoSerialization` 1:1.
 */
class Spy {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Civ V GlobalDefines ESPIONAGE_COUP_OTHER_PLAYERS_INFLUENCE_DROP. */
    static constexpr float COUP_OTHERS_INFLUENCE_DROP = 20.0f;

    /** Civ V CvPlayerEspionage::AttemptCoup: a failed plotter's influence becomes -10. */
    static constexpr float COUP_FAILURE_INFLUENCE = -10.0f;

    /** Result of checking whether this spy can currently steal technology in its stationed city. */
    enum class CanStealTech {
        Yes,
        NoTechsToSteal,
        NoScienceInCity
    };

    /**
     * Optional runtime callbacks decoupling `Spy` from complete higher-layer definitions
     * (`GameInfo`, `Civilization`, `EspionageManager`, `DiplomacyManager`, `City`,
     * `CityStats`, `CityStateFunctions`, `Notification`) so header dependencies remain acyclic.
     *
     * Callbacks overlapping with lower-layer registries (`Tile::RuntimeHooks`,
     * `MapUnit::RuntimeHooks`, `Conditionals::RuntimeHooks`, `UniqueTriggerActivation::RuntimeHooks`,
     * `UnitActionRuntimeHooks`, `Building::RuntimeHooks`, `GameContext::RuntimeHooks`)
     * automatically fall back to those registries when left unset here.
     */
    struct RuntimeHooks {
        // --- GameInfo, TileMap & Speed ---
        std::function<const ruleset::Ruleset*(const logic::GameInfo&)> getGameInfoRuleset;
        std::function<logic::map::TileMap*(const logic::GameInfo&)> getGameInfoTileMap;
        std::function<int(const logic::GameInfo&)> getGameInfoTurns;
        std::function<float(const logic::GameInfo&)> getGameInfoSpeedScienceCostModifier;
        /** Optional direct fallback mirroring `gameInfo.tileMap[location].getCity()`. */
        std::function<logic::city::City*(const logic::GameInfo&, const logic::map::HexCoord&)>
            getCityAtLocation;

        // --- Civilization & Tech ---
        std::function<logic::GameInfo*(const logic::civilization::Civilization&)> getCivGameInfo;
        std::function<std::string(const logic::civilization::Civilization&)> getCivId;
        std::function<std::string(const logic::civilization::Civilization&)> getCivName;
        std::function<ruleset::unique::GameContext(const logic::civilization::Civilization&)>
            getCivState;
        std::function<bool(const logic::civilization::Civilization&)> isCivMajor;
        std::function<bool(const logic::civilization::Civilization&)> isCivCityState;
        std::function<bool(const logic::civilization::Civilization&,
                           const logic::civilization::Civilization&)>
            isCivAtWarWith;
        std::function<logic::civilization::Civilization*(
            const logic::civilization::Civilization&)>
            getCivAllyCiv;
        std::function<std::vector<logic::civilization::Civilization*>(
            const logic::civilization::Civilization&)>
            getCivKnownCivs;
        std::function<std::vector<logic::civilization::Civilization*>(
            const logic::civilization::Civilization&)>
            getCivKnownCivsWithSpectators;
        std::function<std::optional<int>(const logic::civilization::Civilization&,
                                         const std::string& flagName)>
            getCivFlagCountdown;
        std::function<int(const logic::civilization::Civilization&)> getCivResearchedTechCount;
        std::function<void(logic::civilization::Civilization&, const std::string& techName)>
            addCivTechnology;
        std::function<void(
            const logic::civilization::Civilization&,
            ruleset::unique::UniqueType,
            const ruleset::unique::GameContext&,
            const std::function<void(const ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;
        std::function<std::vector<const ruleset::unique::Unique*>(
            const logic::civilization::Civilization&,
            ruleset::unique::UniqueType,
            const ruleset::unique::GameContext&)>
            getCivMatchingUniques;
        /** Mirrors `cityState.cityStateFunctions.updateAllyCivForCityState()`. */
        std::function<void(logic::civilization::Civilization& cityState)>
            updateAllyCivForCityState;

        // --- EspionageManager ---
        std::function<logic::civilization::managers::EspionageManager*(
            logic::civilization::Civilization&)>
            getCivEspionageManager;
        std::function<std::string(const logic::civilization::managers::EspionageManager&)>
            getEspionageSpyName;
        std::function<int(const logic::civilization::managers::EspionageManager&)>
            getEspionageStartingSpyRank;
        std::function<std::vector<std::string>(
            const logic::civilization::managers::EspionageManager&,
            const logic::civilization::Civilization& targetCiv)>
            getEspionageTechsToSteal;
        std::function<Spy*(const logic::civilization::managers::EspionageManager&,
                           const logic::city::City&)>
            getEspionageSpyAssignedToCity;
        /** Convenience fallback mirroring `civ.espionageManager.getSpyAssignedToCity(city)`. */
        std::function<Spy*(const logic::civilization::Civilization&, const logic::city::City&)>
            getCivSpyAssignedToCity;

        // --- DiplomacyManager ---
        /** Mirrors `ownerCiv.getDiplomacyManager(otherCiv) != null`. */
        std::function<bool(const logic::civilization::Civilization& ownerCiv,
                           const logic::civilization::Civilization& otherCiv)>
            hasDiplomacyManager;
        /** Mirrors `ownerCiv.getDiplomacyManager(otherCiv)?.hasFlag(flag) == true`. */
        std::function<bool(const logic::civilization::Civilization& ownerCiv,
                           const logic::civilization::Civilization& otherCiv,
                           const std::string& flagName)>
            diplomacyHasFlag;
        /** Mirrors `ownerCiv.getDiplomacyManager(otherCiv)!!.setFlag(flag, turns, adjustWithGameSpeed)`. */
        std::function<void(logic::civilization::Civilization& ownerCiv,
                           const logic::civilization::Civilization& otherCiv,
                           const std::string& flagName,
                           int turns,
                           bool adjustWithGameSpeed)>
            diplomacySetFlag;
        /** Mirrors `ownerCiv.getDiplomacyManager(otherCiv)!!.addModifier(modifier, amount)`. */
        std::function<void(logic::civilization::Civilization& ownerCiv,
                           const logic::civilization::Civilization& otherCiv,
                           const std::string& modifierName,
                           float amount)>
            addDiplomacyModifier;
        /** Mirrors `ownerCiv.getDiplomacyManagerOrMeet(otherCiv).addModifier(modifier, amount)`. */
        std::function<void(logic::civilization::Civilization& ownerCiv,
                           logic::civilization::Civilization& otherCiv,
                           const std::string& modifierName,
                           float amount)>
            addDiplomacyModifierOrMeet;
        /** Mirrors `cityState.getDiplomacyManager(otherCiv)!!.getInfluence()`. */
        std::function<float(const logic::civilization::Civilization& cityState,
                            const logic::civilization::Civilization& otherCiv)>
            getDiplomacyInfluence;
        /** Mirrors `cityState.getDiplomacyManager(otherCiv)!!.setInfluence(amount)`. */
        std::function<void(logic::civilization::Civilization& cityState,
                           const logic::civilization::Civilization& otherCiv,
                           float amount)>
            setDiplomacyInfluence;
        /** Mirrors `cityState.getDiplomacyManagerOrMeet(otherCiv).setInfluence(amount)`. */
        std::function<void(logic::civilization::Civilization& cityState,
                           logic::civilization::Civilization& otherCiv,
                           float amount)>
            setDiplomacyInfluenceOrMeet;
        /** Mirrors `cityState.getDiplomacyManager(otherCiv)?.reduceInfluence(amount)`. */
        std::function<void(logic::civilization::Civilization& cityState,
                           const logic::civilization::Civilization& otherCiv,
                           float amount)>
            reduceDiplomacyInfluence;

        // --- City & CityStats ---
        std::function<logic::civilization::Civilization*(const logic::city::City&)> getCityCiv;
        std::function<std::string(const logic::city::City&)> getCityName;
        std::function<logic::map::HexCoord(const logic::city::City&)> getCityLocation;
        std::function<logic::map::tile::Tile*(const logic::city::City&)> getCityCenterTile;
        std::function<ruleset::unique::GameContext(const logic::city::City&)> getCityState;
        /** Mirrors `city.cityStats.currentCityStats.science`. */
        std::function<float(const logic::city::City&)> getCityScience;
        /** Mirrors `city.matchesFilter(filter, viewingCiv)`. */
        std::function<bool(const logic::city::City&,
                           std::string_view filter,
                           const logic::civilization::Civilization* viewingCiv)>
            cityMatchesFilter;
        /** Mirrors `city.matchesInFilter(filter, viewingCiv)` (`viewingCiv == nullptr` uses `city.civ`). */
        std::function<bool(const logic::city::City&,
                           std::string_view filter,
                           const logic::civilization::Civilization* viewingCiv)>
            cityMatchesInFilter;
        /** Mirrors `city.forEachMatchingUnique(uniqueType, state, includeCivUniques, op)`. */
        std::function<void(
            const logic::city::City&,
            ruleset::unique::UniqueType,
            const ruleset::unique::GameContext&,
            bool includeCivUniques,
            const std::function<void(const ruleset::unique::Unique&)>&)>
            forEachCityMatchingUnique;
        /** Mirrors `city.getMatchingUniques(uniqueType, state, includeCivUniques)`. */
        std::function<std::vector<const ruleset::unique::Unique*>(
            const logic::city::City&,
            ruleset::unique::UniqueType,
            const ruleset::unique::GameContext&,
            bool includeCivUniques)>
            getCityMatchingUniques;

        // --- Notifications ---
        /**
         * Mirrors `civ.addNotification(text, location, category, *icons)`.
         */
        std::function<void(logic::civilization::Civilization&,
                           const std::string& text,
                           const logic::map::HexCoord& location,
                           ruleset::unique::TriggerNotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivLocationNotification;

        /**
         * Mirrors `civ.addNotification(text, EspionageAction.withLocation(location), category, *icons)`.
         */
        std::function<void(logic::civilization::Civilization&,
                           const std::string& text,
                           const std::optional<logic::map::HexCoord>& location,
                           ruleset::unique::TriggerNotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivEspionageNotification;
    };

    // --- Lifecycle ---
    Spy() = default;
    Spy(std::string nameValue, int rankValue);
    Spy(const Spy&) = default;
    Spy& operator=(const Spy&) = default;
    Spy(Spy&&) noexcept = default;
    Spy& operator=(Spy&&) noexcept = default;
    ~Spy() = default;

    // --- Property accessors (mirroring Kotlin `private set` fields) ---

    const std::string& name() const noexcept { return name_; }
    const std::string& getName() const noexcept { return name_; }

    int rank() const noexcept { return rank_; }
    int getRank() const noexcept { return rank_; }

    const std::optional<logic::map::HexCoord>& location() const noexcept { return location_; }
    const std::optional<logic::map::HexCoord>& getLocation() const noexcept { return location_; }

    SpyAction action() const noexcept { return action_; }
    SpyAction getAction() const noexcept { return action_; }

    int turnsRemainingForAction() const noexcept { return turnsRemainingForAction_; }
    int getTurnsRemainingForAction() const noexcept { return turnsRemainingForAction_; }

    int progressTowardsStealingTech() const noexcept { return progressTowardsStealingTech_; }
    int getProgressTowardsStealingTech() const noexcept { return progressTowardsStealingTech_; }

    logic::civilization::Civilization& civInfo() const;
    logic::civilization::Civilization& getCivInfo() const { return civInfo(); }
    logic::civilization::Civilization* getCivInfoPtr() const noexcept { return civInfo_; }

    logic::civilization::managers::EspionageManager* getEspionageManagerPtr() const noexcept {
        return espionageManager_;
    }

    // --- Core espionage operations ---

    /** Clones all serialized fields (without transients). */
    Spy clone() const;

    /** Initializes transient `civInfo` and `espionageManager` references. */
    void setTransients(logic::civilization::Civilization& civInfoRef);
    void setTransients(logic::civilization::Civilization* civInfoPtr);

    /** Sets [action] and [turnsRemainingForAction] (asserting `turns > 0` when countdown is required). */
    void setAction(SpyAction newAction, int turns = 0);

    /** Advances this spy's action by one turn. */
    void endTurn();

    /**
     * Applies Civ V `CvPlayerEspionage::AttemptCoup` influence changes on a successful coup:
     * the plotter and former ally swap influence, then every other major civ (including the
     * former ally) with positive influence loses [COUP_OTHERS_INFLUENCE_DROP], floored at 0.
     */
    static void applyCoupSuccessInfluence(logic::civilization::Civilization& cityState,
                                          logic::civilization::Civilization& plotter);

    bool canDoCoup() const;

    /** Calculates the success chance (in `[0.0f, 0.85f]`) of a coup in this spy's city-state. */
    float getCoupChanceOfSuccess(bool includeUnknownFactors) const;

    /** Moves this spy to [targetCity], or to the spy hideout when `targetCity == nullptr`. */
    void moveTo(logic::city::City* targetCity);

    bool canMoveTo(const logic::city::City& targetCity) const;

    bool isSetUp() const noexcept;
    bool isIdle() const noexcept;
    bool isDoingWork() const;

    /** Returns the [City] this spy is in, or `nullptr` if it is in the hideout. */
    logic::city::City* getCityOrNull() const;

    /**
     * Non-null version of [getCityOrNull] for cases where the spy is known not to be in the hideout.
     * Throws `std::logic_error` if the spy is in the hideout.
     */
    logic::city::City& getCity() const;

    /** Returns the stationed city's name, or `Constants.spyHideout` (`"Spy Hideout"`). */
    std::string getLocationName() const;

    void levelUpSpy(int amount = 1);

    /**
     * Rank used for skill checks, including temporary bonuses from buildings for the current spy action.
     * Never exceeds `ModConstants.maxSpyRank`. Does not change the persisted [rank].
     */
    int getEffectiveRank() const;

    /** Modifier of the skill bonus of the spy by percent. */
    int getSkillModifierPercent() const;

    /**
     * Gets friendly and enemy efficiency uniques for the spy at its current location.
     * @return a value centered around `1.0` for the work efficiency of the spy, never negative.
     */
    double getEfficiencyModifier() const;

    bool isAlive() const noexcept { return action_ != SpyAction::Dead; }

    /**
     * Shorthand for `Civilization.addNotification` specialized for espionage -
     * action (`EspionageAction.withLocation(location)`), category (`Espionage`), and icon (`Spy`).
     */
    void addNotification(const std::string& text) const;

    // --- Equality & JSON serialization ---

    bool equals(const Spy& other) const;
    bool operator==(const Spy& other) const { return equals(other); }
    bool operator!=(const Spy& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static Spy fromJson(const nlohmann::json& j);

    // --- Runtime hook management ---

    /**
     * Registers `Spy`-backed callbacks into `UniqueTriggerActivation::RuntimeHooks`
     * while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void startStealingTech();
    CanStealTech canStealTech() const;

    /**
     * @return Estimated turns left to steal the technology (`0` means ready to steal).
     */
    int incrementTechStealingProgress();

    /**
     * Resolves a completed tech steal using Civ V's `CvPlayerEspionage::ProcessSpy` roll.
     */
    void stealTech();

    void demandToNotBeSpiedOn(logic::civilization::Civilization& otherCiv);
    void initiateCoup();
    bool canDismissAgreementToNotSendSpies(const logic::city::City& targetCity) const;
    void killSpy();

    /** Anti-save-scum: deterministic random seed from city coordinates, turn, and spy name. */
    std::int32_t randomSeed() const;

    const ruleset::Ruleset& requireRuleset() const;
    logic::GameInfo& requireGameInfo() const;

    // Persisted fields
    std::string name_;
    int rank_ = 1;
    // `std::nullopt` means the spy is in its hideout.
    std::optional<logic::map::HexCoord> location_;
    SpyAction action_ = SpyAction::None;
    int turnsRemainingForAction_ = 0;
    int progressTowardsStealingTech_ = 0;

    // Transient fields
    logic::civilization::Civilization* civInfo_ = nullptr;
    logic::civilization::managers::EspionageManager* espionageManager_ = nullptr;
    mutable logic::city::City* city_ = nullptr;
};

// nlohmann::json ADL serialization hooks for Spy.
void to_json(nlohmann::json& j, const Spy& spy);
void from_json(const nlohmann::json& j, Spy& spy);

} // namespace unciv::models
