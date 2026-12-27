#include "unciv/json/LastSeenImprovement.hpp"

#include "gdx/KotlinCompat.hpp"

#include <cmath>
#include <limits>
#include <locale>
#include <sstream>

namespace unciv::json {

namespace {

float normalizeZero(float v) noexcept {
    return v == 0.0f ? 0.0f : v;
}

std::pair<float, float> parseCoordPair(std::string_view text) {
    std::string_view stripped = text;
    if (stripped.size() >= 2 && stripped.front() == '(' && stripped.back() == ')') {
        stripped = stripped.substr(1, stripped.size() - 2);
    }

    const std::size_t commaPos = stripped.find(',');
    if (commaPos == std::string_view::npos) {
        throw SerializationException("Invalid LastSeenImprovement coordinate key: " +
                                     std::string(text));
    }

    const std::string_view xPart = stripped.substr(0, commaPos);
    const std::string_view yPart = stripped.substr(commaPos + 1);
    const auto fx = gdx::str::toFloatOrNull(xPart);
    const auto fy = gdx::str::toFloatOrNull(yPart);
    if (!fx || !fy) {
        throw SerializationException("Could not parse LastSeenImprovement coordinate key: " +
                                     std::string(text));
    }
    return {normalizeZero(*fx), normalizeZero(*fy)};
}

} // namespace

LastSeenImprovement::LastSeenImprovement(MapType map) : map_(std::move(map)) {}

LastSeenImprovement::LastSeenImprovement(
    std::initializer_list<std::pair<const gdx::Vector2, std::string>> init)
    : map_(init) {}

void LastSeenImprovement::write(UncivJson& json) const {
    for (const auto& [key, value] : map_) {
        const std::string name = formatKey(key);
        json.writeValue(name, value);
    }
}

void LastSeenImprovement::read(const UncivJson& json, const nlohmann::json& jsonData) {
    (void)json;
    if (jsonData.is_null()) return;
    if (!jsonData.is_object()) {
        throw SerializationException("Expected JSON object for LastSeenImprovement, got: " +
                                     jsonData.dump());
    }

    for (const auto& [entryName, entryValue] : jsonData.items()) {
        if (entryValue.is_null()) continue;
        const gdx::Vector2 key = parseHexCoord(entryName);
        std::string value;
        if (entryValue.is_string()) {
            value = entryValue.get<std::string>();
        } else if (entryValue.is_object()) {
            if (!entryValue.contains("value") || entryValue.at("value").is_null()) {
                continue;
            }
            const auto& inner = entryValue.at("value");
            value = inner.is_string() ? inner.get<std::string>() : inner.dump();
        } else {
            value = entryValue.dump();
        }
        put(key, std::move(value));
    }
}

nlohmann::json LastSeenImprovement::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    for (const auto& [key, value] : map_) {
        obj[formatKey(key)] = value;
    }
    return obj;
}

LastSeenImprovement LastSeenImprovement::fromJson(const nlohmann::json& jsonData) {
    LastSeenImprovement result;
    UncivJson dummy(OutputType::Json);
    result.read(dummy, jsonData);
    return result;
}

std::string& LastSeenImprovement::operator[](const gdx::Vector2& key) {
    return map_[key];
}

std::string& LastSeenImprovement::at(const gdx::Vector2& key) {
    return map_.at(key);
}

const std::string& LastSeenImprovement::at(const gdx::Vector2& key) const {
    return map_.at(key);
}

std::optional<std::string> LastSeenImprovement::get(const gdx::Vector2& key) const {
    auto it = map_.find(key);
    if (it == map_.end()) return std::nullopt;
    return it->second;
}

std::string* LastSeenImprovement::getPtr(const gdx::Vector2& key) {
    auto it = map_.find(key);
    return it == map_.end() ? nullptr : &it->second;
}

const std::string* LastSeenImprovement::getPtr(const gdx::Vector2& key) const {
    auto it = map_.find(key);
    return it == map_.end() ? nullptr : &it->second;
}

std::optional<std::string> LastSeenImprovement::put(const gdx::Vector2& key,
                                                    const std::string& value) {
    auto it = map_.find(key);
    if (it != map_.end()) {
        std::string previous = std::move(it->second);
        it->second = value;
        return previous;
    }
    map_.emplace(key, value);
    return std::nullopt;
}

std::optional<std::string> LastSeenImprovement::put(const gdx::Vector2& key, std::string&& value) {
    auto it = map_.find(key);
    if (it != map_.end()) {
        std::string previous = std::move(it->second);
        it->second = std::move(value);
        return previous;
    }
    map_.emplace(key, std::move(value));
    return std::nullopt;
}

void LastSeenImprovement::putAll(const LastSeenImprovement& other) {
    putAll(other.map_);
}

void LastSeenImprovement::putAll(const MapType& other) {
    for (const auto& [k, v] : other) {
        map_[k] = v;
    }
}

std::optional<std::string> LastSeenImprovement::remove(const gdx::Vector2& key) {
    auto it = map_.find(key);
    if (it == map_.end()) return std::nullopt;
    std::string previous = std::move(it->second);
    map_.erase(it);
    return previous;
}

LastSeenImprovement::size_type LastSeenImprovement::erase(const gdx::Vector2& key) {
    return map_.erase(key);
}

LastSeenImprovement::iterator LastSeenImprovement::erase(const_iterator pos) {
    return map_.erase(pos);
}

void LastSeenImprovement::clear() {
    map_.clear();
}

bool LastSeenImprovement::containsKey(const gdx::Vector2& key) const {
    return map_.find(key) != map_.end();
}

bool LastSeenImprovement::containsValue(const std::string& value) const {
    for (const auto& [k, v] : map_) {
        (void)k;
        if (v == value) return true;
    }
    return false;
}

bool LastSeenImprovement::contains(const gdx::Vector2& key) const {
    return containsKey(key);
}

LastSeenImprovement::size_type LastSeenImprovement::count(const gdx::Vector2& key) const {
    return map_.count(key);
}

LastSeenImprovement::iterator LastSeenImprovement::find(const gdx::Vector2& key) {
    return map_.find(key);
}

LastSeenImprovement::const_iterator LastSeenImprovement::find(const gdx::Vector2& key) const {
    return map_.find(key);
}

bool LastSeenImprovement::empty() const noexcept {
    return map_.empty();
}

bool LastSeenImprovement::isEmpty() const noexcept {
    return map_.empty();
}

LastSeenImprovement::size_type LastSeenImprovement::size() const noexcept {
    return map_.size();
}

std::vector<gdx::Vector2> LastSeenImprovement::keys() const {
    std::vector<gdx::Vector2> out;
    out.reserve(map_.size());
    for (const auto& [k, v] : map_) {
        (void)v;
        out.push_back(k);
    }
    return out;
}

std::vector<std::string> LastSeenImprovement::values() const {
    std::vector<std::string> out;
    out.reserve(map_.size());
    for (const auto& [k, v] : map_) {
        (void)k;
        out.push_back(v);
    }
    return out;
}

std::vector<std::pair<gdx::Vector2, std::string>> LastSeenImprovement::entries() const {
    std::vector<std::pair<gdx::Vector2, std::string>> out;
    out.reserve(map_.size());
    for (const auto& kv : map_) {
        out.emplace_back(kv.first, kv.second);
    }
    return out;
}

std::vector<std::pair<gdx::Vector2, std::string>> LastSeenImprovement::toList() const {
    return entries();
}

bool LastSeenImprovement::operator==(const LastSeenImprovement& other) const {
    return map_ == other.map_;
}

bool LastSeenImprovement::operator!=(const LastSeenImprovement& other) const {
    return map_ != other.map_;
}

bool LastSeenImprovement::operator==(const MapType& other) const {
    return map_ == other;
}

bool LastSeenImprovement::operator!=(const MapType& other) const {
    return map_ != other;
}

bool operator==(const LastSeenImprovement::MapType& lhs, const LastSeenImprovement& rhs) {
    return lhs == rhs.map_;
}

bool operator!=(const LastSeenImprovement::MapType& lhs, const LastSeenImprovement& rhs) {
    return lhs != rhs.map_;
}

std::size_t LastSeenImprovement::hashCode() const noexcept {
    // Order-independent hash matching Java AbstractMap.hashCode() semantics:
    // sum of (hash(key) ^ hash(value)) over all entries.
    std::size_t total = 0;
    const std::hash<gdx::Vector2> keyHasher;
    const std::hash<std::string> valHasher;
    for (const auto& [k, v] : map_) {
        total += (keyHasher(k) ^ valHasher(v));
    }
    return total;
}

gdx::Vector2 LastSeenImprovement::parseVector2(std::string_view text) {
    const auto [fx, fy] = parseCoordPair(text);
    return gdx::Vector2(fx, fy);
}

gdx::Vector2 LastSeenImprovement::parseHexCoord(std::string_view text) {
    const auto [fx, fy] = parseCoordPair(text);
    return gdx::Vector2(static_cast<int>(fx), static_cast<int>(fy));
}

std::string LastSeenImprovement::formatKey(const gdx::Vector2& key) {
    const float x = normalizeZero(key.x);
    const float y = normalizeZero(key.y);
    const auto isIntRepresentable = [](float v) {
        const double asDouble = static_cast<double>(v);
        return std::isfinite(v) && std::trunc(v) == v &&
               asDouble >= static_cast<double>(std::numeric_limits<int>::min()) &&
               asDouble <= static_cast<double>(std::numeric_limits<int>::max());
    };

    if (isIntRepresentable(x) && isIntRepresentable(y)) {
        return "(" + std::to_string(static_cast<int>(x)) + "," +
               std::to_string(static_cast<int>(y)) + ")";
    }

    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << '(' << x << ',' << y << ')';
    return oss.str();
}

void to_json(nlohmann::json& j, const LastSeenImprovement& value) {
    j = value.toJson();
}

void from_json(const nlohmann::json& j, LastSeenImprovement& value) {
    value = LastSeenImprovement::fromJson(j);
}

} // namespace unciv::json
