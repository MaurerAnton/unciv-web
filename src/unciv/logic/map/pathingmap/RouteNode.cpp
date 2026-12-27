#include "unciv/logic/map/pathingmap/RouteNode.hpp"

#include <mutex>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace unciv::logic::map::pathingmap {

// Compile-time verification of the exact 63-bit packed layout from RouteNode.kt
static_assert(sizeof(RouteNode) == sizeof(std::int64_t),
              "RouteNode must remain a single 64-bit packed value");
static_assert(RouteNode::TILE_IDX_OFFSET == 0, "TILE_IDX_OFFSET must be 0");
static_assert(RouteNode::TILE_IDX_BIT_COUNT == 20, "TILE_IDX_BIT_COUNT must be 20");
static_assert(RouteNode::TILE_IDX_LO_MASK == 0xFFFFFLL, "TILE_IDX_LO_MASK must be 20 ones");
static_assert(RouteNode::MAX_TURNS == 63, "MAX_TURNS must be 63");
static_assert(RouteNode::MAX_VALID_TURNS == 62, "MAX_VALID_TURNS must be 62");
static_assert(RouteNode::UNDERESTIMATED_TOTAL_OFFSET == 47,
              "UNDERESTIMATED_TOTAL_OFFSET must be 47");
static_assert(RouteNode::UNDERESTIMATED_TOTAL_BIT_COUNT == 14,
              "UNDERESTIMATED_TOTAL_BIT_COUNT must be 14");
static_assert(RouteNode::UNDERESTIMATED_TOTAL_LO_MASK == 0x3FFFLL,
              "UNDERESTIMATED_TOTAL_LO_MASK must be 14 ones");
static_assert(RouteNode::UNDERESTIMATED_TOTAL_HI_MASK == (std::int64_t{0x3FFF} << 47),
              "UNDERESTIMATED_TOTAL_HI_MASK must cover bits 47-60");
static_assert(RouteNode::MAX_DAMAGING_TILES == 3, "MAX_DAMAGING_TILES must be 3");
static_assert((static_cast<std::uint64_t>(RouteNode::UNDERESTIMATED_TOTAL_HI_MASK) &
               (std::uint64_t{1} << 63U)) == 0ULL,
              "Sign bit 63 must remain unused");

namespace {

// Canonical ordinals from com.unciv.logic.civilization.diplomacy.RelationshipLevel:
// 0=Unforgivable, 1=Enemy, 2=Afraid, 3=Competitor, 4=Neutral, 5=Favorable, 6=Friend, 7=Ally
constexpr std::int32_t kRelationshipLevelCount = 8;
constexpr std::int32_t kRelationshipUnforgivableOrdinal = 0;
constexpr std::int32_t kRelationshipFavorableOrdinal = 5;

std::mutex& routeNodeHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

RouteNode::RuntimeHooks& routeNodeHooksSlot() {
    static RouteNode::RuntimeHooks hooks;
    return hooks;
}

RouteNode::RuntimeHooks currentRouteNodeHooks() {
    std::lock_guard<std::mutex> lock(routeNodeHooksMutex());
    return routeNodeHooksSlot();
}

void requireInitialized(const RouteNode& node) {
    if (!node.initialized()) {
        throw std::invalid_argument("Failed requirement.");
    }
}

std::int32_t resolveTileZeroBasedIndex(const tile::Tile& tile,
                                       const RouteNode::RuntimeHooks& hooks) {
    if (!hooks.getTileZeroBasedIndex) {
        throw std::logic_error(
            "RouteNode::RuntimeHooks::getTileZeroBasedIndex must be configured");
    }
    return hooks.getTileZeroBasedIndex(tile);
}

std::int32_t resolveTileMapSize(const tile::Tile& tile,
                                const RouteNode::RuntimeHooks& hooks) {
    if (!hooks.getTileMapSize) {
        throw std::logic_error(
            "RouteNode::RuntimeHooks::getTileMapSize must be configured");
    }
    return hooks.getTileMapSize(tile);
}

} // namespace

const FixedPointMovement RouteNode::MAX_MOVE_THIS_TURN =
    FixedPointMovement::fpmFromFixedPointBits(
        static_cast<std::int32_t>(RouteNode::MOVE_THIS_TURN_LO_MASK));

const FixedPointMovement RouteNode::MAX_UNDERESTIMATED_TOTAL =
    FixedPointMovement::fpmFromFixedPointBits(
        static_cast<std::int32_t>(RouteNode::UNDERESTIMATED_TOTAL_LO_MASK));

void RouteNode::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(routeNodeHooksMutex());
    routeNodeHooksSlot() = std::move(hooks);
}

RouteNode::RuntimeHooks RouteNode::getRuntimeHooks() {
    return currentRouteNodeHooks();
}

void RouteNode::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(routeNodeHooksMutex());
    routeNodeHooksSlot() = RuntimeHooks{};
}

RouteNode::RouteNode(const tile::Tile& tile,
                     civilization::diplomacy::RelationshipLevel relationshipLevel,
                     FixedPointMovement moveSinceStoppable,
                     FixedPointMovement moveThisTurn,
                     std::int32_t turns,
                     const tile::Tile& parentTile,
                     std::int32_t damagingTiles,
                     bool damaging) {
    const RuntimeHooks hooks = currentRouteNodeHooks();

    // Mirrors `private val relationshipReq = require(RelationshipLevel.entries.size == MAX_RELATIONSHIP_LEVEL + 1)`
    const std::int32_t relationshipCount =
        hooks.getRelationshipLevelCount ? hooks.getRelationshipLevelCount() : kRelationshipLevelCount;
    if (relationshipCount != MAX_RELATIONSHIP_LEVEL + 1) {
        throw std::invalid_argument("RelationshipLevel entry count mismatch");
    }

    const std::int32_t tileIndex = resolveTileZeroBasedIndex(tile, hooks);
    const std::int32_t tileListSize = resolveTileMapSize(tile, hooks);
    const std::int64_t parentClockDirBits = toParentClockDirBits(tile, parentTile, hooks);

    const std::uint64_t packed =
        static_cast<std::uint64_t>(toTileIdxBits(tile, hooks)) |
        static_cast<std::uint64_t>(toRelationshipLevelBits(relationshipLevel)) |
        static_cast<std::uint64_t>(toMoveSinceStoppableBits(moveSinceStoppable)) |
        static_cast<std::uint64_t>(toMoveThisTurnBits(moveThisTurn)) |
        static_cast<std::uint64_t>(toTurnsBits(turns)) |
        static_cast<std::uint64_t>(parentClockDirBits) |
        static_cast<std::uint64_t>(toDamagingTilesBits(damagingTiles)) |
        static_cast<std::uint64_t>(toDamagingBits(damaging));
    bits = static_cast<std::int64_t>(packed);

    if (tileIndex < 0 || tileIndex >= tileListSize) {
        throw std::invalid_argument("tileList " + std::to_string(tileIndex) + " exceeds max " +
                                    std::to_string(tileListSize));
    }
    if (static_cast<std::int64_t>(tileListSize) > TILE_IDX_LO_MASK) {
        throw std::invalid_argument("tileList " + std::to_string(tileListSize) + " exceeds max " +
                                    std::to_string(TILE_IDX_LO_MASK));
    }
    if (!(moveSinceStoppable >= 0)) {
        throw std::invalid_argument("moveSinceStoppableThisTurn " +
                                    moveSinceStoppable.toString() + " must be positive");
    }
    if (!(moveSinceStoppable <= MAX_MOVE_THIS_TURN)) {
        throw std::invalid_argument("moveSinceStoppableThisTurn " +
                                    moveSinceStoppable.toString() + " exceeds max " +
                                    MAX_MOVE_THIS_TURN.toString());
    }
    if (!(moveThisTurn >= 0)) {
        throw std::invalid_argument("moveThisTurn " + moveThisTurn.toString() +
                                    " must be positive");
    }
    if (!(moveThisTurn <= MAX_MOVE_THIS_TURN)) {
        throw std::invalid_argument("moveThisTurn " + moveThisTurn.toString() + " exceeds max " +
                                    MAX_MOVE_THIS_TURN.toString());
    }
    if (turns < 0) {
        throw std::invalid_argument("turns " + std::to_string(turns) + " must be positive");
    }
    if (turns > MAX_TURNS) {
        throw std::invalid_argument("turns " + std::to_string(turns) + " exceeds max " +
                                    std::to_string(MAX_TURNS));
    }
    if (parentClockDirBits <= 0) {
        const std::int32_t decodedParentClockDir =
            static_cast<std::int32_t>(((bits >> PARENT_TILE_OFFSET) & PARENT_TILE_LO_MASK) * 2);
        throw std::invalid_argument("parentClockDir " + std::to_string(decodedParentClockDir) +
                                    " must be positive");
    }
    if (damagingTiles < 0) {
        throw std::invalid_argument("damagingTiles " + std::to_string(damagingTiles) +
                                    " must be positive");
    }
    if (static_cast<std::int64_t>(damagingTiles) > DAMAGE_TILES_LO_MASK) {
        throw std::invalid_argument("damagingTiles " + std::to_string(damagingTiles) +
                                    " exceeds max " + std::to_string(DAMAGE_TILES_LO_MASK));
    }
}

std::int32_t RouteNode::tileIdx() const {
    requireInitialized(*this);
    return static_cast<std::int32_t>((bits >> TILE_IDX_OFFSET) & TILE_IDX_LO_MASK);
}

tile::Tile& RouteNode::tile(TileMap& tileMap) const {
    const std::int32_t idx = tileIdx();
    const RuntimeHooks hooks = currentRouteNodeHooks();
    if (!hooks.getTileByIndex) {
        throw std::logic_error("RouteNode::RuntimeHooks::getTileByIndex must be configured");
    }
    tile::Tile* result = hooks.getTileByIndex(tileMap, idx);
    if (result == nullptr) {
        throw std::out_of_range("RouteNode::tile: tile index " + std::to_string(idx) +
                                " out of range");
    }
    return *result;
}

const tile::Tile& RouteNode::tile(const TileMap& tileMap) const {
    const std::int32_t idx = tileIdx();
    const RuntimeHooks hooks = currentRouteNodeHooks();
    if (!hooks.getTileByIndex) {
        throw std::logic_error("RouteNode::RuntimeHooks::getTileByIndex must be configured");
    }
    const tile::Tile* result = hooks.getTileByIndex(tileMap, idx);
    if (result == nullptr) {
        throw std::out_of_range("RouteNode::tile: tile index " + std::to_string(idx) +
                                " out of range");
    }
    return *result;
}

std::int64_t RouteNode::relationshipLevelBits() const {
    requireInitialized(*this);
    return (bits >> RELATIONSHIP_LEVEL_OFFSET) & RELATIONSHIP_LEVEL_LO_MASK;
}

civilization::diplomacy::RelationshipLevel RouteNode::relationshipLevel() const {
    const std::int32_t ordinal =
        MAX_RELATIONSHIP_LEVEL - static_cast<std::int32_t>(relationshipLevelBits());
    return static_cast<civilization::diplomacy::RelationshipLevel>(ordinal);
}

FixedPointMovement RouteNode::moveSinceStoppable() const {
    requireInitialized(*this);
    const std::int64_t fieldBits =
        (bits >> MOVE_SINCE_STOPPABLE_OFFSET) & MOVE_SINCE_STOPPABLE_LO_MASK;
    return FixedPointMovement::fpmFromFixedPointBits(static_cast<std::int32_t>(fieldBits));
}

FixedPointMovement RouteNode::moveUsedThisTurn() const {
    requireInitialized(*this);
    const std::int64_t fieldBits = (bits >> MOVE_THIS_TURN_OFFSET) & MOVE_THIS_TURN_LO_MASK;
    return FixedPointMovement::fpmFromFixedPointBits(static_cast<std::int32_t>(fieldBits));
}

std::int32_t RouteNode::turns() const {
    requireInitialized(*this);
    return static_cast<std::int32_t>((bits >> TURNS_OFFSET) & TURNS_LO_MASK);
}

std::int32_t RouteNode::parentClockDir() const {
    requireInitialized(*this);
    return static_cast<std::int32_t>(((bits >> PARENT_TILE_OFFSET) & PARENT_TILE_LO_MASK) * 2);
}

tile::Tile& RouteNode::parentTile(TileMap& tileMap) const {
    const std::int32_t idx = parentClockDir();
    tile::Tile& currentTile = tile(tileMap);
    if (idx == NO_PARENT_TILE_VALUE) {
        return currentTile;
    }
    const RuntimeHooks hooks = currentRouteNodeHooks();
    if (!hooks.getClockPositionNeighborTile) {
        throw std::logic_error(
            "RouteNode::RuntimeHooks::getClockPositionNeighborTile must be configured");
    }
    tile::Tile* neighbor = hooks.getClockPositionNeighborTile(tileMap, currentTile, idx);
    if (neighbor == nullptr) {
        throw std::runtime_error(
            "RouteNode::parentTile: neighbor tile at clock position " + std::to_string(idx) +
            " is null");
    }
    return *neighbor;
}

const tile::Tile& RouteNode::parentTile(const TileMap& tileMap) const {
    const std::int32_t idx = parentClockDir();
    const tile::Tile& currentTile = tile(tileMap);
    if (idx == NO_PARENT_TILE_VALUE) {
        return currentTile;
    }
    const RuntimeHooks hooks = currentRouteNodeHooks();
    if (!hooks.getClockPositionNeighborTile) {
        throw std::logic_error(
            "RouteNode::RuntimeHooks::getClockPositionNeighborTile must be configured");
    }
    const tile::Tile* neighbor = hooks.getClockPositionNeighborTile(tileMap, currentTile, idx);
    if (neighbor == nullptr) {
        throw std::runtime_error(
            "RouteNode::parentTile: neighbor tile at clock position " + std::to_string(idx) +
            " is null");
    }
    return *neighbor;
}

bool RouteNode::canStopOn() const {
    return moveSinceStoppable() == FixedPointMovement::FPM_ZERO;
}

bool RouteNode::endTurnWithoutMoreDamage() const {
    requireInitialized(*this);
    return ((bits >> DAMAGING_OFFSET) & std::int64_t{1}) == 0;
}

std::int32_t RouteNode::damagingTiles() const {
    requireInitialized(*this);
    return static_cast<std::int32_t>((bits >> DAMAGE_TILES_OFFSET) & DAMAGE_TILES_LO_MASK);
}

bool RouteNode::isNoPathingNode() const {
    return moveSinceStoppable().bits == static_cast<std::int32_t>(MOVE_SINCE_STOPPABLE_LO_MASK);
}

std::string RouteNode::toString() const {
    return "RouteNode[tile=" + std::to_string(tileIdx()) + ", turns=" + std::to_string(turns()) +
           ", moveUsedThisTurn=" + moveUsedThisTurn().toString() + "]";
}

std::string RouteNode::toString(const TileMap& tileMap) const {
    const RuntimeHooks hooks = currentRouteNodeHooks();
    const std::int32_t idx = tileIdx();
    std::string tileStr;
    if (hooks.getTileByIndex && hooks.tileToString) {
        const tile::Tile* tilePtr = hooks.getTileByIndex(tileMap, idx);
        if (tilePtr == nullptr) {
            throw std::out_of_range("RouteNode::toString: tile index " + std::to_string(idx) +
                                    " out of range");
        }
        tileStr = hooks.tileToString(*tilePtr);
    } else {
        tileStr = std::to_string(idx);
    }
    return "RouteNode[tile=" + tileStr + ", turns=" + std::to_string(turns()) +
           ", moveThisTurn=" + moveUsedThisTurn().toString() + "]";
}

std::int64_t RouteNode::toParentClockDirBits(const tile::Tile& tile,
                                             const tile::Tile& parentTile,
                                             const RuntimeHooks& hooks) {
    std::int64_t halfClockDir = NO_PARENT_TILE_BITS;
    if (&tile != &parentTile) {
        if (!hooks.getNeighborTileClockPosition) {
            throw std::logic_error(
                "RouteNode::RuntimeHooks::getNeighborTileClockPosition must be configured");
        }
        halfClockDir =
            static_cast<std::int64_t>(hooks.getNeighborTileClockPosition(tile, parentTile)) / 2;
    }
    return static_cast<std::int64_t>(
        static_cast<std::uint64_t>(halfClockDir) << PARENT_TILE_OFFSET);
}

std::int64_t RouteNode::toTileIdxBits(const tile::Tile& tile, const RuntimeHooks& hooks) {
    const std::int32_t idx = resolveTileZeroBasedIndex(tile, hooks);
    return static_cast<std::int64_t>(
        static_cast<std::uint64_t>(static_cast<std::int64_t>(idx)) << TILE_IDX_OFFSET);
}

std::int64_t RouteNode::toRelationshipLevelBits(
    civilization::diplomacy::RelationshipLevel relationshipLevel) {
    const std::int32_t ordinal = static_cast<std::int32_t>(relationshipLevel);
    if (ordinal < 0 || ordinal > MAX_RELATIONSHIP_LEVEL) {
        throw std::invalid_argument("relationshipLevel ordinal " + std::to_string(ordinal) +
                                    " out of range [0, " +
                                    std::to_string(MAX_RELATIONSHIP_LEVEL) + "]");
    }
    const std::int64_t inverted = static_cast<std::int64_t>(MAX_RELATIONSHIP_LEVEL - ordinal);
    return static_cast<std::int64_t>(
        static_cast<std::uint64_t>(inverted) << RELATIONSHIP_LEVEL_OFFSET);
}

RouteNode RouteNode::noPathingNode(const tile::Tile& tile, std::int32_t turn) {
    return RouteNode(
        tile,
        static_cast<civilization::diplomacy::RelationshipLevel>(kRelationshipUnforgivableOrdinal),
        MAX_MOVE_THIS_TURN,
        MAX_MOVE_THIS_TURN,
        turn,
        tile,
        MAX_DAMAGING_TILES,
        false);
}

RouteNode RouteNode::rootNode(const tile::Tile& tile, FixedPointMovement moveThisTurn) {
    return RouteNode(
        tile,
        // irrelevant since we start here
        static_cast<civilization::diplomacy::RelationshipLevel>(kRelationshipFavorableOrdinal),
        FixedPointMovement::FPM_ZERO,
        moveThisTurn,
        0,
        tile,
        0,
        // irrelevant: the root is never a candidate parentTile in pathAsListNoDamage
        false);
}

std::ostream& operator<<(std::ostream& os, RouteNode node) {
    return os << node.toString();
}

} // namespace unciv::logic::map::pathingmap
