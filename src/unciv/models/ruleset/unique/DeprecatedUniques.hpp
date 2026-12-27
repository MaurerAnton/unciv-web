#pragma once

#include "gdx/KotlinCompat.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unique {

/**
 * Fully deprecated uniques that no longer work and have been removed from UniqueType.
 *
 * Mirrors com.unciv.models.ruleset.unique.DeprecatedUniqueType 1:1.
 *
 * These are kept here so that:
 * 1. UniqueValidator can still warn mod authors to update them.
 * 2. UniqueAutoUpdater can still auto-update them to current equivalents.
 *
 * Unlike UniqueType entries annotated with DeprecationLevel.WARNING ("half-deprecated" - still
 * functional), entries here no longer match any game logic and produce ErrorOptionsOnly errors
 * in the mod checker.
 *
 * Underlying type intentionally remains default `int` for forward-declaration compatibility.
 */
enum class DeprecatedUniqueType {
    FoodConsumptionBySpecialists,
    TripleGoldFromEncampmentsAndCities,
    DoublesGoldFromCapturingCity,
    TriggerUponDeclaringWar,
    MayParadropOld,
    StrategicResourcesIncrease,
    DoubleResourceProduced,
    BuildingMaintenanceOld,
    RemoveAnnexUnhappiness,
    StrengthWhenStacked,
    ConditionalBetweenHappiness,
    ConditionalAboveHappiness,
    ConditionalBelowHappiness,
    HiddenBeforeAmountPolicies,
    UnitStartingExperienceOld,
    CityStateCanBeBoughtForGoldOld,
    DefenceBonusWhenEmbarked,
    HiddenWithoutVictoryType,
    HiddenWithoutReligion,
    HiddenWithoutEspionage,
    ConditionalCivFilterOld,
    OneTimeUnitGainMovementOld,
    OneTimeUnitRemovePromotionOld,
    OneTimeUnitGainPromotionOld,
    OneTimeUnitSpecialUpgradeOld,
    OneTimeUnitHealOld,
    OneTimeUnitDamageOld,
    OneTimeUnitGainXPOld,
    OneTimeUnitUpgradeOld,
    OneTimeUnitLoseMovementOld,
    NaturalWonderConvertNeighborsExcept,
    ConditionalAdjacentToOld,
    ConditionalNotAdjacentToOld,
    TakesOverAdjacentTiles,
    NoDamagePenalty,
    MayWithdraw,
    ConditionalCountableGreaterThan,
    ConditionalBeforeTurnsOld,
    ConditionalAfterTurnsOld,
    ProvidesGoldWheneverGreatPersonExpended,
    ProvidesStatsWheneverGreatPersonExpended,
    OneTimeGainStatSpeed,
    ConditionalWhenAboveAmountStatResourceSpeed,
    ConditionalWhenBelowAmountStatResourceSpeed,
    ConditionalWhenBetweenStatResourceSpeed,
    StatsWhenAdoptingReligionSpeed,
    GrantsGoldToFirstToDiscover,
    GoldWhenDiscoveringNaturalWonder,
    RequiresBuildingInAllCities,
    RequiresBuildingInSomeCities,
    CanOnlyBeBuiltInCertainCities,
    TriggerUponResearchOld,
    StrengthBonusVsCityStates,
    ConditionalNeighborTilesAnd,
    ConditionalInTilesAnd,
    HiddenAfterGreatProphet,
    TileImprovementTime,
    CanActionSeveralTimes,
    UnitStartingActions,
    ReceiveFreeUnitWhenDiscoveringTech,
    UnhappinessFromCitiesDoubled,
    NormalVisionWhenEmbarked,
    StartGoldenAge,
    ConstructImprovementConsumingUnit,
    OldImprovementMaintenance,
    HappinessPer2Policies,
    DoubleHappinessFromNaturalWonders,
    AvailableAfterCertainTurns,
    HiddenBeforePantheon,
    HiddenAfterPantheon,
    CityStateStatsPerTurn,
    CityStateStatsPerCity,
    CityStateHappiness,
    EnemyLandUnitsSpendExtraMovementDepreciated,
    CanConstructIfNoOtherActions,
    ProductionToScienceConversionBonus,
    DoubleStatsFromNaturalWonders,
    EnablesGoldProduction,
    EnablesScienceProduction,
    UnitsFightFullStrengthWhenDamaged,
    StrengthWithinTilesOfTile,
    StatsWithResource,
    CanOnlyBeBuiltInAnnexedCities,
    DefenceBonusWhenEmbarkedCivwide,
    DisembarkCostDeprecated,
    ChanceToRecruitBarbarianFromEncampment,
    ChanceToRecruitNavalBarbarian,
    AttackFromSea,
    SixTilesAlwaysVisible,
    ResistsNukes,
    DestroyableByNukes,
    ConditionalSpecialistCount,
    ConditionalFollowerCount,
    TimedAttackStrength,
    EmbarkedUnitsMayEnterOcean,
    EmbarkAndEnterOcean,
    UnhappinessFromPopulationPercentageChange,
    UnhappinessFromSpecialistsPercentageChange,
    GreatPersonPointPercentageDeprecated,
    GoldBonusFromTradeRoutesDeprecated,
    StatsFromXPopulation,
    IncompatibleWith,
    NotDisplayedWithout,
    UnlockedWith,
    Requires,
    CannotBeBuiltWith,
    RequiresAnotherBuilding,
    BonusForUnitsInRadius,
    Indestructible,
    StatsFromWondersDeprecated,
    StatsForBuildingsWithFollowers,
    PercentProductionBuildingsInCapitalDeprecated,
    CarryOverFoodDeprecated,
    CarryOverFoodAlsoDeprecated,
    BorderGrowthPercentageWithoutPercentageSign,
    DecreasedAcquiringTilesCost,
    CostOfNaturalBorderGrowth,
    TileCostPercentageDiscount,
    BuyUnitsDiscountDeprecated,
    StrengthForGarrisonedCitiesAttacking,
    PopulationLossFromNukesDeprecated,
    NaturalReligionSpreadStrengthWith,
    HealInTiles,
    NoMovementToPillageMelee,
    HealAdjacentUnitsDeprecated,
    DamagesAdjacentEnemyUnitsOld,
    GoldenAgeLengthIncreased,
    StrengthForCitiesDefending,
    StrengthForCitiesAttacking,
    StrengthFromAdjacentUnits,
    ReducedUpgradingGoldCost,
    DoubleGoldFromTradeMissions,
    DefensiveBuilding25,
    DecreasedRoadMaintenanceDeprecated,
    DecreasedBuildingMaintenanceDeprecated,
    BonusHappinessFromLuxuryDeprecated,
    LessPolicyCostDeprecated,
    LessPolicyCostDeprecated2,
    CityStateResourcesDeprecated,
    CityStateInfluenceDegradationDeprecated,
    CityStateLuxuryHappinessDeprecated,
    StatPercentSignedFromObject,
    AllStatsSignedPercentFromObject,
    StatsFromCitiesBefore,
    ExcessHappinessToCultureDeprecated,
    NotDisplayedUnlessOtherBuildingBuilt,
    FoodConsumptionBySpecialistsDeprecated,
    CannotEnterOceanUntilAstronomy,
    RequiresTechToBuildOnTile,
    BuyUnitsIncreasingCostEra,
    StatsOnTileWithTech,
    StatsWithTech,
    DamagesAdjacentEnemyUnitsForExactlyThirtyDamage,
    ProvidesFreeBuildings,
    StatPercentBonusCitiesDeprecated,
    StatPercentBonusCitiesDeprecated2,
    StatPercentBonusCitiesDeprecatedWhileEmpireHappy,
    FreeStatBuildingsDeprecated,
    FreeSpecificBuildingsDeprecated,
    StrengthAttacking,
    StrengthDefending,
    StrengthDefendingUnitFilter,
    DamageForUnits,
    StrengthGoldenAge,
    StrengthDefenseTiles,
    StrengthIn,
    StrengthUnitsTiles,
    StrengthVsCities,
    MovementUnits,
    MovementGoldenAge,
    SightUnits,
    VisibilityRange,
    LimitedVisibility,
    SpreadReligionStrengthUnits,
    PercentProductionUnitsDeprecated,
    PercentProductionStatBuildings,
    PercentProductionConstructions,
    PercentProductionBuildingName,
    PercentProductionConstructionsCities,
    DoubleMovementCoast,
    DoubleMovementForestJungle,
    DoubleMovementSnowTundraHill,
    StrengthPlus,
    StrengthMin,
    StrengthPlusVs,
    StrengthMinVs,
    CombatBonus,
    EmbarkedUnitMovement1,
    EmbarkedUnitMovement2,
    UnhappinessFromPopulationPercentageChangeOld1,
    UnhappinessFromPopulationPercentageChangeOld2,
    GrowthPercentBonusPositive,
    GrowthPercentBonusWhenNotAtWar,
    DecreasedUnitMaintenanceCostsByFilter,
    DecreasedUnitMaintenanceCostsGlobally,
    StatsFromSpecialistDeprecated,
    StatBonusForNumberOfSpecialists,
    BonuxXPGain,
    BonusXPGainForUnits,
    UnitMaintenanceDiscountGlobal,
    Plus1SightForAutoupdates,
    PlusSightForAutoupdates,
    PlusSightForAutoupdates2,
    Plus2SightForAutoupdates,
    CanBuildImprovementsOnTiles,
    BonusHappinessFromLuxuryDeprecated2,
    ScienceGainedResearchAgreementsDeprecated,
    DecreasedUnitMaintenanceCostsGlobally2,
    FoodConsumptionBySpecialistsDeprecated2,
    StrengthForGarrisonedCitiesAttackingDeprecated
};

inline constexpr std::size_t DEPRECATED_UNIQUE_TYPE_COUNT = 210;

/** Replacement payload mirroring Kotlin's ReplaceWith annotation on DeprecatedUniqueType. */
struct DeprecatedUniqueReplaceWith {
    std::string expression;

    bool operator==(const DeprecatedUniqueReplaceWith& other) const = default;
};

/** Deprecation metadata mirroring Kotlin's @Deprecated annotation on DeprecatedUniqueType. */
struct DeprecatedUniqueAnnotation {
    enum class Level {
        Warning,
        Error,
        Hidden
    };

    std::string message;
    DeprecatedUniqueReplaceWith replaceWith;
    Level level = Level::Error;

    bool operator==(const DeprecatedUniqueAnnotation& other) const = default;
};

/** Full metadata record for a DeprecatedUniqueType enum entry. */
struct DeprecatedUniqueMetadata {
    DeprecatedUniqueType type = DeprecatedUniqueType::FoodConsumptionBySpecialists;
    std::string name;
    std::string text;
    std::string placeholderText;
    /** Target enum names retained for copy-paste compatibility with UniqueType. */
    std::vector<std::string> targetNames;
    /** Flag enum names retained for copy-paste compatibility (e.g. "HiddenToUsers"). */
    std::vector<std::string> flagNames;
    std::optional<std::string> docDescription;
    DeprecatedUniqueAnnotation deprecation;
};

/**
 * Companion utilities and metadata lookups for DeprecatedUniqueType.
 * Mirrors DeprecatedUniqueType properties and companion object in DeprecatedUniques.kt.
 */
class DeprecatedUniqueTypeUtil {
public:
    /** All 210 DeprecatedUniqueType entries in canonical declaration order. */
    static const std::array<DeprecatedUniqueType, DEPRECATED_UNIQUE_TYPE_COUNT>& entries();

    /** Alias for entries() matching Java/Kotlin values(). */
    static const std::array<DeprecatedUniqueType, DEPRECATED_UNIQUE_TYPE_COUNT>& values();

    /** Returns full metadata for the given DeprecatedUniqueType. */
    static const DeprecatedUniqueMetadata& metadata(DeprecatedUniqueType type);

    /** Returns the Kotlin enum constant name (DeprecatedUniqueType.name). */
    static const std::string& name(DeprecatedUniqueType type);

    /** Returns the unique pattern text (DeprecatedUniqueType.text). */
    static const std::string& text(DeprecatedUniqueType type);

    /** Returns text.getPlaceholderText() (DeprecatedUniqueType.placeholderText). */
    static const std::string& placeholderText(DeprecatedUniqueType type);

    /** Returns the retained target names for this deprecated unique entry. */
    static const std::vector<std::string>& targetNames(DeprecatedUniqueType type);

    /** Returns the retained flag names for this deprecated unique entry. */
    static const std::vector<std::string>& flagNames(DeprecatedUniqueType type);

    /** Returns true if this deprecated unique carries a flag with the given name. */
    static bool hasFlagName(DeprecatedUniqueType type, std::string_view flagName);

    /** Convenience check matching UniqueFlag.HiddenToUsers membership. */
    static bool isHiddenToUsers(DeprecatedUniqueType type);

    /** Returns optional documentation string (DeprecatedUniqueType.docDescription). */
    static const std::optional<std::string>& docDescription(DeprecatedUniqueType type);

    /** Mirrors DeprecatedUniqueType.getDeprecationAnnotation(). */
    static std::optional<DeprecatedUniqueAnnotation> getDeprecationAnnotation(
        DeprecatedUniqueType type);

    /** Direct reference accessor to the deprecation annotation metadata. */
    static const DeprecatedUniqueAnnotation& deprecationAnnotation(DeprecatedUniqueType type);

    /** Mirrors DeprecatedUniqueType.replacementText (annotation.replaceWith.expression). */
    static const std::string& replacementText(DeprecatedUniqueType type);

    /**
     * Lookup from placeholderText to DeprecatedUniqueType, mirroring
     * DeprecatedUniqueType.uniqueTypeMap = entries.associateBy { it.placeholderText }.
     */
    static const gdx::OrderedMap<std::string, DeprecatedUniqueType>& uniqueTypeMap();

    /** Looks up a DeprecatedUniqueType by its placeholderText, or std::nullopt if absent. */
    static std::optional<DeprecatedUniqueType> fromPlaceholderText(
        std::string_view placeholderTextStr);

    /** Safe lookup by exact enum constant name. */
    static std::optional<DeprecatedUniqueType> safeValueOf(std::string_view enumName);

    /** Exact lookup by enum constant name; throws std::invalid_argument if not found. */
    static DeprecatedUniqueType valueOf(std::string_view enumName);

    /** Returns true iff enumName matches a DeprecatedUniqueType constant name. */
    static bool isValid(std::string_view enumName);

    static nlohmann::json toJson(DeprecatedUniqueType type);
    static DeprecatedUniqueType fromJson(const nlohmann::json& j);
};

// Free helper functions in unciv::models::ruleset::unique for ergonomic ADL access.
const DeprecatedUniqueMetadata& deprecatedUniqueMetadata(DeprecatedUniqueType type);
const std::string& deprecatedUniqueName(DeprecatedUniqueType type);
const std::string& deprecatedUniqueText(DeprecatedUniqueType type);
const std::string& deprecatedUniquePlaceholderText(DeprecatedUniqueType type);
const std::string& deprecatedUniqueReplacementText(DeprecatedUniqueType type);
std::optional<DeprecatedUniqueAnnotation> deprecatedUniqueAnnotation(DeprecatedUniqueType type);
const gdx::OrderedMap<std::string, DeprecatedUniqueType>& deprecatedUniqueTypeMap();
std::optional<DeprecatedUniqueType> deprecatedUniqueFromPlaceholderText(
    std::string_view placeholderTextStr);
std::optional<DeprecatedUniqueType> deprecatedUniqueSafeValueOf(std::string_view enumName);
DeprecatedUniqueType deprecatedUniqueValueOf(std::string_view enumName);

std::string toString(DeprecatedUniqueType type);
std::ostream& operator<<(std::ostream& os, DeprecatedUniqueType type);

void to_json(nlohmann::json& j, DeprecatedUniqueType type);
void from_json(const nlohmann::json& j, DeprecatedUniqueType& type);

} // namespace unciv::models::ruleset::unique
