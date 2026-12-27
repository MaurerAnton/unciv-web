#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::managers {

/**
 * Progression stage of a [Civilization]'s religion.
 *
 * Note: Declaration order is semantically meaningful -- ordinal comparisons (`<`, `<=`, `>`, `>=`)
 * are performed throughout religion logic.
 *
 * Mirrors `com.unciv.logic.civilization.managers.ReligionState : IsPartOfGameInfoSerialization` 1:1.
 */
enum class ReligionState : int {
    None = 0,
    Pantheon = 1,
    FoundingReligion = 2,   // Great prophet used, but religion has not yet been founded
    Religion = 3,
    EnhancingReligion = 4,  // Great prophet used, but religion has not yet been enhanced
    EnhancedReligion = 5
};

inline constexpr std::size_t RELIGION_STATE_COUNT = 6;

/**
 * Companion utilities, formatting, bridge conversions, and JSON serialization for [ReligionState].
 */
class ReligionStateUtil {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    static const std::array<ReligionState, RELIGION_STATE_COUNT>& entries();
    static const std::array<ReligionState, RELIGION_STATE_COUNT>& values();

    /** Canonical Kotlin enum constant name (e.g. `"FoundingReligion"`). */
    static const std::string& name(ReligionState state);

    /**
     * Human-readable string mirroring Kotlin's `override fun toString()`
     * (e.g. `"Founding religion"`, `"Enhanced religion"`).
     */
    static const std::string& toString(ReligionState state);

    /** Zero-based declaration ordinal matching Kotlin's `Enum.ordinal`. */
    static int ordinal(ReligionState state);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static ReligionState valueOf(std::string_view stateName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<ReligionState> safeValueOf(std::string_view stateName);

    static bool isValid(std::string_view stateName);
    static const gdx::OrderedSet<std::string>& names();

    /** Bridges to `Conditionals::ReligionStage`. */
    static constexpr models::ruleset::unique::Conditionals::ReligionStage toConditionalsStage(
        ReligionState state) noexcept {
        return static_cast<models::ruleset::unique::Conditionals::ReligionStage>(
            static_cast<int>(state));
    }

    /** Bridges from `Conditionals::ReligionStage`. */
    static constexpr ReligionState fromConditionalsStage(
        models::ruleset::unique::Conditionals::ReligionStage stage) noexcept {
        return static_cast<ReligionState>(static_cast<int>(stage));
    }

    /** Bridges to `UniqueTriggerActivation`'s `TriggerReligionState`. */
    static constexpr models::ruleset::unique::TriggerReligionState toTriggerReligionState(
        ReligionState state) noexcept {
        return static_cast<models::ruleset::unique::TriggerReligionState>(static_cast<int>(state));
    }

    /** Bridges from `UniqueTriggerActivation`'s `TriggerReligionState`. */
    static constexpr ReligionState fromTriggerReligionState(
        models::ruleset::unique::TriggerReligionState state) noexcept {
        return static_cast<ReligionState>(static_cast<int>(state));
    }

    static nlohmann::json toJson(ReligionState state);
    static ReligionState fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::logic::civilization::managers` for ergonomic ADL access.
const std::string& religionStateName(ReligionState state);
const std::string& religionStateToString(ReligionState state);
int religionStateOrdinal(ReligionState state);
ReligionState religionStateValueOf(std::string_view stateName);
std::optional<ReligionState> religionStateSafeValueOf(std::string_view stateName);

std::ostream& operator<<(std::ostream& os, ReligionState state);
void to_json(nlohmann::json& j, ReligionState state);
void from_json(const nlohmann::json& j, ReligionState& state);

/**
 * Manages a [Civilization]'s faith reserve, pantheon/religion founding & enhancing workflow,
 * Great Prophet generation, free beliefs, belief availability, religion spreading permissions,
 * and majority religion queries.
 *
 * Mirrors `com.unciv.logic.civilization.managers.ReligionManager : IsPartOfGameInfoSerialization` 1:1.
 */
class ReligionManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Optional runtime callbacks decoupling `ReligionManager` from complete higher-layer
     * definitions (`Civilization`, `GameInfo`, `City`, `CityConstructions`, `CivConstructions`,
     * `UnitManager`) so header dependencies remain strictly acyclic.
     *
     * Overlapping callbacks automatically fall back to lower-layer registries
     * (`CityReligionManager::RuntimeHooks`, `CityPopulationManager::RuntimeHooks`,
     * `CityExpansionManager::RuntimeHooks`, `PopupAlert::RuntimeHooks`, `Tile::RuntimeHooks`,
     * `MapUnit::RuntimeHooks`, `BaseUnit::RuntimeHooks`, `Building::RuntimeHooks`,
     * `Spy::RuntimeHooks`, `Religion::RuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, `UnitActionRuntimeHooks`,
     * `GameContext::RuntimeHooks`) when left unset here.
     */
    struct RuntimeHooks {
        // --- GameInfo ---
        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;

        /** Mirrors `gameInfo.turns`. */
        std::function<int(const GameInfo&)> getGameInfoTurns;

        /** Mirrors `gameInfo.isReligionEnabled()`. */
        std::function<bool(const GameInfo&)> isGameInfoReligionEnabled;

        /** Mirrors `&gameInfo.speed`. */
        std::function<const models::ruleset::Speed*(const GameInfo&)> getGameInfoSpeed;

        /** Optional direct fallback mirroring `gameInfo.speed.faithCostModifier`. */
        std::function<float(const GameInfo&)> getGameInfoSpeedFaithCostModifier;

        /** Mirrors `&gameInfo.gameParameters`. */
        std::function<const models::metadata::GameParameters*(const GameInfo&)>
            getGameInfoParameters;

        /** Mirrors `gameInfo.civilizations`. */
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoCivilizations;

        /** Mirrors `gameInfo.getCities()`. */
        std::function<std::vector<city::City*>(const GameInfo&)> getGameInfoCities;

        /** Mirrors `gameInfo.religions.values`. */
        std::function<std::vector<models::Religion*>(const GameInfo&)> getGameInfoReligions;

        /** Mirrors `gameInfo.religions[religionName]`. */
        std::function<models::Religion*(const GameInfo&, const std::string& religionName)>
            getGameInfoReligionByName;

        /**
         * Mirrors `gameInfo.religions[name] = religion`.
         * Must return a stable non-owning pointer to the stored [models::Religion] in `gameInfo`.
         */
        std::function<models::Religion*(GameInfo&, const std::string& name, models::Religion)>
            putGameInfoReligion;

        // --- Civilization ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `civ.civName`. */
        std::function<std::string(const Civilization&)> getCivName;

        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `civ.isMajorCiv`. */
        std::function<bool(const Civilization&)> isCivMajor;

        /** Mirrors `civ.isHuman()`. */
        std::function<bool(const Civilization&)> isCivHuman;

        /** Mirrors `civ.shouldHideCivCount()`. */
        std::function<bool(const Civilization&)> shouldCivHideCivCount;

        /** Mirrors `civ.getKnownCivs()`. */
        std::function<std::vector<Civilization*>(const Civilization&)> getCivKnownCivs;

        /** Optional fast predicate mirroring `otherCiv in civ.getKnownCivs()`. */
        std::function<bool(const Civilization& civ, const Civilization& otherCiv)> civKnowsCiv;

        /** Mirrors `civ.hasExplored(tile)`. */
        std::function<bool(const Civilization&, const map::tile::Tile&)> civHasExplored;

        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `civ.getCapital()`. */
        std::function<city::City*(const Civilization&)> getCivCapital;

        /** Mirrors `civ.units.getCivUnits()`. */
        std::function<std::vector<map::mapunit::MapUnit*>(const Civilization&)> getCivUnits;

        /** Mirrors `&civ.religionManager`. */
        std::function<const ReligionManager*(const Civilization&)> getCivReligionManager;

        /** Mirrors `&civ.getEquivalentUnit(baseUnit)`. */
        std::function<const models::ruleset::unit::BaseUnit*(
            const Civilization&, const models::ruleset::unit::BaseUnit&)>
            getCivEquivalentUnit;

        /** Mirrors `civ.units.addUnit(baseUnit, city)`. */
        std::function<map::mapunit::MapUnit*(
            Civilization&, const models::ruleset::unit::BaseUnit&, city::City*)>
            addUnitToCiv;

        /** Mirrors `civ.civConstructions.boughtItemsWithIncreasingPrice[itemName]`. */
        std::function<int(const Civilization&, const std::string& itemName)>
            getCivBoughtItemsWithIncreasingPrice;

        /** Mirrors `civ.civConstructions.boughtItemsWithIncreasingPrice.add(itemName, amount)`. */
        std::function<void(Civilization&, const std::string& itemName, int amount)>
            addCivBoughtItemWithIncreasingPrice;

        /** Mirrors `civ.hasUnique(uniqueType)`. */
        std::function<bool(const Civilization&, models::ruleset::unique::UniqueType)> civHasUnique;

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

        /** Mirrors `civ.updateStatsForNextTurn()`. */
        std::function<void(Civilization&)> updateCivStatsForNextTurn;

        /** Mirrors `civ.addNotification(text, actions, category, *icons)`. */
        std::function<void(Civilization&,
                           const std::string& text,
                           const std::vector<std::shared_ptr<NotificationAction>>& actions,
                           NotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivNotification;

        // --- City ---
        /** Mirrors `city.id`. */
        std::function<std::string(const city::City&)> getCityId;

        /** Mirrors `city.name`. */
        std::function<std::string(const city::City&)> getCityName;

        /** Mirrors `city.location`. */
        std::function<map::HexCoord(const city::City&)> getCityLocation;

        /** Mirrors `&city.getCenterTile()`. */
        std::function<map::tile::Tile*(const city::City&)> getCityCenterTile;

        /** Mirrors `&city.civ`. */
        std::function<Civilization*(const city::City&)> getCityCiv;

        /** Mirrors `city.population.population`. */
        std::function<int(const city::City&)> getCityPopulation;

        /** Mirrors `city.isHolyCity()`. */
        std::function<bool(const city::City&)> isCityHolyCity;

        /** Mirrors `city.isHolyCityOf(religionName)`. */
        std::function<bool(const city::City&, std::string_view religionName)> isCityHolyCityOf;

        /** Mirrors `city.matchesInFilter(cityFilter, viewingCiv)`. */
        std::function<bool(const city::City&, std::string_view cityFilter, const Civilization&)>
            cityMatchesInFilter;

        /** Mirrors `&city.religion` (mutable). */
        std::function<city::managers::CityReligionManager*(city::City&)> getCityReligionManager;

        /** Mirrors `&city.religion` (const). */
        std::function<const city::managers::CityReligionManager*(const city::City&)>
            getCityReligionManagerConst;

        /** Mirrors `baseUnit.addConstructionBonuses(unit, city.cityConstructions)`. */
        std::function<void(const models::ruleset::unit::BaseUnit&,
                           map::mapunit::MapUnit&,
                           const city::City&)>
            addUnitConstructionBonuses;
    };

    // --- Transient public fields ---

    /** Transient back-pointer to the owning [Civilization] (`@Transient lateinit var civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    /**
     * Non-owning transient pointer into `gameInfo.religions` (`@Transient var religion: Religion? = null`).
     * Reconstructed during [setTransients] from `gameInfo.religions` (preferring major religions over pantheons).
     */
    models::Religion* religion = nullptr;

    // --- Serialized public fields ---

    int storedFaith = 0;

    /**
     * Counter containing the number of free belief types that this civ can add to its religion this turn.
     * Uses `std::string` instead of `BeliefType` enum for serialization compatibility.
     */
    models::Counter<std::string> freeBeliefs;

    // --- Lifecycle ---

    ReligionManager() = default;
    ReligionManager(const ReligionManager&) = default;
    ReligionManager& operator=(const ReligionManager&) = default;
    ReligionManager(ReligionManager&&) noexcept = default;
    ReligionManager& operator=(ReligionManager&&) noexcept = default;
    ~ReligionManager() = default;

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /** Mirrors `var religionState = ReligionState.None private set`. */
    ReligionState religionState() const noexcept { return religionState_; }
    ReligionState getReligionState() const noexcept { return religionState_; }

    /** Read-only access to persisted `foundingCityId`. */
    const std::optional<std::string>& getFoundingCityId() const noexcept {
        return foundingCityId_;
    }

    /** Read-only access to persisted `shouldChoosePantheonBelief`. */
    bool getShouldChoosePantheonBelief() const noexcept { return shouldChoosePantheonBelief_; }

    /** Mirrors `fun clone(): ReligionManager`. Clones serialized state without transients. */
    ReligionManager clone() const;

    /** Binds owning [civInfo] and resolves [religion] from `gameInfo.religions`. */
    void setTransients(Civilization& civInfoRef);
    void setTransients(Civilization* civInfoPtr);

    void startTurn();

    void endTurn(int faithFromNewTurn);

    /** Returns `true` iff more than half of [civInfo]'s cities have [rel] as their majority religion. */
    bool isMajorityReligionForCiv(const models::Religion& rel) const;

    /**
     * Helper converting the string-keyed [freeBeliefs] counter into a `BeliefType`-keyed counter.
     * Mirrors `@Readonly fun freeBeliefsAsEnums(): Counter<BeliefType>`.
     */
    models::Counter<models::ruleset::BeliefType> freeBeliefsAsEnums() const;

    bool hasFreeBeliefs() const;

    bool usingFreeBeliefs() const;

    int faithForPantheon(int additionalCivs = 0) const;

    /**
     * Used for founding the pantheon and for each time the player gets additional pantheon
     * beliefs before forming a religion.
     */
    bool canFoundOrExpandPantheon() const;

    int greatProphetsEarned() const;

    /** Faith threshold for spawning the next Great Prophet. */
    int faithForNextGreatProphet() const;

    bool canGenerateProphet(bool ignoreFaithAmount = false) const;

    const models::ruleset::unit::BaseUnit* getGreatProphetEquivalent() const;

    /** Calculates the number of religions that can still be founded. */
    int remainingFoundableReligions() const;

    /**
     * Returns `(label, value)` pairs breaking down the factors behind [remainingFoundableReligions].
     * Mirrors `@Readonly fun remainingFoundableReligionsBreakdown(): Sequence<Pair<String, Int>>`.
     */
    std::vector<std::pair<std::string, int>> remainingFoundableReligionsBreakdown() const;

    int numberOfBeliefsAvailable(models::ruleset::BeliefType type) const;

    models::Religion* getReligionWithBelief(const models::ruleset::Belief& belief) const;

    bool mayFoundReligionAtAll() const;

    bool mayFoundReligionHere(const map::tile::Tile& tile) const;

    /** Marks that [prophet] was expended on its current city tile to start founding a religion. */
    void foundReligion(const map::mapunit::MapUnit& prophet);

    bool mayEnhanceReligionAtAll() const;

    bool mayEnhanceReligionHere(const map::tile::Tile& tile) const;

    void useProphetForEnhancingReligion(const map::mapunit::MapUnit& prophet);

    models::Counter<models::ruleset::BeliefType> getBeliefsToChooseAtFounding() const;
    models::Counter<models::ruleset::BeliefType> getBeliefsToChooseAtEnhancing() const;

    /** Applies chosen [beliefs], advances [religionState], triggers uniques, and updates stats. */
    void chooseBeliefs(const std::vector<const models::ruleset::Belief*>& beliefs,
                       bool useFreeBeliefs = false);
    void chooseBeliefs(const std::vector<models::ruleset::Belief>& beliefs,
                       bool useFreeBeliefs = false);

    /**
     * Creates the major [models::Religion] with [displayName] and icon/id [name], copies any
     * existing pantheon beliefs, assigns the Holy City and initial pressure, updates religious
     * units, and notifies other human players.
     * Mirrors `internal fun foundReligion(displayName: String, name: String)`.
     */
    void foundReligion(const std::string& displayName, const std::string& name);

    bool maySpreadReligionAtAll(const map::mapunit::MapUnit& missionary) const;

    bool maySpreadReligionNow(const map::mapunit::MapUnit& missionary) const;

    int numberOfCitiesFollowingThisReligion() const;

    int numberOfFollowersFollowingThisReligion(std::string_view cityFilter) const;

    city::City* getHolyCity() const;

    /**
     * Returns the religion that is the majority religion in strictly more than half of
     * [civInfo]'s cities, or `nullptr` if no religion holds a majority.
     */
    const models::Religion* getMajorityReligion() const;

    // --- Equality & JSON serialization ---

    bool equals(const ReligionManager& other) const;
    bool operator==(const ReligionManager& other) const { return equals(other); }
    bool operator!=(const ReligionManager& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static ReligionManager fromJson(const nlohmann::json& j);

    // --- Runtime hook management ---

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    const models::ruleset::Ruleset& requireRuleset() const;
    GameInfo& requireGameInfo() const;

    void foundPantheon(const std::string& beliefName, bool useFreeBelief);
    void generateProphet();
    int maxNumberOfReligions() const;
    int foundedReligionsCount() const;
    models::Counter<models::ruleset::BeliefType> getBeliefsToChooseAtProphetUse(
        bool enhancingReligion) const;

    ReligionState religionState_ = ReligionState::None;

    // Cannot be transient: saving and loading after using a Great Prophet but before
    // founding a religion requires remembering which city the prophet was expended in.
    std::optional<std::string> foundingCityId_;
    bool shouldChoosePantheonBelief_ = false;
};

// nlohmann::json ADL serialization hooks for ReligionManager.
void to_json(nlohmann::json& j, const ReligionManager& manager);
void from_json(const nlohmann::json& j, ReligionManager& manager);

} // namespace unciv::logic::civilization::managers
