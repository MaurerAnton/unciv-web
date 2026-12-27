#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace unciv::models::ruleset::validation {

/**
 * All public methods dealing with how Mod authors can suppress RulesetValidator output.
 *
 * This allows outside code to be agnostic about how each entry operates, it is all here,
 * and can easily be expanded.
 * `uniqueDocDescription`, `parameterDocDescription`, `parameterDocExample`, `isErrorSuppressed`,
 * and `isValidFilter` need to agree on the rules.
 * Note there is minor influence on the rules where `RulesetErrorList::add` is called, as supplying
 * `nullptr` for its source parameters limits the scope where suppressions are found.
 *
 * Current decisions:
 * - You cannot suppress `RulesetErrorSeverity::Error` level messages.
 * - Each suppression entry is either compared verbatim or as primitive wildcard pattern with '*'
 *   on both ends, case-insensitive.
 * - Minimum selectivity of `minimumSelectivity` characters matching.
 * - Validation of the suppression entries themselves is rudimentary.
 *
 * Mirrors `com.unciv.models.ruleset.validation.Suppression` 1:1.
 */
class Suppression {
public:
    /**
     * Optional runtime callbacks decoupling `Suppression::autoSuppressAllWarnings` from
     * complete definitions of `Ruleset` and `RulesetValidator`.
     */
    struct RuntimeHooks {
        /** Mirrors `ruleset.folderLocation`. */
        std::function<std::optional<gdx::FileHandle>(const Ruleset& ruleset)>
            getRulesetFolderLocation;

        /** Mirrors `RulesetValidator.create(ruleset).getErrorList()`. */
        std::function<RulesetErrorList(const Ruleset& ruleset)> validateRuleset;
    };

    /** Delegated from `UniqueType::SuppressWarnings`. */
    static constexpr std::string_view uniqueDocDescription =
        "Allows suppressing specific validation warnings."
        " Errors, deprecation warnings, or warnings about untyped and non-filtering uniques should be heeded, not suppressed, and are therefore not accepted."
        " Note that this can be used in ModOptions, in the uniques a warning is about, or as modifier on the unique triggering a warning -"
        " but you still need to be specific. Even in the modifier case you will need to specify a sufficiently selective portion of the warning text as parameter.";

    /** Delegated from `UniqueParameterType::ValidationWarning`. */
    static constexpr std::string_view parameterDocDescription =
        "Suppresses one specific Ruleset validation warning. "
        "This can specify the full text verbatim including correct upper/lower case, "
        "or it can be a wildcard case-insensitive simple pattern starting and ending in an asterisk ('*'). "
        "If the suppression unique is used within an object or as modifier (not ModOptions), "
        "the wildcard symbols can be omitted, as selectivity is better due to the limited scope.";

    /** Delegated from `UniqueParameterType::ValidationWarning`. */
    static constexpr std::string_view parameterDocExample =
        "Tinman is supposed to automatically upgrade at tech Clockwork, and therefore Servos for its upgrade Mecha may not yet be researched!"
        " -or- *is supposed to automatically upgrade*";

    /** Determine whether [parameterText] is a valid Suppression filter as implemented by [isErrorSuppressed]. */
    static bool isValidFilter(std::string_view parameterText);

    /**
     * Determine if [error] matches any suppression Unique in `ModOptions` ([globalSuppressionFilters])
     * or the [sourceObject], or any suppression modifier in [sourceUnique].
     */
    static bool isErrorSuppressed(
        const std::unordered_set<std::string>& globalSuppressionFilters,
        const unique::IHasUniques* sourceObject,
        const unique::Unique* sourceUnique,
        const RulesetError& error);

    static bool isErrorSuppressed(
        const gdx::OrderedSet<std::string>& globalSuppressionFilters,
        const unique::IHasUniques* sourceObject,
        const unique::Unique* sourceUnique,
        const RulesetError& error);

    static bool isErrorSuppressed(
        const std::vector<std::string>& globalSuppressionFilters,
        const unique::IHasUniques* sourceObject,
        const unique::Unique* sourceUnique,
        const RulesetError& error);

    /**
     * Debug tool mirroring `Suppression.autoSuppressAllWarnings(ruleset, toModOptions)`.
     * Throws `std::runtime_error` (mirroring `UncivShowableException`) if `ruleset.folderLocation` is null.
     */
    static void autoSuppressAllWarnings(const Ruleset& ruleset, ModOptions& toModOptions);

    /**
     * Standalone overload applying warning suppressions for precomputed [errors] and writing
     * updated [toModOptions] to `folderLocation.child("jsons/ModOptions.json")`.
     */
    static void autoSuppressAllWarnings(const gdx::FileHandle& folderLocation,
                                        const RulesetErrorList& errors,
                                        ModOptions& toModOptions);

    /**
     * Wires `Suppression::isValidFilter` into `UniqueParameterTypeUtil::RuntimeHooks`
     * while preserving all other registered hooks.
     */
    static void registerUniqueParameterHooks();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Minimum match length for a valid suppression filter. */
    static constexpr std::size_t minimumSelectivity = 12; // arbitrary

    static constexpr std::string_view deprecationWarningPattern =
        "unique \"~\" is deprecated as of ~, replace with";
    static constexpr std::string_view untypedWarningPattern =
        "unique \"~\" not found in Unciv's unique types, and is not used as a filtering unique";

    static bool matchesFilter(const RulesetError& error, std::string_view filter);
    static bool hasCommonSubstringLength(std::string_view x,
                                         std::string_view y,
                                         std::size_t minCommonLength);
    static bool matchesObjectOrUniqueSuppressions(
        const unique::IHasUniques* sourceObject,
        const unique::Unique* sourceUnique,
        const RulesetError& error);
};

} // namespace unciv::models::ruleset::validation
