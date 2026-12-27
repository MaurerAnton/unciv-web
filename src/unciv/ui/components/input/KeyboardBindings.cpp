#include "unciv/ui/components/input/KeyboardBindings.hpp"

#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/metadata/GameSettings.hpp"

namespace unciv::ui::components::input {

KeyboardBindings::KeyboardBindings(
    const unciv::models::metadata::KeyboardBindings& settingsBindings) {
    readFromSettings(settingsBindings);
}

void KeyboardBindings::putJsonElement(std::string_view name, const nlohmann::json& element) {
    if (element.is_object() && element.contains("value") && element.at("value").is_string()) {
        put(name, element.at("value").get<std::string>());
    } else if (element.is_string()) {
        put(name, element.get<std::string>());
    }
}

void KeyboardBindings::put(std::string_view name, std::string_view value) {
    const auto binding = KeyboardBindingUtil::safeValueOf(name);
    if (!binding.has_value()) return;
    put(*binding, value);
}

void KeyboardBindings::put(KeyboardBinding binding, std::string_view value) {
    if (value.empty()) {
        bindings_.erase(binding);
    } else {
        const KeyCharAndCode key = KeyCharAndCode::parse(value);
        if (key != KeyCharAndCode::UNKNOWN) {
            put(binding, key);
        }
    }
}

std::optional<KeyCharAndCode> KeyboardBindings::put(
    KeyboardBinding key, const KeyCharAndCode& value) {
    std::optional<KeyCharAndCode> result;
    if (const auto* existing = bindings_.getPtr(key)) {
        result = *existing;
    }
    if (KeyboardBindingUtil::defaultKey(key) == value) {
        bindings_.erase(key);
    } else {
        bindings_.insertOrAssign(key, value);
    }
    return result;
}

KeyCharAndCode KeyboardBindings::get(KeyboardBinding key) const {
    if (const auto* existing = bindings_.getPtr(key)) {
        return *existing;
    }
    return KeyboardBindingUtil::defaultKey(key);
}

void KeyboardBindings::writeToSettings(unciv::models::metadata::KeyboardBindings& target) const {
    target.clear();
    for (const auto& [binding, key] : bindings_) {
        target.put(KeyboardBindingUtil::name(binding), key.toString());
    }
}

void KeyboardBindings::readFromSettings(const unciv::models::metadata::KeyboardBindings& source) {
    bindings_.clear();
    for (const auto& [name, keySpec] : source.entries()) {
        put(name, keySpec);
    }
}

nlohmann::json KeyboardBindings::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    for (const auto& [binding, key] : bindings_) {
        j[KeyboardBindingUtil::name(binding)] = KeyCharAndCode::Serializer::write(key);
    }
    return j;
}

void KeyboardBindings::read(const nlohmann::json& jsonData) {
    if (!jsonData.is_object() || jsonData.empty()) return;
    for (auto it = jsonData.begin(); it != jsonData.end(); ++it) {
        putJsonElement(it.key(), it.value());
    }
}

KeyboardBindings KeyboardBindings::fromJson(const nlohmann::json& jsonData) {
    KeyboardBindings result;
    result.read(jsonData);
    return result;
}

KeyCharAndCode KeyboardBindings::getGlobal(KeyboardBinding binding) {
    if (!unciv::UncivGame::isCurrentInitialized()) {
        return KeyboardBindingUtil::defaultKey(binding);
    }
    const auto& raw = unciv::GUI::getSettings().keyBindings;
    const auto stored = raw.get(KeyboardBindingUtil::name(binding));
    if (!stored.has_value() || stored->empty()) {
        return KeyboardBindingUtil::defaultKey(binding);
    }
    const KeyCharAndCode parsed = KeyCharAndCode::parse(*stored);
    return parsed != KeyCharAndCode::UNKNOWN ? parsed : KeyboardBindingUtil::defaultKey(binding);
}

void KeyboardBindings::setGlobal(KeyboardBinding binding, const KeyCharAndCode& key) {
    if (!unciv::UncivGame::isCurrentInitialized()) {
        return;
    }
    auto& raw = unciv::GUI::getSettings().keyBindings;
    const std::string& bindingName = KeyboardBindingUtil::name(binding);
    if (KeyboardBindingUtil::defaultKey(binding) == key) {
        raw.remove(bindingName);
    } else {
        raw.put(bindingName, key.toString());
    }
}

KeyboardBindings KeyboardBindings::defaultBindings() {
    if (!unciv::UncivGame::isCurrentInitialized()) {
        return KeyboardBindings{};
    }
    return KeyboardBindings(unciv::GUI::getSettings().keyBindings);
}

void KeyboardBindings::applyDefaultBindings(const KeyboardBindings& bindings) {
    if (!unciv::UncivGame::isCurrentInitialized()) {
        return;
    }
    bindings.writeToSettings(unciv::GUI::getSettings().keyBindings);
}

void to_json(nlohmann::json& j, const KeyboardBindings& bindings) {
    j = bindings.toJson();
}

void from_json(const nlohmann::json& j, KeyboardBindings& bindings) {
    bindings = KeyboardBindings::fromJson(j);
}

} // namespace unciv::ui::components::input
