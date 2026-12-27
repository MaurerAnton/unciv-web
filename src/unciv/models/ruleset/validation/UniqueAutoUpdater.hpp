#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::models::ruleset::validation {

/**
 * Automatically updates deprecated Uniques in a mod's JSON files based on deprecation
 * metadata and validation against a ruleset.
 *
 * Mirrors `com.unciv.models.ruleset.validation.UniqueAutoUpdater` 1:1.
 */
class UniqueAutoUpdater {
public:
    /**
     * Optional runtime callbacks decoupling `UniqueAutoUpdater` from complete definitions
     * of `Ruleset`, `RulesetFile`, and `UniqueValidator`.
     *
     * Callbacks overlapping with `RulesetErrorList::RuntimeHooks` or `Suppression::RuntimeHooks`
     * automatically fall back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `ruleset.folderLocation`. */
        std::function<std::optional<gdx::FileHandle>(const Ruleset& ruleset)>
            getRulesetFolderLocation;

        /** Mirrors `ruleset.modOptions`. */
        std::function<const ModOptions*(const Ruleset& ruleset)> getRulesetModOptions;

        /** Mirrors `ruleset.allUniques()`. */
        std::function<std::vector<unique::Unique>(const Ruleset& ruleset)> getAllUniques;

        /**
         * Mirrors `UniqueValidator(rulesetForValidation).checkUnique(replacementUnique, null, severities)`.
         * `reportRulesetSpecificErrors == true` corresponds to `UniqueValidator.allParameterSeverities`;
         * `false` corresponds to `UniqueValidator.extensionModParameterSeverities`.
         */
        std::function<RulesetErrorList(
            const Ruleset& rulesetForValidation,
            const unique::Unique& replacementUnique,
            bool reportRulesetSpecificErrors)>
            checkReplacementUnique;

        /** Optional override for `RulesetFile.entries.map { it.filename }`. */
        std::function<std::vector<std::string>()> getRulesetFilenames;
    };

    /**
     * Canonical list of all 26 `RulesetFile` JSON filenames in upstream declaration order
     * (`RulesetFile.entries.map { it.filename }`).
     */
    static const std::vector<std::string>& defaultRulesetFilenames();

    /**
     * Apply Unique replacements using `getDeprecatedReplaceableUniques(mod, mod)`.
     * The default overload is intended for the `mod-ci` command line argument from `DesktopLauncher`.
     *
     * @param mod The Ruleset to process. It must have a `folderLocation`.
     */
    static void autoupdateUniques(const Ruleset& mod);

    /**
     * Apply explicit Unique replacements [replaceableUniques] (old -> new) across all
     * ruleset JSON files under `mod.folderLocation.child("jsons")`.
     *
     * @param mod The Ruleset to process. It must have a `folderLocation`.
     * @param replaceableUniques A map of old unique text to new unique text.
     */
    static void autoupdateUniques(
        const Ruleset& mod,
        const gdx::OrderedMap<std::string, std::string>& replaceableUniques);

    static void autoupdateUniques(
        const Ruleset& mod,
        const std::unordered_map<std::string, std::string>& replaceableUniques);

    /**
     * Standalone folder-based overload applying [replaceableUniques] to every existing
     * ruleset JSON file under `modFolder.child("jsons")`.
     */
    static void autoupdateUniquesInFolder(
        const gdx::FileHandle& modFolder,
        const gdx::OrderedMap<std::string, std::string>& replaceableUniques);

    static void autoupdateUniquesInFolder(
        const gdx::FileHandle& modFolder,
        const std::unordered_map<std::string, std::string>& replaceableUniques);

    /**
     * Determine possible auto-corrections from Deprecation annotations.
     *
     * @param mod The Ruleset to scan.
     * @param rulesetForValidation The Ruleset to test potential fixed Uniques against.
     *        Can be same as [mod], otherwise it should be a complex Ruleset combining [mod]
     *        with an appropriate base ruleset.
     * @return A map of old to new. Will not include new values that fail Unique validation
     *         against [rulesetForValidation].
     */
    static gdx::OrderedMap<std::string, std::string> getDeprecatedReplaceableUniques(
        const Ruleset& mod,
        const Ruleset& rulesetForValidation);

    /**
     * Standalone overload scanning [allUniques] with explicit replacement-text resolution
     * and validation callbacks.
     */
    static gdx::OrderedMap<std::string, std::string> getDeprecatedReplaceableUniques(
        const std::vector<unique::Unique>& allUniques,
        const std::function<std::string(const unique::Unique&)>& replacementTextResolver,
        const std::function<RulesetErrorList(const unique::Unique&, bool)>& uniqueValidatorFn,
        bool reportRulesetSpecificErrors = false);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::models::ruleset::validation
