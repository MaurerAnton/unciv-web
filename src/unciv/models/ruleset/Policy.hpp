#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.byPolicyBranch`.
 * Sorts by `eraNumber * 10000 + branchIndex * 100 + policyBranchType.ordinal`.
 */
struct PolicySubCategory {
    int sortGroup = 0;
    std::string label;

    bool operator==(const PolicySubCategory& other) const = default;
    bool operator!=(const PolicySubCategory& other) const { return !(*this == other); }
};

/**
 * Social policy entry loaded from `Policies.json` (either a regular branch member,
 * a branch finisher, or the base class of a [PolicyBranch] opener).
 *
 * Mirrors `com.unciv.models.ruleset.Policy : RulesetObject()` 1:1.
 */
class Policy : public RulesetObject {
public:
    /**
     * Indicates whether a [Policy] is a [PolicyBranch] starting policy, a normal one,
     * or the branch completion.
     *
     * Mirrors `Policy.PolicyBranchType`.
     * Declaration order matches `PolicyBranchType.entries` in upstream Kotlin.
     */
    enum class PolicyBranchType {
        BranchStart,
        Member,
        BranchComplete
    };

    static constexpr std::size_t POLICY_BRANCH_TYPE_COUNT = 3;

    /**
     * Suffix identifying branch finisher policies (`Policy.Companion.branchCompleteSuffix`).
     */
    static constexpr const char* branchCompleteSuffix = " Complete";

    /**
     * Optional runtime callbacks decoupling `Policy` Civilopedia / subcategory logic
     * from complete `Ruleset`, `Era`, `Building`, `BaseUnit`, and UI `FormattedLine` types.
     */
    struct RuntimeHooks {
        /** Mirrors `ruleset.eras[eraName]?.eraNumber`. */
        std::function<std::optional<int>(const Ruleset& ruleset, const std::string& eraName)>
            getRulesetEraNumber;

        /** Mirrors `ruleset.eras[eraName]?.getHexColor()`. */
        std::function<std::optional<std::string>(const Ruleset& ruleset, const std::string& eraName)>
            getRulesetEraHexColor;

        /** Mirrors `ruleset.eras[eraName]?.makeLink()`. */
        std::function<std::optional<std::string>(const Ruleset& ruleset, const std::string& eraName)>
            getRulesetEraMakeLink;

        /** Mirrors `ruleset.policyBranches.keys.indexOf(branchName)` (-1 if absent). */
        std::function<int(const Ruleset& ruleset, const std::string& branchName)>
            getRulesetPolicyBranchIndex;

        /** Mirrors `ruleset.policies.values` in insertion order. */
        std::function<std::vector<const Policy*>(const Ruleset& ruleset)> getRulesetPolicies;

        /** Mirrors `ruleset.buildings.values` as `IRulesetObject` views in insertion order. */
        std::function<std::vector<const IRulesetObject*>(const Ruleset& ruleset)>
            getRulesetBuildings;

        /** Mirrors `ruleset.units.values` as `IRulesetObject` views in insertion order. */
        std::function<std::vector<const IRulesetObject*>(const Ruleset& ruleset)> getRulesetUnits;

        /** Mirrors `FormattedLine.getUniqueLink(unique)` for a given ruleset. */
        std::function<std::string(const Ruleset& ruleset, const unique::Unique& unique)>
            resolveUniqueLink;
    };

    /**
     * Non-owning pointer to the owning [PolicyBranch] (not serialized in JSON; wired during
     * ruleset loading, where a branch's `branch` points to itself).
     * Mirrors `lateinit var branch: PolicyBranch`.
     */
    PolicyBranch* branch = nullptr;

    /** Grid row in the policy picker screen (`var row: Int = 0`). */
    int row = 0;

    /** Grid column in the policy picker screen (`var column: Int = 0`). */
    int column = 0;

    /**
     * Prerequisite policy names within the branch.
     * Mirrors `var requires: ArrayList<String>? = null` (renamed from C++20 keyword `requires`;
     * serialized to/from JSON key `"requires"`).
     */
    std::optional<std::vector<std::string>> requiredPolicies;

    Policy() = default;
    explicit Policy(std::string nameValue);
    Policy(const Policy& other);
    Policy& operator=(const Policy& other);
    Policy(Policy&& other) noexcept;
    Policy& operator=(Policy&& other) noexcept;
    ~Policy() override = default;

    /** Returns `true` iff this instance is a [PolicyBranch] (`this is PolicyBranch`). */
    virtual bool isPolicyBranch() const noexcept { return false; }

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Policy`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /**
     * Lazily determines whether this policy is a branch opener, normal member, or branch finisher.
     * Mirrors `val policyBranchType: PolicyBranchType by lazy`.
     */
    PolicyBranchType policyBranchType() const;

    /** Alias for `policyBranchType()`. */
    PolicyBranchType getPolicyBranchType() const { return policyBranchType(); }

    /** Clears the lazily cached `policyBranchType` so the next lookup recomputes from `name`. */
    void invalidatePolicyBranchTypeCache() const noexcept;

    /**
     * Tests whether [policyName] denotes a branch completion finisher policy.
     * Mirrors `@Pure fun isBranchCompleteByName(name: String) = name.endsWith(branchCompleteSuffix)`.
     */
    static bool isBranchCompleteByName(std::string_view policyName);

    /**
     * Mirrors `@Readonly fun matchesFilter(filter: String, state: GameContext? = null): Boolean`.
     */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext* state = nullptr) const;

    /** Reference convenience overload forwarding to pointer overload. */
    bool matchesFilter(std::string_view filter, const unique::GameContext& state) const;

    /**
     * Matches `Constants.all`, exact policy `name`, or `"[${branch.name}] branch"`.
     * Mirrors `@Readonly fun matchesSingleFilter(filter: String): Boolean`.
     */
    bool matchesSingleFilter(std::string_view filter) const;

    /**
     * Used in PolicyPickerScreen to display Policy properties.
     * Mirrors `fun getDescription(): String`.
     */
    std::string getDescription() const;

    /** Mirrors `override fun makeLink() = "Policy/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getSubCategory(ruleset: Ruleset) = CivilopediaSubCategory.byPolicyBranch(ruleset, this)`. */
    PolicySubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup(const Ruleset& ruleset) const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset)`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    // PolicyBranchType enum utilities
    static const std::array<PolicyBranchType, POLICY_BRANCH_TYPE_COUNT>& policyBranchTypeEntries();
    static const std::string& policyBranchTypeName(PolicyBranchType type);
    static int policyBranchTypeOrdinal(PolicyBranchType type);
    static PolicyBranchType policyBranchTypeValueOf(std::string_view typeName);
    static std::optional<PolicyBranchType> policyBranchTypeSafeValueOf(std::string_view typeName);
    static bool isValidPolicyBranchType(std::string_view typeName);
    static const gdx::OrderedSet<std::string>& policyBranchTypeNames();

    Policy clone() const;

    bool equals(const Policy& other) const;
    bool operator==(const Policy& other) const { return equals(other); }
    bool operator!=(const Policy& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Policy fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    mutable std::optional<PolicyBranchType> policyBranchTypeCache_;
    mutable std::string cachedPolicyBranchTypeName_;
};

std::ostream& operator<<(std::ostream& os, Policy::PolicyBranchType type);
void to_json(nlohmann::json& j, Policy::PolicyBranchType type);
void from_json(const nlohmann::json& j, Policy::PolicyBranchType& type);

void to_json(nlohmann::json& j, const Policy& policy);
void from_json(const nlohmann::json& j, Policy& policy);

} // namespace unciv::models::ruleset
