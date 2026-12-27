#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::models::metadata {
class KeyboardBindings;
} // namespace unciv::models::metadata

namespace unciv::ui::components::input {

/**
 * Manage user-configurable keyboard bindings.
 *
 * A primary settings store lives in `UncivGame::current().settings.keyBindings`
 * (`unciv::models::metadata::KeyboardBindings`), and is read/write accessible through
 * the static `KeyboardBindings::get(binding)` / `KeyboardBindings::set(binding, key)` helpers
 * as well as through typed `KeyboardBindings` instances.
 *
 * Mirrors `com.unciv.ui.components.input.KeyboardBindings`.
 */
class KeyboardBindings {
public:
    using MapType = gdx::OrderedMap<KeyboardBinding, KeyCharAndCode>;
    using iterator = MapType::iterator;
    using const_iterator = MapType::const_iterator;

    KeyboardBindings() = default;

    /** Constructs a typed view initialized from `GameSettings::keyBindings`. */
    explicit KeyboardBindings(const unciv::models::metadata::KeyboardBindings& settingsBindings);

    /**
     * Allows adding entries by `KeyCharAndCode` string representation;
     * an empty `value` resets the binding to default.
     */
    void put(KeyboardBinding binding, std::string_view value);

    /**
     * Adds or replaces a binding or removes it if `value` is the default for `key`.
     * @param key the map key defining the binding
     * @param value the keyboard key to assign
     * @return the previously bound key if any (custom override, not default)
     */
    std::optional<KeyCharAndCode> put(KeyboardBinding key, const KeyCharAndCode& value);

    /** Indexed access returns the default key for missing entries. */
    KeyCharAndCode get(KeyboardBinding key) const;

    /** Operator[] mirroring Kotlin `bindings[key]`. */
    KeyCharAndCode operator[](KeyboardBinding key) const { return get(key); }

    bool remove(KeyboardBinding key) { return bindings_.erase(key); }
    bool containsKey(KeyboardBinding key) const { return bindings_.contains(key); }
    bool empty() const { return bindings_.empty(); }
    std::size_t size() const { return bindings_.size(); }
    void clear() { bindings_.clear(); }

    iterator begin() { return bindings_.begin(); }
    iterator end() { return bindings_.end(); }
    const_iterator begin() const { return bindings_.begin(); }
    const_iterator end() const { return bindings_.end(); }
    const_iterator cbegin() const { return bindings_.cbegin(); }
    const_iterator cend() const { return bindings_.cend(); }

    bool operator==(const KeyboardBindings& other) const { return bindings_ == other.bindings_; }
    bool operator!=(const KeyboardBindings& other) const { return !(*this == other); }

    /** Writes this map back to a `GameSettings::keyBindings` store. */
    void writeToSettings(unciv::models::metadata::KeyboardBindings& target) const;

    /** Reads custom overrides from a `GameSettings::keyBindings` store. */
    void readFromSettings(const unciv::models::metadata::KeyboardBindings& source);

    /**
     * Serializes as minimal `{"BindingName": "KeyString", ...}` object,
     * mirroring `KeyboardBindings.write(Json)`.
     */
    nlohmann::json toJson() const;

    /**
     * Deserializes from a JSON object (supporting both flat strings and legacy `{"value": "..."}`),
     * mirroring `KeyboardBindings.read(Json, JsonValue)`.
     */
    void read(const nlohmann::json& jsonData);
    static KeyboardBindings fromJson(const nlohmann::json& jsonData);

    // Companion object convenience shortcuts mirroring `KeyboardBindings[binding]` globally.
    static KeyCharAndCode getGlobal(KeyboardBinding binding);
    static void setGlobal(KeyboardBinding binding, const KeyCharAndCode& key);

    /** Returns a snapshot of the global settings key bindings (or default bindings if uninitialized). */
    static KeyboardBindings defaultBindings();

    /** Replaces the global settings key bindings from [bindings]. */
    static void applyDefaultBindings(const KeyboardBindings& bindings);

private:
    void put(std::string_view name, std::string_view value);
    void putJsonElement(std::string_view name, const nlohmann::json& element);

    MapType bindings_;
};

void to_json(nlohmann::json& j, const KeyboardBindings& bindings);
void from_json(const nlohmann::json& j, KeyboardBindings& bindings);

} // namespace unciv::ui::components::input
