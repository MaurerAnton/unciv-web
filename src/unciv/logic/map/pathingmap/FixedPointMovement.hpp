#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>

namespace unciv::logic::map::pathingmap {

/**
 * Fixed-point movement value (base 30) for pathfinding, avoiding heap allocations.
 *
 * Represents movement distances using fixed-point arithmetic with a scaling base of 30,
 * meaning 1.0f movement = 30 internal units. This allows integer arithmetic without
 * floating-point overhead during A* pathfinding.
 *
 * Constraint:
 * FPM values are constrained to a few bits when packed into routing node structures
 * (see RouteNode::moveSinceStoppable: 9 bits, RouteNode::moveUsedThisTurn: 9 bits,
 * PrioritizedNode::underestimatedTotal: 14 bits).
 * The internal `bits` field must fit within [0, 16384) for multi-turn movement costs,
 * or [0, 512) for single-turn costs. Valid multi-turn movement values therefore range
 * from 0.0f to 546.1f, and single-turn ones from 0.0f to 17.03333f.
 *
 * Rounding:
 * Non-integer float -> FixedPointMovement rounds to nearest 1/30th via HALF_UP.
 * FixedPointMovement -> float holds the closest value that float supports, which is
 * never exact. Therefore FPM -> float -> FPM round-trips losslessly, while
 * float -> FPM -> float is rounded to a value extremely close to a multiple of 1/30th.
 *
 * Mirrors `com.unciv.logic.map.pathingmap.FixedPointMovement` 1:1.
 */
class FixedPointMovement {
public:
    /** The internal fixed-point representation (scaled by MOVE_SPEED_BASE = 30). */
    std::int32_t bits = 0;

    constexpr FixedPointMovement() noexcept = default;
    constexpr FixedPointMovement(const FixedPointMovement&) noexcept = default;
    constexpr FixedPointMovement& operator=(const FixedPointMovement&) noexcept = default;
    constexpr FixedPointMovement(FixedPointMovement&&) noexcept = default;
    constexpr FixedPointMovement& operator=(FixedPointMovement&&) noexcept = default;
    ~FixedPointMovement() = default;

    // Companion constants
    static const FixedPointMovement FPM_ZERO;
    static const FixedPointMovement FPM_POINT_FIVE;
    static const FixedPointMovement FPM_ONE;

    // Companion factory functions
    static constexpr FixedPointMovement fpmFromFixedPointBits(std::int32_t rawBits) noexcept {
        return FixedPointMovement(rawBits);
    }

    static constexpr FixedPointMovement fpmFromMovement(std::int32_t move) noexcept {
        return FixedPointMovement(move * MOVE_SPEED_BASE);
    }

    /** Converts a float movement value to FixedPointMovement using HALF_UP rounding. */
    static FixedPointMovement fpmFromMovement(float move) noexcept;

    // Addition (FixedPointMovement on the left)
    constexpr FixedPointMovement plus(FixedPointMovement other) const noexcept {
        return FixedPointMovement(bits + other.bits);
    }
    constexpr FixedPointMovement plus(std::int32_t value) const noexcept {
        return FixedPointMovement(bits + value * MOVE_SPEED_BASE);
    }
    FixedPointMovement plus(float value) const noexcept;

    constexpr FixedPointMovement operator+(FixedPointMovement other) const noexcept {
        return plus(other);
    }
    constexpr FixedPointMovement operator+(std::int32_t value) const noexcept {
        return plus(value);
    }
    FixedPointMovement operator+(float value) const noexcept;

    constexpr FixedPointMovement& operator+=(FixedPointMovement other) noexcept {
        bits += other.bits;
        return *this;
    }
    constexpr FixedPointMovement& operator+=(std::int32_t value) noexcept {
        bits += value * MOVE_SPEED_BASE;
        return *this;
    }
    FixedPointMovement& operator+=(float value) noexcept;

    // Subtraction (FixedPointMovement on the left)
    constexpr FixedPointMovement minus(FixedPointMovement other) const noexcept {
        return FixedPointMovement(bits - other.bits);
    }
    constexpr FixedPointMovement minus(std::int32_t value) const noexcept {
        return FixedPointMovement(bits - value * MOVE_SPEED_BASE);
    }
    FixedPointMovement minus(float value) const noexcept;

    constexpr FixedPointMovement operator-(FixedPointMovement other) const noexcept {
        return minus(other);
    }
    constexpr FixedPointMovement operator-(std::int32_t value) const noexcept {
        return minus(value);
    }
    FixedPointMovement operator-(float value) const noexcept;

    constexpr FixedPointMovement& operator-=(FixedPointMovement other) noexcept {
        bits -= other.bits;
        return *this;
    }
    constexpr FixedPointMovement& operator-=(std::int32_t value) noexcept {
        bits -= value * MOVE_SPEED_BASE;
        return *this;
    }
    FixedPointMovement& operator-=(float value) noexcept;

    // Multiplication (FixedPointMovement on the left)
    constexpr FixedPointMovement times(FixedPointMovement other) const noexcept {
        return FixedPointMovement(static_cast<std::int32_t>(
            (static_cast<std::int64_t>(bits) * static_cast<std::int64_t>(other.bits)) /
            MOVE_SPEED_BASE));
    }
    constexpr FixedPointMovement times(std::int32_t multiplier) const noexcept {
        return FixedPointMovement(bits * multiplier);
    }
    FixedPointMovement times(float multiplier) const noexcept;

    constexpr FixedPointMovement operator*(FixedPointMovement other) const noexcept {
        return times(other);
    }
    constexpr FixedPointMovement operator*(std::int32_t multiplier) const noexcept {
        return times(multiplier);
    }
    FixedPointMovement operator*(float multiplier) const noexcept;

    constexpr FixedPointMovement& operator*=(FixedPointMovement other) noexcept {
        *this = times(other);
        return *this;
    }
    constexpr FixedPointMovement& operator*=(std::int32_t multiplier) noexcept {
        bits *= multiplier;
        return *this;
    }
    FixedPointMovement& operator*=(float multiplier) noexcept;

    // Division (FixedPointMovement on the left)
    constexpr FixedPointMovement div(FixedPointMovement other) const noexcept {
        return FixedPointMovement(static_cast<std::int32_t>(
            (static_cast<std::int64_t>(bits) * static_cast<std::int64_t>(MOVE_SPEED_BASE)) /
            static_cast<std::int64_t>(other.bits)));
    }
    constexpr FixedPointMovement div(std::int32_t divisor) const noexcept {
        return FixedPointMovement(bits / divisor);
    }
    FixedPointMovement div(float divisor) const noexcept;

    constexpr FixedPointMovement operator/(FixedPointMovement other) const noexcept {
        return div(other);
    }
    constexpr FixedPointMovement operator/(std::int32_t divisor) const noexcept {
        return div(divisor);
    }
    FixedPointMovement operator/(float divisor) const noexcept;

    constexpr FixedPointMovement& operator/=(FixedPointMovement other) noexcept {
        *this = div(other);
        return *this;
    }
    constexpr FixedPointMovement& operator/=(std::int32_t divisor) noexcept {
        bits /= divisor;
        return *this;
    }
    FixedPointMovement& operator/=(float divisor) noexcept;

    // Comparisons
    constexpr std::int32_t compareTo(FixedPointMovement other) const noexcept {
        return bits < other.bits ? -1 : (bits > other.bits ? 1 : 0);
    }
    constexpr std::int32_t compareTo(std::int32_t other) const noexcept {
        const std::int64_t lhs = static_cast<std::int64_t>(bits);
        const std::int64_t rhs =
            static_cast<std::int64_t>(other) * static_cast<std::int64_t>(MOVE_SPEED_BASE);
        return lhs < rhs ? -1 : (lhs > rhs ? 1 : 0);
    }
    std::int32_t compareTo(float other) const noexcept;

    constexpr bool operator==(FixedPointMovement other) const noexcept {
        return bits == other.bits;
    }
    constexpr bool operator!=(FixedPointMovement other) const noexcept {
        return bits != other.bits;
    }
    constexpr bool operator<(FixedPointMovement other) const noexcept {
        return bits < other.bits;
    }
    constexpr bool operator<=(FixedPointMovement other) const noexcept {
        return bits <= other.bits;
    }
    constexpr bool operator>(FixedPointMovement other) const noexcept {
        return bits > other.bits;
    }
    constexpr bool operator>=(FixedPointMovement other) const noexcept {
        return bits >= other.bits;
    }

    constexpr bool operator<(std::int32_t other) const noexcept { return compareTo(other) < 0; }
    constexpr bool operator<=(std::int32_t other) const noexcept { return compareTo(other) <= 0; }
    constexpr bool operator>(std::int32_t other) const noexcept { return compareTo(other) > 0; }
    constexpr bool operator>=(std::int32_t other) const noexcept { return compareTo(other) >= 0; }

    bool operator<(float other) const noexcept;
    bool operator<=(float other) const noexcept;
    bool operator>(float other) const noexcept;
    bool operator>=(float other) const noexcept;

    // Conversions and clamping
    constexpr float toFloat() const noexcept {
        return static_cast<float>(bits) / 30.0f;
    }

    constexpr FixedPointMovement coerceAtMost(FixedPointMovement maxValue) const noexcept {
        return FixedPointMovement(bits > maxValue.bits ? maxValue.bits : bits);
    }

    constexpr FixedPointMovement coerceAtLeast(FixedPointMovement minValue) const noexcept {
        return FixedPointMovement(bits < minValue.bits ? minValue.bits : bits);
    }

    /**
     * Clamps this value within [minValue, maxValue].
     * Throws std::invalid_argument if minValue > maxValue (mirroring Kotlin Int.coerceIn).
     */
    FixedPointMovement coerceIn(FixedPointMovement minValue, FixedPointMovement maxValue) const;

    constexpr std::int32_t hashCode() const noexcept { return bits; }

    std::string toString() const;

private:
    static constexpr std::int32_t MOVE_SPEED_BASE = 30;

    explicit constexpr FixedPointMovement(std::int32_t rawBits) noexcept : bits(rawBits) {}
};

std::ostream& operator<<(std::ostream& os, FixedPointMovement value);

} // namespace unciv::logic::map::pathingmap

namespace std {
template <>
struct hash<unciv::logic::map::pathingmap::FixedPointMovement> {
    std::size_t operator()(
        unciv::logic::map::pathingmap::FixedPointMovement value) const noexcept {
        return std::hash<std::int32_t>{}(value.bits);
    }
};
} // namespace std
