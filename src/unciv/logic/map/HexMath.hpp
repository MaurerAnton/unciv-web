#pragma once

#include "gdx/Math.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/json/UncivJson.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map {

/**
 * Holds a position on our hexagon-based TileMap.
 *
 * Axial hex coordinates (x, y), where x moves toward 10 o'clock (top-left) and
 * y moves toward 2 o'clock (top-right). Each (1, 1) step moves straight up (12 o'clock).
 *
 * Mirrors com.unciv.logic.map.HexCoord 1:1.
 */
struct HexCoord {
    int x = 0;
    int y = 0;

    constexpr HexCoord() noexcept = default;
    constexpr HexCoord(int xVal, int yVal) noexcept : x(xVal), y(yVal) {}

    /** Origin coordinate (0, 0), mirroring HexCoord.Zero. */
    static const HexCoord Zero;

    /** Factory mirroring HexCoord.of(x, y). */
    static constexpr HexCoord of(int xVal, int yVal) noexcept {
        return HexCoord(xVal, yVal);
    }

    /**
     * Parses a pretty-printed string of the form "(x,y)" into a HexCoord.
     * Throws std::invalid_argument on malformed input, mirroring Kotlin's NumberFormatException.
     */
    static HexCoord fromString(std::string_view str);

    /** Registers HexCoord::Serializer as a default serializer on unciv::json::UncivJson. */
    static void registerJsonSerializer();

    // --- Arithmetic matching Kotlin methods and C++ value-type operators ---

    constexpr HexCoord plus(const HexCoord& hexCoord) const noexcept {
        return HexCoord::of(x + hexCoord.x, y + hexCoord.y);
    }

    constexpr HexCoord plus(int plusX, int plusY) const noexcept {
        return HexCoord::of(x + plusX, y + plusY);
    }

    constexpr HexCoord minus(const HexCoord& hexCoord) const noexcept {
        return HexCoord::of(x - hexCoord.x, y - hexCoord.y);
    }

    constexpr HexCoord minus(int minusX, int minusY) const noexcept {
        return HexCoord::of(x - minusX, y - minusY);
    }

    constexpr HexCoord times(int factor) const noexcept {
        return HexCoord::of(x * factor, y * factor);
    }

    constexpr HexCoord operator+(const HexCoord& other) const noexcept { return plus(other); }
    constexpr HexCoord operator-(const HexCoord& other) const noexcept { return minus(other); }
    constexpr HexCoord operator*(int factor) const noexcept { return times(factor); }
    constexpr HexCoord operator-() const noexcept { return HexCoord::of(-x, -y); }

    HexCoord& operator+=(const HexCoord& other) noexcept {
        x += other.x;
        y += other.y;
        return *this;
    }

    HexCoord& operator-=(const HexCoord& other) noexcept {
        x -= other.x;
        y -= other.y;
        return *this;
    }

    // --- Conversions & compatibility helpers ---

    gdx::Vector2 toVector2() const noexcept {
        return gdx::Vector2(static_cast<float>(x), static_cast<float>(y));
    }

    constexpr bool eq(int ox, int oy) const noexcept { return x == ox && y == oy; }

    constexpr HexCoord cpy() const noexcept { return *this; }
    constexpr HexCoord toHexCoord() const noexcept { return *this; }
    constexpr HexCoord asSerializable() const noexcept { return HexCoord(x, y); }

    // --- Hex geometry helpers ---

    /** Hex distance to another coordinate without world-wrap. */
    int distanceTo(const HexCoord& other) const noexcept;

    /** The 6 adjacent coordinates in clock order (2, 4, 6, 8, 10, 12 o'clock). */
    std::array<HexCoord, 6> neighbors() const noexcept;

    /** Returns the adjacent coordinate in the given clock direction (or *this if invalid). */
    HexCoord neighborAtClockPosition(int clockPosition) const noexcept;

    /**
     * Returns the clock position (2, 4, 6, 8, 10, 12) from this coordinate to an adjacent
     * coordinate, or std::nullopt if other is not directly adjacent.
     */
    std::optional<int> clockPositionTo(const HexCoord& other) const noexcept;

    // --- Formatting, hashing, equality, ordering ---

    /** Exact Kotlin data class hashCode(): 31 * x + y with 32-bit wraparound. */
    constexpr std::int32_t hashCode() const noexcept {
        return static_cast<std::int32_t>(
            static_cast<std::uint32_t>(x) * 31U + static_cast<std::uint32_t>(y));
    }

    /** Formats as "(x,y)", mirroring HexCoord.toPrettyString(). */
    std::string toPrettyString() const;

    /** Formats as "HexCoord(x=..., y=...)", mirroring Kotlin data class toString(). */
    std::string toString() const;

    constexpr bool operator==(const HexCoord& other) const noexcept = default;
    constexpr bool operator!=(const HexCoord& other) const noexcept = default;
    constexpr bool operator<(const HexCoord& other) const noexcept {
        return x != other.x ? x < other.x : y < other.y;
    }

    // --- Compact 1:1 Vector2-compatible JSON serialization ---

    nlohmann::json toJson() const;
    static HexCoord fromJson(const nlohmann::json& jsonData);

    /**
     * Custom UncivJson serializer matching HexCoord.Serializer in HexMath.kt:
     * omits zero x/y fields on write, and reads plain numbers, omitted zero fields,
     * legacy {"class": "java.lang.Float", "value": ...} wrappers, or "(x,y)" strings.
     */
    class Serializer;
};

inline constexpr HexCoord operator*(int factor, const HexCoord& coord) noexcept {
    return coord.times(factor);
}

/** Defined after HexCoord is complete for strict cross-platform C++20 compliance. */
class HexCoord::Serializer : public unciv::json::JsonSerializer<HexCoord> {
public:
    nlohmann::json write(const unciv::json::UncivJson& json,
                         const HexCoord& coord) const override;
    HexCoord read(const unciv::json::UncivJson& json,
                  const nlohmann::json& jsonData) const override;
};

void to_json(nlohmann::json& j, const HexCoord& coord);
void from_json(const nlohmann::json& j, HexCoord& coord);
std::ostream& operator<<(std::ostream& os, const HexCoord& coord);

/**
 * Compact 32-bit packed representation of a HexCoord with x in the upper 16 bits
 * and y in the lower 16 bits (signed range -32768..32767 for each component).
 *
 * Mirrors Kotlin's @JvmInline value class InlineHexCoord.
 */
struct InlineHexCoord {
    std::int32_t coords = 0;

    constexpr InlineHexCoord() noexcept = default;
    constexpr explicit InlineHexCoord(std::int32_t packedCoords) noexcept : coords(packedCoords) {}

    /** Upper 16 bits, sign-extended. */
    constexpr int x() const noexcept {
        return static_cast<int>(static_cast<std::int16_t>(
            static_cast<std::uint32_t>(coords) >> 16));
    }

    /** Lower 16 bits, sign-extended. */
    constexpr int y() const noexcept {
        return static_cast<int>(static_cast<std::int16_t>(
            static_cast<std::uint32_t>(coords) & 0xFFFFU));
    }

    constexpr HexCoord toHexCoord() const noexcept { return HexCoord::of(x(), y()); }

    std::string toString() const;

    /**
     * Packs x and y into an InlineHexCoord.
     * Throws std::invalid_argument if x or y is outside [-32768, 32767].
     */
    static InlineHexCoord of(int xVal, int yVal);

    constexpr bool operator==(const InlineHexCoord& other) const noexcept = default;
    constexpr bool operator!=(const InlineHexCoord& other) const noexcept = default;
    constexpr bool operator<(const InlineHexCoord& other) const noexcept {
        return coords < other.coords;
    }
};

std::ostream& operator<<(std::ostream& os, const InlineHexCoord& coord);

/** Extension function mirroring Vector2.toHexCoord(). */
HexCoord toHexCoord(const gdx::Vector2& vec) noexcept;

/**
 * Hexagonal grid math library mirroring com.unciv.logic.map.HexMath 1:1.
 */
class HexMath {
public:
    /**
     * Optional runtime callbacks decoupling HexMath::tilesAndNeighborUniqueIndex
     * from complete Tile / TileMap definitions.
     */
    struct RuntimeHooks {
        /** Mirrors tile.zeroBasedIndex. */
        std::function<int(const tile::Tile& tile)> getTileZeroBasedIndex;

        /** Mirrors tile.tileMap.getNeighborTileClockPosition(tile, neighbor). */
        std::function<int(const tile::Tile& tile, const tile::Tile& neighbor)>
            getNeighborTileClockPosition;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    static gdx::Vector2 getVectorForAngle(float angle);

    /**
     * @param size Radius around origin tile
     * @return The number of tiles in a hexagonal map including origin tile
     */
    static constexpr int getNumberOfTilesInHexagon(int size) noexcept {
        if (size < 0) return 0;
        return 1 + 6 * size * (size + 1) / 2;
    }

    /** Almost inverse of getNumberOfTilesInHexagon - equivalent fractional hexagon radius for an area. */
    static float getHexagonalRadiusForArea(int numberOfTiles);

    /** Latitude (distance from equator) is proportional to x + y. */
    static constexpr int getLatitude(const HexCoord& hexCoord) noexcept {
        return hexCoord.x + hexCoord.y;
    }

    static constexpr int getLongitude(const HexCoord& hexCoord) noexcept {
        return hexCoord.x - hexCoord.y;
    }

    /**
     * Converts a latitude and longitude back into a floating-point hex coordinate.
     * Inverse of getLatitude and getLongitude; may need roundHexCoords for further use.
     */
    static gdx::Vector2 hexFromLatLong(int latitude, int longitude) noexcept;

    /** Converts hex latitude and longitude into world coordinates. */
    static gdx::Vector2 worldFromLatLong(const gdx::Vector2& vector, float tileRadius);

    /**
     * Returns a HexCoord containing width (x) and height (y) a rectangular map should have
     * to contain approximately the same number of tiles as a hexagonal map of radius size
     * for the given height/width ratio.
     */
    static HexCoord getEquivalentRectangularSize(int size, float ratio = 0.65f);

    /**
     * Returns the radius of a hexagonal map with approximately the same number of tiles
     * as a rectangular map of the given width and height.
     */
    static int getEquivalentHexagonalRadius(int width, int height);

    /**
     * Returns the closest hex coordinate to staticHexCoord that is equivalent to unwrapHexCoord
     * under horizontal world wrap with the given longitudinalRadius (e.g. TileMap.maxLongitude).
     * Result may not be a valid tile coordinate and may require rounding.
     */
    static gdx::Vector2 getUnwrappedNearestTo(const HexCoord& unwrapHexCoord,
                                              const HexCoord& staticHexCoord,
                                              int longitudinalRadius);

    static gdx::Vector2 hex2WorldCoords(const HexCoord& hexCoord);
    static gdx::Vector2 world2HexCoords(const gdx::Vector2& worldCoord);

    /** Both x (10 o'clock) and y (2 o'clock) increase the row by 0.5. */
    static constexpr int getRow(const HexCoord& hexCoord) noexcept {
        return (hexCoord.x + hexCoord.y) / 2;
    }

    /** y (2 o'clock) increases column by 1; x (10 o'clock) decreases column by 1. */
    static constexpr int getColumn(const HexCoord& hexCoord) noexcept {
        return hexCoord.y - hexCoord.x;
    }

    static HexCoord getTileCoordsFromColumnRow(int column, int row) noexcept;

    /** Rounds floating-point hex coordinates to the nearest integer hex via cubic coordinates. */
    static gdx::Vector2 roundHexCoords(const gdx::Vector2& hexCoord);

    static std::vector<HexCoord> getHexCoordsAtDistance(const HexCoord& origin,
                                                        int distance,
                                                        int maxDistance,
                                                        bool worldWrap);

    static std::vector<HexCoord> getHexCoordsInDistance(const HexCoord& origin,
                                                        int distance,
                                                        bool worldWrap);

    /** Gets the number of hexes from origin to destination without respecting world-wrap. */
    static int getDistance(const gdx::Vector2& origin, const gdx::Vector2& destination) noexcept;
    static int getDistance(const HexCoord& origin, const HexCoord& destination) noexcept;
    static int getDistance(int originX, int originY, int destinationX, int destinationY) noexcept;

    /**
     * Returns the hex-space unit step corresponding to clockPosition (0, 2, 4, 6, 8, 10, 12),
     * or HexCoord::Zero if clockPosition is invalid.
     */
    static HexCoord getClockPositionToHexcoord(int clockPosition) noexcept;

    /**
     * Returns the world/screen-space vector corresponding to clockPosition (2, 4, 6, 8, 10, 12),
     * or gdx::Vector2::Zero if clockPosition is invalid.
     */
    static gdx::Vector2 getClockPositionToWorldVector(int clockPosition);

    static int getDistanceFromEdge(const HexCoord& position, const MapParameters& mapParameters);

    /**
     * Maps hexagonal positions centered at (0, 0) to dense non-negative integers starting at 0
     * (ring 1 occupies 1..6, ring 2 occupies 7..18, etc.) for array/bitset indexing.
     */
    static int getZeroBasedIndex(int x, int y);

    /** Simpler reference implementation matching getZeroBasedIndex (for verification/tests). */
    static int mapRelativePositionToPositiveIntRedblob(int x, int y);

    /**
     * Computes a unique index for an ordered (tile, neighbor) pair:
     * tile.zeroBasedIndex * 6 + tile.tileMap.getNeighborTileClockPosition(tile, neighbor) / 2 - 1.
     */
    static int tilesAndNeighborUniqueIndex(const tile::Tile& tile, const tile::Tile& neighbor);

    /** Primitive overload computing tileZeroBasedIndex * 6 + neighborClockPosition / 2 - 1. */
    static constexpr int tilesAndNeighborUniqueIndex(int tileZeroBasedIndex,
                                                     int neighborClockPosition) noexcept {
        return tileZeroBasedIndex * 6 + neighborClockPosition / 2 - 1;
    }

    /** Complete-type template overload directly reading tile.zeroBasedIndex and tileMap clock position. */
    template <typename TileT>
    static int tilesAndNeighborUniqueIndexDirect(const TileT& tile, const TileT& neighbor) {
        if constexpr (requires { tile.tileMap->getNeighborTileClockPosition(tile, neighbor); }) {
            return tilesAndNeighborUniqueIndex(
                tile.zeroBasedIndex, tile.tileMap->getNeighborTileClockPosition(tile, neighbor));
        } else {
            return tilesAndNeighborUniqueIndex(
                tile.zeroBasedIndex, tile.tileMap.getNeighborTileClockPosition(tile, neighbor));
        }
    }

private:
    static gdx::Vector2 getVectorByClockHour(int hour);
};

} // namespace unciv::logic::map

namespace std {

template <>
struct hash<unciv::logic::map::HexCoord> {
    std::size_t operator()(const unciv::logic::map::HexCoord& coord) const noexcept {
        const std::uint64_t packed =
            (static_cast<std::uint64_t>(static_cast<std::uint32_t>(coord.x)) << 32) |
            static_cast<std::uint64_t>(static_cast<std::uint32_t>(coord.y));
        return std::hash<std::uint64_t>{}(packed);
    }
};

template <>
struct hash<unciv::logic::map::InlineHexCoord> {
    std::size_t operator()(const unciv::logic::map::InlineHexCoord& coord) const noexcept {
        return std::hash<std::int32_t>{}(coord.coords);
    }
};

} // namespace std
