#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/Policy.hpp"

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Policy branch definition loaded from `Policies.json` (e.g. Tradition, Liberty, Rationalism),
 * serving as both the branch opener [Policy] and container of member/finisher [policies].
 *
 * Mirrors `com.unciv.models.ruleset.PolicyBranch : Policy()` 1:1.
 */
class PolicyBranch : public Policy {
public:
    /** Member policies (and finisher as the last entry) belonging to this branch (`var policies = arrayListOf<Policy>()`). */
    std::vector<Policy> policies;

    /** AI victory-type priority weights (`var priorities: HashMap<String, Int> = HashMap()`). */
    gdx::OrderedMap<std::string, int> priorities;

    /** Name of the era unlocking this policy branch (`var era: String = ""`). */
    std::string era;

    PolicyBranch() = default;
    explicit PolicyBranch(std::string nameValue);
    PolicyBranch(const PolicyBranch& other);
    PolicyBranch& operator=(const PolicyBranch& other);
    PolicyBranch(PolicyBranch&& other) noexcept;
    PolicyBranch& operator=(PolicyBranch&& other) noexcept;
    ~PolicyBranch() override = default;

    /** Identifies this instance as a [PolicyBranch] (`this is PolicyBranch`). */
    bool isPolicyBranch() const noexcept override { return true; }

    /**
     * Binds `this->branch = this` and `policy.branch = this` for every child in `policies`,
     * matching `Ruleset.load()` post-processing.
     */
    void bindBranchPointers() noexcept;

    PolicyBranch clone() const;

    using Policy::equals;
    bool equals(const PolicyBranch& other) const;
    bool operator==(const PolicyBranch& other) const { return equals(other); }
    bool operator!=(const PolicyBranch& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static PolicyBranch fromJson(const nlohmann::json& j);

private:
    void rebindCopiedOrMovedBranchPointers(const PolicyBranch* previousOwner) noexcept;
};

// nlohmann::json ADL serialization hooks for PolicyBranch.
void to_json(nlohmann::json& j, const PolicyBranch& branch);
void from_json(const nlohmann::json& j, PolicyBranch& branch);

} // namespace unciv::models::ruleset
