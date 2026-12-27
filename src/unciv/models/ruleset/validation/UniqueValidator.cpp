#include "unciv/models/ruleset/validation/UniqueValidator.hpp"

#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Countables.hpp"
#include "unciv/models/ruleset/unique/UniqueFlag.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/expressions/Expressions.hpp"
#include "unciv/models/ruleset/unique/expressions/Parser.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/models/ruleset/validation/ModCompatibility.hpp"
#include "unciv/models/ruleset/validation/TextSimilarity.hpp"
#include "unciv/models/ruleset/validation/UniqueAutoUpdater.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace unciv::models::ruleset::validation {

namespace {

// UTF-8 encoding of U+27A1 RIGHTWARDS BLACK ARROW used in expression error marker ("HERE->").
constexpr const char* kExpressionErrorMarker = "HERE\xE2\x9E\xA1";

constexpr std::string_view kUppercaseAll = "All";
constexpr std::string_view kLowercaseAll = "all";

// MultiFilter constants mirroring com.unciv.logic.MultiFilter.
constexpr char kAndPrefixChar = '{';
constexpr std::string_view kAndSeparator = "} {";
constexpr char kAndSuffixChar = '}';
constexpr std::string_view kNotPrefix = "non-[";
constexpr char kNotSuffixChar = ']';

bool isAllKeyword(std::string_view value) noexcept {
    return value == kUppercaseAll || value == kLowercaseAll;
}

bool isMultiFilterAnd(std::string_view input) noexcept {
    return !input.empty() &&
           input.front() == kAndPrefixChar &&
           input.back() == kAndSuffixChar &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == kNotSuffixChar &&
           input.substr(0, kNotPrefix.size()) == kNotPrefix;
}

void collectAllSingleFilters(std::string_view input, std::vector<std::string>& out) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (pos <= inner.size()) {
            const std::size_t sep = inner.find(kAndSeparator, pos);
            if (sep == std::string_view::npos) {
                collectAllSingleFilters(inner.substr(pos), out);
                break;
            }
            collectAllSingleFilters(inner.substr(pos, sep - pos), out);
            pos = sep + kAndSeparator.size();
        }
        return;
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner =
            input.substr(kNotPrefix.size(), input.size() - kNotPrefix.size() - 1);
        collectAllSingleFilters(inner, out);
        return;
    }
    out.emplace_back(input);
}

std::vector<std::string> getAllSingleFilters(std::string_view input) {
    std::vector<std::string> result;
    collectAllSingleFilters(input, result);
    return result;
}

template <typename EntryT>
const auto* asConstPtr(const EntryT& entry) noexcept {
    using CleanT = std::remove_cvref_t<EntryT>;
    if constexpr (std::is_pointer_v<CleanT>) {
        return entry;
    } else if constexpr (requires { entry.get(); }) {
        return entry.get();
    } else {
        return std::addressof(entry);
    }
}

template <typename MapT>
auto mapFindPtr(const MapT& map, const std::string& key) {
    auto it = map.find(key);
    using ElemPtr = decltype(asConstPtr(it->second));
    if (it == map.end()) {
        return static_cast<ElemPtr>(nullptr);
    }
    return asConstPtr(it->second);
}

double getUniqueMisspellingThreshold() {
    return RulesetCache::instance().uniqueMisspellingThreshold;
}

bool isPerformanceHeavyConditional(unique::UniqueType type) noexcept {
    switch (type) {
        case unique::UniqueType::ConditionalNeighborTiles:
        case unique::UniqueType::ConditionalAdjacentTo:
        case unique::UniqueType::ConditionalNotAdjacentTo:
            return true;
        default:
            return false;
    }
}

// Mirrors MapUnitCache.Companion.UnitMovementUniques (19 entries).
bool isUnitMovementUnique(unique::UniqueType type) noexcept {
    switch (type) {
        case unique::UniqueType::AllTilesCost1Move:
        case unique::UniqueType::CanPassImpassable:
        case unique::UniqueType::IgnoresTerrainCost:
        case unique::UniqueType::IgnoresZOC:
        case unique::UniqueType::RoughTerrainPenalty:
        case unique::UniqueType::CannotMove:
        case unique::UniqueType::CanMoveOnWater:
        case unique::UniqueType::DoubleMovementOnTerrain:
        case unique::UniqueType::ReducedDisembarkCost:
        case unique::UniqueType::ReducedEmbarkCost:
        case unique::UniqueType::CanEnterIceTiles:
        case unique::UniqueType::CanEnterForeignTiles:
        case unique::UniqueType::CanEnterForeignTilesButLosesReligiousStrength:
        case unique::UniqueType::ForestsAndJunglesAreRoads:
        case unique::UniqueType::IgnoreHillMovementCost:
        case unique::UniqueType::DamagesContainingUnits:
        case unique::UniqueType::LandUnitEmbarkation:
        case unique::UniqueType::LandUnitsCrossTerrainAfterUnitGained:
        case unique::UniqueType::EnemyUnitsSpendExtraMovement:
            return true;
        default:
            return false;
    }
}

bool isResourceUnique(unique::UniqueType type) noexcept {
    switch (type) {
        case unique::UniqueType::ProvidesResources:
        case unique::UniqueType::ConsumesResources:
        case unique::UniqueType::PercentResourceProduction:
        case unique::UniqueType::StatPercentFromObjectToResource:
            return true;
        default:
            return false;
    }
}

bool isResourceConditional(unique::UniqueType type) noexcept {
    switch (type) {
        case unique::UniqueType::ConditionalWithResource:
        case unique::UniqueType::ConditionalWithoutResource:
        case unique::UniqueType::ConditionalWhenBetweenStatResource:
        case unique::UniqueType::ConditionalWhenAboveAmountStatResource:
        case unique::UniqueType::ConditionalWhenBelowAmountStatResource:
            return true;
        default:
            return false;
    }
}

std::string prependIndent(const std::string& text, std::string_view indent) {
    const std::vector<std::string> splitLines = gdx::str::lines(text);
    std::string out;
    for (std::size_t i = 0; i < splitLines.size(); ++i) {
        if (i > 0) {
            out += '\n';
        }
        const std::string& line = splitLines[i];
        if (gdx::str::isBlank(line)) {
            if (line.size() < indent.size()) {
                out += indent;
            } else {
                out += line;
            }
        } else {
            out += indent;
            out += line;
        }
    }
    return out;
}

UniqueValidator::SeveritySet buildAllParameterSeverities() {
    return UniqueValidator::SeveritySet{
        unique::UniqueParameterErrorSeverity::PossibleFilteringUnique,
        unique::UniqueParameterErrorSeverity::RulesetSpecific,
        unique::UniqueParameterErrorSeverity::RulesetInvariant};
}

UniqueValidator::SeveritySet buildExtensionModParameterSeverities() {
    return UniqueValidator::SeveritySet{
        unique::UniqueParameterErrorSeverity::PossibleFilteringUnique,
        unique::UniqueParameterErrorSeverity::RulesetInvariant};
}

UniqueValidator::SeveritySet buildDisabledUniqueParameterSeverities() {
    return UniqueValidator::SeveritySet{
        unique::UniqueParameterErrorSeverity::RulesetInvariant};
}

void ensureRulesetErrorListModOptionsHook() {
    auto errorListHooks = RulesetErrorList::getRuntimeHooks();
    if (!errorListHooks.getRulesetModOptions) {
        errorListHooks.getRulesetModOptions = [](const Ruleset& targetRuleset) -> const ModOptions* {
            return &targetRuleset.modOptions;
        };
        RulesetErrorList::setRuntimeHooks(std::move(errorListHooks));
    }
}

} // namespace

// ============================================================================
// Companion constants & static helpers
// ============================================================================

const UniqueValidator::SeveritySet UniqueValidator::allParameterSeverities =
    buildAllParameterSeverities();

const UniqueValidator::SeveritySet UniqueValidator::extensionModParameterSeverities =
    buildExtensionModParameterSeverities();

const UniqueValidator::SeveritySet UniqueValidator::disabledUniqueParameterSeverities =
    buildDisabledUniqueParameterSeverities();

const UniqueValidator::SeveritySet& UniqueValidator::getAllParameterSeverities() {
    static const SeveritySet kAll = buildAllParameterSeverities();
    return kAll;
}

const UniqueValidator::SeveritySet& UniqueValidator::getExtensionModParameterSeverities() {
    static const SeveritySet kExt = buildExtensionModParameterSeverities();
    return kExt;
}

const UniqueValidator::SeveritySet& UniqueValidator::getDisabledUniqueParameterSeverities() {
    static const SeveritySet kDisabled = buildDisabledUniqueParameterSeverities();
    return kDisabled;
}

std::string UniqueValidator::getUniqueContainerPrefix(const unique::IHasUniques* uniqueContainer) {
    std::string prefix;
    if (const auto* rulesetObject = dynamic_cast<const IRulesetObject*>(uniqueContainer);
        rulesetObject != nullptr) {
        prefix += rulesetObject->originRuleset;
        prefix += ": ";
    }
    if (uniqueContainer == nullptr) {
        prefix += "The";
    } else {
        prefix += "(";
        prefix += unique::UniqueTargetUtil::name(uniqueContainer->getUniqueTarget());
        prefix += ") ";
        prefix += uniqueContainer->name;
        prefix += "'s";
    }
    prefix += " unique ";
    return prefix;
}

void UniqueValidator::registerRuntimeHooks() {
    auto errorListHooks = RulesetErrorList::getRuntimeHooks();
    errorListHooks.getRulesetModOptions = [](const Ruleset& targetRuleset) -> const ModOptions* {
        return &targetRuleset.modOptions;
    };
    RulesetErrorList::setRuntimeHooks(std::move(errorListHooks));

    auto uniqueHooks = unique::Unique::getRuntimeHooks();
    uniqueHooks.hasNoValidationErrors = [](const Ruleset& targetRuleset,
                                           const unique::Unique& candidate) -> bool {
        return UniqueValidator(targetRuleset).checkUnique(candidate, nullptr).isEmpty();
    };
    unique::Unique::setRuntimeHooks(std::move(uniqueHooks));

    auto rulesetHooks = Ruleset::getRuntimeHooks();
    rulesetHooks.isUniqueValid = [](const Ruleset& targetRuleset,
                                    const unique::Unique& candidate) -> bool {
        return UniqueValidator(targetRuleset).checkUnique(candidate, nullptr).isEmpty();
    };
    Ruleset::setRuntimeHooks(std::move(rulesetHooks));

    auto updaterHooks = UniqueAutoUpdater::getRuntimeHooks();
    updaterHooks.checkReplacementUnique = [](const Ruleset& rulesetForValidation,
                                             const unique::Unique& replacementUnique,
                                             bool reportRulesetSpecificErrors) -> RulesetErrorList {
        const SeveritySet& severities =
            reportRulesetSpecificErrors ? getAllParameterSeverities()
                                        : getExtensionModParameterSeverities();
        return UniqueValidator(rulesetForValidation)
            .checkUnique(replacementUnique, nullptr, severities);
    };
    UniqueAutoUpdater::setRuntimeHooks(std::move(updaterHooks));
}

// ============================================================================
// Construction & filtering hashsets
// ============================================================================

UniqueValidator::UniqueValidator(const Ruleset& rulesetRef, bool tryFixUnknownUniques)
    : ruleset(rulesetRef), tryFixUnknownUniques_(tryFixUnknownUniques) {
    ensureRulesetErrorListModOptionsHook();
}

bool UniqueValidator::hasAnyAncientRuins() const {
    if (!anyAncientRuinsCache_.has_value()) {
        bool found = false;
        for (const auto& [name, improvementEntry] : ruleset.tileImprovements) {
            (void)name;
            const auto* improvement = asConstPtr(improvementEntry);
            if (improvement == nullptr) {
                continue;
            }
            for (const unique::Unique& unique : improvement->uniqueObjects()) {
                if (unique.type == unique::UniqueType::IsAncientRuinsEquivalent) {
                    found = true;
                    break;
                }
            }
            if (found) {
                break;
            }
        }
        anyAncientRuinsCache_ = found;
    }
    return *anyAncientRuinsCache_;
}

void UniqueValidator::addUniquesToHashsets(const std::vector<unique::Unique>& uniques) {
    for (const unique::Unique& unique : uniques) {
        if (!unique.type.has_value()) {
            // Not unique.text, since there are conditional tags as well.
            allNonTypedUniques_.insert(unique.placeholderText);
        } else {
            for (const std::string& param : unique.allParams) {
                for (const std::string& single : getAllSingleFilters(param)) {
                    allUniqueParameters_.insert(single);
                }
            }
        }
    }
}

void UniqueValidator::addToHashsets(const unique::IHasUniques& uniqueHolder) {
    addUniquesToHashsets(uniqueHolder.uniqueObjects());
}

void UniqueValidator::populateFilteringUniqueHashsets() {
    for (const auto& entry : ruleset.allRulesetObjects()) {
        const auto* obj = asConstPtr(entry);
        if (obj != nullptr) {
            addToHashsets(*obj);
        }
    }

    // Ensure UnitType and CityStateType uniques are also indexed even if they do not
    // inherit IRulesetObject in this layer.
    for (const auto& [name, unitTypeEntry] : ruleset.unitTypes) {
        (void)name;
        const auto* unitType = asConstPtr(unitTypeEntry);
        if (unitType == nullptr) {
            continue;
        }
        if constexpr (std::is_base_of_v<unique::IHasUniques,
                                        std::remove_cv_t<std::remove_pointer_t<decltype(unitType)>>>) {
            addToHashsets(*unitType);
        } else {
            std::vector<unique::Unique> parsed;
            parsed.reserve(unitType->uniques.size());
            for (const std::string& raw : unitType->uniques) {
                parsed.emplace_back(raw, unique::UniqueTarget::UnitType, unitType->name);
            }
            addUniquesToHashsets(parsed);
        }
    }

    for (const auto& [name, csTypeEntry] : ruleset.cityStateTypes) {
        (void)name;
        const auto* csType = asConstPtr(csTypeEntry);
        if (csType == nullptr) {
            continue;
        }
        if constexpr (std::is_base_of_v<unique::IHasUniques,
                                        std::remove_cv_t<std::remove_pointer_t<decltype(csType)>>>) {
            addToHashsets(*csType);
        } else {
            std::vector<unique::Unique> parsed;
            parsed.reserve(csType->uniques.size());
            for (const std::string& raw : csType->uniques) {
                parsed.emplace_back(raw, unique::UniqueTarget::CityState, csType->name);
            }
            addUniquesToHashsets(parsed);
        }
    }
}

// ============================================================================
// Public validation entry points
// ============================================================================

void UniqueValidator::checkUniques(const unique::IHasUniques& uniqueContainer,
                                   RulesetErrorList& lines,
                                   bool reportRulesetSpecificErrors) const {
    const SeveritySet& baseSeverities =
        reportRulesetSpecificErrors ? getAllParameterSeverities()
                                    : getExtensionModParameterSeverities();
    for (const unique::Unique& unique : uniqueContainer.uniqueObjects()) {
        const SeveritySet& severities =
            isDisabledByModConditionals(unique) ? getDisabledUniqueParameterSeverities()
                                                : baseSeverities;
        const RulesetErrorList errors = checkUnique(unique, &uniqueContainer, severities);
        lines.addAll(errors);
    }
}

bool UniqueValidator::isDisabledByModConditionals(const unique::Unique& unique) const {
    for (const unique::Unique& modifier : unique.modifiers) {
        if (!modifier.type.has_value()) {
            continue;
        }
        switch (*modifier.type) {
            case unique::UniqueType::ConditionalModEnabled: {
                if (modifier.params.empty()) {
                    continue;
                }
                const std::string& filter = modifier.params[0];
                bool anyMatch = false;
                for (const std::string& modName : ruleset.mods) {
                    if (ModCompatibility::modNameFilter(modName, filter)) {
                        anyMatch = true;
                        break;
                    }
                }
                if (!anyMatch) {
                    return true;
                }
                break;
            }
            case unique::UniqueType::ConditionalModNotEnabled: {
                if (modifier.params.empty()) {
                    continue;
                }
                const std::string& filter = modifier.params[0];
                for (const std::string& modName : ruleset.mods) {
                    if (ModCompatibility::modNameFilter(modName, filter)) {
                        return true;
                    }
                }
                break;
            }
            default:
                break;
        }
    }
    return false;
}

RulesetErrorList UniqueValidator::checkUnique(
    const unique::Unique& unique,
    const unique::IHasUniques* uniqueContainer) const {
    return checkUnique(unique, uniqueContainer, getAllParameterSeverities());
}

RulesetErrorList UniqueValidator::checkUnique(
    const unique::Unique& unique,
    const unique::IHasUniques* uniqueContainer,
    const std::unordered_set<unique::UniqueParameterErrorSeverity>& severityToReport) const {
    SeveritySet converted;
    for (const auto severity : severityToReport) {
        converted.insert(severity);
    }
    return checkUnique(unique, uniqueContainer, converted);
}

RulesetErrorList UniqueValidator::checkUnique(
    const unique::Unique& unique,
    const unique::IHasUniques* uniqueContainer,
    const std::set<unique::UniqueParameterErrorSeverity>& severityToReport) const {
    SeveritySet converted;
    for (const auto severity : severityToReport) {
        converted.insert(severity);
    }
    return checkUnique(unique, uniqueContainer, converted);
}

RulesetErrorList UniqueValidator::checkUnique(
    const unique::Unique& unique,
    const unique::IHasUniques* uniqueContainer,
    const SeveritySet& severityToReport) const {
    const bool reportRulesetSpecificErrors =
        severityToReport.contains(unique::UniqueParameterErrorSeverity::RulesetSpecific);

    std::optional<std::string> prefixCache;
    auto getPrefix = [&]() -> const std::string& {
        if (!prefixCache.has_value()) {
            prefixCache = getUniqueContainerPrefix(uniqueContainer) + "\"" + unique.text + "\"";
        }
        return *prefixCache;
    };

    if (!unique.type.has_value()) {
        if (unique.deprecatedType.has_value() && reportRulesetSpecificErrors) {
            return getDeprecationAnnotationErrors(unique, getPrefix(), uniqueContainer);
        }
        return checkUntypedUnique(unique, uniqueContainer, getPrefix(),
                                  reportRulesetSpecificErrors);
    }

    RulesetErrorList rulesetErrors(&ruleset);

    if (uniqueContainer != nullptr &&
        !(unique::UniqueTypeUtil::canAcceptUniqueTarget(*unique.type,
                                                        uniqueContainer->getUniqueTarget()) ||
          // "for X turns" effectively turns a global unique into a trigger.
          (unique.hasModifier(unique::UniqueType::ConditionalTimedUnique) &&
           unique::UniqueTargetUtil::canAcceptUniqueTarget(
               uniqueContainer->getUniqueTarget(), unique::UniqueTarget::Triggerable)))) {
        rulesetErrors.add(getPrefix() + " is not allowed on its target type",
                          RulesetErrorSeverity::Warning, uniqueContainer, &unique);
    }

    const std::vector<unique::UniqueComplianceError> typeComplianceErrors =
        getComplianceErrors(unique);
    for (const unique::UniqueComplianceError& complianceError : typeComplianceErrors) {
        if (!severityToReport.contains(complianceError.errorSeverity)) {
            continue;
        }

        std::vector<std::string> typeNames;
        typeNames.reserve(complianceError.acceptableParameterTypes.size());
        for (const unique::UniqueParameterType paramType :
             complianceError.acceptableParameterTypes) {
            typeNames.push_back(unique::UniqueParameterTypeUtil::parameterName(paramType));
        }

        std::string text = getPrefix() + " contains parameter \"" + complianceError.parameterName +
                           "\", " + whichDoesNotFitParameterType + " " +
                           gdx::str::join(typeNames, " or ") + " !";

        if (tryFixUnknownUniques_) {
            text = addPossibleMisspellings(complianceError, text);
        }

        rulesetErrors.add(
            text,
            unique::UniqueTypeUtil::getRulesetErrorSeverity<RulesetErrorSeverity>(
                complianceError.errorSeverity),
            uniqueContainer, &unique);

        rulesetErrors += getExpressionParseErrors(complianceError, uniqueContainer, unique);
    }

    for (const unique::Unique& modifier : unique.modifiers) {
        rulesetErrors +=
            getModifierErrors(modifier, getPrefix(), unique, uniqueContainer, severityToReport);
    }

    rulesetErrors += getUniqueTypeSpecificErrors(getPrefix(), unique, uniqueContainer,
                                                 reportRulesetSpecificErrors);

    if (const auto conditionalSyntaxProblem = translations::validateConditionals(unique.text);
        conditionalSyntaxProblem.has_value()) {
        rulesetErrors.add(getPrefix() + " contains " + *conditionalSyntaxProblem +
                              " and may break translations.",
                          RulesetErrorSeverity::WarningOptionsOnly, uniqueContainer, &unique);
    }

    std::vector<const unique::Unique*> conditionals;
    for (const unique::Unique& modifier : unique.modifiers) {
        if (modifier.type.has_value() &&
            unique::UniqueTypeUtil::canAcceptUniqueTarget(*modifier.type,
                                                          unique::UniqueTarget::Conditional)) {
            conditionals.push_back(&modifier);
        }
    }
    if (conditionals.size() > 1) {
        std::optional<std::size_t> lastCheapIdx;
        std::optional<std::size_t> firstExpensiveIdx;
        for (std::size_t i = 0; i < conditionals.size(); ++i) {
            const bool expensive =
                conditionals[i]->type.has_value() &&
                isPerformanceHeavyConditional(*conditionals[i]->type);
            if (expensive) {
                if (!firstExpensiveIdx.has_value()) {
                    firstExpensiveIdx = i;
                }
            } else {
                lastCheapIdx = i;
            }
        }
        if (lastCheapIdx.has_value() && firstExpensiveIdx.has_value() &&
            *lastCheapIdx > *firstExpensiveIdx) {
            rulesetErrors.add(
                getPrefix() + " contains multiple conditionals, of which \"" +
                    conditionals[*firstExpensiveIdx]->text +
                    "\" is more expensive to calculate than \"" +
                    conditionals[*lastCheapIdx]->text +
                    "\". For performance, consider switching their locations.",
                RulesetErrorSeverity::WarningOptionsOnly, uniqueContainer, &unique);
        }
    }

    if (isUnitMovementUnique(*unique.type)) {
        const bool hasNonAllConditional = std::any_of(
            unique.modifiers.begin(), unique.modifiers.end(), [](const unique::Unique& mod) {
                return mod.type != unique::UniqueType::ConditionalOurUnit ||
                       mod.params.empty() || !isAllKeyword(mod.params[0]);
            });
        if (hasNonAllConditional) {
            // Stay silent if the only conditional is `<for [All] units>` (as in G&K Denmark).
            // Not necessarily even a problem, but something mod makers should be aware of.
            rulesetErrors.add(
                getPrefix() +
                    " contains a conditional on a unit movement unique. "
                    "Due to performance considerations, this unique is cached on the unit,"
                    " and the conditional may not always limit the unique correctly.",
                RulesetErrorSeverity::OK, uniqueContainer, &unique);
        }
    }

    if (reportRulesetSpecificErrors) {
        // If we do not filter, these messages will be listed twice as this function is called twice
        // on most objects. The tests are RulesetInvariant in nature, but RulesetSpecific is called
        // for all objects whereas invariant is not.
        rulesetErrors += getDeprecationAnnotationErrors(unique, getPrefix(), uniqueContainer);
    }

    return rulesetErrors;
}

// ============================================================================
// Private validation helpers
// ============================================================================

std::string UniqueValidator::addPossibleMisspellings(
    const unique::UniqueComplianceError& complianceError,
    const std::string& text) const {
    std::string toReturn = text;
    const double threshold = getUniqueMisspellingThreshold();
    std::vector<std::string> similarParameters;
    for (const unique::UniqueParameterType paramType : complianceError.acceptableParameterTypes) {
        const gdx::OrderedSet<std::string> knownValues =
            unique::UniqueParameterTypeUtil::getKnownValuesForAutocomplete(paramType, ruleset);
        for (const std::string& candidate : knownValues) {
            if (getRelativeTextDistance(candidate, complianceError.parameterName) <= threshold) {
                similarParameters.push_back("\"" + candidate + "\"");
            }
        }
    }
    if (!similarParameters.empty()) {
        toReturn += " May be a misspelling of: " + gdx::str::join(similarParameters, ", ");
    }
    return toReturn;
}

RulesetErrorList UniqueValidator::getExpressionParseErrors(
    const unique::UniqueComplianceError& complianceError,
    const unique::IHasUniques* uniqueContainer,
    const unique::Unique& unique) const {
    RulesetErrorList rulesetErrors;
    if (!gdx::contains(complianceError.acceptableParameterTypes,
                       unique::UniqueParameterType::Countable)) {
        return rulesetErrors;
    }

    const auto parseError =
        unique::expressions::Expressions::getParsingError(complianceError.parameterName);
    if (parseError != nullptr) {
        const std::size_t rawLocation =
            parseError->position < 0 ? 0u : static_cast<std::size_t>(parseError->position);
        const std::size_t errorLocation =
            std::min(rawLocation, complianceError.parameterName.size());
        const std::string parameterWithErrorLocationMarked =
            complianceError.parameterName.substr(0, errorLocation) + kExpressionErrorMarker +
            complianceError.parameterName.substr(errorLocation);
        const std::string text = "\"" + complianceError.parameterName +
                                 "\" could not be parsed as an expression due to: " +
                                 parseError->message + ". \n" + parameterWithErrorLocationMarked;
        rulesetErrors.add(text, RulesetErrorSeverity::WarningOptionsOnly, uniqueContainer, &unique);
        return rulesetErrors;
    }

    const std::vector<std::string> countableErrors =
        unique::expressions::Expressions::getCountableErrors(complianceError.parameterName,
                                                             ruleset);
    if (!countableErrors.empty()) {
        const std::string text =
            "\"" + complianceError.parameterName +
            "\" was parsed as an expression, but has the following errors with this ruleset: " +
            gdx::str::join(countableErrors, ", ");
        rulesetErrors.add(text, RulesetErrorSeverity::WarningOptionsOnly, uniqueContainer, &unique);
    }
    return rulesetErrors;
}

RulesetErrorList UniqueValidator::getModifierErrors(
    const unique::Unique& modifier,
    const std::string& prefix,
    const unique::Unique& unique,
    const unique::IHasUniques* uniqueContainer,
    const SeveritySet& severityToReport) const {
    RulesetErrorList rulesetErrors;

    if (unique.hasFlag(unique::UniqueFlag::NoConditionals) &&
        !(modifier.type.has_value() &&
          unique::UniqueTypeUtil::canAcceptUniqueTarget(*modifier.type,
                                                        unique::UniqueTarget::MetaModifier))) {
        rulesetErrors.add(prefix + " contains the conditional \"" + modifier.text +
                              "\", but the unique does not accept conditionals!",
                          RulesetErrorSeverity::Error, uniqueContainer, &unique);
        return rulesetErrors;
    }

    if (!modifier.type.has_value()) {
        std::string text =
            prefix + " contains the conditional \"" + modifier.text + "\", which is of an unknown type!";

        const double threshold = getUniqueMisspellingThreshold();
        std::vector<std::string> similarTexts;
        for (const unique::UniqueType candidateType : unique::UniqueTypeUtil::entries()) {
            if (getRelativeTextDistance(unique::UniqueTypeUtil::placeholderText(candidateType),
                                        modifier.placeholderText) <= threshold) {
                similarTexts.push_back(unique::UniqueTypeUtil::text(candidateType));
            }
        }
        if (!similarTexts.empty()) {
            text += " May be a misspelling of \"" + gdx::str::join(similarTexts, "\", or \"") + "\"";
        }
        rulesetErrors.add(text, RulesetErrorSeverity::Warning, uniqueContainer, &unique);
        return rulesetErrors;
    }

    const unique::UniqueTargetSet& modifierTargets =
        unique::UniqueTypeUtil::targetTypes(*modifier.type);

    bool anyNonNoneModifierTarget = false;
    bool anyAcceptableModifierTarget = false;
    for (const unique::UniqueTarget target : modifierTargets) {
        if (unique::UniqueTargetUtil::modifierType(target) != unique::ModifierType::None) {
            anyNonNoneModifierTarget = true;
        }
        if (unique::UniqueTargetUtil::isAcceptableModifierFor(target, unique)) {
            anyAcceptableModifierTarget = true;
        }
    }

    if (!anyNonNoneModifierTarget) {
        rulesetErrors.add(prefix + " contains the modifier \"" + modifier.text +
                              "\", which is a Unique that is not a modifier.",
                          RulesetErrorSeverity::Warning, uniqueContainer, &unique);
    }

    if (!anyAcceptableModifierTarget) {
        rulesetErrors.add(prefix + " contains the modifier \"" + modifier.text +
                              "\", which is not an acceptable modifier for this unique.",
                          RulesetErrorSeverity::Warning, uniqueContainer, &unique);
    }

    if (unique.type.has_value() && isResourceUnique(*unique.type) &&
        isResourceConditional(*modifier.type) && !modifier.params.empty()) {
        const auto* resource = mapFindPtr(ruleset.tileResources, modifier.params.back());
        if (resource != nullptr && resource->isCityWide()) {
            rulesetErrors.add(
                prefix + " contains the conditional \"" + modifier.text +
                    "\", which references a citywide resource. This is not a valid conditional for a resource uniques, "
                    "as it causes a recursive evaluation loop.",
                RulesetErrorSeverity::Error, uniqueContainer, &unique);
        }
    }

    // Find resource uniques with countable parameters in conditionals that depend on citywide
    // resources. This too leads to an endless loop.
    if (unique.type.has_value() && isResourceUnique(*unique.type)) {
        const auto& paramTypeMap = unique::UniqueParameterTypeUtil::parameterTypeMap(*modifier.type);
        for (std::size_t index = 0; index < modifier.params.size(); ++index) {
            const std::string& param = modifier.params[index];
            const auto* resource = mapFindPtr(ruleset.tileResources, param);
            if (resource == nullptr || !resource->isCityWide()) {
                continue;
            }
            if (index >= paramTypeMap.size() ||
                !gdx::contains(paramTypeMap[index], unique::UniqueParameterType::Countable)) {
                continue;
            }
            rulesetErrors.add(
                prefix + " contains the modifier \"" + modifier.text +
                    "\", which references a citywide resource as a countable."
                    " This is not a valid conditional for a resource uniques, as it causes a recursive evaluation loop.",
                RulesetErrorSeverity::Error, uniqueContainer, &unique);
        }
    }

    const std::vector<unique::UniqueComplianceError> conditionalComplianceErrors =
        getComplianceErrors(modifier);
    for (const unique::UniqueComplianceError& complianceError : conditionalComplianceErrors) {
        if (!severityToReport.contains(complianceError.errorSeverity)) {
            continue;
        }

        std::vector<std::string> typeNames;
        typeNames.reserve(complianceError.acceptableParameterTypes.size());
        for (const unique::UniqueParameterType paramType :
             complianceError.acceptableParameterTypes) {
            typeNames.push_back(unique::UniqueParameterTypeUtil::parameterName(paramType));
        }

        std::string text = prefix + " contains modifier \"" + modifier.text +
                           "\". This contains the parameter \"" + complianceError.parameterName +
                           "\" " + whichDoesNotFitParameterType + " " +
                           gdx::str::join(typeNames, " or ") + " !";

        if (tryFixUnknownUniques_) {
            text = addPossibleMisspellings(complianceError, text);
        }

        rulesetErrors.add(
            text,
            unique::UniqueTypeUtil::getRulesetErrorSeverity<RulesetErrorSeverity>(
                complianceError.errorSeverity),
            uniqueContainer, &unique);

        rulesetErrors += getExpressionParseErrors(complianceError, uniqueContainer, unique);
    }

    rulesetErrors += getDeprecationAnnotationErrors(
        modifier, prefix + " contains modifier \"" + modifier.text + "\" which", uniqueContainer);
    return rulesetErrors;
}

RulesetErrorList UniqueValidator::getUniqueTypeSpecificErrors(
    const std::string& prefix,
    const unique::Unique& unique,
    const unique::IHasUniques* uniqueContainer,
    bool reportRulesetSpecificErrors) const {
    RulesetErrorList rulesetErrors;
    if (unique.type.has_value() && *unique.type == unique::UniqueType::RuinsUpgrade) {
        if (reportRulesetSpecificErrors && !hasAnyAncientRuins()) {
            rulesetErrors.add(prefix + " is pointless - there are no ancient ruins",
                              RulesetErrorSeverity::Warning, uniqueContainer, &unique);
        }
    }
    return rulesetErrors;
}

RulesetErrorList UniqueValidator::getDeprecationAnnotationErrors(
    const unique::Unique& unique,
    const std::string& prefix,
    const unique::IHasUniques* uniqueContainer) const {
    RulesetErrorList rulesetErrors;
    const auto deprecationAnnotation = unique.getDeprecationAnnotation();
    if (deprecationAnnotation.has_value()) {
        const std::string replacementUniqueText =
            unique.getReplacementText([this](const unique::Unique& candidate) -> bool {
                return UniqueValidator(ruleset).checkUnique(candidate, nullptr).isEmpty();
            });
        std::string deprecationText = prefix + " is deprecated " + deprecationAnnotation->message;
        if (!deprecationAnnotation->replaceWith.expression.empty()) {
            deprecationText += ", replace with \"" + replacementUniqueText + "\"";
        }
        const RulesetErrorSeverity severity =
            deprecationAnnotation->level == unique::DeprecationLevel::Warning
                ? RulesetErrorSeverity::WarningOptionsOnly // Not user-visible
                : RulesetErrorSeverity::ErrorOptionsOnly;  // User-visible
        rulesetErrors.add(deprecationText, severity, uniqueContainer, &unique);
    }

    // Check for deprecated Countables
    if (!unique.type.has_value()) {
        return rulesetErrors;
    }

    const auto& paramTypeMap = unique::UniqueParameterTypeUtil::parameterTypeMap(*unique.type);
    for (std::size_t index = 0; index < paramTypeMap.size() && index < unique.params.size();
         ++index) {
        if (!gdx::contains(paramTypeMap[index], unique::UniqueParameterType::Countable)) {
            continue;
        }
        const auto countableOpt =
            unique::CountablesUtil::getMatching(unique.params[index], ruleset);
        if (!countableOpt.has_value()) {
            continue;
        }
        const auto& deprecation = unique::CountablesUtil::getDeprecationAnnotation(*countableOpt);
        if (!deprecation.has_value()) {
            continue;
        }
        // Less flexible than unique.getReplacementText(ruleset).
        const std::string& replaceExpression = deprecation->replaceWith.expression;
        std::string text = "Countable `" + unique::CountablesUtil::name(*countableOpt) +
                           "` is deprecated " + deprecation->message;
        if (!replaceExpression.empty()) {
            text += ", replace with \"" + replaceExpression + "\"";
        }
        const RulesetErrorSeverity severity =
            deprecation->level == unique::DeprecationLevel::Warning
                ? RulesetErrorSeverity::WarningOptionsOnly // Not user-visible
                : RulesetErrorSeverity::ErrorOptionsOnly;  // User-visible in new game and red in options
        rulesetErrors.add(text, severity, uniqueContainer, &unique);
    }
    return rulesetErrors;
}

std::vector<unique::UniqueComplianceError> UniqueValidator::getComplianceErrors(
    const unique::Unique& unique) const {
    if (!unique.type.has_value()) {
        return {};
    }

    const auto& paramTypeMap = unique::UniqueParameterTypeUtil::parameterTypeMap(*unique.type);
    std::vector<unique::UniqueComplianceError> errorList;

    for (std::size_t index = 0; index < unique.params.size(); ++index) {
        const std::string& param = unique.params[index];
        // Catch parameter count mismatches (upstream #11404).
        if (paramTypeMap.size() != unique.params.size()) {
            throw std::runtime_error(
                "Unique " + unique.text + " has " + std::to_string(unique.params.size()) +
                " parameters, but its type " + unique::UniqueTypeUtil::toString(*unique.type) +
                " only " + std::to_string(paramTypeMap.size()) + " parameters?!");
        }

        const auto& acceptableParamTypes = paramTypeMap[index];
        if (acceptableParamTypes.empty()) {
            continue; // Deprecated parameter type, do not bother checking it.
        }

        bool matchedAny = false;
        bool hasPossibleFilteringUnique = false;
        std::optional<unique::UniqueParameterErrorSeverity> leastSevereWarning;

        for (const unique::UniqueParameterType paramType : acceptableParamTypes) {
            const auto severityOpt = getParamTypeErrorSeverityCached(paramType, param);
            if (!severityOpt.has_value()) {
                matchedAny = true;
                break;
            }
            if (*severityOpt == unique::UniqueParameterErrorSeverity::PossibleFilteringUnique) {
                hasPossibleFilteringUnique = true;
            }
            if (!leastSevereWarning.has_value() ||
                static_cast<int>(*severityOpt) < static_cast<int>(*leastSevereWarning)) {
                leastSevereWarning = *severityOpt;
            }
        }

        if (matchedAny) {
            continue; // Matches one of the types.
        }
        if (hasPossibleFilteringUnique && allNonTypedUniques_.contains(param)) {
            continue; // Filtering param whose target untyped unique exists in the ruleset.
        }
        if (!leastSevereWarning.has_value()) {
            throw std::runtime_error("Unique " + unique.text + " from mod " + ruleset.name +
                                     " is acting strangely - please open a bug report");
        }
        errorList.emplace_back(param, acceptableParamTypes, *leastSevereWarning);
    }

    return errorList;
}

std::optional<unique::UniqueParameterErrorSeverity>
UniqueValidator::getParamTypeErrorSeverityCached(unique::UniqueParameterType uniqueParameterType,
                                                 const std::string& param) const {
    auto& uniqueParamCache = paramTypeErrorSeverityCache_[uniqueParameterType];
    const auto it = uniqueParamCache.find(param);
    if (it != uniqueParamCache.end()) {
        return it->second;
    }

    const auto severity =
        unique::UniqueParameterTypeUtil::getErrorSeverity(uniqueParameterType, param, ruleset);
    uniqueParamCache.emplace(param, severity);
    return severity;
}

RulesetErrorList UniqueValidator::checkUntypedUnique(const unique::Unique& unique,
                                                     const unique::IHasUniques* uniqueContainer,
                                                     const std::string& prefix,
                                                     bool reportRulesetSpecificErrors) const {
    // Malformed conditional is always bad.
    if (const auto conditionalSyntaxProblem = translations::validateConditionals(unique.text);
        conditionalSyntaxProblem.has_value()) {
        return RulesetErrorList::of(prefix + " contains " + *conditionalSyntaxProblem + "!",
                                    RulesetErrorSeverity::Warning, &ruleset, uniqueContainer,
                                    &unique);
    }

    // Support purely filtering Uniques without actual implementation.
    if (isFilteringUniqueAllowed(unique, reportRulesetSpecificErrors)) {
        return RulesetErrorList();
    }

    if (tryFixUnknownUniques_) {
        RulesetErrorList fixes = tryFixUnknownUnique(unique, uniqueContainer, prefix);
        if (fixes.isNotEmpty()) {
            return fixes;
        }
    }

    return RulesetErrorList::of(
        prefix + " not found in Unciv's unique types, and is not used as a filtering unique.",
        unique.params.empty() ? RulesetErrorSeverity::OK : RulesetErrorSeverity::Warning,
        &ruleset, uniqueContainer, &unique);
}

bool UniqueValidator::isFilteringUniqueAllowed(const unique::Unique& unique,
                                               bool reportRulesetSpecificErrors) const {
    // Isolate this decision to allow easy change of approach.
    // Must have no conditionals or parameters, and be used in a filtering parameter of another Unique.
    if (!unique.modifiers.empty() || !unique.params.empty()) {
        return false;
    }
    if (!reportRulesetSpecificErrors) {
        return true; // Do not report unless checking a complete Ruleset.
    }
    return allUniqueParameters_.contains(unique.text);
}

RulesetErrorList UniqueValidator::tryFixUnknownUnique(const unique::Unique& unique,
                                                      const unique::IHasUniques* uniqueContainer,
                                                      const std::string& prefix) const {
    const double threshold = getUniqueMisspellingThreshold();
    std::vector<unique::UniqueType> similarUniques;
    std::vector<unique::UniqueType> equalUniques;

    for (const unique::UniqueType candidate : unique::UniqueTypeUtil::entries()) {
        const std::string& candidatePlaceholder =
            unique::UniqueTypeUtil::placeholderText(candidate);
        if (getRelativeTextDistance(candidatePlaceholder, unique.placeholderText) <= threshold) {
            similarUniques.push_back(candidate);
            if (candidatePlaceholder == unique.placeholderText) {
                equalUniques.push_back(candidate);
            }
        }
    }

    if (!equalUniques.empty()) {
        // Should only happen if something prevented Unique.type from being set for a valid UniqueType.
        return RulesetErrorList::of(
            prefix + " looks like it should be fine, but for some reason isn't recognized.",
            RulesetErrorSeverity::OK, &ruleset, uniqueContainer, &unique);
    }

    if (!similarUniques.empty()) {
        std::vector<std::string> formattedSuggestions;
        formattedSuggestions.reserve(similarUniques.size());

        std::string modifiersSuffix;
        if (!unique.modifiers.empty()) {
            std::vector<std::string> modParts;
            modParts.reserve(unique.modifiers.size());
            for (const unique::Unique& mod : unique.modifiers) {
                modParts.push_back("<" + mod.text + ">");
            }
            modifiersSuffix = " " + gdx::str::join(modParts, " ");
        }

        for (const unique::UniqueType uniqueType : similarUniques) {
            std::string entry = "\"" + unique::UniqueTypeUtil::text(uniqueType) + modifiersSuffix +
                                "\"";
            if (unique::UniqueTypeUtil::getDeprecationAnnotation(uniqueType).has_value()) {
                entry += " (Deprecated)";
            }
            formattedSuggestions.push_back(std::move(entry));
        }

        const std::string text =
            prefix + " looks like it may be a misspelling of:\n" +
            prependIndent(gdx::str::join(formattedSuggestions, "\n"), "\t");
        return RulesetErrorList::of(text, RulesetErrorSeverity::OK, &ruleset, uniqueContainer,
                                    &unique);
    }

    return RulesetErrorList();
}

} // namespace unciv::models::ruleset::validation
