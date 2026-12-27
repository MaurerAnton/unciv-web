#include "unciv/models/ruleset/PolicyBranch.hpp"

#include <utility>

namespace unciv::models::ruleset {

PolicyBranch::PolicyBranch(std::string nameValue) : Policy(std::move(nameValue)) {}

PolicyBranch::PolicyBranch(const PolicyBranch& other)
    : stats::INamed(other),
      unique::IHasUniques(other),
      IRulesetObject(other),
      Policy(other),
      policies(other.policies),
      priorities(other.priorities),
      era(other.era) {
    rebindCopiedOrMovedBranchPointers(&other);
}

PolicyBranch& PolicyBranch::operator=(const PolicyBranch& other) {
    if (this != &other) {
        Policy::operator=(other);
        policies = other.policies;
        priorities = other.priorities;
        era = other.era;
        rebindCopiedOrMovedBranchPointers(&other);
    }
    return *this;
}

PolicyBranch::PolicyBranch(PolicyBranch&& other) noexcept
    : stats::INamed(std::move(other)),
      unique::IHasUniques(std::move(other)),
      IRulesetObject(std::move(other)),
      Policy(std::move(other)),
      policies(std::move(other.policies)),
      priorities(std::move(other.priorities)),
      era(std::move(other.era)) {
    rebindCopiedOrMovedBranchPointers(&other);
}

PolicyBranch& PolicyBranch::operator=(PolicyBranch&& other) noexcept {
    if (this != &other) {
        Policy::operator=(std::move(other));
        policies = std::move(other.policies);
        priorities = std::move(other.priorities);
        era = std::move(other.era);
        rebindCopiedOrMovedBranchPointers(&other);
    }
    return *this;
}

void PolicyBranch::rebindCopiedOrMovedBranchPointers(const PolicyBranch* previousOwner) noexcept {
    if (branch == previousOwner) {
        branch = this;
    }
    for (Policy& child : policies) {
        if (child.branch == previousOwner) {
            child.branch = this;
        }
    }
}

void PolicyBranch::bindBranchPointers() noexcept {
    branch = this;
    for (Policy& child : policies) {
        child.branch = this;
    }
}

PolicyBranch PolicyBranch::clone() const {
    return PolicyBranch(*this);
}

bool PolicyBranch::equals(const PolicyBranch& other) const {
    return Policy::equals(other) &&
           policies == other.policies &&
           priorities == other.priorities &&
           era == other.era;
}

nlohmann::json PolicyBranch::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void PolicyBranch::writeToJson(nlohmann::json& j) const {
    Policy::writeToJson(j);
    if (!era.empty()) {
        j["era"] = era;
    }
    if (!priorities.empty()) {
        nlohmann::json prioritiesJson = nlohmann::json::object();
        for (const auto& [victoryName, weight] : priorities) {
            prioritiesJson[victoryName] = weight;
        }
        j["priorities"] = std::move(prioritiesJson);
    }
    if (!policies.empty()) {
        nlohmann::json policiesJson = nlohmann::json::array();
        for (const Policy& policy : policies) {
            policiesJson.push_back(policy.toJson());
        }
        j["policies"] = std::move(policiesJson);
    }
}

void PolicyBranch::loadFromJson(const nlohmann::json& j) {
    Policy::loadFromJson(j);
    policies.clear();
    priorities.clear();
    era.clear();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("era"); it != j.end() && it->is_string()) {
        era = it->get<std::string>();
    }
    if (const auto it = j.find("priorities"); it != j.end() && it->is_object()) {
        for (auto entry = it->begin(); entry != it->end(); ++entry) {
            if (entry.value().is_number()) {
                priorities.put(entry.key(), entry.value().get<int>());
            }
        }
    }
    if (const auto it = j.find("policies"); it != j.end() && it->is_array()) {
        policies.reserve(it->size());
        for (const auto& elem : *it) {
            policies.push_back(Policy::fromJson(elem));
        }
    }
}

PolicyBranch PolicyBranch::fromJson(const nlohmann::json& j) {
    PolicyBranch result;
    result.loadFromJson(j);
    return result;
}

void to_json(nlohmann::json& j, const PolicyBranch& branch) {
    j = branch.toJson();
}

void from_json(const nlohmann::json& j, PolicyBranch& branch) {
    branch.loadFromJson(j);
}

} // namespace unciv::models::ruleset
