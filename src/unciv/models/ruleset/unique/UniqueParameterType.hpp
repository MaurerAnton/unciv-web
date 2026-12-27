#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unique {

/**
 * Manages validation of parameters in [Unique]s and placeholder guessing for untyped uniques
 * in `TranslationFileWriter`.
 *
 * Mirrors `com.unciv.models.ruleset.unique.UniqueParameterType` 1:1 (all 63 entries in exact
 * upstream declaration order).
 *
 * Underlying type intentionally remains default `int` for forward-declaration compatibility.
 */
enum class UniqueParameterType {
    Number,
    PositiveNumber,
    NonNegativeNumber,
    Fraction,
    RelativeNumber,
    Countable,
    KeywordAll,
    CombatantFilter,
    MapUnitFilter,
    BaseUnitFilter,
    UnitTypeFilter,
    UnitName,
    GreatPerson,
    Stats,
    StatName,
    CivWideStatName,
    CivFilter,
    NationFilter,
    CityFilter,
    InCityFilter,
    BuildingName,
    BuildingFilter,
    PopulationFilter,
    TerrainFilter,
    TileFilter,
    SimpleTerrain,
    BaseTerrain,
    TerrainFeature,
    TerrainName,
    RegionType,
    TerrainQuality,
    Promotion,
    Era,
    EraFilter,
    Speed,
    Difficulty,
    ImprovementName,
    ImprovementFilter,
    Resource,
    StockpiledResource,
    Stockpile,
    ResourceFilter,
    BeliefTypeName,
    SpyAction,
    Belief,
    ReligionFilter,
    FoundingOrEnhancing,
    Event,
    Technology,
    TechFilter,
    Specialist,
    Policy,
    PolicyFilter,
    VictoryT,
    UnitNameGroup,
    CostOrStrength,
    UnitTriggerTarget,
    ModName,
    ValidationWarning,
    CivilopediaLink,
    Comment,
    LeaderTitle,
    Unknown
};

inline constexpr std::size_t UNIQUE_PARAMETER_TYPE_COUNT = 63;
inline constexpr std::size_t TRANSLATION_WRITER_GUESSING_ORDER_COUNT = 15;

/** Static metadata describing a [UniqueParameterType] enumerator. */
struct UniqueParameterTypeMetadata {
    UniqueParameterType type;
    /** Canonical Kotlin enum constant name (e.g. "Number", "MapUnitFilter"). */
    std::string name;
    /** Placeholder name used by `UniqueType` for matching (e.g. "amount", "mapUnitFilter"). */
    std::string parameterName;
    /** Example value used by `UniqueDocsWriter` to populate documentation examples. */
    std::string docExample;
    /** Optional single-line documentation description for the Abbreviations section. */
    std::optional<std::string> docDescription;
    /** Section header name used by `TranslationFileWriter` when emitting static strings. */
    std::string displayName;
    /** Default error severity used by `getErrorSeverityViaKnownValue`. */
    UniqueParameterErrorSeverity severityDefault;
};

/**
 * Lightweight view of a parsed `Unique` yielded by `Ruleset.allUniques()` for
 * `scanExistingValues` without creating a circular header dependency on `Unique.hpp`.
 */
struct ScannedUniqueRecord {
    std::optional<UniqueType> type;
    std::vector<std::string> params;
};

/**
 * Validation failure record for a single parameter of a [Unique].
 *
 * Mirrors `com.unciv.models.ruleset.unique.UniqueComplianceError`.
 */
class UniqueComplianceError {
public:
    std::string parameterName;
    std::vector<UniqueParameterType> acceptableParameterTypes;
    UniqueParameterErrorSeverity errorSeverity = UniqueParameterErrorSeverity::RulesetInvariant;

    UniqueComplianceError() = default;
    UniqueComplianceError(std::string parameterNameValue,
                          std::vector<UniqueParameterType> acceptableParameterTypesValue,
                          UniqueParameterErrorSeverity errorSeverityValue);

    bool operator==(const UniqueComplianceError& other) const = default;
    bool operator!=(const UniqueComplianceError& other) const = default;

    nlohmann::json toJson() const;
    static UniqueComplianceError fromJson(const nlohmann::json& j);
};

/**
 * Companion utilities, metadata accessors, validation logic, and runtime ruleset query hooks
 * for [UniqueParameterType].
 *
 * Mirrors `UniqueParameterType` instance methods and `UniqueParameterType.Companion` 1:1.
 */
class UniqueParameterTypeUtil {
public:
    using UniqueParameterErrorSeverity =
        unciv::models::ruleset::unique::UniqueParameterErrorSeverity;

    /**
     * Optional runtime callbacks populated by the `Ruleset`, `RulesetCache`, `Countables`,
     * and `Suppression` layers so `UniqueParameterType` compiles standalone with forward-declared
     * `Ruleset` and `GameContext` while remaining 100% faithful to upstream behavior.
     */
    struct RuntimeHooks {
        // Collection key queries mirroring Ruleset.* map/set keys in insertion order.
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getUnitPromotionKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getUnitKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getGreatPersonUnitKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getUnitTypeKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getNationKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getBuildingKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getSpecialistKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getTerrainKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getBaseTerrainKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getRegionTerrainKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getTileResourceKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getStockpiledResourceKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getEraKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getSpeedKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getDifficultyKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getTileImprovementKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getBeliefKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getReligionNames;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getEventKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getTechnologyKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getPolicyKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getPolicyBranchKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getVictoryKeys;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)> getUnitNameGroupKeys;

        // Direct key-presence / terrain-type lookup hooks (fall back to *Keys sets if unset).
        std::function<bool(const Ruleset&, std::string_view)> hasUnitPromotion;
        std::function<bool(const Ruleset&, std::string_view)> hasUnitType;
        std::function<bool(const Ruleset&, std::string_view)> hasNation;
        std::function<bool(const Ruleset&, std::string_view)> hasTerrain;
        std::function<std::optional<tile::TerrainType>(const Ruleset&, std::string_view)>
            getTerrainType;
        std::function<bool(const Ruleset&, std::string_view)> hasTileResource;
        std::function<bool(const Ruleset&, std::string_view)> hasReligion;
        std::function<bool(const Ruleset&, std::string_view)> hasBelief;
        std::function<bool(const Ruleset&, std::string_view)> hasTechnology;
        std::function<bool(const Ruleset&, std::string_view)> hasPolicy;
        std::function<bool(const Ruleset&, std::string_view)> hasPolicyBranch;
        std::function<bool(const Ruleset&, std::string_view)> hasUnitNameGroup;

        // Tag-unique (`hasTagUnique`) and raw filtering-unique (`parameterText in it.uniques`) hooks.
        std::function<bool(const Ruleset&, std::string_view)> anyUnitPromotionHasTagUnique;
        std::function<bool(const Ruleset&, std::string_view)> anyUnitHasFilteringUnique;
        std::function<bool(const Ruleset&, std::string_view)> anyUnitTypeHasFilteringUnique;
        std::function<bool(const Ruleset&, std::string_view)> anyNationHasTagUnique;
        std::function<bool(const Ruleset&, std::string_view)> anyBuildingHasTagUnique;
        std::function<bool(const Ruleset&, std::string_view)> anyTerrainHasFilteringUnique;
        std::function<bool(const Ruleset&, std::string_view)> anyTileResourceHasFilteringUnique;
        std::function<bool(const Ruleset&, std::string_view)> anyTileImprovementHasTagUnique;
        std::function<bool(const Ruleset&, std::string_view)> anyBeliefHasTagUnique;
        std::function<bool(const Ruleset&, std::string_view)> anyTechnologyHasTagUnique;
        std::function<bool(const Ruleset&, std::string_view)> anyPolicyHasTagUnique;
        std::function<bool(const Ruleset&, std::string_view, const GameContext&)>
            anyUnitNameGroupHasTagUnique;

        // Countables integration hooks (complete standalone Countables fallback runs when unset).
        std::function<bool(std::string_view, const Ruleset&)> countableIsKnownValue;
        std::function<gdx::OrderedSet<std::string>(const Ruleset&)>
            countableGetKnownValuesForAutocomplete;
        std::function<std::optional<UniqueParameterErrorSeverity>(std::string_view, const Ruleset&)>
            countableGetErrorSeverity;

        // Suppression.isValidFilter hook (exact built-in Suppression filter runs when unset).
        std::function<bool(std::string_view)> suppressionIsValidFilter;

        // RulesetCache[baseRuleset.fullName] and ruleset.allUniques() hooks for scanExistingValues.
        std::function<const Ruleset*(std::string_view baseRulesetFullName)> getCachedBaseRuleset;
        std::function<std::vector<ScannedUniqueRecord>(const Ruleset&)> getAllUniques;
    };

    /** All 63 [UniqueParameterType] entries in canonical declaration order. */
    static const std::array<UniqueParameterType, UNIQUE_PARAMETER_TYPE_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<UniqueParameterType, UNIQUE_PARAMETER_TYPE_COUNT>& values();

    /** Returns full static metadata for [type]. */
    static const UniqueParameterTypeMetadata& metadata(UniqueParameterType type);

    /** Canonical Kotlin enum constant name (e.g. "Number", "MapUnitFilter"). */
    static const std::string& name(UniqueParameterType type);

    /** Placeholder name matched by `UniqueType` (e.g. "amount", "mapUnitFilter"). */
    static const std::string& parameterName(UniqueParameterType type);

    /** Documentation example value (`UniqueParameterType.docExample`). */
    static const std::string& docExample(UniqueParameterType type);

    /** Optional single-line documentation description (`UniqueParameterType.docDescription`). */
    static const std::optional<std::string>& docDescription(UniqueParameterType type);

    /** Section header name used by `TranslationFileWriter` (`UniqueParameterType.displayName`). */
    static const std::string& displayName(UniqueParameterType type);

    /** Default error severity used by `getErrorSeverityViaKnownValue`. */
    static UniqueParameterErrorSeverity severityDefault(UniqueParameterType type);

    /** Static known values for [type] (`UniqueParameterType.staticKnownValues`). */
    static const gdx::OrderedSet<std::string>& staticKnownValues(UniqueParameterType type);

    /**
     * Validates a [Unique] parameter against [type] and [ruleset].
     * Returns `std::nullopt` when valid, or the error severity when invalid.
     * Mirrors `UniqueParameterType.getErrorSeverity(parameterText, ruleset)`.
     */
    static std::optional<UniqueParameterErrorSeverity> getErrorSeverity(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset& ruleset);

    /** Nullable-ruleset convenience overload for ruleset-invariant checks and standalone tests. */
    static std::optional<UniqueParameterErrorSeverity> getErrorSeverity(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset* ruleset);

    /**
     * Checks whether [parameterText] is a valid single value for [type] in [ruleset].
     * Mirrors `UniqueParameterType.isKnownValue(parameterText, ruleset)`.
     */
    static bool isKnownValue(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset& ruleset);

    /** Nullable-ruleset convenience overload of `isKnownValue`. */
    static bool isKnownValue(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset* ruleset);

    /**
     * Returns known values for autocomplete in [ruleset].
     * Mirrors `UniqueParameterType.getKnownValuesForAutocomplete(ruleset)`.
     */
    static gdx::OrderedSet<std::string> getKnownValuesForAutocomplete(
        UniqueParameterType type,
        const Ruleset& ruleset);

    /** Nullable-ruleset convenience overload of `getKnownValuesForAutocomplete`. */
    static gdx::OrderedSet<std::string> getKnownValuesForAutocomplete(
        UniqueParameterType type,
        const Ruleset* ruleset);

    /**
     * Evaluates a MultiFilter expression (`{a} {b}`, `non-[x]`) using `isKnownValue` for [type].
     * Returns `std::nullopt` if valid, otherwise `PossibleFilteringUnique`.
     * Mirrors `UniqueParameterType.getErrorSeverityForFilter(parameterText, ruleset)`.
     */
    static std::optional<UniqueParameterErrorSeverity> getErrorSeverityForFilter(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset& ruleset);

    static std::optional<UniqueParameterErrorSeverity> getErrorSeverityForFilter(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset* ruleset);

    /**
     * Returns `std::nullopt` if `isKnownValue(type, parameterText, ruleset)` is true,
     * otherwise returns `severityDefault(type)` or the explicit [errorSeverity].
     * Mirrors `UniqueParameterType.getErrorSeverityViaKnownValue`.
     */
    static std::optional<UniqueParameterErrorSeverity> getErrorSeverityViaKnownValue(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset& ruleset);

    static std::optional<UniqueParameterErrorSeverity> getErrorSeverityViaKnownValue(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset& ruleset,
        UniqueParameterErrorSeverity errorSeverity);

    static std::optional<UniqueParameterErrorSeverity> getErrorSeverityViaKnownValue(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset* ruleset);

    static std::optional<UniqueParameterErrorSeverity> getErrorSeverityViaKnownValue(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset* ruleset,
        UniqueParameterErrorSeverity errorSeverity);

    /**
     * Mirrors `protected fun String.isFilteringUniqueIn(map: Map<String, IHasUniques>)`.
     * Returns true iff any entry's `.uniques` contains [parameterText].
     */
    template <typename MapT>
    static bool isFilteringUniqueIn(std::string_view parameterText, const MapT& map) {
        const std::string target(parameterText);
        for (const auto& [key, value] : map) {
            (void)key;
            if constexpr (requires { value->uniques; }) {
                if (value != nullptr && gdx::contains(value->uniques, target)) {
                    return true;
                }
            } else {
                if (gdx::contains(value.uniques, target)) {
                    return true;
                }
            }
        }
        return false;
    }

    /**
     * Mirrors `protected fun String.getInvariantSeverityUnless(predicate)`.
     * Returns `std::nullopt` when `predicate(parameterText)` is true, else `RulesetInvariant`.
     */
    template <typename Predicate>
    static std::optional<UniqueParameterErrorSeverity> getInvariantSeverityUnless(
        std::string_view parameterText,
        Predicate&& predicate) {
        if (predicate(parameterText)) {
            return std::nullopt;
        }
        return UniqueParameterErrorSeverity::RulesetInvariant;
    }

    /**
     * Determines whether `TranslationFileWriter` should pick [type] when guessing for an
     * untyped [Unique]. Mirrors `UniqueParameterType.isTranslationWriterGuess`.
     */
    static bool isTranslationWriterGuess(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset& ruleset);

    static bool isTranslationWriterGuess(
        UniqueParameterType type,
        std::string_view parameterText,
        const Ruleset* ruleset);

    /**
     * Returns translatable values `TranslationFileWriter` should output for [type].
     * Defaults to `staticKnownValues(type)`; `ModName`, `Comment`, and `LeaderTitle` scan
     * base rulesets via `scanExistingValues(type)`.
     */
    static gdx::OrderedSet<std::string> getTranslationWriterStringsForOutput(
        UniqueParameterType type);

    /**
     * Scans all cached base rulesets (`BaseRuleset.entries`) for parameters matching [type].
     * Mirrors `UniqueParameterType.Companion.scanExistingValues(type)`.
     */
    static gdx::OrderedSet<std::string> scanExistingValues(UniqueParameterType type);

    /**
     * Scans a single [ruleset]'s `allUniques()` for parameters whose slot accepts [type].
     * Mirrors `UniqueParameterType.Companion.scanExistingValues(type, ruleset)`.
     */
    static std::vector<std::string> scanExistingValues(
        UniqueParameterType type,
        const Ruleset& ruleset);

    static std::vector<std::string> scanExistingValues(
        UniqueParameterType type,
        const Ruleset* ruleset);

    /**
     * Legacy guessing priority order used by `guessTypeForTranslationWriter`.
     * Mirrors `UniqueParameterType.Companion.translationWriterGuessingOrder`.
     */
    static const std::array<UniqueParameterType, TRANSLATION_WRITER_GUESSING_ORDER_COUNT>&
    translationWriterGuessingOrder();

    /**
     * Guesses the best [UniqueParameterType] for an untyped unique parameter in [ruleset].
     * Always returns a valid type (falling back to `UniqueParameterType::Unknown`).
     * Mirrors `UniqueParameterType.Companion.guessTypeForTranslationWriter`.
     */
    static UniqueParameterType guessTypeForTranslationWriter(
        std::string_view parameterNameValue,
        const Ruleset& ruleset);

    static UniqueParameterType guessTypeForTranslationWriter(
        std::string_view parameterNameValue,
        const Ruleset* ruleset);

    /**
     * Resolves and caches `UniqueType.parameterTypeMap` as typed `UniqueParameterType` groups
     * via `UniqueTypeUtil::parameterTypeMap`.
     */
    static const std::vector<std::vector<UniqueParameterType>>& parameterTypeMap(
        UniqueType uniqueType);

    /**
     * Safe lookup by `parameterName` (e.g. `"amount"` -> `Number`, `"'all'"` -> `KeywordAll`).
     * Mirrors `UniqueParameterType.Companion.safeValueOf(param)`.
     */
    static std::optional<UniqueParameterType> safeValueOf(std::string_view param);

    /**
     * Exact lookup by canonical Kotlin enum constant name (e.g. `"Number"`, `"MapUnitFilter"`).
     * Throws `std::invalid_argument` if invalid. Mirrors Java/Kotlin `Enum.valueOf`.
     */
    static UniqueParameterType valueOf(std::string_view enumName);

    /** Safe lookup by canonical Kotlin enum constant name, returning `std::nullopt` if absent. */
    static std::optional<UniqueParameterType> safeValueOfByEnumName(std::string_view enumName);

    /** Returns true iff [param] matches a `UniqueParameterType::parameterName`. */
    static bool isValidParameterName(std::string_view param);

    /** Returns true iff [enumName] matches a canonical `UniqueParameterType` constant name. */
    static bool isValidEnumName(std::string_view enumName);

    /** All canonical Kotlin enum constant names in declaration order. */
    static const gdx::OrderedSet<std::string>& names();

    /** All placeholder `parameterName` values in declaration order. */
    static const gdx::OrderedSet<std::string>& parameterNames();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    static nlohmann::json toJson(UniqueParameterType type);
    static UniqueParameterType fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::ruleset::unique` for ergonomic ADL access.
const UniqueParameterTypeMetadata& uniqueParameterTypeMetadata(UniqueParameterType type);
const std::string& uniqueParameterTypeName(UniqueParameterType type);
const std::string& uniqueParameterName(UniqueParameterType type);
const std::string& uniqueParameterDocExample(UniqueParameterType type);
const std::optional<std::string>& uniqueParameterDocDescription(UniqueParameterType type);
const std::string& uniqueParameterDisplayName(UniqueParameterType type);
UniqueParameterErrorSeverity uniqueParameterSeverityDefault(UniqueParameterType type);
const gdx::OrderedSet<std::string>& uniqueParameterStaticKnownValues(UniqueParameterType type);

UniqueParameterType uniqueParameterTypeValueOf(std::string_view enumName);
std::optional<UniqueParameterType> uniqueParameterTypeSafeValueOf(std::string_view param);
std::optional<UniqueParameterType> uniqueParameterTypeSafeValueOfByEnumName(
    std::string_view enumName);
std::string toString(UniqueParameterType type);

std::ostream& operator<<(std::ostream& os, UniqueParameterType type);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, UniqueParameterType type);
void from_json(const nlohmann::json& j, UniqueParameterType& type);
void to_json(nlohmann::json& j, const UniqueComplianceError& error);
void from_json(const nlohmann::json& j, UniqueComplianceError& error);

} // namespace unciv::models::ruleset::unique
