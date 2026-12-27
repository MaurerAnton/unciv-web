#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <cctype>
#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::models::ruleset::unique {

namespace {

// Shared documentation constants mirroring private constants in UniqueType.kt,
// Constants.freshWater (Constants.kt), MusicTrackChooserFlags.entries (MusicTrackChooserFlags.kt),
// and Suppression.uniqueDocDescription (Suppression.kt).
constexpr const char* kAdditiveBonusExplanation =
    "Multiple bonuses stack additively: +50% + +50% = +100%";

constexpr const char* kMultiplicativeBonusExplanation =
    "Multiple bonuses stack multiplicatively: +50% + +50% = x1.5 * x1.5 = +125%";

constexpr const char* kNuclearExclusionExplanation =
    "Does not apply to units destroyed by nuclear explosions, which do not count as combat defeats.";

constexpr const char* kChooseMusicDocstring =
    "Parameters are unchecked, strings not matching existing tracks or flags are ignored.\n"
    "See [Context-sensitive music](Images-and-Audio.md#context-sensitive-music-overview)\n"
    "The first parameter is the track name prefix, e.g. a Civilization name or \"this civ\".\n"
    "The second parameter is a list of zero or more suffixes, comma-separated, used to specify a \"mood\", like Peace, War, Ambient etc. First track that matches wins.\n"
    "The third parameter is a list of zero or more flags: PrefixMustMatch, SuffixMustMatch, SlowFade, PlaySingle, PlayDefaultFile.";

constexpr const char* kSuppressionUniqueDocDescription =
    "Allows suppressing specific validation warnings."
    " Errors, deprecation warnings, or warnings about untyped and non-filtering uniques should be heeded, not suppressed, and are therefore not accepted."
    " Note that this can be used in ModOptions, in the uniques a warning is about, or as modifier on the unique triggering a warning -"
    " but you still need to be specific. Even in the modifier case you will need to specify a sufficiently selective portion of the warning text as parameter.";

constexpr const char* kFreshWater = "Fresh water";

struct RawUniqueTypeEntry {
    UniqueType type;
    const char* name;
    const char* text;
    UniqueTargetSet targetTypes;
    UniqueFlagSet flags;
    const char* docDescription;
    const char* deprecatedMessage;
    const char* deprecatedReplaceWith;
    DeprecationLevel deprecatedLevel;
};

constexpr std::array<RawUniqueTypeEntry, UNIQUE_TYPE_COUNT> kRawEntries = {{
    // === 01 GLOBAL UNIQUES ===
    {UniqueType::Stats, "Stats", "[stats]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Improvement, UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsPerCity, "StatsPerCity", "[stats] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsFromSpecialist, "StatsFromSpecialist", "[stats] from every specialist [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsPerPopulation, "StatsPerPopulation", "[stats] per [positiveAmount] population [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsPerPolicies, "StatsPerPolicies", "[stats] per [positiveAmount] social policies adopted", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, "Only works for civ-wide stats", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsPerStat, "StatsPerStat", "[stats] per every [positiveAmount] [civWideStat]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsFromCitiesOnSpecificTiles, "StatsFromCitiesOnSpecificTiles", "[stats] in cities on [terrainFilter] tiles", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsFromBuildings, "StatsFromBuildings", "[stats] from all [buildingFilter] buildings", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsFromTiles, "StatsFromTiles", "[stats] from [tileFilter] tiles [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsFromTilesWithout, "StatsFromTilesWithout", "[stats] from [tileFilter] tiles without [tileFilter] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsFromObject, "StatsFromObject", "[stats] from every [tileFilter/specialist/buildingFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsFromTradeRoute, "StatsFromTradeRoute", "[stats] from each Trade Route", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsFromGlobalCitiesFollowingReligion, "StatsFromGlobalCitiesFollowingReligion", "[stats] for each global city following this religion", UniqueTargetSet{UniqueTarget::FounderBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsFromGlobalFollowers, "StatsFromGlobalFollowers", "[stats] from every [positiveAmount] global followers [inCityFilter]", UniqueTargetSet{UniqueTarget::FounderBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatPercentBonus, "StatPercentBonus", "[relativeAmount]% [stat]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kAdditiveBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatPercentBonusCities, "StatPercentBonusCities", "[relativeAmount]% [stat] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kAdditiveBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatPercentFromObject, "StatPercentFromObject", "[relativeAmount]% [stat] from every [tileFilter/buildingFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kAdditiveBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatPercentFromObjectToResource, "StatPercentFromObjectToResource", "[positiveAmount]% of [stat] from every [improvementFilter/buildingFilter] in the city added to [resource]", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AllStatsPercentFromObject, "AllStatsPercentFromObject", "[relativeAmount]% Yield from every [tileFilter/buildingFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kAdditiveBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatPercentFromReligionFollowers, "StatPercentFromReligionFollowers", "[relativeAmount]% [stat] from every follower, up to [relativeAmount]%", UniqueTargetSet{UniqueTarget::FollowerBelief, UniqueTarget::FounderBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BonusStatsFromCityStates, "BonusStatsFromCityStates", "[relativeAmount]% [stat] from City-States", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatPercentFromTradeRoutes, "StatPercentFromTradeRoutes", "[relativeAmount]% [stat] from Trade Routes", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NullifiesStat, "NullifiesStat", "Nullifies [stat] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NullifiesGrowth, "NullifiesGrowth", "Nullifies Growth [inCityFilter]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PercentProductionBuildings, "PercentProductionBuildings", "[relativeAmount]% Production when constructing [buildingFilter] buildings [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kAdditiveBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PercentProductionUnits, "PercentProductionUnits", "[relativeAmount]% Production when constructing [baseUnitFilter] units [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kAdditiveBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PercentProductionWonders, "PercentProductionWonders", "[relativeAmount]% Production when constructing [buildingFilter] wonders [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kAdditiveBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PercentProductionBuildingsInCapital, "PercentProductionBuildingsInCapital", "[relativeAmount]% Production towards any buildings that already exist in the Capital", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PercentYieldFromPillaging, "PercentYieldFromPillaging", "[relativeAmount]% Yield from pillaging tiles", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PercentHealthFromPillaging, "PercentHealthFromPillaging", "[relativeAmount]% Health from pillaging tiles", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateMilitaryUnits, "CityStateMilitaryUnits", "Provides [baseUnitFilter] units every \xE2\x89\x88[positiveAmount] turns", UniqueTargetSet{UniqueTarget::CityState}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateUniqueLuxury, "CityStateUniqueLuxury", "Provides a unique luxury", UniqueTargetSet{UniqueTarget::CityState}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateGiftedUnitsStartWithXp, "CityStateGiftedUnitsStartWithXp", "Military Units gifted from City-States start with [positiveAmount] XP", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateMoreGiftedUnits, "CityStateMoreGiftedUnits", "Militaristic City-States grant units [positiveAmount] times as fast when you are at war with a common nation", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateGoldGiftsProvideMoreInfluence, "CityStateGoldGiftsProvideMoreInfluence", "Gifts of Gold to City-States generate [relativeAmount]% more Influence", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateCanBeBoughtForGold, "CityStateCanBeBoughtForGold", "Can spend Gold to annex or puppet a City-State that has been your Ally for [nonNegativeAmount] turns", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateTerritoryAlwaysFriendly, "CityStateTerritoryAlwaysFriendly", "City-State territory always counts as friendly territory", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateCanGiftGreatPeople, "CityStateCanGiftGreatPeople", "Allied City-States will occasionally gift Great People", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateInfluenceDegradation, "CityStateInfluenceDegradation", "[relativeAmount]% City-State Influence degradation", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateRestingPoint, "CityStateRestingPoint", "Resting point for Influence with City-States is increased by [amount]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateStatPercent, "CityStateStatPercent", "Allied City-States provide [stat] equal to [relativeAmount]% of what they produce for themselves", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateResources, "CityStateResources", "[relativeAmount]% resources gifted by City-States", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateLuxuryHappiness, "CityStateLuxuryHappiness", "[relativeAmount]% Happiness from luxury resources gifted by City-States", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateInfluenceRecoversTwiceNormalRate, "CityStateInfluenceRecoversTwiceNormalRate", "City-State Influence recovers at twice the normal rate", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateInfluenceGainWhenAfraid, "CityStateInfluenceGainWhenAfraid", "Gain [positiveAmount] Influence per turn with City-States you could demand tribute from", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateEasilyIntimidatedByForce, "CityStateEasilyIntimidatedByForce", "Units are [relativeAmount]% more effective at intimidating City-States", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GrowthPercentBonus, "GrowthPercentBonus", "[relativeAmount]% growth [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CarryOverFood, "CarryOverFood", "[amount]% Food is carried over after population increases [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kAdditiveBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FoodConsumptionByPopulation, "FoodConsumptionByPopulation", "[relativeAmount]% Food consumption by [populationFilter] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnhappinessFromCitiesPercentage, "UnhappinessFromCitiesPercentage", "[relativeAmount]% unhappiness from the number of cities", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnhappinessFromPopulationTypePercentageChange, "UnhappinessFromPopulationTypePercentageChange", "[relativeAmount]% Unhappiness from [populationFilter] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BonusHappinessFromLuxury, "BonusHappinessFromLuxury", "[amount] Happiness from each type of luxury resource", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RetainHappinessFromLuxury, "RetainHappinessFromLuxury", "Retain [relativeAmount]% of the happiness from a luxury after the last copy has been traded away", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ExcessHappinessToGlobalStat, "ExcessHappinessToGlobalStat", "[relativeAmount]% of excess happiness converted to [stat]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotBuildUnits, "CannotBuildUnits", "Cannot build [baseUnitFilter] units", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::EnablesConstructionOfSpaceshipParts, "EnablesConstructionOfSpaceshipParts", "Enables construction of Spaceship parts", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuyUnitsIncreasingCost, "BuyUnitsIncreasingCost", "May buy [baseUnitFilter] units for [nonNegativeAmount] [stat] [inCityFilter] at an increasing price ([amount])", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuyBuildingsIncreasingCost, "BuyBuildingsIncreasingCost", "May buy [buildingFilter] buildings for [nonNegativeAmount] [stat] [inCityFilter] at an increasing price ([amount])", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuyUnitsForAmountStat, "BuyUnitsForAmountStat", "May buy [baseUnitFilter] units for [nonNegativeAmount] [stat] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuyBuildingsForAmountStat, "BuyBuildingsForAmountStat", "May buy [buildingFilter] buildings for [nonNegativeAmount] [stat] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuyUnitsWithStat, "BuyUnitsWithStat", "May buy [baseUnitFilter] units with [stat] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuyBuildingsWithStat, "BuyBuildingsWithStat", "May buy [buildingFilter] buildings with [stat] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuyUnitsByProductionCost, "BuyUnitsByProductionCost", "May buy [baseUnitFilter] units with [stat] for [nonNegativeAmount] times their normal Production cost", UniqueTargetSet{UniqueTarget::FollowerBelief, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuyBuildingsByProductionCost, "BuyBuildingsByProductionCost", "May buy [buildingFilter] buildings with [stat] for [nonNegativeAmount] times their normal Production cost", UniqueTargetSet{UniqueTarget::FollowerBelief, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuyItemsDiscount, "BuyItemsDiscount", "[stat] cost of purchasing items in cities [relativeAmount]%", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuyBuildingsDiscount, "BuyBuildingsDiscount", "[stat] cost of purchasing [buildingFilter] buildings [relativeAmount]%", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuyUnitsDiscount, "BuyUnitsDiscount", "[stat] cost of purchasing [baseUnitFilter] units [relativeAmount]%", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::EnablesStatProduction, "EnablesStatProduction", "Enables conversion of city production to [stat]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ProductionToStatConversionBonus, "ProductionToStatConversionBonus", "Production to [stat] conversion in cities changed by [relativeAmount]%", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RoadMovementSpeed, "RoadMovementSpeed", "Improves movement speed on roads", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RoadsConnectAcrossRivers, "RoadsConnectAcrossRivers", "Roads connect tiles across rivers", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RoadMaintenance, "RoadMaintenance", "[relativeAmount]% maintenance on road & railroads", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NoImprovementMaintenanceInSpecificTiles, "NoImprovementMaintenanceInSpecificTiles", "No Maintenance costs for improvements in [tileFilter] tiles", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::SpecificImprovementTime, "SpecificImprovementTime", "[relativeAmount]% construction time for [improvementFilter] improvements", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ImprovementTimeIncrease, "ImprovementTimeIncrease", "Can build [improvementFilter] improvements at a [relativeAmount]% rate", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GainFreeBuildings, "GainFreeBuildings", "Gain a free [buildingName] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Triggerable}, UniqueFlagSet{}, "Free buildings CANNOT be self-removing - this leads to an endless loop of trying to add the building", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuildingMaintenance, "BuildingMaintenance", "[relativeAmount]% maintenance cost for [buildingFilter] buildings [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RemoveBuilding, "RemoveBuilding", "Remove [buildingFilter] [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeSellBuilding, "OneTimeSellBuilding", "Sell [buildingFilter] buildings [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BorderGrowthPercentage, "BorderGrowthPercentage", "[relativeAmount]% Culture cost of natural border growth [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TileCostPercentage, "TileCostPercentage", "[relativeAmount]% Gold cost of acquiring tiles [inCityFilter]", UniqueTargetSet{UniqueTarget::FollowerBelief, UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::LessPolicyCostFromCities, "LessPolicyCostFromCities", "Each city founded increases culture cost of policies [relativeAmount]% less than normal", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::LessPolicyCost, "LessPolicyCost", "[relativeAmount]% Culture cost of adopting new Policies", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::LessTechCostFromCities, "LessTechCostFromCities", "Each city founded increases Science cost of Technologies [relativeAmount]% less than normal", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::LessTechCost, "LessTechCost", "[relativeAmount]% Science cost of researching new Technologies", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsFromNaturalWonders, "StatsFromNaturalWonders", "[stats] for every known Natural Wonder", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatBonusWhenDiscoveringNaturalWonder, "StatBonusWhenDiscoveringNaturalWonder", "[stats] for discovering a Natural Wonder (bonus enhanced to [stats] if first to discover it)", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GreatPersonPointPercentage, "GreatPersonPointPercentage", "[relativeAmount]% Great Person generation [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PercentGoldFromTradeMissions, "PercentGoldFromTradeMissions", "[relativeAmount]% Gold from Great Merchant trade missions", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GreatGeneralProvidesDoubleCombatBonus, "GreatGeneralProvidesDoubleCombatBonus", "Great General provides double combat bonus", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MayanGainGreatPerson, "MayanGainGreatPerson", "Receive a free Great Person at the end of every [comment] (every 394 years), after researching [tech]. Each bonus person can only be chosen once.", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MayanCalendarDisplay, "MayanCalendarDisplay", "Once The Long Count activates, the year on the world screen displays as the traditional Mayan Long Count.", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BaseUnitSupply, "BaseUnitSupply", "[amount] Unit Supply", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitSupplyPerPop, "UnitSupplyPerPop", "[amount] Unit Supply per [positiveAmount] population [inCityFilter]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitSupplyPerCity, "UnitSupplyPerCity", "[amount] Unit Supply per city", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FreeUnits, "FreeUnits", "[amount] units cost no maintenance", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitsInCitiesNoMaintenance, "UnitsInCitiesNoMaintenance", "Units in cities cost no Maintenance", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::LandUnitEmbarkation, "LandUnitEmbarkation", "Enables embarkation for land units", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitsMayEnterOcean, "UnitsMayEnterOcean", "Enables [mapUnitFilter] units to enter ocean tiles", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::LandUnitsCrossTerrainAfterUnitGained, "LandUnitsCrossTerrainAfterUnitGained", "Land units may cross [terrainName] tiles after the first [baseUnitFilter] is earned", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::EnemyUnitsSpendExtraMovement, "EnemyUnitsSpendExtraMovement", "Enemy [mapUnitFilter] units must spend [positiveAmount] extra movement points when inside your territory", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitStartingExperience, "UnitStartingExperience", "New [baseUnitFilter] units start with [amount] XP [inCityFilter]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitStartingPromotions, "UnitStartingPromotions", "All newly-trained [baseUnitFilter] units [inCityFilter] receive the [promotion] promotion", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityHealingUnits, "CityHealingUnits", "[mapUnitFilter] Units adjacent to this city heal [amount] HP per turn when healing", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::XPForPromotionModifier, "XPForPromotionModifier", "[relativeAmount]% XP required for promotions", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BetterDefensiveBuildings, "BetterDefensiveBuildings", "[relativeAmount]% City Strength from defensive buildings", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StrengthForCities, "StrengthForCities", "[relativeAmount]% Strength for cities", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kAdditiveBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConsumesResources, "ConsumesResources", "Consumes [amount] [resource]", UniqueTargetSet{UniqueTarget::Improvement, UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ProvidesResources, "ProvidesResources", "Provides [amount] [resource]", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Improvement, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CostsResources, "CostsResources", "Costs [amount] [stockpiledResource]", UniqueTargetSet{UniqueTarget::Improvement, UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier}, "These resources are removed *when work begins* on the construction. Do not confuse with \"costs [amount] [stockpiledResource]\" (lowercase 'c'), the Unit Action Modifier.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PercentResourceProduction, "PercentResourceProduction", "[relativeAmount]% [resourceFilter] resource production", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::EnablesEmbassies, "EnablesEmbassies", "Enables establishment of embassies", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RequiresEmbassiesForDiplomacy, "RequiresEmbassiesForDiplomacy", "Requires establishing embassies to conduct advanced diplomacy", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::EnablesOpenBorders, "EnablesOpenBorders", "Enables Open Borders agreements", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::EnablesResearchAgreements, "EnablesResearchAgreements", "Enables Research agreements", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ScienceFromResearchAgreements, "ScienceFromResearchAgreements", "Science gained from research agreements [relativeAmount]%", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::EnablesDefensivePacts, "EnablesDefensivePacts", "Enables Defensive Pacts", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GreatPersonBoostWithFriendship, "GreatPersonBoostWithFriendship", "When declaring friendship, both parties gain a [relativeAmount]% boost to great person generation", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OtherCivsCityStateRelationsDegradeFaster, "OtherCivsCityStateRelationsDegradeFaster", "Influence of all other civilizations with all city-states degrades [relativeAmount]% faster", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GainInfluenceWithUnitGiftToCityState, "GainInfluenceWithUnitGiftToCityState", "Gain [amount] Influence with a [baseUnitFilter] gift to a City-State", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RestingPointOfCityStatesFollowingReligionChange, "RestingPointOfCityStatesFollowingReligionChange", "Resting point for Influence with City-States following this religion [amount]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NotifiedOfBarbarianEncampments, "NotifiedOfBarbarianEncampments", "Notified of new Barbarian encampments", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GoldFromEncampmentsAndCities, "GoldFromEncampmentsAndCities", "Receive [relativeAmount]% Gold from Barbarian encampments and pillaging Cities", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GainFromEncampment, "GainFromEncampment", "When conquering an encampment, earn [amount] Gold and recruit a Barbarian unit", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GainFromDefeatingUnit, "GainFromDefeatingUnit", "When defeating a [mapUnitFilter] unit, earn [amount] Gold and recruit it", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DisablesReligion, "DisablesReligion", "Starting in this era disables religion", UniqueTargetSet{UniqueTarget::Era}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FreeExtraBeliefs, "FreeExtraBeliefs", "May choose [amount] additional [beliefType] beliefs when [foundingOrEnhancing] a religion", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FreeExtraAnyBeliefs, "FreeExtraAnyBeliefs", "May choose [amount] additional belief(s) of any type when [foundingOrEnhancing] a religion", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsWhenAdoptingReligion, "StatsWhenAdoptingReligion", "[stats] when a city adopts this religion for the first time", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NaturalReligionSpreadStrength, "NaturalReligionSpreadStrength", "[relativeAmount]% Natural religion spread [inCityFilter]", UniqueTargetSet{UniqueTarget::FollowerBelief, UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ReligionSpreadDistance, "ReligionSpreadDistance", "Religion naturally spreads to cities [amount] tiles away", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::FollowerBelief}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MayNotGenerateGreatProphet, "MayNotGenerateGreatProphet", "May not generate great prophet equivalents naturally", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FaithCostOfGreatProphetChange, "FaithCostOfGreatProphetChange", "[relativeAmount]% Faith cost of generating Great Prophet equivalents", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::SpyEffectiveness, "SpyEffectiveness", "[relativeAmount]% spy effectiveness [inCityFilter]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::EnemySpyEffectiveness, "EnemySpyEffectiveness", "[relativeAmount]% enemy spy effectiveness [inCityFilter]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CounterIntelligenceEffectiveness, "CounterIntelligenceEffectiveness", "[relativeAmount]% counterintelligence effectiveness [inCityFilter]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::EnemyCounterEffectiveness, "EnemyCounterEffectiveness", "[relativeAmount]% enemy counterintelligence effectiveness [inCityFilter]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::SpyStartingLevel, "SpyStartingLevel", "New spies start with [amount] level(s)", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CounterIntelligenceSpyRankBonus, "CounterIntelligenceSpyRankBonus", "Spies in [cityFilter] cities act as though they have [relativeAmount] levels for [spyAction]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, "Temporary effective rank change ([relativeAmount] added to rank, e.g. +1) for spies doing the given action in a matching city. Does not permanently level the spy. Stacks additively, capped by maxSpyRank.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StartingTech, "StartingTech", "Starting tech", UniqueTargetSet{UniqueTarget::Tech}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StartsWithTech, "StartsWithTech", "Starts with [tech]", UniqueTargetSet{UniqueTarget::Nation}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StartsWithPolicy, "StartsWithPolicy", "Starts with [policy] adopted", UniqueTargetSet{UniqueTarget::Nation}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StartBias, "StartBias", "Start bias [terrainFilter]", UniqueTargetSet{UniqueTarget::Nation, UniqueTarget::CityState}, UniqueFlagSet{}, "Same effect as a Nation startBias field entry. Merged with the startBias field and, for city-states, with matching uniques on their CityStateType. Conditionals run against GameInfo only during map generation / start placement (no Civilization \xE2\x80\x94 it may be only partially initialized). Do not use conditionals that require tiles, cities, or units.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggersVictory, "TriggersVictory", "Triggers victory", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggersCulturalVictory, "TriggersCulturalVictory", "Triggers a Cultural Victory upon completion", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MayBuyConstructionsInPuppets, "MayBuyConstructionsInPuppets", "May buy items in puppet cities", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MayNotAnnexCities, "MayNotAnnexCities", "May not annex cities", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BorrowsCityNames, "BorrowsCityNames", "\"Borrows\" city names from other civilizations in the game", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CitiesAreRazedXTimesFaster, "CitiesAreRazedXTimesFaster", "Cities are razed [amount] times as fast", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TechBoostWhenScientificBuildingsBuiltInCapital, "TechBoostWhenScientificBuildingsBuiltInCapital", "Receive a tech boost when scientific buildings/wonders are built in capital", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ResearchableMultipleTimes, "ResearchableMultipleTimes", "Can be continually researched", UniqueTargetSet{UniqueTarget::Tech}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GoldenAgeLength, "GoldenAgeLength", "[relativeAmount]% Golden Age length", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PopulationLossFromNukes, "PopulationLossFromNukes", "Population loss from nuclear attacks [relativeAmount]% [inCityFilter]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GarrisonDamageFromNukes, "GarrisonDamageFromNukes", "Damage to garrison from nuclear attacks [relativeAmount]% [inCityFilter]", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::SpawnRebels, "SpawnRebels", "Rebel units may spawn", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OnlyFirstAvailableChoiceIsChosen, "OnlyFirstAvailableChoiceIsChosen", "Only the first available choice is offered", UniqueTargetSet{UniqueTarget::Event}, UniqueFlagSet{}, "When triggered, only the first choice (in declaration order) whose conditionals apply is offered. This makes the event equivalent to a `when`/`case` statement.", nullptr, nullptr, DeprecationLevel::Warning},

    // === 02 CONSTRUCTION UNIQUES ===
    {UniqueType::Unbuildable, "Unbuildable", "Unbuildable", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit, UniqueTarget::Improvement}, UniqueFlagSet{}, "Blocks from being built and from the default Gold purchase, possibly by conditional. It is then hidden from the menu, unless a unique allows buying it, such as \"Can be purchased with [stat] [inCityFilter]\" on the object or a civ's \"May buy [buildingFilter] buildings with [stat] [inCityFilter]\"; in that case it is shown and can be bought", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotBePurchased, "CannotBePurchased", "Cannot be purchased", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanBePurchasedWithStat, "CanBePurchasedWithStat", "Can be purchased with [stat] [inCityFilter]", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanBePurchasedForAmountStat, "CanBePurchasedForAmountStat", "Can be purchased for [amount] [stat] [inCityFilter]", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MaxNumberBuildable, "MaxNumberBuildable", "Limited to [amount] per Civilization", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OnlyAvailable, "OnlyAvailable", "Only available", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Building, UniqueTarget::Improvement, UniqueTarget::Policy, UniqueTarget::Tech, UniqueTarget::Promotion, UniqueTarget::Ruins, UniqueTarget::FollowerBelief, UniqueTarget::FounderBelief, UniqueTarget::Event, UniqueTarget::EventChoice, UniqueTarget::Victory}, UniqueFlagSet{}, "Meant to be used together with conditionals, like \"Only available <after adopting [policy]> <while the empire is happy>\". Only allows Building when ALL conditionals are met. Will also block Upgrade and Transform actions. See also CanOnlyBeBuiltWhen", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Unavailable, "Unavailable", "Unavailable", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Building, UniqueTarget::Improvement, UniqueTarget::Policy, UniqueTarget::Tech, UniqueTarget::Promotion, UniqueTarget::Ruins, UniqueTarget::FollowerBelief, UniqueTarget::FounderBelief, UniqueTarget::Event, UniqueTarget::EventChoice, UniqueTarget::Victory}, UniqueFlagSet{}, "Meant to be used together with conditionals, like \"Unavailable <after generating a Great Prophet>\".", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotBuildBuildings, "CannotBuildBuildings", "Cannot build [buildingFilter] buildings", UniqueTargetSet{UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConvertFoodToProductionWhenConstructed, "ConvertFoodToProductionWhenConstructed", "Excess Food converted to Production when under construction", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RequiresPopulation, "RequiresPopulation", "Requires at least [amount] population", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggersAlertOnStart, "TriggersAlertOnStart", "Triggers a global alert upon build start", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggersAlertOnCompletion, "TriggersAlertOnCompletion", "Triggers a global alert upon completion", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},

    // === 03 BUILDING UNIQUES ===
    {UniqueType::CostIncreasesPerCity, "CostIncreasesPerCity", "Cost increases by [amount] per owned city", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CostIncreasesWhenBuilt, "CostIncreasesWhenBuilt", "Cost increases by [amount] when built", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CostPercentageChange, "CostPercentageChange", "[amount]% production cost", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, "Intended to be used with conditionals to dynamically alter construction costs. Multiple bonuses stack multiplicatively: +50% + +50% = x1.5 * x1.5 = +125%", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanOnlyBeBuiltWhen, "CanOnlyBeBuiltWhen", "Can only be built", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, UniqueFlagSet{}, "Meant to be used together with conditionals, like \"Can only be built <after adopting [policy]> <while the empire is happy>\". Only allows Building when ALL conditionals are met. Will also NOT block Upgrade and Transform actions. See also OnlyAvailable.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MustHaveOwnedWithinTiles, "MustHaveOwnedWithinTiles", "Must have an owned [tileFilter] within [amount] tiles", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::EnablesNuclearWeapons, "EnablesNuclearWeapons", "Enables nuclear weapon", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MustBeOn, "MustBeOn", "Must be on [tileFilter]", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MustNotBeOn, "MustNotBeOn", "Must not be on [tileFilter]", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MustBeNextTo, "MustBeNextTo", "Must be next to [tileFilter]", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MustNotBeNextTo, "MustNotBeNextTo", "Must not be next to [tileFilter]", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Unsellable, "Unsellable", "Unsellable", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ObsoleteWith, "ObsoleteWith", "Obsolete with [tech]", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Resource, UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::IndicatesCapital, "IndicatesCapital", "Indicates the capital city", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MovesToNewCapital, "MovesToNewCapital", "Moves to new capital when capital changes", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ProvidesExtraLuxuryFromCityResources, "ProvidesExtraLuxuryFromCityResources", "Provides 1 extra copy of each improved luxury resource near this City", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DestroyedWhenCityCaptured, "DestroyedWhenCityCaptured", "Destroyed when the city is captured", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NotDestroyedWhenCityCaptured, "NotDestroyedWhenCityCaptured", "Never destroyed when the city is captured", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GoldFromCapturingCity, "GoldFromCapturingCity", "[relativeAmount]% Gold given to enemy if city is captured", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RemovesAnnexUnhappiness, "RemovesAnnexUnhappiness", "Removes extra unhappiness from annexed cities", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConnectTradeRoutes, "ConnectTradeRoutes", "Connects trade routes over water", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GainBuildingWhereBuildable, "GainBuildingWhereBuildable", "Automatically built in all cities where it is buildable", UniqueTargetSet{UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CreatesOneImprovement, "CreatesOneImprovement", "Creates a [improvementName] improvement on a specific tile", UniqueTargetSet{UniqueTarget::Building}, kSetOfNoConditionals, "When choosing to construct this building, the player must select a tile where the improvement can be built. Upon building completion, the tile will gain this improvement. Limited to one per building.", nullptr, nullptr, DeprecationLevel::Warning},

    // === 04 UNIT UNIQUES ===
    {UniqueType::FoundCity, "FoundCity", "Founds a new city", UniqueTargetSet{UniqueTarget::UnitAction}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FoundPuppetCity, "FoundPuppetCity", "Founds a new puppet city", UniqueTargetSet{UniqueTarget::UnitAction}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConstructImprovementInstantly, "ConstructImprovementInstantly", "Can instantly construct a [improvementFilter] improvement", UniqueTargetSet{UniqueTarget::UnitAction}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CreateWaterImprovements, "CreateWaterImprovements", "May create improvements on water resources", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BuildImprovements, "BuildImprovements", "Can build [improvementFilter/terrainFilter] improvements on tiles", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanSpreadReligion, "CanSpreadReligion", "Can Spread Religion", UniqueTargetSet{UniqueTarget::UnitAction}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanRemoveHeresy, "CanRemoveHeresy", "Can remove other religions from cities", UniqueTargetSet{UniqueTarget::UnitAction}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MayFoundReligion, "MayFoundReligion", "May found a religion", UniqueTargetSet{UniqueTarget::UnitAction}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MayEnhanceReligion, "MayEnhanceReligion", "May enhance a religion", UniqueTargetSet{UniqueTarget::UnitAction}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AddInCapital, "AddInCapital", "Can be added to [comment] in the Capital", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PreventSpreadingReligion, "PreventSpreadingReligion", "Prevents spreading of religion to the city it is next to", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RemoveOtherReligions, "RemoveOtherReligions", "Removes other religions when spreading religion", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MayParadrop, "MayParadrop", "May Paradrop to [tileFilter] tiles up to [positiveAmount] tiles away", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanAirsweep, "CanAirsweep", "Can perform Air Sweep", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanSpeedupConstruction, "CanSpeedupConstruction", "Can speed up construction of a building", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanSpeedupWonderConstruction, "CanSpeedupWonderConstruction", "Can speed up the construction of a wonder", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanHurryResearch, "CanHurryResearch", "Can hurry technology research", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanHurryPolicy, "CanHurryPolicy", "Can generate a large amount of culture", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanTradeWithCityStateForGoldAndInfluence, "CanTradeWithCityStateForGoldAndInfluence", "Can undertake a trade mission with City-State, giving a large sum of gold and [amount] Influence", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanTransform, "CanTransform", "Can transform to [unit]", UniqueTargetSet{UniqueTarget::UnitAction}, UniqueFlagSet{}, "By default consumes all movement", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AutomationPrimaryAction, "AutomationPrimaryAction", "Automation is a primary action", UniqueTargetSet{UniqueTarget::Unit}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Strength, "Strength", "[relativeAmount]% Strength", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, kAdditiveBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StrengthAmount, "StrengthAmount", "[relativeAmount] Strength", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StrengthNearCapital, "StrengthNearCapital", "[relativeAmount]% Strength decreasing with distance from the capital", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FlankAttackBonus, "FlankAttackBonus", "[relativeAmount]% to Flank Attack bonuses", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StrengthForAdjacentEnemies, "StrengthForAdjacentEnemies", "[relativeAmount]% Strength for enemy [mapUnitFilter] units in adjacent [tileFilter] tiles", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StrengthBonusInRadius, "StrengthBonusInRadius", "[relativeAmount]% Strength bonus for [mapUnitFilter] units within [amount] tiles", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AdditionalAttacks, "AdditionalAttacks", "[amount] additional attacks per turn", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Movement, "Movement", "[amount] Movement", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Sight, "Sight", "[amount] Sight", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global, UniqueTarget::Terrain, UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Range, "Range", "[amount] Range", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AirInterceptionRange, "AirInterceptionRange", "[relativeAmount] Air Interception Range", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Heal, "Heal", "[amount] HP when healing", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ExtraRangedAttack, "ExtraRangedAttack", "Before engaging in combat performs an extra ranged attack with [amount]% of melee combat strength", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::SpreadReligionStrength, "SpreadReligionStrength", "[relativeAmount]% Spread Religion Strength", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StatsWhenSpreading, "StatsWhenSpreading", "When spreading religion to a city, gain [amount] times the amount of followers of other religions as [stat]", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanOnlyAttackUnits, "CanOnlyAttackUnits", "Can only attack [combatantFilter] units", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanOnlyAttackTiles, "CanOnlyAttackTiles", "Can only attack [tileFilter] tiles", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotAttack, "CannotAttack", "Cannot attack", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MustSetUp, "MustSetUp", "Must set up to ranged attack", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::SelfDestructs, "SelfDestructs", "Self-destructs when attacking", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AttackAcrossCoast, "AttackAcrossCoast", "Eliminates combat penalty for attacking across a coast", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AttackOnSea, "AttackOnSea", "May attack when embarked", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AttackAcrossRiver, "AttackAcrossRiver", "Eliminates combat penalty for attacking over a river", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BlastRadius, "BlastRadius", "Blast radius [amount]", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::IndirectFire, "IndirectFire", "Ranged attacks may be performed over obstacles", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NuclearWeapon, "NuclearWeapon", "Nuclear weapon of Strength [amount]", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NoDefensiveTerrainBonus, "NoDefensiveTerrainBonus", "No defensive terrain bonus", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NoDefensiveTerrainPenalty, "NoDefensiveTerrainPenalty", "No defensive terrain penalty", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NoDamagePenaltyWoundedUnits, "NoDamagePenaltyWoundedUnits", "No damage penalty for wounded units", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Uncapturable, "Uncapturable", "Uncapturable", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::WithdrawsBeforeMeleeCombat, "WithdrawsBeforeMeleeCombat", "Withdraws before melee combat", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotCaptureCities, "CannotCaptureCities", "Unable to capture cities", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotPillage, "CannotPillage", "Unable to pillage tiles", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanDestroyCities, "CanDestroyCities", "Destroys [cityFilter] cities instead of capturing", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, "The unit will destroy [cityFilter] cities instead of capturing them, also allows non-melee units to destroy cities.Capital cities (including city states) are immune to this effect.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NoMovementToPillage, "NoMovementToPillage", "No movement cost to pillage", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanMoveAfterAttacking, "CanMoveAfterAttacking", "Can move after attacking", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TransferMovement, "TransferMovement", "Transfer Movement to [mapUnitFilter]", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanMoveImmediatelyOnceBought, "CanMoveImmediatelyOnceBought", "Can move immediately once bought", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::HealsOutsideFriendlyTerritory, "HealsOutsideFriendlyTerritory", "May heal outside of friendly territory", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::HealingEffectsDoubled, "HealingEffectsDoubled", "All healing effects doubled", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, "Does not stack", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::HealsAfterKilling, "HealsAfterKilling", "Heals [amount] damage if it kills a unit", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::HealOnlyByPillaging, "HealOnlyByPillaging", "Can only heal by pillaging", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::HealsEvenAfterAction, "HealsEvenAfterAction", "Unit will heal every turn, even if it performs an action", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::HealAdjacentUnits, "HealAdjacentUnits", "All adjacent units heal [amount] HP when healing", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NoSight, "NoSight", "No Sight", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanSeeOverObstacles, "CanSeeOverObstacles", "Can see over obstacles", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CarryAirUnits, "CarryAirUnits", "Can carry [amount] [mapUnitFilter] units", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, "Using several of these uniques with complex overlapping filters is supported.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CarryExtraAirUnits, "CarryExtraAirUnits", "Can carry [amount] extra [mapUnitFilter] units", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Building}, UniqueFlagSet{}, "For buildings, supports using `Air` for `mapUnitFilter` to increase city air unit capacity.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotBeCarriedBy, "CannotBeCarriedBy", "Cannot be carried by [mapUnitFilter] units", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ChanceInterceptAirAttacks, "ChanceInterceptAirAttacks", "[relativeAmount]% chance to intercept air attacks", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DamageFromInterceptionReduced, "DamageFromInterceptionReduced", "Damage taken from interception reduced by [relativeAmount]%", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DamageWhenIntercepting, "DamageWhenIntercepting", "[relativeAmount]% Damage when intercepting", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ExtraInterceptionsPerTurn, "ExtraInterceptionsPerTurn", "[amount] extra interceptions may be made per turn", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotBeIntercepted, "CannotBeIntercepted", "Cannot be intercepted", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotInterceptUnits, "CannotInterceptUnits", "Cannot intercept [mapUnitFilter] units", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StrengthWhenAirsweep, "StrengthWhenAirsweep", "[relativeAmount]% Strength when performing Air Sweep", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitMaintenanceDiscount, "UnitMaintenanceDiscount", "[relativeAmount]% maintenance costs", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitUpgradeCost, "UnitUpgradeCost", "[relativeAmount]% Gold cost of upgrading", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DamageUnitsPlunder, "DamageUnitsPlunder", "Earn [amount]% of the damage done to [combatantFilter] units as [stockpile]", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CaptureCityPlunder, "CaptureCityPlunder", "Upon capturing a city, receive [amount] times its [stat] production as [stockpile] immediately", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::KillUnitPlunder, "KillUnitPlunder", "Earn [amount]% of killed [mapUnitFilter] unit's [costOrStrength] as [stockpile]", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, kNuclearExclusionExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::KillUnitPlunderNearCity, "KillUnitPlunderNearCity", "Earn [amount]% of [mapUnitFilter] unit's [costOrStrength] as [stockpile] when killed within 4 tiles of a city following this religion", UniqueTargetSet{UniqueTarget::FollowerBelief}, UniqueFlagSet{}, kNuclearExclusionExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::KillUnitCapture, "KillUnitCapture", "May capture killed [mapUnitFilter] units", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, kNuclearExclusionExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FlatXPGain, "FlatXPGain", "[amount] XP gained from combat", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PercentageXPGain, "PercentageXPGain", "[relativeAmount]% XP gained from combat", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, kMultiplicativeBonusExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GreatPersonFromCombat, "GreatPersonFromCombat", "Can be earned through combat", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GreatPersonEarnedFaster, "GreatPersonEarnedFaster", "[greatPerson] is earned [relativeAmount]% faster", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Global}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Invisible, "Invisible", "Invisible to others", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::InvisibleToNonAdjacent, "InvisibleToNonAdjacent", "Invisible to non-adjacent units", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanSeeInvisibleUnits, "CanSeeInvisibleUnits", "Can see invisible [mapUnitFilter] units", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RuinsUpgrade, "RuinsUpgrade", "May upgrade to [unit] through ruins-like effects", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanUpgrade, "CanUpgrade", "Can upgrade to [unit]", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotUpgrade, "CannotUpgrade", "Cannot upgrade", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DestroysImprovementUponAttack, "DestroysImprovementUponAttack", "Destroys tile improvements when attacking", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotMove, "CannotMove", "Cannot move", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DoubleMovementOnTerrain, "DoubleMovementOnTerrain", "Double movement in [terrainFilter]", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AllTilesCost1Move, "AllTilesCost1Move", "All tiles cost 1 movement", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanMoveOnWater, "CanMoveOnWater", "May travel on Water tiles without embarking", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanPassImpassable, "CanPassImpassable", "Can pass through impassable tiles", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::IgnoresTerrainCost, "IgnoresTerrainCost", "Ignores terrain cost", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::IgnoresZOC, "IgnoresZOC", "Ignores Zone of Control", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RoughTerrainPenalty, "RoughTerrainPenalty", "Rough terrain penalty", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanEnterIceTiles, "CanEnterIceTiles", "Can enter ice tiles", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotEmbark, "CannotEmbark", "Cannot embark", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotEnterOcean, "CannotEnterOcean", "Cannot enter ocean tiles", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanEnterForeignTiles, "CanEnterForeignTiles", "May enter foreign tiles without open borders", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanEnterForeignTilesButLosesReligiousStrength, "CanEnterForeignTilesButLosesReligiousStrength", "May enter foreign tiles without open borders, but loses [amount] religious strength each turn it ends there", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ReducedDisembarkCost, "ReducedDisembarkCost", "[nonNegativeAmount] Movement point cost to disembark", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ReducedEmbarkCost, "ReducedEmbarkCost", "[nonNegativeAmount] Movement point cost to embark", UniqueTargetSet{UniqueTarget::Global, UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ForestsAndJunglesAreRoads, "ForestsAndJunglesAreRoads", "All units move through Forest and Jungle Tiles in friendly territory as if they have roads. These tiles can be used to establish City Connections upon researching the Wheel.", UniqueTargetSet{UniqueTarget::Nation}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::IgnoreHillMovementCost, "IgnoreHillMovementCost", "Units ignore terrain costs when moving into any tile with Hills", UniqueTargetSet{UniqueTarget::Nation}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotBeBarbarian, "CannotBeBarbarian", "Never appears as a Barbarian unit", UniqueTargetSet{UniqueTarget::Unit}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ReligiousUnit, "ReligiousUnit", "Religious Unit", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::SpaceshipPart, "SpaceshipPart", "Spaceship part", UniqueTargetSet{UniqueTarget::Unit, UniqueTarget::Building}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TakeReligionOverBirthCity, "TakeReligionOverBirthCity", "Takes your religion over the one in their birth city", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotBeHurried, "CannotBeHurried", "Cannot be hurried", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Tech}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GreatPerson, "GreatPerson", "Great Person - [comment]", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GPPointPool, "GPPointPool", "Is part of Great Person group [comment]", UniqueTargetSet{UniqueTarget::Unit}, UniqueFlagSet{}, "Great people in the same group increase teach other's costs when gained. Gaining one will make all others in the same group cost more GPP.", nullptr, nullptr, DeprecationLevel::Warning},

    // === 05 UNIT ACTION MODIFIERS ===
    {UniqueType::UnitActionConsumeUnit, "UnitActionConsumeUnit", "by consuming this unit", UniqueTargetSet{UniqueTarget::UnitActionModifier}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitActionMovementCost, "UnitActionMovementCost", "for [amount] movement", UniqueTargetSet{UniqueTarget::UnitActionModifier}, UniqueFlagSet{}, "Will consume up to [amount] of Movement to execute", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitActionMovementCostAll, "UnitActionMovementCostAll", "for all movement", UniqueTargetSet{UniqueTarget::UnitActionModifier}, UniqueFlagSet{}, "Will consume all Movement to execute", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitActionMovementCostRequired, "UnitActionMovementCostRequired", "requires [nonNegativeAmount] movement", UniqueTargetSet{UniqueTarget::UnitActionModifier}, UniqueFlagSet{}, "Requires [nonNegativeAmount] of Movement to execute. Unit's Movement is rounded up", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitActionStatsCost, "UnitActionStatsCost", "costs [stats] stats", UniqueTargetSet{UniqueTarget::UnitActionModifier}, UniqueFlagSet{}, "A positive Integer value will be subtracted from your stock. Food and Production will be removed from Closest City's current stock", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitActionStockpileCost, "UnitActionStockpileCost", "costs [amount] [stockpiledResource]", UniqueTargetSet{UniqueTarget::UnitActionModifier}, UniqueFlagSet{}, "A positive Integer value will be subtracted from your stock. Do not confuse with \"Costs [amount] [stockpiledResource]\" (uppercase 'C') for Improvements, Buildings, and Units.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitActionRemovingPromotion, "UnitActionRemovingPromotion", "removing the [promotion] promotion/status", UniqueTargetSet{UniqueTarget::UnitActionModifier}, UniqueFlagSet{}, "Removes the promotion/status from the unit - this is not a cost, units will be able to activate the action even without the promotion/status. To limit, use <with the [promotion] promotion> conditional", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitActionOnce, "UnitActionOnce", "once", UniqueTargetSet{UniqueTarget::UnitActionModifier}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitActionLimitedTimes, "UnitActionLimitedTimes", "[positiveAmount] times", UniqueTargetSet{UniqueTarget::UnitActionModifier}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitActionExtraLimitedTimes, "UnitActionExtraLimitedTimes", "[nonNegativeAmount] additional time(s)", UniqueTargetSet{UniqueTarget::UnitActionModifier}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitActionAfterWhichConsumed, "UnitActionAfterWhichConsumed", "after which this unit is consumed", UniqueTargetSet{UniqueTarget::UnitActionModifier}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},

    // === 06 TILE UNIQUES ===
    {UniqueType::NaturalWonderNeighborCount, "NaturalWonderNeighborCount", "Must be adjacent to [amount] [simpleTerrain] tiles", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NaturalWonderNeighborsRange, "NaturalWonderNeighborsRange", "Must be adjacent to [amount] to [amount] [simpleTerrain] tiles", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NaturalWonderSmallerLandmass, "NaturalWonderSmallerLandmass", "Must not be on [amount] largest landmasses", UniqueTargetSet{UniqueTarget::Terrain, UniqueTarget::Resource}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NaturalWonderLargerLandmass, "NaturalWonderLargerLandmass", "Must be on [amount] largest landmasses", UniqueTargetSet{UniqueTarget::Terrain, UniqueTarget::Resource}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NaturalWonderLatitude, "NaturalWonderLatitude", "Occurs on latitudes from [amount] to [amount] percent of distance equator to pole", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NaturalWonderGroups, "NaturalWonderGroups", "Occurs in groups of [amount] to [amount] tiles", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NaturalWonderConvertNeighbors, "NaturalWonderConvertNeighbors", "Neighboring tiles will convert to [baseTerrain/terrainFeature]", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, "Supports conditionals that need only a Tile as context and nothing else, like `<with [n]% chance>`, and applies them per neighbor.\nIf your mod renames Coast or Lakes, do not use this with one of these as parameter, as the code preventing artifacts won't work.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GrantsStatsToFirstToDiscover, "GrantsStatsToFirstToDiscover", "Grants [stats] to the first civilization to discover it", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DamagesContainingUnits, "DamagesContainingUnits", "Units ending their turn on this terrain take [amount] damage", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TerrainGrantsPromotion, "TerrainGrantsPromotion", "Grants [promotion] ([comment]) to adjacent [mapUnitFilter] units for the rest of the game", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GrantsCityStrength, "GrantsCityStrength", "[amount] Strength for cities built on this terrain", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ProductionBonusWhenRemoved, "ProductionBonusWhenRemoved", "Provides a one-time bonus of [stats] to the closest city when cut down", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier, UniqueFlag::AcceptsGameProgressModifier}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Vegetation, "Vegetation", "Vegetation", UniqueTargetSet{UniqueTarget::Terrain, UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TileProvidesYieldWithoutPopulation, "TileProvidesYieldWithoutPopulation", "Tile provides yield without assigned population", UniqueTargetSet{UniqueTarget::Terrain, UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NullifyYields, "NullifyYields", "Nullifies all other stats this tile provides", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RestrictedBuildableImprovements, "RestrictedBuildableImprovements", "Only [improvementFilter] improvements may be built on this tile", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BlocksLineOfSightAtSameElevation, "BlocksLineOfSightAtSameElevation", "Blocks line-of-sight from tiles at same elevation", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::VisibilityElevation, "VisibilityElevation", "Has an elevation of [amount] for visibility calculations", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OverrideFertility, "OverrideFertility", "Always Fertility [amount] for Map Generation", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AddFertility, "AddFertility", "[amount] to Fertility for Map Generation", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RegionRequirePercentSingleType, "RegionRequirePercentSingleType", "A Region is formed with at least [amount]% [simpleTerrain] tiles, with priority [amount]", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RegionRequirePercentTwoTypes, "RegionRequirePercentTwoTypes", "A Region is formed with at least [amount]% [simpleTerrain] tiles and [simpleTerrain] tiles, with priority [amount]", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RegionRequireFirstLessThanSecond, "RegionRequireFirstLessThanSecond", "A Region can not contain more [simpleTerrain] tiles than [simpleTerrain] tiles", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::IgnoreBaseTerrainForRegion, "IgnoreBaseTerrainForRegion", "Base Terrain on this tile is not counted for Region determination", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RegionExtraResource, "RegionExtraResource", "Starts in regions of this type receive an extra [resource]", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::BlocksResources, "BlocksResources", "Never receives any resources", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ChangesTerrain, "ChangesTerrain", "Becomes [terrainName] when adjacent to [terrainFilter]", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::HasQuality, "HasQuality", "Considered [terrainQuality] when determining start locations", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NoNaturalGeneration, "NoNaturalGeneration", "Doesn't generate naturally", UniqueTargetSet{UniqueTarget::Terrain, UniqueTarget::Resource}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TileGenerationConditions, "TileGenerationConditions", "Occurs at temperature between [fraction] and [fraction] and humidity between [fraction] and [fraction]", UniqueTargetSet{UniqueTarget::Terrain, UniqueTarget::Resource}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OccursInChains, "OccursInChains", "Occurs in chains at high elevations", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OccursInGroups, "OccursInGroups", "Occurs in groups around high elevations", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MajorStrategicFrequency, "MajorStrategicFrequency", "Every [amount] tiles with this terrain will receive a major deposit of a strategic resource.", UniqueTargetSet{UniqueTarget::Terrain}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RareFeature, "RareFeature", "Rare feature", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DestroyableByNukesChance, "DestroyableByNukesChance", "[amount]% Chance to be destroyed by nukes", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FreshWater, "FreshWater", kFreshWater, UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RoughTerrain, "RoughTerrain", "Rough terrain", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CoastalWater, "CoastalWater", "Coastal Water", UniqueTargetSet{UniqueTarget::Terrain}, UniqueFlagSet{}, "Marks water tiles as Coast - all other water tiles count as Ocean. These distinctions are relevant e.g. for map generator or the ability to navigate here.\nNote that terrain filters do not recognize this distinction, filtering for \"Coast\" or \"Ocean\" will only look for a terrain of that name.\nAlso note that for compatibility reasons, terrains named \"Coast\" are assuned to have this Unique even if it's missing. This may be removed in a future version.\nA tile marked this way marks adjacent land tiles as \"Coastal\", so they fulfill the terrain filter, and cities built there can build ships, Harbor, etc.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ExcludedFromMapEditor, "ExcludedFromMapEditor", "Excluded from map editor", UniqueTargetSet{UniqueTarget::Terrain, UniqueTarget::Improvement, UniqueTarget::Resource, UniqueTarget::Nation}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ResourceAmountOnTiles, "ResourceAmountOnTiles", "Deposits in [tileFilter] tiles always provide [amount] resources", UniqueTargetSet{UniqueTarget::Resource}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStateOnlyResource, "CityStateOnlyResource", "Can only be created by Mercantile City-States", UniqueTargetSet{UniqueTarget::Resource}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Stockpiled, "Stockpiled", "Stockpiled", UniqueTargetSet{UniqueTarget::Resource}, UniqueFlagSet{}, "This resource is accumulated each turn, rather than having a set of producers and consumers at a given moment.The current stockpiled amount can be affected with trigger uniques.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityResource, "CityResource", "City-level resource", UniqueTargetSet{UniqueTarget::Resource}, UniqueFlagSet{}, "This resource is calculated on a per-city level rather than a per-civ level", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotBeTraded, "CannotBeTraded", "Cannot be traded", UniqueTargetSet{UniqueTarget::Resource}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NotShownOnWorldScreen, "NotShownOnWorldScreen", "Not shown on world screen", UniqueTargetSet{UniqueTarget::Resource, UniqueTarget::Promotion}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ResourceWeighting, "ResourceWeighting", "Generated with weight [amount]", UniqueTargetSet{UniqueTarget::Resource}, kSetOfHiddenToUsers, "The probability for this resource to be chosen is (this resource weight) / (sum weight of all eligible resources). Resources without a unique are given weight `1`", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MinorDepositWeighting, "MinorDepositWeighting", "Minor deposits generated with weight [amount]", UniqueTargetSet{UniqueTarget::Resource}, kSetOfHiddenToUsers, "The probability for this resource to be chosen is (this resource weight) / (sum weight of all eligible resources). Resources without a unique are not generated as minor deposits.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::LuxuryWeightingForCityStates, "LuxuryWeightingForCityStates", "Generated near City States with weight [amount]", UniqueTargetSet{UniqueTarget::Resource}, kSetOfHiddenToUsers, "The probability for this resource to be chosen is (this resource weight) / (sum weight of all eligible resources). Only assignable to luxuries, resources without a unique are given weight `1`", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::LuxurySpecialPlacement, "LuxurySpecialPlacement", "Special placement during map generation", UniqueTargetSet{UniqueTarget::Resource}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ResourceFrequency, "ResourceFrequency", "Generated on every [amount] tiles", UniqueTargetSet{UniqueTarget::Resource}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::StrategicBalanceResource, "StrategicBalanceResource", "Guaranteed with Strategic Balance resource option", UniqueTargetSet{UniqueTarget::Resource}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AiWillSellAt, "AiWillSellAt", "AI will sell at [amount] Gold", UniqueTargetSet{UniqueTarget::Resource}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AiWillBuyAt, "AiWillBuyAt", "AI will buy at [amount] Gold", UniqueTargetSet{UniqueTarget::Resource}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ImprovementBuildableByFreshWater, "ImprovementBuildableByFreshWater", "Can also be built on tiles adjacent to fresh water", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ImprovementStatsOnTile, "ImprovementStatsOnTile", "[stats] from [tileFilter] tiles", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ImprovementStatsForAdjacencies, "ImprovementStatsForAdjacencies", "[stats] for each adjacent [tileFilter]", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::EnsureMinimumStats, "EnsureMinimumStats", "Ensures a minimum tile yield of [stats]", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanBuildOutsideBorders, "CanBuildOutsideBorders", "Can be built outside your borders", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanBuildJustOutsideBorders, "CanBuildJustOutsideBorders", "Can be built just outside your borders", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanOnlyBeBuiltOnTile, "CanOnlyBeBuiltOnTile", "Can only be built on [tileFilter] tiles", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CannotBuildOnTile, "CannotBuildOnTile", "Cannot be built on [tileFilter] tiles", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanOnlyImproveResource, "CanOnlyImproveResource", "Can only be built to improve a resource", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::NoFeatureRemovalNeeded, "NoFeatureRemovalNeeded", "Does not need removal of [terrainFeature]", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::RemovesFeaturesIfBuilt, "RemovesFeaturesIfBuilt", "Removes removable features when built", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DefensiveBonus, "DefensiveBonus", "Gives a defensive bonus of [relativeAmount]%", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, "Does not accept unit-based conditionals", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ImprovementMaintenance, "ImprovementMaintenance", "Costs [amount] [stat] per turn when in your territory", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ImprovementAllMaintenance, "ImprovementAllMaintenance", "Costs [amount] [stat] per turn", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DamagesAdjacentEnemyUnits, "DamagesAdjacentEnemyUnits", "Adjacent enemy units ending their turn take [amount] damage", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GreatImprovement, "GreatImprovement", "Great Improvement", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::IsAncientRuinsEquivalent, "IsAncientRuinsEquivalent", "Provides a random bonus when entered", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::IsBarbarianCampEquivalent, "IsBarbarianCampEquivalent", "Marks a barbarian camp", UniqueTargetSet{UniqueTarget::Improvement}, kSetOfHiddenToUsers, "When several barbarian camp improvements are available, each new camp chooses one randomly.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Unpillagable, "Unpillagable", "Unpillagable", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PillageYieldRandom, "PillageYieldRandom", "Pillaging this improvement yields approximately [stats]", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier, UniqueFlag::AcceptsGameProgressModifier}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PillageYieldFixed, "PillageYieldFixed", "Pillaging this improvement yields [stats]", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier, UniqueFlag::AcceptsGameProgressModifier}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DestroyedWhenPillaged, "DestroyedWhenPillaged", "Destroyed when pillaged", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Irremovable, "Irremovable", "Irremovable", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AutomatedUnitsWillNotReplace, "AutomatedUnitsWillNotReplace", "Will not be replaced by automated units", UniqueTargetSet{UniqueTarget::Improvement}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ImprovesResources, "ImprovesResources", "Improves [resourceFilter] resource in this tile", UniqueTargetSet{UniqueTarget::Improvement}, kSetOfNoConditionals, "This is offered as an alternative to the improvedBy field of a resource. The result will be cached within the resource definition when loading a game, without knowledge about terrain, cities, civs, units or time. Therefore, most conditionals will not work, only those **not** dependent on game state.", nullptr, nullptr, DeprecationLevel::Warning},

    // === 07 PERSONALITY UNIQUES ===
    {UniqueType::WillNotBuild, "WillNotBuild", "Will not build [baseUnitFilter/buildingFilter]", UniqueTargetSet{UniqueTarget::Personality}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PersonalityAiWeight, "PersonalityAiWeight", "[relativeAmount]% weight to [baseUnitFilter/buildingFilter] for AI decisions", UniqueTargetSet{UniqueTarget::Personality}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},

    // === 08 CONDITIONALS ===
    {UniqueType::ConditionalEveryTurns, "ConditionalEveryTurns", "every [positiveAmount] turns", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBeforeTurns, "ConditionalBeforeTurns", "before turn number [nonNegativeAmount]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalAfterTurns, "ConditionalAfterTurns", "after turn number [nonNegativeAmount]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalSpeed, "ConditionalSpeed", "on [speed] game speed", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalDifficulty, "ConditionalDifficulty", "on [difficulty] difficulty", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalDifficultyOrHigher, "ConditionalDifficultyOrHigher", "on [difficulty] difficulty or higher", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalDifficultyOrLower, "ConditionalDifficultyOrLower", "on [difficulty] difficulty or lower", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalVictoryEnabled, "ConditionalVictoryEnabled", "when [victoryType] Victory is enabled", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalVictoryDisabled, "ConditionalVictoryDisabled", "when [victoryType] Victory is disabled", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalReligionEnabled, "ConditionalReligionEnabled", "when religion is enabled", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalReligionDisabled, "ConditionalReligionDisabled", "when religion is disabled", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalEspionageEnabled, "ConditionalEspionageEnabled", "when espionage is enabled", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalEspionageDisabled, "ConditionalEspionageDisabled", "when espionage is disabled", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalNuclearWeaponsEnabled, "ConditionalNuclearWeaponsEnabled", "when nuclear weapons are enabled", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalNuclearWeaponsDisabled, "ConditionalNuclearWeaponsDisabled", "when nuclear weapons are disabled", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalChance, "ConditionalChance", "with [nonNegativeAmount]% chance", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalTutorialsEnabled, "ConditionalTutorialsEnabled", "if tutorials are enabled", UniqueTargetSet{UniqueTarget::Conditional}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalTutorialCompleted, "ConditionalTutorialCompleted", "if tutorial [comment] is completed", UniqueTargetSet{UniqueTarget::Conditional}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCivFilter, "ConditionalCivFilter", "for [civFilter] Civilizations", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalWar, "ConditionalWar", "when at war", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalNotWar, "ConditionalNotWar", "when not at war", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalGoldenAge, "ConditionalGoldenAge", "during a Golden Age", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalNotGoldenAge, "ConditionalNotGoldenAge", "when not in a Golden Age", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalWLTKD, "ConditionalWLTKD", "during We Love The King Day", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalHappy, "ConditionalHappy", "while the empire is happy", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalDuringEra, "ConditionalDuringEra", "during the [era]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBeforeEra, "ConditionalBeforeEra", "before the [era]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalStartingFromEra, "ConditionalStartingFromEra", "starting from the [era]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalIfStartingInEra, "ConditionalIfStartingInEra", "if starting in the [era]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalFirstCivToResearch, "ConditionalFirstCivToResearch", "if no other Civilization has researched this", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalTech, "ConditionalTech", "after discovering [techFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalNoTech, "ConditionalNoTech", "before discovering [techFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalWhileResearching, "ConditionalWhileResearching", "while researching [techFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, "This condition is fulfilled while the technology is actively being researched (it is the one research points are added to)", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalFirstCivToAdopt, "ConditionalFirstCivToAdopt", "if no other Civilization has adopted this", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalNoCivAdopted, "ConditionalNoCivAdopted", "if no Civilization has adopted [policy/belief]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalAfterPolicyOrBelief, "ConditionalAfterPolicyOrBelief", "after adopting [policy/belief]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBeforePolicyOrBelief, "ConditionalBeforePolicyOrBelief", "before adopting [policy/belief]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBeforePantheon, "ConditionalBeforePantheon", "before founding a Pantheon", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalAfterPantheon, "ConditionalAfterPantheon", "after founding a Pantheon", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBeforeReligion, "ConditionalBeforeReligion", "before founding a religion", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalAfterReligion, "ConditionalAfterReligion", "after founding a religion", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBeforeEnhancingReligion, "ConditionalBeforeEnhancingReligion", "before enhancing a religion", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalAfterEnhancingReligion, "ConditionalAfterEnhancingReligion", "after enhancing a religion", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalAfterGeneratingGreatProphet, "ConditionalAfterGeneratingGreatProphet", "after generating a Great Prophet", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBuildingBuilt, "ConditionalBuildingBuilt", "if [buildingFilter] is constructed", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBuildingNotBuilt, "ConditionalBuildingNotBuilt", "if [buildingFilter] is not constructed", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBuildingBuiltAll, "ConditionalBuildingBuiltAll", "if [buildingFilter] is constructed in all [cityFilter] cities", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBuildingBuiltAmount, "ConditionalBuildingBuiltAmount", "if [buildingFilter] is constructed in at least [positiveAmount] of [cityFilter] cities", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBuildingBuiltByAnybody, "ConditionalBuildingBuiltByAnybody", "if [buildingFilter] is constructed by anybody", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBuildingNotBuiltByAnybody, "ConditionalBuildingNotBuiltByAnybody", "if [buildingFilter] is not constructed by anybody", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalWithResource, "ConditionalWithResource", "with [resource]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalWithoutResource, "ConditionalWithoutResource", "without [resource]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalInternationalProjectPlurality, "ConditionalInternationalProjectPlurality", "if our contribution is the highest", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalInternationalProjectContributionAbove, "ConditionalInternationalProjectContributionAbove", "if contribution is above [countable]%", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalWhenAboveAmountStatResource, "ConditionalWhenAboveAmountStatResource", "when above [amount] [stat/resource]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalWhenBelowAmountStatResource, "ConditionalWhenBelowAmountStatResource", "when below [amount] [stat/resource]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalWhenBetweenStatResource, "ConditionalWhenBetweenStatResource", "when between [amount] and [amount] [stat/resource]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier}, "'Between' is inclusive - so 'between 1 and 5' includes 1 and 5.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalInThisCity, "ConditionalInThisCity", "in this city", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCityFilter, "ConditionalCityFilter", "in [cityFilter] cities", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCityConnected, "ConditionalCityConnected", "in cities connected to the capital", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCityReligion, "ConditionalCityReligion", "in cities with a [religionFilter] religion", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCityNotReligion, "ConditionalCityNotReligion", "in cities not following a [religionFilter] religion", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCityMajorReligion, "ConditionalCityMajorReligion", "in cities with a major religion", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCityEnhancedReligion, "ConditionalCityEnhancedReligion", "in cities with an enhanced religion", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCityThisReligion, "ConditionalCityThisReligion", "in cities following our religion", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCityWithBuilding, "ConditionalCityWithBuilding", "in cities with a [buildingFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCityWithoutBuilding, "ConditionalCityWithoutBuilding", "in cities without a [buildingFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalPopulationFilter, "ConditionalPopulationFilter", "in cities with at least [positiveAmount] [populationFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalExactPopulationFilter, "ConditionalExactPopulationFilter", "in cities with [nonNegativeAmount] [populationFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBetweenPopulationFilter, "ConditionalBetweenPopulationFilter", "in cities with between [amount] and [amount] [populationFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, "'Between' is inclusive - so 'between 1 and 5' includes 1 and 5.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBelowPopulationFilter, "ConditionalBelowPopulationFilter", "in cities with less than [amount] [populationFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalWhenGarrisoned, "ConditionalWhenGarrisoned", "with a garrison", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalOurUnit, "ConditionalOurUnit", "for [mapUnitFilter] units", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalOurUnitOnUnit, "ConditionalOurUnitOnUnit", "when [mapUnitFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalUnitWithPromotion, "ConditionalUnitWithPromotion", "for units with [promotion]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, "Also applies to units with temporary status", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalUnitWithoutPromotion, "ConditionalUnitWithoutPromotion", "for units without [promotion]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, "Also applies to units with temporary status", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalVsCity, "ConditionalVsCity", "vs cities", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalVsUnits, "ConditionalVsUnits", "vs [mapUnitFilter] units", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalVsCombatant, "ConditionalVsCombatant", "vs [combatantFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalVsLargerCiv, "ConditionalVsLargerCiv", "when fighting units from a Civilization with more Cities than you", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalAttacking, "ConditionalAttacking", "when attacking", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalDefending, "ConditionalDefending", "when defending", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalFightingInTiles, "ConditionalFightingInTiles", "when fighting in [tileFilter] tiles", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalForeignContinent, "ConditionalForeignContinent", "on foreign continents", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalAdjacentUnit, "ConditionalAdjacentUnit", "when adjacent to a [mapUnitFilter] unit", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalAboveHP, "ConditionalAboveHP", "when above [positiveAmount] HP", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBelowHP, "ConditionalBelowHP", "when below [positiveAmount] HP", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalBelowMovement, "ConditionalBelowMovement", "when below [positiveAmount] movement", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalAboveMovement, "ConditionalAboveMovement", "when above [nonNegativeAmount] movement", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalHasNotUsedOtherActions, "ConditionalHasNotUsedOtherActions", "if it hasn't used other actions yet", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalStackedWithUnit, "ConditionalStackedWithUnit", "when stacked with a [mapUnitFilter] unit", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalNotStackedWithUnit, "ConditionalNotStackedWithUnit", "when not stacked with a [mapUnitFilter] unit", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalNeighborTiles, "ConditionalNeighborTiles", "with [nonNegativeAmount] to [nonNegativeAmount] neighboring [tileFilter] tiles", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalInTiles, "ConditionalInTiles", "in [tileFilter] tiles", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalInTilesNot, "ConditionalInTilesNot", "in tiles without [tileFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalNearTiles, "ConditionalNearTiles", "within [positiveAmount] tiles of a [tileFilter]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalAdjacentTo, "ConditionalAdjacentTo", "in tiles adjacent to [tileFilter] tiles", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalNotAdjacentTo, "ConditionalNotAdjacentTo", "in tiles not adjacent to [tileFilter] tiles", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalOnWaterMaps, "ConditionalOnWaterMaps", "on water maps", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalInRegionOfType, "ConditionalInRegionOfType", "in [regionType] Regions", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalInRegionExceptOfType, "ConditionalInRegionExceptOfType", "in all except [regionType] Regions", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCountableEqualTo, "ConditionalCountableEqualTo", "when number of [countable] is equal to [countable]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCountableDifferentThan, "ConditionalCountableDifferentThan", "when number of [countable] is different than [countable]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCountableMoreThan, "ConditionalCountableMoreThan", "when number of [countable] is more than [countable]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCountableLessThan, "ConditionalCountableLessThan", "when number of [countable] is less than [countable]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalCountableBetween, "ConditionalCountableBetween", "when number of [countable] is between [countable] and [countable]", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, "'Between' is inclusive - so 'between 1 and 5' includes 1 and 5.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalWhenCarriedBy, "ConditionalWhenCarriedBy", "when carried by [mapUnitFilter] units", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},

    // === 09 TRIGGERED ONE-TIME ===
    {UniqueType::OneTimeFreeUnit, "OneTimeFreeUnit", "Free [unit] appears", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeAmountFreeUnits, "OneTimeAmountFreeUnits", "[positiveAmount] free [unit] units appear", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeRebel, "OneTimeRebel", "A [unit] rebels", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeAmountRebels, "OneTimeAmountRebels", "[positiveAmount] [unit]s rebel", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeFreeUnitRuins, "OneTimeFreeUnitRuins", "Free [unit] found in the ruins", UniqueTargetSet{UniqueTarget::Ruins}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeFreePolicy, "OneTimeFreePolicy", "Free Social Policy", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeAmountFreePolicies, "OneTimeAmountFreePolicies", "[positiveAmount] Free Social Policies", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeEnterGoldenAge, "OneTimeEnterGoldenAge", "Empire enters golden age", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeEnterGoldenAgeTurns, "OneTimeEnterGoldenAgeTurns", "Empire enters a [positiveAmount]-turn Golden Age", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeFreeGreatPerson, "OneTimeFreeGreatPerson", "Free Great Person", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeGainPopulation, "OneTimeGainPopulation", "[amount] population [inCityFilter]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeGainPopulationRandomCity, "OneTimeGainPopulationRandomCity", "[amount] population in a random city", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeDiscoverTech, "OneTimeDiscoverTech", "Discover [tech]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeAdoptPolicyOrBelief, "OneTimeAdoptPolicyOrBelief", "Adopt [policy/belief]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeRemovePolicy, "OneTimeRemovePolicy", "Remove [policyFilter]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeRemovePolicyRefund, "OneTimeRemovePolicyRefund", "Remove [policyFilter] and refund [amount]% of its cost", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeFreeTech, "OneTimeFreeTech", "Free Technology", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeAmountFreeTechs, "OneTimeAmountFreeTechs", "[positiveAmount] Free Technologies", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeFreeTechRuins, "OneTimeFreeTechRuins", "[positiveAmount] free random researchable Tech(s) from the [eraFilter]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeRevealEntireMap, "OneTimeRevealEntireMap", "Reveals the entire map", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeFreeBelief, "OneTimeFreeBelief", "Gain a free [beliefType] belief", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeTriggerVoting, "OneTimeTriggerVoting", "Triggers voting for the Diplomatic Victory", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeConsumeResources, "OneTimeConsumeResources", "Instantly consumes [positiveAmount] [stockpiledResource]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeProvideResources, "OneTimeProvideResources", "Instantly provides [positiveAmount] [stockpiledResource]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeSetStockpile, "OneTimeSetStockpile", "Set [stockpile] to [countable]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeGainResource, "OneTimeGainResource", "Instantly gain [amount] [stockpile]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeGainStat, "OneTimeGainStat", "Gain [amount] [civWideStat]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeGainStatRange, "OneTimeGainStatRange", "Gain [amount]-[amount] [civWideStat]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{UniqueFlag::AcceptsSpeedModifier}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeGainPantheon, "OneTimeGainPantheon", "Gain enough Faith for a Pantheon", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeGainProphet, "OneTimeGainProphet", "Gain enough Faith for [positiveAmount]% of a Great Prophet", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeGainTechPercent, "OneTimeGainTechPercent", "Research [relativeAmount]% of [tech]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeTakeOverTilesInRadius, "OneTimeTakeOverTilesInRadius", "Gain control over [tileFilter] tiles in a [nonNegativeAmount]-tile radius", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeTakeOverTilesInCity, "OneTimeTakeOverTilesInCity", "Gain control over [positiveAmount] tiles [inCityFilter]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeRevealSpecificMapTiles, "OneTimeRevealSpecificMapTiles", "Reveal up to [positiveAmount/'all'] [tileFilter] within a [positiveAmount] tile radius", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeRevealCrudeMap, "OneTimeRevealCrudeMap", "From a randomly chosen tile [positiveAmount] tiles away from the ruins, reveal tiles up to [positiveAmount] tiles away with [positiveAmount]% chance", UniqueTargetSet{UniqueTarget::Ruins}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeGlobalAlert, "OneTimeGlobalAlert", "Triggers the following global alert: [comment]", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, "Supported on Policies and Technologies.\nFor other targets, the generated Notification may not read nicely, and will likely not support translation. Reason: Your [comment] gets a generated introduction, other triggers usually notify _you_, not _others_, and that difference is currently handled by mapping text.\nConditionals evaluate in the context of the civilization having the Unique, not the recipients of the alerts.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeGlobalSpiesWhenEnteringEra, "OneTimeGlobalSpiesWhenEnteringEra", "Every major Civilization gains a spy once a civilization enters this era", UniqueTargetSet{UniqueTarget::Era}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeSpiesLevelUp, "OneTimeSpiesLevelUp", "Promotes all spies [positiveAmount] time(s)", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeGainSpy, "OneTimeGainSpy", "Gain an extra spy", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::SkipPromotion, "SkipPromotion", "Doing so will consume this opportunity to choose a Promotion", UniqueTargetSet{UniqueTarget::Promotion}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FreePromotion, "FreePromotion", "This Promotion is free", UniqueTargetSet{UniqueTarget::Promotion}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeChangeTerrain, "OneTimeChangeTerrain", "Turn this tile into a [terrainName] tile", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeAddResource, "OneTimeAddResource", "Add [resource] to this tile", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeRemoveResourcesFromTile, "OneTimeRemoveResourcesFromTile", "Remove [resourceFilter] resources from this tile", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeRemoveImprovementsFromTile, "OneTimeRemoveImprovementsFromTile", "Remove [improvementFilter] improvements from this tile", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitsGainPromotion, "UnitsGainPromotion", "[mapUnitFilter] units gain the [promotion] promotion", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, "Works only with promotions that are valid for the unit's type - or for promotions that do not specify any.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FreeStatBuildings, "FreeStatBuildings", "Provides the cheapest [stat] building in your first [positiveAmount] cities for free", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::FreeSpecificBuildings, "FreeSpecificBuildings", "Provides a [buildingName] in your first [positiveAmount] cities for free", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerEvent, "TriggerEvent", "Triggers a [event] event", UniqueTargetSet{UniqueTarget::Triggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::MarkTutorialComplete, "MarkTutorialComplete", "Mark tutorial [comment] complete", UniqueTargetSet{UniqueTarget::Triggerable}, kSetOfHiddenNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::PlaySound, "PlaySound", "Play [comment] sound", UniqueTargetSet{UniqueTarget::Triggerable}, kSetOfHiddenToUsers, "See [Images and Audio](Images-and-Audio.md#sounds) for a list of available sounds.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::GetLeaderTitle, "GetLeaderTitle", "Get the leader title of [leaderTitle]", UniqueTargetSet{UniqueTarget::Triggerable}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ChooseMusic, "ChooseMusic", "Choose a music track for [param], [param], [param]", UniqueTargetSet{UniqueTarget::Triggerable}, kSetOfHiddenToUsers, kChooseMusicDocstring, nullptr, nullptr, DeprecationLevel::Warning},

    // === 09 UNIT TRIGGERABLES ===
    {UniqueType::OneTimeUnitHeal, "OneTimeUnitHeal", "[unitTriggerTarget] heals [positiveAmount] HP", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitDamage, "OneTimeUnitDamage", "[unitTriggerTarget] takes [positiveAmount] damage", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitGainXP, "OneTimeUnitGainXP", "[unitTriggerTarget] gains [amount] XP", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitUpgrade, "OneTimeUnitUpgrade", "[unitTriggerTarget] upgrades for free", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitSpecialUpgrade, "OneTimeUnitSpecialUpgrade", "[unitTriggerTarget] upgrades for free including special upgrades", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitGainPromotion, "OneTimeUnitGainPromotion", "[unitTriggerTarget] gains the [promotion] promotion", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitRemovePromotion, "OneTimeUnitRemovePromotion", "[unitTriggerTarget] loses the [promotion] promotion", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitGainMovement, "OneTimeUnitGainMovement", "[unitTriggerTarget] gains [positiveAmount] movement", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitLoseMovement, "OneTimeUnitLoseMovement", "[unitTriggerTarget] loses [positiveAmount] movement", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitGainStatus, "OneTimeUnitGainStatus", "[unitTriggerTarget] gains the [promotion] status for [positiveAmount] turn(s)", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, "Statuses are temporary promotions. They do not stack, and reapplying a specific status take the highest number - so reapplying a 3-turn on a 1-turn makes it 3, but doing the opposite will have no effect. Turns left on the status decrease at the *start of turn*, so bonuses applied for 1 turn are stll applied during other civ's turns.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitLoseStatus, "OneTimeUnitLoseStatus", "[unitTriggerTarget] loses the [promotion] status", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitDestroyed, "OneTimeUnitDestroyed", "[unitTriggerTarget] is destroyed", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitTakeOverCityState, "OneTimeUnitTakeOverCityState", "[unitTriggerTarget] takes over the City-State owning the tile it's standing on", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, "Only allows taking over City-States not at war with the unit's root nation. Does not require a friendship or an alliance with the target City-State.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::OneTimeUnitGetsName, "OneTimeUnitGetsName", "[unitTriggerTarget] gets a name from the [unitNameGroup] group", UniqueTargetSet{UniqueTarget::UnitTriggerable}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},

    // === 10 TRIGGERS ===
    {UniqueType::TriggerUponResearch, "TriggerUponResearch", "upon discovering [techFilter] technology", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponEnteringEra, "TriggerUponEnteringEra", "upon entering the [era]", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponEnteringEraUnfiltered, "TriggerUponEnteringEraUnfiltered", "upon entering a new era", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponAdoptingPolicyOrBelief, "TriggerUponAdoptingPolicyOrBelief", "upon adopting [policy/belief]", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponDeclaringWarFiltered, "TriggerUponDeclaringWarFiltered", "upon declaring war on [civFilter] Civilizations", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponBeingDeclaredWarUpon, "TriggerUponBeingDeclaredWarUpon", "upon being declared war on by [civFilter] Civilizations", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponEnteringWar, "TriggerUponEnteringWar", "upon entering a war with [civFilter] Civilizations", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponSigningPeace, "TriggerUponSigningPeace", "upon signing a peace treaty with [civFilter] Civilizations", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponDeclaringFriendship, "TriggerUponDeclaringFriendship", "upon declaring friendship", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponSigningDefensivePact, "TriggerUponSigningDefensivePact", "upon declaring a defensive pact", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponEnteringGoldenAge, "TriggerUponEnteringGoldenAge", "upon entering a Golden Age", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUpponEndingGoldenAge, "TriggerUpponEndingGoldenAge", "upon ending a Golden Age", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponConqueringCity, "TriggerUponConqueringCity", "upon conquering a city", UniqueTargetSet{UniqueTarget::TriggerCondition, UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponLosingCity, "TriggerUponLosingCity", "upon losing a city", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponFoundingCity, "TriggerUponFoundingCity", "upon founding a city", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponBuildingImprovement, "TriggerUponBuildingImprovement", "upon building a [improvementFilter] improvement", UniqueTargetSet{UniqueTarget::TriggerCondition, UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponDiscoveringNaturalWonder, "TriggerUponDiscoveringNaturalWonder", "upon discovering a Natural Wonder", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponConstructingBuilding, "TriggerUponConstructingBuilding", "upon constructing [buildingFilter]", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponConstructingBuildingCityFilter, "TriggerUponConstructingBuildingCityFilter", "upon constructing [buildingFilter] [inCityFilter]", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponGainingUnit, "TriggerUponGainingUnit", "upon gaining a [baseUnitFilter] unit", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponLosingUnit, "TriggerUponLosingUnit", "upon losing a [mapUnitFilter] unit", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponTurnEnd, "TriggerUponTurnEnd", "upon turn end", UniqueTargetSet{UniqueTarget::TriggerCondition, UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponTurnStart, "TriggerUponTurnStart", "upon turn start", UniqueTargetSet{UniqueTarget::TriggerCondition, UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponFoundingPantheon, "TriggerUponFoundingPantheon", "upon founding a Pantheon", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponFoundingReligion, "TriggerUponFoundingReligion", "upon founding a Religion", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponEnhancingReligion, "TriggerUponEnhancingReligion", "upon enhancing a Religion", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},

    // === 11 UNIT TRIGGERS ===
    {UniqueType::TriggerUponCombat, "TriggerUponCombat", "upon entering combat", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponDamagingUnit, "TriggerUponDamagingUnit", "upon damaging a [mapUnitFilter] unit", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, "Can apply triggers to to damaged unit by setting the first parameter to 'Target Unit'", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponDefeatingUnit, "TriggerUponDefeatingUnit", "upon defeating a [mapUnitFilter] unit", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, kNuclearExclusionExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponExpendingUnit, "TriggerUponExpendingUnit", "upon expending a [mapUnitFilter] unit", UniqueTargetSet{UniqueTarget::TriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponDefeat, "TriggerUponDefeat", "upon being defeated", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, kNuclearExclusionExplanation, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponPromotion, "TriggerUponPromotion", "upon being promoted", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponPromotionGain, "TriggerUponPromotionGain", "upon gaining the [promotion] promotion", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponPromotionLoss, "TriggerUponPromotionLoss", "upon losing the [promotion] promotion", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponStatusGain, "TriggerUponStatusGain", "upon gaining the [promotion] status", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponStatusLoss, "TriggerUponStatusLoss", "upon losing the [promotion] status", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponLosingHealth, "TriggerUponLosingHealth", "upon losing at least [positiveAmount] HP in a single attack", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponEndingTurnInTile, "TriggerUponEndingTurnInTile", "upon ending a turn in a [tileFilter] tile", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponDiscoveringTile, "TriggerUponDiscoveringTile", "upon discovering a [tileFilter] tile", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TriggerUponEnteringTile, "TriggerUponEnteringTile", "upon entering a [tileFilter] tile", UniqueTargetSet{UniqueTarget::UnitTriggerCondition}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},

    // === 90 META ===
    {UniqueType::ConditionalTimedUnique, "ConditionalTimedUnique", "for [nonNegativeAmount] turns", UniqueTargetSet{UniqueTarget::MetaModifier}, UniqueFlagSet{}, "Turns this unique into a trigger, activating this unique as a *global* unique for a number of turns", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AiChoiceWeight, "AiChoiceWeight", "[relativeAmount]% weight to this choice for AI decisions", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::EventChoice, UniqueTarget::FollowerBelief, UniqueTarget::FounderBelief, UniqueTarget::Policy, UniqueTarget::Promotion, UniqueTarget::Tech}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::UnitActionPriority, "UnitActionPriority", "with [amount] priority", UniqueTargetSet{UniqueTarget::UnitActionModifier, UniqueTarget::MetaModifier}, kSetOfHiddenToUsers, "How often this action is used, a higher value means more often and that it should be on an earlier page. 100 is very frequent, 50 is somewhat frequent, less than 25 is press one time for multi-turn movement. A Rare case is > 100 if a button is something like add in capital, promote or something, we need to inform the player that taking the action is an option.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::HiddenFromCivilopedia, "HiddenFromCivilopedia", "Will not be displayed in Civilopedia", UniqueTargetUtil::displayableSet(), kSetOfHiddenToUsers, "Supports conditionals that need only a Game as context and nothing else.\nMost conditionals require at least a Civilization and will **not** work.\nNote that when Civilopedia runs from main menu, conditionals will be ignored.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ShowsWhenUnbuilable, "ShowsWhenUnbuilable", "Shown while unbuilable", UniqueTargetSet{UniqueTarget::Building, UniqueTarget::Unit}, kSetOfHiddenToUsers, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ModifierHiddenFromUsers, "ModifierHiddenFromUsers", "hidden from users", UniqueTargetSet{UniqueTarget::MetaModifier}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::WillNotBeChosenForNewGames, "WillNotBeChosenForNewGames", "Will not be chosen for new games", UniqueTargetSet{UniqueTarget::Nation, UniqueTarget::Victory}, UniqueFlagSet{}, "Unconditional - it is evaluated while a game is being set up, where there is nothing to evaluate conditionals against.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ForEveryCountable, "ForEveryCountable", "for every [countable]", UniqueTargetSet{UniqueTarget::MetaModifier}, UniqueFlagSet{}, "Works for positive numbers only", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ForEveryAdjacentTile, "ForEveryAdjacentTile", "for every adjacent [tileFilter]", UniqueTargetSet{UniqueTarget::MetaModifier}, UniqueFlagSet{}, "Works for positive numbers only", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ForEveryAmountCountable, "ForEveryAmountCountable", "for every [positiveAmount] [countable]", UniqueTargetSet{UniqueTarget::MetaModifier}, UniqueFlagSet{}, "Works for positive numbers only", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ModifiedByGameSpeed, "ModifiedByGameSpeed", "(modified by game speed)", UniqueTargetSet{UniqueTarget::MetaModifier}, UniqueFlagSet{}, "Can only be applied to certain uniques, see details of each unique for specifics", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ModifiedByGameProgress, "ModifiedByGameProgress", "(modified by game progress up to [relativeAmount]%)", UniqueTargetSet{UniqueTarget::MetaModifier}, UniqueFlagSet{}, "Can only be applied to certain uniques, see details of each unique for specifics", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::Comment, "Comment", "Comment [comment]", UniqueTargetUtil::displayableSet(), UniqueFlagSet{}, "Allows displaying arbitrary text in a Unique listing. Only the text within the '[]' brackets will be displayed, the rest serves to allow Ruleset validation to recognize the intent.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CivilopediaLink, "CivilopediaLink", "Civilopedia link [pediaLink]", UniqueTargetSet{UniqueTarget::MetaModifier}, kSetOfHiddenToUsers, "Allows linking a unique to any Civilopedia page when it is listed in Civilopedia normally. This overrides automatic links to objects in the unique's parameters.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DiplomaticRelationshipsCannotChange, "DiplomaticRelationshipsCannotChange", "Diplomatic relationships cannot change", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConvertGoldToScience, "ConvertGoldToScience", "Can convert gold to science with sliders", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AllowCityStatesSpawnUnits, "AllowCityStatesSpawnUnits", "Allow City States to spawn with additional units", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::TradeCivIntroductions, "TradeCivIntroductions", "Can trade civilization introductions for [positiveAmount] Gold", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::DisableReligion, "DisableReligion", "Disable religion", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CanOnlyStartFromStartingEra, "CanOnlyStartFromStartingEra", "Can only start games from the starting era", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, "In this case, 'starting era' means the first defined Era in the entire ruleset.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AllowRazeCapital, "AllowRazeCapital", "Allow raze capital", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::AllowRazeHolyCity, "AllowRazeHolyCity", "Allow raze holy city", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::CityStatesSearchForFirstCitySite, "CityStatesSearchForFirstCitySite", "City-states search for first city location", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, "By default, city-state settlers with no cities yet found on their current tile when valid (predetermined map-gen / editor start). With this unique they use the same nearby-site search as major civs.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::SuppressWarnings, "SuppressWarnings", "Suppress warning [validationWarning]", UniqueTargetUtil::canIncludeSuppressionSet(), kSetOfHiddenNoConditionals, kSuppressionUniqueDocDescription, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ModIncompatibleWith, "ModIncompatibleWith", "Mod is incompatible with [modFilter]", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, "Specifies that your Mod is incompatible with another. Always treated symmetrically, and cannot be overridden by the Mod you are declaring as incompatible.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ModRequires, "ModRequires", "Mod requires [modFilter]", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, "Specifies that your Extension Mod is only available if any other Mod matching the filter is active.\nMultiple copies of this Unique cannot be used to specify alternatives, they work as 'and' logic. If you need alternates and wildcards can't filter them well enough, please open an issue.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ModIsAudioVisualOnly, "ModIsAudioVisualOnly", "Should only be used as permanent audiovisual mod", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ModIsAudioVisual, "ModIsAudioVisual", "Can be used as permanent audiovisual mod", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ModIsNotAudioVisual, "ModIsNotAudioVisual", "Cannot be used as permanent audiovisual mod", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ModMapPreselection, "ModMapPreselection", "Mod preselects map [comment]", UniqueTargetSet{UniqueTarget::ModOptions}, kSetOfNoConditionals, "Only meaningful for Mods containing several maps. When this mod is selected on the new game screen's custom maps mod dropdown, the named map will be selected on the map dropdown. Also disables selection by recently modified. Case insensitive.", nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalModEnabled, "ConditionalModEnabled", "if [modFilter] is enabled", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},
    {UniqueType::ConditionalModNotEnabled, "ConditionalModNotEnabled", "if [modFilter] is not enabled", UniqueTargetSet{UniqueTarget::Conditional}, UniqueFlagSet{}, nullptr, nullptr, nullptr, DeprecationLevel::Warning},

    // === 99 DEPRECATED ===
    {UniqueType::CityStateMilitaryUnitsOld, "CityStateMilitaryUnitsOld", "Provides military units every \xE2\x89\x88[positiveAmount] turns", UniqueTargetSet{UniqueTarget::CityState}, UniqueFlagSet{}, nullptr, "As of 5.0.3", "Provides [{Military} {Land}] units every \xE2\x89\x88[positiveAmount] turns", DeprecationLevel::Warning}
}};

std::size_t uniqueTypeIndex(UniqueType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(UNIQUE_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid UniqueType enum value");
    }
    return static_cast<std::size_t>(raw);
}

std::size_t errorSeverityIndex(UniqueParameterErrorSeverity severity) {
    const int raw = static_cast<int>(severity);
    if (raw < 0 || raw >= static_cast<int>(UNIQUE_PARAMETER_ERROR_SEVERITY_COUNT)) {
        throw std::invalid_argument("Invalid UniqueParameterErrorSeverity enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, UNIQUE_PARAMETER_ERROR_SEVERITY_COUNT>& errorSeverityNameTable() {
    static const std::array<std::string, UNIQUE_PARAMETER_ERROR_SEVERITY_COUNT> kNames = {
        "PossibleFilteringUnique",
        "RulesetSpecific",
        "RulesetInvariant"
    };
    return kNames;
}

const std::vector<UniqueTypeMetadata>& metadataTable() {
    static const std::vector<UniqueTypeMetadata> kTable = [] {
        std::vector<UniqueTypeMetadata> table;
        table.reserve(UNIQUE_TYPE_COUNT);
        for (const RawUniqueTypeEntry& raw : kRawEntries) {
            UniqueTypeMetadata meta;
            meta.type = raw.type;
            meta.name = raw.name;
            meta.text = raw.text;
            meta.placeholderText = unciv::models::translations::getPlaceholderText(meta.text);
            meta.targetTypes = raw.targetTypes;
            meta.flags = raw.flags;
            if (raw.docDescription != nullptr) {
                meta.docDescription = std::string(raw.docDescription);
            }
            meta.parameterTypeNames = UniqueTypeUtil::parameterTypeMapInitializer(meta.text);
            if (raw.deprecatedMessage != nullptr) {
                DeprecationAnnotation ann;
                ann.message = raw.deprecatedMessage;
                if (raw.deprecatedReplaceWith != nullptr) {
                    ann.replaceWith.expression = raw.deprecatedReplaceWith;
                }
                ann.level = raw.deprecatedLevel;
                meta.deprecationAnnotation = std::move(ann);
            }
            table.push_back(std::move(meta));
        }
        return table;
    }();
    return kTable;
}

const std::unordered_map<std::string, UniqueType>& valuesByNameMap() {
    static const std::unordered_map<std::string, UniqueType> kMap = [] {
        std::unordered_map<std::string, UniqueType> map;
        map.reserve(UNIQUE_TYPE_COUNT);
        for (const RawUniqueTypeEntry& raw : kRawEntries) {
            map.emplace(raw.name, raw.type);
        }
        return map;
    }();
    return kMap;
}

} // namespace

const std::array<UniqueType, UNIQUE_TYPE_COUNT>& UniqueTypeUtil::entries() {
    static const std::array<UniqueType, UNIQUE_TYPE_COUNT> kEntries = [] {
        std::array<UniqueType, UNIQUE_TYPE_COUNT> arr{};
        for (std::size_t i = 0; i < UNIQUE_TYPE_COUNT; ++i) {
            arr[i] = kRawEntries[i].type;
        }
        return arr;
    }();
    return kEntries;
}

const std::array<UniqueType, UNIQUE_TYPE_COUNT>& UniqueTypeUtil::values() {
    return entries();
}

const UniqueTypeMetadata& UniqueTypeUtil::metadata(UniqueType type) {
    return metadataTable()[uniqueTypeIndex(type)];
}

const std::string& UniqueTypeUtil::name(UniqueType type) {
    return metadata(type).name;
}

const std::string& UniqueTypeUtil::text(UniqueType type) {
    return metadata(type).text;
}

const std::string& UniqueTypeUtil::placeholderText(UniqueType type) {
    return metadata(type).placeholderText;
}

const UniqueTargetSet& UniqueTypeUtil::targetTypes(UniqueType type) {
    return metadata(type).targetTypes;
}

const UniqueFlagSet& UniqueTypeUtil::flags(UniqueType type) {
    return metadata(type).flags;
}

bool UniqueTypeUtil::hasFlag(UniqueType type, UniqueFlag flag) {
    return flags(type).contains(flag);
}

const std::optional<std::string>& UniqueTypeUtil::docDescription(UniqueType type) {
    return metadata(type).docDescription;
}

const std::vector<std::vector<std::string>>& UniqueTypeUtil::parameterTypeNames(UniqueType type) {
    return metadata(type).parameterTypeNames;
}

std::vector<std::vector<std::string>> UniqueTypeUtil::parameterTypeMapInitializer(
    std::string_view uniqueText) {
    std::vector<std::vector<std::string>> map;
    const std::vector<std::string> placeholders =
        unciv::models::translations::getPlaceholderParameters(uniqueText);
    map.reserve(placeholders.size());
    for (const std::string& placeholder : placeholders) {
        std::vector<std::string> matchingNames;
        std::size_t start = 0;
        while (start <= placeholder.size()) {
            const std::size_t slash = placeholder.find('/', start);
            const std::size_t end =
                (slash == std::string::npos) ? placeholder.size() : slash;
            std::string token = placeholder.substr(start, end - start);
            // Strip any number of trailing ASCII digits (mirrors `Regex("\\d+$")`).
            while (!token.empty() &&
                   std::isdigit(static_cast<unsigned char>(token.back())) != 0) {
                token.pop_back();
            }
            matchingNames.push_back(std::move(token));
            if (slash == std::string::npos) {
                break;
            }
            start = slash + 1;
        }
        map.push_back(std::move(matchingNames));
    }
    return map;
}

const std::optional<DeprecationAnnotation>& UniqueTypeUtil::getDeprecationAnnotation(
    UniqueType type) {
    return metadata(type).deprecationAnnotation;
}

bool UniqueTypeUtil::isDeprecated(UniqueType type) {
    return metadata(type).deprecationAnnotation.has_value();
}

bool UniqueTypeUtil::canAcceptUniqueTarget(UniqueType type, UniqueTarget uniqueTarget) {
    for (UniqueTarget declaredTarget : targetTypes(type)) {
        if (UniqueTargetUtil::canAcceptUniqueTarget(uniqueTarget, declaredTarget)) {
            return true;
        }
    }
    return false;
}

const std::string& UniqueTypeUtil::toString(UniqueType type) {
    return text(type);
}

const gdx::OrderedMap<std::string, UniqueType>& UniqueTypeUtil::uniqueTypeMap() {
    static const gdx::OrderedMap<std::string, UniqueType> kMap = [] {
        gdx::OrderedMap<std::string, UniqueType> map;
        for (const UniqueTypeMetadata& meta : metadataTable()) {
            map.insertOrAssign(meta.placeholderText, meta.type);
        }
        return map;
    }();
    return kMap;
}

std::optional<UniqueType> UniqueTypeUtil::fromPlaceholderText(
    std::string_view placeholderTextStr) {
    const auto& map = uniqueTypeMap();
    const UniqueType* found = map.getPtr(std::string(placeholderTextStr));
    if (found == nullptr) {
        return std::nullopt;
    }
    return *found;
}

UniqueType UniqueTypeUtil::valueOf(std::string_view enumName) {
    const auto parsed = safeValueOf(enumName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::unique::UniqueType." +
            std::string(enumName));
    }
    return *parsed;
}

std::optional<UniqueType> UniqueTypeUtil::safeValueOf(std::string_view enumName) {
    const auto& map = valuesByNameMap();
    const auto it = map.find(std::string(enumName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool UniqueTypeUtil::isValid(std::string_view enumName) {
    return safeValueOf(enumName).has_value();
}

const gdx::OrderedSet<std::string>& UniqueTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const RawUniqueTypeEntry& raw : kRawEntries) {
            out.insert(std::string(raw.name));
        }
        return out;
    }();
    return kNames;
}

std::string_view UniqueTypeUtil::getRulesetErrorSeverityName(
    UniqueParameterErrorSeverity severity) noexcept {
    switch (severity) {
        case UniqueParameterErrorSeverity::PossibleFilteringUnique:
            return "WarningOptionsOnly";
        case UniqueParameterErrorSeverity::RulesetSpecific:
            return "Warning";
        case UniqueParameterErrorSeverity::RulesetInvariant:
            return "Error";
    }
    return "Error";
}

const std::string& UniqueTypeUtil::errorSeverityName(UniqueParameterErrorSeverity severity) {
    return errorSeverityNameTable()[errorSeverityIndex(severity)];
}

UniqueParameterErrorSeverity UniqueTypeUtil::errorSeverityValueOf(std::string_view name) {
    const auto parsed = errorSeveritySafeValueOf(name);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::unique::UniqueParameterErrorSeverity." +
            std::string(name));
    }
    return *parsed;
}

std::optional<UniqueParameterErrorSeverity> UniqueTypeUtil::errorSeveritySafeValueOf(
    std::string_view name) {
    if (name == "PossibleFilteringUnique") {
        return UniqueParameterErrorSeverity::PossibleFilteringUnique;
    }
    if (name == "RulesetSpecific") {
        return UniqueParameterErrorSeverity::RulesetSpecific;
    }
    if (name == "RulesetInvariant") {
        return UniqueParameterErrorSeverity::RulesetInvariant;
    }
    return std::nullopt;
}

nlohmann::json UniqueTypeUtil::toJson(UniqueType type) {
    return nlohmann::json(name(type));
}

UniqueType UniqueTypeUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for UniqueType");
    }
    const std::string raw = j.get<std::string>();
    if (const auto byName = safeValueOf(raw); byName.has_value()) {
        return *byName;
    }
    if (const auto byPlaceholder = fromPlaceholderText(raw); byPlaceholder.has_value()) {
        return *byPlaceholder;
    }
    throw std::invalid_argument(
        "No enum constant unciv::models::ruleset::unique::UniqueType." + raw);
}

nlohmann::json UniqueTypeUtil::toJson(UniqueParameterErrorSeverity severity) {
    return nlohmann::json(errorSeverityName(severity));
}

UniqueParameterErrorSeverity UniqueTypeUtil::errorSeverityFromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for UniqueParameterErrorSeverity");
    }
    return errorSeverityValueOf(j.get<std::string>());
}

const UniqueTypeMetadata& uniqueTypeMetadata(UniqueType type) {
    return UniqueTypeUtil::metadata(type);
}

const std::string& uniqueTypeName(UniqueType type) {
    return UniqueTypeUtil::name(type);
}

const std::string& uniqueTypeText(UniqueType type) {
    return UniqueTypeUtil::text(type);
}

const std::string& uniqueTypePlaceholderText(UniqueType type) {
    return UniqueTypeUtil::placeholderText(type);
}

const UniqueTargetSet& uniqueTypeTargetTypes(UniqueType type) {
    return UniqueTypeUtil::targetTypes(type);
}

const UniqueFlagSet& uniqueTypeFlags(UniqueType type) {
    return UniqueTypeUtil::flags(type);
}

const std::optional<std::string>& uniqueTypeDocDescription(UniqueType type) {
    return UniqueTypeUtil::docDescription(type);
}

const std::vector<std::vector<std::string>>& uniqueTypeParameterTypeNames(UniqueType type) {
    return UniqueTypeUtil::parameterTypeNames(type);
}

const std::optional<DeprecationAnnotation>& getDeprecationAnnotation(UniqueType type) {
    return UniqueTypeUtil::getDeprecationAnnotation(type);
}

bool canAcceptUniqueTarget(UniqueType type, UniqueTarget uniqueTarget) {
    return UniqueTypeUtil::canAcceptUniqueTarget(type, uniqueTarget);
}

UniqueType uniqueTypeValueOf(std::string_view enumName) {
    return UniqueTypeUtil::valueOf(enumName);
}

std::optional<UniqueType> uniqueTypeSafeValueOf(std::string_view enumName) {
    return UniqueTypeUtil::safeValueOf(enumName);
}

std::optional<UniqueType> uniqueTypeFromPlaceholderText(std::string_view placeholderTextStr) {
    return UniqueTypeUtil::fromPlaceholderText(placeholderTextStr);
}

const std::string& toString(UniqueType type) {
    return UniqueTypeUtil::toString(type);
}

std::string_view getRulesetErrorSeverityName(UniqueParameterErrorSeverity severity) noexcept {
    return UniqueTypeUtil::getRulesetErrorSeverityName(severity);
}

const std::string& uniqueParameterErrorSeverityName(UniqueParameterErrorSeverity severity) {
    return UniqueTypeUtil::errorSeverityName(severity);
}

UniqueParameterErrorSeverity uniqueParameterErrorSeverityValueOf(std::string_view name) {
    return UniqueTypeUtil::errorSeverityValueOf(name);
}

std::optional<UniqueParameterErrorSeverity> uniqueParameterErrorSeveritySafeValueOf(
    std::string_view name) {
    return UniqueTypeUtil::errorSeveritySafeValueOf(name);
}

std::ostream& operator<<(std::ostream& os, UniqueType type) {
    return os << UniqueTypeUtil::toString(type);
}

std::ostream& operator<<(std::ostream& os, UniqueParameterErrorSeverity severity) {
    return os << UniqueTypeUtil::errorSeverityName(severity);
}

void to_json(nlohmann::json& j, UniqueType type) {
    j = UniqueTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, UniqueType& type) {
    type = UniqueTypeUtil::fromJson(j);
}

void to_json(nlohmann::json& j, UniqueParameterErrorSeverity severity) {
    j = UniqueTypeUtil::errorSeverityName(severity);
}

void from_json(const nlohmann::json& j, UniqueParameterErrorSeverity& severity) {
    severity = UniqueTypeUtil::errorSeverityFromJson(j);
}

} // namespace unciv::models::ruleset::unique
