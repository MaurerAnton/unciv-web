#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::models::ruleset::unique {

/**
 * Evaluates conditional modifiers attached to [Unique] instances against a [GameContext].
 *
 * Mirrors `com.unciv.models.ruleset.unique.Conditionals` 1:1 (every conditional branch,
 * helper, deterministic chance RNG, game-speed scaling, countable comparison, and mod filter).
 */
class Conditionals {
public:
    /**
     * Ordered religion progression stages mirroring
     * `com.unciv.logic.civilization.managers.ReligionState` declaration order so
     * `Conditionals` can evaluate ordinal comparisons (`<`, `>=`, `==`, `!=`) cleanly
     * without circularly depending on `ReligionManager.hpp`.
     */
    enum class ReligionStage : int {
        None = 0,
        Pantheon = 1,
        FoundingReligion = 2,
        Religion = 3,
        EnhancingReligion = 4,
        EnhancedReligion = 5
    };

    /**
     * Snapshot of `Speed` cost multipliers mirroring `Speed.modifier` and
     * `Speed.statCostModifiers` (where `Food` and `Happiness` remain `1.0f`).
     */
    struct SpeedModifiers {
        float modifier = 1.0f;
        float goldCostModifier = 1.0f;
        float productionCostModifier = 1.0f;
        float scienceCostModifier = 1.0f;
        float cultureCostModifier = 1.0f;
        float faithCostModifier = 1.0f;

        /** Mirrors `Speed.statCostModifiers[stat]!!`. */
        constexpr float statCostModifier(stats::Stat stat) const noexcept {
            switch (stat) {
                case stats::Stat::Production:
                    return productionCostModifier;
                case stats::Stat::Gold:
                    return goldCostModifier;
                case stats::Stat::Science:
                    return scienceCostModifier;
                case stats::Stat::Faith:
                    return faithCostModifier;
                case stats::Stat::Culture:
                    return cultureCostModifier;
                case stats::Stat::Food:
                case stats::Stat::Happiness:
                    return 1.0f;
            }
            return 1.0f;
        }
    };

    /**
     * Optional runtime callbacks decoupling `Conditionals` from higher-layer game logic
     * (`GameInfo`, `Ruleset`, `Civilization`, `City`, `Tile`, `MapUnit`, `ICombatant`,
     * `Religion`, `Region`, `InternationalProject`, `UncivGame`) to keep headers acyclic.
     *
     * Callbacks overlapping with `CountablesUtil::RuntimeHooks`, `GameContext::RuntimeHooks`,
     * `UniqueParameterTypeUtil::RuntimeHooks`, or `Unique::RuntimeHooks` automatically fall
     * back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        // Profiling, settings & mod filter
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;
        std::function<const metadata::GameSettings*()> getGameSettings;
        std::function<bool(std::string_view modName, std::string_view filter)> modNameFilter;

        // GameInfo & Ruleset queries
        std::function<int(const logic::GameInfo&)> getGameInfoTurns;
        std::function<const Ruleset*(const logic::GameInfo&)> getGameInfoRuleset;
        std::function<const metadata::GameParameters*(const logic::GameInfo&)>
            getGameInfoParameters;
        std::function<std::optional<SpeedModifiers>(const logic::GameInfo&)>
            getGameInfoSpeedModifiers;
        std::function<std::string(const logic::GameInfo&)> getGameInfoDifficultyName;
        std::function<bool(const logic::GameInfo&)> isGameInfoReligionEnabled;
        std::function<bool(const logic::GameInfo&)> isGameInfoEspionageEnabled;
        std::function<std::vector<const logic::civilization::Civilization*>(const logic::GameInfo&)>
            getGameInfoCivilizations;
        std::function<std::vector<const logic::city::City*>(const logic::GameInfo&)>
            getGameInfoCities;
        std::function<const InternationalProject*(const logic::GameInfo&,
                                                  std::string_view projectName)>
            getGameInfoInternationalProject;

        std::function<std::optional<int>(const Ruleset&, std::string_view eraName)>
            getRulesetEraNumber;
        std::function<bool(const Ruleset&, std::string_view resourceName)> hasRulesetTileResource;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getRulesetDifficultyKeys;
        std::function<bool(const Ruleset&, std::string_view techName)> hasRulesetTechnology;

        // Civilization queries
        std::function<bool(const logic::civilization::Civilization&,
                           std::string_view filter,
                           const GameContext& state)>
            civMatchesFilter;
        std::function<bool(const logic::civilization::Civilization&)> isCivAtWar;
        std::function<int(const logic::civilization::Civilization&)> getCivHappiness;
        std::function<bool(const logic::civilization::Civilization&)> isCivInGoldenAge;
        std::function<int(const logic::civilization::Civilization&)> getCivEraNumber;
        std::function<bool(const logic::civilization::Civilization&)> isCivMajor;
        std::function<bool(const logic::civilization::Civilization&)> isCivAlive;
        std::function<bool(const logic::civilization::Civilization&, std::string_view techName)>
            civIsTechResearched;
        std::function<std::vector<const tech::Technology*>(
            const logic::civilization::Civilization&)>
            getCivResearchedTechnologies;
        std::function<const tech::Technology*(const logic::civilization::Civilization&)>
            getCivCurrentTechnology;
        std::function<bool(const tech::Technology&, std::string_view filter)>
            technologyMatchesFilter;
        std::function<bool(const logic::civilization::Civilization&, std::string_view policyName)>
            civIsPolicyAdopted;
        std::function<const Religion*(const logic::civilization::Civilization&)> getCivReligion;
        std::function<ReligionStage(const logic::civilization::Civilization&)> getCivReligionStage;
        std::function<int(const logic::civilization::Civilization&)> getCivGreatProphetsEarned;
        std::function<std::vector<const logic::city::City*>(
            const logic::civilization::Civilization&)>
            getCivCities;
        std::function<int(const logic::civilization::Civilization&)> getCivCityCount;
        std::function<const logic::city::City*(const logic::civilization::Civilization&)>
            getCivCapital;

        // Religion queries
        std::function<bool(const Religion&, std::string_view beliefName)> religionHasBelief;
        std::function<bool(const Religion&,
                           std::string_view filter,
                           const GameContext& state,
                           const logic::civilization::Civilization* civ)>
            religionMatchesFilter;
        std::function<bool(const Religion&)> isReligionMajor;
        std::function<bool(const Religion&)> isReligionEnhanced;

        // City queries
        std::function<bool(const logic::city::City&, std::string_view buildingName)>
            cityContainsBuildingOrEquivalent;
        std::function<bool(const logic::city::City&,
                           std::string_view filter,
                           const logic::civilization::Civilization* viewingCiv)>
            cityMatchesFilter;
        std::function<bool(const logic::city::City&)> isCityConnectedToCapital;
        std::function<const Religion*(const logic::city::City&)> getCityMajorityReligion;
        std::function<bool(const logic::city::City&)> isCityWeLoveTheKingDayActive;
        std::function<int(const logic::city::City&, std::string_view populationFilter)>
            getCityPopulationFilterAmount;
        std::function<const logic::map::tile::Tile*(const logic::city::City&)> getCityCenterTile;

        // Combatant & CombatAction queries
        std::function<bool(const logic::battle::ICombatant&,
                           std::string_view filter,
                           bool multiFilter)>
            combatantMatchesFilter;
        std::function<int(const logic::battle::ICombatant&)> getCombatantHealth;
        std::function<const logic::civilization::Civilization*(const logic::battle::ICombatant&)>
            getCombatantCivInfo;
        std::function<std::string(logic::battle::CombatAction)> getCombatActionName;

        // Unit queries
        std::function<bool(const logic::map::mapunit::MapUnit&, std::string_view filter)>
            unitMatchesFilter;
        std::function<bool(const logic::map::mapunit::MapUnit&, std::string_view promotionName)>
            unitHasPromotion;
        std::function<bool(const logic::map::mapunit::MapUnit&, std::string_view statusName)>
            unitHasStatus;
        std::function<int(const logic::map::mapunit::MapUnit&)> getUnitHealth;
        std::function<float(const logic::map::mapunit::MapUnit&)> getUnitCurrentMovement;
        std::function<bool(const logic::map::mapunit::MapUnit&)> unitAbilityToTimesUsedIsEmpty;
        std::function<bool(const logic::map::mapunit::MapUnit&)> isUnitTransported;
        std::function<bool(const logic::map::mapunit::MapUnit&)> unitCanGarrison;
        std::function<const logic::map::tile::Tile*(const logic::map::mapunit::MapUnit&)>
            getUnitTile;
        std::function<const logic::civilization::Civilization*(const logic::map::mapunit::MapUnit&)>
            getUnitCiv;

        // Tile & Region queries
        std::function<std::vector<const logic::map::mapunit::MapUnit*>(
            const logic::map::tile::Tile&)>
            getTileUnits;
        std::function<const logic::map::mapunit::MapUnit*(const logic::map::tile::Tile&)>
            getTileMilitaryUnit;
        std::function<bool(const logic::map::tile::Tile&,
                           std::string_view filter,
                           const logic::civilization::Civilization* observingCiv)>
            tileMatchesFilter;
        std::function<bool(const logic::map::tile::Tile&,
                           std::string_view terrainFilter,
                           const logic::civilization::Civilization* observingCiv)>
            tileIsAdjacentTo;
        std::function<std::vector<const logic::map::tile::Tile*>(
            const logic::map::tile::Tile&, int distance)>
            getTilesInDistance;
        std::function<std::vector<const logic::map::tile::Tile*>(const logic::map::tile::Tile&)>
            getTileNeighbors;
        std::function<int(const logic::map::tile::Tile&)> getTileContinent;
        std::function<int(const logic::map::mapgenerator::mapregions::Region&)>
            getRegionContinentId;
        std::function<std::string(const logic::map::mapgenerator::mapregions::Region&)>
            getRegionType;

        // InternationalProject queries
        std::function<bool(const InternationalProject&,
                           const logic::civilization::Civilization&)>
            isProjectGreatestContributor;
        std::function<bool(const InternationalProject&,
                           const logic::civilization::Civilization&,
                           int percentage)>
            projectHasContributionAbove;
    };

    /**
     * Evaluates whether [conditional] applies to [unique] in [state].
     * Mirrors `Conditionals.conditionalApplies(unique: Unique?, conditional: Unique, state: GameContext)`.
     */
    static bool conditionalApplies(const Unique* unique,
                                   const Unique& conditional,
                                   const GameContext& state);

    /** Reference convenience overload for non-null parent [unique]. */
    static bool conditionalApplies(const Unique& unique,
                                   const Unique& conditional,
                                   const GameContext& state);

    /** Convenience overload when evaluating a standalone [conditional] with `unique == nullptr`. */
    static bool conditionalApplies(const Unique& conditional, const GameContext& state);

    /**
     * Mirrors `ModCompatibility.modNameFilter(modName: String, filter: String)`.
     * Matches exact equality or `*substring*` case-insensitive containment (`filter.size() >= 3`).
     */
    static bool modNameFilter(std::string_view modName, std::string_view filter);

    /**
     * Registers `Conditionals::conditionalApplies` (and `CountablesUtil::getCountableAmount`)
     * into `Unique::RuntimeHooks` while preserving any other registered hooks.
     */
    static void registerUniqueRuntimeHooks();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Mirrors `private fun getStateBasedRandom(state: GameContext, unique: Unique?): Float`. */
    static float getStateBasedRandom(const GameContext& state, const Unique* unique);
};

} // namespace unciv::models::ruleset::unique
