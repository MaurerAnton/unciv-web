#include "unciv/models/ruleset/validation/BaseRulesetValidator.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Event.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/PolicyBranch.hpp"
#include "unciv/models/ruleset/RuinReward.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/Specialist.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/TechColumn.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Countables.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::models::ruleset::validation {

namespace {

// Constants mirrored from com.unciv.Constants and CityStatePersonality.
constexpr std::string_view kEraSpecificUnit = "Era Starting Unit";
constexpr std::string_view kNeutralVictoryType = "Neutral";
constexpr std::string_view kHumanPlayer = "Human player";
constexpr std::string_view kAiPlayer = "AI player";

// UTF-8 encoding of U+2192 RIGHTWARDS ARROW ("->") used in circular reference diagnostics.
constexpr const char* kArrowUtf8 = "\xE2\x86\x92";

bool isValidCityStatePersonality(std::string_view name) noexcept {
    return name == "Friendly" || name == "Neutral" || name == "Hostile" || name == "Irrational";
}

std::string formatIntList(const std::vector<int>& values) {
    std::string out = "[";
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        out += std::to_string(values[i]);
    }
    out += "]";
    return out;
}

} // namespace

// ============================================================================
// Construction & lazy caches
// ============================================================================

BaseRulesetValidator::BaseRulesetValidator(const Ruleset& rulesetRef, bool tryFixUnknownUniques)
    : RulesetValidator(rulesetRef, tryFixUnknownUniques) {
    // The `UniqueValidator.checkUntypedUnique` filtering Unique test should not complain when
    // running the RulesetInvariant version, because an extension mod may define filtering uniques
    // referenced only in the base ruleset. Here we DO want the test, so populate its caches now.
    uniqueValidator.populateFilteringUniqueHashsets();
}

BaseRulesetValidator::~BaseRulesetValidator() = default;

const Ruleset* BaseRulesetValidator::getVanillaRuleset() const {
    if (!vanillaRulesetLoaded_) {
        vanillaRulesetLoaded_ = true;
        try {
            vanillaRulesetCache_ =
                std::make_unique<Ruleset>(RulesetCache::instance().getVanillaRuleset());
        } catch (const std::exception&) {
            vanillaRulesetCache_.reset();
        }
    }
    return vanillaRulesetCache_.get();
}

bool BaseRulesetValidator::hasAnyAncientRuins() const {
    if (!anyAncientRuinsCache_.has_value()) {
        bool found = false;
        for (const auto& [name, improvement] : ruleset.tileImprovements) {
            (void)name;
            for (const unique::Unique& unique : improvement.uniqueObjects()) {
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

// ============================================================================
// Overrides adding RulesetSpecific checks
// ============================================================================

void BaseRulesetValidator::checkBuilding(const Building& building, RulesetErrorList& lines) const {
    RulesetValidator::checkBuilding(building, lines);

    for (const auto& [gppName, amount] : building.greatPersonPoints) {
        (void)amount;
        if (!ruleset.units.contains(gppName)) {
            lines.add("Building " + building.name + " has greatPersonPoints for " + gppName +
                          ", which is not a unit in the ruleset!",
                      RulesetErrorSeverity::Warning, &building);
        }
    }
    for (const std::string& requiredTech : building.requiredTechs()) {
        if (!ruleset.technologies.contains(requiredTech)) {
            lines.add(building.name + " requires tech " + requiredTech + " which does not exist!",
                      RulesetErrorSeverity::Error, &building);
        }
    }
    for (const std::string& specialistName : building.specialistSlots.keys()) {
        if (!ruleset.specialists.contains(specialistName)) {
            lines.add(building.name + " provides specialist " + specialistName +
                          " which does not exist!",
                      RulesetErrorSeverity::Error, &building);
        }
    }
    for (const std::string& resource :
         building.getResourceRequirementsPerTurn(unique::GameContext::ignoreConditionalsContext())
             .keys()) {
        if (!ruleset.tileResources.contains(resource)) {
            lines.add(building.name + " requires resource " + resource + " which does not exist!",
                      RulesetErrorSeverity::Error, &building);
        }
    }
    if (building.replaces.has_value() && !ruleset.buildings.contains(*building.replaces)) {
        lines.add(building.name + " replaces " + *building.replaces + " which does not exist!",
                  RulesetErrorSeverity::Error, &building);
    }
    if (building.requiredBuilding.has_value() &&
        !ruleset.buildings.contains(*building.requiredBuilding)) {
        lines.add(building.name + " requires " + *building.requiredBuilding +
                      " which does not exist!",
                  RulesetErrorSeverity::Error, &building);
    }

    checkUniqueToMisspelling(building, building.uniqueTo, lines);
}

void BaseRulesetValidator::addDifficultyErrors(RulesetErrorList& lines) const {
    RulesetValidator::addDifficultyErrors(lines);

    for (const auto& [name, difficulty] : ruleset.difficulties) {
        (void)name;
        auto checkStartingUnits = [&](const std::vector<std::string>& unitNames) {
            for (const std::string& unitName : unitNames) {
                if (unitName != kEraSpecificUnit && !ruleset.units.contains(unitName)) {
                    lines.add("Difficulty " + difficulty.name + " contains starting unit " +
                                  unitName + " which does not exist!",
                              RulesetErrorSeverity::Error, nullptr);
                }
            }
        };
        checkStartingUnits(difficulty.aiCityStateBonusStartingUnits);
        checkStartingUnits(difficulty.aiMajorCivBonusStartingUnits);
        checkStartingUnits(difficulty.playerBonusStartingUnits);

        if (difficulty.aiDifficultyLevel.has_value() &&
            !ruleset.difficulties.contains(*difficulty.aiDifficultyLevel)) {
            lines.add("Difficulty " + difficulty.name + " contains aiDifficultyLevel " +
                          *difficulty.aiDifficultyLevel + " which does not exist!",
                      RulesetErrorSeverity::Warning, nullptr);
        }
        for (const std::string& tech : difficulty.aiFreeTechs) {
            if (!ruleset.technologies.contains(tech)) {
                lines.add("Difficulty " + difficulty.name + " contains AI free tech " + tech +
                              " which does not exist!",
                          RulesetErrorSeverity::Error, nullptr);
            }
        }
    }
}

void BaseRulesetValidator::addEraErrors(RulesetErrorList& lines) const {
    RulesetValidator::addEraErrors(lines);

    if (ruleset.eras.empty()) {
        lines.add(
            "Eras file is empty! This will likely lead to crashes. Ask the mod maker to update this mod!",
            RulesetErrorSeverity::Error, nullptr);
    }

    std::unordered_set<std::string> allDifficultiesStartingUnits;
    for (const auto& [name, difficulty] : ruleset.difficulties) {
        (void)name;
        allDifficultiesStartingUnits.insert(difficulty.aiCityStateBonusStartingUnits.begin(),
                                            difficulty.aiCityStateBonusStartingUnits.end());
        allDifficultiesStartingUnits.insert(difficulty.aiMajorCivBonusStartingUnits.begin(),
                                            difficulty.aiMajorCivBonusStartingUnits.end());
        allDifficultiesStartingUnits.insert(difficulty.playerBonusStartingUnits.begin(),
                                            difficulty.playerBonusStartingUnits.end());
    }

    const bool hasAnyCityFounder = std::any_of(
        ruleset.units.begin(), ruleset.units.end(),
        [](const auto& entry) { return entry.second.isCityFounder(); });
    const bool hasAnyImprovementBuilder = std::any_of(
        ruleset.units.begin(), ruleset.units.end(), [](const auto& entry) {
            return entry.second.hasUnique(unique::UniqueType::BuildImprovements);
        });

    for (const auto& [name, era] : ruleset.eras) {
        (void)name;
        for (const std::string& wonder : era.startingObsoleteWonders) {
            if (!ruleset.buildings.contains(wonder)) {
                lines.add("Nonexistent wonder " + wonder + " obsoleted when starting in " +
                              era.name + "!",
                          RulesetErrorSeverity::Error, &era);
            }
        }
        for (const std::string& building : era.settlerBuildings) {
            if (!ruleset.buildings.contains(building)) {
                lines.add("Nonexistent building " + building +
                              " built by settlers when starting in " + era.name,
                          RulesetErrorSeverity::Error, &era);
            }
        }
        if (!ruleset.units.contains(era.startingSettlerUnit) && !hasAnyCityFounder) {
            lines.add("Nonexistent unit " + era.startingSettlerUnit +
                          " marked as starting unit when starting in " + era.name,
                      RulesetErrorSeverity::Error, &era);
        }
        if (era.startingWorkerCount != 0 && !ruleset.units.contains(era.startingWorkerUnit) &&
            !hasAnyImprovementBuilder) {
            lines.add("Nonexistent unit " + era.startingWorkerUnit +
                          " marked as starting unit when starting in " + era.name,
                      RulesetErrorSeverity::Error, &era);
        }

        const bool grantsStartingMilitaryUnit =
            era.startingMilitaryUnitCount != 0 ||
            allDifficultiesStartingUnits.contains(std::string(kEraSpecificUnit));
        if (grantsStartingMilitaryUnit && !ruleset.units.contains(era.startingMilitaryUnit)) {
            lines.add("Nonexistent unit " + era.startingMilitaryUnit +
                          " marked as starting unit when starting in " + era.name,
                      RulesetErrorSeverity::Error, &era);
        }
    }
}

void BaseRulesetValidator::addImprovementErrors(RulesetErrorList& lines) const {
    RulesetValidator::addImprovementErrors(lines);

    for (const auto& [name, improvement] : ruleset.tileImprovements) {
        (void)name;
        if (improvement.techRequired.has_value() &&
            !ruleset.technologies.contains(*improvement.techRequired)) {
            lines.add(improvement.name + " requires tech " + *improvement.techRequired +
                          " which does not exist!",
                      RulesetErrorSeverity::Error, &improvement);
        }
        if (improvement.replaces.has_value() &&
            !ruleset.tileImprovements.contains(*improvement.replaces)) {
            lines.add(improvement.name + " replaces " + *improvement.replaces +
                          " which does not exist!",
                      RulesetErrorSeverity::Error, &improvement);
        }

        checkUniqueToMisspelling(improvement, improvement.uniqueTo, lines);

        for (const std::string& terrain : improvement.terrainsCanBeBuiltOn) {
            if (!ruleset.terrains.contains(terrain) && terrain != "Land" && terrain != "Water") {
                lines.add(improvement.name + " can be built on terrain " + terrain +
                              " which does not exist!",
                          RulesetErrorSeverity::Error, &improvement);
            }
        }
    }
}

void BaseRulesetValidator::addModOptionsErrors(RulesetErrorList& lines) const {
    RulesetValidator::addModOptionsErrors(lines);

    // `ruleset` can be a true base ruleset or a combined one when checking an extension mod
    // together with a base. In the combined case, do not complain about ModRequires.
    if (ruleset.name.empty() && ruleset.mods.size() > 1) {
        return;
    }

    for (const unique::Unique* unique :
         ruleset.modOptions.getMatchingUniques(unique::UniqueType::ModRequires)) {
        if (unique != nullptr) {
            lines.add("Mod option '" + unique->text + "' is invalid for a base ruleset.",
                      RulesetErrorSeverity::Error, nullptr);
        }
    }
}

void BaseRulesetValidator::checkNation(const nation::Nation& nation,
                                       RulesetErrorList& lines) const {
    RulesetValidator::checkNation(nation, lines);

    if (nation.preferredVictoryType != kNeutralVictoryType &&
        !ruleset.victories.contains(nation.preferredVictoryType)) {
        lines.add(nation.name + "'s preferredVictoryType is " + nation.preferredVictoryType +
                      " which does not exist!",
                  RulesetErrorSeverity::Error, &nation);
    }
    if (nation.cityStateType.has_value() &&
        !ruleset.cityStateTypes.contains(*nation.cityStateType)) {
        lines.add(nation.name + " is of city-state type " + *nation.cityStateType +
                      " which does not exist!",
                  RulesetErrorSeverity::Error, &nation);
    }
    if (nation.favoredReligion.has_value() &&
        !gdx::contains(ruleset.religions, *nation.favoredReligion)) {
        lines.add(nation.name + " has " + *nation.favoredReligion +
                      " as their favored religion, which does not exist!",
                  RulesetErrorSeverity::Error, &nation);
    }
    if (nation.personality.has_value()) {
        const bool unknownPersonality =
            nation.isCityState() ? !isValidCityStatePersonality(*nation.personality)
                                 : !ruleset.personalities.contains(*nation.personality);
        if (unknownPersonality) {
            lines.add(nation.name + " has personality " + *nation.personality +
                          ", which does not exist!",
                      RulesetErrorSeverity::Error, &nation);
        }
    }
}

void BaseRulesetValidator::addPersonalityErrors(RulesetErrorList& lines) const {
    RulesetValidator::addPersonalityErrors(lines);

    for (const auto& [name, personality] : ruleset.personalities) {
        (void)name;
        if (personality.preferredVictoryType != kNeutralVictoryType &&
            !ruleset.victories.contains(personality.preferredVictoryType)) {
            lines.add("Preferred victory type " + personality.preferredVictoryType +
                          " does not exist in ruleset",
                      RulesetErrorSeverity::Warning, &personality);
        }
    }
}

void BaseRulesetValidator::addPolicyErrors(RulesetErrorList& lines) const {
    RulesetValidator::addPolicyErrors(lines);

    for (const auto& [name, policyPtr] : ruleset.policies) {
        (void)name;
        if (policyPtr == nullptr || !policyPtr->requiredPolicies.has_value()) {
            continue;
        }
        for (const std::string& prereq : *policyPtr->requiredPolicies) {
            if (!ruleset.policies.contains(prereq)) {
                lines.add(policyPtr->name + " requires policy " + prereq +
                              " which does not exist!",
                          RulesetErrorSeverity::Error, policyPtr.get());
            }
        }
    }

    for (const auto& [branchName, branchPtr] : ruleset.policyBranches) {
        (void)branchName;
        if (branchPtr == nullptr) {
            continue;
        }
        const PolicyBranch& branch = *branchPtr;
        if (!ruleset.eras.contains(branch.era)) {
            lines.add(branch.name + " requires era " + branch.era + " which does not exist!",
                      RulesetErrorSeverity::Error, &branch);
        }

        std::unordered_map<std::string, const Policy*> policyLocations;
        for (const Policy& policy : branch.policies) {
            const std::string policyLocation =
                std::to_string(policy.row) + "/" + std::to_string(policy.column);
            const auto it = policyLocations.find(policyLocation);
            if (it == policyLocations.end()) {
                policyLocations.emplace(policyLocation, &policy);
            } else {
                lines.add("Policies " + policy.name + " and " + it->second->name + " in branch " +
                              branch.name + " are both located at column " +
                              std::to_string(policy.column) + " row " +
                              std::to_string(policy.row) + "!",
                          RulesetErrorSeverity::Error, &policy);
            }
        }
    }

    // Collect all policies across branches (members + branch opener) to detect duplicate names
    // accurately regardless of whether Ruleset::policies stores aliasing or copied shared_ptrs.
    std::vector<const Policy*> allBranchPolicies;
    std::unordered_map<std::string, std::size_t> nameCounts;
    for (const auto& [branchName, branchPtr] : ruleset.policyBranches) {
        (void)branchName;
        if (branchPtr == nullptr) {
            continue;
        }
        for (const Policy& policy : branchPtr->policies) {
            allBranchPolicies.push_back(&policy);
            ++nameCounts[policy.name];
        }
        allBranchPolicies.push_back(branchPtr.get());
        ++nameCounts[branchPtr->name];
    }

    std::unordered_map<std::string, std::size_t> seenCounts;
    for (const Policy* policy : allBranchPolicies) {
        if (policy == nullptr) {
            continue;
        }
        const std::size_t seenIndex = ++seenCounts[policy->name];
        const auto* mappedPtr = ruleset.policies.getPtr(policy->name);
        const Policy* mapped = mappedPtr != nullptr ? mappedPtr->get() : nullptr;

        bool isDuplicate = false;
        if (mapped == nullptr) {
            isDuplicate = true;
        } else if (mapped == policy) {
            isDuplicate = false;
        } else if (!mapped->equals(*policy)) {
            isDuplicate = true;
        } else if (nameCounts[policy->name] > 1 && seenIndex < nameCounts[policy->name]) {
            isDuplicate = true;
        }

        if (isDuplicate) {
            lines.add("More than one policy with the name " + policy->name + " exists!",
                      RulesetErrorSeverity::Error, policy);
        }
    }
}

void BaseRulesetValidator::addEventErrors(RulesetErrorList& lines) const {
    RulesetValidator::addEventErrors(lines);
    checkEventCircularTriggers(lines);
}

void BaseRulesetValidator::checkEventCircularTriggers(RulesetErrorList& lines) const {
    auto isHumanOnlyModifier = [](const unique::Unique& unique) -> bool {
        return unique.type == unique::UniqueType::ConditionalCivFilter &&
               !unique.params.empty() && unique.params[0] == kHumanPlayer;
    };
    auto isAiOnlyModifier = [](const unique::Unique& unique) -> bool {
        return unique.type == unique::UniqueType::ConditionalCivFilter &&
               !unique.params.empty() && unique.params[0] == kAiPlayer;
    };

    // A choice is unreachable for AI if:
    // - It has an unconditional AiChoiceWeight of -100% (or worse) -> effective weight <= 0
    // - It has OnlyAvailable with <for [Human player] Civilizations> -> AI never satisfies this
    // - It has Unavailable with only <for [AI player] Civilizations> -> always blocks AI
    auto isChoiceUnreachableForAI = [&](const EventChoice& choice) -> bool {
        float weight = 1.0f;
        for (const unique::Unique& unique : choice.uniqueObjects()) {
            if (unique.type != unique::UniqueType::AiChoiceWeight) {
                continue;
            }
            if (!unique.modifiers.empty() || unique.params.empty()) {
                continue; // Skip conditional weights.
            }
            if (const auto pct = gdx::str::toFloatOrNull(unique.params[0])) {
                weight *= (1.0f + *pct / 100.0f);
            }
        }
        if (weight <= 0.0f) {
            return true;
        }

        for (const unique::Unique& unique : choice.uniqueObjects()) {
            if (unique.type == unique::UniqueType::OnlyAvailable &&
                std::any_of(unique.modifiers.begin(), unique.modifiers.end(),
                            isHumanOnlyModifier)) {
                return true;
            }
        }

        for (const unique::Unique& unique : choice.uniqueObjects()) {
            if (unique.type == unique::UniqueType::Unavailable &&
                unique.modifiers.size() == 1 && isAiOnlyModifier(unique.modifiers[0])) {
                return true;
            }
        }

        return false;
    };

    // A TriggerEvent unique is unreachable for AI if it has <for [Human player] Civilizations>,
    // since conditionalsApply will always be false for an AI civ.
    auto isTriggerUnreachableForAI = [&](const unique::Unique& unique) -> bool {
        return std::any_of(unique.modifiers.begin(), unique.modifiers.end(), isHumanOnlyModifier);
    };

    std::function<void(gdx::OrderedSet<std::string>&, const std::string&, int)> recursiveCheck =
        [&](gdx::OrderedSet<std::string>& history, const std::string& eventName, int level) {
            if (history.contains(eventName)) {
                const Event* eventPtr = ruleset.events.getPtr(eventName);
                lines.add("Circular trigger in Events: " +
                              gdx::str::join(history.toVector(), kArrowUtf8) + kArrowUtf8 +
                              eventName + " - will cause an infinite loop for AI!",
                          RulesetErrorSeverity::Warning, eventPtr);
                return;
            }
            if (level > 99) {
                return;
            }
            const Event* eventPtr = ruleset.events.getPtr(eventName);
            if (eventPtr == nullptr) {
                return;
            }

            std::vector<const unique::Unique*> triggerEventUniques;
            for (const EventChoice& choice : eventPtr->choices) {
                if (isChoiceUnreachableForAI(choice)) {
                    continue;
                }
                for (const unique::Unique& unique : choice.uniqueObjects()) {
                    if (unique.type == unique::UniqueType::TriggerEvent &&
                        !isTriggerUnreachableForAI(unique) && !unique.params.empty()) {
                        triggerEventUniques.push_back(&unique);
                    }
                }
            }
            if (triggerEventUniques.empty()) {
                return;
            }

            history.insert(eventName);
            if (triggerEventUniques.size() == 1) {
                recursiveCheck(history, triggerEventUniques[0]->params[0], level + 1);
            } else {
                for (const unique::Unique* unique : triggerEventUniques) {
                    gdx::OrderedSet<std::string> historyCopy = history;
                    recursiveCheck(historyCopy, unique->params[0], level + 1);
                }
            }
        };

    for (const auto& [eventName, event] : ruleset.events) {
        (void)event;
        gdx::OrderedSet<std::string> history;
        recursiveCheck(history, eventName, 0);
    }
}

void BaseRulesetValidator::addPromotionErrors(RulesetErrorList& lines) const {
    RulesetValidator::addPromotionErrors(lines);
    checkPromotionCircularReferences(lines);
}

void BaseRulesetValidator::checkPromotion(const unit::Promotion& promotion,
                                          RulesetErrorList& lines) const {
    RulesetValidator::checkPromotion(promotion, lines);

    for (const std::string& prereq : promotion.prerequisites) {
        if (!ruleset.unitPromotions.contains(prereq)) {
            lines.add(promotion.name + " requires promotion " + prereq +
                          " which does not exist!",
                      RulesetErrorSeverity::ErrorOptionsOnly, &promotion);
        }
    }
    for (const std::string& unitType : promotion.unitTypes) {
        checkUnitType(unitType, [&]() {
            lines.add(promotion.name + " references unit type " + unitType +
                          ", which does not exist!",
                      RulesetErrorSeverity::ErrorOptionsOnly, &promotion);
        });
    }
}

void BaseRulesetValidator::checkPromotionCircularReferences(RulesetErrorList& lines) const {
    std::unordered_map<std::string, std::vector<const unit::Promotion*>>
        promotionsUnlockedByPrerequisite;
    for (const auto& [name, promotion] : ruleset.unitPromotions) {
        (void)name;
        for (const std::string& prerequisiteName : promotion.prerequisites) {
            promotionsUnlockedByPrerequisite[prerequisiteName].push_back(&promotion);
        }
    }

    std::unordered_set<const unit::Promotion*> promotionsWithAcyclicPathToRoot;
    std::deque<const unit::Promotion*> promotionsToCheck;
    for (const auto& [name, promotion] : ruleset.unitPromotions) {
        (void)name;
        if (!promotion.prerequisites.empty()) {
            continue;
        }
        promotionsWithAcyclicPathToRoot.insert(&promotion);
        promotionsToCheck.push_back(&promotion);
    }

    while (!promotionsToCheck.empty()) {
        const unit::Promotion* promotion = promotionsToCheck.front();
        promotionsToCheck.pop_front();
        const auto unlockedIt = promotionsUnlockedByPrerequisite.find(promotion->name);
        if (unlockedIt == promotionsUnlockedByPrerequisite.end()) {
            continue;
        }
        for (const unit::Promotion* unlockedPromotion : unlockedIt->second) {
            if (!promotionsWithAcyclicPathToRoot.insert(unlockedPromotion).second) {
                continue;
            }
            promotionsToCheck.push_back(unlockedPromotion);
        }
    }

    std::unordered_set<const unit::Promotion*> promotionsInAlreadyReportedCycles;
    std::unordered_set<const unit::Promotion*> promotionsAlreadyChecked;

    std::function<std::optional<std::vector<const unit::Promotion*>>(
        const std::vector<const unit::Promotion*>&, const unit::Promotion*)>
        findCircularReference =
            [&](const std::vector<const unit::Promotion*>& history,
                const unit::Promotion* promotion)
        -> std::optional<std::vector<const unit::Promotion*>> {
        const auto existingIt = std::find(history.begin(), history.end(), promotion);
        if (existingIt != history.end()) {
            std::vector<const unit::Promotion*> cycle(existingIt, history.end());
            cycle.push_back(promotion);
            return cycle;
        }
        if (promotionsAlreadyChecked.contains(promotion)) {
            return std::nullopt;
        }
        if (promotionsWithAcyclicPathToRoot.contains(promotion)) {
            return std::nullopt;
        }

        std::vector<const unit::Promotion*> newHistory = history;
        newHistory.push_back(promotion);
        for (const std::string& prerequisiteName : promotion->prerequisites) {
            const unit::Promotion* prerequisite = ruleset.unitPromotions.getPtr(prerequisiteName);
            if (prerequisite == nullptr) {
                continue;
            }
            auto circularReference = findCircularReference(newHistory, prerequisite);
            if (circularReference.has_value()) {
                return circularReference;
            }
        }

        promotionsAlreadyChecked.insert(promotion);
        return std::nullopt;
    };

    for (const auto& [name, promotion] : ruleset.unitPromotions) {
        (void)name;
        if (promotionsWithAcyclicPathToRoot.contains(&promotion)) {
            continue;
        }
        if (promotionsInAlreadyReportedCycles.contains(&promotion)) {
            continue;
        }

        const auto circularReference = findCircularReference({}, &promotion);
        if (!circularReference.has_value()) {
            continue;
        }

        std::vector<std::string> cycleNames;
        cycleNames.reserve(circularReference->size());
        for (const unit::Promotion* cyclePromotion : *circularReference) {
            promotionsInAlreadyReportedCycles.insert(cyclePromotion);
            cycleNames.push_back(cyclePromotion->name);
        }
        lines.add("Circular Reference in Promotions: " + gdx::str::join(cycleNames, kArrowUtf8),
                  RulesetErrorSeverity::Warning, &promotion);
    }
}

void BaseRulesetValidator::addResourceErrors(RulesetErrorList& lines) const {
    for (const auto& [name, resource] : ruleset.tileResources) {
        (void)name;
        if (resource.revealedBy.has_value() &&
            !ruleset.technologies.contains(*resource.revealedBy)) {
            lines.add(resource.name + " revealed by tech " + *resource.revealedBy +
                          " which does not exist!",
                      RulesetErrorSeverity::Error, &resource);
        }
        if (resource.improvement.has_value() &&
            !ruleset.tileImprovements.contains(*resource.improvement)) {
            lines.add(resource.name + " improved by improvement " + *resource.improvement +
                          " which does not exist!",
                      RulesetErrorSeverity::Error, &resource);
        }
        for (const std::string& improvement : resource.improvedBy) {
            if (!ruleset.tileImprovements.contains(improvement)) {
                lines.add(resource.name + " improved by improvement " + improvement +
                              " which does not exist!",
                          RulesetErrorSeverity::Error, &resource);
            }
        }
        for (const std::string& terrain : resource.terrainsCanBeFoundOn) {
            if (!ruleset.terrains.contains(terrain)) {
                lines.add(resource.name + " can be found on terrain " + terrain +
                              " which does not exist!",
                          RulesetErrorSeverity::Error, &resource);
            }
        }
    }
    RulesetValidator::addResourceErrors(lines);
}

void BaseRulesetValidator::addRuinsErrors(RulesetErrorList& lines) const {
    RulesetValidator::addRuinsErrors(lines);

    for (const auto& [name, reward] : ruleset.ruinRewards) {
        (void)name;
        for (const std::string& difficulty : reward.excludedDifficulties) {
            if (!ruleset.difficulties.contains(difficulty)) {
                lines.add(reward.name + " references difficulty " + difficulty +
                              ", which does not exist!",
                          RulesetErrorSeverity::Error, &reward);
            }
        }
    }

    const bool ruinsPresent = hasAnyAncientRuins();
    if (ruinsPresent && ruleset.ruinRewards.empty()) {
        lines.add("There are Ancient Ruins or equivalents, but not RuinRewards",
                  RulesetErrorSeverity::Error, nullptr);
    }
    if (!ruinsPresent && !ruleset.ruinRewards.empty()) {
        lines.add("There are RuinRewards, but no Ancient Ruins or equivalents",
                  RulesetErrorSeverity::Warning, nullptr);
    }
}

void BaseRulesetValidator::addSpecialistErrors(RulesetErrorList& lines) const {
    RulesetValidator::addSpecialistErrors(lines);

    // Specialist is not an IHasUniques and unsuitable as sourceObject.
    for (const auto& [name, specialist] : ruleset.specialists) {
        (void)name;
        for (const auto& [gppName, amount] : specialist.greatPersonPoints) {
            (void)amount;
            if (!ruleset.units.contains(gppName)) {
                lines.add("Specialist " + specialist.name + " has greatPersonPoints for " +
                              gppName + ", which is not a unit in the ruleset!",
                          RulesetErrorSeverity::Warning, nullptr);
            }
        }
    }
}

void BaseRulesetValidator::addTechErrors(RulesetErrorList& lines) const {
    RulesetValidator::addTechErrors(lines);

    std::vector<int> numbers;
    numbers.reserve(ruleset.techColumns.size());
    for (const auto& columnPtr : ruleset.techColumns) {
        if (columnPtr != nullptr) {
            numbers.push_back(columnPtr->columnNumber);
        }
    }
    std::vector<int> sortedNumbers = numbers;
    std::sort(sortedNumbers.begin(), sortedNumbers.end());
    if (sortedNumbers != numbers) {
        lines.add("Tech columns should be ordered. Actual: " + formatIntList(numbers),
                  RulesetErrorSeverity::ErrorOptionsOnly);
    }

    for (const auto& columnPtr : ruleset.techColumns) {
        if (columnPtr == nullptr) {
            continue;
        }
        const tech::TechColumn& column = *columnPtr;
        if (column.techs.empty()) {
            lines.add("Tech column " + std::to_string(column.columnNumber) + " is empty");
        }
        if (!ruleset.eras.contains(column.era)) {
            const tech::Technology* firstTech =
                column.techs.empty() ? nullptr : column.techs.front().get();
            if (firstTech == nullptr) {
                lines.add("Unknown era " + column.era + " referenced in tech column " +
                          std::to_string(column.columnNumber));
            } else {
                lines.add("Unknown era " + column.era + " referenced in tech column " +
                              std::to_string(column.columnNumber) + " of tech " + firstTech->name,
                          RulesetErrorSeverity::Error, firstTech);
            }
        }
    }

    for (const auto& [name, techPtr] : ruleset.technologies) {
        (void)name;
        if (techPtr == nullptr) {
            continue;
        }
        const tech::Technology& tech = *techPtr;
        for (const std::string& prereq : tech.prerequisites) {
            if (!ruleset.technologies.contains(prereq)) {
                lines.add(tech.name + " requires tech " + prereq + " which does not exist!",
                          RulesetErrorSeverity::Error, &tech);
            }

            const bool implicitFromOtherPrereq = std::any_of(
                tech.prerequisites.begin(), tech.prerequisites.end(),
                [&](const std::string& otherPrereq) {
                    return otherPrereq != prereq && getPrereqTree(otherPrereq).contains(prereq);
                });
            if (implicitFromOtherPrereq) {
                lines.add("No need to add " + prereq + " as a prerequisite of " + tech.name +
                              " - it is already implicit from the other prerequisites!",
                          RulesetErrorSeverity::WarningOptionsOnly, &tech);
            }

            if (getPrereqTree(prereq).contains(tech.name)) {
                lines.add("Techs " + tech.name + " and " + prereq + " require each other!",
                          RulesetErrorSeverity::Error, &tech);
            }
        }

        for (const auto& [otherName, otherTechPtr] : ruleset.technologies) {
            (void)otherName;
            if (otherTechPtr == nullptr) {
                continue;
            }
            const tech::Technology& otherTech = *otherTechPtr;
            const bool sameColumn =
                (otherTech.column == nullptr && tech.column == nullptr) ||
                (otherTech.column != nullptr && tech.column != nullptr &&
                 otherTech.column->columnNumber == tech.column->columnNumber);
            if (tech.name > otherTech.name && sameColumn && otherTech.row == tech.row) {
                lines.add(tech.name + " is in the same row and column as " + otherTech.name + "!",
                          RulesetErrorSeverity::Error, &tech);
            }
        }
    }
}

void BaseRulesetValidator::addTerrainErrors(RulesetErrorList& lines) const {
    const bool anyPassableLand = std::any_of(
        ruleset.terrains.begin(), ruleset.terrains.end(), [](const auto& entry) {
            const tile::Terrain& terrain = entry.second;
            return terrain.type == tile::TerrainType::Land && !terrain.impassable &&
                   !terrain.hasUnique(unique::UniqueType::NoNaturalGeneration);
        });
    if (!anyPassableLand) {
        lines.add("No passable land terrains exist!", RulesetErrorSeverity::Error, nullptr);
    }

    for (const auto& [name, terrain] : ruleset.terrains) {
        (void)name;
        if ((terrain.type == tile::TerrainType::Land ||
             terrain.type == tile::TerrainType::Water) &&
            !terrain.occursOn.empty()) {
            lines.add(terrain.name +
                          " is a base terrain but has occursOn set - this is unsupported.",
                      RulesetErrorSeverity::WarningOptionsOnly, &terrain);
        }
        for (const std::string& baseTerrainName : terrain.occursOn) {
            const tile::Terrain* baseTerrain = ruleset.terrains.getPtr(baseTerrainName);
            if (baseTerrain == nullptr) {
                lines.add(terrain.name + " occurs on terrain " + baseTerrainName +
                              " which does not exist!",
                          RulesetErrorSeverity::Error, &terrain);
            } else if (baseTerrain->type == tile::TerrainType::NaturalWonder) {
                lines.add(terrain.name + " occurs on natural wonder " + baseTerrainName +
                              ": Unsupported.",
                          RulesetErrorSeverity::WarningOptionsOnly, &terrain);
            }
        }
        if (terrain.type == tile::TerrainType::NaturalWonder && terrain.turnsInto.has_value()) {
            const tile::Terrain* baseTerrain = ruleset.terrains.getPtr(*terrain.turnsInto);
            if (baseTerrain == nullptr) {
                lines.add(terrain.name + " turns into terrain " + *terrain.turnsInto +
                              " which does not exist!",
                          RulesetErrorSeverity::Error, &terrain);
            } else if (!tile::TerrainTypeUtil::isBaseTerrain(baseTerrain->type)) {
                lines.add(terrain.name + " turns into terrain " + *terrain.turnsInto +
                              " which is not a base terrain!",
                          RulesetErrorSeverity::Warning, &terrain);
            }
        }
    }

    RulesetValidator::addTerrainErrors(lines);
}

void BaseRulesetValidator::addUnitErrors(RulesetErrorList& lines) const {
    const bool anyCityFounder = std::any_of(
        ruleset.units.begin(), ruleset.units.end(),
        [](const auto& entry) { return entry.second.isCityFounder(); });
    if (!anyCityFounder) {
        lines.add("No city-founding units in ruleset!", RulesetErrorSeverity::Error, nullptr);
    }
    RulesetValidator::addUnitErrors(lines);
}

void BaseRulesetValidator::checkUnit(const unit::BaseUnit& unit, RulesetErrorList& lines) const {
    RulesetValidator::checkUnit(unit, lines);

    for (const std::string& requiredTech : unit.requiredTechs()) {
        if (!ruleset.technologies.contains(requiredTech)) {
            lines.add(unit.name + " requires tech " + requiredTech + " which does not exist!",
                      RulesetErrorSeverity::Error, &unit);
        }
    }
    for (const std::string& obsoleteTech : unit.techsAtWhichNoLongerAvailable()) {
        if (!ruleset.technologies.contains(obsoleteTech)) {
            lines.add(unit.name + " obsoletes at tech " + obsoleteTech + " which does not exist!",
                      RulesetErrorSeverity::Error, &unit);
        }
    }
    const std::vector<std::string> upgradeUnits =
        unit.getUpgradeUnits(unique::GameContext::ignoreConditionalsContext());
    for (const std::string& upgradesTo : upgradeUnits) {
        if (!ruleset.units.contains(upgradesTo)) {
            lines.add(unit.name + " upgrades to unit " + upgradesTo + " which does not exist!",
                      RulesetErrorSeverity::Error, &unit);
        }
    }

    // Check that we do not obsolete ourselves before we can upgrade.
    for (const std::string& obsoleteTech : unit.techsAtWhichAutoUpgradeInProduction()) {
        for (const std::string& upgradesTo : upgradeUnits) {
            const unit::BaseUnit* upgradedUnit = ruleset.units.getPtr(upgradesTo);
            if (upgradedUnit == nullptr) {
                continue;
            }
            if (!ruleset.technologies.contains(obsoleteTech)) {
                continue;
            }
            for (const std::string& requiredTech : upgradedUnit->requiredTechs()) {
                if (requiredTech != obsoleteTech &&
                    !getPrereqTree(obsoleteTech).contains(requiredTech)) {
                    lines.add(unit.name + " is supposed to automatically upgrade at tech " +
                                  obsoleteTech + ", and therefore " + requiredTech +
                                  " for its upgrade " + upgradedUnit->name +
                                  " may not yet be researched!",
                              RulesetErrorSeverity::Warning, &unit);
                }
            }
        }
    }

    for (const std::string& resource :
         unit.getResourceRequirementsPerTurn(unique::GameContext::ignoreConditionalsContext())
             .keys()) {
        if (!ruleset.tileResources.contains(resource)) {
            lines.add(unit.name + " requires resource " + resource + " which does not exist!",
                      RulesetErrorSeverity::Error, &unit);
        }
    }
    if (unit.replaces.has_value() && !ruleset.units.contains(*unit.replaces)) {
        lines.add(unit.name + " replaces " + *unit.replaces + " which does not exist!",
                  RulesetErrorSeverity::Error, &unit);
    }
    for (const std::string& promotion : unit.promotions) {
        if (!ruleset.unitPromotions.contains(promotion)) {
            lines.add(unit.name + " contains promotion " + promotion + " which does not exist!",
                      RulesetErrorSeverity::Error, &unit);
        }
    }
    checkUnitType(unit.unitType, [&]() {
        lines.add(unit.name + " is of type " + unit.unitType + ", which does not exist!",
                  RulesetErrorSeverity::Error, &unit);
    });

    // Ignore conditionals here - some condition implementations require game state.
    for (const unique::Unique* unique :
         unit.getMatchingUniques(unique::UniqueType::ConstructImprovementInstantly,
                                 unique::GameContext::ignoreConditionalsContext())) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        const std::string& improvementName = unique->params[0];
        const tile::TileImprovement* improvement = ruleset.tileImprovements.getPtr(improvementName);
        if (improvement == nullptr) {
            continue; // Caught in uniqueValidator.checkUniques.
        }
        if (static_cast<const stats::Stats&>(*improvement).isEmpty() && unit.isCivilian() &&
            !unit.isGreatPersonOfType("War")) {
            lines.add(unit.name + " can place improvement " + improvementName +
                          " which has no stats, preventing unit automation!",
                      RulesetErrorSeverity::WarningOptionsOnly, &unit);
        }
    }

    checkUniqueToMisspelling(unit, unit.uniqueTo, lines);
}

void BaseRulesetValidator::addVictoryTypeErrors(RulesetErrorList& lines) const {
    RulesetValidator::addVictoryTypeErrors(lines);

    for (const auto& [name, victoryType] : ruleset.victories) {
        (void)name;
        for (const std::string& requiredUnit : victoryType.requiredSpaceshipParts) {
            if (!ruleset.units.contains(requiredUnit)) {
                lines.add("Victory type " + victoryType.name +
                              " requires adding the non-existant unit " + requiredUnit +
                              " to the capital to win!",
                          RulesetErrorSeverity::Warning, &victoryType);
            }
        }

        for (const Milestone& milestone : victoryType.milestoneObjects()) {
            if ((milestone.type == MilestoneType::BuiltBuilding ||
                 milestone.type == MilestoneType::BuildingBuiltGlobally) &&
                (milestone.params.empty() || !ruleset.buildings.contains(milestone.params[0]))) {
                const std::string buildingParam =
                    milestone.params.empty() ? std::string{} : milestone.params[0];
                lines.add("Victory type " + victoryType.name + " has milestone \"" +
                              milestone.uniqueDescription +
                              "\" that references an unknown building " + buildingParam + "!",
                          RulesetErrorSeverity::Error, &victoryType);
            }
            if (milestone.type == MilestoneType::HaveCountable) {
                const bool invalidAmountOrCountable =
                    milestone.params.size() < 2 ||
                    !gdx::str::toIntOrNull(milestone.params[0]).has_value() ||
                    !unique::CountablesUtil::getMatching(milestone.params[1], ruleset).has_value();
                if (invalidAmountOrCountable) {
                    lines.add("Victory type " + victoryType.name + " has milestone \"" +
                                  milestone.uniqueDescription +
                                  "\" with an invalid amount or an unknown countable!",
                              RulesetErrorSeverity::Error);
                }
            }
        }
    }
}

// ============================================================================
// Private helpers
// ============================================================================

void BaseRulesetValidator::checkUniqueToMisspelling(const unique::IHasUniques& obj,
                                                    const std::optional<std::string>& uniqueTo,
                                                    RulesetErrorList& lines) const {
    if (!uniqueTo.has_value() || ruleset.nations.contains(*uniqueTo)) {
        return;
    }

    gdx::OrderedSet<std::string> civUniques;
    for (const auto& [name, nation] : ruleset.nations) {
        (void)name;
        for (const std::string& uniqueText : nation.uniques) {
            civUniques.insert(uniqueText);
        }
    }
    if (civUniques.contains(*uniqueTo)) {
        return;
    }

    std::vector<std::string> candidates = civUniques.toVector();
    const std::vector<std::string> nationNames = ruleset.nations.keys();
    candidates.insert(candidates.end(), nationNames.begin(), nationNames.end());

    const std::vector<std::string> possibleMisspellings =
        getPossibleMisspellings(*uniqueTo, candidates);
    if (possibleMisspellings.empty()) {
        return;
    }

    std::vector<std::string> quoted;
    quoted.reserve(possibleMisspellings.size());
    for (const std::string& suggestion : possibleMisspellings) {
        quoted.push_back("\"" + suggestion + "\"");
    }
    lines.add(obj.name + " has uniqueTo \"" + *uniqueTo +
                  "\" does not match any nation/unique - may be a misspelling of " +
                  gdx::str::join(quoted, " OR "),
              RulesetErrorSeverity::OK, &obj);
}

void BaseRulesetValidator::checkUnitType(const std::string& type,
                                         const std::function<void()>& reportError) const {
    if (ruleset.unitTypes.contains(type)) {
        return;
    }
    if (ruleset.unitTypes.empty()) {
        const Ruleset* vanilla = getVanillaRuleset();
        if (vanilla != nullptr && vanilla->unitTypes.contains(type)) {
            return;
        }
    }
    reportError();
}

const std::unordered_set<std::string>& BaseRulesetValidator::getPrereqTree(
    const std::string& technologyName) const {
    static const std::unordered_set<std::string> kEmptySet;

    if (const auto it = prereqsHashMap_.find(technologyName); it != prereqsHashMap_.end()) {
        return it->second;
    }

    const auto* techPtrHolder = ruleset.technologies.getPtr(technologyName);
    if (techPtrHolder == nullptr || *techPtrHolder == nullptr) {
        return kEmptySet;
    }

    const gdx::OrderedSet<std::string> directPrereqs = (*techPtrHolder)->prerequisites;

    // Insert direct prerequisites before recursing so cyclic tech trees terminate cleanly.
    std::unordered_set<std::string> initialSet(directPrereqs.begin(), directPrereqs.end());
    prereqsHashMap_[technologyName] = std::move(initialSet);

    std::vector<std::string> transitive;
    for (const std::string& prerequisite : directPrereqs) {
        const auto& subTree = getPrereqTree(prerequisite);
        transitive.insert(transitive.end(), subTree.begin(), subTree.end());
    }

    auto& storedSet = prereqsHashMap_[technologyName];
    storedSet.insert(transitive.begin(), transitive.end());
    return storedSet;
}

} // namespace unciv::models::ruleset::validation
