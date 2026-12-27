#include "unciv/logic/map/mapgenerator/mapregions/RegionStartFinder.hpp"

#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace unciv::logic::map::mapgenerator::mapregions {

namespace {

constexpr std::string_view kConstFreshWater = "Fresh water";

// Mirrors Kotlin Float.roundToInt() (throws on NaN, saturates at INT_MIN/INT_MAX, rounds half up).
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

MapGenTileData& requireTileData(TileDataMap& tileData, const tile::Tile& tile) {
    MapGenTileData* data = tileData[tile];
    if (data == nullptr) {
        throw std::runtime_error("Missing MapGenTileData for tile in RegionStartFinder");
    }
    return *data;
}

tile::Tile* maxByStartScore(const gdx::OrderedSet<tile::Tile*>& tiles,
                            TileDataMap& tileData,
                            bool requireGoodStart) {
    tile::Tile* best = nullptr;
    int bestScore = 0;
    for (tile::Tile* tile : tiles) {
        if (tile == nullptr) {
            continue;
        }
        const MapGenTileData& data = requireTileData(tileData, *tile);
        if (requireGoodStart && !data.isGoodStart) {
            continue;
        }
        if (best == nullptr || data.startScore > bestScore) {
            best = tile;
            bestScore = data.startScore;
        }
    }
    return best;
}

} // namespace

void RegionStartFinder::findStart(Region& region, TileDataMap& tileData) {
    gdx::OrderedSet<tile::Tile*> fallbackTiles;
    // Priority: 1. Adjacent to river, 2. Adjacent to coast or fresh water, 3. Other.

    // First check center rect, then middle. Only check the outer area if no good sites found
    gdx::OrderedSet<tile::Tile*> centerTiles;
    for (tile::Tile* tile : region.tileMap.getTilesInRectangle(getCentralRectangle(region.rect, 0.33f))) {
        if (tile != nullptr) {
            centerTiles.add(tile);
        }
    }
    if (findGoodPosition(centerTiles, region, tileData, fallbackTiles)) {
        return;
    }

    gdx::OrderedSet<tile::Tile*> middleDonut;
    for (tile::Tile* tile : region.tileMap.getTilesInRectangle(getCentralRectangle(region.rect, 0.67f))) {
        if (tile != nullptr && !centerTiles.contains(tile)) {
            middleDonut.add(tile);
        }
    }
    if (findGoodPosition(middleDonut, region, tileData, fallbackTiles)) {
        return;
    }

    // Now check the outer tiles. For these we don't care about rivers, coasts etc
    std::vector<tile::Tile*> outerDonut;
    for (tile::Tile* tile : region.tileMap.getTilesInRectangle(region.rect)) {
        if (tile != nullptr && !centerTiles.contains(tile) && !middleDonut.contains(tile)) {
            outerDonut.push_back(tile);
        }
    }
    if (findEdgePosition(outerDonut, region, tileData, fallbackTiles)) {
        return;
    }

    findFallbackPosition(fallbackTiles, tileData, region);
}

bool RegionStartFinder::findGoodPosition(const gdx::OrderedSet<tile::Tile*>& centerTiles,
                                         Region& region,
                                         TileDataMap& tileData,
                                         gdx::OrderedSet<tile::Tile*>& fallbackTiles) {
    gdx::OrderedSet<tile::Tile*> riverTiles;
    gdx::OrderedSet<tile::Tile*> wetTiles;
    gdx::OrderedSet<tile::Tile*> dryTiles;

    for (tile::Tile* tile : centerTiles) {
        if (tile == nullptr) {
            continue;
        }
        if (requireTileData(tileData, *tile).isTwoFromCoast()) {
            continue; // Don't even consider tiles two from coast
        }
        if (region.continentID != -1 && region.continentID != tile->getContinent()) {
            continue; // Wrong continent
        }
        if (tile->isLand && !tile->isImpassible()) {
            evaluateTileForStart(*tile, tileData);
            if (tile->isAdjacentToRiver()) {
                riverTiles.add(tile);
            } else if (tile->isAdjacentToCoast() || tile->isAdjacentTo(kConstFreshWater)) {
                wetTiles.add(tile);
            } else {
                dryTiles.add(tile);
            }
        }
    }

    // Did we find a good start position?
    const gdx::OrderedSet<tile::Tile*>* lists[3] = {&riverTiles, &wetTiles, &dryTiles};
    for (const gdx::OrderedSet<tile::Tile*>* list : lists) {
        tile::Tile* bestGood = maxByStartScore(*list, tileData, true);
        if (bestGood != nullptr) {
            setRegionStart(region, bestGood->position, tileData);
            return true;
        }
        if (!list->empty()) {
            // Save the best not-good-enough spots for later fallback
            tile::Tile* bestFallback = maxByStartScore(*list, tileData, false);
            if (bestFallback != nullptr) {
                fallbackTiles.add(bestFallback);
            }
        }
    }
    return false;
}

bool RegionStartFinder::findEdgePosition(const std::vector<tile::Tile*>& outerDonut,
                                         Region& region,
                                         TileDataMap& tileData,
                                         gdx::OrderedSet<tile::Tile*>& fallbackTiles) {
    gdx::OrderedSet<tile::Tile*> dryTiles;
    for (tile::Tile* tile : outerDonut) {
        if (tile == nullptr) {
            continue;
        }
        if (region.continentID != -1 && region.continentID != tile->getContinent()) {
            continue; // Wrong continent
        }
        if (tile->isLand && !tile->isImpassible()) {
            evaluateTileForStart(*tile, tileData);
            dryTiles.add(tile);
        }
    }

    // Were any of them good?
    tile::Tile* closestToCenter = nullptr;
    int closestDistance = 0;
    const gdx::Vector2 center = region.rect.getCenter();
    const tile::Tile* centerTile =
        region.tileMap.getIfTileExistsOrNull(kotlinRoundToInt(center.x), kotlinRoundToInt(center.y));
    if (centerTile == nullptr && !region.tileMap.values().empty()) {
        centerTile = region.tileMap.values().front().get();
    }

    for (tile::Tile* tile : dryTiles) {
        if (tile == nullptr || !requireTileData(tileData, *tile).isGoodStart) {
            continue;
        }
        if (centerTile == nullptr) {
            throw std::runtime_error("RegionStartFinder::findEdgePosition called on empty TileMap");
        }
        const int dist = centerTile->aerialDistanceTo(*tile);
        if (closestToCenter == nullptr || dist < closestDistance) {
            closestToCenter = tile;
            closestDistance = dist;
        }
    }

    if (closestToCenter != nullptr) {
        setRegionStart(region, closestToCenter->position, tileData);
        return true;
    }

    if (!dryTiles.empty()) {
        tile::Tile* bestFallback = maxByStartScore(dryTiles, tileData, false);
        if (bestFallback != nullptr) {
            fallbackTiles.add(bestFallback);
        }
    }
    return false;
}

void RegionStartFinder::findFallbackPosition(const gdx::OrderedSet<tile::Tile*>& fallbackTiles,
                                             TileDataMap& tileData,
                                             Region& region) {
    // Fallback time. Just pick the one with best score
    tile::Tile* fallbackPosition = maxByStartScore(fallbackTiles, tileData, false);
    if (fallbackPosition != nullptr) {
        setRegionStart(region, fallbackPosition->position, tileData);
        return;
    }

    // Something went extremely wrong and there is somehow no place to start. Spawn some land and start there
    const HexCoord panicPosition = toHexCoord(gdx::Vector2(region.rect.x, region.rect.y));
    if (region.tileMap.ruleset == nullptr) {
        throw std::logic_error("RegionStartFinder::findFallbackPosition requires TileMap ruleset");
    }
    std::optional<std::string> panicTerrain;
    for (const auto& [name, terrain] : region.tileMap.ruleset->terrains) {
        (void)name;
        if (terrain.type == models::ruleset::tile::TerrainType::Land) {
            panicTerrain = terrain.name;
            break;
        }
    }
    if (!panicTerrain.has_value()) {
        throw std::runtime_error("No Land terrain found in ruleset for panic start placement");
    }
    tile::Tile& panicTile = region.tileMap[panicPosition];
    panicTile.baseTerrain = *panicTerrain;
    panicTile.setTerrainFeatures({});
    setRegionStart(region, panicPosition, tileData);
}

gdx::Rectangle RegionStartFinder::getCentralRectangle(const gdx::Rectangle& originalRect,
                                                      float proportion) {
    gdx::Rectangle scaledRect = originalRect;

    scaledRect.width = originalRect.width * proportion;
    scaledRect.height = originalRect.height * proportion;
    scaledRect.x = originalRect.x + (originalRect.width - scaledRect.width) / 2.0f;
    scaledRect.y = originalRect.y + (originalRect.height - scaledRect.height) / 2.0f;

    // round values
    scaledRect.x = static_cast<float>(kotlinRoundToInt(scaledRect.x));
    scaledRect.y = static_cast<float>(kotlinRoundToInt(scaledRect.y));
    scaledRect.width = static_cast<float>(kotlinRoundToInt(scaledRect.width));
    scaledRect.height = static_cast<float>(kotlinRoundToInt(scaledRect.height));

    return scaledRect;
}

void RegionStartFinder::evaluateTileForStart(const tile::Tile& tile, TileDataMap& tileData) {
    MapGenTileData& localData = requireTileData(tileData, tile);

    int totalFood = 0;
    int totalProd = 0;
    int totalGood = 0;
    int totalJunk = 0;
    int totalRivers = 0;
    int totalScore = 0;

    if (tile.isAdjacentToCoast()) {
        totalScore += 40;
    }

    const auto& minFood = MapRegions::minimumFoodForRing();
    const auto& minProd = MapRegions::minimumProdForRing();
    const auto& minGood = MapRegions::minimumGoodForRing();
    const auto& firstFoodScores = MapRegions::firstRingFoodScores();
    const auto& firstProdScores = MapRegions::firstRingProdScores();
    const auto& secondFoodScores = MapRegions::secondRingFoodScores();
    const auto& secondProdScores = MapRegions::secondRingProdScores();

    // Go through all rings
    for (int ring = 1; ring <= 3; ++ring) {
        // Sum up the values for this ring
        tile.forEachTileAtDistance(ring, [&](tile::Tile& outerTile) {
            const MapGenTileData& outerTileData = requireTileData(tileData, outerTile);
            if (outerTileData.isJunk()) {
                ++totalJunk;
            } else {
                if (outerTileData.isFood()) {
                    ++totalFood;
                }
                if (outerTileData.isProd()) {
                    ++totalProd;
                }
                if (outerTileData.isGood()) {
                    ++totalGood;
                }
                if (outerTile.isAdjacentToRiver()) {
                    ++totalRivers;
                }
            }
        });

        // Check for minimum levels. We still keep on calculating final score in case of failure
        if (totalFood < minFood.at(ring) ||
            totalProd < minProd.at(ring) ||
            totalGood < minGood.at(ring)) {
            localData.isGoodStart = false;
        }

        // Ring-specific scoring
        if (ring == 1) {
            const int foodScore = firstFoodScores.at(static_cast<std::size_t>(totalFood));
            const int prodScore = firstProdScores.at(static_cast<std::size_t>(totalProd));
            totalScore += foodScore + prodScore + totalRivers + (totalGood * 2) - (totalJunk * 3);
        } else if (ring == 2) {
            const int foodScore = totalFood > 10
                                      ? secondFoodScores.back()
                                      : secondFoodScores.at(static_cast<std::size_t>(totalFood));
            // Can't use all that production without food
            const int effectiveTotalProd =
                (totalProd >= totalFood * 2) ? totalProd : (totalFood + 1) / 2;
            const int prodScore =
                effectiveTotalProd > 5
                    ? secondProdScores.back()
                    : secondProdScores.at(static_cast<std::size_t>(effectiveTotalProd));
            totalScore += foodScore + prodScore + totalRivers + (totalGood * 2) - (totalJunk * 3);
        } else {
            totalScore += totalFood + totalProd + totalGood + totalRivers - (totalJunk * 2);
        }
    }

    // Too much junk?
    if (totalJunk > MapRegions::maximumJunk) {
        localData.isGoodStart = false;
    }

    // Finally check if this is near another start
    if (localData.closeStartPenalty > 0) {
        localData.isGoodStart = false;
        totalScore -= (totalScore * localData.closeStartPenalty) / 100;
    }
    localData.startScore = totalScore;
}

void RegionStartFinder::setRegionStart(Region& region,
                                       const HexCoord& position,
                                       TileDataMap& tileData) {
    region.startPosition = position;

    for (const auto& [ring, penalty] : MapRegions::closeStartPenaltyForRing()) {
        region.tileMap[position].forEachTileAtDistance(ring, [&](tile::Tile& outerTile) {
            requireTileData(tileData, outerTile).addCloseStartPenalty(penalty);
        });
    }
}

} // namespace unciv::logic::map::mapgenerator::mapregions
