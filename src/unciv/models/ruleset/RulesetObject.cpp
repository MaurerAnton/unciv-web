#include "unciv/models/ruleset/RulesetObject.hpp"

#include <iterator>
#include <mutex>
#include <utility>

namespace unciv::models::ruleset {

namespace {

std::mutex& rulesetObjectHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

IRulesetObject::RuntimeHooks& rulesetObjectHooksSlot() {
    static IRulesetObject::RuntimeHooks hooks;
    return hooks;
}

IRulesetObject::RuntimeHooks currentRulesetObjectHooks() {
    std::lock_guard<std::mutex> lock(rulesetObjectHooksMutex());
    return rulesetObjectHooksSlot();
}

bool formattedLineJsonIsEmpty(const nlohmann::json& line) {
    if (line.is_string()) {
        return line.get_ref<const std::string&>().empty();
    }
    if (!line.is_object()) {
        return true;
    }

    auto hasNonEmptyString = [&](const char* key) {
        const auto it = line.find(key);
        return it != line.end() && it->is_string() && !it->get_ref<const std::string&>().empty();
    };
    auto hasTrueBool = [&](const char* key) {
        const auto it = line.find(key);
        return it != line.end() && it->is_boolean() && it->get<bool>();
    };

    return !hasNonEmptyString("text") &&
           !hasNonEmptyString("extraImage") &&
           !hasTrueBool("starred") &&
           !hasNonEmptyString("icon") &&
           !hasNonEmptyString("link") &&
           !hasTrueBool("separator");
}

bool formattedLineJsonHasLink(const nlohmann::json& line) {
    if (!line.is_object()) {
        return false;
    }
    const auto it = line.find("link");
    return it != line.end() && it->is_string() && !it->get_ref<const std::string&>().empty();
}

} // namespace

// ============================================================================
// IRulesetObject
// ============================================================================

void IRulesetObject::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(rulesetObjectHooksMutex());
    rulesetObjectHooksSlot() = std::move(hooks);
}

IRulesetObject::RuntimeHooks IRulesetObject::getRuntimeHooks() {
    return currentRulesetObjectHooks();
}

void IRulesetObject::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(rulesetObjectHooksMutex());
    rulesetObjectHooksSlot() = RuntimeHooks{};
}

const std::string& IRulesetObject::getOriginRuleset() const {
    return originRuleset;
}

void IRulesetObject::setOriginRuleset(const std::string& rulesetName) {
    originRuleset = rulesetName;
}

std::string IRulesetObject::toString() const {
    return name;
}

std::string IRulesetObject::getIconName() const {
    return name;
}

int IRulesetObject::getSortGroup(const Ruleset& ruleset) const {
    (void)ruleset;
    return 0;
}

std::optional<nlohmann::json> IRulesetObject::getCivilopediaTextHeader() const {
    nlohmann::json header = nlohmann::json::object();
    header["text"] = name;
    header["icon"] = makeLink();
    header["header"] = 2;
    return header;
}

std::vector<nlohmann::json> IRulesetObject::getCivilopediaTextLines(const Ruleset& ruleset) const {
    (void)ruleset;
    return {};
}

std::vector<nlohmann::json> IRulesetObject::assembleCivilopediaTextLines(
    const Ruleset& ruleset) const {
    std::vector<nlohmann::json> result;
    bool middleDone = false;
    bool outerNotEmpty = false;

    if (const auto header = getCivilopediaTextHeader(); header.has_value()) {
        result.push_back(*header);
        result.push_back(nlohmann::json{{"separator", true}});
    }

    auto appendAutoLines = [&]() {
        std::vector<nlohmann::json> generated = getCivilopediaTextLines(ruleset);
        result.insert(result.end(),
                      std::make_move_iterator(generated.begin()),
                      std::make_move_iterator(generated.end()));
    };

    for (const nlohmann::json& next : civilopediaText) {
        if (!middleDone && !formattedLineJsonIsEmpty(next) && formattedLineJsonHasLink(next)) {
            middleDone = true;
            if (outerNotEmpty) {
                result.push_back(nlohmann::json::object());
            }
            appendAutoLines();
            result.push_back(nlohmann::json::object());
        }
        outerNotEmpty = true;
        result.push_back(next);
    }

    if (!middleDone) {
        if (outerNotEmpty) {
            result.push_back(nlohmann::json::object());
        }
        appendAutoLines();
    }

    const auto hooks = currentRulesetObjectHooks();
    const std::size_t modsCount = hooks.getRulesetModsCount ? hooks.getRulesetModsCount(ruleset) : 0;
    if (modsCount > 1 && !originRuleset.empty()) {
        result.push_back(nlohmann::json::object());
        result.push_back(nlohmann::json{
            {"text", "Mod: [" + originRuleset + "]"},
            {"starred", true},
            {"color", "#daa520"}
        });
    }

    return result;
}

void IRulesetObject::writeRulesetObjectFieldsToJson(nlohmann::json& j) const {
    if (!j.is_object()) {
        j = nlohmann::json::object();
    }
    if (!uniques.empty()) {
        j["uniques"] = uniques;
    }
    if (!civilopediaText.empty()) {
        j["civilopediaText"] = civilopediaText;
    }
    if (!originRuleset.empty()) {
        j["originRuleset"] = originRuleset;
    }
}

void IRulesetObject::loadRulesetObjectFieldsFromJson(const nlohmann::json& j) {
    uniques.clear();
    civilopediaText.clear();
    originRuleset.clear();
    invalidateUniqueCaches();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("uniques"); it != j.end() && it->is_array()) {
        uniques.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                uniques.push_back(elem.get<std::string>());
            }
        }
    }

    if (const auto it = j.find("civilopediaText"); it != j.end() && it->is_array()) {
        civilopediaText.reserve(it->size());
        for (const auto& elem : *it) {
            civilopediaText.push_back(elem);
        }
    }

    if (const auto it = j.find("originRuleset"); it != j.end() && it->is_string()) {
        originRuleset = it->get<std::string>();
    }
}

nlohmann::json IRulesetObject::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void IRulesetObject::writeToJson(nlohmann::json& j) const {
    if (!j.is_object()) {
        j = nlohmann::json::object();
    }
    if (!name.empty()) {
        j["name"] = name;
    }
    writeRulesetObjectFieldsToJson(j);
}

void IRulesetObject::loadFromJson(const nlohmann::json& j) {
    name.clear();
    if (j.is_object()) {
        if (const auto it = j.find("name"); it != j.end() && it->is_string()) {
            name = it->get<std::string>();
        }
    }
    loadRulesetObjectFieldsFromJson(j);
}

// ============================================================================
// RulesetObject
// ============================================================================

RulesetObject::RulesetObject(std::string nameValue) {
    this->name = std::move(nameValue);
}

const std::vector<unique::Unique>& RulesetObject::uniqueObjects() const {
    return unique::IHasUniques::uniqueObjects();
}

const unique::UniqueMap& RulesetObject::uniqueMap() const {
    return unique::IHasUniques::uniqueMap();
}

std::string RulesetObject::toString() const {
    return name;
}

bool RulesetObject::equalsRulesetObject(const RulesetObject& other) const {
    return name == other.name &&
           originRuleset == other.originRuleset &&
           uniques == other.uniques &&
           civilopediaText == other.civilopediaText;
}

nlohmann::json RulesetObject::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void RulesetObject::writeToJson(nlohmann::json& j) const {
    IRulesetObject::writeToJson(j);
}

void RulesetObject::loadFromJson(const nlohmann::json& j) {
    IRulesetObject::loadFromJson(j);
}

// ============================================================================
// RulesetStatsObject
// ============================================================================

RulesetStatsObject::RulesetStatsObject(std::string nameValue) {
    this->name = std::move(nameValue);
}

RulesetStatsObject::RulesetStatsObject(std::string nameValue, const stats::Stats& stats)
    : stats::NamedStats("", stats) {
    this->name = std::move(nameValue);
}

RulesetStatsObject& RulesetStatsObject::operator=(const RulesetStatsObject& other) {
    if (this != &other) {
        stats::Stats::operator=(other);
        stats::INamed::operator=(other);
        uniques = other.uniques;
        invalidateUniqueCaches();
        originRuleset = other.originRuleset;
        civilopediaText = other.civilopediaText;
    }
    return *this;
}

RulesetStatsObject& RulesetStatsObject::operator=(RulesetStatsObject&& other) noexcept {
    if (this != &other) {
        stats::Stats::operator=(std::move(other));
        stats::INamed::operator=(std::move(other));
        uniques = std::move(other.uniques);
        invalidateUniqueCaches();
        other.invalidateUniqueCaches();
        originRuleset = std::move(other.originRuleset);
        civilopediaText = std::move(other.civilopediaText);
    }
    return *this;
}

const std::vector<unique::Unique>& RulesetStatsObject::uniqueObjects() const {
    return unique::IHasUniques::uniqueObjects();
}

const unique::UniqueMap& RulesetStatsObject::uniqueMap() const {
    return unique::IHasUniques::uniqueMap();
}

std::string RulesetStatsObject::toString() const {
    return name;
}

bool RulesetStatsObject::equalsRulesetStatsObject(const RulesetStatsObject& other) const {
    return stats::NamedStats::equals(other) &&
           originRuleset == other.originRuleset &&
           uniques == other.uniques &&
           civilopediaText == other.civilopediaText;
}

nlohmann::json RulesetStatsObject::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void RulesetStatsObject::writeToJson(nlohmann::json& j) const {
    stats::NamedStats::writeToJson(j);
    writeRulesetObjectFieldsToJson(j);
}

void RulesetStatsObject::loadFromJson(const nlohmann::json& j) {
    stats::NamedStats::loadFromJson(j);
    loadRulesetObjectFieldsFromJson(j);
}

// ============================================================================
// nlohmann::json ADL hooks
// ============================================================================

void to_json(nlohmann::json& j, const IRulesetObject& obj) {
    j = obj.toJson();
}

void from_json(const nlohmann::json& j, IRulesetObject& obj) {
    obj.loadFromJson(j);
}

void to_json(nlohmann::json& j, const RulesetObject& obj) {
    j = obj.toJson();
}

void from_json(const nlohmann::json& j, RulesetObject& obj) {
    obj.loadFromJson(j);
}

void to_json(nlohmann::json& j, const RulesetStatsObject& obj) {
    j = obj.toJson();
}

void from_json(const nlohmann::json& j, RulesetStatsObject& obj) {
    obj.loadFromJson(j);
}

} // namespace unciv::models::ruleset
