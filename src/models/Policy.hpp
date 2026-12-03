#pragma once

#include <string>
#include <vector>

namespace unciv {

// Social policies (f7e7506b7). A policy is what a civilization buys with its
// culture - each one is a named bonus, and a whole branch may also be finished,
// which upstream records as the branch name plus " Complete".
struct Policy {
    std::string name;
    std::string description;
    // The branch the policy belongs to - "" for the branches themselves.
    std::string branch;
    int row = 0;
    int column = 0;
    std::vector<std::string> requiredPolicies;

    std::string getName() const { return name; }

    // Upstream stores the finishing bonus of a branch as another policy named
    // "<branch> Complete" - those are not "real" policies when counting them.
    bool isCompletionPolicy() const {
        return name.size() > 8 && name.compare(name.size() - 8, 8, "Complete") == 0;
    }
};

// A policy branch - a policy itself, plus the policies inside it.
struct PolicyBranch : Policy {
    std::vector<Policy> policies;
};

} // namespace unciv
