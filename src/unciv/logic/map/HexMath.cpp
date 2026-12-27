#include "unciv/logic/map/HexMath.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/MapParameters.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <memory>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

namespace unciv::logic::map {

namespace {

constexpr double kPiDouble = 3.14159265358979323846;

int floatToInt(float value) noexcept {
    if (std::isnan(value)) return 0;
    const double asDouble = static_cast<double>(value);
    constexpr double kMaxInt = static_cast<double>(std::numeric_limits<int>::max());
    constexpr double kMinInt = static_cast<double>(std::numeric_limits<int>::min());
    if (asDouble >= kMaxInt) return std::numeric_limits<int>::max();
    if (asDouble <= kMinInt) return std::numeric_limits<int>::min();
    return static_cast<int>(value);
}

int roundToInt(float value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value to int");
    }
    const double rounded = std::floor(static_cast<double>(value) + 0.5);
    constexpr double kMaxInt = static_cast<double>(std::numeric_limits<int>::max());
    constexpr double kMinInt = static_cast<double>(std::numeric_limits<int>::min());
    if (rounded >= kMaxInt) return std::numeric_limits<int>::max();
    if (rounded <= kMinInt) return std::numeric_limits<int>::min();
    return static_cast<int>(rounded);
}

// Mirrors kotlin.math.round(Float): rounds halfway values to the nearest even integer.
float roundHalfToEven(float value) noexcept {
    if (!std::isfinite(value)) return value;
    const float floored = std::floor(value);
    const float diff = value - floored;
    if (diff < 0.5f) return floored;
    if (diff > 0.5f) return floored + 1.0f;
    const float half = floored * 0.5f;
    return (std::floor(half) == half) ? floored : (floored + 1.0f);
}

// Mirrors Kotlin's Int.mod(Int) (Euclidean modulo, always taking the sign of divisor).
int kotlinMod(int dividend, int divisor) {
    if (divisor == 0) {
        throw std::invalid_argument("HexMath: modulo by zero");
    }
    int remainder = dividend % divisor;
    if (remainder != 0 && ((remainder < 0) != (divisor < 0))) {
        remainder += divisor;
    }
    return remainder;
}

constexpr int intSign(int value) noexcept {
    return (value > 0) - (value < 0);
}

// Mirrors Kotlin's String.toInt() (no whitespace stripping, optional leading '+' or '-').
bool parseStrictInt(std::string_view token, int& out) noexcept {
    if (token.empty()) return false;
    const char* begin = token.data();
    const char* end = token.data() + token.size();
    if (*begin == '+') {
        ++begin;
        if (begin == end || !std::isdigit(static_cast<unsigned char>(*begin))) {
            return false;
        }
    }
    int parsed = 0;
    const auto [ptr, ec] = std::from_chars(begin, end, parsed);
    if (ec != std::errc{} || ptr != end) {
        return false;
    }
    out = parsed;
    return true;
}

float readFloatField(const nlohmann::json& obj, const char* key) {
    if (!obj.contains(key) || obj.at(key).is_null()) {
        return 0.0f;
    }
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(obj.at(key));
    if (unwrapped.is_number()) {
        return static_cast<float>(unwrapped.get<double>());
    }
    if (unwrapped.is_string()) {
        if (auto fv = gdx::str::toFloatOrNull(unwrapped.get_ref<const std::string&>())) {
            return *fv;
        }
    }
    throw unciv::json::SerializationException(
        std::string("Cannot parse HexCoord field '") + key + "': " + obj.at(key).dump());
}

std::mutex& hexMathHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

HexMath::RuntimeHooks& hexMathHooksSlot() {
    static HexMath::RuntimeHooks hooks;
    return hooks;
}

HexMath::RuntimeHooks currentHexMathHooks() {
    std::lock_guard<std::mutex> lock(hexMathHooksMutex());
    return hexMathHooksSlot();
}

const std::unordered_map<int, gdx::Vector2>& clockPositionToWorldVectorMap() {
    static const std::unordered_map<int, gdx::Vector2> kMap = {
        {2, HexMath::hex2WorldCoords(HexCoord::of(0, -1))},
        {4, HexMath::hex2WorldCoords(HexCoord::of(1, 0))},
        {6, HexMath::hex2WorldCoords(HexCoord::of(1, 1))},
        {8, HexMath::hex2WorldCoords(HexCoord::of(0, 1))},
        {10, HexMath::hex2WorldCoords(HexCoord::of(-1, 0))},
        {12, HexMath::hex2WorldCoords(HexCoord::of(-1, -1))}
    };
    return kMap;
}

struct HexCoordSerializerAutoRegistrar {
    HexCoordSerializerAutoRegistrar() {
        HexCoord::registerJsonSerializer();
    }
};

[[maybe_unused]] HexCoordSerializerAutoRegistrar gHexCoordSerializerAutoRegistrar{};

} // namespace

// --- HexCoord ---

const HexCoord HexCoord::Zero{0, 0};

HexCoord HexCoord::fromString(std::string_view str) {
    const std::size_t commaPos = str.find(',');
    if (commaPos == std::string_view::npos || commaPos < 1 || str.size() < 2 ||
        str.front() != '(' || str.back() != ')') {
        throw std::invalid_argument("\"" + std::string(str) +
                                    "\" is not a valid HexCoord representation");
    }

    int parsedX = 0;
    int parsedY = 0;
    const std::string_view xPart = str.substr(1, commaPos - 1);
    const std::string_view yPart = str.substr(commaPos + 1, str.size() - commaPos - 2);
    if (!parseStrictInt(xPart, parsedX) || !parseStrictInt(yPart, parsedY)) {
        throw std::invalid_argument("\"" + std::string(str) +
                                    "\" is not a valid HexCoord representation");
    }
    return HexCoord(parsedX, parsedY);
}

void HexCoord::registerJsonSerializer() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() {
        unciv::json::UncivJson::registerDefaultSerializer<HexCoord>(
            std::make_shared<HexCoord::Serializer>());
    });
}

int HexCoord::distanceTo(const HexCoord& other) const noexcept {
    return HexMath::getDistance(*this, other);
}

std::array<HexCoord, 6> HexCoord::neighbors() const noexcept {
    return {
        plus(0, 1),   // 2 o'clock (TopRight)
        plus(-1, 0),  // 4 o'clock (BottomRight)
        plus(-1, -1), // 6 o'clock (Bottom)
        plus(0, -1),  // 8 o'clock (BottomLeft)
        plus(1, 0),   // 10 o'clock (TopLeft)
        plus(1, 1)    // 12 o'clock (Top)
    };
}

HexCoord HexCoord::neighborAtClockPosition(int clockPosition) const noexcept {
    return plus(HexMath::getClockPositionToHexcoord(clockPosition));
}

std::optional<int> HexCoord::clockPositionTo(const HexCoord& other) const noexcept {
    const int dx = other.x - x;
    const int dy = other.y - y;
    if (dx == 0 && dy == 1) return 2;
    if (dx == -1 && dy == 0) return 4;
    if (dx == -1 && dy == -1) return 6;
    if (dx == 0 && dy == -1) return 8;
    if (dx == 1 && dy == 0) return 10;
    if (dx == 1 && dy == 1) return 12;
    return std::nullopt;
}

std::string HexCoord::toPrettyString() const {
    return "(" + std::to_string(x) + "," + std::to_string(y) + ")";
}

std::string HexCoord::toString() const {
    return "HexCoord(x=" + std::to_string(x) + ", y=" + std::to_string(y) + ")";
}

nlohmann::json HexCoord::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (x != 0) {
        obj["x"] = x;
    }
    if (y != 0) {
        obj["y"] = y;
    }
    return obj;
}

HexCoord HexCoord::fromJson(const nlohmann::json& jsonData) {
    if (jsonData.is_null()) {
        return HexCoord::Zero;
    }
    if (jsonData.is_string()) {
        std::string_view text = jsonData.get_ref<const std::string&>();
        if (text.size() >= 2 && text.front() == '(' && text.back() == ')') {
            text = text.substr(1, text.size() - 2);
        }
        const std::size_t comma = text.find(',');
        if (comma == std::string_view::npos) {
            throw unciv::json::SerializationException(
                "Invalid HexCoord string representation: " + jsonData.get<std::string>());
        }
        const auto fx = gdx::str::toFloatOrNull(text.substr(0, comma));
        const auto fy = gdx::str::toFloatOrNull(text.substr(comma + 1));
        if (!fx || !fy) {
            throw unciv::json::SerializationException(
                "Invalid HexCoord coordinates: " + jsonData.get<std::string>());
        }
        return HexCoord(floatToInt(*fx), floatToInt(*fy));
    }
    if (!jsonData.is_object()) {
        throw unciv::json::SerializationException(
            "Expected JSON object for HexCoord, got: " + jsonData.dump());
    }
    // Reads coordinates as float first to support legacy verbose Vector2 saves
    // such as {"class": "java.lang.Float", "value": 23}.
    const float fx = readFloatField(jsonData, "x");
    const float fy = readFloatField(jsonData, "y");
    return HexCoord(floatToInt(fx), floatToInt(fy));
}

nlohmann::json HexCoord::Serializer::write(const unciv::json::UncivJson&,
                                           const HexCoord& coord) const {
    return coord.toJson();
}

HexCoord HexCoord::Serializer::read(const unciv::json::UncivJson& jsonInstance,
                                    const nlohmann::json& jsonData) const {
    if (jsonData.is_object()) {
        const float fx = jsonInstance.readValue<float>("x", 0.0f, jsonData);
        const float fy = jsonInstance.readValue<float>("y", 0.0f, jsonData);
        return HexCoord(floatToInt(fx), floatToInt(fy));
    }
    return HexCoord::fromJson(jsonData);
}

void to_json(nlohmann::json& j, const HexCoord& coord) {
    j = coord.toJson();
}

void from_json(const nlohmann::json& j, HexCoord& coord) {
    coord = HexCoord::fromJson(j);
}

std::ostream& operator<<(std::ostream& os, const HexCoord& coord) {
    return os << coord.toString();
}

// --- InlineHexCoord ---

std::string InlineHexCoord::toString() const {
    return "HexCoord(x=" + std::to_string(x()) + ", y=" + std::to_string(y()) + ")";
}

InlineHexCoord InlineHexCoord::of(int xVal, int yVal) {
    if (xVal < -32768 || xVal > 32767) {
        throw std::invalid_argument("X value must be in range -32768..32767");
    }
    if (yVal < -32768 || yVal > 32767) {
        throw std::invalid_argument("Y value must be in range -32768..32767");
    }
    const std::uint32_t packed =
        (static_cast<std::uint32_t>(static_cast<std::int16_t>(xVal)) << 16) |
        (static_cast<std::uint32_t>(static_cast<std::int16_t>(yVal)) & 0xFFFFU);
    return InlineHexCoord(static_cast<std::int32_t>(packed));
}

std::ostream& operator<<(std::ostream& os, const InlineHexCoord& coord) {
    return os << coord.toString();
}

HexCoord toHexCoord(const gdx::Vector2& vec) noexcept {
    return HexCoord::of(floatToInt(vec.x), floatToInt(vec.y));
}

// --- HexMath ---

void HexMath::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hexMathHooksMutex());
    hexMathHooksSlot() = std::move(hooks);
}

HexMath::RuntimeHooks HexMath::getRuntimeHooks() {
    return currentHexMathHooks();
}

void HexMath::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hexMathHooksMutex());
    hexMathHooksSlot() = RuntimeHooks{};
}

gdx::Vector2 HexMath::getVectorForAngle(float angle) {
    const double rad = static_cast<double>(angle);
    return gdx::Vector2(static_cast<float>(std::sin(rad)),
                        static_cast<float>(std::cos(rad)));
}

gdx::Vector2 HexMath::getVectorByClockHour(int hour) {
    const float angle = static_cast<float>(2.0 * kPiDouble * (static_cast<float>(hour) / 12.0f));
    return getVectorForAngle(angle);
}

float HexMath::getHexagonalRadiusForArea(int numberOfTiles) {
    if (numberOfTiles < 1) return 0.0f;
    return (std::sqrt(12.0f * static_cast<float>(numberOfTiles) - 3.0f) - 3.0f) / 6.0f;
}

gdx::Vector2 HexMath::hexFromLatLong(int latitude, int longitude) noexcept {
    const float y = static_cast<float>(latitude - longitude) / 2.0f;
    const float x = static_cast<float>(longitude) + y;
    return gdx::Vector2(x, y);
}

gdx::Vector2 HexMath::worldFromLatLong(const gdx::Vector2& vector, float tileRadius) {
    const float x = vector.x * tileRadius * 1.5f * -1.0f;
    const float y = vector.y * tileRadius * std::sqrt(3.0f) * 0.5f;
    return gdx::Vector2(x, y);
}

HexCoord HexMath::getEquivalentRectangularSize(int size, float ratio) {
    if (size < 0) {
        return HexCoord::of(0, 0);
    }
    const int nTiles = getNumberOfTilesInHexagon(size);
    const int width = roundToInt(std::sqrt(static_cast<float>(nTiles) / ratio));
    const int height = roundToInt(static_cast<float>(width) * ratio);
    return HexCoord::of(width, height);
}

int HexMath::getEquivalentHexagonalRadius(int width, int height) {
    return roundToInt(getHexagonalRadiusForArea(width * height));
}

gdx::Vector2 HexMath::getUnwrappedNearestTo(const HexCoord& unwrapHexCoord,
                                            const HexCoord& staticHexCoord,
                                            int longitudinalRadius) {
    const int referenceLong = getLongitude(staticHexCoord);
    const int toWrapLat = getLatitude(unwrapHexCoord);
    const int toWrapLong = getLongitude(unwrapHexCoord);
    const int wrappedLong =
        kotlinMod(toWrapLong - referenceLong + longitudinalRadius, longitudinalRadius * 2) -
        longitudinalRadius + referenceLong;
    return hexFromLatLong(toWrapLat, wrappedLong);
}

gdx::Vector2 HexMath::hex2WorldCoords(const HexCoord& hexCoord) {
    // Distance between cells = 2 * normal of triangle = 2 * (sqrt(3) / 2) = sqrt(3).
    const float sqrt3 = static_cast<float>(std::sqrt(3.0));
    gdx::Vector2 xVector = getVectorByClockHour(10);
    xVector.scl(sqrt3 * static_cast<float>(hexCoord.x));

    gdx::Vector2 yVector = getVectorByClockHour(2);
    yVector.scl(sqrt3 * static_cast<float>(hexCoord.y));

    return xVector.add(yVector);
}

gdx::Vector2 HexMath::world2HexCoords(const gdx::Vector2& worldCoord) {
    // D: diagonal, A: antidiagonal basis vectors.
    const float sqrt3 = static_cast<float>(std::sqrt(3.0));
    gdx::Vector2 D = getVectorByClockHour(10);
    D.scl(sqrt3);
    gdx::Vector2 A = getVectorByClockHour(2);
    A.scl(sqrt3);

    const float den = D.x * A.y - D.y * A.x;
    const float x = (worldCoord.x * A.y - worldCoord.y * A.x) / den;
    const float y = (worldCoord.y * D.x - worldCoord.x * D.y) / den;
    return gdx::Vector2(x, y);
}

HexCoord HexMath::getTileCoordsFromColumnRow(int column, int row) noexcept {
    // column = y - x, row = (y + x) / 2 => 2*row + column = 2*y, 2*row - column = 2*x.
    // Odd columns sit on half-rows, so increment twoRows by 1 for odd |column|.
    int twoRows = row * 2;
    if (std::abs(column) % 2 == 1) {
        twoRows += 1;
    }
    return HexCoord::of((twoRows - column) / 2, (twoRows + column) / 2);
}

gdx::Vector2 HexMath::roundHexCoords(const gdx::Vector2& hexCoord) {
    const auto hex2CubicCoords = [](const gdx::Vector2& hc) noexcept -> gdx::Vector3 {
        return gdx::Vector3(hc.y - hc.x, hc.x, -hc.y);
    };

    const auto roundCubicCoords = [](const gdx::Vector3& cubicCoords) noexcept -> gdx::Vector3 {
        float rx = roundHalfToEven(cubicCoords.x);
        float ry = roundHalfToEven(cubicCoords.y);
        float rz = roundHalfToEven(cubicCoords.z);

        const float deltaX = std::abs(rx - cubicCoords.x);
        const float deltaY = std::abs(ry - cubicCoords.y);
        const float deltaZ = std::abs(rz - cubicCoords.z);

        if (deltaX > deltaY && deltaX > deltaZ) {
            rx = -ry - rz;
        } else if (deltaY > deltaZ) {
            ry = -rx - rz;
        } else {
            rz = -rx - ry;
        }
        return gdx::Vector3(rx, ry, rz);
    };

    const auto cubic2HexCoords = [](const gdx::Vector3& cc) noexcept -> gdx::Vector2 {
        return gdx::Vector2(cc.y, -cc.z);
    };

    return cubic2HexCoords(roundCubicCoords(hex2CubicCoords(hexCoord)));
}

std::vector<HexCoord> HexMath::getHexCoordsAtDistance(const HexCoord& origin,
                                                      int distance,
                                                      int maxDistance,
                                                      bool worldWrap) {
    if (distance == 0) {
        return {origin.cpy()};
    }
    if (distance < 0) {
        return {};
    }

    std::vector<HexCoord> vectors;
    vectors.reserve(static_cast<std::size_t>(distance) * 6);

    const auto getHexcoordOnOtherSideOfClock = [&origin](const HexCoord& vec) noexcept -> HexCoord {
        return origin.times(2).minus(vec);
    };

    HexCoord current = origin.minus(HexCoord::of(distance, distance)); // start at 6 o'clock
    for (int i = 0; i < distance; ++i) { // From 6 to 8
        vectors.push_back(current);
        vectors.push_back(getHexcoordOnOtherSideOfClock(current));
        current = current.plus(1, 0);
    }
    for (int i = 0; i < distance; ++i) { // 8 to 10
        vectors.push_back(current.cpy());
        if (!worldWrap || distance != maxDistance) {
            vectors.push_back(getHexcoordOnOtherSideOfClock(current));
        }
        current = current.plus(1, 1);
    }
    for (int i = 0; i < distance; ++i) { // 10 to 12
        vectors.push_back(current.cpy());
        if (!worldWrap || distance != maxDistance || i != 0) {
            vectors.push_back(getHexcoordOnOtherSideOfClock(current));
        }
        current = current.plus(0, 1);
    }
    return vectors;
}

std::vector<HexCoord> HexMath::getHexCoordsInDistance(const HexCoord& origin,
                                                      int distance,
                                                      bool worldWrap) {
    std::vector<HexCoord> hexesToReturn;
    if (distance < 0) {
        return hexesToReturn;
    }
    hexesToReturn.reserve(static_cast<std::size_t>(getNumberOfTilesInHexagon(distance)));
    for (int i = 0; i <= distance; ++i) {
        std::vector<HexCoord> ring = getHexCoordsAtDistance(origin, i, distance, worldWrap);
        hexesToReturn.insert(hexesToReturn.end(), ring.begin(), ring.end());
    }
    return hexesToReturn;
}

int HexMath::getDistance(const gdx::Vector2& origin, const gdx::Vector2& destination) noexcept {
    return getDistance(floatToInt(origin.x), floatToInt(origin.y),
                       floatToInt(destination.x), floatToInt(destination.y));
}

int HexMath::getDistance(const HexCoord& origin, const HexCoord& destination) noexcept {
    return getDistance(origin.x, origin.y, destination.x, destination.y);
}

int HexMath::getDistance(int originX, int originY, int destinationX, int destinationY) noexcept {
    const int relativeX = originX - destinationX;
    const int relativeY = originY - destinationY;
    if (static_cast<std::int64_t>(relativeX) * static_cast<std::int64_t>(relativeY) >= 0) {
        return std::max(std::abs(relativeX), std::abs(relativeY));
    }
    return std::abs(relativeX) + std::abs(relativeY);
}

HexCoord HexMath::getClockPositionToHexcoord(int clockPosition) noexcept {
    switch (clockPosition) {
        case 0:  // Alias of 12 for clock modulo logic
        case 12:
            return HexCoord::of(1, 1);
        case 2:
            return HexCoord::of(0, 1);
        case 4:
            return HexCoord::of(-1, 0);
        case 6:
            return HexCoord::of(-1, -1);
        case 8:
            return HexCoord::of(0, -1);
        case 10:
            return HexCoord::of(1, 0);
        default:
            return HexCoord::Zero;
    }
}

gdx::Vector2 HexMath::getClockPositionToWorldVector(int clockPosition) {
    const auto& table = clockPositionToWorldVectorMap();
    const auto it = table.find(clockPosition);
    return it == table.end() ? gdx::Vector2::Zero : it->second;
}

int HexMath::getDistanceFromEdge(const HexCoord& position, const MapParameters& mapParameters) {
    const int x = position.x;
    const int y = position.y;
    if (mapParameters.shape == MapShape::rectangular) {
        const int height = mapParameters.mapSize.height;
        const int width = mapParameters.mapSize.width;
        const int left = mapParameters.worldWrap ? std::numeric_limits<int>::max()
                                                 : width / 2 - (x - y);
        const int right = mapParameters.worldWrap ? std::numeric_limits<int>::max()
                                                  : (width - 1) / 2 - (y - x);
        const int top = height / 2 - (x + y) / 2;
        // Truncating integer division rounds toward zero depending on sign, thus the extra -1.
        const int bottom = (x + y - 1) / 2 + (height - 1) / 2;
        return std::min({left, right, top, bottom});
    } else {
        const int radius = mapParameters.mapSize.radius;
        if (!mapParameters.worldWrap) {
            return radius - getDistance(position, HexCoord::Zero);
        }

        // The non-wrapping method holds in the upper two and lower two triangles of the hexagon,
        // but needs special casing for left and right wedges, where only distance from the
        // choke points counts (upper and lower hex at the seam where height is smallest):
        // (radius, 0) and (0, -radius).
        if (intSign(x) == intSign(y)) {
            return radius - getDistance(position, HexCoord::Zero);
        }
        // Left wedge: the choke points are not wrapped relative to us.
        if (x > 0) {
            return std::min(getDistance(position, HexCoord::of(radius, 0)),
                            getDistance(position, HexCoord::of(0, -radius)));
        }
        // Right wedge: compensate wrap by using a hex 1 off along the edge (same result).
        return std::min(getDistance(position, HexCoord::of(1, radius)),
                        getDistance(position, HexCoord::of(-radius, -1)));
    }
}

int HexMath::getZeroBasedIndex(int x, int y) {
    if (x == 0 && y == 0) return 0;
    const int ring = getDistance(0, 0, x, y);
    const int ringStart = 1 + 6 * ring * (ring - 1) / 2; // 1 for center tile, then 6 per ring

    // Divide the ring into its 6 edges in exact upstream priority order.
    int positionInRing = 0;
    if (ring == y) {
        positionInRing = 0 + x; // ring + 1 elements
    } else if (ring == x) {
        positionInRing = ring + 1 + y; // ring elements (x=y=ring taken above)
    } else if (ring == -x) {
        positionInRing = 2 * ring + 1 - y; // ring + 1 elements
    } else if (ring == -y) {
        positionInRing = 3 * ring + 2 - x; // ring elements (-x=-y=ring taken above)
    } else if (ring == x - y) {
        positionInRing = 4 * ring + 2 + x - 1; // ring - 1 elements (x=0 taken by ring=-y)
    } else if (ring == y - x) {
        positionInRing = 5 * ring + 1 + y - 1; // ring - 1 elements (y=0 taken by ring=-x)
    } else {
        throw std::logic_error("How???");
    }
    return ringStart + positionInRing;
}

int HexMath::mapRelativePositionToPositiveIntRedblob(int x, int y) {
    if (x == 0 && y == 0) return 0;
    const int ring = getDistance(0, 0, x, y);
    const int ringStart = 1 + 6 * ring * (ring - 1) / 2;
    const std::vector<HexCoord> vectorsInRing =
        getHexCoordsAtDistance(HexCoord::Zero, ring, ring, false);
    const HexCoord target = HexCoord::of(x, y);
    int positionInRing = -1;
    for (std::size_t i = 0; i < vectorsInRing.size(); ++i) {
        if (vectorsInRing[i] == target) {
            positionInRing = static_cast<int>(i);
            break;
        }
    }
    return ringStart + positionInRing;
}

int HexMath::tilesAndNeighborUniqueIndex(const tile::Tile& tile, const tile::Tile& neighbor) {
    const RuntimeHooks hooks = currentHexMathHooks();
    if (!hooks.getTileZeroBasedIndex || !hooks.getNeighborTileClockPosition) {
        throw std::runtime_error(
            "HexMath::tilesAndNeighborUniqueIndex requires HexMath::RuntimeHooks to be registered");
    }
    const int zeroBasedIndex = hooks.getTileZeroBasedIndex(tile);
    const int clockPos = hooks.getNeighborTileClockPosition(tile, neighbor);
    return tilesAndNeighborUniqueIndex(zeroBasedIndex, clockPos);
}

} // namespace unciv::logic::map
