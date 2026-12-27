#include "unciv/models/ruleset/validation/ModCompatibility.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"
#include "unciv/models/ruleset/validation/Suppression.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::models::ruleset::validation {

namespace {

std::mutex& modCompatibilityHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ModCompatibility::RuntimeHooks& modCompatibilityHooksSlot() {
    static ModCompatibility::RuntimeHooks hooks;
    return hooks;
}

ModCompatibility::RuntimeHooks currentModCompatibilityHooks() {
    std::lock_guard<std::mutex> lock(modCompatibilityHooksMutex());
    return modCompatibilityHooksSlot();
}

const ModOptions* resolveModOptions(const ModCompatibility::RuntimeHooks& hooks,
                                    const Ruleset& ruleset) {
    if (hooks.getRulesetModOptions) {
        return hooks.getRulesetModOptions(ruleset);
    }
    const auto errHooks = RulesetErrorList::getRuntimeHooks();
    if (errHooks.getRulesetModOptions) {
        return errHooks.getRulesetModOptions(ruleset);
    }
    return nullptr;
}

std::optional<gdx::FileHandle> resolveFolderLocation(const ModCompatibility::RuntimeHooks& hooks,
                                                     const Ruleset& ruleset) {
    if (hooks.getRulesetFolderLocation) {
        return hooks.getRulesetFolderLocation(ruleset);
    }
    const auto suppHooks = Suppression::getRuntimeHooks();
    if (suppHooks.getRulesetFolderLocation) {
        return suppHooks.getRulesetFolderLocation(ruleset);
    }
    return std::nullopt;
}

std::string resolveRulesetName(const ModCompatibility::RuntimeHooks& hooks,
                               const Ruleset& ruleset) {
    if (hooks.getRulesetName) {
        return hooks.getRulesetName(ruleset);
    }
    return "";
}

bool isSubFolderNotEmpty(const gdx::FileHandle& modFolder, const std::string& name) {
    const gdx::FileHandle file = modFolder.child(name);
    if (!file.exists()) {
        return false;
    }
    if (!file.isDirectory()) {
        return false;
    }
    return !file.list().empty();
}

} // namespace

void ModCompatibility::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(modCompatibilityHooksMutex());
    modCompatibilityHooksSlot() = std::move(hooks);
}

ModCompatibility::RuntimeHooks ModCompatibility::getRuntimeHooks() {
    return currentModCompatibilityHooks();
}

void ModCompatibility::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(modCompatibilityHooksMutex());
    modCompatibilityHooksSlot() = RuntimeHooks{};
}

void ModCompatibility::registerConditionalsHooks() {
    auto condHooks = unique::Conditionals::getRuntimeHooks();
    condHooks.modNameFilter = [](std::string_view modName, std::string_view filter) {
        return ModCompatibility::modNameFilter(modName, filter);
    };
    unique::Conditionals::setRuntimeHooks(std::move(condHooks));
}

std::optional<bool> ModCompatibility::isAudioVisualDeclared(const ModOptions* modOptions) {
    if (modOptions == nullptr) {
        return std::nullopt;
    }
    if (modOptions->hasUnique(unique::UniqueType::ModIsAudioVisualOnly)) {
        return true;
    }
    if (modOptions->hasUnique(unique::UniqueType::ModIsAudioVisual)) {
        return true;
    }
    if (modOptions->hasUnique(unique::UniqueType::ModIsNotAudioVisual)) {
        return false;
    }
    return std::nullopt;
}

// If there is media (audio folders or any atlas), show the PAV choice.
bool ModCompatibility::isAudioVisualGuessed(const std::optional<gdx::FileHandle>& folderLocation) {
    if (!folderLocation.has_value()) {
        return false; // Also catches isBuiltin
    }
    const gdx::FileHandle& folder = *folderLocation;
    if (isSubFolderNotEmpty(folder, "music")) {
        return true;
    }
    if (isSubFolderNotEmpty(folder, "sounds")) {
        return true;
    }
    if (isSubFolderNotEmpty(folder, "voices")) {
        return true;
    }
    return !folder.list("atlas").empty();
}

bool ModCompatibility::isAudioVisualMod(const Ruleset& mod) {
    const auto hooks = currentModCompatibilityHooks();
    const ModOptions* modOptions = resolveModOptions(hooks, mod);
    if (const std::optional<bool> declared = isAudioVisualDeclared(modOptions);
        declared.has_value()) {
        return *declared;
    }
    return isAudioVisualGuessed(resolveFolderLocation(hooks, mod));
}

bool ModCompatibility::isAudioVisualMod(const ModDescriptor& mod) {
    if (const std::optional<bool> declared = isAudioVisualDeclared(mod.modOptions);
        declared.has_value()) {
        return *declared;
    }
    return isAudioVisualGuessed(mod.folderLocation);
}

bool ModCompatibility::isExtensionMod(const Ruleset& mod) {
    const auto hooks = currentModCompatibilityHooks();
    const ModOptions* modOptions = resolveModOptions(hooks, mod);
    const std::string modName = resolveRulesetName(hooks, mod);
    return isExtensionMod(ModDescriptor{modName, modOptions, std::nullopt});
}

bool ModCompatibility::isExtensionMod(const ModDescriptor& mod) {
    if (mod.modOptions == nullptr) {
        return false;
    }
    return !mod.modOptions->isBaseRuleset &&
           !gdx::str::isBlank(mod.name) &&
           !mod.modOptions->hasUnique(unique::UniqueType::ModIsAudioVisualOnly);
}

bool ModCompatibility::isConstantsOnly(const Ruleset& mod) {
    const auto hooks = currentModCompatibilityHooks();
    return isConstantsOnly(ModDescriptor{"", nullptr, resolveFolderLocation(hooks, mod)});
}

bool ModCompatibility::isConstantsOnly(const ModDescriptor& mod) {
    if (!mod.folderLocation.has_value()) {
        return false;
    }
    const gdx::FileHandle& folder = *mod.folderLocation;
    if (!folder.list("atlas").empty()) {
        return false;
    }
    const gdx::FileHandle jsonFolder = folder.child("jsons");
    if (!jsonFolder.exists() || !jsonFolder.isDirectory()) {
        return false;
    }
    const std::vector<gdx::FileHandle> children = jsonFolder.list();
    return children.size() == 1 && children[0].name() == "ModOptions.json";
}

bool ModCompatibility::modNameFilter(std::string_view modName, std::string_view filter) {
    if (modName == filter) {
        return true;
    }
    if (filter.size() < 3 || filter.front() != '*' || filter.back() != '*') {
        return false;
    }
    const std::string partialName = gdx::str::toLower(filter.substr(1, filter.size() - 2));
    return gdx::str::toLower(modName).find(partialName) != std::string::npos;
}

bool ModCompatibility::isIncompatibleWith(const ModOptions* modOptions,
                                          std::string_view otherModName) {
    if (modOptions == nullptr) {
        return false;
    }
    for (const unique::Unique* unique :
         modOptions->getMatchingUniques(unique::UniqueType::ModIncompatibleWith)) {
        if (unique != nullptr && !unique->params.empty() &&
            modNameFilter(otherModName, unique->params[0])) {
            return true;
        }
    }
    return false;
}

bool ModCompatibility::isIncompatible(const ModOptions* modOptions,
                                      std::string_view modName,
                                      const ModOptions* otherModOptions,
                                      std::string_view otherModName) {
    return isIncompatibleWith(modOptions, otherModName) ||
           isIncompatibleWith(otherModOptions, modName);
}

bool ModCompatibility::meetsBaseRequirements(const Ruleset& mod, const Ruleset& baseRuleset) {
    const auto hooks = currentModCompatibilityHooks();
    const ModOptions* modOptions = resolveModOptions(hooks, mod);
    const ModOptions* baseOptions = resolveModOptions(hooks, baseRuleset);
    const std::string modName = resolveRulesetName(hooks, mod);
    const std::string baseName = resolveRulesetName(hooks, baseRuleset);

    if (isIncompatible(modOptions, modName, baseOptions, baseName)) {
        return false;
    }

    std::vector<std::string> allOtherExtensionModNames;
    if (hooks.getCachedRulesets) {
        for (const Ruleset* other : hooks.getCachedRulesets()) {
            if (other == nullptr || other == &mod) {
                continue;
            }
            const ModOptions* otherOptions = resolveModOptions(hooks, *other);
            const std::string otherName = resolveRulesetName(hooks, *other);
            if (otherOptions != nullptr && !otherOptions->isBaseRuleset && !otherName.empty()) {
                allOtherExtensionModNames.push_back(otherName);
            }
        }
    }

    if (modOptions == nullptr) {
        return true;
    }

    for (const unique::Unique* unique :
         modOptions->getMatchingUniques(unique::UniqueType::ModRequires)) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        const std::string& filter = unique->params[0];
        if (modNameFilter(baseName, filter)) {
            continue;
        }
        const bool anyOtherMatches = std::any_of(
            allOtherExtensionModNames.begin(), allOtherExtensionModNames.end(),
            [&](const std::string& otherName) { return modNameFilter(otherName, filter); });
        if (!anyOtherMatches) {
            return false;
        }
    }
    return true;
}

bool ModCompatibility::meetsBaseRequirements(
    const ModDescriptor& mod,
    const ModDescriptor& baseRuleset,
    const std::vector<const ModDescriptor*>& cachedMods) {
    if (isIncompatible(mod.modOptions, mod.name, baseRuleset.modOptions, baseRuleset.name)) {
        return false;
    }

    std::vector<std::string> allOtherExtensionModNames;
    for (const ModDescriptor* other : cachedMods) {
        if (other == nullptr || other == &mod) {
            continue;
        }
        if (other->modOptions != nullptr && !other->modOptions->isBaseRuleset &&
            !other->name.empty()) {
            allOtherExtensionModNames.push_back(other->name);
        }
    }

    if (mod.modOptions == nullptr) {
        return true;
    }

    for (const unique::Unique* unique :
         mod.modOptions->getMatchingUniques(unique::UniqueType::ModRequires)) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        const std::string& filter = unique->params[0];
        if (modNameFilter(baseRuleset.name, filter)) {
            continue;
        }
        const bool anyOtherMatches = std::any_of(
            allOtherExtensionModNames.begin(), allOtherExtensionModNames.end(),
            [&](const std::string& otherName) { return modNameFilter(otherName, filter); });
        if (!anyOtherMatches) {
            return false;
        }
    }
    return true;
}

bool ModCompatibility::meetsAllRequirements(
    const Ruleset& mod,
    const Ruleset& baseRuleset,
    const std::vector<const Ruleset*>& selectedExtensionMods) {
    const auto hooks = currentModCompatibilityHooks();
    const ModOptions* modOptions = resolveModOptions(hooks, mod);
    const std::string modName = resolveRulesetName(hooks, mod);
    const std::string baseName = resolveRulesetName(hooks, baseRuleset);

    struct SelectedEntry {
        const ModOptions* modOptions = nullptr;
        std::string name;
    };

    std::vector<SelectedEntry> otherSelectedExtensionMods;
    otherSelectedExtensionMods.reserve(selectedExtensionMods.size());
    for (const Ruleset* other : selectedExtensionMods) {
        if (other == nullptr || other == &mod) {
            continue;
        }
        otherSelectedExtensionMods.push_back(
            SelectedEntry{resolveModOptions(hooks, *other), resolveRulesetName(hooks, *other)});
    }

    for (const SelectedEntry& other : otherSelectedExtensionMods) {
        if (isIncompatible(modOptions, modName, other.modOptions, other.name)) {
            return false;
        }
    }

    if (modOptions == nullptr) {
        return true;
    }

    for (const unique::Unique* unique :
         modOptions->getMatchingUniques(unique::UniqueType::ModRequires)) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        const std::string& filter = unique->params[0];
        if (modNameFilter(baseName, filter)) {
            continue;
        }
        const bool anyOtherMatches = std::any_of(
            otherSelectedExtensionMods.begin(), otherSelectedExtensionMods.end(),
            [&](const SelectedEntry& other) { return modNameFilter(other.name, filter); });
        if (!anyOtherMatches) {
            return false;
        }
    }
    return true;
}

bool ModCompatibility::meetsAllRequirements(
    const ModDescriptor& mod,
    const ModDescriptor& baseRuleset,
    const std::vector<const ModDescriptor*>& selectedExtensionMods) {
    std::vector<const ModDescriptor*> otherSelectedExtensionMods;
    otherSelectedExtensionMods.reserve(selectedExtensionMods.size());
    for (const ModDescriptor* other : selectedExtensionMods) {
        if (other == nullptr || other == &mod) {
            continue;
        }
        otherSelectedExtensionMods.push_back(other);
    }

    for (const ModDescriptor* other : otherSelectedExtensionMods) {
        if (isIncompatible(mod.modOptions, mod.name, other->modOptions, other->name)) {
            return false;
        }
    }

    if (mod.modOptions == nullptr) {
        return true;
    }

    for (const unique::Unique* unique :
         mod.modOptions->getMatchingUniques(unique::UniqueType::ModRequires)) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        const std::string& filter = unique->params[0];
        if (modNameFilter(baseRuleset.name, filter)) {
            continue;
        }
        const bool anyOtherMatches = std::any_of(
            otherSelectedExtensionMods.begin(), otherSelectedExtensionMods.end(),
            [&](const ModDescriptor* other) { return modNameFilter(other->name, filter); });
        if (!anyOtherMatches) {
            return false;
        }
    }
    return true;
}

} // namespace unciv::models::ruleset::validation
