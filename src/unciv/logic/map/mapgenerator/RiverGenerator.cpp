#include "unciv/logic/map/mapgenerator/RiverGenerator.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::logic::map::mapgenerator {

namespace {

int kotlinRoundToInt(float value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value.");
    }
    constexpr float kMaxInt = static_cast<float>(std::numeric_limits<int>::max());
    constexpr float kMinInt = static_cast<float>(std::numeric_limits<int>::min());
    if (value >= kMaxInt) {
        return std::numeric_limits<int>::max();
    }
    if (value <= kMinInt) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(value + 0.5f));
}

std::size_t riverDirectionIndex(RiverGenerator::RiverDirections direction) {
    const int raw = static_cast<int>(direction);
    if (raw < 0 || raw >= static_cast<int>(RiverGenerator::RIVER_DIRECTIONS_COUNT)) {
        throw std::invalid_argument("Invalid RiverDirections enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, RiverGenerator::RIVER_DIRECTIONS_COUNT>& riverDirectionNamesTable() {
    static const std::array<std::string, RiverGenerator::RIVER_DIRECTIONS_COUNT> kNames = {
        "North",
        "NorthEast",
        "SouthEast",
        "South",
        "SouthWest",
        "NorthWest"
    };
    return kNames;
}

const std::array<int, RiverGenerator::RIVER_DIRECTIONS_COUNT> kRiverDirectionClockPositions = {
    12, 2, 4, 6, 8, 10
};

/**
 * Helper to prioritize a tile edge for `RiverGenerator::continueRiverOn`,
 * considering the shared edge with `otherTile`, the two shared neighbors,
 * and the four edges incident to that shared edge.
 */
struct NeighborData {
    tile::Tile* otherTile = nullptr;
    int clockPosition = -1;
    bool isConnectedByRiver = false;
    bool edgeLeadsToSea = false;
    int connectedRiverCount = 0;
    int verticesFormYCount = 0;

    NeighborData(TileMap& tileMap, tile::Tile& tile, tile::Tile& other)
        : otherTile(&other),
          clockPosition(tileMap.getNeighborTileClockPosition(tile, other)),
          isConnectedByRiver(tile.isConnectedByRiver(other)) {
        // Similar: private fun Tile.getLeftSharedNeighbor in TileLayerBorders
        const tile::Tile* leftSharedNeighbor =
            tileMap.getClockPositionNeighborTile(tile, (clockPosition - 2) % 12);
        const tile::Tile* rightSharedNeighbor =
            tileMap.getClockPositionNeighborTile(tile, (clockPosition + 2) % 12);

        edgeLeadsToSea = (leftSharedNeighbor != nullptr && leftSharedNeighbor->isWater) ||
                         (rightSharedNeighbor != nullptr && rightSharedNeighbor->isWater);

        const bool leftToTile =
            leftSharedNeighbor != nullptr && leftSharedNeighbor->isConnectedByRiver(tile);
        const bool leftToOther =
            leftSharedNeighbor != nullptr && leftSharedNeighbor->isConnectedByRiver(other);
        const bool rightToTile =
            rightSharedNeighbor != nullptr && rightSharedNeighbor->isConnectedByRiver(tile);
        const bool rightToOther =
            rightSharedNeighbor != nullptr && rightSharedNeighbor->isConnectedByRiver(other);

        connectedRiverCount = (leftToTile ? 1 : 0) +
                              (leftToOther ? 1 : 0) +
                              (rightToTile ? 1 : 0) +
                              (rightToOther ? 1 : 0);

        verticesFormYCount = ((leftToTile && leftToOther) ? 1 : 0) +
                             ((rightToTile && rightToOther) ? 1 : 0);
    }

    int getPriority(int edgeToSeaPriority) const noexcept {
        // Choose a priority - only order matters, not magnitude
        if (isConnectedByRiver) {
            return -9; // ensures this is not chosen
        }
        if (edgeLeadsToSea) {
            return edgeToSeaPriority + connectedRiverCount - 3 * verticesFormYCount;
        }
        // Remaining 6 cases:
        //  * Connect two bends = -2
        //  * Connect a bend to nothing = -1
        //  * Connect nothing = 0
        //  * Connect a bend with an open end = 1
        //  * Connect to one open end = 2
        //  * Connect two open ends = 3 (4 to simplify)
        if (verticesFormYCount == 2) {
            return -2;
        }
        if (verticesFormYCount == 1) {
            return connectedRiverCount * 2 - 5;
        }
        return connectedRiverCount * 2;
    }
};

} // namespace

// --- RiverGenerator::RiverCoordinate ---

RiverGenerator::RiverCoordinate::RiverCoordinate(TileMap& tileMap,
                                                 HexCoord position,
                                                 BottomRightOrLeft bottomRightOrLeft)
    : tileMap_(&tileMap),
      position_(position),
      bottomRightOrLeft_(bottomRightOrLeft),
      x_(position.x),
      y_(position.y),
      myTile_(&tileMap[position]),
      myTopLeft_(tileMap.getIfTileExistsOrNull(x_ + 1, y_)),
      myBottomLeft_(tileMap.getIfTileExistsOrNull(x_, y_ - 1)),
      myTopRight_(tileMap.getIfTileExistsOrNull(x_, y_ + 1)),
      myBottomRight_(tileMap.getIfTileExistsOrNull(x_ - 1, y_)),
      myBottomCenter_(tileMap.getIfTileExistsOrNull(x_ - 1, y_ - 1)) {}

std::vector<RiverGenerator::RiverCoordinate>
RiverGenerator::RiverCoordinate::getAdjacentPositions() const {
    std::vector<RiverCoordinate> result;
    result.reserve(3);
    if (tileMap_ == nullptr) {
        return result;
    }
    // Adjacents are always the opposite in terms of right-left: rights are adjacent only to lefts and vice versa.
    if (bottomRightOrLeft_ == BottomRightOrLeft::BottomLeft) {
        result.emplace_back(*tileMap_, position_, BottomRightOrLeft::BottomRight); // same tile, other side
        if (myTopLeft_ != nullptr) {
            result.emplace_back(*tileMap_, myTopLeft_->position, BottomRightOrLeft::BottomRight); // tile to our top-left, its bottom right corner
        }
        if (myBottomLeft_ != nullptr) {
            result.emplace_back(*tileMap_, myBottomLeft_->position, BottomRightOrLeft::BottomRight); // tile to our bottom-left, its bottom right corner
        }
    } else {
        result.emplace_back(*tileMap_, position_, BottomRightOrLeft::BottomLeft); // same tile, other side
        if (myTopRight_ != nullptr) {
            result.emplace_back(*tileMap_, myTopRight_->position, BottomRightOrLeft::BottomLeft); // tile to our top-right, its bottom left corner
        }
        if (myBottomRight_ != nullptr) {
            result.emplace_back(*tileMap_, myBottomRight_->position, BottomRightOrLeft::BottomLeft); // tile to our bottom-right, its bottom left corner
        }
    }
    return result;
}

std::vector<tile::Tile*> RiverGenerator::RiverCoordinate::getAdjacentTiles() const {
    std::vector<tile::Tile*> result;
    result.reserve(3);
    if (myTile_ != nullptr) {
        result.push_back(myTile_);
    }
    if (myBottomCenter_ != nullptr) {
        result.push_back(myBottomCenter_); // tile directly below us
    }
    if (bottomRightOrLeft_ == BottomRightOrLeft::BottomLeft) {
        if (myBottomLeft_ != nullptr) {
            result.push_back(myBottomLeft_); // tile to our bottom-left
        }
    } else {
        if (myBottomRight_ != nullptr) {
            result.push_back(myBottomRight_); // tile to our bottom-right
        }
    }
    return result;
}

void RiverGenerator::RiverCoordinate::paintTo(
    const RiverCoordinate& newCoordinate,
    std::unordered_set<tile::Tile*>* resultingTiles) const {
    if (newCoordinate.position_ == position_) { // same tile, switched right-to-left
        paintBottom(resultingTiles);
    } else if (bottomRightOrLeft_ == BottomRightOrLeft::BottomRight) {
        if (gdx::contains(newCoordinate.getAdjacentTiles(), myTile_)) { // moved from our 5 o'clock to our 3 o'clock
            paintBottomRight(resultingTiles);
        } else { // moved from our 5 o'clock down in the 5 o'clock direction - 8 o'clock river of the tile to our 4 o'clock
            newCoordinate.paintBottomLeft(resultingTiles);
        }
    } else { // bottomRightOrLeft_ == BottomRightOrLeft::BottomLeft
        if (gdx::contains(newCoordinate.getAdjacentTiles(), myTile_)) { // moved from our 7 o'clock to our 9 o'clock
            paintBottomLeft(resultingTiles);
        } else { // moved from our 7 o'clock down in the 7 o'clock direction
            newCoordinate.paintBottomRight(resultingTiles);
        }
    }
}

void RiverGenerator::RiverCoordinate::paintBottom(
    std::unordered_set<tile::Tile*>* resultingTiles) const {
    if (myTile_ == nullptr) {
        return;
    }
    myTile_->hasBottomRiver = true;
    if (resultingTiles == nullptr) {
        return;
    }
    resultingTiles->insert(myTile_);
    if (myBottomCenter_ != nullptr) {
        resultingTiles->insert(myBottomCenter_);
    }
}

void RiverGenerator::RiverCoordinate::paintBottomLeft(
    std::unordered_set<tile::Tile*>* resultingTiles) const {
    if (myTile_ == nullptr) {
        return;
    }
    myTile_->hasBottomLeftRiver = true;
    if (resultingTiles == nullptr) {
        return;
    }
    resultingTiles->insert(myTile_);
    if (myBottomLeft_ != nullptr) {
        resultingTiles->insert(myBottomLeft_);
    }
}

void RiverGenerator::RiverCoordinate::paintBottomRight(
    std::unordered_set<tile::Tile*>* resultingTiles) const {
    if (myTile_ == nullptr) {
        return;
    }
    myTile_->hasBottomRightRiver = true;
    if (resultingTiles == nullptr) {
        return;
    }
    resultingTiles->insert(myTile_);
    if (myBottomRight_ != nullptr) {
        resultingTiles->insert(myBottomRight_);
    }
}

int RiverGenerator::RiverCoordinate::numberOfConnectedRivers() const {
    if (myTile_ == nullptr) {
        return 0;
    }
    int count = myTile_->hasBottomRiver ? 1 : 0;
    if (bottomRightOrLeft_ == BottomRightOrLeft::BottomLeft) {
        if (myTile_->hasBottomLeftRiver) {
            ++count;
        }
        if (myBottomLeft_ != nullptr && myBottomLeft_->hasBottomRightRiver) {
            ++count;
        }
    } else {
        if (myTile_->hasBottomRightRiver) {
            ++count;
        }
        if (myBottomRight_ != nullptr && myBottomRight_->hasBottomLeftRiver) {
            ++count;
        }
    }
    return count;
}

// --- RiverGenerator::RiverDirections utilities ---

const std::array<RiverGenerator::RiverDirections, RiverGenerator::RIVER_DIRECTIONS_COUNT>&
RiverGenerator::riverDirectionEntries() {
    static const std::array<RiverDirections, RIVER_DIRECTIONS_COUNT> kEntries = {
        RiverDirections::North,
        RiverDirections::NorthEast,
        RiverDirections::SouthEast,
        RiverDirections::South,
        RiverDirections::SouthWest,
        RiverDirections::NorthWest
    };
    return kEntries;
}

int RiverGenerator::riverDirectionClockPosition(RiverDirections direction) noexcept {
    const int raw = static_cast<int>(direction);
    if (raw < 0 || raw >= static_cast<int>(RIVER_DIRECTIONS_COUNT)) {
        return 0;
    }
    return kRiverDirectionClockPositions[static_cast<std::size_t>(raw)];
}

const std::string& RiverGenerator::riverDirectionName(RiverDirections direction) {
    return riverDirectionNamesTable()[riverDirectionIndex(direction)];
}

std::vector<std::string> RiverGenerator::riverDirectionNames() {
    const auto& table = riverDirectionNamesTable();
    return std::vector<std::string>(table.begin(), table.end());
}

RiverGenerator::RiverDirections RiverGenerator::riverDirectionValueOf(std::string_view name) {
    const auto parsed = riverDirectionSafeValueOf(name);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::map::mapgenerator::RiverGenerator::RiverDirections." +
            std::string(name));
    }
    return *parsed;
}

std::optional<RiverGenerator::RiverDirections> RiverGenerator::riverDirectionSafeValueOf(
    std::string_view name) {
    static const std::unordered_map<std::string, RiverDirections> kLookup = {
        {"North", RiverDirections::North},
        {"NorthEast", RiverDirections::NorthEast},
        {"SouthEast", RiverDirections::SouthEast},
        {"South", RiverDirections::South},
        {"SouthWest", RiverDirections::SouthWest},
        {"NorthWest", RiverDirections::NorthWest}
    };
    const auto it = kLookup.find(std::string(name));
    if (it == kLookup.end()) {
        return std::nullopt;
    }
    return it->second;
}

tile::Tile* RiverGenerator::getNeighborTile(RiverDirections direction, tile::Tile& selectedTile) {
    if (selectedTile.tileMap == nullptr) {
        return nullptr;
    }
    return selectedTile.tileMap->getClockPositionNeighborTile(
        selectedTile, riverDirectionClockPosition(direction));
}

const tile::Tile* RiverGenerator::getNeighborTile(RiverDirections direction,
                                                  const tile::Tile& selectedTile) {
    if (selectedTile.tileMap == nullptr) {
        return nullptr;
    }
    return selectedTile.tileMap->getClockPositionNeighborTile(
        selectedTile, riverDirectionClockPosition(direction));
}

std::ostream& operator<<(std::ostream& os, RiverGenerator::RiverDirections direction) {
    return os << RiverGenerator::riverDirectionName(direction);
}

// --- RiverGenerator ---

RiverGenerator::RiverGenerator(TileMap& tileMap,
                               MapGenerationRandomness& randomness,
                               const models::ruleset::Ruleset& ruleset)
    : tileMap_(tileMap),
      randomness_(randomness),
      riverCountMultiplier_(ruleset.modOptions.constants.riverCountMultiplier),
      minRiverLength_(ruleset.modOptions.constants.minRiverLength),
      maxRiverLength_(ruleset.modOptions.constants.maxRiverLength) {
    registerRuntimeHooks();
}

void RiverGenerator::registerRuntimeHooks() {
    {
        auto hooks = MapGenerationRandomness::getRuntimeHooks();
        bool changed = false;
        if (!hooks.getTileNoiseContext) {
            hooks.getTileNoiseContext = [](const tile::Tile& tile) {
                MapGenerationRandomness::TileNoiseContext ctx;
                ctx.worldCoords = HexMath::hex2WorldCoords(tile.position);
                if (tile.tileMap != nullptr) {
                    const MapParameters& params = tile.tileMap->mapParameters;
                    ctx.worldWrap = params.worldWrap;
                    ctx.isRectangular = (params.shape == MapShape::rectangular);
                    ctx.mapWidth = params.mapSize.width;
                    ctx.mapRadius = params.mapSize.radius;
                }
                return ctx;
            };
            changed = true;
        }
        if (!hooks.getTileBaseTerrain) {
            hooks.getTileBaseTerrain = [](const tile::Tile& tile) {
                return tile.baseTerrain;
            };
            changed = true;
        }
        if (!hooks.getTilesInDistance) {
            hooks.getTilesInDistance = [](const tile::Tile& tile, int distance) {
                return tile.getTilesInDistance(distance);
            };
            changed = true;
        }
        if (changed) {
            MapGenerationRandomness::setRuntimeHooks(std::move(hooks));
        }
    }

    {
        auto triggerHooks = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
        if (!triggerHooks.continueRiverOnTile) {
            triggerHooks.continueRiverOnTile = [](tile::Tile* tile) -> bool {
                return tile != nullptr && RiverGenerator::continueRiverOn(*tile);
            };
            models::ruleset::unique::UniqueTriggerActivation::setRuntimeHooks(
                std::move(triggerHooks));
        }
    }
}

void RiverGenerator::spawnRivers(std::unordered_set<tile::Tile*>* resultingTiles) {
    if (maxRiverLength_ <= 0) {
        return;
    }
    const auto& tiles = tileMap_.values();
    const bool hasWater = std::any_of(
        tiles.begin(), tiles.end(),
        [](const std::shared_ptr<tile::Tile>& tilePtr) { return tilePtr->isWater; });
    if (!hasWater) {
        return;
    }

    int landCount = 0;
    for (const auto& tilePtr : tiles) {
        if (tilePtr->isLand) {
            ++landCount;
        }
    }
    const int numberOfRivers =
        kotlinRoundToInt(static_cast<float>(landCount) * riverCountMultiplier_);

    std::vector<tile::Tile*> optionalTiles;
    for (const auto& tilePtr : tiles) {
        tile::Tile& tile = *tilePtr;
        if (tile.getBaseTerrain().isMountain() && isFarEnoughFromWater(tile)) {
            optionalTiles.push_back(&tile);
        }
    }
    if (static_cast<int>(optionalTiles.size()) < numberOfRivers) {
        for (const auto& tilePtr : tiles) {
            tile::Tile& tile = *tilePtr;
            if (tile.isHill() && isFarEnoughFromWater(tile)) {
                optionalTiles.push_back(&tile);
            }
        }
    }
    if (static_cast<int>(optionalTiles.size()) < numberOfRivers) {
        optionalTiles.clear();
        for (const auto& tilePtr : tiles) {
            tile::Tile& tile = *tilePtr;
            if (tile.isLand && isFarEnoughFromWater(tile)) {
                optionalTiles.push_back(&tile);
            }
        }
    }

    const int mapRadius = tileMap_.mapParameters.mapSize.radius;
    const std::vector<tile::Tile*> riverStarts =
        randomness_.chooseSpreadOutLocations(numberOfRivers, optionalTiles, mapRadius);
    for (tile::Tile* tile : riverStarts) {
        if (tile != nullptr) {
            spawnRiver(*tile, resultingTiles);
        }
    }
}

bool RiverGenerator::isFarEnoughFromWater(const tile::Tile& tile) const {
    for (int distance = 1; distance < minRiverLength_; ++distance) {
        const std::vector<tile::Tile*> ring = tile.getTilesAtDistance(distance);
        for (const tile::Tile* other : ring) {
            if (other != nullptr && other->isWater) {
                return false;
            }
        }
    }
    return true;
}

tile::Tile* RiverGenerator::getClosestWaterTile(const tile::Tile& tile) {
    for (int distance = 1; distance <= maxRiverLength_; ++distance) {
        const std::vector<tile::Tile*> ring = tile.getTilesAtDistance(distance);
        std::vector<tile::Tile*> waterTiles;
        for (tile::Tile* other : ring) {
            if (other != nullptr && other->isWater) {
                waterTiles.push_back(other);
            }
        }
        if (!waterTiles.empty()) {
            return randomness_.RNG.random(waterTiles);
        }
    }
    return nullptr;
}

void RiverGenerator::spawnRiver(tile::Tile& initialPosition,
                                std::unordered_set<tile::Tile*>* resultingTiles) {
    tile::Tile* endPosition = getClosestWaterTile(initialPosition);
    if (endPosition == nullptr) {
        throw std::runtime_error("No water found for river destination");
    }
    spawnRiver(initialPosition, *endPosition, resultingTiles);
}

void RiverGenerator::spawnRiver(tile::Tile& initialPosition,
                                tile::Tile& endPosition,
                                std::unordered_set<tile::Tile*>* resultingTiles) {
    // Recommendation: Draw a bunch of hexagons on paper before trying to understand this!
    const auto initialSide = RiverCoordinate::kBottomRightOrLeftEntries[static_cast<std::size_t>(
        randomness_.RNG.nextInt(static_cast<std::int32_t>(
            RiverCoordinate::kBottomRightOrLeftEntries.size())))];
    RiverCoordinate riverCoordinate(tileMap_, initialPosition.position, initialSide);

    for (int step = 0; step < maxRiverLength_; ++step) { // Arbitrary max on river length, otherwise this can loop
        const std::vector<tile::Tile*> adjacentTiles = riverCoordinate.getAdjacentTiles();
        const bool touchesWater = std::any_of(
            adjacentTiles.begin(), adjacentTiles.end(),
            [](const tile::Tile* t) { return t != nullptr && t->isWater; });
        if (touchesWater) {
            return;
        }

        const std::vector<RiverCoordinate> possibleCoordinates =
            riverCoordinate.getAdjacentPositions();
        if (possibleCoordinates.empty()) {
            return; // end of the line
        }

        int minDistance = std::numeric_limits<int>::max();
        std::vector<RiverCoordinate> bestCoordinates;
        bestCoordinates.reserve(possibleCoordinates.size());

        for (const RiverCoordinate& candidate : possibleCoordinates) {
            const std::vector<tile::Tile*> candidateTiles = candidate.getAdjacentTiles();
            int candidateMinDist = std::numeric_limits<int>::max();
            for (const tile::Tile* t : candidateTiles) {
                if (t != nullptr) {
                    candidateMinDist = std::min(candidateMinDist, t->aerialDistanceTo(endPosition));
                }
            }
            if (candidateMinDist < minDistance) {
                minDistance = candidateMinDist;
                bestCoordinates.clear();
                bestCoordinates.push_back(candidate);
            } else if (candidateMinDist == minDistance) {
                bestCoordinates.push_back(candidate);
            }
        }

        const RiverCoordinate newCoordinate = randomness_.RNG.random(bestCoordinates);

        // Set one new river edge in place
        riverCoordinate.paintTo(newCoordinate, resultingTiles);
        // Move on
        riverCoordinate = newCoordinate;
    }
    unciv::utils::debug("River reached max length!");
}

bool RiverGenerator::continueRiverOn(tile::Tile& tile) {
    if (!tile.isLand || tile.tileMap == nullptr) {
        return false;
    }
    TileMap& tileMap = *tile.tileMap;

    // Collect data (includes tiles we already have a river edge with - need the stats)
    std::vector<NeighborData> viableNeighbors;
    for (tile::Tile* neighbor : tile.neighbors()) {
        if (neighbor != nullptr && neighbor->isLand) {
            viableNeighbors.emplace_back(tileMap, tile, *neighbor);
        }
    }

    const bool allConnected = std::all_of(
        viableNeighbors.begin(), viableNeighbors.end(),
        [](const NeighborData& data) { return data.isConnectedByRiver; });
    if (allConnected) {
        return false; // cannot place another river
    }

    // Greatly encourage connecting to sea unless the tile already has a river to sea,
    // in which case slightly discourage another one
    const bool hasRiverToSea = std::any_of(
        viableNeighbors.begin(), viableNeighbors.end(),
        [](const NeighborData& data) { return data.isConnectedByRiver && data.edgeLeadsToSea; });
    const int edgeToSeaPriority = hasRiverToSea ? -1 : 9;

    models::ruleset::unique::GameContext::Params ctxParams{};
    ctxParams.tile = &tile;
    gdx::Random rng = models::ruleset::unique::GameContext(ctxParams)
        .stateBasedRandom("RiverGenerator.continueRiverOn");

    int bestPriority = std::numeric_limits<int>::min();
    std::vector<const NeighborData*> bestChoices;
    bestChoices.reserve(viableNeighbors.size());
    for (const NeighborData& data : viableNeighbors) {
        const int priority = data.getPriority(edgeToSeaPriority);
        if (priority > bestPriority) {
            bestPriority = priority;
            bestChoices.clear();
            bestChoices.push_back(&data);
        } else if (priority == bestPriority) {
            bestChoices.push_back(&data);
        }
    }

    const NeighborData* choice = rng.random(bestChoices);
    return tile.setConnectedByRiver(*choice->otherTile, true, true);
}

} // namespace unciv::logic::map::mapgenerator
