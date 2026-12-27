#pragma once

#include "gdx/Math.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace unciv::utils {

// Lightweight integer hex-coordinate key for debug maps, interoperating seamlessly with
// HexCoord (any type exposing numeric .x and .y members), gdx::Vector2, and std::pair<int, int>.
struct HexCoordKey {
    int x = 0;
    int y = 0;

    constexpr HexCoordKey() noexcept = default;
    constexpr HexCoordKey(int x, int y) noexcept : x(x), y(y) {}
    constexpr HexCoordKey(const std::pair<int, int>& p) noexcept : x(p.first), y(p.second) {}
    constexpr HexCoordKey(const gdx::Vector2& v) noexcept
        : x(static_cast<int>(v.x)), y(static_cast<int>(v.y)) {}

    template <typename Coord>
        requires (!std::is_same_v<std::decay_t<Coord>, HexCoordKey> &&
                  !std::is_same_v<std::decay_t<Coord>, gdx::Vector2> &&
                  requires(const Coord& c) {
                      static_cast<int>(c.x);
                      static_cast<int>(c.y);
                  })
    constexpr HexCoordKey(const Coord& coord) noexcept
        : x(static_cast<int>(coord.x)), y(static_cast<int>(coord.y)) {}

    constexpr bool operator==(const HexCoordKey& other) const noexcept {
        return x == other.x && y == other.y;
    }
    constexpr bool operator!=(const HexCoordKey& other) const noexcept {
        return !(*this == other);
    }
    constexpr bool operator<(const HexCoordKey& other) const noexcept {
        return x != other.x ? x < other.x : y < other.y;
    }
};

} // namespace unciv::utils

namespace std {
template <>
struct hash<unciv::utils::HexCoordKey> {
    std::size_t operator()(const unciv::utils::HexCoordKey& key) const noexcept {
        const std::uint64_t ux = static_cast<std::uint32_t>(key.x);
        const std::uint64_t uy = static_cast<std::uint32_t>(key.y);
        return std::hash<std::uint64_t>{}((ux << 32U) | uy);
    }
};
} // namespace std

namespace unciv::utils {

class DebugUtils {
public:
    using CoordKey = HexCoordKey;

    /**
     * This exists so that when debugging we can see the entire map.
     * Remember to turn this to false before commit and upload!
     * Or use the "secret" debug page of the options popup instead.
     */
    static bool VISIBLE_MAP;

    /** This flag paints the tile coordinates directly onto the map tiles. */
    static bool SHOW_TILE_COORDS;

    static bool SHOW_TILE_IMAGE_LOCATIONS;

    /** This flag paints the last computed settler tile ranking onto the map tiles. */
    static bool SHOW_SETTLER_SCORES;

    /** Last settler tile ranking computed by CityLocationTileRanker, for SHOW_SETTLER_SCORES. */
    static std::unordered_map<HexCoordKey, float> SETTLER_SCORES;

    /** For when you need to test something in an advanced game and don't have time to faff around. */
    static bool SUPERCHARGED;

    /** Shows the current FPS in the top-right corner of every screen. */
    static bool SHOW_FPS;

    /** Simulate until this turn on the first "Next turn" button press.
     *  Does not update World View changes until finished.
     *  Set to 0 to disable.
     */
    static int SIMULATE_UNTIL_TURN;

    /** For A/B testing against the unchanged AI.
     *  Gate experimental code with `DebugUtils::CIV_IDS_IN_EXPERIMENT_GROUP.contains(civInfo.civID)`.
     */
    static std::unordered_set<std::string> CIV_IDS_IN_EXPERIMENT_GROUP;

    /** Resets all debug flags and diagnostic containers back to their defaults. */
    static void reset();
};

} // namespace unciv::utils
