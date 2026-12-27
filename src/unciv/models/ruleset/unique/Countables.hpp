#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unique/expressions/Tokenizer.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unique {

/**
 * Contains all knowledge about how to check and evaluate countable Unique parameters
 * ([UniqueParameterType::Countable]).
 *
 * Mirrors `com.unciv.models.ruleset.unique.Countables` 1:1 (all 30 entries in exact
 * upstream declaration order).
 *
 * Underlying type intentionally remains default `int` for forward-declaration compatibility.
 */
enum class Countables {
    Integer,
    Turns,
    Year,
    Cities,
    Units,
    Stats,
    StatOrResourcePerTurn,
    PolicyBranches,
    FilteredCities,
    FilteredUnits,
    Carried,
    FilteredBuildings,
    FilteredBuildingsByCivs,
    FilteredPopulation,
    FilteredCitiesByCivs,
    FilteredPolicies,
    FilteredPoliciesByCivs,
    FilteredTechnologies,
    KnownCivs,
    RemainingCivs,
    WorkedTilesCity,
    WorkedTiles,
    OwnedTiles,
    TileFilterTiles,
    TileResources,
    TileResourcesByCivs,
    CityStates,
    EraNumber,
    GameSpeedModifier,
    Expression
};

inline constexpr std::size_t COUNTABLES_COUNT = 30;

/**
 * Snapshot of game speed multipliers from `Speeds.json` used by `Countables::GameSpeedModifier`.
 */
struct CountableSpeedModifiers {
    float modifier = 1.0f;
    float goldCostModifier = 1.0f;
    float productionCostModifier = 1.0f;
    float scienceCostModifier = 1.0f;
    float cultureCostModifier = 1.0f;
    float faithCostModifier = 1.0f;
};

/** Static metadata describing a [Countables] enumerator. */
struct CountableMetadata {
    Countables countable;
    /** Canonical Kotlin enum constant name (e.g. "Integer", "StatOrResourcePerTurn"). */
    std::string name;
    /** Recognition key template (empty when matched via custom logic). */
    std::string text;
    /** Normalized placeholder text (`translations::getPlaceholderText(text)`). */
    std::string placeholderText;
    /** Short single-line summary used to compose default `documentationHeader`. */
    std::string shortDocumentation;
    /** Documentation header (`Countables.documentationHeader`). */
    std::string documentationHeader;
    /** Documentation lines (`Countables.documentationStrings`). */
    std::vector<std::string> documentationStrings;
    /** Example string (`Countables.example`). */
    std::string example;
    /** True iff matching requires a non-null `Ruleset` (`Countables.matchesWithRuleset`). */
    bool matchesWithRuleset = false;
    /** True iff this countable contains no `[...]` placeholders (`Countables.noPlaceholders`). */
    bool noPlaceholders = true;
    /** Optional deprecation metadata (`Countables.getDeprecationAnnotation()`). */
    std::optional<DeprecationAnnotation> deprecationAnnotation;
};

/**
 * Companion utilities, metadata accessors, evaluation, validation, autocomplete,
 * caching, and runtime context hooks for [Countables].
 *
 * Mirrors `Countables` instance members and `Countables.Companion` 1:1.
 */
class CountablesUtil {
public:
    using UniqueParameterErrorSeverity =
        unciv::models::ruleset::unique::UniqueParameterErrorSeverity;

    /**
     * Optional runtime callbacks decoupling `Countables` from higher-layer game logic
     * (`GameInfo`, `Ruleset`, `Civilization`, `City`, `Tile`, `MapUnit`, `Building`,
     * `Technology`, `TileResource`) so every countable evaluates 1:1 without circular includes.
     *
     * Where a callback overlaps with `GameContext::RuntimeHooks` or
     * `UniqueParameterTypeUtil::RuntimeHooks`, unset fields automatically fall back to those hooks.
     */
    struct RuntimeHooks {
        // GameInfo & Speed queries
        std::function<const Ruleset*(const logic::GameInfo&)> getGameInfoRuleset;
        std::function<int(const logic::GameInfo&)> getGameInfoTurns;
        std::function<int(const logic::GameInfo&, int turnOffset)> getGameInfoYear;
        std::function<std::optional<CountableSpeedModifiers>(const logic::GameInfo&)>
            getGameInfoSpeedModifiers;
        std::function<std::vector<const logic::civilization::Civilization*>(const logic::GameInfo&)>
            getGameInfoCivilizations;
        std::function<std::vector<const logic::map::tile::Tile*>(const logic::GameInfo&)>
            getGameInfoTileList;

        // Ruleset object & key queries
        std::function<bool(const Ruleset&, std::string_view)> hasTileResource;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getTileResourceKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getUnitTypeKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getUnitKeys;
        std::function<std::vector<const Building*>(const Ruleset&)> getRulesetBuildings;
        std::function<std::string(const Building&)> getBuildingName;
        std::function<bool(const Building&, std::string_view filter, const GameContext* state)>
            buildingMatchesFilter;
        std::function<const tech::Technology*(const Ruleset&, std::string_view techName)>
            getRulesetTechnology;
        std::function<bool(const tech::Technology&, std::string_view filter, const GameContext* state)>
            technologyMatchesFilter;
        std::function<std::vector<const tile::TileResource*>(const Ruleset&)>
            getRulesetTileResources;
        std::function<std::string(const tile::TileResource&)> getTileResourceName;
        std::function<bool(const tile::TileResource&, std::string_view filter, const GameContext* state)>
            tileResourceMatchesFilter;

        // Civilization queries
        std::function<bool(const logic::civilization::Civilization&)> isCivAlive;
        std::function<bool(const logic::civilization::Civilization&)> isCivCityState;
        std::function<bool(const logic::civilization::Civilization&,
                           std::string_view filter,
                           const GameContext& state)>
            civMatchesFilter;
        std::function<std::vector<const logic::city::City*>(
            const logic::civilization::Civilization&)>
            getCivCities;
        std::function<int(const logic::civilization::Civilization&)> getCivCityCount;
        std::function<int(const logic::civilization::Civilization&)> getCivUnitsSize;
        std::function<std::vector<const logic::map::mapunit::MapUnit*>(
            const logic::civilization::Civilization&)>
            getCivUnits;
        std::function<int(const logic::civilization::Civilization&, stats::Stat)> getCivStatReserve;
        std::function<float(const logic::civilization::Civilization&, stats::Stat)>
            getCivStatPerTurn;
        std::function<int(const logic::civilization::Civilization&, std::string_view resourceName)>
            getCivResourceAmount;
        std::function<int(const logic::civilization::Civilization&, std::string_view resourceName)>
            getCivResourceSupplyAmount;
        std::function<int(const logic::civilization::Civilization&)>
            getCivCompletedPolicyBranchesCount;
        std::function<int(const logic::civilization::Civilization&,
                          std::string_view filter,
                          const GameContext& state)>
            getCivAdoptedPoliciesMatchingCount;
        std::function<std::vector<std::string>(const logic::civilization::Civilization&)>
            getCivResearchedTechNames;
        std::function<std::vector<const logic::civilization::Civilization*>(
            const logic::civilization::Civilization&)>
            getCivKnownCivs;
        std::function<int(const logic::civilization::Civilization&)> getCivEraNumber;

        // City queries
        std::function<const logic::civilization::Civilization*(const logic::city::City&)>
            getCityCiv;
        std::function<bool(const logic::city::City&,
                           std::string_view filter,
                           const logic::civilization::Civilization* viewingCiv)>
            cityMatchesFilter;
        std::function<int(const logic::city::City&, stats::Stat)> getCityStatReserve;
        std::function<float(const logic::city::City&, stats::Stat)> getCityCurrentStatPerTurn;
        std::function<int(const logic::city::City&, std::string_view resourceName)>
            getCityAvailableResourceAmount;
        std::function<int(const logic::city::City&, std::string_view resourceName)>
            getCityResourceGeneratedPerTurn;
        std::function<std::unordered_set<std::string>(const logic::city::City&)>
            getCityBuiltBuildingNames;
        std::function<std::vector<const Building*>(const logic::city::City&)>
            getCityBuiltBuildings;
        std::function<int(const logic::city::City&, std::string_view populationFilter)>
            getCityPopulationFilterAmount;
        std::function<std::vector<const logic::map::tile::Tile*>(const logic::city::City&)>
            getCityWorkedTiles;
        std::function<std::vector<const logic::map::tile::Tile*>(const logic::city::City&)>
            getCityTiles;

        // Unit & Tile queries
        std::function<bool(const logic::map::mapunit::MapUnit&, std::string_view filter)>
            unitMatchesFilter;
        std::function<bool(const logic::map::mapunit::MapUnit&)> isUnitTransported;
        std::function<const logic::map::tile::Tile*(const logic::map::mapunit::MapUnit&)>
            getUnitTile;
        std::function<std::vector<const logic::map::mapunit::MapUnit*>(
            const logic::map::tile::Tile&)>
            getTileAirUnits;
        std::function<bool(const logic::map::tile::Tile&,
                           std::string_view filter,
                           const logic::civilization::Civilization* observingCiv)>
            tileMatchesFilter;
    };

    /** All 30 [Countables] entries in canonical declaration order (`Countables.entries`). */
    static const std::array<Countables, COUNTABLES_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<Countables, COUNTABLES_COUNT>& values();

    /** Returns full static metadata for [countable]. */
    static const CountableMetadata& metadata(Countables countable);

    /** Canonical Kotlin enum constant name (e.g. "Integer", "FilteredCities"). */
    static const std::string& name(Countables countable);

    /** Recognition template text (`Countables.text`). */
    static const std::string& text(Countables countable);

    /** Normalized placeholder text (`Countables.placeholderText`). */
    static const std::string& placeholderText(Countables countable);

    /** Short documentation blurb (`Countables.shortDocumentation`). */
    static const std::string& shortDocumentation(Countables countable);

    /** Documentation header (`Countables.documentationHeader`). */
    static const std::string& documentationHeader(Countables countable);

    /** Documentation strings (`Countables.documentationStrings`). */
    static const std::vector<std::string>& documentationStrings(Countables countable);

    /** Documentation example (`Countables.example`). */
    static const std::string& example(Countables countable);

    /** True iff [countable] requires a `Ruleset` to match (`Countables.matchesWithRuleset`). */
    static bool matchesWithRuleset(Countables countable);

    /** True iff [countable] contains no placeholders (`Countables.noPlaceholders`). */
    static bool noPlaceholders(Countables countable);

    /** Returns `@Deprecated` metadata for [countable], or `std::nullopt` if not deprecated. */
    static const std::optional<DeprecationAnnotation>& getDeprecationAnnotation(
        Countables countable);

    /** Returns true iff [countable] carries a `@Deprecated` annotation. */
    static bool isDeprecated(Countables countable);

    /**
     * Tests whether [parameterText] matches [countable] without requiring a `Ruleset`.
     * Mirrors `Countables.matches(parameterText: String)`.
     */
    static bool matches(Countables countable, std::string_view parameterText);

    /**
     * Tests whether [parameterText] matches [countable] in [ruleset].
     * Mirrors `Countables.matches(parameterText: String, ruleset: Ruleset)`.
     */
    static bool matches(Countables countable,
                        std::string_view parameterText,
                        const Ruleset& ruleset);

    /** Nullable-ruleset overload of `matches(countable, parameterText, ruleset)`. */
    static bool matches(Countables countable,
                        std::string_view parameterText,
                        const Ruleset* ruleset);

    /**
     * Evaluates [countable] for [parameterText] in [gameContext].
     * Mirrors `Countables.eval(parameterText: String, gameContext: GameContext): Int?`.
     */
    static std::optional<int> eval(Countables countable,
                                   std::string_view parameterText,
                                   const GameContext& gameContext);

    /**
     * Validates placeholder parameters of [parameterText] for [countable] against [ruleset].
     * Returns `std::nullopt` when valid, or the error severity when invalid.
     * Mirrors `Countables.getErrorSeverity(parameterText: String, ruleset: Ruleset)`.
     */
    static std::optional<UniqueParameterErrorSeverity> getErrorSeverity(
        Countables countable,
        std::string_view parameterText,
        const Ruleset& ruleset);

    static std::optional<UniqueParameterErrorSeverity> getErrorSeverity(
        Countables countable,
        std::string_view parameterText,
        const Ruleset* ruleset);

    /**
     * Returns full countable autocomplete suggestions for [countable] in [ruleset].
     * Mirrors `Countables.getKnownValuesForAutocomplete(ruleset: Ruleset)`.
     */
    static gdx::OrderedSet<std::string> getKnownValuesForAutocomplete(
        Countables countable,
        const Ruleset& ruleset);

    static gdx::OrderedSet<std::string> getKnownValuesForAutocomplete(
        Countables countable,
        const Ruleset* ruleset);

    /**
     * Helper mirroring `UniqueParameterType.getTranslatedErrorSeverity(parameterText, ruleset)`.
     */
    static std::optional<UniqueParameterErrorSeverity> getTranslatedErrorSeverity(
        UniqueParameterType parameterType,
        std::string_view parameterText,
        const Ruleset& ruleset);

    static std::optional<UniqueParameterErrorSeverity> getTranslatedErrorSeverity(
        UniqueParameterType parameterType,
        std::string_view parameterText,
        const Ruleset* ruleset);

    /**
     * Joins a list with `` `, ` `` wrapped in backticks and `` ` or ` `` before the last entry.
     * Mirrors `Countables.niceJoinList(list: Iterable<String>)`.
     */
    static std::string niceJoinList(const std::vector<std::string>& list);
    static std::string niceJoinList(const gdx::OrderedSet<std::string>& list);

    // =========================================================================
    // Companion methods mirroring `Countables.Companion`
    // =========================================================================

    /** Mirrors `Countables.getMatching(parameterText: String, ruleset: Ruleset?)`. */
    static std::optional<Countables> getMatching(std::string_view parameterText,
                                                 const Ruleset* ruleset = nullptr);
    static std::optional<Countables> getMatching(std::string_view parameterText,
                                                 const Ruleset& ruleset);

    /** Mirrors `Countables.getCountableAmount(parameterText: String, gameContext: GameContext)`. */
    static std::optional<int> getCountableAmount(std::string_view parameterText,
                                                 const GameContext& gameContext);

    /** Mirrors `Countables.isKnownValue(parameterText: String, ruleset: Ruleset)`. */
    static bool isKnownValue(std::string_view parameterText, const Ruleset& ruleset);
    static bool isKnownValue(std::string_view parameterText, const Ruleset* ruleset);

    /**
     * Cached union of `getKnownValuesForAutocomplete(ruleset)` across all [Countables].
     * Mirrors `Countables.Companion.getKnownValuesForAutocomplete(ruleset: Ruleset)`.
     */
    static gdx::OrderedSet<std::string> getKnownValuesForAutocomplete(const Ruleset& ruleset);
    static gdx::OrderedSet<std::string> getKnownValuesForAutocomplete(const Ruleset* ruleset);

    /** Mirrors `Countables.Companion.getErrorSeverity(parameterText: String, ruleset: Ruleset)`. */
    static std::optional<UniqueParameterErrorSeverity> getErrorSeverity(
        std::string_view parameterText,
        const Ruleset& ruleset);
    static std::optional<UniqueParameterErrorSeverity> getErrorSeverity(
        std::string_view parameterText,
        const Ruleset* ruleset);

    // =========================================================================
    // Enum lookup, cache control, expressions bridge, and JSON serialization
    // =========================================================================

    /** Exact lookup by canonical Kotlin enum constant name; throws `std::invalid_argument` if invalid. */
    static Countables valueOf(std::string_view enumName);

    /** Safe lookup by canonical Kotlin enum constant name, returning `std::nullopt` if absent. */
    static std::optional<Countables> safeValueOf(std::string_view enumName);

    /** Returns true iff [enumName] matches a canonical [Countables] constant name. */
    static bool isValid(std::string_view enumName);

    /** Set of all canonical enum constant names in declaration order. */
    static const gdx::OrderedSet<std::string>& names();

    /** Clears both the autocomplete cache and the filtered-buildings cache. */
    static void clearCaches();

    /** Evicts cached entries associated with a specific [Ruleset] pointer. */
    static void invalidateCacheForRuleset(const Ruleset* ruleset);

    /** Builds an `expressions::CountableProvider` dispatching directly to `CountablesUtil`. */
    static expressions::CountableProvider makeExpressionCountableProvider();

    /** Registers `makeExpressionCountableProvider()` globally with the expressions engine. */
    static void registerExpressionCountableProvider();

    /**
     * Wires `CountablesUtil` into `expressions::setCountableProvider`,
     * `UniqueParameterTypeUtil` countable hooks, and `Unique::RuntimeHooks::getCountableAmount`
     * while preserving all other registered hooks.
     */
    static void registerRuntimeIntegration();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    static nlohmann::json toJson(Countables countable);
    static Countables fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::ruleset::unique` for ergonomic ADL access.
const CountableMetadata& countableMetadata(Countables countable);
const std::string& countableName(Countables countable);
const std::string& countableText(Countables countable);
const std::string& countablePlaceholderText(Countables countable);
const std::string& countableDocumentationHeader(Countables countable);
const std::vector<std::string>& countableDocumentationStrings(Countables countable);
const std::string& countableExample(Countables countable);
bool countableMatchesWithRuleset(Countables countable);
bool countableNoPlaceholders(Countables countable);
const std::optional<DeprecationAnnotation>& getDeprecationAnnotation(Countables countable);

Countables countableValueOf(std::string_view enumName);
std::optional<Countables> countableSafeValueOf(std::string_view enumName);
std::string toString(Countables countable);

std::ostream& operator<<(std::ostream& os, Countables countable);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, Countables countable);
void from_json(const nlohmann::json& j, Countables& countable);

} // namespace unciv::models::ruleset::unique
