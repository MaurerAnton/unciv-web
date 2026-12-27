#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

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

namespace unciv::logic::map::mapunit::actions {

/**
 * Unit action kind with static, UI-independent default display templates.
 *
 * Mirrors `com.unciv.models.UnitActionType` 1:1 in exact declaration order,
 * scoped inside `unciv::logic::map::mapunit::actions` to remain forward-compatible
 * with `unciv/models/UnitAction.hpp`.
 */
enum class UnitActionType {
    StopEscortFormation,
    EscortFormation,
    Automate,
    StopAutomation,
    StopMovement,
    Sleep,
    SleepUntilHealed,
    Fortify,
    FortifyUntilHealed,
    Guard,
    Explore,
    StopExploration,
    Upgrade,
    Transform,
    Pillage,
    Paradrop,
    AirSweep,
    SetUp,
    FoundCity,
    Repair,
    CreateImprovement,
    HurryResearch,
    HurryPolicy,
    HurryWonder,
    HurryBuilding,
    ConductTradeMission,
    FoundReligion,
    TriggerUnique,
    SpreadReligion,
    RemoveHeresy,
    EnhanceReligion,
    GiftUnit,
    Skip,
    AddInCapital
};

inline constexpr std::size_t UNIT_ACTION_TYPE_COUNT = 34;

/** Static metadata describing a [UnitActionType] enumerator. */
struct UnitActionTypeMetadata {
    UnitActionType type;
    /** Canonical Kotlin enum constant name (e.g. `"FoundCity"`). */
    std::string name;
    /** Default untranslated display label / translation template (`UnitActionType.value`). */
    std::string value;
};

/**
 * Companion utilities, metadata accessors, and JSON helpers for [UnitActionType].
 */
class UnitActionTypeUtil {
public:
    static const std::array<UnitActionType, UNIT_ACTION_TYPE_COUNT>& entries();
    static const std::array<UnitActionType, UNIT_ACTION_TYPE_COUNT>& values();
    static const UnitActionTypeMetadata& metadata(UnitActionType type);

    /** Canonical Kotlin enum constant name (`UnitActionType.name` / default `toString()`). */
    static const std::string& name(UnitActionType type);

    /** Default label / translation template (`UnitActionType.value`). */
    static const std::string& value(UnitActionType type);

    /** Zero-based declaration ordinal. */
    static int ordinal(UnitActionType type);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static UnitActionType valueOf(std::string_view enumName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<UnitActionType> safeValueOf(std::string_view enumName);

    /** Lookup by `UnitActionType.value` string, returning `std::nullopt` if absent. */
    static std::optional<UnitActionType> fromValue(std::string_view valueStr);

    static bool isValid(std::string_view enumName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(UnitActionType type);
    static UnitActionType fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::logic::map::mapunit::actions` for ergonomic ADL access.
const UnitActionTypeMetadata& unitActionTypeMetadata(UnitActionType type);
const std::string& unitActionTypeName(UnitActionType type);
const std::string& unitActionTypeValue(UnitActionType type);
UnitActionType unitActionTypeValueOf(std::string_view enumName);
std::optional<UnitActionType> unitActionTypeSafeValueOf(std::string_view enumName);
std::optional<UnitActionType> unitActionTypeFromValue(std::string_view valueStr);

std::ostream& operator<<(std::ostream& os, UnitActionType type);
void to_json(nlohmann::json& j, UnitActionType type);
void from_json(const nlohmann::json& j, UnitActionType& type);

/**
 * Asks the player to confirm before a unit action is executed.
 * Handled by the UI; direct invocation (e.g. automation) skips it.
 *
 * Mirrors `com.unciv.models.UnitActionConfirmation` 1:1.
 */
struct UnitActionConfirmation {
    /** The text shown in the confirmation popup. */
    std::string question;
    /** The text for the confirm button. */
    std::string confirmText;

    UnitActionConfirmation() = default;
    UnitActionConfirmation(std::string questionVal, std::string confirmTextVal)
        : question(std::move(questionVal)), confirmText(std::move(confirmTextVal)) {}

    bool operator==(const UnitActionConfirmation& other) const = default;
    bool operator!=(const UnitActionConfirmation& other) const = default;

    nlohmann::json toJson() const;
    static UnitActionConfirmation fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const UnitActionConfirmation& confirmation);
void from_json(const nlohmann::json& j, UnitActionConfirmation& confirmation);

/**
 * Dynamic descriptor and executable callback for a unit action offered to UI or automation.
 *
 * Mirrors `com.unciv.models.UnitAction` 1:1 without conflicting with the forward-declared
 * `unciv::models::UnitAction`. Also stores optional [upgrade] metadata so storing
 * upgrade actions inside `std::vector<UnitActionData>` never loses upgrade details to slicing.
 */
struct UnitActionData {
    using ActionCallback = std::function<void()>;

    UnitActionType type = UnitActionType::Skip;
    std::string title;
    bool isCurrentAction = false;
    /** The unique this action stems from, if any - UI takes its `UnitActionPriority` modifiers from here. */
    std::optional<models::ruleset::unique::Unique> associatedUnique;
    /** If set, the UI asks for confirmation before invoking [action]. */
    std::optional<UnitActionConfirmation> confirmation;
    /**
     * Distinguishes between several actions of the same [type] - `std::nullopt` for types
     * that yield at most one action. Stable between calls for view API lookup by `(type, id)`.
     */
    std::optional<std::string> id;
    /** Empty (`!action`) if this unit *can* execute the action, but *not right now* (embarked, out of moves, etc.). */
    ActionCallback action;
    /** Populated for `UnitActionType::Upgrade` actions (mirrors `UpgradeUnitAction.upgrade`). */
    std::optional<PossibleUpgrade> upgrade;

    UnitActionData();

    explicit UnitActionData(UnitActionType actionType);

    UnitActionData(UnitActionType actionType,
                   std::string titleVal,
                   bool currentAction = false,
                   std::optional<models::ruleset::unique::Unique> unique = std::nullopt,
                   std::optional<UnitActionConfirmation> confirm = std::nullopt,
                   std::optional<std::string> actionId = std::nullopt,
                   ActionCallback callback = nullptr,
                   std::optional<PossibleUpgrade> possibleUpgrade = std::nullopt);

    virtual ~UnitActionData() = default;

    /** Convenience factory mirroring Kotlin `UnitAction(type) { ... }`. */
    static UnitActionData withAction(UnitActionType actionType,
                                     ActionCallback callback,
                                     bool currentAction = false);

    /** Returns `true` iff [action] is callable (non-null). */
    bool isEnabled() const noexcept { return static_cast<bool>(action); }

    /** Convenience accessor mirroring `UpgradeUnitAction.unitToUpgradeTo` (`nullptr` if not an upgrade). */
    const models::ruleset::unit::BaseUnit* unitToUpgradeTo() const noexcept {
        return upgrade.has_value() ? upgrade->upgradedUnit : nullptr;
    }

    /** Mirrors `UnitAction.toString()`. */
    std::string toString() const;

    /**
     * Mirrors `UnitAction.equals`: compares `type`, `isCurrentAction`, and action availability.
     */
    bool equals(const UnitActionData& other) const noexcept;
    bool operator==(const UnitActionData& other) const noexcept { return equals(other); }
    bool operator!=(const UnitActionData& other) const noexcept { return !equals(other); }

    /** Mirrors `UnitAction.hashCode()`. */
    std::int32_t hashCode() const noexcept;
};

std::ostream& operator<<(std::ostream& os, const UnitActionData& actionData);

/**
 * Specialized [UnitActionData] for unit upgrades, mirroring `com.unciv.models.UpgradeUnitAction` 1:1.
 * Defined after [UnitActionData] is complete for strict cross-platform C++20 compliance.
 */
struct UpgradeUnitActionData : public UnitActionData {
    UpgradeUnitActionData(std::string titleVal,
                          PossibleUpgrade upgradeVal,
                          ActionCallback callback = nullptr);

    /** Returns the underlying [PossibleUpgrade]; throws `std::logic_error` if unset. */
    const PossibleUpgrade& getUpgrade() const;

    /** Mirrors `UpgradeUnitAction.unitToUpgradeTo: BaseUnit`. */
    const models::ruleset::unit::BaseUnit& unitToUpgradeToRef() const;
};

/**
 * Shared runtime callbacks decoupling `unciv::logic::map::mapunit::actions` from complete
 * higher-layer definitions (`GameInfo`, `Civilization`, `City`, `CityConstructions`,
 * `Religion`, `ReligionManager`, `DiplomacyManager`, `UnitAutomation`, `UncivGame`,
 * `FontRulesetIcons`) so header dependencies remain strictly acyclic.
 *
 * Callbacks overlapping with lower-layer registries (`MapUnit::RuntimeHooks`,
 * `Tile::RuntimeHooks`, `TileMap::RuntimeHooks`, `GameContext::RuntimeHooks`,
 * `Conditionals::RuntimeHooks`, `UniqueTriggerActivation::RuntimeHooks`,
 * `BaseUnit::RuntimeHooks`, `Building::RuntimeHooks`, `IConstruction::RuntimeHooks`)
 * automatically fall back to those registries when left unset here.
 */
struct UnitActionRuntimeHooks {
    // --- Fonts / UI / Settings ---
    /** Mirrors `FontRulesetIcons.rulesetObjectNameToChar[objectName]`. */
    std::function<std::optional<std::string>(std::string_view objectName)>
        getRulesetObjectIconChar;
    /** Mirrors `UncivGame.Current.settings.addCompletedTutorialTask(task)`. */
    std::function<void(const std::string& tutorialTask)> addCompletedTutorialTask;

    // --- GameInfo & Speed ---
    std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;
    std::function<int(const GameInfo&)> getGameInfoTurns;
    std::function<float(const GameInfo&)> getGameInfoSpeedModifier;
    std::function<float(const GameInfo&)> getGameInfoSpeedProductionCostModifier;
    std::function<float(const GameInfo&)> getGameInfoSpeedGoldCostModifier;
    /** Mirrors `gameInfo.speed.statCostModifiers[stat]` (`std::nullopt` if absent). */
    std::function<std::optional<float>(const GameInfo&, models::stats::Stat)>
        getGameInfoSpeedStatCostModifier;
    std::function<bool(const GameInfo&)> isGameInfoReligionEnabled;
    std::function<models::Religion*(const GameInfo&, const std::string& religionName)>
        getGameInfoReligion;

    // --- Civilization: general, stats, resources, notifications ---
    std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;
    std::function<std::string(const civilization::Civilization&)> getCivId;
    std::function<std::string(const civilization::Civilization&)> getCivName;
    std::function<std::string(const civilization::Civilization&)> getCivLeaderDisplayName;
    std::function<models::metadata::PlayerType(const civilization::Civilization&)>
        getCivPlayerType;
    std::function<bool(const civilization::Civilization&)> isCivCurrentPlayer;
    std::function<bool(const civilization::Civilization&)> isCivMajor;
    std::function<bool(const civilization::Civilization&)> isCivCityState;
    std::function<bool(const civilization::Civilization&)> isCivOneCityChallenger;
    std::function<bool(const civilization::Civilization&)> civHasEverOwnedOriginalCapital;
    std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
        isCivAtWarWith;
    std::function<int(const civilization::Civilization&)> getCivEraNumber;
    std::function<std::vector<civilization::Civilization*>(const civilization::Civilization&)>
        getCivKnownCivs;
    std::function<std::vector<city::City*>(const civilization::Civilization&)> getCivCities;
    std::function<bool(const civilization::Civilization&, models::stats::Stat, int amount)>
        hasCivStatToBuy;
    std::function<void(civilization::Civilization&, models::stats::Stat, int amount)> addCivStat;
    std::function<void(civilization::Civilization&, int amount)> addCivGold;
    std::function<int(const civilization::Civilization&, const std::string& resourceName)>
        getCivResourceAmount;
    std::function<gdx::OrderedMap<std::string, int>(const civilization::Civilization&)>
        getCivResourcesByName;
    std::function<void(civilization::Civilization&,
                       const models::ruleset::tile::TileResource&,
                       int amount)>
        civGainStockpiledResource;
    std::function<void(civilization::Civilization&)> updateCivResources;
    std::function<void(civilization::Civilization&)> updateCivViewableTiles;
    std::function<const models::ruleset::unit::BaseUnit*(
        const civilization::Civilization&, const std::string& unitName)>
        getCivEquivalentUnit;
    std::function<MapUnit*(civilization::Civilization&,
                           const HexCoord& position,
                           const models::ruleset::unit::BaseUnit& baseUnit,
                           std::optional<int> unitId,
                           MapUnit* copiedFrom)>
        placeUnitNearTile;
    std::function<city::City*(civilization::Civilization&,
                              const HexCoord& position,
                              MapUnit* foundingUnit)>
        addCivCity;
    std::function<void(civilization::Civilization&, const std::string& partName, int amount)>
        addCivSpaceshipPart;
    std::function<void(
        civilization::Civilization&,
        const std::string& text,
        const std::vector<models::ruleset::unique::TriggerNotificationAction>& actions,
        models::ruleset::unique::TriggerNotificationCategory category,
        const std::vector<std::string>& icons)>
        addCivNotification;

    // --- Civilization: Tech, Policies, Golden Ages ---
    std::function<std::optional<std::string>(const civilization::Civilization&)>
        getCivCurrentTechnologyName;
    std::function<const models::ruleset::tech::Technology*(const civilization::Civilization&)>
        getCivCurrentTechnology;
    std::function<int(const civilization::Civilization&)> getCivScienceFromGreatScientist;
    std::function<void(civilization::Civilization&, int scienceGain)> addCivScience;
    std::function<int(const civilization::Civilization&)> getCivCultureFromGreatWriter;
    std::function<void(civilization::Civilization&, int cultureGain)> addCivCulture;
    std::function<int(const civilization::Civilization&, int unmodifiedLength)>
        calculateCivGoldenAgeLength;

    // --- Civilization: Diplomacy ---
    /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.addInfluence(amount)`. */
    std::function<void(civilization::Civilization& civ,
                       const civilization::Civilization& otherCiv,
                       float amount)>
        addDiplomacyInfluence;
    /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.addModifier(modifier, amount)`. */
    std::function<void(civilization::Civilization& civ,
                       const civilization::Civilization& otherCiv,
                       const std::string& modifierName,
                       float amount)>
        addDiplomacyModifier;
    /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.hasFlag(flag)`. */
    std::function<bool(const civilization::Civilization& civ,
                       const civilization::Civilization& otherCiv,
                       const std::string& flagName)>
        diplomacyHasFlag;
    /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.setFlag(flag, amount, adjustWithGameSpeed)`. */
    std::function<void(civilization::Civilization& civ,
                       const civilization::Civilization& otherCiv,
                       const std::string& flagName,
                       int amount,
                       bool adjustWithGameSpeed)>
        diplomacySetFlag;

    // --- Civilization: ReligionManager ---
    std::function<bool(const civilization::Civilization&)> mayFoundReligionAtAll;
    std::function<bool(const civilization::Civilization&, const tile::Tile&)>
        mayFoundReligionHere;
    std::function<void(civilization::Civilization&, MapUnit& unit)> foundReligion;
    std::function<bool(const civilization::Civilization&)> mayEnhanceReligionAtAll;
    std::function<bool(const civilization::Civilization&, const tile::Tile&)>
        mayEnhanceReligionHere;
    std::function<void(civilization::Civilization&, MapUnit& unit)>
        useProphetForEnhancingReligion;
    std::function<bool(const civilization::Civilization&, const MapUnit& unit)>
        maySpreadReligionAtAll;
    std::function<bool(const civilization::Civilization&, const MapUnit& unit)>
        maySpreadReligionNow;
    std::function<int(const civilization::Civilization&)> remainingFoundableReligions;
    std::function<models::ruleset::unique::TriggerReligionState(
        const civilization::Civilization&)>
        getCivReligionState;
    std::function<const models::Religion*(const civilization::Civilization&)> getCivReligion;

    // --- Religion ---
    std::function<std::string(const models::Religion&)> getReligionDisplayName;
    std::function<bool(const models::Religion&)> isReligionPantheon;
    std::function<civilization::Civilization*(const models::Religion&)> getReligionFoundingCiv;

    // --- City: general, stats, constructions, religion ---
    std::function<civilization::Civilization*(const city::City&)> getCityCiv;
    std::function<std::string(const city::City&)> getCityName;
    std::function<HexCoord(const city::City&)> getCityLocation;
    std::function<tile::Tile*(const city::City&)> getCityCenterTile;
    std::function<bool(const city::City&)> isCityCapital;
    std::function<void(city::City&, bool isPuppet)> setCityPuppet;
    std::function<int(const city::City&)> getCityPopulation;
    std::function<bool(const city::City&, models::stats::Stat, int amount)> hasCityStatToBuy;
    std::function<void(city::City&, models::stats::Stat, int amount)> addCityStat;

    // CityConstructions
    std::function<bool(const city::City&)> isCityBuildingWonder;
    std::function<bool(const city::City&)> canCityConstructionBeHurried;
    std::function<std::string(const city::City&)> getCityCurrentConstructionName;
    /** Mirrors `city.cityConstructions.getConstruction(name) is Building`. */
    std::function<bool(const city::City&, const std::string& constructionName)>
        isCityConstructionBuilding;
    std::function<int(const city::City&, const std::string& constructionName)>
        getCityConstructionRemainingWork;
    std::function<void(city::City&, int productionPoints)> addCityProductionPoints;
    std::function<void(city::City&)> constructCityIfEnough;

    // CityReligionManager
    std::function<int(const city::City&, const std::string& religionName)>
        getCityFollowersOfOtherReligionsThan;
    std::function<const models::Religion*(const city::City&)> getCityMajorityReligion;
    std::function<void(city::City&, const std::string& religionName, int pressure)>
        addCityReligionPressure;
    std::function<void(city::City&, const std::string& religionName)>
        removeAllCityPressuresExceptFor;
    /** Mirrors `city.religion.getPressures()` returning map of religionName -> pressure. */
    std::function<gdx::OrderedMap<std::string, int>(const city::City&)> getCityReligionPressures;
    std::function<std::optional<std::string>(const city::City&)> getCityReligionHolyCityOf;
    std::function<bool(const city::City&)> isCityBlockedHolyCity;
    std::function<void(city::City&, bool blocked)> setCityBlockedHolyCity;

    // --- UnitMovement & Automation ---
    /** Mirrors `unit.movement.teleportTransportedUnitsTo(origin, destination)`. */
    std::function<void(MapUnit& unit, tile::Tile& origin, tile::Tile& destination)>
        teleportTransportedUnitsTo;
    /** Mirrors `UnitAutomation.automateUnitMoves(GameView(...).getMapUnitView(unit))`. */
    std::function<void(MapUnit& unit)> automateUnitMoves;
    /** Mirrors `UnitAutomation.automatedExplore(GameView(...).getMapUnitView(unit))`. */
    std::function<void(MapUnit& unit)> automatedExplore;
};

void setUnitActionRuntimeHooks(UnitActionRuntimeHooks hooks);
UnitActionRuntimeHooks getUnitActionRuntimeHooks();
void resetUnitActionRuntimeHooks();

/**
 * Evaluates and applies unit action modifiers (usage limits, movement cost, stat costs,
 * stockpiled resource costs, promotion removal, unit consumption, and UI/AI priority).
 *
 * Mirrors `com.unciv.logic.map.mapunit.actions.UnitActionModifiers` 1:1.
 */
class UnitActionModifiers {
public:
    using RuntimeHooks = UnitActionRuntimeHooks;

    static bool canUse(const MapUnit& unit, const models::ruleset::unique::Unique& actionUnique);

    static std::vector<const models::ruleset::unique::Unique*> getUsableUnitActionUniques(
        const MapUnit& unit, models::ruleset::unique::UniqueType actionUniqueType);

    /**
     * Checks if this action unique can be executed based on its action modifiers.
     * @param unit         The specific unit executing the action.
     * @param actionUnique Unique that defines the action.
     */
    static bool canActivateSideEffects(const MapUnit& unit,
                                       const models::ruleset::unique::Unique& actionUnique);

    static void activateSideEffects(MapUnit& unit,
                                    const models::ruleset::unique::Unique& actionUnique,
                                    bool defaultAllMovement = false);

    static std::string actionTextWithSideEffects(
        const std::string& originalText,
        const models::ruleset::unique::Unique& actionUnique,
        const MapUnit& unit);

    static std::string getSideEffectString(const MapUnit& unit,
                                           const models::ruleset::unique::Unique& actionUnique,
                                           bool defaultAllMovement = false);

    /**
     * The modder-set priority (`UnitActionPriority`) of the action stemming from [actionUnique],
     * if one applies. Pass [unit] as `nullptr` when the caller (e.g. UI) does not have a
     * logic-layer [MapUnit] - conditionals are then ignored.
     */
    static std::optional<float> getActionPriority(
        const MapUnit* unit, const models::ruleset::unique::Unique* actionUnique);

    static float getUseFrequency(const MapUnit* unit,
                                 const models::ruleset::unique::Unique* actionUnique,
                                 float defaultFrequency);

    // Runtime hook management forwarding to the shared `UnitActionRuntimeHooks` registry.
    static void setRuntimeHooks(RuntimeHooks hooks) {
        setUnitActionRuntimeHooks(std::move(hooks));
    }
    static RuntimeHooks getRuntimeHooks() { return getUnitActionRuntimeHooks(); }
    static void resetRuntimeHooks() { resetUnitActionRuntimeHooks(); }

private:
    static int getMovementPointsToUse(const MapUnit& unit,
                                      const models::ruleset::unique::Unique& actionUnique,
                                      bool defaultAllMovement = false);

    static int getMovementPointsRequired(const models::ruleset::unique::Unique& actionUnique);

    static bool canSpendStatsCost(const MapUnit& unit,
                                  const models::ruleset::unique::Unique& actionUnique);

    static bool canSpendStockpileCost(const MapUnit& unit,
                                      const models::ruleset::unique::Unique& actionUnique);

    /** Returns `std::nullopt` if usages are not limited. */
    static std::optional<int> usagesLeft(const MapUnit& unit,
                                         const models::ruleset::unique::Unique& actionUnique);

    static std::optional<int> getMaxUsages(const MapUnit& unit,
                                           const models::ruleset::unique::Unique& actionUnique);
};

} // namespace unciv::logic::map::mapunit::actions
