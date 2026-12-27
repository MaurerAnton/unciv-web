#pragma once

#include "gdx/FilesAndNet.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"

#include <concepts>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace unciv::models::ruleset::validation {

/**
 * Helper collection dealing with declarative Mod compatibility.
 *
 * Implements:
 * - `UniqueType::ModRequires`
 * - `UniqueType::ModIncompatibleWith`
 * - `UniqueType::ModIsAudioVisual`
 * - `UniqueType::ModIsNotAudioVisual`
 * - `UniqueType::ModIsAudioVisualOnly`
 *
 * Methods:
 * - `meetsBaseRequirements` - to build a checkbox list of Extension mods
 * - `meetsAllRequirements` - to see if a mod is allowed in the context of a complete mod selection
 *
 * Mirrors `com.unciv.models.ruleset.validation.ModCompatibility` 1:1.
 */
class ModCompatibility {
public:
    /**
     * Optional runtime callbacks decoupling `ModCompatibility` from complete definitions
     * of `Ruleset` and `RulesetCache`.
     *
     * Callbacks overlapping with `RulesetErrorList::RuntimeHooks` or `Suppression::RuntimeHooks`
     * automatically fall back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `ruleset.name`. */
        std::function<std::string(const Ruleset& ruleset)> getRulesetName;

        /** Mirrors `ruleset.modOptions`. */
        std::function<const ModOptions*(const Ruleset& ruleset)> getRulesetModOptions;

        /** Mirrors `ruleset.folderLocation`. */
        std::function<std::optional<gdx::FileHandle>(const Ruleset& ruleset)>
            getRulesetFolderLocation;

        /** Mirrors `RulesetCache.values`. */
        std::function<std::vector<const Ruleset*>()> getCachedRulesets;
    };

    /**
     * Standalone view of a mod's compatibility metadata for direct testing without
     * requiring a complete `Ruleset` instance or registered hooks.
     */
    struct ModDescriptor {
        std::string name;
        const ModOptions* modOptions = nullptr;
        std::optional<gdx::FileHandle> folderLocation;
    };

    /**
     * Should the "Permanent Audiovisual Mod" checkbox be shown for [mod]?
     *
     * Note: The guessing part may potentially be deprecated and removed once modders
     * complete declarative coverage.
     */
    static bool isAudioVisualMod(const Ruleset& mod);
    static bool isAudioVisualMod(const ModDescriptor& mod);

    /** Returns true iff [mod] is a non-base, named, non-audiovisual-only extension mod. */
    static bool isExtensionMod(const Ruleset& mod);
    static bool isExtensionMod(const ModDescriptor& mod);

    /**
     * Returns true iff [mod] has a folder with no `.atlas` files and whose `jsons/`
     * directory contains only `ModOptions.json`.
     */
    static bool isConstantsOnly(const Ruleset& mod);
    static bool isConstantsOnly(const ModDescriptor& mod);

    /**
     * Matches [modName] against [filter]: either exact match or case-insensitive
     * `*substring*` match when `filter.size() >= 3`.
     */
    static bool modNameFilter(std::string_view modName, std::string_view filter);

    /**
     * Implement `UniqueType::ModRequires` and `UniqueType::ModIncompatibleWith`
     * for selecting extension mods to show - after a [baseRuleset] was chosen.
     *
     * - Extension mod is incompatible with [baseRuleset] -> false
     * - Extension mod has no ModRequires unique -> true
     * - For each ModRequires: not ([baseRuleset] meets filter OR any other cached extension mod meets filter) -> false
     * - All ModRequires tested -> true
     */
    static bool meetsBaseRequirements(const Ruleset& mod, const Ruleset& baseRuleset);
    static bool meetsBaseRequirements(const ModDescriptor& mod,
                                      const ModDescriptor& baseRuleset,
                                      const std::vector<const ModDescriptor*>& cachedMods);

    /**
     * Implement `UniqueType::ModRequires` and `UniqueType::ModIncompatibleWith`
     * for enabling shown extension mods depending on other extension choices.
     *
     * @param selectedExtensionMods all active mods for the compatibility tests; including
     *        the testee [mod] itself is allowed and will be ignored.
     *
     * - No need to test: Extension mod is incompatible with [baseRuleset] (expected excluded by `meetsBaseRequirements`)
     * - Extension mod is incompatible with any other selected extension mod -> false
     * - Extension mod has no ModRequires unique -> true
     * - For each ModRequires: not ([baseRuleset] meets filter OR any other selected extension mod meets filter) -> false
     * - All ModRequires tested -> true
     */
    static bool meetsAllRequirements(
        const Ruleset& mod,
        const Ruleset& baseRuleset,
        const std::vector<const Ruleset*>& selectedExtensionMods);

    template <typename Range>
        requires (!std::is_same_v<std::remove_cvref_t<Range>, std::vector<const Ruleset*>>) &&
                 requires(const Range& r) {
                     r.begin();
                     r.end();
                 }
    static bool meetsAllRequirements(const Ruleset& mod,
                                     const Ruleset& baseRuleset,
                                     const Range& selectedExtensionMods) {
        std::vector<const Ruleset*> pointers;
        for (const auto& entry : selectedExtensionMods) {
            using EntryT = std::remove_cvref_t<decltype(entry)>;
            if constexpr (std::is_pointer_v<EntryT>) {
                if (entry != nullptr) {
                    pointers.push_back(entry);
                }
            } else if constexpr (requires { { entry.get() } -> std::convertible_to<const Ruleset*>; }) {
                if (const Ruleset* ptr = entry.get(); ptr != nullptr) {
                    pointers.push_back(ptr);
                }
            } else if constexpr (requires { { entry.get() } -> std::convertible_to<const Ruleset&>; }) {
                pointers.push_back(std::addressof(entry.get()));
            } else {
                pointers.push_back(std::addressof(entry));
            }
        }
        return meetsAllRequirements(mod, baseRuleset, pointers);
    }

    static bool meetsAllRequirements(
        const ModDescriptor& mod,
        const ModDescriptor& baseRuleset,
        const std::vector<const ModDescriptor*>& selectedExtensionMods);

    /**
     * Wires `ModCompatibility::modNameFilter` into `Conditionals::RuntimeHooks`
     * while preserving all other registered hooks.
     */
    static void registerConditionalsHooks();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static std::optional<bool> isAudioVisualDeclared(const ModOptions* modOptions);
    static bool isAudioVisualGuessed(const std::optional<gdx::FileHandle>& folderLocation);
    static bool isIncompatibleWith(const ModOptions* modOptions, std::string_view otherModName);
    static bool isIncompatible(const ModOptions* modOptions,
                               std::string_view modName,
                               const ModOptions* otherModOptions,
                               std::string_view otherModName);
};

} // namespace unciv::models::ruleset::validation
