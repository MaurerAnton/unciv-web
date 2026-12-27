#include "unciv/screenreader/ScreenReaderNode.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/screenreader/SpokenText.hpp"

#include <utility>

namespace unciv::screenreader {

std::string screenReaderRoleText(ScreenReaderRole role) {
    switch (role) {
        case ScreenReaderRole::Button:
            return "button";
        case ScreenReaderRole::CheckBox:
            return "checkbox";
        case ScreenReaderRole::Dropdown:
            return "dropdown";
        case ScreenReaderRole::Slider:
            return "slider";
        case ScreenReaderRole::TextField:
            return "text box";
    }
    return "button";
}

ScreenReaderRole screenReaderRoleFromString(const std::string& text) {
    if (text == "Button" || text == "button") return ScreenReaderRole::Button;
    if (text == "CheckBox" || text == "checkbox") return ScreenReaderRole::CheckBox;
    if (text == "Dropdown" || text == "dropdown") return ScreenReaderRole::Dropdown;
    if (text == "Slider" || text == "slider") return ScreenReaderRole::Slider;
    if (text == "TextField" || text == "text box") return ScreenReaderRole::TextField;
    return ScreenReaderRole::Button;
}

ScreenReaderNode::ScreenReaderNode(
    std::string labelIn,
    ScreenReaderRole roleIn,
    std::optional<std::string> valueIn,
    std::optional<bool> checkedIn,
    std::optional<bool> selectedIn,
    std::optional<bool> expandedIn,
    bool enabledIn,
    std::optional<std::string> spokenOverrideIn
)
    : label(std::move(labelIn)),
      role(roleIn),
      value(std::move(valueIn)),
      checked(checkedIn),
      selected(selectedIn),
      expanded(expandedIn),
      enabled(enabledIn),
      spokenOverride_(std::move(spokenOverrideIn)) {}

std::string ScreenReaderNode::spokenText() const {
    if (spokenOverride_.has_value()) {
        return *spokenOverride_;
    }

    std::vector<std::string> parts;
    parts.push_back(label);

    if (role == ScreenReaderRole::Button && value.has_value() && !value->empty()) {
        parts.push_back(*value);
    }

    parts.push_back(SpokenText::translate(screenReaderRoleText(role)));

    if (role != ScreenReaderRole::Button && value.has_value()) {
        parts.push_back(value->empty() ? SpokenText::translate("blank") : *value);
    }

    auto states = getStates();
    parts.insert(parts.end(), states.begin(), states.end());

    if (!enabled) {
        parts.push_back(SpokenText::translate("unavailable"));
    }

    return gdx::str::join(parts, ", ");
}

std::string ScreenReaderNode::spokenState() const {
    std::vector<std::string> parts;
    if (value.has_value()) {
        parts.push_back(*value);
    }
    auto states = getStates();
    parts.insert(parts.end(), states.begin(), states.end());
    return gdx::str::join(parts, ", ");
}

std::vector<std::string> ScreenReaderNode::getStates() const {
    std::vector<std::string> states;
    if (checked.has_value() && *checked) {
        states.push_back(SpokenText::translate("checked"));
    }
    if (checked.has_value() && !*checked) {
        states.push_back(SpokenText::translate("not checked"));
    }
    if (selected.has_value() && *selected) {
        states.push_back(SpokenText::translate("selected"));
    }
    if (expanded.has_value() && *expanded) {
        states.push_back(SpokenText::translate("expanded"));
    }
    if (expanded.has_value() && !*expanded) {
        states.push_back(SpokenText::translate("collapsed"));
    }
    return states;
}

bool ScreenReaderNode::operator==(const ScreenReaderNode& other) const {
    return label == other.label &&
           role == other.role &&
           value == other.value &&
           checked == other.checked &&
           selected == other.selected &&
           expanded == other.expanded &&
           enabled == other.enabled &&
           spokenOverride_ == other.spokenOverride_;
}

bool ScreenReaderNode::operator!=(const ScreenReaderNode& other) const {
    return !(*this == other);
}

nlohmann::json ScreenReaderNode::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["label"] = label;
    j["role"] = screenReaderRoleText(role);
    if (value.has_value()) j["value"] = *value;
    if (checked.has_value()) j["checked"] = *checked;
    if (selected.has_value()) j["selected"] = *selected;
    if (expanded.has_value()) j["expanded"] = *expanded;
    j["enabled"] = enabled;
    if (spokenOverride_.has_value()) j["spokenOverride"] = *spokenOverride_;
    return j;
}

ScreenReaderNode ScreenReaderNode::fromJson(const nlohmann::json& j) {
    std::string parsedLabel = j.value("label", std::string{});
    ScreenReaderRole parsedRole = screenReaderRoleFromString(j.value("role", std::string("button")));
    std::optional<std::string> parsedValue;
    if (j.contains("value") && j["value"].is_string()) {
        parsedValue = j["value"].get<std::string>();
    }
    std::optional<bool> parsedChecked;
    if (j.contains("checked") && j["checked"].is_boolean()) {
        parsedChecked = j["checked"].get<bool>();
    }
    std::optional<bool> parsedSelected;
    if (j.contains("selected") && j["selected"].is_boolean()) {
        parsedSelected = j["selected"].get<bool>();
    }
    std::optional<bool> parsedExpanded;
    if (j.contains("expanded") && j["expanded"].is_boolean()) {
        parsedExpanded = j["expanded"].get<bool>();
    }
    bool parsedEnabled = j.value("enabled", true);
    std::optional<std::string> parsedSpokenOverride;
    if (j.contains("spokenOverride") && j["spokenOverride"].is_string()) {
        parsedSpokenOverride = j["spokenOverride"].get<std::string>();
    }
    return ScreenReaderNode(
        std::move(parsedLabel),
        parsedRole,
        std::move(parsedValue),
        parsedChecked,
        parsedSelected,
        parsedExpanded,
        parsedEnabled,
        std::move(parsedSpokenOverride)
    );
}

} // namespace unciv::screenreader
