#include "unciv/logic/map/NeighborDirection.hpp"

#include "unciv/json/UncivJson.hpp"

#include <ostream>
#include <stdexcept>
#include <string>

namespace unciv::logic::map {

namespace {

const std::array<NeighborDirectionMetadata, NEIGHBOR_DIRECTION_COUNT>& metadataTable() {
    static const std::array<NeighborDirectionMetadata, NEIGHBOR_DIRECTION_COUNT> kTable = {{
        {NeighborDirection::TopRight, "TopRight", 2},
        {NeighborDirection::BottomRight, "BottomRight", 4},
        {NeighborDirection::Bottom, "Bottom", 6},
        {NeighborDirection::BottomLeft, "BottomLeft", 8},
        {NeighborDirection::TopLeft, "TopLeft", 10},
        {NeighborDirection::Top, "Top", 12}
    }};
    return kTable;
}

std::size_t toIndex(NeighborDirection direction) noexcept {
    switch (direction) {
        case NeighborDirection::TopRight:
            return 0;
        case NeighborDirection::BottomRight:
            return 1;
        case NeighborDirection::Bottom:
            return 2;
        case NeighborDirection::BottomLeft:
            return 3;
        case NeighborDirection::TopLeft:
            return 4;
        case NeighborDirection::Top:
            return 5;
    }
    return 0;
}

} // namespace

const std::array<NeighborDirection, NEIGHBOR_DIRECTION_COUNT>& NeighborDirectionUtil::entries() {
    static const std::array<NeighborDirection, NEIGHBOR_DIRECTION_COUNT> kEntries = {
        NeighborDirection::TopRight,
        NeighborDirection::BottomRight,
        NeighborDirection::Bottom,
        NeighborDirection::BottomLeft,
        NeighborDirection::TopLeft,
        NeighborDirection::Top
    };
    return kEntries;
}

const std::array<NeighborDirection, NEIGHBOR_DIRECTION_COUNT>& NeighborDirectionUtil::values() {
    return entries();
}

const NeighborDirectionMetadata& NeighborDirectionUtil::metadata(NeighborDirection direction) {
    return metadataTable()[toIndex(direction)];
}

const std::string& NeighborDirectionUtil::name(NeighborDirection direction) {
    return metadata(direction).name;
}

int NeighborDirectionUtil::clockPosition(NeighborDirection direction) noexcept {
    return metadata(direction).clockPosition;
}

int NeighborDirectionUtil::ordinal(NeighborDirection direction) noexcept {
    return static_cast<int>(toIndex(direction));
}

const gdx::OrderedMap<int, NeighborDirection>& NeighborDirectionUtil::byClockPosition() {
    static const gdx::OrderedMap<int, NeighborDirection> kByClock = []() {
        gdx::OrderedMap<int, NeighborDirection> map;
        for (const auto& entry : metadataTable()) {
            map.insertOrAssign(entry.clockPosition, entry.direction);
        }
        return map;
    }();
    return kByClock;
}

std::optional<NeighborDirection> NeighborDirectionUtil::fromClockPosition(int clockPos) noexcept {
    switch (clockPos) {
        case 2:
            return NeighborDirection::TopRight;
        case 4:
            return NeighborDirection::BottomRight;
        case 6:
            return NeighborDirection::Bottom;
        case 8:
            return NeighborDirection::BottomLeft;
        case 10:
            return NeighborDirection::TopLeft;
        case 12:
            return NeighborDirection::Top;
        default:
            return std::nullopt;
    }
}

NeighborDirection NeighborDirectionUtil::valueOf(std::string_view dirName) {
    if (auto found = safeValueOf(dirName)) {
        return *found;
    }
    throw std::invalid_argument("Unknown NeighborDirection: " + std::string(dirName));
}

std::optional<NeighborDirection> NeighborDirectionUtil::safeValueOf(std::string_view dirName) {
    for (const auto& entry : metadataTable()) {
        if (entry.name == dirName) {
            return entry.direction;
        }
    }
    return std::nullopt;
}

bool NeighborDirectionUtil::isValid(std::string_view dirName) {
    return safeValueOf(dirName).has_value();
}

const gdx::OrderedSet<std::string>& NeighborDirectionUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = []() {
        gdx::OrderedSet<std::string> set;
        for (const auto& entry : metadataTable()) {
            set.insert(entry.name);
        }
        return set;
    }();
    return kNames;
}

nlohmann::json NeighborDirectionUtil::toJson(NeighborDirection direction) {
    return name(direction);
}

NeighborDirection NeighborDirectionUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (unwrapped.is_string()) {
        return valueOf(unwrapped.get_ref<const std::string&>());
    }
    if (unwrapped.is_number_integer()) {
        if (auto byClock = fromClockPosition(unwrapped.get<int>())) {
            return *byClock;
        }
    }
    throw std::invalid_argument("Invalid NeighborDirection JSON value: " + j.dump());
}

const NeighborDirectionMetadata& neighborDirectionMetadata(NeighborDirection direction) {
    return NeighborDirectionUtil::metadata(direction);
}

const std::string& neighborDirectionName(NeighborDirection direction) {
    return NeighborDirectionUtil::name(direction);
}

int clockPosition(NeighborDirection direction) noexcept {
    return NeighborDirectionUtil::clockPosition(direction);
}

const gdx::OrderedMap<int, NeighborDirection>& neighborDirectionByClockPosition() {
    return NeighborDirectionUtil::byClockPosition();
}

std::optional<NeighborDirection> neighborDirectionFromClockPosition(int clockPos) noexcept {
    return NeighborDirectionUtil::fromClockPosition(clockPos);
}

NeighborDirection neighborDirectionValueOf(std::string_view dirName) {
    return NeighborDirectionUtil::valueOf(dirName);
}

std::optional<NeighborDirection> neighborDirectionSafeValueOf(std::string_view dirName) {
    return NeighborDirectionUtil::safeValueOf(dirName);
}

std::ostream& operator<<(std::ostream& os, NeighborDirection direction) {
    return os << NeighborDirectionUtil::name(direction);
}

void to_json(nlohmann::json& j, NeighborDirection direction) {
    j = NeighborDirectionUtil::toJson(direction);
}

void from_json(const nlohmann::json& j, NeighborDirection& direction) {
    direction = NeighborDirectionUtil::fromJson(j);
}

} // namespace unciv::logic::map
