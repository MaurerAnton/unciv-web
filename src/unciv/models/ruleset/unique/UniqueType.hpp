#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/UniqueFlag.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unique {

/**
 * Ordinal determines severity - ordered from least to most severe, so callers can use `>=`.
 *
 * Mirrors `com.unciv.models.ruleset.unique.UniqueType.UniqueParameterErrorSeverity`.
 */
enum class UniqueParameterErrorSeverity {
    /**
     * This is a warning, regardless of what ruleset we're in.
     * This is for filters that can also potentially accept free text, like UnitFilter and TileFilter.
     */
    PossibleFilteringUnique,

    /**
     * An error, but only because of other information in the current ruleset.
     * This means that if this is an add-on to a different mod, it could be correct.
     * This is a problem like "unit/resource/tech name doesn't exist in ruleset" - definite bug.
     */
    RulesetSpecific,

    /**
     * An error, regardless of the ruleset we're in.
     * This is a problem like "numbers don't parse", "stat isn't stat", "city filter not applicable".
     */
    RulesetInvariant
};

inline constexpr std::size_t UNIQUE_PARAMETER_ERROR_SEVERITY_COUNT = 3;

/**
 * Deprecation severity level mirroring `kotlin.DeprecationLevel`.
 * Named in CamelCase to avoid colliding with Windows `ERROR` macro.
 */
enum class DeprecationLevel {
    Warning,
    Error,
    Hidden
};

/** Mirrors `kotlin.ReplaceWith`. */
struct ReplaceWith {
    std::string expression;
    std::vector<std::string> imports;
};

/** Mirrors Kotlin `@Deprecated` annotation metadata retrieved via `getDeprecationAnnotation()`. */
struct DeprecationAnnotation {
    std::string message;
    ReplaceWith replaceWith;
    DeprecationLevel level = DeprecationLevel::Warning;
};

/**
 * Enumerates every built-in Unique template recognized by Unciv.
 *
 * Mirrors `com.unciv.models.ruleset.unique.UniqueType` (all 647 entries in exact declaration order).
 * Underlying type intentionally remains default `int` to match `ForwardDecls.hpp`.
 * Full metadata tables and lookup maps live in `UniqueType.cpp` to keep header compile time fast.
 */
enum class UniqueType {
    // === 01 GLOBAL UNIQUES ===
    Stats,
    StatsPerCity,
    StatsFromSpecialist,
    StatsPerPopulation,
    StatsPerPolicies,
    StatsPerStat,
    StatsFromCitiesOnSpecificTiles,
    StatsFromBuildings,
    StatsFromTiles,
    StatsFromTilesWithout,
    StatsFromObject,
    StatsFromTradeRoute,
    StatsFromGlobalCitiesFollowingReligion,
    StatsFromGlobalFollowers,
    StatPercentBonus,
    StatPercentBonusCities,
    StatPercentFromObject,
    StatPercentFromObjectToResource,
    AllStatsPercentFromObject,
    StatPercentFromReligionFollowers,
    BonusStatsFromCityStates,
    StatPercentFromTradeRoutes,
    NullifiesStat,
    NullifiesGrowth,
    PercentProductionBuildings,
    PercentProductionUnits,
    PercentProductionWonders,
    PercentProductionBuildingsInCapital,
    PercentYieldFromPillaging,
    PercentHealthFromPillaging,
    CityStateMilitaryUnits,
    CityStateUniqueLuxury,
    CityStateGiftedUnitsStartWithXp,
    CityStateMoreGiftedUnits,
    CityStateGoldGiftsProvideMoreInfluence,
    CityStateCanBeBoughtForGold,
    CityStateTerritoryAlwaysFriendly,
    CityStateCanGiftGreatPeople,
    CityStateInfluenceDegradation,
    CityStateRestingPoint,
    CityStateStatPercent,
    CityStateResources,
    CityStateLuxuryHappiness,
    CityStateInfluenceRecoversTwiceNormalRate,
    CityStateInfluenceGainWhenAfraid,
    CityStateEasilyIntimidatedByForce,
    GrowthPercentBonus,
    CarryOverFood,
    FoodConsumptionByPopulation,
    UnhappinessFromCitiesPercentage,
    UnhappinessFromPopulationTypePercentageChange,
    BonusHappinessFromLuxury,
    RetainHappinessFromLuxury,
    ExcessHappinessToGlobalStat,
    CannotBuildUnits,
    EnablesConstructionOfSpaceshipParts,
    BuyUnitsIncreasingCost,
    BuyBuildingsIncreasingCost,
    BuyUnitsForAmountStat,
    BuyBuildingsForAmountStat,
    BuyUnitsWithStat,
    BuyBuildingsWithStat,
    BuyUnitsByProductionCost,
    BuyBuildingsByProductionCost,
    BuyItemsDiscount,
    BuyBuildingsDiscount,
    BuyUnitsDiscount,
    EnablesStatProduction,
    ProductionToStatConversionBonus,
    RoadMovementSpeed,
    RoadsConnectAcrossRivers,
    RoadMaintenance,
    NoImprovementMaintenanceInSpecificTiles,
    SpecificImprovementTime,
    ImprovementTimeIncrease,
    GainFreeBuildings,
    BuildingMaintenance,
    RemoveBuilding,
    OneTimeSellBuilding,
    BorderGrowthPercentage,
    TileCostPercentage,
    LessPolicyCostFromCities,
    LessPolicyCost,
    LessTechCostFromCities,
    LessTechCost,
    StatsFromNaturalWonders,
    StatBonusWhenDiscoveringNaturalWonder,
    GreatPersonPointPercentage,
    PercentGoldFromTradeMissions,
    GreatGeneralProvidesDoubleCombatBonus,
    MayanGainGreatPerson,
    MayanCalendarDisplay,
    BaseUnitSupply,
    UnitSupplyPerPop,
    UnitSupplyPerCity,
    FreeUnits,
    UnitsInCitiesNoMaintenance,
    LandUnitEmbarkation,
    UnitsMayEnterOcean,
    LandUnitsCrossTerrainAfterUnitGained,
    EnemyUnitsSpendExtraMovement,
    UnitStartingExperience,
    UnitStartingPromotions,
    CityHealingUnits,
    XPForPromotionModifier,
    BetterDefensiveBuildings,
    StrengthForCities,
    ConsumesResources,
    ProvidesResources,
    CostsResources,
    PercentResourceProduction,
    EnablesEmbassies,
    RequiresEmbassiesForDiplomacy,
    EnablesOpenBorders,
    EnablesResearchAgreements,
    ScienceFromResearchAgreements,
    EnablesDefensivePacts,
    GreatPersonBoostWithFriendship,
    OtherCivsCityStateRelationsDegradeFaster,
    GainInfluenceWithUnitGiftToCityState,
    RestingPointOfCityStatesFollowingReligionChange,
    NotifiedOfBarbarianEncampments,
    GoldFromEncampmentsAndCities,
    GainFromEncampment,
    GainFromDefeatingUnit,
    DisablesReligion,
    FreeExtraBeliefs,
    FreeExtraAnyBeliefs,
    StatsWhenAdoptingReligion,
    NaturalReligionSpreadStrength,
    ReligionSpreadDistance,
    MayNotGenerateGreatProphet,
    FaithCostOfGreatProphetChange,
    SpyEffectiveness,
    EnemySpyEffectiveness,
    CounterIntelligenceEffectiveness,
    EnemyCounterEffectiveness,
    SpyStartingLevel,
    CounterIntelligenceSpyRankBonus,
    StartingTech,
    StartsWithTech,
    StartsWithPolicy,
    StartBias,
    TriggersVictory,
    TriggersCulturalVictory,
    MayBuyConstructionsInPuppets,
    MayNotAnnexCities,
    BorrowsCityNames,
    CitiesAreRazedXTimesFaster,
    TechBoostWhenScientificBuildingsBuiltInCapital,
    ResearchableMultipleTimes,
    GoldenAgeLength,
    PopulationLossFromNukes,
    GarrisonDamageFromNukes,
    SpawnRebels,
    OnlyFirstAvailableChoiceIsChosen,

    // === 02 CONSTRUCTION UNIQUES ===
    Unbuildable,
    CannotBePurchased,
    CanBePurchasedWithStat,
    CanBePurchasedForAmountStat,
    MaxNumberBuildable,
    OnlyAvailable,
    Unavailable,
    CannotBuildBuildings,
    ConvertFoodToProductionWhenConstructed,
    RequiresPopulation,
    TriggersAlertOnStart,
    TriggersAlertOnCompletion,

    // === 03 BUILDING UNIQUES ===
    CostIncreasesPerCity,
    CostIncreasesWhenBuilt,
    CostPercentageChange,
    CanOnlyBeBuiltWhen,
    MustHaveOwnedWithinTiles,
    EnablesNuclearWeapons,
    MustBeOn,
    MustNotBeOn,
    MustBeNextTo,
    MustNotBeNextTo,
    Unsellable,
    ObsoleteWith,
    IndicatesCapital,
    MovesToNewCapital,
    ProvidesExtraLuxuryFromCityResources,
    DestroyedWhenCityCaptured,
    NotDestroyedWhenCityCaptured,
    GoldFromCapturingCity,
    RemovesAnnexUnhappiness,
    ConnectTradeRoutes,
    GainBuildingWhereBuildable,
    CreatesOneImprovement,

    // === 04 UNIT UNIQUES ===
    FoundCity,
    FoundPuppetCity,
    ConstructImprovementInstantly,
    CreateWaterImprovements,
    BuildImprovements,
    CanSpreadReligion,
    CanRemoveHeresy,
    MayFoundReligion,
    MayEnhanceReligion,
    AddInCapital,
    PreventSpreadingReligion,
    RemoveOtherReligions,
    MayParadrop,
    CanAirsweep,
    CanSpeedupConstruction,
    CanSpeedupWonderConstruction,
    CanHurryResearch,
    CanHurryPolicy,
    CanTradeWithCityStateForGoldAndInfluence,
    CanTransform,
    AutomationPrimaryAction,
    Strength,
    StrengthAmount,
    StrengthNearCapital,
    FlankAttackBonus,
    StrengthForAdjacentEnemies,
    StrengthBonusInRadius,
    AdditionalAttacks,
    Movement,
    Sight,
    Range,
    AirInterceptionRange,
    Heal,
    ExtraRangedAttack,
    SpreadReligionStrength,
    StatsWhenSpreading,
    CanOnlyAttackUnits,
    CanOnlyAttackTiles,
    CannotAttack,
    MustSetUp,
    SelfDestructs,
    AttackAcrossCoast,
    AttackOnSea,
    AttackAcrossRiver,
    BlastRadius,
    IndirectFire,
    NuclearWeapon,
    NoDefensiveTerrainBonus,
    NoDefensiveTerrainPenalty,
    NoDamagePenaltyWoundedUnits,
    Uncapturable,
    WithdrawsBeforeMeleeCombat,
    CannotCaptureCities,
    CannotPillage,
    CanDestroyCities,
    NoMovementToPillage,
    CanMoveAfterAttacking,
    TransferMovement,
    CanMoveImmediatelyOnceBought,
    HealsOutsideFriendlyTerritory,
    HealingEffectsDoubled,
    HealsAfterKilling,
    HealOnlyByPillaging,
    HealsEvenAfterAction,
    HealAdjacentUnits,
    NoSight,
    CanSeeOverObstacles,
    CarryAirUnits,
    CarryExtraAirUnits,
    CannotBeCarriedBy,
    ChanceInterceptAirAttacks,
    DamageFromInterceptionReduced,
    DamageWhenIntercepting,
    ExtraInterceptionsPerTurn,
    CannotBeIntercepted,
    CannotInterceptUnits,
    StrengthWhenAirsweep,
    UnitMaintenanceDiscount,
    UnitUpgradeCost,
    DamageUnitsPlunder,
    CaptureCityPlunder,
    KillUnitPlunder,
    KillUnitPlunderNearCity,
    KillUnitCapture,
    FlatXPGain,
    PercentageXPGain,
    GreatPersonFromCombat,
    GreatPersonEarnedFaster,
    Invisible,
    InvisibleToNonAdjacent,
    CanSeeInvisibleUnits,
    RuinsUpgrade,
    CanUpgrade,
    CannotUpgrade,
    DestroysImprovementUponAttack,
    CannotMove,
    DoubleMovementOnTerrain,
    AllTilesCost1Move,
    CanMoveOnWater,
    CanPassImpassable,
    IgnoresTerrainCost,
    IgnoresZOC,
    RoughTerrainPenalty,
    CanEnterIceTiles,
    CannotEmbark,
    CannotEnterOcean,
    CanEnterForeignTiles,
    CanEnterForeignTilesButLosesReligiousStrength,
    ReducedDisembarkCost,
    ReducedEmbarkCost,
    ForestsAndJunglesAreRoads,
    IgnoreHillMovementCost,
    CannotBeBarbarian,
    ReligiousUnit,
    SpaceshipPart,
    TakeReligionOverBirthCity,
    CannotBeHurried,
    GreatPerson,
    GPPointPool,

    // === 05 UNIT ACTION MODIFIERS ===
    UnitActionConsumeUnit,
    UnitActionMovementCost,
    UnitActionMovementCostAll,
    UnitActionMovementCostRequired,
    UnitActionStatsCost,
    UnitActionStockpileCost,
    UnitActionRemovingPromotion,
    UnitActionOnce,
    UnitActionLimitedTimes,
    UnitActionExtraLimitedTimes,
    UnitActionAfterWhichConsumed,

    // === 06 TILE UNIQUES ===
    NaturalWonderNeighborCount,
    NaturalWonderNeighborsRange,
    NaturalWonderSmallerLandmass,
    NaturalWonderLargerLandmass,
    NaturalWonderLatitude,
    NaturalWonderGroups,
    NaturalWonderConvertNeighbors,
    GrantsStatsToFirstToDiscover,
    DamagesContainingUnits,
    TerrainGrantsPromotion,
    GrantsCityStrength,
    ProductionBonusWhenRemoved,
    Vegetation,
    TileProvidesYieldWithoutPopulation,
    NullifyYields,
    RestrictedBuildableImprovements,
    BlocksLineOfSightAtSameElevation,
    VisibilityElevation,
    OverrideFertility,
    AddFertility,
    RegionRequirePercentSingleType,
    RegionRequirePercentTwoTypes,
    RegionRequireFirstLessThanSecond,
    IgnoreBaseTerrainForRegion,
    RegionExtraResource,
    BlocksResources,
    ChangesTerrain,
    HasQuality,
    NoNaturalGeneration,
    TileGenerationConditions,
    OccursInChains,
    OccursInGroups,
    MajorStrategicFrequency,
    RareFeature,
    DestroyableByNukesChance,
    FreshWater,
    RoughTerrain,
    CoastalWater,
    ExcludedFromMapEditor,
    ResourceAmountOnTiles,
    CityStateOnlyResource,
    Stockpiled,
    CityResource,
    CannotBeTraded,
    NotShownOnWorldScreen,
    ResourceWeighting,
    MinorDepositWeighting,
    LuxuryWeightingForCityStates,
    LuxurySpecialPlacement,
    ResourceFrequency,
    StrategicBalanceResource,
    AiWillSellAt,
    AiWillBuyAt,
    ImprovementBuildableByFreshWater,
    ImprovementStatsOnTile,
    ImprovementStatsForAdjacencies,
    EnsureMinimumStats,
    CanBuildOutsideBorders,
    CanBuildJustOutsideBorders,
    CanOnlyBeBuiltOnTile,
    CannotBuildOnTile,
    CanOnlyImproveResource,
    NoFeatureRemovalNeeded,
    RemovesFeaturesIfBuilt,
    DefensiveBonus,
    ImprovementMaintenance,
    ImprovementAllMaintenance,
    DamagesAdjacentEnemyUnits,
    GreatImprovement,
    IsAncientRuinsEquivalent,
    IsBarbarianCampEquivalent,
    Unpillagable,
    PillageYieldRandom,
    PillageYieldFixed,
    DestroyedWhenPillaged,
    Irremovable,
    AutomatedUnitsWillNotReplace,
    ImprovesResources,

    // === 07 PERSONALITY UNIQUES ===
    WillNotBuild,
    PersonalityAiWeight,

    // === 08 CONDITIONALS ===
    ConditionalEveryTurns,
    ConditionalBeforeTurns,
    ConditionalAfterTurns,
    ConditionalSpeed,
    ConditionalDifficulty,
    ConditionalDifficultyOrHigher,
    ConditionalDifficultyOrLower,
    ConditionalVictoryEnabled,
    ConditionalVictoryDisabled,
    ConditionalReligionEnabled,
    ConditionalReligionDisabled,
    ConditionalEspionageEnabled,
    ConditionalEspionageDisabled,
    ConditionalNuclearWeaponsEnabled,
    ConditionalNuclearWeaponsDisabled,
    ConditionalChance,
    ConditionalTutorialsEnabled,
    ConditionalTutorialCompleted,
    ConditionalCivFilter,
    ConditionalWar,
    ConditionalNotWar,
    ConditionalGoldenAge,
    ConditionalNotGoldenAge,
    ConditionalWLTKD,
    ConditionalHappy,
    ConditionalDuringEra,
    ConditionalBeforeEra,
    ConditionalStartingFromEra,
    ConditionalIfStartingInEra,
    ConditionalFirstCivToResearch,
    ConditionalTech,
    ConditionalNoTech,
    ConditionalWhileResearching,
    ConditionalFirstCivToAdopt,
    ConditionalNoCivAdopted,
    ConditionalAfterPolicyOrBelief,
    ConditionalBeforePolicyOrBelief,
    ConditionalBeforePantheon,
    ConditionalAfterPantheon,
    ConditionalBeforeReligion,
    ConditionalAfterReligion,
    ConditionalBeforeEnhancingReligion,
    ConditionalAfterEnhancingReligion,
    ConditionalAfterGeneratingGreatProphet,
    ConditionalBuildingBuilt,
    ConditionalBuildingNotBuilt,
    ConditionalBuildingBuiltAll,
    ConditionalBuildingBuiltAmount,
    ConditionalBuildingBuiltByAnybody,
    ConditionalBuildingNotBuiltByAnybody,
    ConditionalWithResource,
    ConditionalWithoutResource,
    ConditionalInternationalProjectPlurality,
    ConditionalInternationalProjectContributionAbove,
    ConditionalWhenAboveAmountStatResource,
    ConditionalWhenBelowAmountStatResource,
    ConditionalWhenBetweenStatResource,
    ConditionalInThisCity,
    ConditionalCityFilter,
    ConditionalCityConnected,
    ConditionalCityReligion,
    ConditionalCityNotReligion,
    ConditionalCityMajorReligion,
    ConditionalCityEnhancedReligion,
    ConditionalCityThisReligion,
    ConditionalCityWithBuilding,
    ConditionalCityWithoutBuilding,
    ConditionalPopulationFilter,
    ConditionalExactPopulationFilter,
    ConditionalBetweenPopulationFilter,
    ConditionalBelowPopulationFilter,
    ConditionalWhenGarrisoned,
    ConditionalOurUnit,
    ConditionalOurUnitOnUnit,
    ConditionalUnitWithPromotion,
    ConditionalUnitWithoutPromotion,
    ConditionalVsCity,
    ConditionalVsUnits,
    ConditionalVsCombatant,
    ConditionalVsLargerCiv,
    ConditionalAttacking,
    ConditionalDefending,
    ConditionalFightingInTiles,
    ConditionalForeignContinent,
    ConditionalAdjacentUnit,
    ConditionalAboveHP,
    ConditionalBelowHP,
    ConditionalBelowMovement,
    ConditionalAboveMovement,
    ConditionalHasNotUsedOtherActions,
    ConditionalStackedWithUnit,
    ConditionalNotStackedWithUnit,
    ConditionalNeighborTiles,
    ConditionalInTiles,
    ConditionalInTilesNot,
    ConditionalNearTiles,
    ConditionalAdjacentTo,
    ConditionalNotAdjacentTo,
    ConditionalOnWaterMaps,
    ConditionalInRegionOfType,
    ConditionalInRegionExceptOfType,
    ConditionalCountableEqualTo,
    ConditionalCountableDifferentThan,
    ConditionalCountableMoreThan,
    ConditionalCountableLessThan,
    ConditionalCountableBetween,
    ConditionalWhenCarriedBy,

    // === 09 TRIGGERED ONE-TIME ===
    OneTimeFreeUnit,
    OneTimeAmountFreeUnits,
    OneTimeRebel,
    OneTimeAmountRebels,
    OneTimeFreeUnitRuins,
    OneTimeFreePolicy,
    OneTimeAmountFreePolicies,
    OneTimeEnterGoldenAge,
    OneTimeEnterGoldenAgeTurns,
    OneTimeFreeGreatPerson,
    OneTimeGainPopulation,
    OneTimeGainPopulationRandomCity,
    OneTimeDiscoverTech,
    OneTimeAdoptPolicyOrBelief,
    OneTimeRemovePolicy,
    OneTimeRemovePolicyRefund,
    OneTimeFreeTech,
    OneTimeAmountFreeTechs,
    OneTimeFreeTechRuins,
    OneTimeRevealEntireMap,
    OneTimeFreeBelief,
    OneTimeTriggerVoting,
    OneTimeConsumeResources,
    OneTimeProvideResources,
    OneTimeSetStockpile,
    OneTimeGainResource,
    OneTimeGainStat,
    OneTimeGainStatRange,
    OneTimeGainPantheon,
    OneTimeGainProphet,
    OneTimeGainTechPercent,
    OneTimeTakeOverTilesInRadius,
    OneTimeTakeOverTilesInCity,
    OneTimeRevealSpecificMapTiles,
    OneTimeRevealCrudeMap,
    OneTimeGlobalAlert,
    OneTimeGlobalSpiesWhenEnteringEra,
    OneTimeSpiesLevelUp,
    OneTimeGainSpy,
    SkipPromotion,
    FreePromotion,
    OneTimeChangeTerrain,
    OneTimeAddResource,
    OneTimeRemoveResourcesFromTile,
    OneTimeRemoveImprovementsFromTile,
    UnitsGainPromotion,
    FreeStatBuildings,
    FreeSpecificBuildings,
    TriggerEvent,
    MarkTutorialComplete,
    PlaySound,
    GetLeaderTitle,
    ChooseMusic,

    // === 09 UNIT TRIGGERABLES ===
    OneTimeUnitHeal,
    OneTimeUnitDamage,
    OneTimeUnitGainXP,
    OneTimeUnitUpgrade,
    OneTimeUnitSpecialUpgrade,
    OneTimeUnitGainPromotion,
    OneTimeUnitRemovePromotion,
    OneTimeUnitGainMovement,
    OneTimeUnitLoseMovement,
    OneTimeUnitGainStatus,
    OneTimeUnitLoseStatus,
    OneTimeUnitDestroyed,
    OneTimeUnitTakeOverCityState,
    OneTimeUnitGetsName,

    // === 10 TRIGGERS ===
    TriggerUponResearch,
    TriggerUponEnteringEra,
    TriggerUponEnteringEraUnfiltered,
    TriggerUponAdoptingPolicyOrBelief,
    TriggerUponDeclaringWarFiltered,
    TriggerUponBeingDeclaredWarUpon,
    TriggerUponEnteringWar,
    TriggerUponSigningPeace,
    TriggerUponDeclaringFriendship,
    TriggerUponSigningDefensivePact,
    TriggerUponEnteringGoldenAge,
    TriggerUpponEndingGoldenAge,
    TriggerUponConqueringCity,
    TriggerUponLosingCity,
    TriggerUponFoundingCity,
    TriggerUponBuildingImprovement,
    TriggerUponDiscoveringNaturalWonder,
    TriggerUponConstructingBuilding,
    TriggerUponConstructingBuildingCityFilter,
    TriggerUponGainingUnit,
    TriggerUponLosingUnit,
    TriggerUponTurnEnd,
    TriggerUponTurnStart,
    TriggerUponFoundingPantheon,
    TriggerUponFoundingReligion,
    TriggerUponEnhancingReligion,

    // === 11 UNIT TRIGGERS ===
    TriggerUponCombat,
    TriggerUponDamagingUnit,
    TriggerUponDefeatingUnit,
    TriggerUponExpendingUnit,
    TriggerUponDefeat,
    TriggerUponPromotion,
    TriggerUponPromotionGain,
    TriggerUponPromotionLoss,
    TriggerUponStatusGain,
    TriggerUponStatusLoss,
    TriggerUponLosingHealth,
    TriggerUponEndingTurnInTile,
    TriggerUponDiscoveringTile,
    TriggerUponEnteringTile,

    // === 90 META ===
    ConditionalTimedUnique,
    AiChoiceWeight,
    UnitActionPriority,
    HiddenFromCivilopedia,
    ShowsWhenUnbuilable,
    ModifierHiddenFromUsers,
    WillNotBeChosenForNewGames,
    ForEveryCountable,
    ForEveryAdjacentTile,
    ForEveryAmountCountable,
    ModifiedByGameSpeed,
    ModifiedByGameProgress,
    Comment,
    CivilopediaLink,
    DiplomaticRelationshipsCannotChange,
    ConvertGoldToScience,
    AllowCityStatesSpawnUnits,
    TradeCivIntroductions,
    DisableReligion,
    CanOnlyStartFromStartingEra,
    AllowRazeCapital,
    AllowRazeHolyCity,
    CityStatesSearchForFirstCitySite,
    SuppressWarnings,
    ModIncompatibleWith,
    ModRequires,
    ModIsAudioVisualOnly,
    ModIsAudioVisual,
    ModIsNotAudioVisual,
    ModMapPreselection,
    ConditionalModEnabled,
    ConditionalModNotEnabled,

    // === 99 DEPRECATED ===
    CityStateMilitaryUnitsOld
};

inline constexpr std::size_t UNIQUE_TYPE_COUNT = 647;

/** Static metadata describing a [UniqueType] enumerator. */
struct UniqueTypeMetadata {
    UniqueType type;
    std::string name;
    std::string text;
    std::string placeholderText;
    UniqueTargetSet targetTypes;
    UniqueFlagSet flags;
    std::optional<std::string> docDescription;
    std::vector<std::vector<std::string>> parameterTypeNames;
    std::optional<DeprecationAnnotation> deprecationAnnotation;
};

/**
 * Companion utilities, metadata accessors, and validation helpers for [UniqueType].
 * Mirrors `UniqueType` members and `UniqueType.Companion`.
 */
class UniqueTypeUtil {
public:
    using UniqueParameterErrorSeverity =
        unciv::models::ruleset::unique::UniqueParameterErrorSeverity;

    /** All [UniqueType] entries in canonical declaration order (`UniqueType.entries`). */
    static const std::array<UniqueType, UNIQUE_TYPE_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<UniqueType, UNIQUE_TYPE_COUNT>& values();

    /** Returns full metadata for [type]. */
    static const UniqueTypeMetadata& metadata(UniqueType type);

    /** Canonical Kotlin enum constant name (e.g. "Stats", "StatPercentBonus"). */
    static const std::string& name(UniqueType type);

    /** Template string of [type] (e.g. "[stats]", "[relativeAmount]% [stat]"). */
    static const std::string& text(UniqueType type);

    /** Normalized placeholder text (`text.getPlaceholderText()`, e.g. "[]% []"). */
    static const std::string& placeholderText(UniqueType type);

    /** Set of [UniqueTarget]s directly declared on [type] (`UniqueType.targetTypes`). */
    static const UniqueTargetSet& targetTypes(UniqueType type);

    /** Flags declared on [type] (`UniqueType.flags`). */
    static const UniqueFlagSet& flags(UniqueType type);

    /** Convenience check whether [type] has [flag]. */
    static bool hasFlag(UniqueType type, UniqueFlag flag);

    /** Optional documentation description (`UniqueType.docDescription`). */
    static const std::optional<std::string>& docDescription(UniqueType type);

    /**
     * Normalized parameter type name alternatives per placeholder position.
     * Computed via `parameterTypeMapInitializer(text)`: extracts placeholders, splits on `'/'`,
     * and strips trailing ASCII digits (matching `Regex("\\d+$")`).
     */
    static const std::vector<std::vector<std::string>>& parameterTypeNames(UniqueType type);

    /**
     * Computes parameter type name groups for any unique template string.
     * Mirrors `UniqueType.parameterTypeMapInitializer()` prior to `UniqueParameterType.safeValueOf`.
     */
    static std::vector<std::vector<std::string>> parameterTypeMapInitializer(
        std::string_view uniqueText);

    /**
     * Resolves `UniqueType.parameterTypeMap` into typed `UniqueParameterTypeT` values
     * using the caller-provided `safeValueOf(std::string_view) -> std::optional<UniqueParameterTypeT>`.
     */
    template <typename UniqueParameterTypeT, typename SafeValueOfFn>
    static std::vector<std::vector<UniqueParameterTypeT>> parameterTypeMap(
        UniqueType type, SafeValueOfFn&& safeValueOf) {
        const auto& nameGroups = parameterTypeNames(type);
        std::vector<std::vector<UniqueParameterTypeT>> result;
        result.reserve(nameGroups.size());
        for (const auto& group : nameGroups) {
            std::vector<UniqueParameterTypeT> matched;
            matched.reserve(group.size());
            for (const auto& paramName : group) {
                if (auto parsed = safeValueOf(paramName); parsed.has_value()) {
                    matched.push_back(*parsed);
                }
            }
            result.push_back(std::move(matched));
        }
        return result;
    }

    /** Returns `@Deprecated` metadata for [type], or `std::nullopt` if not deprecated. */
    static const std::optional<DeprecationAnnotation>& getDeprecationAnnotation(UniqueType type);

    /** Returns true iff [type] carries a `@Deprecated` annotation. */
    static bool isDeprecated(UniqueType type);

    /**
     * Checks whether a specific [uniqueTarget] (as given by `IHasUniques.getUniqueTarget`)
     * works with [type].
     * Mirrors `UniqueType.canAcceptUniqueTarget(uniqueTarget)`.
     */
    static bool canAcceptUniqueTarget(UniqueType type, UniqueTarget uniqueTarget);

    /** Mirrors `UniqueType.toString() = text`. */
    static const std::string& toString(UniqueType type);

    /**
     * Map from `placeholderText` to `UniqueType` in declaration order.
     * Mirrors `UniqueType.uniqueTypeMap = entries.associateBy { it.placeholderText }`.
     */
    static const gdx::OrderedMap<std::string, UniqueType>& uniqueTypeMap();

    /** Looks up a [UniqueType] by its `placeholderText` (`uniqueTypeMap[placeholderText]`). */
    static std::optional<UniqueType> fromPlaceholderText(std::string_view placeholderTextStr);

    /** Exact lookup by Kotlin enum constant name; throws `std::invalid_argument` if invalid. */
    static UniqueType valueOf(std::string_view enumName);

    /** Safe lookup by Kotlin enum constant name, returning `std::nullopt` if absent. */
    static std::optional<UniqueType> safeValueOf(std::string_view enumName);

    /** Returns true iff [enumName] matches a canonical [UniqueType] constant name. */
    static bool isValid(std::string_view enumName);

    /** Set of all canonical enum constant names in declaration order. */
    static const gdx::OrderedSet<std::string>& names();

    /** Maps [UniqueParameterErrorSeverity] to the corresponding `RulesetErrorSeverity` enumerator. */
    template <typename RulesetErrorSeverityT>
    static constexpr RulesetErrorSeverityT getRulesetErrorSeverity(
        UniqueParameterErrorSeverity severity) noexcept {
        switch (severity) {
            case UniqueParameterErrorSeverity::PossibleFilteringUnique:
                return RulesetErrorSeverityT::WarningOptionsOnly;
            case UniqueParameterErrorSeverity::RulesetSpecific:
                return RulesetErrorSeverityT::Warning;
            case UniqueParameterErrorSeverity::RulesetInvariant:
                return RulesetErrorSeverityT::Error;
        }
        return RulesetErrorSeverityT::Error;
    }

    /** Returns the canonical `RulesetErrorSeverity` enumerator name for [severity]. */
    static std::string_view getRulesetErrorSeverityName(
        UniqueParameterErrorSeverity severity) noexcept;

    /** Canonical enum name of [UniqueParameterErrorSeverity]. */
    static const std::string& errorSeverityName(UniqueParameterErrorSeverity severity);
    static UniqueParameterErrorSeverity errorSeverityValueOf(std::string_view name);
    static std::optional<UniqueParameterErrorSeverity> errorSeveritySafeValueOf(
        std::string_view name);

    static nlohmann::json toJson(UniqueType type);
    static UniqueType fromJson(const nlohmann::json& j);
    static nlohmann::json toJson(UniqueParameterErrorSeverity severity);
    static UniqueParameterErrorSeverity errorSeverityFromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::ruleset::unique` for ergonomic ADL access.
const UniqueTypeMetadata& uniqueTypeMetadata(UniqueType type);
const std::string& uniqueTypeName(UniqueType type);
const std::string& uniqueTypeText(UniqueType type);
const std::string& uniqueTypePlaceholderText(UniqueType type);
const UniqueTargetSet& uniqueTypeTargetTypes(UniqueType type);
const UniqueFlagSet& uniqueTypeFlags(UniqueType type);
const std::optional<std::string>& uniqueTypeDocDescription(UniqueType type);
const std::vector<std::vector<std::string>>& uniqueTypeParameterTypeNames(UniqueType type);
const std::optional<DeprecationAnnotation>& getDeprecationAnnotation(UniqueType type);
bool canAcceptUniqueTarget(UniqueType type, UniqueTarget uniqueTarget);
UniqueType uniqueTypeValueOf(std::string_view enumName);
std::optional<UniqueType> uniqueTypeSafeValueOf(std::string_view enumName);
std::optional<UniqueType> uniqueTypeFromPlaceholderText(std::string_view placeholderTextStr);
const std::string& toString(UniqueType type);

template <typename RulesetErrorSeverityT>
constexpr RulesetErrorSeverityT getRulesetErrorSeverity(
    UniqueParameterErrorSeverity severity) noexcept {
    return UniqueTypeUtil::getRulesetErrorSeverity<RulesetErrorSeverityT>(severity);
}

std::string_view getRulesetErrorSeverityName(UniqueParameterErrorSeverity severity) noexcept;
const std::string& uniqueParameterErrorSeverityName(UniqueParameterErrorSeverity severity);
UniqueParameterErrorSeverity uniqueParameterErrorSeverityValueOf(std::string_view name);
std::optional<UniqueParameterErrorSeverity> uniqueParameterErrorSeveritySafeValueOf(
    std::string_view name);

std::ostream& operator<<(std::ostream& os, UniqueType type);
std::ostream& operator<<(std::ostream& os, UniqueParameterErrorSeverity severity);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, UniqueType type);
void from_json(const nlohmann::json& j, UniqueType& type);
void to_json(nlohmann::json& j, UniqueParameterErrorSeverity severity);
void from_json(const nlohmann::json& j, UniqueParameterErrorSeverity& severity);

} // namespace unciv::models::ruleset::unique
