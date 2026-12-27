#include "unciv/logic/map/MapSize.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/HexMath.hpp"

#include <cstdint>
#include <ostream>
#include <utility>

namespace unciv::logic::map {

namespace {

const std::array<MapSize::PredefinedInfo, MapSize::PREDEFINED_COUNT>& predefinedTable() {
    static const std::array<MapSize::PredefinedInfo, MapSize::PREDEFINED_COUNT> kTable = {{
        {MapSize::Predefined::Tiny, "Tiny", 10, 23, 15, 1.0f, 0.05f, 0.1f},
        {MapSize::Predefined::Small, "Small", 15, 33, 21, 1.0f, 0.05f, 0.1f},
        {MapSize::Predefined::Medium, "Medium", 20, 44, 29, 1.1f, 0.05f, 0.1f},
        {MapSize::Predefined::Large, "Large", 30, 66, 43, 1.2f, 0.0375f, 0.075f},
        {MapSize::Predefined::Huge, "Huge", 40, 87, 57, 1.3f, 0.025f, 0.05f}
    }};
    return kTable;
}

std::size_t predefinedIndex(MapSize::Predefined size) noexcept {
    switch (size) {
        case MapSize::Predefined::Tiny:
            return 0;
        case MapSize::Predefined::Small:
            return 1;
        case MapSize::Predefined::Medium:
            return 2;
        case MapSize::Predefined::Large:
            return 3;
        case MapSize::Predefined::Huge:
            return 4;
    }
    return 0;
}

int readIntFieldOrDefault(const nlohmann::json& j, const char* key, int fallback) {
    if (!j.contains(key) || j.at(key).is_null()) {
        return fallback;
    }
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j.at(key));
    if (unwrapped.is_number_integer()) {
        return unwrapped.get<int>();
    }
    if (unwrapped.is_number_float()) {
        return static_cast<int>(unwrapped.get<double>());
    }
    if (unwrapped.is_string()) {
        const std::string& s = unwrapped.get_ref<const std::string&>();
        if (auto iv = gdx::str::toIntOrNull(s)) return *iv;
        if (auto dv = gdx::str::toDoubleOrNull(s)) return static_cast<int>(*dv);
    }
    return fallback;
}

} // namespace

MapSize::MapSize(std::string nameVal, int radiusVal, int widthVal, int heightVal)
    : name(std::move(nameVal)), radius(radiusVal), width(widthVal), height(heightVal) {}

MapSize::MapSize(Predefined size) {
    const PredefinedInfo& info = predefinedInfo(size);
    name = info.name;
    radius = info.radius;
    width = info.width;
    height = info.height;
}

MapSize::MapSize(std::string_view sizeName)
    : MapSize(sizeName == autoSize ? Auto() : MapSize(predefinedSafeValueOf(sizeName))) {}

MapSize::MapSize(int radiusVal)
    : name(custom), radius(radiusVal), width(0), height(0) {
    setNewRadius(radiusVal);
}

MapSize::MapSize(int widthVal, int heightVal)
    : name(custom),
      radius(HexMath::getEquivalentHexagonalRadius(widthVal, heightVal)),
      width(widthVal),
      height(heightVal) {}

const std::array<MapSize::Predefined, MapSize::PREDEFINED_COUNT>& MapSize::predefinedEntries() {
    static const std::array<Predefined, PREDEFINED_COUNT> kEntries = {
        Predefined::Tiny,
        Predefined::Small,
        Predefined::Medium,
        Predefined::Large,
        Predefined::Huge
    };
    return kEntries;
}

const MapSize::PredefinedInfo& MapSize::predefinedInfo(Predefined size) {
    return predefinedTable()[predefinedIndex(size)];
}

const std::string& MapSize::predefinedName(Predefined size) {
    return predefinedInfo(size).name;
}

MapSize::Predefined MapSize::predefinedSafeValueOf(std::string_view sizeName) {
    for (const auto& entry : predefinedTable()) {
        if (entry.name == sizeName) {
            return entry.value;
        }
    }
    return Predefined::Tiny;
}

MapSize MapSize::Auto() {
    const PredefinedInfo& medium = predefinedInfo(Predefined::Medium);
    return MapSize(std::string(autoSize), medium.radius, medium.width, medium.height);
}

MapSize MapSize::Tiny() {
    return MapSize(Predefined::Tiny);
}

MapSize MapSize::Small() {
    return MapSize(Predefined::Small);
}

MapSize MapSize::Medium() {
    return MapSize(Predefined::Medium);
}

MapSize MapSize::Large() {
    return MapSize(Predefined::Large);
}

MapSize MapSize::Huge() {
    return MapSize(Predefined::Huge);
}

std::vector<std::string> MapSize::names() {
    std::vector<std::string> result;
    result.reserve(PREDEFINED_COUNT + 1);
    for (const auto& entry : predefinedTable()) {
        result.push_back(entry.name);
    }
    result.emplace_back(autoSize);
    return result;
}

MapSize MapSize::clone() const {
    return MapSize(name, radius, width, height);
}

MapSize::Predefined MapSize::getPredefinedOrNextSmaller() const {
    if (name != custom && name != autoSize) {
        return predefinedSafeValueOf(name);
    }
    const auto& table = predefinedTable();
    for (auto it = table.rbegin(); it != table.rend(); ++it) {
        if (radius >= it->radius) {
            return it->value;
        }
    }
    return Predefined::Tiny;
}

std::optional<std::string> MapSize::fixUndesiredSizes(bool worldWrap) {
    if (name != custom) return std::nullopt; // predefined sizes are OK

    // World-wrap maps must always have an even width, so round down silently.
    if (worldWrap && width % 2 != 0) {
        --width;
    }

    // Check for any bad condition and bail if none apply.
    std::optional<std::string> message;
    if (worldWrap && width < 32) {
        // Otherwise horizontal scrolling will show edges (empirical minimum).
        message = "World wrap requires a minimum width of 32 tiles";
    } else if (width < 3 || height < 3 || radius < 2) {
        message = "The provided map dimensions were too small";
    } else if (radius > 500) {
        message = "The provided map dimensions were too big";
    } else if (static_cast<std::int64_t>(height) * 16 < static_cast<std::int64_t>(width) ||
               static_cast<std::int64_t>(width) * 16 < static_cast<std::int64_t>(height)) {
        // Aspect ratio > 16:1.
        message = "The provided map dimensions had an unacceptable aspect ratio";
    }

    if (!message.has_value()) {
        return std::nullopt;
    }

    // Fix the size without knowing whether hexagonal or rectangular is used.
    int fixedRadius = radius;
    if (radius < 2) {
        fixedRadius = 2;
    } else if (radius > 500) {
        fixedRadius = 500;
    } else if (worldWrap && radius < 15) {
        // Minimum for hexagonal, also more than required for rectangular.
        fixedRadius = 15;
    }
    setNewRadius(fixedRadius);

    // Tell the caller that map dimensions have changed and why.
    return message;
}

void MapSize::setNewRadius(int newRadius) {
    radius = newRadius;
    const HexCoord size = HexMath::getEquivalentRectangularSize(newRadius);
    width = size.x;
    height = size.y;
}

std::string MapSize::toString() const {
    if (name == custom) {
        return std::to_string(width) + "x" + std::to_string(height);
    }
    return name;
}

nlohmann::json MapSize::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    obj["name"] = name;
    obj["radius"] = radius;
    obj["width"] = width;
    obj["height"] = height;
    return obj;
}

MapSize MapSize::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (unwrapped.is_string()) {
        return MapSize(std::string_view(unwrapped.get_ref<const std::string&>()));
    }
    MapSize result;
    if (!unwrapped.is_object()) {
        return result;
    }
    if (unwrapped.contains("name") && !unwrapped.at("name").is_null()) {
        const nlohmann::json& nameVal = unciv::json::detail::unwrapGdxValue(unwrapped.at("name"));
        if (nameVal.is_string()) {
            result.name = nameVal.get<std::string>();
        }
    }
    result.radius = readIntFieldOrDefault(unwrapped, "radius", 0);
    result.width = readIntFieldOrDefault(unwrapped, "width", 0);
    result.height = readIntFieldOrDefault(unwrapped, "height", 0);
    return result;
}

const MapSize::PredefinedInfo& predefinedInfo(MapSize::Predefined size) {
    return MapSize::predefinedInfo(size);
}

const std::string& predefinedName(MapSize::Predefined size) {
    return MapSize::predefinedName(size);
}

std::ostream& operator<<(std::ostream& os, MapSize::Predefined size) {
    return os << MapSize::predefinedName(size);
}

std::ostream& operator<<(std::ostream& os, const MapSize& mapSize) {
    return os << mapSize.toString();
}

void to_json(nlohmann::json& j, MapSize::Predefined size) {
    j = MapSize::predefinedName(size);
}

void from_json(const nlohmann::json& j, MapSize::Predefined& size) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (unwrapped.is_string()) {
        size = MapSize::predefinedSafeValueOf(unwrapped.get_ref<const std::string&>());
    } else {
        size = MapSize::Predefined::Tiny;
    }
}

void to_json(nlohmann::json& j, const MapSize& mapSize) {
    j = mapSize.toJson();
}

void from_json(const nlohmann::json& j, MapSize& mapSize) {
    mapSize = MapSize::fromJson(j);
}

} // namespace unciv::logic::map
