#include "unciv/models/ruleset/validation/Suppression.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cctype>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::validation {

namespace {

std::mutex& suppressionHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Suppression::RuntimeHooks& suppressionHooksSlot() {
    static Suppression::RuntimeHooks hooks;
    return hooks;
}

Suppression::RuntimeHooks currentSuppressionHooks() {
    std::lock_guard<std::mutex> lock(suppressionHooksMutex());
    return suppressionHooksSlot();
}

// Mirrors Kotlin CharSequence.removeSurrounding(prefix, suffix).
std::string_view removeSurrounding(std::string_view s,
                                   std::string_view prefix,
                                   std::string_view suffix) noexcept {
    if (s.size() >= prefix.size() + suffix.size() &&
        s.substr(0, prefix.size()) == prefix &&
        s.substr(s.size() - suffix.size()) == suffix) {
        return s.substr(prefix.size(), s.size() - prefix.size() - suffix.size());
    }
    return s;
}

std::string getWildcardFilter(const unique::Unique& unique) {
    if (unique.params.empty()) {
        return "**";
    }
    const std::string& param = unique.params[0];
    if (!param.empty() && param.front() == '*') {
        return param;
    }
    return "*" + param + "*";
}

} // namespace

void Suppression::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(suppressionHooksMutex());
    suppressionHooksSlot() = std::move(hooks);
}

Suppression::RuntimeHooks Suppression::getRuntimeHooks() {
    return currentSuppressionHooks();
}

void Suppression::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(suppressionHooksMutex());
    suppressionHooksSlot() = RuntimeHooks{};
}

void Suppression::registerUniqueParameterHooks() {
    auto paramHooks = unique::UniqueParameterTypeUtil::getRuntimeHooks();
    paramHooks.suppressionIsValidFilter = [](std::string_view parameterText) {
        return Suppression::isValidFilter(parameterText);
    };
    unique::UniqueParameterTypeUtil::setRuntimeHooks(std::move(paramHooks));
}

bool Suppression::isValidFilter(std::string_view parameterText) {
    // Cannot contain {} or <>
    if (parameterText.find('{') != std::string_view::npos ||
        parameterText.find('<') != std::string_view::npos) {
        return false;
    }
    // Must not be a deprecation - these should be implemented by their replacement not suppressed
    if (hasCommonSubstringLength(parameterText, deprecationWarningPattern, minimumSelectivity)) {
        return false;
    }
    // Must not be an untyped/nonfiltering warning (a case for the Comment UniqueType instead)
    if (hasCommonSubstringLength(parameterText, untypedWarningPattern, minimumSelectivity)) {
        return false;
    }
    // Check wildcard suppression - '*' on both ends, rest of pattern selective enough
    const bool startsWithStar = !parameterText.empty() && parameterText.front() == '*';
    const bool endsWithStar = !parameterText.empty() && parameterText.back() == '*';
    if (startsWithStar != endsWithStar) {
        return false;
    }
    if (parameterText.size() < minimumSelectivity + 2) {
        return false;
    }
    return true;
}

bool Suppression::matchesFilter(const RulesetError& error, std::string_view filter) {
    if (error.text == filter) {
        return true;
    }
    if (filter.empty() || filter.back() != '*' || filter.front() != '*') {
        return false;
    }
    return gdx::str::contains(error.text, removeSurrounding(filter, "*", "*"), true);
}

bool Suppression::matchesObjectOrUniqueSuppressions(const unique::IHasUniques* sourceObject,
                                                    const unique::Unique* sourceUnique,
                                                    const RulesetError& error) {
    // Allow suppressing from suppression uniques in the same Unique collection
    if (sourceObject != nullptr) {
        for (const unique::Unique* unique : sourceObject->getMatchingUniques(
                 unique::UniqueType::SuppressWarnings,
                 unique::GameContext::ignoreConditionalsContext())) {
            if (unique != nullptr && matchesFilter(error, getWildcardFilter(*unique))) {
                return true;
            }
        }
    }
    // Allow suppressing from modifiers in the same Unique
    if (sourceUnique != nullptr) {
        for (const unique::Unique& modifier :
             sourceUnique->getModifiers(unique::UniqueType::SuppressWarnings)) {
            if (matchesFilter(error, getWildcardFilter(modifier))) {
                return true;
            }
        }
    }
    return false;
}

bool Suppression::isErrorSuppressed(
    const std::unordered_set<std::string>& globalSuppressionFilters,
    const unique::IHasUniques* sourceObject,
    const unique::Unique* sourceUnique,
    const RulesetError& error) {
    if (error.errorSeverityToReport >= RulesetErrorSeverity::Error) {
        return false;
    }
    if (sourceObject == nullptr && globalSuppressionFilters.empty()) {
        return false;
    }
    // Allow suppressing from ModOptions
    for (const std::string& filter : globalSuppressionFilters) {
        if (matchesFilter(error, filter)) {
            return true;
        }
    }
    return matchesObjectOrUniqueSuppressions(sourceObject, sourceUnique, error);
}

bool Suppression::isErrorSuppressed(
    const gdx::OrderedSet<std::string>& globalSuppressionFilters,
    const unique::IHasUniques* sourceObject,
    const unique::Unique* sourceUnique,
    const RulesetError& error) {
    if (error.errorSeverityToReport >= RulesetErrorSeverity::Error) {
        return false;
    }
    if (sourceObject == nullptr && globalSuppressionFilters.empty()) {
        return false;
    }
    // Allow suppressing from ModOptions
    for (const std::string& filter : globalSuppressionFilters) {
        if (matchesFilter(error, filter)) {
            return true;
        }
    }
    return matchesObjectOrUniqueSuppressions(sourceObject, sourceUnique, error);
}

bool Suppression::isErrorSuppressed(
    const std::vector<std::string>& globalSuppressionFilters,
    const unique::IHasUniques* sourceObject,
    const unique::Unique* sourceUnique,
    const RulesetError& error) {
    if (error.errorSeverityToReport >= RulesetErrorSeverity::Error) {
        return false;
    }
    if (sourceObject == nullptr && globalSuppressionFilters.empty()) {
        return false;
    }
    // Allow suppressing from ModOptions
    for (const std::string& filter : globalSuppressionFilters) {
        if (matchesFilter(error, filter)) {
            return true;
        }
    }
    return matchesObjectOrUniqueSuppressions(sourceObject, sourceUnique, error);
}

void Suppression::autoSuppressAllWarnings(const Ruleset& ruleset, ModOptions& toModOptions) {
    const auto hooks = currentSuppressionHooks();
    const std::optional<gdx::FileHandle> folderLocation =
        hooks.getRulesetFolderLocation ? hooks.getRulesetFolderLocation(ruleset) : std::nullopt;
    if (!folderLocation.has_value()) {
        throw std::runtime_error("autoSuppressAllWarnings needs Ruleset.folderLocation");
    }
    const RulesetErrorList errors =
        hooks.validateRuleset ? hooks.validateRuleset(ruleset) : RulesetErrorList(&ruleset);
    autoSuppressAllWarnings(*folderLocation, errors, toModOptions);
}

void Suppression::autoSuppressAllWarnings(const gdx::FileHandle& folderLocation,
                                          const RulesetErrorList& errors,
                                          ModOptions& toModOptions) {
    const std::string& suppressTemplate =
        unique::UniqueTypeUtil::text(unique::UniqueType::SuppressWarnings);
    for (const RulesetError& error : errors) {
        if (error.errorSeverityToReport >= RulesetErrorSeverity::Error) {
            continue;
        }
        toModOptions.uniques.push_back(translations::fillPlaceholders(suppressTemplate, error.text));
    }
    toModOptions.invalidateUniqueCaches();

    const std::string serialized = unciv::json::json().toJson(toModOptions);
    folderLocation.child("jsons/ModOptions.json").writeString(serialized, false);
}

bool Suppression::hasCommonSubstringLength(std::string_view x,
                                           std::string_view y,
                                           std::size_t minCommonLength) {
    // Mirrors Kotlin `(0 until x.length - minCommonLength)` and `(0 until y.length - minCommonLength)`
    // with case-insensitive commonPrefixWith check.
    if (minCommonLength == 0) {
        return !x.empty() && !y.empty();
    }
    if (x.size() <= minCommonLength || y.size() <= minCommonLength) {
        return false;
    }
    const std::size_t xLimit = x.size() - minCommonLength;
    const std::size_t yLimit = y.size() - minCommonLength;
    for (std::size_t xIndex = 0; xIndex < xLimit; ++xIndex) {
        for (std::size_t yIndex = 0; yIndex < yLimit; ++yIndex) {
            std::size_t matched = 0;
            const std::size_t maxLen = (std::min)(x.size() - xIndex, y.size() - yIndex);
            while (matched < maxLen) {
                const auto cx = static_cast<unsigned char>(x[xIndex + matched]);
                const auto cy = static_cast<unsigned char>(y[yIndex + matched]);
                if (std::tolower(cx) != std::tolower(cy)) {
                    break;
                }
                ++matched;
                if (matched >= minCommonLength) {
                    return true;
                }
            }
        }
    }
    return false;
}

} // namespace unciv::models::ruleset::validation
