#include "unciv/models/ruleset/validation/UniqueAutoUpdater.hpp"

#include "unciv/models/ruleset/unique/UniqueFlag.hpp"
#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/validation/Suppression.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::models::ruleset::validation {

namespace {

std::mutex& uniqueAutoUpdaterHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UniqueAutoUpdater::RuntimeHooks& uniqueAutoUpdaterHooksSlot() {
    static UniqueAutoUpdater::RuntimeHooks hooks;
    return hooks;
}

UniqueAutoUpdater::RuntimeHooks currentUniqueAutoUpdaterHooks() {
    std::lock_guard<std::mutex> lock(uniqueAutoUpdaterHooksMutex());
    return uniqueAutoUpdaterHooksSlot();
}

std::optional<gdx::FileHandle> resolveFolderLocation(
    const UniqueAutoUpdater::RuntimeHooks& hooks,
    const Ruleset& mod) {
    if (hooks.getRulesetFolderLocation) {
        return hooks.getRulesetFolderLocation(mod);
    }
    const auto suppHooks = Suppression::getRuntimeHooks();
    if (suppHooks.getRulesetFolderLocation) {
        return suppHooks.getRulesetFolderLocation(mod);
    }
    return std::nullopt;
}

const ModOptions* resolveModOptions(const UniqueAutoUpdater::RuntimeHooks& hooks,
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

template <typename MapT>
void applyReplacementsToFolder(const gdx::FileHandle& modFolder,
                               const MapT& replaceableUniques,
                               const std::vector<std::string>& filesToReplace) {
    const gdx::FileHandle jsonFolder = modFolder.child("jsons");
    for (const std::string& fileName : filesToReplace) {
        const gdx::FileHandle file = jsonFolder.child(fileName);
        if (!file.exists() || file.isDirectory()) {
            continue;
        }
        std::string newFileText = file.readString();
        for (const auto& [original, replacement] : replaceableUniques) {
            newFileText =
                gdx::str::replaceAll(newFileText, "\"" + original + "\"", "\"" + replacement + "\"");
            newFileText = gdx::str::replaceAll(
                newFileText, "<" + original + ">", "<" + replacement + ">"); // For modifiers
        }
        file.writeString(newFileText, false);
    }
}

bool shouldReportParamSeverity(unique::UniqueParameterErrorSeverity severity,
                               bool reportRulesetSpecificErrors) noexcept {
    if (reportRulesetSpecificErrors) {
        return true;
    }
    return severity != unique::UniqueParameterErrorSeverity::RulesetSpecific;
}

void checkParameterComplianceFallback(const unique::Unique& candidate,
                                      const std::string& prefix,
                                      const Ruleset& rulesetForValidation,
                                      bool reportRulesetSpecificErrors,
                                      RulesetErrorList& outErrors) {
    if (!candidate.type.has_value()) {
        return;
    }
    const auto& paramTypeMap = unique::UniqueParameterTypeUtil::parameterTypeMap(*candidate.type);
    if (paramTypeMap.size() != candidate.params.size()) {
        outErrors.add(prefix + " has mismatched parameter count", RulesetErrorSeverity::Error);
        return;
    }

    for (std::size_t i = 0; i < candidate.params.size(); ++i) {
        const auto& acceptableTypes = paramTypeMap[i];
        if (acceptableTypes.empty()) {
            continue;
        }

        bool matched = false;
        std::optional<unique::UniqueParameterErrorSeverity> leastSevere;
        for (unique::UniqueParameterType paramType : acceptableTypes) {
            const auto errSeverity = unique::UniqueParameterTypeUtil::getErrorSeverity(
                paramType, candidate.params[i], rulesetForValidation);
            if (!errSeverity.has_value()) {
                matched = true;
                break;
            }
            if (!leastSevere.has_value() ||
                static_cast<int>(*errSeverity) < static_cast<int>(*leastSevere)) {
                leastSevere = *errSeverity;
            }
        }
        if (matched || !leastSevere.has_value()) {
            continue;
        }
        if (!shouldReportParamSeverity(*leastSevere, reportRulesetSpecificErrors)) {
            continue;
        }

        std::string acceptedNames;
        for (std::size_t k = 0; k < acceptableTypes.size(); ++k) {
            if (k > 0) {
                acceptedNames += " or ";
            }
            acceptedNames += unique::UniqueParameterTypeUtil::parameterName(acceptableTypes[k]);
        }

        const RulesetErrorSeverity mappedSeverity =
            unique::UniqueTypeUtil::getRulesetErrorSeverity<RulesetErrorSeverity>(*leastSevere);
        outErrors.add(
            prefix + " contains parameter \"" + candidate.params[i] +
                "\", which does not fit parameter type " + acceptedNames + " !",
            mappedSeverity, nullptr, &candidate);
    }
}

// Standalone fallback mirroring UniqueValidator.checkUnique when UniqueValidator hook is unset.
RulesetErrorList validateReplacementUniqueFallback(const Ruleset& rulesetForValidation,
                                                   const unique::Unique& replacementUnique,
                                                   bool reportRulesetSpecificErrors) {
    const auto uniqueHooks = unique::Unique::getRuntimeHooks();
    if (uniqueHooks.hasNoValidationErrors) {
        if (uniqueHooks.hasNoValidationErrors(rulesetForValidation, replacementUnique)) {
            return RulesetErrorList(&rulesetForValidation);
        }
        return RulesetErrorList::of(
            "The unique \"" + replacementUnique.text + "\" failed validation.",
            RulesetErrorSeverity::Warning, &rulesetForValidation, nullptr, &replacementUnique);
    }

    RulesetErrorList errors(&rulesetForValidation);
    const std::string prefix = "The unique \"" + replacementUnique.text + "\"";

    if (!replacementUnique.type.has_value()) {
        if (replacementUnique.deprecatedType.has_value() && reportRulesetSpecificErrors) {
            errors.add(prefix + " is deprecated.", RulesetErrorSeverity::ErrorOptionsOnly, nullptr,
                       &replacementUnique);
            return errors;
        }
        if (const auto syntaxProblem = translations::validateConditionals(replacementUnique.text);
            syntaxProblem.has_value()) {
            errors.add(prefix + " contains " + *syntaxProblem + "!", RulesetErrorSeverity::Warning,
                       nullptr, &replacementUnique);
            return errors;
        }
        const bool filteringAllowed =
            replacementUnique.modifiers.empty() && replacementUnique.params.empty() &&
            !reportRulesetSpecificErrors;
        if (!filteringAllowed) {
            errors.add(
                prefix + " not found in Unciv's unique types, and is not used as a filtering unique.",
                replacementUnique.params.empty() ? RulesetErrorSeverity::OK
                                                 : RulesetErrorSeverity::Warning,
                nullptr, &replacementUnique);
        }
        return errors;
    }

    checkParameterComplianceFallback(replacementUnique, prefix, rulesetForValidation,
                                     reportRulesetSpecificErrors, errors);

    for (const unique::Unique& modifier : replacementUnique.modifiers) {
        const bool isMetaModifier =
            modifier.type.has_value() &&
            unique::UniqueTypeUtil::canAcceptUniqueTarget(*modifier.type,
                                                          unique::UniqueTarget::MetaModifier);
        if (replacementUnique.hasFlag(unique::UniqueFlag::NoConditionals) && !isMetaModifier) {
            errors.add(prefix + " contains the conditional \"" + modifier.text +
                           "\", but the unique does not accept conditionals!",
                       RulesetErrorSeverity::Error, nullptr, &replacementUnique);
            continue;
        }
        if (!modifier.type.has_value()) {
            errors.add(prefix + " contains the conditional \"" + modifier.text +
                           "\", which is of an unknown type!",
                       RulesetErrorSeverity::Warning, nullptr, &replacementUnique);
            continue;
        }

        const auto& modTargets = unique::UniqueTypeUtil::targetTypes(*modifier.type);
        bool hasAnyModifierTarget = false;
        bool hasAcceptableTarget = false;
        for (unique::UniqueTarget target : modTargets) {
            if (unique::UniqueTargetUtil::modifierType(target) != unique::ModifierType::None) {
                hasAnyModifierTarget = true;
            }
            if (unique::UniqueTargetUtil::isAcceptableModifierFor(target, replacementUnique)) {
                hasAcceptableTarget = true;
            }
        }
        if (!hasAnyModifierTarget) {
            errors.add(prefix + " contains the modifier \"" + modifier.text +
                           "\", which is a Unique that is not a modifier.",
                       RulesetErrorSeverity::Warning, nullptr, &replacementUnique);
        }
        if (!hasAcceptableTarget) {
            errors.add(prefix + " contains the modifier \"" + modifier.text +
                           "\", which is not an acceptable modifier for this unique.",
                       RulesetErrorSeverity::Warning, nullptr, &replacementUnique);
        }

        checkParameterComplianceFallback(
            modifier, prefix + " contains modifier \"" + modifier.text + "\". This",
            rulesetForValidation, reportRulesetSpecificErrors, errors);

        if (const auto modDep = modifier.getDeprecationAnnotation(); modDep.has_value()) {
            const RulesetErrorSeverity depSev =
                modDep->level == unique::DeprecationLevel::Warning
                    ? RulesetErrorSeverity::WarningOptionsOnly
                    : RulesetErrorSeverity::ErrorOptionsOnly;
            errors.add(prefix + " contains modifier \"" + modifier.text + "\" which is deprecated " +
                           modDep->message,
                       depSev, nullptr, &modifier);
        }
    }

    if (const auto syntaxProblem = translations::validateConditionals(replacementUnique.text);
        syntaxProblem.has_value()) {
        errors.add(prefix + " contains " + *syntaxProblem + " and may break translations.",
                   RulesetErrorSeverity::WarningOptionsOnly, nullptr, &replacementUnique);
    }

    if (reportRulesetSpecificErrors) {
        if (const auto dep = replacementUnique.getDeprecationAnnotation(); dep.has_value()) {
            const RulesetErrorSeverity depSev =
                dep->level == unique::DeprecationLevel::Warning
                    ? RulesetErrorSeverity::WarningOptionsOnly
                    : RulesetErrorSeverity::ErrorOptionsOnly;
            errors.add(prefix + " is deprecated " + dep->message, depSev, nullptr,
                       &replacementUnique);
        }
    }

    return errors;
}

} // namespace

void UniqueAutoUpdater::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(uniqueAutoUpdaterHooksMutex());
    uniqueAutoUpdaterHooksSlot() = std::move(hooks);
}

UniqueAutoUpdater::RuntimeHooks UniqueAutoUpdater::getRuntimeHooks() {
    return currentUniqueAutoUpdaterHooks();
}

void UniqueAutoUpdater::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(uniqueAutoUpdaterHooksMutex());
    uniqueAutoUpdaterHooksSlot() = RuntimeHooks{};
}

const std::vector<std::string>& UniqueAutoUpdater::defaultRulesetFilenames() {
    static const std::vector<std::string> kFilenames = {
        "Beliefs.json",
        "Buildings.json",
        "Eras.json",
        "Religions.json",
        "Nations.json",
        "Policies.json",
        "Techs.json",
        "Terrains.json",
        "Tutorials.json",
        "TileImprovements.json",
        "TileResources.json",
        "Specialists.json",
        "Units.json",
        "UnitPromotions.json",
        "UnitNameGroups.json",
        "UnitTypes.json",
        "VictoryTypes.json",
        "CityStateTypes.json",
        "Personalities.json",
        "Events.json",
        "GlobalUniques.json",
        "ModOptions.json",
        "Speeds.json",
        "Difficulties.json",
        "Quests.json",
        "Ruins.json"
    };
    return kFilenames;
}

void UniqueAutoUpdater::autoupdateUniques(const Ruleset& mod) {
    autoupdateUniques(mod, getDeprecatedReplaceableUniques(mod, mod));
}

void UniqueAutoUpdater::autoupdateUniques(
    const Ruleset& mod,
    const gdx::OrderedMap<std::string, std::string>& replaceableUniques) {
    const auto hooks = currentUniqueAutoUpdaterHooks();
    const std::optional<gdx::FileHandle> folderLocation = resolveFolderLocation(hooks, mod);
    if (!folderLocation.has_value()) {
        throw std::runtime_error("UniqueAutoUpdater::autoupdateUniques requires mod.folderLocation");
    }
    const std::vector<std::string> filesToReplace =
        hooks.getRulesetFilenames ? hooks.getRulesetFilenames() : defaultRulesetFilenames();
    applyReplacementsToFolder(*folderLocation, replaceableUniques, filesToReplace);
}

void UniqueAutoUpdater::autoupdateUniques(
    const Ruleset& mod,
    const std::unordered_map<std::string, std::string>& replaceableUniques) {
    const auto hooks = currentUniqueAutoUpdaterHooks();
    const std::optional<gdx::FileHandle> folderLocation = resolveFolderLocation(hooks, mod);
    if (!folderLocation.has_value()) {
        throw std::runtime_error("UniqueAutoUpdater::autoupdateUniques requires mod.folderLocation");
    }
    const std::vector<std::string> filesToReplace =
        hooks.getRulesetFilenames ? hooks.getRulesetFilenames() : defaultRulesetFilenames();
    applyReplacementsToFolder(*folderLocation, replaceableUniques, filesToReplace);
}

void UniqueAutoUpdater::autoupdateUniquesInFolder(
    const gdx::FileHandle& modFolder,
    const gdx::OrderedMap<std::string, std::string>& replaceableUniques) {
    const auto hooks = currentUniqueAutoUpdaterHooks();
    const std::vector<std::string> filesToReplace =
        hooks.getRulesetFilenames ? hooks.getRulesetFilenames() : defaultRulesetFilenames();
    applyReplacementsToFolder(modFolder, replaceableUniques, filesToReplace);
}

void UniqueAutoUpdater::autoupdateUniquesInFolder(
    const gdx::FileHandle& modFolder,
    const std::unordered_map<std::string, std::string>& replaceableUniques) {
    const auto hooks = currentUniqueAutoUpdaterHooks();
    const std::vector<std::string> filesToReplace =
        hooks.getRulesetFilenames ? hooks.getRulesetFilenames() : defaultRulesetFilenames();
    applyReplacementsToFolder(modFolder, replaceableUniques, filesToReplace);
}

gdx::OrderedMap<std::string, std::string> UniqueAutoUpdater::getDeprecatedReplaceableUniques(
    const Ruleset& mod,
    const Ruleset& rulesetForValidation) {
    const auto hooks = currentUniqueAutoUpdaterHooks();
    const std::vector<unique::Unique> allUniques =
        hooks.getAllUniques ? hooks.getAllUniques(mod) : std::vector<unique::Unique>{};
    const ModOptions* validationModOptions = resolveModOptions(hooks, rulesetForValidation);
    const bool reportRulesetSpecificErrors =
        validationModOptions != nullptr && validationModOptions->isBaseRuleset;

    auto replacementResolver = [&mod](const unique::Unique& deprecatedUnique) -> std::string {
        return deprecatedUnique.getReplacementText(mod);
    };

    auto validatorFn = [&hooks, &rulesetForValidation](
                           const unique::Unique& replacementUnique,
                           bool reportSpecific) -> RulesetErrorList {
        if (hooks.checkReplacementUnique) {
            return hooks.checkReplacementUnique(rulesetForValidation, replacementUnique,
                                                reportSpecific);
        }
        return validateReplacementUniqueFallback(rulesetForValidation, replacementUnique,
                                                 reportSpecific);
    };

    return getDeprecatedReplaceableUniques(allUniques, replacementResolver, validatorFn,
                                           reportRulesetSpecificErrors);
}

gdx::OrderedMap<std::string, std::string> UniqueAutoUpdater::getDeprecatedReplaceableUniques(
    const std::vector<unique::Unique>& allUniques,
    const std::function<std::string(const unique::Unique&)>& replacementTextResolver,
    const std::function<RulesetErrorList(const unique::Unique&, bool)>& uniqueValidatorFn,
    bool reportRulesetSpecificErrors) {
    std::unordered_set<std::string> allDeprecatedUniques;
    gdx::OrderedMap<std::string, std::string> deprecatedUniquesToReplacementText;

    std::vector<const unique::Unique*> candidates;
    for (const unique::Unique& unique : allUniques) {
        if (unique.getDeprecationAnnotation().has_value()) {
            candidates.push_back(&unique);
        }
    }
    for (const unique::Unique& unique : allUniques) {
        for (const unique::Unique& modifier : unique.modifiers) {
            if (modifier.getDeprecationAnnotation().has_value()) {
                candidates.push_back(&modifier);
            }
        }
    }

    for (const unique::Unique* deprecatedUnique : candidates) {
        if (allDeprecatedUniques.contains(deprecatedUnique->text)) {
            continue;
        }
        allDeprecatedUniques.insert(deprecatedUnique->text);

        std::string uniqueReplacementText = replacementTextResolver(*deprecatedUnique);
        while (unique::Unique(uniqueReplacementText).getDeprecationAnnotation().has_value()) {
            std::string nextReplacement =
                replacementTextResolver(unique::Unique(uniqueReplacementText));
            if (nextReplacement == uniqueReplacementText) {
                break;
            }
            uniqueReplacementText = std::move(nextReplacement);
        }

        for (const unique::Unique& conditional : deprecatedUnique->modifiers) {
            uniqueReplacementText += " <" + conditional.text + ">";
        }
        const unique::Unique replacementUnique(uniqueReplacementText);

        const RulesetErrorList modErrors =
            uniqueValidatorFn ? uniqueValidatorFn(replacementUnique, reportRulesetSpecificErrors)
                              : RulesetErrorList();
        for (const RulesetError& error : modErrors) {
            utils::Log::error("ModError: %s - %s", error.text, error.errorSeverityToReport);
        }
        if (modErrors.isNotEmpty()) {
            continue; // errors means no autoreplace
        }

        deprecatedUniquesToReplacementText[deprecatedUnique->text] = uniqueReplacementText;
        utils::Log::debug("Replace \"%s\" with \"%s\"", deprecatedUnique->text,
                          uniqueReplacementText);
    }

    return deprecatedUniquesToReplacementText;
}

} // namespace unciv::models::ruleset::validation
