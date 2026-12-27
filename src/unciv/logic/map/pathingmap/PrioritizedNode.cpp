#include "unciv/logic/map/pathingmap/PrioritizedNode.hpp"

#include <ostream>
#include <stdexcept>
#include <string>

namespace unciv::logic::map::pathingmap {

static_assert(sizeof(PrioritizedNode) == sizeof(std::int64_t),
              "PrioritizedNode must remain a single 64-bit packed value");

PrioritizedNode::PrioritizedNode(RouteNode node, FixedPointMovement underestimatedTotal)
    : bits(static_cast<std::int64_t>(
          (static_cast<std::uint64_t>(node.bits) &
           ~static_cast<std::uint64_t>(RouteNode::UNDERESTIMATED_TOTAL_HI_MASK)) |
          static_cast<std::uint64_t>(toUnderestimatedTotalbits(underestimatedTotal)))) {
    if (!(underestimatedTotal > 0)) {
        throw std::invalid_argument("underestimatedTotal " + underestimatedTotal.toString() +
                                    " must be positive");
    }
    if (!(underestimatedTotal <= RouteNode::MAX_UNDERESTIMATED_TOTAL)) {
        throw std::invalid_argument("underestimatedTotal " + underestimatedTotal.toString() +
                                    " exceeds max " +
                                    RouteNode::MAX_UNDERESTIMATED_TOTAL.toString());
    }
}

std::int32_t PrioritizedNode::tileIdx() const {
    if (!initialized()) {
        throw std::invalid_argument("Failed requirement.");
    }
    return static_cast<std::int32_t>(
        (bits >> RouteNode::TILE_IDX_OFFSET) & RouteNode::TILE_IDX_LO_MASK);
}

std::string PrioritizedNode::toString() const {
    return "PrioritizedNode[underestimatedTotal=" + underestimatedTotal().toString() + " " +
           RouteNode(bits).toString() + "]";
}

std::ostream& operator<<(std::ostream& os, PrioritizedNode node) {
    return os << node.toString();
}

} // namespace unciv::logic::map::pathingmap
