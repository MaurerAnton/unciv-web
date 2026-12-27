#include "unciv/models/ruleset/unique/DeprecatedUniques.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models::ruleset::unique {

namespace {

struct RawDeprecatedEntry {
    DeprecatedUniqueType type;
    const char* name;
    const char* text;
    const char* deprecationMessage;
    const char* replacementExpression;
    DeprecatedUniqueAnnotation::Level deprecationLevel;
    const char* targetsCsv;
    const char* flagsCsv;
    const char* docDescription;
};

constexpr RawDeprecatedEntry kRawEntries[DEPRECATED_UNIQUE_TYPE_COUNT] = {
    {DeprecatedUniqueType::FoodConsumptionBySpecialists, "FoodConsumptionBySpecialists",
     "[relativeAmount]% Food consumption by specialists [inCityFilter]",
     "As of 4.19.10",
     "[relativeAmount]% Food consumption by [Specialists] [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::TripleGoldFromEncampmentsAndCities, "TripleGoldFromEncampmentsAndCities",
     "Receive triple Gold from Barbarian encampments and pillaging Cities",
     "As of 4.18.15",
     "Receive [+200]% Gold from Barbarian encampments and pillaging Cities",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DoublesGoldFromCapturingCity, "DoublesGoldFromCapturingCity",
     "Doubles Gold given to enemy if city is captured",
     "As of 4.18.15",
     "[+100]% Gold given to enemy if city is captured <in this city>",
     DeprecatedUniqueAnnotation::Level::Error, "Building", "", nullptr},
    {DeprecatedUniqueType::TriggerUponDeclaringWar, "TriggerUponDeclaringWar",
     "upon declaring war with a major Civilization",
     "As of 4.17.12",
     "upon declaring war on [Major] Civilizations",
     DeprecatedUniqueAnnotation::Level::Error, "TriggerCondition", "", nullptr},
    {DeprecatedUniqueType::MayParadropOld, "MayParadropOld",
     "May Paradrop up to [positiveAmount] tiles from inside friendly territory",
     "As of 4.17.4",
     "May Paradrop to [Land] tiles up to [positiveAmount] tiles away <in [{Friendly} {Land}] tiles>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::StrategicResourcesIncrease, "StrategicResourcesIncrease",
     "Quantity of strategic resources produced by the empire +[relativeAmount]%",
     "As of 4.16.18",
     "[relativeAmount]% [Strategic] resource production",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DoubleResourceProduced, "DoubleResourceProduced",
     "Double quantity of [resource] produced",
     "As of 4.16.18",
     "[+100]% [resource] resource production",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::BuildingMaintenanceOld, "BuildingMaintenanceOld",
     "[relativeAmount]% maintenance cost for buildings [inCityFilter]",
     "as of 4.16.13",
     "[relativeAmount]% maintenance cost for [all] buildings [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::RemoveAnnexUnhappiness, "RemoveAnnexUnhappiness",
     "Remove extra unhappiness from annexed cities",
     "As of 4.16.14",
     "Removes extra unhappiness from annexed cities",
     DeprecatedUniqueAnnotation::Level::Error, "Building", "", nullptr},
    {DeprecatedUniqueType::StrengthWhenStacked, "StrengthWhenStacked",
     "[relativeAmount]% Strength when stacked with [mapUnitFilter]",
     "As of 4.16.14",
     "[relativeAmount]% Strength <when stacked with a [mapUnitFilter] unit>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::ConditionalBetweenHappiness, "ConditionalBetweenHappiness",
     "when between [amount] and [amount] Happiness",
     "As of 4.16.18",
     "when between [amount] and [amount] [Happiness]",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", " 'Between' is inclusive - so 'between 1 and 5' includes 1 and 5."},
    {DeprecatedUniqueType::ConditionalAboveHappiness, "ConditionalAboveHappiness",
     "when above [amount] Happiness",
     "As of 4.16.18",
     "when above [amount] [Happiness]",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::ConditionalBelowHappiness, "ConditionalBelowHappiness",
     "when below [amount] Happiness",
     "As of 4.16.18",
     "when below [amount] [Happiness]",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::HiddenBeforeAmountPolicies, "HiddenBeforeAmountPolicies",
     "Hidden until [amount] social policy branches have been completed",
     "As of 4.16.0",
     "Unavailable <when number of [Completed Policy branches] is less than [amount]>",
     DeprecatedUniqueAnnotation::Level::Error, "Building,Unit", "", nullptr},
    {DeprecatedUniqueType::UnitStartingExperienceOld, "UnitStartingExperienceOld",
     "New [baseUnitFilter] units start with [amount] Experience [inCityFilter]",
     "As of 4.15.11",
     "New [baseUnitFilter] units start with [amount] XP [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::CityStateCanBeBoughtForGoldOld, "CityStateCanBeBoughtForGoldOld",
     "Can spend Gold to annex or puppet a City-State that has been your ally for [amount] turns.",
     "As of 4.15.2",
     "Can spend Gold to annex or puppet a City-State that has been your Ally for [amount] turns",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DefenceBonusWhenEmbarked, "DefenceBonusWhenEmbarked",
     "Defense bonus when embarked",
     "As of 4.14.6",
     "[+100]% Strength <when defending> <when [Embarked]>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit,Global", "", nullptr},
    {DeprecatedUniqueType::HiddenWithoutVictoryType, "HiddenWithoutVictoryType",
     "Hidden when [victoryType] Victory is disabled",
     "As of 4.13.18",
     "Only available <when [victoryType] Victory is enabled>",
     DeprecatedUniqueAnnotation::Level::Error, "Building,Unit", "HiddenToUsers", nullptr},
    {DeprecatedUniqueType::HiddenWithoutReligion, "HiddenWithoutReligion",
     "Hidden when religion is disabled",
     "As of 4.13.18",
     "Only available <when religion is enabled>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit,Building,Ruins,Tutorial", "HiddenToUsers", nullptr},
    {DeprecatedUniqueType::HiddenWithoutEspionage, "HiddenWithoutEspionage",
     "Hidden when espionage is disabled",
     "As of 4.13.19",
     "Only available <when espionage is enabled>",
     DeprecatedUniqueAnnotation::Level::Error, "Building", "HiddenToUsers", nullptr},
    {DeprecatedUniqueType::ConditionalCivFilterOld, "ConditionalCivFilterOld",
     "for [civFilter]",
     "As of 4.13.15",
     "for [civFilter] Civilizations",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::OneTimeUnitGainMovementOld, "OneTimeUnitGainMovementOld",
     "This Unit gains [amount] movement",
     "As of 4.13.2",
     "[This Unit] gains [amount] movement",
     DeprecatedUniqueAnnotation::Level::Error, "UnitTriggerable", "", nullptr},
    {DeprecatedUniqueType::OneTimeUnitRemovePromotionOld, "OneTimeUnitRemovePromotionOld",
     "This Unit loses the [promotion] promotion",
     "As of 4.13.2",
     "[This Unit] loses the [promotion] promotion",
     DeprecatedUniqueAnnotation::Level::Error, "UnitTriggerable", "", nullptr},
    {DeprecatedUniqueType::OneTimeUnitGainPromotionOld, "OneTimeUnitGainPromotionOld",
     "This Unit gains the [promotion] promotion",
     "As of 4.13.2",
     "[This Unit] gains the [promotion] promotion",
     DeprecatedUniqueAnnotation::Level::Error, "UnitTriggerable", "", nullptr},
    {DeprecatedUniqueType::OneTimeUnitSpecialUpgradeOld, "OneTimeUnitSpecialUpgradeOld",
     "This Unit upgrades for free including special upgrades",
     "As of 4.13.2",
     "[This Unit] upgrades for free including special upgrades",
     DeprecatedUniqueAnnotation::Level::Error, "UnitTriggerable", "", nullptr},
    {DeprecatedUniqueType::OneTimeUnitHealOld, "OneTimeUnitHealOld",
     "Heal this unit by [positiveAmount] HP",
     "As of 4.13.2",
     "[This Unit] heals [positiveAmount] HP",
     DeprecatedUniqueAnnotation::Level::Error, "UnitTriggerable", "", nullptr},
    {DeprecatedUniqueType::OneTimeUnitDamageOld, "OneTimeUnitDamageOld",
     "This Unit takes [positiveAmount] damage",
     "As of 4.13.2",
     "[This Unit] takes [positiveAmount] damage",
     DeprecatedUniqueAnnotation::Level::Error, "UnitTriggerable", "", nullptr},
    {DeprecatedUniqueType::OneTimeUnitGainXPOld, "OneTimeUnitGainXPOld",
     "This Unit gains [amount] XP",
     "As of 4.13.2",
     "[This Unit] gains [amount] XP",
     DeprecatedUniqueAnnotation::Level::Error, "UnitTriggerable", "", nullptr},
    {DeprecatedUniqueType::OneTimeUnitUpgradeOld, "OneTimeUnitUpgradeOld",
     "This Unit upgrades for free",
     "As of 4.13.2",
     "[This Unit] upgrades for free",
     DeprecatedUniqueAnnotation::Level::Error, "UnitTriggerable", "", nullptr},
    {DeprecatedUniqueType::OneTimeUnitLoseMovementOld, "OneTimeUnitLoseMovementOld",
     "This Unit loses [amount] movement",
     "As of 4.13.2",
     "[This Unit] loses [amount] movement",
     DeprecatedUniqueAnnotation::Level::Error, "UnitTriggerable", "", nullptr},
    {DeprecatedUniqueType::NaturalWonderConvertNeighborsExcept, "NaturalWonderConvertNeighborsExcept",
     "Neighboring tiles except [simpleTerrain] will convert to [baseTerrain/terrainFeature]",
     "As of 4.12.19",
     "Neighboring tiles will convert to [baseTerrain/terrainFeature] <in tiles without [simpleTerrain]>",
     DeprecatedUniqueAnnotation::Level::Error, "Terrain", "HiddenToUsers", "Supports conditionals that need only a Tile as context and nothing else, like `<with [n]% chance>`, and applies them per neighbor.\nIf your mod renames Coast or Lakes, do not use this with one of these as parameter, as the code preventing artifacts won't work."},
    {DeprecatedUniqueType::ConditionalAdjacentToOld, "ConditionalAdjacentToOld",
     "in tiles adjacent to [tileFilter]",
     "As of 4.12.16",
     "in tiles adjacent to [tileFilter] tiles",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::ConditionalNotAdjacentToOld, "ConditionalNotAdjacentToOld",
     "in tiles not adjacent to [tileFilter]",
     "As of 4.12.16",
     "in tiles not adjacent to [tileFilter] tiles",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::TakesOverAdjacentTiles, "TakesOverAdjacentTiles",
     "Constructing it will take over the tiles around it and assign them to your closest city",
     "As of 4.12.15",
     "Gain control over [all] tiles in a [1]-tile radius",
     DeprecatedUniqueAnnotation::Level::Error, "Improvement", "", nullptr},
    {DeprecatedUniqueType::NoDamagePenalty, "NoDamagePenalty",
     "Damage is ignored when determining unit Strength",
     "As of 4.12.4",
     "No damage penalty for wounded units",
     DeprecatedUniqueAnnotation::Level::Error, "Unit,Global", "", nullptr},
    {DeprecatedUniqueType::MayWithdraw, "MayWithdraw",
     "May withdraw before melee ([amount]%)",
     "As of 4.12.4",
     "Withdraws before melee combat <with [amount]% chance>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::ConditionalCountableGreaterThan, "ConditionalCountableGreaterThan",
     "when number of [countable] is greater than [countable]",
     "As of 4.12.3",
     "when number of [countable] is more than [countable]",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::ConditionalBeforeTurnsOld, "ConditionalBeforeTurnsOld",
     "before [amount] turns",
     "As of 4.12.3",
     "before turn number [amount]",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::ConditionalAfterTurnsOld, "ConditionalAfterTurnsOld",
     "after [amount] turns",
     "As of 4.12.3",
     "after turn number [amount]",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::ProvidesGoldWheneverGreatPersonExpended, "ProvidesGoldWheneverGreatPersonExpended",
     "Provides a sum of gold each time you spend a Great Person",
     "As of 4.11.19",
     "Gain [100] [Gold] <upon expending a [Great Person] unit> <(modified by game speed)>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::ProvidesStatsWheneverGreatPersonExpended, "ProvidesStatsWheneverGreatPersonExpended",
     "[stats] whenever a Great Person is expended",
     "As of 4.11.19",
     "Gain [amount] [stat] <upon expending a [Great Person] unit> <(modified by game speed)>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::OneTimeGainStatSpeed, "OneTimeGainStatSpeed",
     "Gain [amount] [stat] (modified by game speed)",
     "As of 4.11.18",
     "Gain [amount] [stat] <(modified by game speed)>",
     DeprecatedUniqueAnnotation::Level::Error, "Triggerable", "", nullptr},
    {DeprecatedUniqueType::ConditionalWhenAboveAmountStatResourceSpeed, "ConditionalWhenAboveAmountStatResourceSpeed",
     "when above [amount] [stat/resource] (modified by game speed)",
     "As of 4.11.18",
     "when above [amount] [stat/resource] <(modified by game speed)>",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::ConditionalWhenBelowAmountStatResourceSpeed, "ConditionalWhenBelowAmountStatResourceSpeed",
     "when below [amount] [stat/resource] (modified by game speed)",
     "As of 4.11.18",
     "when below [amount] [stat/resource] <(modified by game speed)>",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::ConditionalWhenBetweenStatResourceSpeed, "ConditionalWhenBetweenStatResourceSpeed",
     "when between [amount] and [amount] [stat/resource] (modified by game speed)",
     "As of 4.11.18",
     "when between [amount] and [amount] [stat/resource] <(modified by game speed)>",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::StatsWhenAdoptingReligionSpeed, "StatsWhenAdoptingReligionSpeed",
     "[stats] when a city adopts this religion for the first time (modified by game speed)",
     "As of 4.11.18",
     "[stats] when a city adopts this religion for the first time <(modified by game speed)>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::GrantsGoldToFirstToDiscover, "GrantsGoldToFirstToDiscover",
     "Grants 500 Gold to the first civilization to discover it",
     "As of 4.10.17",
     "Grants [+500 Gold] to the first civilization to discover it",
     DeprecatedUniqueAnnotation::Level::Error, "Terrain", "", nullptr},
    {DeprecatedUniqueType::GoldWhenDiscoveringNaturalWonder, "GoldWhenDiscoveringNaturalWonder",
     "100 Gold for discovering a Natural Wonder (bonus enhanced to 500 Gold if first to discover it)",
     "as of 4.10.17",
     "[+100 Gold] for discovering a Natural Wonder (bonus enhanced to [+500 Gold] if first to discover it)",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::RequiresBuildingInAllCities, "RequiresBuildingInAllCities",
     "Requires a [buildingFilter] in all cities",
     "as of 4.10.17",
     "Only available <if [buildingFilter] is constructed in all [non-[Puppeted]] cities>",
     DeprecatedUniqueAnnotation::Level::Error, "Building", "", nullptr},
    {DeprecatedUniqueType::RequiresBuildingInSomeCities, "RequiresBuildingInSomeCities",
     "Requires a [buildingFilter] in at least [positiveAmount] cities",
     "as of 4.10.17",
     "Only available <if [buildingFilter] is constructed in at least [positiveAmount] of [All] cities>",
     DeprecatedUniqueAnnotation::Level::Error, "Building", "", nullptr},
    {DeprecatedUniqueType::CanOnlyBeBuiltInCertainCities, "CanOnlyBeBuiltInCertainCities",
     "Can only be built [inCityFilter]",
     "as of 4.10.18",
     "Can only be built <in [cityFilter] cities>",
     DeprecatedUniqueAnnotation::Level::Error, "Building", "", nullptr},
    {DeprecatedUniqueType::TriggerUponResearchOld, "TriggerUponResearchOld",
     "upon discovering [tech]",
     "as of 4.10.15",
     "upon discovering [tech] technology",
     DeprecatedUniqueAnnotation::Level::Error, "TriggerCondition", "", nullptr},
    {DeprecatedUniqueType::StrengthBonusVsCityStates, "StrengthBonusVsCityStates",
     "+30% Strength when fighting City-State units and cities",
     "as of 4.10.3",
     "[+30]% Strength <vs [City-States]>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::ConditionalNeighborTilesAnd, "ConditionalNeighborTilesAnd",
     "with [amount] to [amount] neighboring [tileFilter] [tileFilter] tiles",
     "as of 4.10.3",
     "with [amount] to [amount] neighboring [{tileFilter} {tileFilter}] tiles",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::ConditionalInTilesAnd, "ConditionalInTilesAnd",
     "in [tileFilter] [tileFilter] tiles",
     "as of 4.10.3",
     "in [{tileFilter} {tileFilter}] tiles",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::HiddenAfterGreatProphet, "HiddenAfterGreatProphet",
     "Hidden after generating a Great Prophet",
     "as of 4.10.3",
     "Unavailable <after generating a Great Prophet>",
     DeprecatedUniqueAnnotation::Level::Error, "Ruins", "", nullptr},
    {DeprecatedUniqueType::TileImprovementTime, "TileImprovementTime",
     "[relativeAmount]% tile improvement construction time",
     "as of 4.9.0",
     "[relativeAmount]% construction time for [All] improvements",
     DeprecatedUniqueAnnotation::Level::Error, "Global,Unit", "", nullptr},
    {DeprecatedUniqueType::CanActionSeveralTimes, "CanActionSeveralTimes",
     "Can [action] [amount] times",
     "as of 4.8.9",
     "Can Spread Religion <[amount] times> <after which this unit is consumed>\" OR \"Can remove other religions from cities <in [Friendly] tiles> <once> <after which this unit is consumed>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::UnitStartingActions, "UnitStartingActions",
     "[baseUnitFilter] units built [inCityFilter] can [action] [amount] extra times",
     "as of 4.8.9",
     "All newly-trained [baseUnitFilter] units [inCityFilter] receive the [Devout] promotion",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::ReceiveFreeUnitWhenDiscoveringTech, "ReceiveFreeUnitWhenDiscoveringTech",
     "Receive free [unit] when you discover [tech]",
     "as of 4.8.5",
     "Free [unit] appears <upon discovering [tech]>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::UnhappinessFromCitiesDoubled, "UnhappinessFromCitiesDoubled",
     "Unhappiness from number of Cities doubled",
     "as of 4.7.3",
     "[+100]% unhappiness from the number of cities",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::NormalVisionWhenEmbarked, "NormalVisionWhenEmbarked",
     "Normal vision when embarked",
     "as of 4.6.4",
     "[+1] Sight <for [Embarked] units>\" OR \"[+1] Sight <when [Embarked]>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit,Global", "", nullptr},
    {DeprecatedUniqueType::StartGoldenAge, "StartGoldenAge",
     "Can start an [amount]-turn golden age",
     "as of 4.5.3",
     "Empire enters a [amount]-turn Golden Age <by consuming this unit>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::ConstructImprovementConsumingUnit, "ConstructImprovementConsumingUnit",
     "Can construct [improvementName]",
     "as of 4.5.2",
     "Can instantly construct a [improvementName] improvement <by consuming this unit>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::OldImprovementMaintenance, "OldImprovementMaintenance",
     "Costs [amount] gold per turn when in your territory",
     "as of 4.3.9",
     "Costs [amount] [stats] per turn when in your territory",
     DeprecatedUniqueAnnotation::Level::Error, "Improvement", "", nullptr},
    {DeprecatedUniqueType::HappinessPer2Policies, "HappinessPer2Policies",
     "Provides 1 happiness per 2 additional social policies adopted",
     "as of 4.3.4",
     "[+1 Happiness] per [2] social policies adopted",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DoubleHappinessFromNaturalWonders, "DoubleHappinessFromNaturalWonders",
     "Double Happiness from Natural Wonders",
     "as of 4.3.6",
     "[+1 Happiness] for every known Natural Wonder",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::AvailableAfterCertainTurns, "AvailableAfterCertainTurns",
     "Only available after [amount] turns",
     "as of 4.2.18",
     "Only available <after [amount] turns>",
     DeprecatedUniqueAnnotation::Level::Error, "Ruins", "", nullptr},
    {DeprecatedUniqueType::HiddenBeforePantheon, "HiddenBeforePantheon",
     "Hidden before founding a Pantheon",
     "as of 4.2.18",
     "Only available <before founding a Pantheon>",
     DeprecatedUniqueAnnotation::Level::Error, "Ruins", "", nullptr},
    {DeprecatedUniqueType::HiddenAfterPantheon, "HiddenAfterPantheon",
     "Hidden after founding a Pantheon",
     "as of 4.2.18",
     "Only available <before founding a Pantheon>",
     DeprecatedUniqueAnnotation::Level::Error, "Ruins", "", nullptr},
    {DeprecatedUniqueType::CityStateStatsPerTurn, "CityStateStatsPerTurn",
     "Provides [stats] per turn",
     "as of 4.3.4",
     "[stats]",
     DeprecatedUniqueAnnotation::Level::Error, "CityState", "", nullptr},
    {DeprecatedUniqueType::CityStateStatsPerCity, "CityStateStatsPerCity",
     "Provides [stats] [inCityFilter] per turn",
     "as of 4.3.4",
     "[stats] [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "CityState", "", nullptr},
    {DeprecatedUniqueType::CityStateHappiness, "CityStateHappiness",
     "Provides [amount] Happiness",
     "as of 4.3.4",
     "[+amount Happiness]",
     DeprecatedUniqueAnnotation::Level::Error, "CityState", "", nullptr},
    {DeprecatedUniqueType::EnemyLandUnitsSpendExtraMovementDepreciated, "EnemyLandUnitsSpendExtraMovementDepreciated",
     "Enemy land units must spend 1 extra movement point when inside your territory (obsolete upon Dynamite)",
     "as of 4.2.4",
     "Enemy [Land] units must spend [1] extra movement points when inside your territory <before discovering [Dynamite]>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::CanConstructIfNoOtherActions, "CanConstructIfNoOtherActions",
     "Can construct [improvementName] if it hasn't used other actions yet",
     "as of 4.1.7",
     "Can construct [improvementName] <if it hasn't used other actions yet>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::ProductionToScienceConversionBonus, "ProductionToScienceConversionBonus",
     "Production to science conversion in cities increased by 33%",
     "as of 4.1.14",
     "Production to [Science] conversion in cities changed by [33]%",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DoubleStatsFromNaturalWonders, "DoubleStatsFromNaturalWonders",
     "Tile yields from Natural Wonders doubled",
     "as of 4.1.19",
     "[+100]% Yield from every [Natural Wonder]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::EnablesGoldProduction, "EnablesGoldProduction",
     "Enables conversion of city production to gold",
     "as of 4.1.14",
     "Enables conversion of city production to [Gold]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::EnablesScienceProduction, "EnablesScienceProduction",
     "Enables conversion of city production to science",
     "as of 4.1.14",
     "Enables conversion of city production to [Science]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::UnitsFightFullStrengthWhenDamaged, "UnitsFightFullStrengthWhenDamaged",
     "Units fight as though they were at full strength even when damaged",
     "as of 4.0.3",
     "Damage is ignored when determining unit Strength <for [All] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StrengthWithinTilesOfTile, "StrengthWithinTilesOfTile",
     "+[amount]% Strength if within [amount2] tiles of a [tileFilter]",
     "as of 4.0.3",
     "[+amount]% Strength <within [amount2] tiles of a [tileFilter]>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StatsWithResource, "StatsWithResource",
     "[stats] with [resource]",
     "as of 3.19.7",
     "[stats] <with [resource]>",
     DeprecatedUniqueAnnotation::Level::Error, "Building", "", nullptr},
    {DeprecatedUniqueType::CanOnlyBeBuiltInAnnexedCities, "CanOnlyBeBuiltInAnnexedCities",
     "Can only be built in annexed cities",
     "as of 3.19.16",
     "Can only be built <in [Annexed] cities>",
     DeprecatedUniqueAnnotation::Level::Error, "Building", "", nullptr},
    {DeprecatedUniqueType::DefenceBonusWhenEmbarkedCivwide, "DefenceBonusWhenEmbarkedCivwide",
     "Embarked units can defend themselves",
     "as of 4.0.3",
     "Defense bonus when embarked <for [All] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DisembarkCostDeprecated, "DisembarkCostDeprecated",
     "Units pay only 1 movement point to disembark",
     "as of 4.0.3",
     "[1] Movement point cost to disembark <for [All] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::ChanceToRecruitBarbarianFromEncampment, "ChanceToRecruitBarbarianFromEncampment",
     "67% chance to earn 25 Gold and recruit a Barbarian unit from a conquered encampment",
     "as of 4.0.3",
     "When conquering an encampment, earn [25] Gold and recruit a Barbarian unit <with [67]% chance>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::ChanceToRecruitNavalBarbarian, "ChanceToRecruitNavalBarbarian",
     "50% chance of capturing defeated Barbarian naval units and earning 25 Gold",
     "as of 4.0.3",
     "When defeating a [{Barbarian} {Water}] unit, earn [25] Gold and recruit it <with [50]% chance>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::AttackFromSea, "AttackFromSea",
     "Eliminates combat penalty for attacking from the sea",
     "as of 3.19.8",
     "Eliminates combat penalty for attacking across a coast",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::SixTilesAlwaysVisible, "SixTilesAlwaysVisible",
     "6 tiles in every direction always visible",
     "as of 3.19.19",
     "[+4] Sight\", \"Can see over obstacles",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::ResistsNukes, "ResistsNukes",
     "Resistant to nukes",
     "as of 3.19.19",
     "[25]% Chance to be destroyed by nukes",
     DeprecatedUniqueAnnotation::Level::Error, "Terrain", "", nullptr},
    {DeprecatedUniqueType::DestroyableByNukes, "DestroyableByNukes",
     "Can be destroyed by nukes",
     "as of 3.19.19",
     "[50]% Chance to be destroyed by nukes",
     DeprecatedUniqueAnnotation::Level::Error, "Terrain", "", nullptr},
    {DeprecatedUniqueType::ConditionalSpecialistCount, "ConditionalSpecialistCount",
     "if this city has at least [amount] specialists",
     "as of 3.19.19",
     "in cities with at least [amount] [Specialists]",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::ConditionalFollowerCount, "ConditionalFollowerCount",
     "in cities where this religion has at least [amount] followers",
     "as of 3.19.19",
     "in cities with at least [amount] [Followers of the Majority Religion]",
     DeprecatedUniqueAnnotation::Level::Error, "Conditional", "", nullptr},
    {DeprecatedUniqueType::TimedAttackStrength, "TimedAttackStrength",
     "+[amount]% attack strength to all [mapUnitFilter] units for [amount2] turns",
     "as of 3.19.8",
     "[+amount]% Strength <when attacking> <for [mapUnitFilter] units> <for [amount2] turns>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::EmbarkedUnitsMayEnterOcean, "EmbarkedUnitsMayEnterOcean",
     "Enables embarked units to enter ocean tiles",
     "as of 3.19.13",
     "Enables [Embarked] units to enter ocean tiles <starting from the [Ancient era]>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::EmbarkAndEnterOcean, "EmbarkAndEnterOcean",
     "Can embark and move over Coasts and Oceans immediately",
     "as of 3.19.9",
     "Enables embarkation for land units <starting from the [Ancient era]>\", \"Enables [All] units to enter ocean tiles <starting from the [Ancient era]>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::UnhappinessFromPopulationPercentageChange, "UnhappinessFromPopulationPercentageChange",
     "[relativeAmount]% unhappiness from population [inCityFilter]",
     "as of 3.19.19",
     "[relativeAmount]% Unhappiness from [Population] [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::UnhappinessFromSpecialistsPercentageChange, "UnhappinessFromSpecialistsPercentageChange",
     "[relativeAmount]% unhappiness from specialists [inCityFilter]",
     "as of 3.19.19",
     "[relativeAmount]% Unhappiness from [Specialists] [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::GreatPersonPointPercentageDeprecated, "GreatPersonPointPercentageDeprecated",
     "[relativeAmount]% great person generation [inCityFilter]",
     "as of 3.19.19",
     "[relativeAmount]% Great Person generation [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::GoldBonusFromTradeRoutesDeprecated, "GoldBonusFromTradeRoutesDeprecated",
     "Gold from all trade routes +25%",
     "as of 3.19.19",
     "[+25]% [Gold] from Trade Routes",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StatsFromXPopulation, "StatsFromXPopulation",
     "[stats] in cities with [amount] or more population",
     "as of 3.19.19",
     "[stats] <in cities with at least [amount] [Population]>",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::IncompatibleWith, "IncompatibleWith",
     "Incompatible with [policy/tech/promotion]",
     "as of 3.19.8",
     "Only available <before adopting [policy/tech/promotion]>\" OR \"Only available <before discovering [policy/tech/promotion]>\" OR \"Only available <for units without [policy/tech/promotion]>",
     DeprecatedUniqueAnnotation::Level::Error, "Policy,Tech,Promotion", "", nullptr},
    {DeprecatedUniqueType::NotDisplayedWithout, "NotDisplayedWithout",
     "Not displayed as an available construction without [buildingName/tech/resource/policy]",
     "as of 3.19.8",
     "Only available <after adopting [buildingName/tech/resource/policy]>\" OR \"Only available <with [buildingName/tech/resource/policy]>\" OR \"Only available <if [buildingName/tech/resource/policy] is constructed>\" OR \"Only available <after discovering [buildingName/tech/resource/policy]>",
     DeprecatedUniqueAnnotation::Level::Error, "Building,Unit", "", nullptr},
    {DeprecatedUniqueType::UnlockedWith, "UnlockedWith",
     "Unlocked with [buildingName/tech/era/policy]",
     "as of 3.19.12",
     "Only available <after adopting [buildingName/tech/era/policy]>\" OR \"Only available <if [buildingName/tech/era/policy] is constructed>\" OR \"Only available <starting from the [buildingName/tech/era/policy]>\" OR \"Only available <after discovering [buildingName/tech/era/policy]>",
     DeprecatedUniqueAnnotation::Level::Error, "Building,Unit", "", nullptr},
    {DeprecatedUniqueType::Requires, "Requires",
     "Requires [buildingName/tech/era/policy]",
     "as of 3.19.12",
     "Only available <after adopting [buildingName/tech/era/policy]>\" OR \"Only available <if [buildingName/tech/era/policy] is constructed>\" OR \"Only available <starting from the [buildingName/tech/era/policy]>\" OR \"Only available <after discovering [buildingName/tech/era/policy]>",
     DeprecatedUniqueAnnotation::Level::Error, "Building,Unit", "", nullptr},
    {DeprecatedUniqueType::CannotBeBuiltWith, "CannotBeBuiltWith",
     "Cannot be built with [buildingName]",
     "as of 3.19.9",
     "Only available <in cities without a [buildingName]>",
     DeprecatedUniqueAnnotation::Level::Error, "Building", "", nullptr},
    {DeprecatedUniqueType::RequiresAnotherBuilding, "RequiresAnotherBuilding",
     "Requires a [buildingName] in this city",
     "as of 3.19.9",
     "Only available <in cities with a [buildingName]>",
     DeprecatedUniqueAnnotation::Level::Error, "Building", "", nullptr},
    {DeprecatedUniqueType::BonusForUnitsInRadius, "BonusForUnitsInRadius",
     "Bonus for units in 2 tile radius 15%",
     "as of 4.1.0",
     "[+15]% Strength bonus for [Military] units within [2] tiles",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::Indestructible, "Indestructible",
     "Indestructible",
     "as of 4.0.15",
     "Irremovable",
     DeprecatedUniqueAnnotation::Level::Error, "Improvement", "", nullptr},
    {DeprecatedUniqueType::StatsFromWondersDeprecated, "StatsFromWondersDeprecated",
     "[stats] from every Wonder",
     "as of 3.19.1",
     "[stats] from every [Wonder]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::StatsForBuildingsWithFollowers, "StatsForBuildingsWithFollowers",
     "[stats] from every [buildingFilter] in cities where this religion has at least [amount] followers",
     "as of 3.19.3",
     "[stats] from every [buildingFilter] <in cities where this religion has at least [amount] followers>",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::PercentProductionBuildingsInCapitalDeprecated, "PercentProductionBuildingsInCapitalDeprecated",
     "+25% Production towards any buildings that already exist in the Capital",
     "as of 3.19.3",
     "[+25]% Production towards any buildings that already exist in the Capital",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::CarryOverFoodDeprecated, "CarryOverFoodDeprecated",
     "[amount]% of food is carried over after population increases",
     "as of 3.19.2",
     "[amount]% Food is carried over after population increases [in this city]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::CarryOverFoodAlsoDeprecated, "CarryOverFoodAlsoDeprecated",
     "[amount]% of food is carried over [inCityFilter] after population increases",
     "as of 3.19.2",
     "[amount]% Food is carried over after population increases [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::BorderGrowthPercentageWithoutPercentageSign, "BorderGrowthPercentageWithoutPercentageSign",
     "[amount] Culture cost of natural border growth [inCityFilter]",
     "as of 3.19.2",
     "[amount]% Culture cost of natural border growth [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::DecreasedAcquiringTilesCost, "DecreasedAcquiringTilesCost",
     "-[amount]% Culture cost of acquiring tiles [inCityFilter]",
     "as of 3.19.1",
     "[-amount]% Culture cost of natural border growth [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::CostOfNaturalBorderGrowth, "CostOfNaturalBorderGrowth",
     "[amount]% cost of natural border growth",
     "as of 3.19.1",
     "[amount]% Culture cost of natural border growth [in all cities]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::TileCostPercentageDiscount, "TileCostPercentageDiscount",
     "-[amount]% Gold cost of acquiring tiles [inCityFilter]",
     "as of 3.19.1",
     "[-amount]% Gold cost of acquiring tiles [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::BuyUnitsDiscountDeprecated, "BuyUnitsDiscountDeprecated",
     "[stat] cost of purchasing [baseUnitFilter] units in cities [amount]%",
     "as of 3.19.3",
     "[stat] cost of purchasing [baseUnitFilter] units [amount]%",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::StrengthForGarrisonedCitiesAttacking, "StrengthForGarrisonedCitiesAttacking",
     "+[amount]% attacking strength for cities with garrisoned units",
     "as of 3.19.1",
     "[+amount]% Strength for cities <with a garrison> <when attacking>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::PopulationLossFromNukesDeprecated, "PopulationLossFromNukesDeprecated",
     "Population loss from nuclear attacks -[amount]%",
     "as of 3.19.2",
     "Population loss from nuclear attacks [-amount]% [in this city]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::NaturalReligionSpreadStrengthWith, "NaturalReligionSpreadStrengthWith",
     "[amount]% Natural religion spread [inCityFilter] with [tech/policy]",
     "as of 3.19.3",
     "[amount]% Natural religion spread [inCityFilter] <after discovering [tech/policy]>\" OR \"[amount]% Natural religion spread [inCityFilter] <after adopting [tech/policy]>",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::HealInTiles, "HealInTiles",
     "[amount] HP when healing in [tileFilter] tiles",
     "as of 3.19.4",
     "[amount] HP when healing <in [tileFilter] tiles>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit,Global", "", nullptr},
    {DeprecatedUniqueType::NoMovementToPillageMelee, "NoMovementToPillageMelee",
     "Melee units pay no movement cost to pillage",
     "as of 3.18.17",
     "No movement cost to pillage <for [Melee] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit,Global", "", nullptr},
    {DeprecatedUniqueType::HealAdjacentUnitsDeprecated, "HealAdjacentUnitsDeprecated",
     "Heal adjacent units for an additional 15 HP per turn",
     "as of 3.19.3",
     "All adjacent units heal [+15] HP when healing",
     DeprecatedUniqueAnnotation::Level::Error, "Unit,Global", "", nullptr},
    {DeprecatedUniqueType::DamagesAdjacentEnemyUnitsOld, "DamagesAdjacentEnemyUnitsOld",
     "Deal [amount] damage to adjacent enemy units",
     "as of 3.18.17",
     "Adjacent enemy units ending their turn take [amount] damage",
     DeprecatedUniqueAnnotation::Level::Error, "Improvement", "", nullptr},
    {DeprecatedUniqueType::GoldenAgeLengthIncreased, "GoldenAgeLengthIncreased",
     "Golden Age length increased by [amount]%",
     "as of 3.18.17",
     "[+amount]% Golden Age length",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StrengthForCitiesDefending, "StrengthForCitiesDefending",
     "+[amount]% Defensive Strength for cities",
     "as of 3.18.17",
     "[+amount]% Strength for cities <when defending>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StrengthForCitiesAttacking, "StrengthForCitiesAttacking",
     "[amount]% Attacking Strength for cities",
     "as of 3.18.17",
     "[+amount]% Strength for cities <when attacking>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StrengthFromAdjacentUnits, "StrengthFromAdjacentUnits",
     "[amount]% Strength for [mapUnitFilter] units which have another [mapUnitFilter] unit in an adjacent tile",
     "as of 3.18.17",
     "[amount]% Strength <for [mapUnitFilter] units> <when adjacent to a [mapUnitFilter] unit>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit,Global", "", nullptr},
    {DeprecatedUniqueType::ReducedUpgradingGoldCost, "ReducedUpgradingGoldCost",
     "Gold cost of upgrading [baseUnitFilter] units reduced by [amount]%",
     "as of 3.18.17",
     "[-amount]% Gold cost of upgrading <for [baseUnitFilter] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit,Global", "", nullptr},
    {DeprecatedUniqueType::DoubleGoldFromTradeMissions, "DoubleGoldFromTradeMissions",
     "Double gold from Great Merchant trade missions",
     "as of 3.18.17",
     "[+100]% Gold from Great Merchant trade missions",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DefensiveBuilding25, "DefensiveBuilding25",
     "Defensive buildings in all cities are 25% more effective",
     "as of 3.18.17",
     "[+25]% City Strength from defensive buildings",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DecreasedRoadMaintenanceDeprecated, "DecreasedRoadMaintenanceDeprecated",
     "Maintenance on roads & railroads reduced by [amount]%",
     "as of 3.18.17",
     "[-amount]% maintenance on road & railroads",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DecreasedBuildingMaintenanceDeprecated, "DecreasedBuildingMaintenanceDeprecated",
     "-[amount]% maintenance cost for buildings [inCityFilter]",
     "as of 3.18.17",
     "[-amount]% maintenance cost for buildings [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::BonusHappinessFromLuxuryDeprecated, "BonusHappinessFromLuxuryDeprecated",
     "+[amount] happiness from each type of luxury resource",
     "as of 3.18.17",
     "[+amount] Happiness from each type of luxury resource",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::LessPolicyCostDeprecated, "LessPolicyCostDeprecated",
     "Culture cost of adopting new Policies reduced by [amount]%",
     "as of 3.18.17",
     "[-amount]% Culture cost of adopting new Policies",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::LessPolicyCostDeprecated2, "LessPolicyCostDeprecated2",
     "[amount]% Culture cost of adopting new policies",
     "as of 3.19.1",
     "[amount]% Culture cost of adopting new Policies",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::CityStateResourcesDeprecated, "CityStateResourcesDeprecated",
     "Quantity of Resources gifted by City-States increased by [amount]%",
     "as of 3.18.17",
     "[+amount]% resources gifted by City-States",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::CityStateInfluenceDegradationDeprecated, "CityStateInfluenceDegradationDeprecated",
     "City-State Influence degrades [amount]% slower",
     "as of 3.18.17",
     "[-amount]% City-State Influence degradation",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::CityStateLuxuryHappinessDeprecated, "CityStateLuxuryHappinessDeprecated",
     "Happiness from Luxury Resources gifted by City-States increased by [amount]%",
     "as of 3.18.17",
     "[+amount]% Happiness from luxury resources gifted by City-States",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StatPercentSignedFromObject, "StatPercentSignedFromObject",
     "+[amount]% [stat] from every [tileFilter/specialist/buildingName]",
     "as of 3.18.17",
     "[+amount]% [stat] from every [tileFilter/specialist/buildingName]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::AllStatsSignedPercentFromObject, "AllStatsSignedPercentFromObject",
     "+[amount]% yield from every [tileFilter]",
     "as of 3.18.17",
     "[+amount]% Yield from every [tileFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::StatsFromCitiesBefore, "StatsFromCitiesBefore",
     "[stats] per turn from cities before [tech/policy]",
     "as of 3.18.14",
     "[stats] [in all cities] <before discovering [tech]>\" OR \"[stats] [in all cities] <before adopting [policy]>",
     DeprecatedUniqueAnnotation::Level::Error, "Global,FollowerBelief", "", nullptr},
    {DeprecatedUniqueType::ExcessHappinessToCultureDeprecated, "ExcessHappinessToCultureDeprecated",
     "50% of excess happiness added to culture towards policies",
     "as of 3.18.2",
     "[50]% of excess happiness converted to [Culture]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::NotDisplayedUnlessOtherBuildingBuilt, "NotDisplayedUnlessOtherBuildingBuilt",
     "Not displayed as an available construction unless [buildingName] is built",
     "as of 3.16.11",
     "Not displayed as an available construction without [buildingName]",
     DeprecatedUniqueAnnotation::Level::Error, "Building", "", nullptr},
    {DeprecatedUniqueType::FoodConsumptionBySpecialistsDeprecated, "FoodConsumptionBySpecialistsDeprecated",
     "-[amount]% food consumption by specialists [inCityFilter]",
     "as of 3.18.2",
     "[-amount]% Food consumption by specialists [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::CannotEnterOceanUntilAstronomy, "CannotEnterOceanUntilAstronomy",
     "Cannot enter ocean tiles until Astronomy",
     "as of 3.18.6",
     "Cannot enter ocean tiles <before discovering [Astronomy]>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::RequiresTechToBuildOnTile, "RequiresTechToBuildOnTile",
     "Cannot be built on [tileFilter] tiles until [tech] is discovered",
     "as of 3.18.5",
     "Cannot be built on [tileFilter] tiles <before discovering [tech]>",
     DeprecatedUniqueAnnotation::Level::Error, "Improvement", "", nullptr},
    {DeprecatedUniqueType::BuyUnitsIncreasingCostEra, "BuyUnitsIncreasingCostEra",
     "May buy [baseUnitFilter] units for [amount] [stat] [inCityFilter] starting from the [era] at an increasing price ([amount])",
     "as of 3.17.9 - removed 3.19.3",
     "May buy [baseUnitFilter] units for [amount] [stat] [inCityFilter] at an increasing price ([amount]) <starting from the [era]>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StatsOnTileWithTech, "StatsOnTileWithTech",
     "[stats] on [tileFilter] tiles once [tech] is discovered",
     "as of 3.17.10 - removed 3.18.19",
     "[stats] from [tileFilter] tiles <after discovering [tech]>",
     DeprecatedUniqueAnnotation::Level::Error, "Improvement", "", nullptr},
    {DeprecatedUniqueType::StatsWithTech, "StatsWithTech",
     "[stats] once [tech] is discovered",
     "as of 3.17.10 - removed 3.18.19",
     "[stats] <after discovering [tech]>",
     DeprecatedUniqueAnnotation::Level::Error, "Improvement,Building", "", nullptr},
    {DeprecatedUniqueType::DamagesAdjacentEnemyUnitsForExactlyThirtyDamage, "DamagesAdjacentEnemyUnitsForExactlyThirtyDamage",
     "Deal 30 damage to adjacent enemy units",
     "as of 3.17.10 - removed 3.18.19",
     "Adjacent enemy units ending their turn take [30] damage",
     DeprecatedUniqueAnnotation::Level::Error, "Improvement", "", nullptr},
    {DeprecatedUniqueType::ProvidesFreeBuildings, "ProvidesFreeBuildings",
     "Provides a free [buildingName] [inCityFilter]",
     "as of 3.17.7 - removed 3.18.19",
     "Gain a free [buildingName] [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StatPercentBonusCitiesDeprecated, "StatPercentBonusCitiesDeprecated",
     "+[amount]% [stat] [inCityFilter]",
     "as of 3.17.10 - removed 3.18.18",
     "[+amount]% [stat] [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StatPercentBonusCitiesDeprecated2, "StatPercentBonusCitiesDeprecated2",
     "+[amount]% [stat] in all cities",
     "as of 3.17.10 - removed 3.18.18",
     "[+amount]% [stat] [in all cities]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StatPercentBonusCitiesDeprecatedWhileEmpireHappy, "StatPercentBonusCitiesDeprecatedWhileEmpireHappy",
     "[amount]% [stat] while the empire is happy",
     "as of 3.17.1 - removed 3.18.18",
     "[amount]% [stat] [in all cities] <while the empire is happy>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::FreeStatBuildingsDeprecated, "FreeStatBuildingsDeprecated",
     "Immediately creates the cheapest available cultural building in each of your first [amount] cities for free",
     "as of 3.16.15 - removed 3.18.4",
     "Provides the cheapest [stat] building in your first [amount] cities for free",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::FreeSpecificBuildingsDeprecated, "FreeSpecificBuildingsDeprecated",
     "Immediately creates a [buildingName] in each of your first [amount] cities for free",
     "as of 3.16.15 - removed 3.18.4",
     "Provides a [buildingName] in your first [amount] cities for free",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StrengthAttacking, "StrengthAttacking",
     "+[amount]% Strength when attacking",
     "as of 3.17.5 - removed 3.18.5",
     "[+amount]% Strength <when attacking>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::StrengthDefending, "StrengthDefending",
     "+[amount]% Strength when defending",
     "as of 3.17.5 - removed 3.18.5",
     "[+amount]% Strength <when defending>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::StrengthDefendingUnitFilter, "StrengthDefendingUnitFilter",
     "[amount]% Strength when defending vs [mapUnitFilter] units",
     "as of 3.17.5 - removed 3.18.5",
     "[amount]% Strength <when defending> <vs [mapUnitFilter] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::DamageForUnits, "DamageForUnits",
     "[mapUnitFilter] units deal +[amount]% damage",
     "as of 3.17.5 - removed 3.18.5",
     "[+amount]% Strength <for [mapUnitFilter] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StrengthGoldenAge, "StrengthGoldenAge",
     "+10% Strength for all units during Golden Age",
     "as of 3.17.5 - removed 3.18.5",
     "[+10]% Strength <for [All] units> <during a Golden Age>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StrengthDefenseTiles, "StrengthDefenseTiles",
     "+[amount]% defence in [tileFilter] tiles",
     "as of 3.17.5 - removed 3.18.5",
     "[amount]% Strength <when fighting in [tileFilter] tiles> <when defending>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::StrengthIn, "StrengthIn",
     "+[amount]% Strength in [tileFilter]",
     "as of 3.17.5 - removed 3.18.5",
     "[amount]% Strength <when fighting in [tileFilter] tiles>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::StrengthUnitsTiles, "StrengthUnitsTiles",
     "[amount]% Strength for [mapUnitFilter] units in [tileFilter]",
     "as of 3.17.5 - removed 3.18.5",
     "[amount]% Strength <for [mapUnitFilter] units> <when fighting in [tileFilter] tiles>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StrengthVsCities, "StrengthVsCities",
     "+15% Combat Strength for all units when attacking Cities",
     "as of 3.17.5 - removed 3.18.5",
     "[+15]% Strength <for [All] units> <vs cities> <when attacking>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::MovementUnits, "MovementUnits",
     "+[amount] Movement for all [mapUnitFilter] units",
     "as of 3.17.5 - removed 3.18.5",
     "[+amount] Movement <for [mapUnitFilter] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::MovementGoldenAge, "MovementGoldenAge",
     "+1 Movement for all units during Golden Age",
     "as of 3.17.5 - removed 3.18.5",
     "[+1] Movement <for [All] units> <during a Golden Age>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::SightUnits, "SightUnits",
     "[amount] Sight for all [mapUnitFilter] units",
     "as of 3.17.5 - removed 3.18.5",
     "[amount] Sight <for [mapUnitFilter] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::VisibilityRange, "VisibilityRange",
     "[amount] Visibility Range",
     "as of 3.17.5 - removed 3.18.5",
     "[amount] Sight",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::LimitedVisibility, "LimitedVisibility",
     "Limited Visibility",
     "as of 3.17.5 - removed 3.18.5",
     "[-1] Sight",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::SpreadReligionStrengthUnits, "SpreadReligionStrengthUnits",
     "[amount]% Spread Religion Strength for [mapUnitFilter] units",
     "as of 3.17.5 - removed 3.18.5",
     "[amount]% Spread Religion Strength <for [mapUnitFilter] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::PercentProductionUnitsDeprecated, "PercentProductionUnitsDeprecated",
     "+[amount]% Production when constructing [baseUnitFilter] units [inCityFilter]",
     "as of 3.17.10 - removed 3.18.5",
     "[+amount]% Production when constructing [baseUnitFilter] units [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::PercentProductionStatBuildings, "PercentProductionStatBuildings",
     "+[amount]% Production when constructing [stat] buildings",
     "as of 3.17.10 - removed 3.18.5",
     "[+amount]% Production when constructing [stat] buildings [in all cities]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::PercentProductionConstructions, "PercentProductionConstructions",
     "+[amount]% Production when constructing [constructionFilter]",
     "as of 3.17.10 - removed 3.18.5",
     "[+amount]% Production when constructing [constructionFilter] buildings [in all cities]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::PercentProductionBuildingName, "PercentProductionBuildingName",
     "+[amount]% Production when constructing a [buildingName]",
     "as of 3.17.10 - removed 3.18.5",
     "[amount]% Production when constructing [buildingName] buildings [in all cities]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::PercentProductionConstructionsCities, "PercentProductionConstructionsCities",
     "+[amount]% Production when constructing [constructionFilter] [inCityFilter]",
     "as of 3.17.10 - removed 3.18.5",
     "[amount]% Production when constructing [constructionFilter] buildings [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DoubleMovementCoast, "DoubleMovementCoast",
     "Double movement in coast",
     "as of 3.17.1 - removed 3.17.13",
     "Double movement in [Coast]",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::DoubleMovementForestJungle, "DoubleMovementForestJungle",
     "Double movement rate through Forest and Jungle",
     "as of 3.17.1 - removed 3.17.13",
     "Double movement in [terrainFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::DoubleMovementSnowTundraHill, "DoubleMovementSnowTundraHill",
     "Double movement in Snow, Tundra and Hills",
     "as of 3.17.1 - removed 3.17.13",
     "Double movement in [terrainFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::StrengthPlus, "StrengthPlus",
     "+[amount]% Strength",
     "as of 3.17.3 - removed 3.17.13",
     "[+amount]% Strength",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::StrengthMin, "StrengthMin",
     "-[amount]% Strength",
     "as of 3.17.3 - removed 3.17.13",
     "[-amount]% Strength",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::StrengthPlusVs, "StrengthPlusVs",
     "+[amount]% Strength vs [combatantFilter]",
     "as of 3.17.3 - removed 3.17.13",
     "[+amount]% Strength <vs [combatantFilter] units>\" OR \"[+amount]% Strength <vs cities>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::StrengthMinVs, "StrengthMinVs",
     "-[amount]% Strength vs [combatantFilter]",
     "as of 3.17.3 - removed 3.17.13",
     "[-amount]% Strength <vs [combatantFilter] units>\" OR \"[+amount]% Strength <vs cities>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::CombatBonus, "CombatBonus",
     "+[amount]% Combat Strength",
     "as of 3.17.3 - removed 3.17.13",
     "[+amount]% Strength",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::EmbarkedUnitMovement1, "EmbarkedUnitMovement1",
     "Increases embarked movement +1",
     "as of 3.16.11 - removed 3.17.11",
     "[+1] Movement <for [Embarked] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::EmbarkedUnitMovement2, "EmbarkedUnitMovement2",
     "+1 Movement for all embarked units",
     "as of 3.16.11 - removed 3.17.11",
     "[+1] Movement <for [Embarked] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::UnhappinessFromPopulationPercentageChangeOld1, "UnhappinessFromPopulationPercentageChangeOld1",
     "Unhappiness from population decreased by [amount]%",
     "as of 3.16.11 - removed 3.17.11",
     "[-amount]% unhappiness from population [in all cities]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::UnhappinessFromPopulationPercentageChangeOld2, "UnhappinessFromPopulationPercentageChangeOld2",
     "Unhappiness from population decreased by [amount]% [inCityFilter]",
     "as of 3.16.11 - removed 3.17.11",
     "[-amount]% unhappiness from population [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::GrowthPercentBonusPositive, "GrowthPercentBonusPositive",
     "+[amount]% growth [inCityFilter]",
     "as of 3.16.14 - removed 3.17.11",
     "[+amount]% growth [inCityFilter]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::GrowthPercentBonusWhenNotAtWar, "GrowthPercentBonusWhenNotAtWar",
     "+[amount]% growth [inCityFilter] when not at war",
     "as of 3.16.14 - removed 3.17.11",
     "[+amount]% growth [inCityFilter] <when not at war>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DecreasedUnitMaintenanceCostsByFilter, "DecreasedUnitMaintenanceCostsByFilter",
     "-[amount]% [mapUnitFilter] unit maintenance costs",
     "as of 3.16.16 - removed 3.17.11",
     "[-amount]% maintenance costs <for [mapUnitFilter] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::DecreasedUnitMaintenanceCostsGlobally, "DecreasedUnitMaintenanceCostsGlobally",
     "-[amount]% unit upkeep costs",
     "as of 3.16.16 - removed 3.17.11",
     "[amount]% maintenance costs <for [All] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StatsFromSpecialistDeprecated, "StatsFromSpecialistDeprecated",
     "[stats] from every specialist",
     "as of 3.16.16 - removed 3.17.11",
     "[stats] from every specialist [in all cities]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StatBonusForNumberOfSpecialists, "StatBonusForNumberOfSpecialists",
     "[stats] if this city has at least [amount] specialists",
     "as of 3.16.16 - removed 3.17.11",
     "[stats] <if this city has at least [amount] specialists>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::BonuxXPGain, "BonuxXPGain",
     "[amount]% Bonus XP gain",
     "as of 3.18.12",
     "[amount]% XP gained from combat",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::BonusXPGainForUnits, "BonusXPGainForUnits",
     "[mapUnitFilter] units gain [amount]% more Experience from combat",
     "as of 3.18.12",
     "[amount]% XP gained from combat <for [mapUnitFilter] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::UnitMaintenanceDiscountGlobal, "UnitMaintenanceDiscountGlobal",
     "[amount]% maintenance costs for [mapUnitFilter] units",
     "as of 3.18.14",
     "[amount]% maintenance costs <for [mapUnitFilter] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::Plus1SightForAutoupdates, "Plus1SightForAutoupdates",
     "+1 Visibility Range",
     "Extremely old - used for auto-updates only",
     "[+1] Sight",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::PlusSightForAutoupdates, "PlusSightForAutoupdates",
     "+[amount] Visibility Range",
     "Extremely old - used for auto-updates only",
     "[+amount] Sight",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::PlusSightForAutoupdates2, "PlusSightForAutoupdates2",
     "+[amount] Sight for all [mapUnitFilter] units",
     "Extremely old - used for auto-updates only",
     "[+amount] Sight <for [mapUnitFilter] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::Plus2SightForAutoupdates, "Plus2SightForAutoupdates",
     "+2 Visibility Range",
     "Extremely old - used for auto-updates only",
     "[+2] Sight",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::CanBuildImprovementsOnTiles, "CanBuildImprovementsOnTiles",
     "Can build improvements on tiles",
     "Extremely old - used for auto-updates only",
     "Can build [Land] improvements on tiles",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::BonusHappinessFromLuxuryDeprecated2, "BonusHappinessFromLuxuryDeprecated2",
     "+1 happiness from each type of luxury resource",
     "Extremely old - used for auto-updates only",
     "[+1] Happiness from each type of luxury resource",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::ScienceGainedResearchAgreementsDeprecated, "ScienceGainedResearchAgreementsDeprecated",
     "Science gained from research agreements +50%",
     "Extremely old - used for auto-updates only",
     "Science gained from research agreements [+50]%",
     DeprecatedUniqueAnnotation::Level::Error, "Unit", "", nullptr},
    {DeprecatedUniqueType::DecreasedUnitMaintenanceCostsGlobally2, "DecreasedUnitMaintenanceCostsGlobally2",
     "-33% unit upkeep costs",
     "Extremely old - used for auto-updates only",
     "[-33]% maintenance costs <for [All] units>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::FoodConsumptionBySpecialistsDeprecated2, "FoodConsumptionBySpecialistsDeprecated2",
     "-50% food consumption by specialists",
     "Extremely old - used for auto-updates only",
     "[-50]% Food consumption by specialists [in all cities]",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr},
    {DeprecatedUniqueType::StrengthForGarrisonedCitiesAttackingDeprecated, "StrengthForGarrisonedCitiesAttackingDeprecated",
     "+50% attacking strength for cities with garrisoned units",
     "Extremely old - used for auto-updates only",
     "[+50]% Strength for cities <with a garrison> <when attacking>",
     DeprecatedUniqueAnnotation::Level::Error, "Global", "", nullptr}
};

std::vector<std::string> splitNonEmptyCsv(const char* csv) {
    std::vector<std::string> out;
    if (csv == nullptr || *csv == '\0') {
        return out;
    }
    std::string_view sv(csv);
    std::size_t start = 0;
    while (start <= sv.size()) {
        const std::size_t comma = sv.find(',', start);
        const std::string_view part =
            (comma == std::string_view::npos) ? sv.substr(start) : sv.substr(start, comma - start);
        if (!part.empty()) {
            out.emplace_back(part);
        }
        if (comma == std::string_view::npos) {
            break;
        }
        start = comma + 1;
    }
    return out;
}

const std::array<DeprecatedUniqueMetadata, DEPRECATED_UNIQUE_TYPE_COUNT>& metadataTable() {
    static const std::array<DeprecatedUniqueMetadata, DEPRECATED_UNIQUE_TYPE_COUNT> kTable = [] {
        std::array<DeprecatedUniqueMetadata, DEPRECATED_UNIQUE_TYPE_COUNT> table{};
        for (std::size_t i = 0; i < DEPRECATED_UNIQUE_TYPE_COUNT; ++i) {
            const auto& raw = kRawEntries[i];
            DeprecatedUniqueMetadata meta;
            meta.type = raw.type;
            meta.name = raw.name;
            meta.text = raw.text;
            meta.placeholderText = translations::getPlaceholderText(meta.text);
            meta.targetNames = splitNonEmptyCsv(raw.targetsCsv);
            meta.flagNames = splitNonEmptyCsv(raw.flagsCsv);
            if (raw.docDescription != nullptr) {
                meta.docDescription = std::string(raw.docDescription);
            }
            meta.deprecation.message = raw.deprecationMessage;
            meta.deprecation.replaceWith.expression = raw.replacementExpression;
            meta.deprecation.level = raw.deprecationLevel;
            table[i] = std::move(meta);
        }
        return table;
    }();
    return kTable;
}

const std::unordered_map<std::string_view, DeprecatedUniqueType>& nameLookupMap() {
    static const std::unordered_map<std::string_view, DeprecatedUniqueType> kMap = [] {
        std::unordered_map<std::string_view, DeprecatedUniqueType> m;
        m.reserve(DEPRECATED_UNIQUE_TYPE_COUNT);
        const auto& table = metadataTable();
        for (const auto& meta : table) {
            m.emplace(meta.name, meta.type);
        }
        return m;
    }();
    return kMap;
}

std::size_t indexOf(DeprecatedUniqueType type) {
    const auto idx = static_cast<std::size_t>(type);
    if (idx >= DEPRECATED_UNIQUE_TYPE_COUNT) {
        throw std::out_of_range("Invalid DeprecatedUniqueType enumerator value: " +
                                std::to_string(static_cast<int>(type)));
    }
    return idx;
}

} // namespace

const std::array<DeprecatedUniqueType, DEPRECATED_UNIQUE_TYPE_COUNT>&
DeprecatedUniqueTypeUtil::entries() {
    static const std::array<DeprecatedUniqueType, DEPRECATED_UNIQUE_TYPE_COUNT> kEntries = [] {
        std::array<DeprecatedUniqueType, DEPRECATED_UNIQUE_TYPE_COUNT> arr{};
        for (std::size_t i = 0; i < DEPRECATED_UNIQUE_TYPE_COUNT; ++i) {
            arr[i] = kRawEntries[i].type;
        }
        return arr;
    }();
    return kEntries;
}

const std::array<DeprecatedUniqueType, DEPRECATED_UNIQUE_TYPE_COUNT>&
DeprecatedUniqueTypeUtil::values() {
    return entries();
}

const DeprecatedUniqueMetadata& DeprecatedUniqueTypeUtil::metadata(DeprecatedUniqueType type) {
    return metadataTable()[indexOf(type)];
}

const std::string& DeprecatedUniqueTypeUtil::name(DeprecatedUniqueType type) {
    return metadata(type).name;
}

const std::string& DeprecatedUniqueTypeUtil::text(DeprecatedUniqueType type) {
    return metadata(type).text;
}

const std::string& DeprecatedUniqueTypeUtil::placeholderText(DeprecatedUniqueType type) {
    return metadata(type).placeholderText;
}

const std::vector<std::string>& DeprecatedUniqueTypeUtil::targetNames(
    DeprecatedUniqueType type) {
    return metadata(type).targetNames;
}

const std::vector<std::string>& DeprecatedUniqueTypeUtil::flagNames(DeprecatedUniqueType type) {
    return metadata(type).flagNames;
}

bool DeprecatedUniqueTypeUtil::hasFlagName(DeprecatedUniqueType type, std::string_view flagName) {
    const auto& flags = metadata(type).flagNames;
    return std::any_of(flags.begin(), flags.end(),
                       [flagName](const std::string& f) { return f == flagName; });
}

bool DeprecatedUniqueTypeUtil::isHiddenToUsers(DeprecatedUniqueType type) {
    return hasFlagName(type, "HiddenToUsers");
}

const std::optional<std::string>& DeprecatedUniqueTypeUtil::docDescription(
    DeprecatedUniqueType type) {
    return metadata(type).docDescription;
}

std::optional<DeprecatedUniqueAnnotation> DeprecatedUniqueTypeUtil::getDeprecationAnnotation(
    DeprecatedUniqueType type) {
    return metadata(type).deprecation;
}

const DeprecatedUniqueAnnotation& DeprecatedUniqueTypeUtil::deprecationAnnotation(
    DeprecatedUniqueType type) {
    return metadata(type).deprecation;
}

const std::string& DeprecatedUniqueTypeUtil::replacementText(DeprecatedUniqueType type) {
    return metadata(type).deprecation.replaceWith.expression;
}

const gdx::OrderedMap<std::string, DeprecatedUniqueType>&
DeprecatedUniqueTypeUtil::uniqueTypeMap() {
    static const gdx::OrderedMap<std::string, DeprecatedUniqueType> kMap = [] {
        gdx::OrderedMap<std::string, DeprecatedUniqueType> map;
        for (const auto& meta : metadataTable()) {
            map.insertOrAssign(meta.placeholderText, meta.type);
        }
        return map;
    }();
    return kMap;
}

std::optional<DeprecatedUniqueType> DeprecatedUniqueTypeUtil::fromPlaceholderText(
    std::string_view placeholderTextStr) {
    const auto& map = uniqueTypeMap();
    const auto* found = map.getPtr(std::string(placeholderTextStr));
    if (found == nullptr) {
        return std::nullopt;
    }
    return *found;
}

std::optional<DeprecatedUniqueType> DeprecatedUniqueTypeUtil::safeValueOf(
    std::string_view enumName) {
    const auto& map = nameLookupMap();
    auto it = map.find(enumName);
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

DeprecatedUniqueType DeprecatedUniqueTypeUtil::valueOf(std::string_view enumName) {
    if (auto found = safeValueOf(enumName)) {
        return *found;
    }
    throw std::invalid_argument("Unknown DeprecatedUniqueType: " + std::string(enumName));
}

bool DeprecatedUniqueTypeUtil::isValid(std::string_view enumName) {
    return safeValueOf(enumName).has_value();
}

nlohmann::json DeprecatedUniqueTypeUtil::toJson(DeprecatedUniqueType type) {
    return nlohmann::json(name(type));
}

DeprecatedUniqueType DeprecatedUniqueTypeUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for DeprecatedUniqueType");
    }
    return valueOf(j.get_ref<const std::string&>());
}

const DeprecatedUniqueMetadata& deprecatedUniqueMetadata(DeprecatedUniqueType type) {
    return DeprecatedUniqueTypeUtil::metadata(type);
}

const std::string& deprecatedUniqueName(DeprecatedUniqueType type) {
    return DeprecatedUniqueTypeUtil::name(type);
}

const std::string& deprecatedUniqueText(DeprecatedUniqueType type) {
    return DeprecatedUniqueTypeUtil::text(type);
}

const std::string& deprecatedUniquePlaceholderText(DeprecatedUniqueType type) {
    return DeprecatedUniqueTypeUtil::placeholderText(type);
}

const std::string& deprecatedUniqueReplacementText(DeprecatedUniqueType type) {
    return DeprecatedUniqueTypeUtil::replacementText(type);
}

std::optional<DeprecatedUniqueAnnotation> deprecatedUniqueAnnotation(
    DeprecatedUniqueType type) {
    return DeprecatedUniqueTypeUtil::getDeprecationAnnotation(type);
}

const gdx::OrderedMap<std::string, DeprecatedUniqueType>& deprecatedUniqueTypeMap() {
    return DeprecatedUniqueTypeUtil::uniqueTypeMap();
}

std::optional<DeprecatedUniqueType> deprecatedUniqueFromPlaceholderText(
    std::string_view placeholderTextStr) {
    return DeprecatedUniqueTypeUtil::fromPlaceholderText(placeholderTextStr);
}

std::optional<DeprecatedUniqueType> deprecatedUniqueSafeValueOf(std::string_view enumName) {
    return DeprecatedUniqueTypeUtil::safeValueOf(enumName);
}

DeprecatedUniqueType deprecatedUniqueValueOf(std::string_view enumName) {
    return DeprecatedUniqueTypeUtil::valueOf(enumName);
}

std::string toString(DeprecatedUniqueType type) {
    return DeprecatedUniqueTypeUtil::name(type);
}

std::ostream& operator<<(std::ostream& os, DeprecatedUniqueType type) {
    return os << DeprecatedUniqueTypeUtil::name(type);
}

void to_json(nlohmann::json& j, DeprecatedUniqueType type) {
    j = DeprecatedUniqueTypeUtil::toJson(type);
}

void from_json(const nlohmann::json& j, DeprecatedUniqueType& type) {
    type = DeprecatedUniqueTypeUtil::fromJson(j);
}

} // namespace unciv::models::ruleset::unique
