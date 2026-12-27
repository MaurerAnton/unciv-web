#pragma once

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

namespace unciv::screenreader {

enum class ScreenReaderRole {
    Button,
    CheckBox,
    Dropdown,
    Slider,
    TextField
};

/// Returns the untranslated role key corresponding to Kotlin's ScreenReaderRole.text.
std::string screenReaderRoleText(ScreenReaderRole role);

/// Parses a ScreenReaderRole from its enum name or role text.
ScreenReaderRole screenReaderRoleFromString(const std::string& text);

/// One control as a screen reader sees it. Texts are already translated.
///
/// - value: What a dropdown, slider or text field is set to, or the number belonging to a button.
/// - checked: On/off state, std::nullopt for controls that do not have one.
/// - selected: Whether it is the chosen one of several alternatives, std::nullopt if there are none.
/// - expanded: Whether the content belonging to it is shown, std::nullopt if there is none.
struct ScreenReaderNode {
    std::string label;
    ScreenReaderRole role = ScreenReaderRole::Button;
    std::optional<std::string> value = std::nullopt;
    std::optional<bool> checked = std::nullopt;
    std::optional<bool> selected = std::nullopt;
    std::optional<bool> expanded = std::nullopt;
    bool enabled = true;

    ScreenReaderNode() = default;

    ScreenReaderNode(
        std::string label,
        ScreenReaderRole role,
        std::optional<std::string> value = std::nullopt,
        std::optional<bool> checked = std::nullopt,
        std::optional<bool> selected = std::nullopt,
        std::optional<bool> expanded = std::nullopt,
        bool enabled = true,
        std::optional<std::string> spokenOverride = std::nullopt
    );

    /// The whole node as one text, e.g. "Difficulty, dropdown, Prince".
    std::string spokenText() const;

    /// What to say after the player changed it: only the part that can change.
    std::string spokenState() const;

    bool operator==(const ScreenReaderNode& other) const;
    bool operator!=(const ScreenReaderNode& other) const;

    nlohmann::json toJson() const;
    static ScreenReaderNode fromJson(const nlohmann::json& j);

private:
    std::optional<std::string> spokenOverride_ = std::nullopt;

    std::vector<std::string> getStates() const;
};

} // namespace unciv::screenreader
