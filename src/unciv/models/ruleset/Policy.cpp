#include "unciv/models/ruleset/Policy.hpp"

#include "unciv/models/ruleset/PolicyBranch.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models::ruleset {

namespace {

// UTF-8 bullet prefix matching Policy.getDescription() (U+2022 + space).
constexpr const char* kBulletPrefixUtf8 = "\xE2\x80\xA2 ";

// Mirrors MultiFilter constants.
constexpr char kAndPrefixChar = '{';
constexpr std::string_view kAndSeparator = "} {";
constexpr char kAndSuffixChar = '}';
constexpr std::string_view kNotPrefix = "non-[";
constexpr char kNotSuffixChar = ']';

bool isMultiFilterAnd(std::string_view input) noexcept {
    return !input.empty() &&
           input.front() == kAndPrefixChar &&
           input.back() == kAndSuffixChar &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == kNotSuffixChar &&
           input.substr(0, kNotPrefix.size()) == kNotPrefix;
}

template <typename FilterFn>
bool evalMultiFilter(std::string_view input, const FilterFn& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (pos <= inner.size()) {
            const std::size_t sep = inner.find(kAndSeparator, pos);
            if (sep == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, sep - pos), filterFunction)) {
                return false;
            }
            pos = sep + kAndSeparator.size();
        }
        return true;
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner =
            input.substr(kNotPrefix.size(), input.size() - kNotPrefix.size() - 1);
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

// --- PolicyBranchType metadata ---

std::size_t policyBranchTypeIndex(Policy::PolicyBranchType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(Policy::POLICY_BRANCH_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid Policy::PolicyBranchType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, Policy::POLICY_BRANCH_TYPE_COUNT>& policyBranchTypeNamesTable() {
    static const std::array<std::string, Policy::POLICY_BRANCH_TYPE_COUNT> kNames = {
        "BranchStart",
        "Member",
        "BranchComplete"
    };
    return kNames;
}

const std::unordered_map<std::string, Policy::PolicyBranchType>& policyBranchTypeNameMap() {
    static const std::unordered_map<std::string, Policy::PolicyBranchType> kMap = {
        {"BranchStart", Policy::PolicyBranchType::BranchStart},
        {"Member", Policy::PolicyBranchType::Member},
        {"BranchComplete", Policy::PolicyBranchType::BranchComplete}
    };
    return kMap;
}

// --- RuntimeHooks storage ---

std::mutex& policyHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Policy::RuntimeHooks& policyHooksSlot() {
    static Policy::RuntimeHooks hooks;
    return hooks;
}

Policy::RuntimeHooks currentPolicyHooks() {
    std::lock_guard<std::mutex> lock(policyHooksMutex());
    return policyHooksSlot();
}

bool hasUniqueWithConditional(const IRulesetObject& obj,
                              unique::UniqueType uniqueType,
                              unique::UniqueType condition,
                              const std::string& policyName) {
    for (const unique::Unique* unique :
         obj.getMatchingUniques(uniqueType, unique::GameContext::ignoreConditionalsContext())) {
        if (unique == nullptr) {
            continue;
        }
        for (const unique::Unique& mod : unique->getModifiers(condition)) {
            if (!mod.params.empty() && mod.params[0] == policyName) {
                return true;
            }
        }
    }
    return false;
}

bool isEnabledByPolicy(const IRulesetObject& obj, const std::string& policyName) {
    return hasUniqueWithConditional(obj, unique::UniqueType::OnlyAvailable,
                                    unique::UniqueType::ConditionalAfterPolicyOrBelief,
                                    policyName) ||
           hasUniqueWithConditional(obj, unique::UniqueType::Unavailable,
                                    unique::UniqueType::ConditionalBeforePolicyOrBelief,
                                    policyName);
}

bool isDisabledByPolicy(const IRulesetObject& obj, const std::string& policyName) {
    return hasUniqueWithConditional(obj, unique::UniqueType::OnlyAvailable,
                                    unique::UniqueType::ConditionalBeforePolicyOrBelief,
                                    policyName) ||
           hasUniqueWithConditional(obj, unique::UniqueType::Unavailable,
                                    unique::UniqueType::ConditionalAfterPolicyOrBelief,
                                    policyName);
}

nlohmann::json makeUniqueFormattedLineJson(const Ruleset& ruleset,
                                           const unique::Unique& unique,
                                           const Policy::RuntimeHooks& hooks) {
    nlohmann::json line = nlohmann::json::object();
    line["text"] = unique.getDisplayText();

    std::string link;
    const auto& explicitLinks = unique.getModifiers(unique::UniqueType::CivilopediaLink);
    if (!explicitLinks.empty() && !explicitLinks.front().params.empty()) {
        link = explicitLinks.front().params[0];
    } else if (hooks.resolveUniqueLink) {
        link = hooks.resolveUniqueLink(ruleset, unique);
    }

    if (!link.empty()) {
        line["link"] = std::move(link);
    }
    return line;
}

} // namespace

// ============================================================================
// Policy
// ============================================================================

Policy::Policy(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

Policy::Policy(const Policy& other)
    : stats::INamed(other),
      unique::IHasUniques(other),
      IRulesetObject(other),
      RulesetObject(other),
      branch(other.branch),
      row(other.row),
      column(other.column),
      requiredPolicies(other.requiredPolicies),
      policyBranchTypeCache_(std::nullopt),
      cachedPolicyBranchTypeName_() {}

Policy& Policy::operator=(const Policy& other) {
    if (this != &other) {
        RulesetObject::operator=(other);
        branch = other.branch;
        row = other.row;
        column = other.column;
        requiredPolicies = other.requiredPolicies;
        invalidatePolicyBranchTypeCache();
    }
    return *this;
}

Policy::Policy(Policy&& other) noexcept
    : stats::INamed(std::move(other)),
      unique::IHasUniques(std::move(other)),
      IRulesetObject(std::move(other)),
      RulesetObject(std::move(other)),
      branch(other.branch),
      row(other.row),
      column(other.column),
      requiredPolicies(std::move(other.requiredPolicies)),
      policyBranchTypeCache_(std::nullopt),
      cachedPolicyBranchTypeName_() {
    other.invalidatePolicyBranchTypeCache();
}

Policy& Policy::operator=(Policy&& other) noexcept {
    if (this != &other) {
        RulesetObject::operator=(std::move(other));
        branch = other.branch;
        row = other.row;
        column = other.column;
        requiredPolicies = std::move(other.requiredPolicies);
        invalidatePolicyBranchTypeCache();
        other.invalidatePolicyBranchTypeCache();
    }
    return *this;
}

unique::UniqueTarget Policy::getUniqueTarget() const {
    return unique::UniqueTarget::Policy;
}

Policy::PolicyBranchType Policy::policyBranchType() const {
    if (!policyBranchTypeCache_.has_value() || cachedPolicyBranchTypeName_ != name) {
        if (isPolicyBranch() || dynamic_cast<const PolicyBranch*>(this) != nullptr) {
            policyBranchTypeCache_ = PolicyBranchType::BranchStart;
        } else if (isBranchCompleteByName(name)) {
            policyBranchTypeCache_ = PolicyBranchType::BranchComplete;
        } else {
            policyBranchTypeCache_ = PolicyBranchType::Member;
        }
        cachedPolicyBranchTypeName_ = name;
    }
    return *policyBranchTypeCache_;
}

void Policy::invalidatePolicyBranchTypeCache() const noexcept {
    policyBranchTypeCache_.reset();
    cachedPolicyBranchTypeName_.clear();
}

bool Policy::isBranchCompleteByName(std::string_view policyName) {
    return gdx::str::endsWith(policyName, branchCompleteSuffix);
}

bool Policy::matchesFilter(std::string_view filter, const unique::GameContext* state) const {
    return evalMultiFilter(filter, [&](std::string_view term) -> bool {
        if (matchesSingleFilter(term)) {
            return true;
        }
        if (state != nullptr) {
            return hasTagUnique(term, *state);
        }
        return hasTagUnique(term);
    });
}

bool Policy::matchesFilter(std::string_view filter, const unique::GameContext& state) const {
    return matchesFilter(filter, &state);
}

bool Policy::matchesSingleFilter(std::string_view filter) const {
    if (filter == "All" || filter == "all") {
        return true;
    }
    if (filter == name) {
        return true;
    }
    if (branch != nullptr && filter == "[" + branch->name + "] branch") {
        return true;
    }
    return false;
}

std::string Policy::getDescription() const {
    std::string result;
    if (policyBranchType() == PolicyBranchType::Member) {
        result += translations::tr(name);
        result += '\n';
    }

    bool first = true;
    for (const unique::Unique& unique : uniqueObjects()) {
        if (unique.isHiddenToUsers() ||
            unique.type == unique::UniqueType::OnlyAvailable ||
            unique.type == unique::UniqueType::OneTimeGlobalAlert) {
            continue;
        }
        if (!first) {
            result += '\n';
        }
        first = false;
        result += kBulletPrefixUtf8;
        result += translations::tr(unique.getDisplayText());
    }
    return result;
}

std::string Policy::makeLink() const {
    return "Policy/" + name;
}

PolicySubCategory Policy::getSubCategory(const Ruleset& ruleset) const {
    const auto hooks = currentPolicyHooks();
    const std::string branchName = branch != nullptr ? branch->name : std::string{};
    const std::string branchEra = branch != nullptr ? branch->era : std::string{};

    int eraNumber = 0;
    if (!branchEra.empty()) {
        if (hooks.getRulesetEraNumber) {
            eraNumber = hooks.getRulesetEraNumber(ruleset, branchEra).value_or(0);
        } else {
            const auto hasUniquesHooks = unique::IHasUniques::getRuntimeHooks();
            if (hasUniquesHooks.getRulesetEra && hasUniquesHooks.getEraNumber) {
                if (const tech::Era* eraPtr = hasUniquesHooks.getRulesetEra(ruleset, branchEra)) {
                    eraNumber = hasUniquesHooks.getEraNumber(*eraPtr);
                }
            }
        }
    }

    int branchIndex = -1;
    if (hooks.getRulesetPolicyBranchIndex) {
        branchIndex = hooks.getRulesetPolicyBranchIndex(ruleset, branchName);
    }

    const int sort = eraNumber * 10000 + branchIndex * 100 +
                     policyBranchTypeOrdinal(policyBranchType());
    return PolicySubCategory{sort, branchName};
}

int Policy::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

std::vector<nlohmann::json> Policy::getCivilopediaTextLines(const Ruleset& ruleset) const {
    std::vector<nlohmann::json> lines;
    const auto hooks = currentPolicyHooks();

    if (const auto* selfBranch = dynamic_cast<const PolicyBranch*>(this); selfBranch != nullptr) {
        const std::string& eraName = selfBranch->era;
        const std::string eraColor =
            hooks.getRulesetEraHexColor
                ? hooks.getRulesetEraHexColor(ruleset, eraName).value_or(std::string{})
                : std::string{};
        const std::string eraLink =
            hooks.getRulesetEraMakeLink
                ? hooks.getRulesetEraMakeLink(ruleset, eraName).value_or(std::string{})
                : std::string{};
        const std::string& displayEra = branch != nullptr ? branch->era : selfBranch->era;

        nlohmann::json unlockedLine = nlohmann::json::object();
        unlockedLine["text"] = "{Unlocked at} {" + displayEra + "}";
        unlockedLine["header"] = 4;
        if (!eraColor.empty()) {
            unlockedLine["color"] = eraColor;
        }
        if (!eraLink.empty()) {
            unlockedLine["link"] = eraLink;
        }
        lines.push_back(std::move(unlockedLine));
    } else if (branch != nullptr) {
        lines.push_back(nlohmann::json{
            {"text", "Policy branch: [" + branch->name + "]"},
            {"link", branch->makeLink()}
        });
    } else {
        lines.push_back(nlohmann::json{
            {"text", "Policy branch: []"},
            {"link", "Policy/"}
        });
    }

    if (policyBranchType() != PolicyBranchType::BranchComplete &&
        requiredPolicies.has_value() && !requiredPolicies->empty()) {
        lines.push_back(nlohmann::json::object());
        if (requiredPolicies->size() == 1) {
            const std::string& req = requiredPolicies->front();
            lines.push_back(nlohmann::json{
                {"text", "Requires [" + req + "]"},
                {"link", "Policy/" + req}
            });
        } else {
            lines.push_back(nlohmann::json{{"text", "Requires all of the following:"}});
            for (const std::string& req : *requiredPolicies) {
                lines.push_back(nlohmann::json{
                    {"text", req},
                    {"link", "Policy/" + req}
                });
            }
        }
    }

    std::vector<const Policy*> leadsTo;
    if (hooks.getRulesetPolicies) {
        for (const Policy* candidate : hooks.getRulesetPolicies(ruleset)) {
            if (candidate == nullptr || !candidate->requiredPolicies.has_value()) {
                continue;
            }
            if (candidate->policyBranchType() == PolicyBranchType::BranchComplete) {
                continue;
            }
            if (gdx::contains(*candidate->requiredPolicies, name)) {
                leadsTo.push_back(candidate);
            }
        }
    }

    if (!leadsTo.empty()) {
        lines.push_back(nlohmann::json::object());
        if (leadsTo.size() == 1) {
            const Policy* target = leadsTo.front();
            lines.push_back(nlohmann::json{
                {"text", "Leads to [" + target->name + "]"},
                {"link", target->makeLink()}
            });
        } else {
            lines.push_back(nlohmann::json{{"text", "Leads to:"}});
            for (const Policy* target : leadsTo) {
                lines.push_back(nlohmann::json{
                    {"text", target->name},
                    {"link", target->makeLink()},
                    {"indent", 1}
                });
            }
        }
    }

    std::vector<const IRulesetObject*> enabledBuildings;
    std::vector<const IRulesetObject*> disabledBuildings;
    if (hooks.getRulesetBuildings) {
        for (const IRulesetObject* building : hooks.getRulesetBuildings(ruleset)) {
            if (building == nullptr) {
                continue;
            }
            if (isEnabledByPolicy(*building, name)) {
                enabledBuildings.push_back(building);
            }
            if (isDisabledByPolicy(*building, name)) {
                disabledBuildings.push_back(building);
            }
        }
    }

    std::vector<const IRulesetObject*> enabledUnits;
    std::vector<const IRulesetObject*> disabledUnits;
    if (hooks.getRulesetUnits) {
        for (const IRulesetObject* unit : hooks.getRulesetUnits(ruleset)) {
            if (unit == nullptr) {
                continue;
            }
            if (isEnabledByPolicy(*unit, name)) {
                enabledUnits.push_back(unit);
            }
            if (isDisabledByPolicy(*unit, name)) {
                disabledUnits.push_back(unit);
            }
        }
    }

    if (!enabledBuildings.empty() || !enabledUnits.empty()) {
        lines.push_back(nlohmann::json{{"text", "Enables:"}});
        for (const IRulesetObject* building : enabledBuildings) {
            lines.push_back(nlohmann::json{
                {"text", building->name},
                {"link", building->makeLink()},
                {"indent", 1}
            });
        }
        for (const IRulesetObject* unit : enabledUnits) {
            lines.push_back(nlohmann::json{
                {"text", unit->name},
                {"link", unit->makeLink()},
                {"indent", 1}
            });
        }
    }

    if (!disabledBuildings.empty() || !disabledUnits.empty()) {
        lines.push_back(nlohmann::json{{"text", "Disables:"}});
        for (const IRulesetObject* building : disabledBuildings) {
            lines.push_back(nlohmann::json{
                {"text", building->name},
                {"link", building->makeLink()},
                {"indent", 1}
            });
        }
        for (const IRulesetObject* unit : disabledUnits) {
            lines.push_back(nlohmann::json{
                {"text", unit->name},
                {"link", unit->makeLink()},
                {"indent", 1}
            });
        }
    }

    // Mirrors FormattedLineListBuilder.addUniques() default leadingSeparator = SeparatorType.Space.
    bool wroteLeadingSpace = false;
    for (const unique::Unique& unique : uniqueObjects()) {
        if (unique.isHiddenToUsers()) {
            continue;
        }
        if (!wroteLeadingSpace) {
            wroteLeadingSpace = true;
            lines.push_back(nlohmann::json::object());
        }
        lines.push_back(makeUniqueFormattedLineJson(ruleset, unique, hooks));
    }

    return lines;
}

const std::array<Policy::PolicyBranchType, Policy::POLICY_BRANCH_TYPE_COUNT>&
Policy::policyBranchTypeEntries() {
    static const std::array<PolicyBranchType, POLICY_BRANCH_TYPE_COUNT> kEntries = {
        PolicyBranchType::BranchStart,
        PolicyBranchType::Member,
        PolicyBranchType::BranchComplete
    };
    return kEntries;
}

const std::string& Policy::policyBranchTypeName(PolicyBranchType type) {
    return policyBranchTypeNamesTable()[policyBranchTypeIndex(type)];
}

int Policy::policyBranchTypeOrdinal(PolicyBranchType type) {
    return static_cast<int>(policyBranchTypeIndex(type));
}

Policy::PolicyBranchType Policy::policyBranchTypeValueOf(std::string_view typeName) {
    const auto parsed = policyBranchTypeSafeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::Policy::PolicyBranchType." +
            std::string(typeName));
    }
    return *parsed;
}

std::optional<Policy::PolicyBranchType> Policy::policyBranchTypeSafeValueOf(
    std::string_view typeName) {
    const auto& map = policyBranchTypeNameMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool Policy::isValidPolicyBranchType(std::string_view typeName) {
    return policyBranchTypeSafeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& Policy::policyBranchTypeNames() {
    static const gdx::OrderedSet<std::string> kNames = {
        "BranchStart",
        "Member",
        "BranchComplete"
    };
    return kNames;
}

Policy Policy::clone() const {
    return Policy(*this);
}

bool Policy::equals(const Policy& other) const {
    const bool sameBranch =
        (branch == nullptr && other.branch == nullptr) ||
        (branch != nullptr && other.branch != nullptr && branch->name == other.branch->name);
    return equalsRulesetObject(other) &&
           sameBranch &&
           row == other.row &&
           column == other.column &&
           requiredPolicies == other.requiredPolicies;
}

nlohmann::json Policy::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Policy::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (row != 0) {
        j["row"] = row;
    }
    if (column != 0) {
        j["column"] = column;
    }
    if (requiredPolicies.has_value()) {
        j["requires"] = *requiredPolicies;
    }
}

void Policy::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    row = 0;
    column = 0;
    requiredPolicies.reset();
    invalidatePolicyBranchTypeCache();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("row"); it != j.end() && it->is_number()) {
        row = it->get<int>();
    }
    if (const auto it = j.find("column"); it != j.end() && it->is_number()) {
        column = it->get<int>();
    }
    if (const auto it = j.find("requires"); it != j.end() && it->is_array()) {
        std::vector<std::string> reqs;
        reqs.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                reqs.push_back(elem.get<std::string>());
            }
        }
        requiredPolicies = std::move(reqs);
    }
}

Policy Policy::fromJson(const nlohmann::json& j) {
    Policy result;
    result.loadFromJson(j);
    return result;
}

void Policy::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(policyHooksMutex());
    policyHooksSlot() = std::move(hooks);
}

Policy::RuntimeHooks Policy::getRuntimeHooks() {
    return currentPolicyHooks();
}

void Policy::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(policyHooksMutex());
    policyHooksSlot() = RuntimeHooks{};
}

std::ostream& operator<<(std::ostream& os, Policy::PolicyBranchType type) {
    return os << Policy::policyBranchTypeName(type);
}

void to_json(nlohmann::json& j, Policy::PolicyBranchType type) {
    j = Policy::policyBranchTypeName(type);
}

void from_json(const nlohmann::json& j, Policy::PolicyBranchType& type) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for Policy::PolicyBranchType");
    }
    type = Policy::policyBranchTypeValueOf(j.get<std::string>());
}

void to_json(nlohmann::json& j, const Policy& policy) {
    j = policy.toJson();
}

void from_json(const nlohmann::json& j, Policy& policy) {
    policy.loadFromJson(j);
}

} // namespace unciv::models::ruleset
