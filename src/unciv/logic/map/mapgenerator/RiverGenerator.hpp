#pragma once

#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerationRandomness.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace unciv::logic::map::mapgenerator {

/**
 * Handles river generation for `MapGenerator`, `UniqueType::OneTimeChangeTerrain`,
 * map editor, and developer console.
 *
 * Map generation traces vertices of map hexes via [RiverCoordinate] ([spawnRivers]).
 * In-game river extensions operate on edges ([continueRiverOn]).
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.RiverGenerator` 1:1.
 */
class RiverGenerator {
public:
    /**
     * Describes a vertex on our hexagonal grid via a neighboring hex and clock direction,
     * normalized so always the north-most hex and one of 5 / 7 o'clock are used.
     *
     * Mirrors `RiverGenerator.RiverCoordinate` 1:1.
     */
    class RiverCoordinate {
    public:
        enum class BottomRightOrLeft {
            /** 7 o'clock of the tile. */
            BottomLeft,
            /** 5 o'clock of the tile. */
            BottomRight
        };

        static constexpr std::array<BottomRightOrLeft, 2> kBottomRightOrLeftEntries = {
            BottomRightOrLeft::BottomLeft,
            BottomRightOrLeft::BottomRight
        };

        RiverCoordinate(TileMap& tileMap,
                        HexCoord position,
                        BottomRightOrLeft bottomRightOrLeft);

        RiverCoordinate(const RiverCoordinate&) = default;
        RiverCoordinate& operator=(const RiverCoordinate&) = default;
        RiverCoordinate(RiverCoordinate&&) noexcept = default;
        RiverCoordinate& operator=(RiverCoordinate&&) noexcept = default;
        ~RiverCoordinate() = default;

        const HexCoord& position() const noexcept { return position_; }
        BottomRightOrLeft bottomRightOrLeft() const noexcept { return bottomRightOrLeft_; }

        /**
         * Lists the up to three neighboring vertices whose anchor hex lies on the map.
         */
        std::vector<RiverCoordinate> getAdjacentPositions() const;

        /** Lists the up to three neighboring hexes around this vertex that are on the map. */
        std::vector<tile::Tile*> getAdjacentTiles() const;

        /** Paints the river edge between `*this` and [newCoordinate], recording affected tiles if requested. */
        void paintTo(const RiverCoordinate& newCoordinate,
                     std::unordered_set<tile::Tile*>* resultingTiles = nullptr) const;

        /** Counts edges with a river incident to this vertex. */
        int numberOfConnectedRivers() const;

    private:
        void paintBottom(std::unordered_set<tile::Tile*>* resultingTiles) const;
        void paintBottomLeft(std::unordered_set<tile::Tile*>* resultingTiles) const;
        void paintBottomRight(std::unordered_set<tile::Tile*>* resultingTiles) const;

        TileMap* tileMap_ = nullptr;
        HexCoord position_;
        BottomRightOrLeft bottomRightOrLeft_ = BottomRightOrLeft::BottomLeft;
        int x_ = 0;
        int y_ = 0;
        tile::Tile* myTile_ = nullptr;
        tile::Tile* myTopLeft_ = nullptr;
        tile::Tile* myBottomLeft_ = nullptr;
        tile::Tile* myTopRight_ = nullptr;
        tile::Tile* myBottomRight_ = nullptr;
        tile::Tile* myBottomCenter_ = nullptr;
    };

    /**
     * Cardinal/diagonal river edge directions mapped to hex clock positions.
     *
     * Mirrors `RiverGenerator.RiverDirections` 1:1.
     */
    enum class RiverDirections {
        North,
        NorthEast,
        SouthEast,
        South,
        SouthWest,
        NorthWest
    };

    static constexpr std::size_t RIVER_DIRECTIONS_COUNT = 6;

    static const std::array<RiverDirections, RIVER_DIRECTIONS_COUNT>& riverDirectionEntries();
    static int riverDirectionClockPosition(RiverDirections direction) noexcept;
    static const std::string& riverDirectionName(RiverDirections direction);
    static std::vector<std::string> riverDirectionNames();
    static RiverDirections riverDirectionValueOf(std::string_view name);
    static std::optional<RiverDirections> riverDirectionSafeValueOf(std::string_view name);
    static tile::Tile* getNeighborTile(RiverDirections direction, tile::Tile& selectedTile);
    static const tile::Tile* getNeighborTile(RiverDirections direction,
                                             const tile::Tile& selectedTile);

    RiverGenerator(TileMap& tileMap,
                   MapGenerationRandomness& randomness,
                   const models::ruleset::Ruleset& ruleset);

    /**
     * Spawns rivers across `tileMap`.
     * If [resultingTiles] is non-null, all affected tiles are added to it (for map editor).
     */
    void spawnRivers(std::unordered_set<tile::Tile*>* resultingTiles = nullptr);

    /**
     * Returns a randomly selected closest water tile within `1..maxRiverLength`,
     * or `nullptr` if none exists.
     */
    tile::Tile* getClosestWaterTile(const tile::Tile& tile);

    /**
     * Spawns a river from [initialPosition] toward [endPosition].
     * If [resultingTiles] is non-null, all affected tiles are added to it (for map editor).
     */
    void spawnRiver(tile::Tile& initialPosition,
                    tile::Tile& endPosition,
                    std::unordered_set<tile::Tile*>* resultingTiles = nullptr);

    /**
     * Places a single new river edge on [tile] for `UniqueType::OneTimeChangeTerrain`
     * ("River") and dev console commands, prioritizing edges leading to sea or continuing
     * open river ends without forming Y-junctions.
     *
     * @return `true` if a new river edge was placed on [tile].
     */
    static bool continueRiverOn(tile::Tile& tile);

    /**
     * Registers `MapGenerationRandomness::RuntimeHooks` and
     * `UniqueTriggerActivation::RuntimeHooks::continueRiverOnTile` if unset.
     */
    static void registerRuntimeHooks();

private:
    bool isFarEnoughFromWater(const tile::Tile& tile) const;
    void spawnRiver(tile::Tile& initialPosition,
                    std::unordered_set<tile::Tile*>* resultingTiles);

    TileMap& tileMap_;
    MapGenerationRandomness& randomness_;
    float riverCountMultiplier_ = 0.01f;
    int minRiverLength_ = 5;
    int maxRiverLength_ = 666;
};

std::ostream& operator<<(std::ostream& os, RiverGenerator::RiverDirections direction);

} // namespace unciv::logic::map::mapgenerator
