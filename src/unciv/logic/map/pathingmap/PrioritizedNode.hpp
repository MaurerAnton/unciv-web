#pragma once

#include "unciv/logic/map/pathingmap/FixedPointMovement.hpp"
#include "unciv/logic/map/pathingmap/RouteNode.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>

namespace unciv::logic::map::pathingmap {

/**
 * Packs all information needed to prioritize an A* frontier node into a single 64-bit signed
 * integer, avoiding heap allocations and allowing direct 64-bit integer comparison in
 * LongPriorityQueue.
 *
 * Shares the lower 47 bits (tileIdx, relationshipLevel, moveSinceStoppable, moveUsedThisTurn,
 * turns) and upper 2 bits (damagingTiles) with RouteNode, replacing bits 47-60 (parentClockDir,
 * damaging, padding) with the 14-bit base-30 fixed-point `underestimatedTotal`.
 *
 * Mirrors `com.unciv.logic.map.pathingmap.PrioritizedNode` 1:1.
 */
class PrioritizedNode {
public:
    /** Packed 64-bit priority-queue entry (values > 0 are initialized). */
    std::int64_t bits = 0;

    explicit constexpr PrioritizedNode(std::int64_t rawBits = 0) noexcept : bits(rawBits) {}

    /**
     * Constructs a PrioritizedNode by overwriting bits 47-60 of `node` with `underestimatedTotal`.
     * Throws std::invalid_argument if `underestimatedTotal <= 0` or
     * `underestimatedTotal > RouteNode::MAX_UNDERESTIMATED_TOTAL`.
     */
    PrioritizedNode(RouteNode node, FixedPointMovement underestimatedTotal);

    constexpr PrioritizedNode(const PrioritizedNode&) noexcept = default;
    constexpr PrioritizedNode& operator=(const PrioritizedNode&) noexcept = default;
    constexpr PrioritizedNode(PrioritizedNode&&) noexcept = default;
    constexpr PrioritizedNode& operator=(PrioritizedNode&&) noexcept = default;
    ~PrioritizedNode() = default;

    /** Returns the packed tile zero-based index; throws std::invalid_argument if uninitialized. */
    std::int32_t tileIdx() const;

    /** Returns the 14-bit fixed-point underestimated total movement toward the destination. */
    constexpr FixedPointMovement underestimatedTotal() const noexcept {
        const std::int64_t fieldBits =
            (bits >> RouteNode::UNDERESTIMATED_TOTAL_OFFSET) &
            RouteNode::UNDERESTIMATED_TOTAL_LO_MASK;
        return FixedPointMovement::fpmFromFixedPointBits(static_cast<std::int32_t>(fieldBits));
    }

    /** True iff bits > 0 (mirrors `val initialized: Boolean get() = bits > 0`). */
    constexpr bool initialized() const noexcept { return bits > 0; }

    std::string toString() const;

    constexpr std::int32_t compareTo(PrioritizedNode other) const noexcept {
        return bits < other.bits ? -1 : (bits > other.bits ? 1 : 0);
    }

    constexpr bool operator==(PrioritizedNode other) const noexcept { return bits == other.bits; }
    constexpr bool operator!=(PrioritizedNode other) const noexcept { return bits != other.bits; }
    constexpr bool operator<(PrioritizedNode other) const noexcept { return bits < other.bits; }
    constexpr bool operator<=(PrioritizedNode other) const noexcept { return bits <= other.bits; }
    constexpr bool operator>(PrioritizedNode other) const noexcept { return bits > other.bits; }
    constexpr bool operator>=(PrioritizedNode other) const noexcept { return bits >= other.bits; }

    constexpr std::int32_t hashCode() const noexcept {
        const auto u = static_cast<std::uint64_t>(bits);
        return static_cast<std::int32_t>(u ^ (u >> 32U));
    }

private:
    static constexpr std::int64_t toUnderestimatedTotalbits(
        FixedPointMovement priority) noexcept {
        return static_cast<std::int64_t>(
            static_cast<std::uint64_t>(static_cast<std::int64_t>(priority.bits))
            << RouteNode::UNDERESTIMATED_TOTAL_OFFSET);
    }
};

std::ostream& operator<<(std::ostream& os, PrioritizedNode node);

} // namespace unciv::logic::map::pathingmap

namespace std {
template <>
struct hash<unciv::logic::map::pathingmap::PrioritizedNode> {
    std::size_t operator()(
        unciv::logic::map::pathingmap::PrioritizedNode node) const noexcept {
        return std::hash<std::int64_t>{}(node.bits);
    }
};
} // namespace std
