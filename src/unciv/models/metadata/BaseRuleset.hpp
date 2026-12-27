#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "unciv/ForwardDecls.hpp"

namespace unciv::models::metadata {

// Base rulesets shipped with Unciv.
// Underlying type intentionally remains default `int` to match ForwardDecls.hpp.
enum class BaseRuleset {
    Civ_V_Vanilla,
    Civ_V_GnK
};

// Display / ruleset full name corresponding to Kotlin's `BaseRuleset.fullName`.
const std::string& fullName(BaseRuleset ruleset);

// Enum entry identifier corresponding to Kotlin's `BaseRuleset.name`.
const std::string& enumName(BaseRuleset ruleset);

// All BaseRuleset entries in declaration order.
const std::array<BaseRuleset, 2>& allBaseRulesets();

// Lookup by enum name ("Civ_V_Vanilla", "Civ_V_GnK") or full name.
std::optional<BaseRuleset> baseRulesetFromName(std::string_view name);

// Lookup strictly by full display name ("Civ V - Vanilla", "Civ V - Gods & Kings").
std::optional<BaseRuleset> baseRulesetFromFullName(std::string_view fullNameStr);

// JSON serialization helpers.
nlohmann::json toJson(BaseRuleset ruleset);
BaseRuleset baseRulesetFromJson(const nlohmann::json& j,
                                BaseRuleset fallback = BaseRuleset::Civ_V_GnK);

void to_json(nlohmann::json& j, BaseRuleset ruleset);
void from_json(const nlohmann::json& j, BaseRuleset& ruleset);

} // namespace unciv::models::metadata
