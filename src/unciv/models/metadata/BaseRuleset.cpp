#include "unciv/models/metadata/BaseRuleset.hpp"

namespace unciv::models::metadata {

const std::string& fullName(BaseRuleset ruleset) {
    static const std::string kVanilla = "Civ V - Vanilla";
    static const std::string kGnk = "Civ V - Gods & Kings";
    switch (ruleset) {
        case BaseRuleset::Civ_V_Vanilla:
            return kVanilla;
        case BaseRuleset::Civ_V_GnK:
            return kGnk;
    }
    return kGnk;
}

const std::string& enumName(BaseRuleset ruleset) {
    static const std::string kVanilla = "Civ_V_Vanilla";
    static const std::string kGnk = "Civ_V_GnK";
    switch (ruleset) {
        case BaseRuleset::Civ_V_Vanilla:
            return kVanilla;
        case BaseRuleset::Civ_V_GnK:
            return kGnk;
    }
    return kGnk;
}

const std::array<BaseRuleset, 2>& allBaseRulesets() {
    static const std::array<BaseRuleset, 2> kEntries = {
        BaseRuleset::Civ_V_Vanilla,
        BaseRuleset::Civ_V_GnK
    };
    return kEntries;
}

std::optional<BaseRuleset> baseRulesetFromName(std::string_view name) {
    for (BaseRuleset entry : allBaseRulesets()) {
        if (enumName(entry) == name || fullName(entry) == name) {
            return entry;
        }
    }
    return std::nullopt;
}

std::optional<BaseRuleset> baseRulesetFromFullName(std::string_view fullNameStr) {
    for (BaseRuleset entry : allBaseRulesets()) {
        if (fullName(entry) == fullNameStr) {
            return entry;
        }
    }
    return std::nullopt;
}

nlohmann::json toJson(BaseRuleset ruleset) {
    return enumName(ruleset);
}

BaseRuleset baseRulesetFromJson(const nlohmann::json& j, BaseRuleset fallback) {
    if (j.is_string()) {
        if (auto parsed = baseRulesetFromName(j.get<std::string>())) {
            return *parsed;
        }
    }
    return fallback;
}

void to_json(nlohmann::json& j, BaseRuleset ruleset) {
    j = toJson(ruleset);
}

void from_json(const nlohmann::json& j, BaseRuleset& ruleset) {
    ruleset = baseRulesetFromJson(j);
}

} // namespace unciv::models::metadata
