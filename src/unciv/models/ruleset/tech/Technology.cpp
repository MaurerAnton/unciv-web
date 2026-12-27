#include "unciv/models/ruleset/tech/Technology.hpp"

#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::tech {

namespace {

constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

std::mutex& techHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Technology::RuntimeHooks& techHooksSlot() {
    static Technology::RuntimeHooks hooks;
    return hooks;
}

Technology::RuntimeHooks currentTechHooks() {
    std::lock_guard<std::mutex> lock(techHooksMutex());
    return techHooksSlot();
}

bool isMultiFilterAnd(std::string_view input) noexcept {
    return input.size() >= 5 &&
           input.front() == '{' &&
           input.back() == '}' &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == ']' &&
           gdx::str::startsWith(input, kNotPrefix);
}

template <typename Predicate>
bool evalMultiFilter(std::string_view input, const Predicate& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = inner.find(kAndSeparator, pos);
            if (next == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, next - pos), filterFunction)) {
                return false;
            }
            pos = next + kAndSeparator.size();
        }
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner =
            input.substr(kNotPrefix.size(), input.size() - kNotPrefix.size() - 1);
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

int parseJsonInt(const nlohmann::json& elem, int fallback) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_unsigned()) {
        return static_cast<int>(elem.get<std::uint64_t>());
    }
    if (elem.is_number_float()) {
        return static_cast<int>(elem.get<double>());
    }
    if (elem.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(elem.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    if (elem.is_object()) {
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonInt(*it, fallback);
        }
    }
    return fallback;
}

const Era* lookupRulesetEra(const Technology::RuntimeHooks& hooks,
                            const Ruleset& ruleset,
                            const std::string& eraName) {
    if (hooks.getRulesetEra) {
        return hooks.getRulesetEra(ruleset, eraName);
    }
    const auto eraHooks = Era::getRuntimeHooks();
    if (eraHooks.getRulesetEra) {
        return eraHooks.getRulesetEra(ruleset, eraName);
    }
    const auto uniqueHooks = unique::IHasUniques::getRuntimeHooks();
    if (uniqueHooks.getRulesetEra) {
        return uniqueHooks.getRulesetEra(ruleset, eraName);
    }
    return nullptr;
}

const Ruleset* lookupGameInfoRuleset(const Technology::RuntimeHooks& hooks,
                                     const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    const auto eraHooks = Era::getRuntimeHooks();
    if (eraHooks.getGameInfoRuleset) {
        return eraHooks.getGameInfoRuleset(gameInfo);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoRuleset) {
        return condHooks.getGameInfoRuleset(gameInfo);
    }
    return nullptr;
}

} // namespace

Technology::Technology(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

unique::UniqueTarget Technology::getUniqueTarget() const {
    return unique::UniqueTarget::Tech;
}

TechnologySubCategory Technology::getSubCategory(const Ruleset& ruleset) const {
    return byEra(era(ruleset));
}

int Technology::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

TechnologySubCategory Technology::byEra(const Era* eraObj) {
    if (eraObj == nullptr) {
        return TechnologySubCategory{2000, "Other"};
    }
    return TechnologySubCategory{eraObj->eraNumber, eraObj->name};
}

std::string Technology::era() const {
    if (column == nullptr) {
        throw std::logic_error("Technology '" + name + "' has no TechColumn assigned");
    }
    return column->era;
}

bool Technology::isContinuallyResearchable() const {
    return hasUnique(unique::UniqueType::ResearchableMultipleTimes);
}

std::string Technology::getDescription(const logic::civilization::Civilization& viewingCiv) const {
    const auto hooks = currentTechHooks();
    if (hooks.getDescription) {
        return hooks.getDescription(*this, viewingCiv);
    }
    return "";
}

std::string Technology::makeLink() const {
    return "Technology/" + name;
}

std::vector<nlohmann::json> Technology::getCivilopediaTextLines(const Ruleset& ruleset) const {
    const auto hooks = currentTechHooks();
    if (hooks.getCivilopediaTextLines) {
        return hooks.getCivilopediaTextLines(*this, ruleset);
    }
    return {};
}

const Era* Technology::era(const Ruleset& ruleset) const {
    const auto hooks = currentTechHooks();
    return lookupRulesetEra(hooks, ruleset, era());
}

bool Technology::matchesFilter(std::string_view filter,
                               const unique::GameContext* state,
                               bool multiFilter) const {
    auto matchToken = [&](std::string_view token) -> bool {
        return matchesSingleFilter(token, state) ||
               (state != nullptr && hasTagUnique(token, *state)) ||
               (state == nullptr && hasTagUnique(token));
    };

    if (multiFilter) {
        return evalMultiFilter(filter, matchToken);
    }
    return matchToken(filter);
}

bool Technology::matchesFilter(std::string_view filter,
                               const unique::GameContext& state,
                               bool multiFilter) const {
    return matchesFilter(filter, &state, multiFilter);
}

bool Technology::matchesSingleFilter(std::string_view filter,
                                     const unique::GameContext* state) const {
    if (filter == "All" || filter == "all") {
        return true;
    }
    if (filter == name) {
        return true;
    }
    if (column != nullptr && filter == column->era) {
        return true;
    }
    if (hasTagUnique(filter, state)) {
        return true;
    }
    if (state != nullptr && state->gameInfo != nullptr && column != nullptr) {
        const auto hooks = currentTechHooks();
        if (const Ruleset* ruleset = lookupGameInfoRuleset(hooks, *state->gameInfo)) {
            if (const Era* eraObj = lookupRulesetEra(hooks, *ruleset, column->era)) {
                return eraObj->matchesFilter(filter, state, false);
            }
        }
    }
    return false;
}

bool Technology::matchesSingleFilter(std::string_view filter,
                                     const unique::GameContext& state) const {
    return matchesSingleFilter(filter, &state);
}

bool Technology::uniqueIsRequirementForThisTech(const unique::Unique& unique) const {
    // OnlyAvailableWhen can take multiple conditionals, in which case the true conditional
    // is implicitly the conjunction of all those conditionals.
    // If an OnlyAvailableWhen has multiple conditionals, one of which requires this tech,
    // then IHasUniques::techsRequiredByUniques() will list this tech as required (because it is),
    // but uniqueIsRequirementForThisTech() will *not* identify that OnlyAvailableWhen as a
    // requirement for this tech (because it's more complicated than that).
    return unique.type == unique::UniqueType::OnlyAvailable &&
           unique.modifiers.size() == 1 &&
           unique.modifiers[0].type == unique::UniqueType::ConditionalTech &&
           !unique.modifiers[0].params.empty() &&
           unique.modifiers[0].params[0] == name;
}

bool Technology::uniqueIsNotRequirementForThisTech(const unique::Unique& unique) const {
    return !uniqueIsRequirementForThisTech(unique);
}

void Technology::registerTechColumnJsonHooks() {
    TechColumn::TechnologyJsonHooks hooks;
    hooks.toJson = [](const Technology& tech) {
        return tech.toJson();
    };
    hooks.fromJson = [](const nlohmann::json& j) {
        return std::make_shared<Technology>(Technology::fromJson(j));
    };
    TechColumn::setTechnologyJsonHooks(std::move(hooks));
}

Technology Technology::clone() const {
    return Technology(*this);
}

bool Technology::equals(const Technology& other) const {
    return equalsRulesetObject(other) &&
           cost == other.cost &&
           prerequisites == other.prerequisites &&
           row == other.row &&
           quote == other.quote;
}

nlohmann::json Technology::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Technology::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (cost != 0) {
        j["cost"] = cost;
    }
    if (!prerequisites.empty()) {
        j["prerequisites"] = prerequisites.toVector();
    }
    if (row != 0) {
        j["row"] = row;
    }
    if (!quote.empty()) {
        j["quote"] = quote;
    }
}

void Technology::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    cost = 0;
    prerequisites.clear();
    column = nullptr;
    row = 0;
    quote.clear();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("cost"); it != j.end() && !it->is_null()) {
        cost = parseJsonInt(*it, 0);
    }
    if (const auto it = j.find("prerequisites"); it != j.end() && it->is_array()) {
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                prerequisites.insert(elem.get<std::string>());
            }
        }
    }
    if (const auto it = j.find("row"); it != j.end() && !it->is_null()) {
        row = parseJsonInt(*it, 0);
    }
    if (const auto it = j.find("quote"); it != j.end() && it->is_string()) {
        quote = it->get<std::string>();
    }
}

Technology Technology::fromJson(const nlohmann::json& j) {
    Technology result;
    result.loadFromJson(j);
    return result;
}

void Technology::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(techHooksMutex());
    techHooksSlot() = std::move(hooks);
}

Technology::RuntimeHooks Technology::getRuntimeHooks() {
    return currentTechHooks();
}

void Technology::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(techHooksMutex());
    techHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const Technology& tech) {
    j = tech.toJson();
}

void from_json(const nlohmann::json& j, Technology& tech) {
    tech.loadFromJson(j);
}

} // namespace unciv::models::ruleset::tech
