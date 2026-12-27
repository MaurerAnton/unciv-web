#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace unciv::models::ruleset::validation {

/**
 * Validates individual [unique::Unique] instances and [unique::IHasUniques] containers
 * against a [Ruleset], checking targets, parameter compliance, modifiers/conditionals,
 * deprecations, expression syntax, and possible misspellings.
 *
 * Mirrors `com.unciv.models.ruleset.validation.UniqueValidator` 1:1.
 */
class UniqueValidator {
public:
    using SeveritySet = gdx::OrderedSet<unique::UniqueParameterErrorSeverity>;

    /** Constant fragment used in parameter compliance error diagnostics. */
    static constexpr const char* whichDoesNotFitParameterType =
        "which does not fit parameter type";

    /** All parameter error severities - used when validating a complete base ruleset. */
    static const SeveritySet allParameterSeverities;

    /**
     * Skips `RulesetSpecific` - used for extension mods validated standalone without their
     * base ruleset mixed in.
     */
    static const SeveritySet extensionModParameterSeverities;

    /**
     * Only `RulesetInvariant` - used when a unique is disabled in this ruleset via a
     * mod-enabled conditional, so ruleset-dependent parameters are irrelevant, but
     * fundamentally malformed values are still worth flagging.
     */
    static const SeveritySet disabledUniqueParameterSeverities;

    /** Static-init-safe accessors for companion severity sets. */
    static const SeveritySet& getAllParameterSeverities();
    static const SeveritySet& getExtensionModParameterSeverities();
    static const SeveritySet& getDisabledUniqueParameterSeverities();

    /**
     * Formats the diagnostic prefix identifying the owning ruleset object and unique target.
     * Mirrors `UniqueValidator.Companion.getUniqueContainerPrefix`.
     */
    static std::string getUniqueContainerPrefix(const unique::IHasUniques* uniqueContainer);

    /**
     * Wires `UniqueValidator` callbacks into `Unique::RuntimeHooks::hasNoValidationErrors`
     * and `UniqueAutoUpdater::RuntimeHooks::checkReplacementUnique` while preserving all
     * other registered hooks.
     */
    static void registerRuntimeHooks();

    /** Target ruleset being validated (`val ruleset: Ruleset`). */
    const Ruleset& ruleset;

    explicit UniqueValidator(const Ruleset& ruleset, bool tryFixUnknownUniques = false);
    UniqueValidator(const UniqueValidator&) = default;
    UniqueValidator(UniqueValidator&&) noexcept = default;
    ~UniqueValidator() = default;

    const Ruleset& getRuleset() const noexcept { return ruleset; }
    bool getTryFixUnknownUniques() const noexcept { return tryFixUnknownUniques_; }

    /**
     * Scans all objects in [ruleset] to populate `allNonTypedUniques` and `allUniqueParameters`,
     * enabling detection of filtering uniques used across the ruleset.
     */
    void populateFilteringUniqueHashsets();

    /**
     * Validates every unique in [uniqueContainer] and appends diagnostics to [lines].
     * Mirrors `UniqueValidator.checkUniques`.
     */
    void checkUniques(const unique::IHasUniques& uniqueContainer,
                      RulesetErrorList& lines,
                      bool reportRulesetSpecificErrors) const;

    /**
     * Validates a single [unique] with default severity filter `allParameterSeverities`.
     * Mirrors `UniqueValidator.checkUnique(unique, uniqueContainer)`.
     */
    RulesetErrorList checkUnique(const unique::Unique& unique,
                                 const unique::IHasUniques* uniqueContainer = nullptr) const;

    /**
     * Validates a single [unique] reporting parameter compliance severities in [severityToReport].
     * Mirrors `UniqueValidator.checkUnique(unique, uniqueContainer, severityToReport)`.
     */
    RulesetErrorList checkUnique(const unique::Unique& unique,
                                 const unique::IHasUniques* uniqueContainer,
                                 const SeveritySet& severityToReport) const;

    /** Convenience overload accepting `std::unordered_set<UniqueParameterErrorSeverity>`. */
    RulesetErrorList checkUnique(
        const unique::Unique& unique,
        const unique::IHasUniques* uniqueContainer,
        const std::unordered_set<unique::UniqueParameterErrorSeverity>& severityToReport) const;

    /** Convenience overload accepting `std::set<UniqueParameterErrorSeverity>`. */
    RulesetErrorList checkUnique(
        const unique::Unique& unique,
        const unique::IHasUniques* uniqueContainer,
        const std::set<unique::UniqueParameterErrorSeverity>& severityToReport) const;

private:
    bool hasAnyAncientRuins() const;

    void addToHashsets(const unique::IHasUniques& uniqueHolder);
    void addUniquesToHashsets(const std::vector<unique::Unique>& uniques);

    /**
     * Returns true if [unique] has a `ConditionalModEnabled` or `ConditionalModNotEnabled`
     * modifier not satisfied by the mods present in [ruleset], meaning the unique will never
     * be active in this ruleset and should be excluded from ruleset-specific validation.
     */
    bool isDisabledByModConditionals(const unique::Unique& unique) const;

    std::string addPossibleMisspellings(const unique::UniqueComplianceError& complianceError,
                                        const std::string& text) const;

    RulesetErrorList getExpressionParseErrors(const unique::UniqueComplianceError& complianceError,
                                              const unique::IHasUniques* uniqueContainer,
                                              const unique::Unique& unique) const;

    RulesetErrorList getModifierErrors(const unique::Unique& modifier,
                                       const std::string& prefix,
                                       const unique::Unique& unique,
                                       const unique::IHasUniques* uniqueContainer,
                                       const SeveritySet& severityToReport) const;

    RulesetErrorList getUniqueTypeSpecificErrors(const std::string& prefix,
                                                 const unique::Unique& unique,
                                                 const unique::IHasUniques* uniqueContainer,
                                                 bool reportRulesetSpecificErrors) const;

    RulesetErrorList getDeprecationAnnotationErrors(
        const unique::Unique& unique,
        const std::string& prefix,
        const unique::IHasUniques* uniqueContainer) const;

    /** Maps uncompliant parameters to their required types. */
    std::vector<unique::UniqueComplianceError> getComplianceErrors(
        const unique::Unique& unique) const;

    std::optional<unique::UniqueParameterErrorSeverity> getParamTypeErrorSeverityCached(
        unique::UniqueParameterType uniqueParameterType,
        const std::string& param) const;

    RulesetErrorList checkUntypedUnique(const unique::Unique& unique,
                                        const unique::IHasUniques* uniqueContainer,
                                        const std::string& prefix,
                                        bool reportRulesetSpecificErrors) const;

    bool isFilteringUniqueAllowed(const unique::Unique& unique,
                                  bool reportRulesetSpecificErrors) const;

    RulesetErrorList tryFixUnknownUnique(const unique::Unique& unique,
                                         const unique::IHasUniques* uniqueContainer,
                                         const std::string& prefix) const;

    bool tryFixUnknownUniques_ = false;

    /** Used to determine if certain uniques are used for filtering. */
    std::unordered_set<std::string> allNonTypedUniques_;

    /** Used to determine if certain uniques are used for filtering. */
    std::unordered_set<std::string> allUniqueParameters_;

    mutable std::optional<bool> anyAncientRuinsCache_;

    mutable std::unordered_map<
        unique::UniqueParameterType,
        std::unordered_map<std::string, std::optional<unique::UniqueParameterErrorSeverity>>>
        paramTypeErrorSeverityCache_;
};

} // namespace unciv::models::ruleset::validation
