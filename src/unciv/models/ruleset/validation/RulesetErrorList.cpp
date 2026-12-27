#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/validation/Suppression.hpp"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::validation {

namespace {

std::mutex& rulesetErrorListHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

RulesetErrorList::RuntimeHooks& rulesetErrorListHooksSlot() {
    static RulesetErrorList::RuntimeHooks hooks;
    return hooks;
}

RulesetErrorList::RuntimeHooks currentRulesetErrorListHooks() {
    std::lock_guard<std::mutex> lock(rulesetErrorListHooksMutex());
    return rulesetErrorListHooksSlot();
}

const std::array<RulesetErrorSeverityMetadata, RULESET_ERROR_SEVERITY_COUNT>&
severityMetadataTable() {
    static const std::array<RulesetErrorSeverityMetadata, RULESET_ERROR_SEVERITY_COUNT> kTable = {{
        {RulesetErrorSeverity::OK, "OK", gdx::Color::GREEN, "OtherIcons/Checkmark"},
        {RulesetErrorSeverity::WarningOptionsOnly, "WarningOptionsOnly", gdx::Color::YELLOW,
         "OtherIcons/ExclamationMark"},
        {RulesetErrorSeverity::Warning, "Warning", gdx::Color::YELLOW,
         "OtherIcons/ExclamationMark"},
        {RulesetErrorSeverity::ErrorOptionsOnly, "ErrorOptionsOnly", gdx::Color::ORANGE,
         "OtherIcons/ExclamationMark"},
        {RulesetErrorSeverity::Error, "Error", gdx::Color::RED, "OtherIcons/Stop"}
    }};
    return kTable;
}

// Replaces '<', '>', '[', ']' with U+2329, U+232A, U+27E6, U+27E7 so passing error text
// through tr() does not reorder conditionals or strip placeholder brackets.
std::string escapeBracketsForTranslation(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 16);
    for (char c : text) {
        switch (c) {
            case '<':
                out.append("\xE2\x8C\xA9"); // U+2329 LEFT-POINTING ANGLE BRACKET
                break;
            case '>':
                out.append("\xE2\x8C\xAA"); // U+232A RIGHT-POINTING ANGLE BRACKET
                break;
            case '[':
                out.append("\xE2\x9F\xA6"); // U+27E6 MATHEMATICAL LEFT WHITE SQUARE BRACKET
                break;
            case ']':
                out.append("\xE2\x9F\xA7"); // U+27E7 MATHEMATICAL RIGHT WHITE SQUARE BRACKET
                break;
            default:
                out.push_back(c);
                break;
        }
    }
    return out;
}

} // namespace

// ============================================================================
// RulesetErrorSeverityUtil & free helpers
// ============================================================================

const std::array<RulesetErrorSeverity, RULESET_ERROR_SEVERITY_COUNT>&
RulesetErrorSeverityUtil::entries() {
    static const std::array<RulesetErrorSeverity, RULESET_ERROR_SEVERITY_COUNT> kEntries = {
        RulesetErrorSeverity::OK,
        RulesetErrorSeverity::WarningOptionsOnly,
        RulesetErrorSeverity::Warning,
        RulesetErrorSeverity::ErrorOptionsOnly,
        RulesetErrorSeverity::Error
    };
    return kEntries;
}

const std::array<RulesetErrorSeverity, RULESET_ERROR_SEVERITY_COUNT>&
RulesetErrorSeverityUtil::values() {
    return entries();
}

const RulesetErrorSeverityMetadata& RulesetErrorSeverityUtil::metadata(
    RulesetErrorSeverity severity) {
    const auto idx = static_cast<std::size_t>(severity);
    const auto& table = severityMetadataTable();
    if (idx < table.size()) {
        return table[idx];
    }
    return table.back();
}

const std::string& RulesetErrorSeverityUtil::name(RulesetErrorSeverity severity) {
    return metadata(severity).name;
}

const gdx::Color& RulesetErrorSeverityUtil::color(RulesetErrorSeverity severity) {
    return metadata(severity).color;
}

const std::string& RulesetErrorSeverityUtil::iconName(RulesetErrorSeverity severity) {
    return metadata(severity).iconName;
}

std::optional<RulesetErrorSeverity> RulesetErrorSeverityUtil::safeValueOf(
    std::string_view enumName) {
    for (const auto& entry : severityMetadataTable()) {
        if (entry.name == enumName) {
            return entry.severity;
        }
    }
    return std::nullopt;
}

RulesetErrorSeverity RulesetErrorSeverityUtil::valueOf(std::string_view enumName) {
    if (const auto parsed = safeValueOf(enumName); parsed.has_value()) {
        return *parsed;
    }
    throw std::invalid_argument("Unknown RulesetErrorSeverity: " + std::string(enumName));
}

bool RulesetErrorSeverityUtil::isValid(std::string_view enumName) {
    return safeValueOf(enumName).has_value();
}

nlohmann::json RulesetErrorSeverityUtil::toJson(RulesetErrorSeverity severity) {
    return nlohmann::json(name(severity));
}

RulesetErrorSeverity RulesetErrorSeverityUtil::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return valueOf(j.get_ref<const std::string&>());
    }
    if (j.is_number_integer()) {
        const auto ordinal = j.get<std::int64_t>();
        if (ordinal >= 0 && ordinal < static_cast<std::int64_t>(RULESET_ERROR_SEVERITY_COUNT)) {
            return static_cast<RulesetErrorSeverity>(ordinal);
        }
    }
    throw std::invalid_argument("Invalid RulesetErrorSeverity JSON value: " + j.dump());
}

const RulesetErrorSeverityMetadata& rulesetErrorSeverityMetadata(RulesetErrorSeverity severity) {
    return RulesetErrorSeverityUtil::metadata(severity);
}

const std::string& rulesetErrorSeverityName(RulesetErrorSeverity severity) {
    return RulesetErrorSeverityUtil::name(severity);
}

const gdx::Color& rulesetErrorSeverityColor(RulesetErrorSeverity severity) {
    return RulesetErrorSeverityUtil::color(severity);
}

const std::string& rulesetErrorSeverityIconName(RulesetErrorSeverity severity) {
    return RulesetErrorSeverityUtil::iconName(severity);
}

RulesetErrorSeverity rulesetErrorSeverityValueOf(std::string_view enumName) {
    return RulesetErrorSeverityUtil::valueOf(enumName);
}

std::optional<RulesetErrorSeverity> rulesetErrorSeveritySafeValueOf(std::string_view enumName) {
    return RulesetErrorSeverityUtil::safeValueOf(enumName);
}

const std::string& toString(RulesetErrorSeverity severity) {
    return RulesetErrorSeverityUtil::name(severity);
}

std::ostream& operator<<(std::ostream& os, RulesetErrorSeverity severity) {
    return os << RulesetErrorSeverityUtil::name(severity);
}

void to_json(nlohmann::json& j, RulesetErrorSeverity severity) {
    j = RulesetErrorSeverityUtil::toJson(severity);
}

void from_json(const nlohmann::json& j, RulesetErrorSeverity& severity) {
    severity = RulesetErrorSeverityUtil::fromJson(j);
}

// ============================================================================
// RulesetError
// ============================================================================

RulesetError::RulesetError(std::string textValue, RulesetErrorSeverity severity)
    : text(std::move(textValue)), errorSeverityToReport(severity) {}

std::string RulesetError::toString() const {
    return RulesetErrorSeverityUtil::name(errorSeverityToReport) + ": " + text;
}

nlohmann::json RulesetError::toJson() const {
    return nlohmann::json{
        {"text", text},
        {"errorSeverityToReport", RulesetErrorSeverityUtil::name(errorSeverityToReport)}
    };
}

RulesetError RulesetError::fromJson(const nlohmann::json& j) {
    RulesetError result;
    if (!j.is_object()) {
        return result;
    }
    if (const auto it = j.find("text"); it != j.end() && it->is_string()) {
        result.text = it->get<std::string>();
    }
    if (const auto it = j.find("errorSeverityToReport"); it != j.end() && !it->is_null()) {
        result.errorSeverityToReport = RulesetErrorSeverityUtil::fromJson(*it);
    }
    return result;
}

std::ostream& operator<<(std::ostream& os, const RulesetError& error) {
    return os << error.toString();
}

void to_json(nlohmann::json& j, const RulesetError& error) {
    j = error.toJson();
}

void from_json(const nlohmann::json& j, RulesetError& error) {
    error = RulesetError::fromJson(j);
}

// ============================================================================
// RulesetErrorList
// ============================================================================

void RulesetErrorList::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(rulesetErrorListHooksMutex());
    rulesetErrorListHooksSlot() = std::move(hooks);
}

RulesetErrorList::RuntimeHooks RulesetErrorList::getRuntimeHooks() {
    return currentRulesetErrorListHooks();
}

void RulesetErrorList::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(rulesetErrorListHooksMutex());
    rulesetErrorListHooksSlot() = RuntimeHooks{};
}

std::unordered_set<std::string> RulesetErrorList::extractSuppressionFilters(
    const ModOptions* modOptions) {
    std::unordered_set<std::string> filters;
    if (modOptions == nullptr) {
        return filters;
    }
    for (const unique::Unique* unique : modOptions->getMatchingUniques(
             unique::UniqueType::SuppressWarnings,
             unique::GameContext::ignoreConditionalsContext())) {
        if (unique != nullptr && !unique->params.empty()) {
            filters.insert(unique->params[0]);
        }
    }
    return filters;
}

RulesetErrorList::RulesetErrorList(const Ruleset* ruleset) {
    if (ruleset == nullptr) {
        return;
    }
    const auto hooks = currentRulesetErrorListHooks();
    if (hooks.getRulesetModOptions) {
        globalSuppressionFilters_ = extractSuppressionFilters(hooks.getRulesetModOptions(*ruleset));
    }
}

RulesetErrorList::RulesetErrorList(const Ruleset& ruleset) : RulesetErrorList(&ruleset) {}

RulesetErrorList RulesetErrorList::fromModOptions(const ModOptions& modOptions) {
    RulesetErrorList list;
    list.globalSuppressionFilters_ = extractSuppressionFilters(&modOptions);
    return list;
}

RulesetErrorList RulesetErrorList::withSuppressionFilters(
    std::unordered_set<std::string> suppressionFilters) {
    RulesetErrorList list;
    list.globalSuppressionFilters_ = std::move(suppressionFilters);
    return list;
}

bool RulesetErrorList::add(const RulesetError& element,
                           const unique::IHasUniques* sourceObject,
                           const unique::Unique* sourceUnique) {
    // The dupe check may be faster than the Suppression check, so do it first.
    if (!removeLowerSeverityDuplicate(element)) {
        return false;
    }
    if (Suppression::isErrorSuppressed(globalSuppressionFilters_, sourceObject, sourceUnique,
                                       element)) {
        return false;
    }
    items_.push_back(element);
    return true;
}

bool RulesetErrorList::add(std::string text,
                           RulesetErrorSeverity errorSeverityToReport,
                           const unique::IHasUniques* sourceObject,
                           const unique::Unique* sourceUnique) {
    return add(RulesetError(std::move(text), errorSeverityToReport), sourceObject, sourceUnique);
}

bool RulesetErrorList::add(const RulesetError& element) {
    items_.push_back(element);
    return true;
}

bool RulesetErrorList::addAll(const std::vector<RulesetError>& elements) {
    bool result = false;
    for (const RulesetError& element : elements) {
        if (addWithDuplicateCheck(element)) {
            result = true;
        }
    }
    return result;
}

bool RulesetErrorList::addAll(const RulesetErrorList& elements) {
    if (this == &elements) {
        return false;
    }
    return addAll(elements.items_);
}

RulesetErrorList& RulesetErrorList::operator+=(const RulesetErrorList& elements) {
    addAll(elements);
    return *this;
}

RulesetErrorList& RulesetErrorList::operator+=(const std::vector<RulesetError>& elements) {
    addAll(elements);
    return *this;
}

bool RulesetErrorList::addWithDuplicateCheck(const RulesetError& element) {
    if (!removeLowerSeverityDuplicate(element)) {
        return false;
    }
    items_.push_back(element);
    return true;
}

bool RulesetErrorList::removeLowerSeverityDuplicate(const RulesetError& element) {
    // Suppress duplicates due to the double run of some checks for invariant/specific,
    // without changing collection type or relying on RulesetError value equality.
    const auto it = std::find_if(items_.begin(), items_.end(), [&](const RulesetError& existing) {
        return existing.text == element.text;
    });
    if (it == items_.end()) {
        return true;
    }
    if (it->errorSeverityToReport >= element.errorSeverityToReport) {
        return false;
    }
    items_.erase(it);
    return true;
}

RulesetErrorSeverity RulesetErrorList::getFinalSeverity() const {
    if (items_.empty()) {
        return RulesetErrorSeverity::OK;
    }
    RulesetErrorSeverity maxSeverity = items_.front().errorSeverityToReport;
    for (std::size_t i = 1; i < items_.size(); ++i) {
        if (items_[i].errorSeverityToReport > maxSeverity) {
            maxSeverity = items_[i].errorSeverityToReport;
        }
    }
    return maxSeverity;
}

bool RulesetErrorList::isError() const {
    return getFinalSeverity() == RulesetErrorSeverity::Error;
}

bool RulesetErrorList::isNotOK() const {
    return getFinalSeverity() != RulesetErrorSeverity::OK;
}

bool RulesetErrorList::isWarnUser() const {
    return getFinalSeverity() >= RulesetErrorSeverity::Warning;
}

std::string RulesetErrorList::getErrorText(bool unfiltered) const {
    return getErrorText([unfiltered](const RulesetError& err) {
        return unfiltered || err.errorSeverityToReport > RulesetErrorSeverity::WarningOptionsOnly;
    });
}

std::string RulesetErrorList::getErrorText(
    const std::function<bool(const RulesetError&)>& filter) const {
    std::vector<const RulesetError*> filtered;
    filtered.reserve(items_.size());
    for (const RulesetError& err : items_) {
        if (!filter || filter(err)) {
            filtered.push_back(&err);
        }
    }

    std::stable_sort(filtered.begin(), filtered.end(),
                     [](const RulesetError* a, const RulesetError* b) {
                         return a->errorSeverityToReport > b->errorSeverityToReport;
                     });

    std::string result;
    for (std::size_t i = 0; i < filtered.size(); ++i) {
        if (i > 0) {
            result.push_back('\n');
        }
        const RulesetError& err = *filtered[i];
        result.append(RulesetErrorSeverityUtil::name(err.errorSeverityToReport));
        result.append(": ");
        // This will go through tr(), unavoidably, which will move the conditionals
        // out of place. Prevent via kludge:
        result.append(escapeBracketsForTranslation(err.text));
    }
    return result;
}

RulesetErrorList RulesetErrorList::of(std::string text,
                                      RulesetErrorSeverity severity,
                                      const Ruleset* ruleset,
                                      const unique::IHasUniques* sourceObject,
                                      const unique::Unique* sourceUnique) {
    RulesetErrorList result(ruleset);
    result.add(std::move(text), severity, sourceObject, sourceUnique);
    return result;
}

nlohmann::json RulesetErrorList::toJson() const {
    nlohmann::json arr = nlohmann::json::array();
    for (const RulesetError& err : items_) {
        arr.push_back(err.toJson());
    }
    return arr;
}

RulesetErrorList RulesetErrorList::fromJson(const nlohmann::json& j) {
    RulesetErrorList list;
    const nlohmann::json* arrayPtr = nullptr;
    if (j.is_array()) {
        arrayPtr = &j;
    } else if (j.is_object()) {
        if (const auto it = j.find("items"); it != j.end() && it->is_array()) {
            arrayPtr = &(*it);
        } else if (const auto errIt = j.find("errors"); errIt != j.end() && errIt->is_array()) {
            arrayPtr = &(*errIt);
        }
    }
    if (arrayPtr != nullptr) {
        list.items_.reserve(arrayPtr->size());
        for (const nlohmann::json& elem : *arrayPtr) {
            list.items_.push_back(RulesetError::fromJson(elem));
        }
    }
    return list;
}

void to_json(nlohmann::json& j, const RulesetErrorList& list) {
    j = list.toJson();
}

void from_json(const nlohmann::json& j, RulesetErrorList& list) {
    list = RulesetErrorList::fromJson(j);
}

} // namespace unciv::models::ruleset::validation
