#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/pathingmap/FixedPointMovement.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>

// Additional forward declaration not yet listed in ForwardDecls.hpp.
// Underlying type intentionally remains default `int` to match enum class RelationshipLevel
// (0=Unforgivable, 1=Enemy, 2=Afraid, 3=Competitor, 4=Neutral, 5=Favorable, 6=Friend, 7=Ally).
namespace unciv::logic::civilization::diplomacy {
enum class RelationshipLevel;
} // namespace unciv::logic::civilization::diplomacy

namespace unciv::logic::map::pathingmap {

/**
 * All the information needed about a route node, packed into a single 64-bit signed integer.
 *
 * Bit layout (from LSB to MSB, 63 bits used, sign bit 63 always 0):
 * - bits  0-19 (20b): tileIdx (Tile.zeroBasedIndex, max 1,048,575 tiles)
 * - bits 20-22 ( 3b): relationshipLevel encoded as (7 - ordinal), so Ally=0 (highest priority)
 * - bits 23-31 ( 9b): moveSinceStoppable (base-30 fixed point, 0..511; 0 iff canStopOn)
 * - bits 32-40 ( 9b): moveUsedThisTurn (base-30 fixed point, 0..511)
 * - bits 41-46 ( 6b): turns (0..63; 0 = reachable on current turn)
 * - bits 47-60 (14b): PrioritizedNode::underestimatedTotal (in PrioritizedNode)
 *   In RouteNode, overlaid on bits 47-60:
 *   - bits 47-49 (3b): parentClockDir / 2 (1..6 for clock dirs 2..12, 7 = NO_PARENT_TILE_VALUE 14;
 *                      0 is never valid, guaranteeing an initialized RouteNode is never 0)
 *   - bit  50    (1b): damaging flag (1 = tile causes end-turn damage, 0 = endTurnWithoutMoreDamage)
 *   - bits 51-60 (10b): zero padding
 * - bits 61-62 ( 2b): damagingTiles (0..3 turns ended on damaging tiles; highest priority key)
 * - bit  63    ( 1b): sign bit (always 0)
 *
 * Tiles that cannot be pathed to at all store the maximum value in all fields except
 * zeroBasedIndex (see RouteNode::noPathingNode).
 *
 * Mirrors `com.unciv.logic.map.pathingmap.RouteNode` 1:1.
 */
class RouteNode {
public:
    /**
     * Optional runtime callbacks decoupling RouteNode from complete higher-layer definitions
     * (Tile, TileMap, RelationshipLevel).
     */
    struct RuntimeHooks {
        /** Mirrors `tile.zeroBasedIndex`. */
        std::function<std::int32_t(const tile::Tile& tile)> getTileZeroBasedIndex;

        /** Mirrors `tile.tileMap.tileList.size`. */
        std::function<std::int32_t(const tile::Tile& tile)> getTileMapSize;

        /**
         * Mirrors `tile.tileMap.getNeighborTileClockPosition(tile, parentTile)`.
         * Returns clock position in {2, 4, 6, 8, 10, 12}, or -1 if not neighbors.
         */
        std::function<std::int32_t(const tile::Tile& tile, const tile::Tile& parentTile)>
            getNeighborTileClockPosition;

        /** Mirrors `tileMap.tileList[tileIdx]`. Returns nullptr if out of bounds. */
        std::function<tile::Tile*(const TileMap& tileMap, std::int32_t tileIdx)> getTileByIndex;

        /**
         * Mirrors `tileMap.getClockPositionNeighborTile(tile, clockPosition)`.
         * Returns nullptr if no neighbor exists at that clock position.
         */
        std::function<tile::Tile*(const TileMap& tileMap,
                                  const tile::Tile& tile,
                                  std::int32_t clockPosition)>
            getClockPositionNeighborTile;

        /** Mirrors `tile.toString()`. */
        std::function<std::string(const tile::Tile& tile)> tileToString;

        /**
         * Optional check mirroring `require(RelationshipLevel.entries.size == MAX_RELATIONSHIP_LEVEL + 1)`.
         * Defaults to 8 when unset.
         */
        std::function<std::int32_t()> getRelationshipLevelCount;
    };

    /** Packed 64-bit node payload (0 means uninitialized). */
    std::int64_t bits = 0;

    explicit constexpr RouteNode(std::int64_t rawBits = 0) noexcept : bits(rawBits) {}

    RouteNode(const tile::Tile& tile,
              civilization::diplomacy::RelationshipLevel relationshipLevel,
              FixedPointMovement moveSinceStoppable,
              FixedPointMovement moveThisTurn,
              std::int32_t turns,
              const tile::Tile& parentTile,
              std::int32_t damagingTiles,
              bool damaging);

    constexpr RouteNode(const RouteNode&) noexcept = default;
    constexpr RouteNode& operator=(const RouteNode&) noexcept = default;
    constexpr RouteNode(RouteNode&&) noexcept = default;
    constexpr RouteNode& operator=(RouteNode&&) noexcept = default;
    ~RouteNode() = default;

    // Companion constants (public + Kotlin-internal constants exposed for PrioritizedNode & pathfinder)
    // bits 0-19 (20b = 1048576 tiles) are the zeroBasedIndex of this tile
    static constexpr std::int32_t TILE_IDX_OFFSET = 0;
    static constexpr std::int32_t TILE_IDX_BIT_COUNT = 20;
    static constexpr std::int64_t TILE_IDX_LO_MASK =
        (std::int64_t{1} << TILE_IDX_BIT_COUNT) - 1;

private:
    // bits 20-22 (3b = 8 values) are our relationship with the owning civ
    static constexpr std::int32_t RELATIONSHIP_LEVEL_OFFSET =
        TILE_IDX_OFFSET + TILE_IDX_BIT_COUNT;
    static constexpr std::int32_t RELATIONSHIP_LEVEL_BIT_COUNT = 3;
    static constexpr std::int64_t RELATIONSHIP_LEVEL_LO_MASK =
        (std::int64_t{1} << RELATIONSHIP_LEVEL_BIT_COUNT) - 1;
    static constexpr std::int32_t MAX_RELATIONSHIP_LEVEL = 7;

    // bits 23-31 (9b = 512 values) are the base-30 movement used since the last stoppable tile
    static constexpr std::int32_t MOVE_SINCE_STOPPABLE_OFFSET =
        RELATIONSHIP_LEVEL_OFFSET + RELATIONSHIP_LEVEL_BIT_COUNT;
    static constexpr std::int32_t MOVE_SINCE_STOPPABLE_BIT_COUNT = 9;
    static constexpr std::int64_t MOVE_SINCE_STOPPABLE_LO_MASK =
        (std::int64_t{1} << MOVE_SINCE_STOPPABLE_BIT_COUNT) - 1;

    // bits 32-40 (9b = 512 values) are the base-30 movement used on this turn
    static constexpr std::int32_t MOVE_THIS_TURN_OFFSET =
        MOVE_SINCE_STOPPABLE_OFFSET + MOVE_SINCE_STOPPABLE_BIT_COUNT;
    static constexpr std::int32_t MOVE_THIS_TURN_BIT_COUNT = 9;
    static constexpr std::int64_t MOVE_THIS_TURN_LO_MASK =
        (std::int64_t{1} << MOVE_THIS_TURN_BIT_COUNT) - 1;

    // bits 41-46 (6b = 63 turns) are the number of turns to get to this tile (0 = this turn)
    static constexpr std::int32_t TURNS_OFFSET =
        MOVE_THIS_TURN_OFFSET + MOVE_THIS_TURN_BIT_COUNT;
    static constexpr std::int32_t TURNS_BIT_COUNT = 6;
    static constexpr std::int64_t TURNS_LO_MASK =
        (std::int64_t{1} << TURNS_BIT_COUNT) - 1;

public:
    static const FixedPointMovement MAX_MOVE_THIS_TURN;
    static constexpr std::int32_t MAX_TURNS = static_cast<std::int32_t>(TURNS_LO_MASK);
    static constexpr std::int32_t MAX_VALID_TURNS = MAX_TURNS - 1;

    // [PrioritizedNode] bits 47-60 (14b) are the underestimated total movement toward target
    static constexpr std::int32_t UNDERESTIMATED_TOTAL_OFFSET =
        TURNS_OFFSET + TURNS_BIT_COUNT;
    static constexpr std::int32_t UNDERESTIMATED_TOTAL_BIT_COUNT = 14;
    static constexpr std::int64_t UNDERESTIMATED_TOTAL_LO_MASK =
        (std::int64_t{1} << UNDERESTIMATED_TOTAL_BIT_COUNT) - 1;
    static constexpr std::int64_t UNDERESTIMATED_TOTAL_HI_MASK =
        UNDERESTIMATED_TOTAL_LO_MASK << UNDERESTIMATED_TOTAL_OFFSET;
    static const FixedPointMovement MAX_UNDERESTIMATED_TOTAL;

private:
    // [RouteNode] bits 47-49 (3b = 8 values > 6 neighbors + 1 self): parent clock dir / 2
    // No-parent is 7 (clock value 14), and 0 is never valid.
    static constexpr std::int32_t PARENT_TILE_OFFSET = UNDERESTIMATED_TOTAL_OFFSET;
    static constexpr std::int32_t PARENT_TILE_BIT_COUNT = 3;
    static constexpr std::int64_t PARENT_TILE_LO_MASK =
        (std::int64_t{1} << PARENT_TILE_BIT_COUNT) - 1;
    static constexpr std::int64_t NO_PARENT_TILE_BITS = 7;
    static constexpr std::int32_t NO_PARENT_TILE_VALUE = 14;

    // [RouteNode] bit 50 tracks whether THIS tile itself is damaging, unconditionally.
    static constexpr std::int32_t DAMAGING_OFFSET = PARENT_TILE_OFFSET + PARENT_TILE_BIT_COUNT;

    // [RouteNode] bits 51-60 (10b) are padding, only used by PrioritizedNode's underestimatedTotal.
    // bits 61-62 (2b = 4 values) are the number of turns ended in damaging tiles.
    static constexpr std::int32_t DAMAGE_TILES_OFFSET =
        UNDERESTIMATED_TOTAL_OFFSET + UNDERESTIMATED_TOTAL_BIT_COUNT;
    static constexpr std::int32_t DAMAGE_TILES_BIT_COUNT = 2;
    static constexpr std::int64_t DAMAGE_TILES_LO_MASK =
        (std::int64_t{1} << DAMAGE_TILES_BIT_COUNT) - 1;

public:
    static constexpr std::int32_t MAX_DAMAGING_TILES =
        static_cast<std::int32_t>(DAMAGE_TILES_LO_MASK);

    // Field accessors mirroring RouteNode.kt properties and methods
    std::int32_t tileIdx() const;
    tile::Tile& tile(TileMap& tileMap) const;
    const tile::Tile& tile(const TileMap& tileMap) const;

    civilization::diplomacy::RelationshipLevel relationshipLevel() const;
    FixedPointMovement moveSinceStoppable() const;
    FixedPointMovement moveUsedThisTurn() const;
    std::int32_t turns() const;

    std::int32_t parentClockDir() const;
    tile::Tile& parentTile(TileMap& tileMap) const;
    const tile::Tile& parentTile(const TileMap& tileMap) const;

    /**
     * True if the unit can end turn on this tile (derived from moveSinceStoppable == FPM_ZERO).
     */
    bool canStopOn() const;

    /** True if THIS tile itself does NOT cause end-turn damage. */
    bool endTurnWithoutMoreDamage() const;

    /** Number of turns ended on damaging tiles along this route (0..3). */
    std::int32_t damagingTiles() const;

    /** parentClockDir can never be 0, so all zeroes means uninitialized. */
    constexpr bool initialized() const noexcept { return bits != 0; }

    /** Internal helper mirroring `internal val isNoPathingNode: Boolean`. */
    bool isNoPathingNode() const;

    std::string toString() const;
    std::string toString(const TileMap& tileMap) const;

    constexpr bool operator==(RouteNode other) const noexcept { return bits == other.bits; }
    constexpr bool operator!=(RouteNode other) const noexcept { return bits != other.bits; }

    constexpr std::int32_t hashCode() const noexcept {
        const auto u = static_cast<std::uint64_t>(bits);
        return static_cast<std::int32_t>(u ^ (u >> 32U));
    }

    // Companion factory methods
    static RouteNode noPathingNode(const tile::Tile& tile, std::int32_t turn);
    static RouteNode rootNode(const tile::Tile& tile, FixedPointMovement moveThisTurn);

    // RuntimeHooks lifecycle
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    std::int64_t relationshipLevelBits() const;

    static std::int64_t toParentClockDirBits(const tile::Tile& tile,
                                             const tile::Tile& parentTile,
                                             const RuntimeHooks& hooks);
    static constexpr std::int64_t toMoveThisTurnBits(FixedPointMovement moveThisTurn) noexcept {
        return static_cast<std::int64_t>(
            static_cast<std::uint64_t>(static_cast<std::int64_t>(moveThisTurn.bits))
            << MOVE_THIS_TURN_OFFSET);
    }
    static constexpr std::int64_t toMoveSinceStoppableBits(
        FixedPointMovement moveSinceStoppable) noexcept {
        return static_cast<std::int64_t>(
            static_cast<std::uint64_t>(static_cast<std::int64_t>(moveSinceStoppable.bits))
            << MOVE_SINCE_STOPPABLE_OFFSET);
    }
    static std::int64_t toTileIdxBits(const tile::Tile& tile, const RuntimeHooks& hooks);
    static constexpr std::int64_t toTurnsBits(std::int32_t turns) noexcept {
        return static_cast<std::int64_t>(
            static_cast<std::uint64_t>(static_cast<std::int64_t>(turns)) << TURNS_OFFSET);
    }
    static constexpr std::int64_t toDamagingTilesBits(std::int32_t damagingTiles) noexcept {
        return static_cast<std::int64_t>(
            static_cast<std::uint64_t>(static_cast<std::int64_t>(damagingTiles))
            << DAMAGE_TILES_OFFSET);
    }
    static constexpr std::int64_t toDamagingBits(bool damaging) noexcept {
        return static_cast<std::int64_t>(
            static_cast<std::uint64_t>(damaging ? 1 : 0) << DAMAGING_OFFSET);
    }
    static std::int64_t toRelationshipLevelBits(
        civilization::diplomacy::RelationshipLevel relationshipLevel);
};

std::ostream& operator<<(std::ostream& os, RouteNode node);

} // namespace unciv::logic::map::pathingmap

namespace std {
template <>
struct hash<unciv::logic::map::pathingmap::RouteNode> {
    std::size_t operator()(unciv::logic::map::pathingmap::RouteNode node) const noexcept {
        return std::hash<std::int64_t>{}(node.bits);
    }
};
} // namespace std
