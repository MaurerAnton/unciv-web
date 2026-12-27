#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/validation/RulesetValidator.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace unciv::models::ruleset::validation {

/**
 * Ruleset validator specialization that can rely on [ruleset] being complete
 * (a base ruleset or combined ruleset where cross-object references must resolve).
 *
 * Mirrors `com.unciv.models.ruleset.validation.BaseRulesetValidator` 1:1.
 */
class BaseRulesetValidator : public RulesetValidator {
public:
    explicit BaseRulesetValidator(const Ruleset& ruleset, bool tryFixUnknownUniques = false);
    ~BaseRulesetValidator() override;

protected:
    bool isBaseRulesetValidator() const noexcept override { return true; }

    void checkBuilding(const Building& building, RulesetErrorList& lines) const override;
    void addDifficultyErrors(RulesetErrorList& lines) const override;
    void addEraErrors(RulesetErrorList& lines) const override;
    void addImprovementErrors(RulesetErrorList& lines) const override;
    void addModOptionsErrors(RulesetErrorList& lines) const override;
    void checkNation(const nation::Nation& nation, RulesetErrorList& lines) const override;
    void addPersonalityErrors(RulesetErrorList& lines) const override;
    void addPolicyErrors(RulesetErrorList& lines) const override;
    void addEventErrors(RulesetErrorList& lines) const override;
    void addPromotionErrors(RulesetErrorList& lines) const override;
    void checkPromotion(const unit::Promotion& promotion, RulesetErrorList& lines) const override;
    void addResourceErrors(RulesetErrorList& lines) const override;
    void addRuinsErrors(RulesetErrorList& lines) const override;
    void addSpecialistErrors(RulesetErrorList& lines) const override;
    void addTechErrors(RulesetErrorList& lines) const override;
    void addTerrainErrors(RulesetErrorList& lines) const override;
    void addUnitErrors(RulesetErrorList& lines) const override;
    void checkUnit(const unit::BaseUnit& unit, RulesetErrorList& lines) const override;
    void addVictoryTypeErrors(RulesetErrorList& lines) const override;

private:
    const Ruleset* getVanillaRuleset() const;
    bool hasAnyAncientRuins() const;

    void checkEventCircularTriggers(RulesetErrorList& lines) const;
    void checkPromotionCircularReferences(RulesetErrorList& lines) const;

    void checkUniqueToMisspelling(const unique::IHasUniques& obj,
                                  const std::optional<std::string>& uniqueTo,
                                  RulesetErrorList& lines) const;

    /**
     * Checks validity of one UnitType by name supporting fallback if a mod has no UnitTypes
     * at all, and calls [reportError] if it is invalid.
     */
    void checkUnitType(const std::string& type,
                       const std::function<void()>& reportError) const;

    /** @return The set of direct and indirect prerequisite technology names. */
    const std::unordered_set<std::string>& getPrereqTree(const std::string& technologyName) const;

    /** For UnitTypes fallback when a mod omits UnitTypes entirely. */
    mutable bool vanillaRulesetLoaded_ = false;
    mutable std::unique_ptr<Ruleset> vanillaRulesetCache_;

    /** Collects known technology prerequisite paths (direct and indirect). */
    mutable std::unordered_map<std::string, std::unordered_set<std::string>> prereqsHashMap_;

    mutable std::optional<bool> anyAncientRuinsCache_;
};

} // namespace unciv::models::ruleset::validation
