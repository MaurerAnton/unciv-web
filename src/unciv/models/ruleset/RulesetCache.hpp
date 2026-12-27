#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

#include <exception>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Global cache of loaded built-in and mod [Ruleset] instances.
 *
 * Loading mods is expensive, so rulesets are loaded once and retained here for reuse
 * and composition via [getVanillaRuleset] and [getComplexRuleset].
 *
 * Mirrors `com.unciv.models.ruleset.RulesetCache : HashMap<String, Ruleset>()` 1:1.
 */
class RulesetCache : public gdx::OrderedMap<std::string, Ruleset> {
public:
    /**
     * Default similarity threshold below which an untyped unique may be flagged as a
     * potential misspelling (mirrors `RulesetCache.uniqueMisspellingThreshold = 0.15`).
     */
    static constexpr double DEFAULT_UNIQUE_MISSPELLING_THRESHOLD = 0.15;

    /**
     * Optional runtime callbacks decoupling `RulesetCache` from higher-layer
     * `UncivGame.Current.files` and `logic::map::MapParameters` definitions.
     */
    struct RuntimeHooks {
        /** Mirrors `UncivGame.Current.files.getModsFolder()`. */
        std::function<gdx::FileHandle()> getModsFolder;

        /**
         * Extracts `(mods, baseRuleset)` from a forward-declared `logic::map::MapParameters`.
         * Mirrors `parameters.mods` and `parameters.baseRuleset`.
         */
        std::function<std::pair<gdx::OrderedSet<std::string>, std::string>(
            const logic::map::MapParameters& parameters)>
            getMapParametersModsAndBaseRuleset;

        /** Optional output sink for load timing summary lines (defaults to `std::cout`). */
        std::function<void(const std::string& line)> logOutput;
    };

    /**
     * Similarity below which an untyped unique can be considered a potential misspelling.
     * Mirrors `var uniqueMisspellingThreshold = 0.15`.
     */
    double uniqueMisspellingThreshold = DEFAULT_UNIQUE_MISSPELLING_THRESHOLD;

    RulesetCache() = default;
    RulesetCache(const RulesetCache&) = default;
    RulesetCache& operator=(const RulesetCache&) = default;
    RulesetCache(RulesetCache&&) noexcept = default;
    RulesetCache& operator=(RulesetCache&&) noexcept = default;
    ~RulesetCache() = default;

    /** Singleton instance mirroring Kotlin `object RulesetCache`. */
    static RulesetCache& instance();

    bool containsKey(const std::string& rulesetName) const { return contains(rulesetName); }
    Ruleset* get(const std::string& rulesetName) { return getPtr(rulesetName); }
    const Ruleset* get(const std::string& rulesetName) const { return getPtr(rulesetName); }

    /**
     * Loads all built-in base rulesets (and optionally user mods) in parallel, replacing
     * the cache contents atomically once finished.
     *
     * @return Error lines collected while loading broken mods, suitable for display to users.
     * Mirrors `fun loadRulesets(consoleMode: Boolean = false, noMods: Boolean = false): List<String>`.
     */
    std::vector<std::string> loadRulesets(bool consoleMode = false, bool noMods = false);

    /**
     * Standalone overload loading built-in rulesets plus an explicit list of mod directories.
     */
    std::vector<std::string> loadRulesets(bool consoleMode,
                                          bool noMods,
                                          const std::vector<gdx::FileHandle>& explicitModFolders);

    /**
     * Reloads a single mod directory named [modName] from the configured mods folder.
     * Mirrors `fun reloadSingleRuleset(modName: String): List<String>`.
     */
    std::vector<std::string> reloadSingleRuleset(const std::string& modName);

    /** Standalone overload reloading [modName] under an explicit [modsFolder]. */
    std::vector<std::string> reloadSingleRuleset(const std::string& modName,
                                                 const gdx::FileHandle& modsFolder);

    /**
     * Returns a defensive clone of the `"Civ V - Vanilla"` base ruleset so callers
     * cannot mutate the cached base ruleset accidentally.
     * Mirrors `fun getVanillaRuleset() = this[BaseRuleset.Civ_V_Vanilla.fullName]!!.clone()`.
     */
    Ruleset getVanillaRuleset() const;

    /**
     * Returns distinct base ruleset names with Unciv built-in rulesets first (in `BaseRuleset`
     * declaration order), followed by custom base rulesets sorted alphabetically.
     * Mirrors `fun getSortedBaseRulesets(): List<String>`.
     */
    std::vector<std::string> getSortedBaseRulesets() const;

    /** Creates a combined [Ruleset] from a list of mods contained in [parameters]. */
    Ruleset getComplexRuleset(const logic::map::MapParameters& parameters) const;

    /** Complete-type template helper directly inspecting `parameters.mods` and `parameters.baseRuleset`. */
    template <typename MapParamsT>
    Ruleset getComplexRulesetFromMapParameters(const MapParamsT& parameters) const {
        return getComplexRuleset(parameters.mods, parameters.baseRuleset);
    }

    /** Creates a combined [Ruleset] from a list of mods contained in [parameters]. */
    Ruleset getComplexRuleset(const metadata::GameParameters& parameters) const;

    /**
     * Creates a combined [Ruleset] from a list of [mods].
     * If no base ruleset is passed in [optionalBaseRuleset] (or it does not exist / is not a base
     * ruleset), the Vanilla ruleset is used automatically. Any mods in [mods] marked as base
     * rulesets or absent from the cache are ignored.
     */
    Ruleset getComplexRuleset(
        const gdx::OrderedSet<std::string>& mods,
        const std::optional<std::string>& optionalBaseRuleset = std::nullopt) const;

    /**
     * Creates a combined [Ruleset] from [baseRuleset] and [extensionRulesets]
     * (which should contain only non-base rulesets).
     */
    Ruleset getComplexRuleset(const Ruleset& baseRuleset,
                              const std::vector<const Ruleset*>& extensionRulesets) const;

    /** Value-vector convenience overload for [extensionRulesets]. */
    Ruleset getComplexRuleset(const Ruleset& baseRuleset,
                              const std::vector<Ruleset>& extensionRulesets) const;

    /**
     * Runs [Ruleset::getErrorList] on a temporary combined ruleset assembled for [mods]
     * and optional [baseRuleset].
     * Mirrors `fun checkCombinedModLinks(mods, baseRuleset, tryFixUnknownUniques)`.
     */
    std::pair<std::optional<Ruleset>, Ruleset::ErrorList> checkCombinedModLinks(
        const gdx::OrderedSet<std::string>& mods,
        const std::optional<std::string>& baseRuleset = std::nullopt,
        bool tryFixUnknownUniques = false) const;

    nlohmann::json toJson() const;
    void fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static gdx::FileHandle getBuiltinRulesetFileHandle(metadata::BaseRuleset ruleset,
                                                       bool consoleMode);

    static std::optional<Ruleset> loadSingleRuleset(const gdx::FileHandle& modFolder,
                                                    std::vector<std::string>& errorLines,
                                                    std::mutex* errorLinesMutex = nullptr);

    static void collectCauseMessages(const std::exception& ex,
                                     std::vector<std::string>& causeMessages);
};

// nlohmann::json ADL serialization hooks for RulesetCache.
void to_json(nlohmann::json& j, const RulesetCache& cache);
void from_json(const nlohmann::json& j, RulesetCache& cache);

} // namespace unciv::models::ruleset
