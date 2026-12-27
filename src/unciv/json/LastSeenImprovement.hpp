#pragma once

#include "gdx/Math.hpp"
#include "unciv/json/UncivJson.hpp"

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::json {

/**
 * Dedicated hash map with gdx::Vector2 keys for Civilization.lastSeenImprovement.
 *
 * Mirrors com.unciv.json.LastSeenImprovement (which implements MutableMap,
 * IsPartOfGameInfoSerialization, and Json.Serializable):
 *
 * Deals with the problem that serialization converts map keys to strings as
 * JSON object field names (e.g. "(3,-2)") and generic deserialization cannot
 * convert them back, by implementing JsonSerializable and parsing key strings
 * explicitly.
 */
class LastSeenImprovement : public JsonSerializable {
public:
    using KeyType = gdx::Vector2;
    using ValueType = std::string;
    using MapType = std::unordered_map<gdx::Vector2, std::string>;

    using key_type = MapType::key_type;
    using mapped_type = MapType::mapped_type;
    using value_type = MapType::value_type;
    using size_type = MapType::size_type;
    using iterator = MapType::iterator;
    using const_iterator = MapType::const_iterator;

    /** Marker corresponding to com.unciv.logic.IsPartOfGameInfoSerialization. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    LastSeenImprovement() = default;
    explicit LastSeenImprovement(MapType map);
    LastSeenImprovement(std::initializer_list<std::pair<const gdx::Vector2, std::string>> init);

    // --- JsonSerializable & nlohmann::json serialization ---

    void write(UncivJson& json) const override;
    void read(const UncivJson& json, const nlohmann::json& jsonData) override;

    nlohmann::json toJson() const;
    static LastSeenImprovement fromJson(const nlohmann::json& jsonData);

    // --- Map access & mutation (Kotlin MutableMap + C++ STL parity) ---

    std::string& operator[](const gdx::Vector2& key);
    std::string& at(const gdx::Vector2& key);
    const std::string& at(const gdx::Vector2& key) const;

    std::optional<std::string> get(const gdx::Vector2& key) const;
    std::string* getPtr(const gdx::Vector2& key);
    const std::string* getPtr(const gdx::Vector2& key) const;

    std::optional<std::string> put(const gdx::Vector2& key, const std::string& value);
    std::optional<std::string> put(const gdx::Vector2& key, std::string&& value);
    void putAll(const LastSeenImprovement& other);
    void putAll(const MapType& other);

    std::optional<std::string> remove(const gdx::Vector2& key);
    size_type erase(const gdx::Vector2& key);
    iterator erase(const_iterator pos);
    void clear();

    bool containsKey(const gdx::Vector2& key) const;
    bool containsValue(const std::string& value) const;
    bool contains(const gdx::Vector2& key) const;
    size_type count(const gdx::Vector2& key) const;

    iterator find(const gdx::Vector2& key);
    const_iterator find(const gdx::Vector2& key) const;

    bool empty() const noexcept;
    bool isEmpty() const noexcept;
    size_type size() const noexcept;

    std::vector<gdx::Vector2> keys() const;
    std::vector<std::string> values() const;
    std::vector<std::pair<gdx::Vector2, std::string>> entries() const;
    std::vector<std::pair<gdx::Vector2, std::string>> toList() const;

    MapType& backingMap() noexcept { return map_; }
    const MapType& backingMap() const noexcept { return map_; }

    iterator begin() noexcept { return map_.begin(); }
    iterator end() noexcept { return map_.end(); }
    const_iterator begin() const noexcept { return map_.begin(); }
    const_iterator end() const noexcept { return map_.end(); }
    const_iterator cbegin() const noexcept { return map_.cbegin(); }
    const_iterator cend() const noexcept { return map_.cend(); }

    // --- Equality & hashing (mirrors LastSeenImprovement.equals / hashCode) ---

    bool operator==(const LastSeenImprovement& other) const;
    bool operator!=(const LastSeenImprovement& other) const;
    bool operator==(const MapType& other) const;
    bool operator!=(const MapType& other) const;

    friend bool operator==(const MapType& lhs, const LastSeenImprovement& rhs);
    friend bool operator!=(const MapType& lhs, const LastSeenImprovement& rhs);

    std::size_t hashCode() const noexcept;

    // --- Coordinate key string helpers (mirrors toVector2 / toHexCoord / toPrettyString) ---

    /** Parses "(x,y)" or "x,y" preserving floating-point components. */
    static gdx::Vector2 parseVector2(std::string_view text);

    /**
     * Parses "(x,y)" or "(x.0,y.0)" truncating each coordinate to integer
     * values, matching LastSeenImprovement.kt's String.toHexCoord().
     */
    static gdx::Vector2 parseHexCoord(std::string_view text);

    /** Formats a coordinate key as "(x,y)", matching HexCoord.toPrettyString(). */
    static std::string formatKey(const gdx::Vector2& key);

private:
    MapType map_;
};

bool operator==(const LastSeenImprovement::MapType& lhs, const LastSeenImprovement& rhs);
bool operator!=(const LastSeenImprovement::MapType& lhs, const LastSeenImprovement& rhs);

void to_json(nlohmann::json& j, const LastSeenImprovement& value);
void from_json(const nlohmann::json& j, LastSeenImprovement& value);

} // namespace unciv::json

namespace std {
template <>
struct hash<unciv::json::LastSeenImprovement> {
    std::size_t operator()(const unciv::json::LastSeenImprovement& value) const noexcept {
        return value.hashCode();
    }
};
} // namespace std
