#include "unciv/logic/automation/unit/CityLocationTileRanker.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

namespace {

using unciv::logic::city::City;
using map::HexMath;
using map::mapunit::MapUnit;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::ModConstants;
using models::ruleset::tile::ResourceType;
using models::ruleset::tile::Terrain;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueType;
using models::stats::Stats;
using unciv::logic::civilization::Civilization;
using unciv::logic::civilization::diplomacy::DiplomacyFlags;
using unciv::logic::civilization::diplomacy::DiplomacyManager;

std::mutex& cityLocationHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityLocationTileRanker::RuntimeHooks& cityLocationHooksSlot() {
    static CityLocationTileRanker::RuntimeHooks hooks;
    return hooks;
}

CityLocationTileRanker::RuntimeHooks currentCityLocationHooks() {
    std::lock_guard<std::mutex> lock(cityLocationHooksMutex());
    return cityLocationHooksSlot();
}

UnitMovement& getUnitMovement(MapUnit& unit) {
    if (auto* impl = unit.movement.getImpl()) {
        return *impl;
    }
    auto created = std::make_shared<UnitMovement>(unit);
    UnitMovement* raw = created.get();
    unit.movement.setImpl(std::move(created));
    return *raw;
}

/**
 * Built-in fallback mirroring `Automation.rankStatsValue(stats, civInfo)` 1:1.
 */
float defaultRankStatsValue(const Stats& stats, const Civilization& civInfo) {
    float rank = 0.0f;
    rank += stats.food * 1.2f; // Food gets more value to keep city growing

    if (civInfo.gold < 0 && civInfo.stats.statsForNextTurn.gold <= 0.0f) {
        rank += stats.gold; // Build more gold infrastructure if in serious gold problems
    } else {
        rank += stats.gold / 3.0f;
    }
    rank += stats.happiness;
    rank += stats.production;
    rank += stats.science;
    rank += stats.culture;
    rank += stats.faith;
    return rank;
}

float invokeRankStatsValue(const Stats& stats, const Civilization& civ) {
    const auto hooks = currentCityLocationHooks();
    if (hooks.rankStatsValue) {
        return hooks.rankStatsValue(stats, civ);
    }
    return defaultRankStatsValue(stats, civ);
}

/**
 * Mirrors `TileView.isAdjacentToCoast()`: only considers explored neighbors.
 */
bool isAdjacentToExploredCoast(const Tile& tile, const Civilization& viewer) {
    if (!tile.isLand) {
        return false;
    }
    for (const Tile* neighbor : tile.neighbors()) {
        if (neighbor != nullptr && neighbor->isExplored(viewer) &&
            neighbor->getBaseTerrain().isCoast()) {
            return true;
        }
    }
    return false;
}

/**
 * Mirrors `TileView.getViewableResource(viewingCiv)`.
 */
const TileResource* getViewableResource(const Tile& tile, const Civilization& viewer) {
    const TileResource* resource = tile.getTileResource();
    if (resource == nullptr) {
        return nullptr;
    }
    return viewer.canSeeResource(resource) ? resource : nullptr;
}

/**
 * Mirrors `TileView.terrainHasUnique(uniqueType)`.
 */
bool tileTerrainHasUnique(const Tile& tile, UniqueType uniqueType) {
    for (const Terrain* terrain : tile.allTerrains) {
        if (terrain != nullptr && terrain->hasUnique(uniqueType)) {
            return true;
        }
    }
    return false;
}

} // namespace

void CityLocationTileRanker::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(cityLocationHooksMutex());
    cityLocationHooksSlot() = std::move(hooks);
}

CityLocationTileRanker::RuntimeHooks CityLocationTileRanker::getRuntimeHooks() {
    return currentCityLocationHooks();
}

void CityLocationTileRanker::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityLocationHooksMutex());
    cityLocationHooksSlot() = RuntimeHooks{};
}

CityLocationTileRanker::BestTilesToFoundCity CityLocationTileRanker::getBestTilesToFoundCity(
    MapUnit& unit,
    float minimumValue) {
    return getBestTilesToFoundCity(unit, std::nullopt, minimumValue);
}

CityLocationTileRanker::BestTilesToFoundCity CityLocationTileRanker::getBestTilesToFoundCity(
    MapUnit& unit,
    std::optional<int> distanceToSearch,
    float minimumValue) {
    const Civilization& civ = unit.getCiv();
    Tile& unitTile = unit.getTile();
    constexpr float distanceModifier = 3.0f; // Percentage penalty per aerial distance from unit (Settler)

    int range = 0;
    if (distanceToSearch.has_value()) {
        range = *distanceToSearch;
    } else {
        int distanceFromHome = 0;
        if (!civ.cities.empty()) {
            distanceFromHome = std::numeric_limits<int>::max();
            for (const auto& cityPtr : civ.cities) {
                if (cityPtr) {
                    const int dist = cityPtr->getCenterTile().aerialDistanceTo(unitTile);
                    if (dist < distanceFromHome) {
                        distanceFromHome = dist;
                    }
                }
            }
            if (distanceFromHome == std::numeric_limits<int>::max()) {
                distanceFromHome = 0;
            }
        }
        // Restrict vision when far from home to avoid death marches
        range = std::clamp(8 - distanceFromHome, 1, 5);
    }

    // Only cities whose center tile we have explored are known to us; each counted once
    std::vector<City*> nearbyCities;
    for (Tile* tile : unitTile.getTilesInDistance(7 + range)) {
        if (tile != nullptr && tile->isExplored(civ) && tile->isCityCenter()) {
            if (City* city = tile->getCity()) {
                nearbyCities.push_back(city);
            }
        }
    }

    // Tile-specific conditionals of the founding uniques are evaluated at unit level
    const bool canFoundCity =
        !unit.getMatchingUniques(UniqueType::FoundCity).empty() ||
        !unit.getMatchingUniques(UniqueType::FoundPuppetCity).empty();

    UnitMovement& movement = getUnitMovement(unit);

    std::vector<Tile*> possibleCityLocations;
    if (canFoundCity) {
        for (Tile* tile : unitTile.getTilesInDistance(range)) {
            if (tile == nullptr || !tile->isExplored(civ)) {
                continue;
            }
            if (canSettleTile(*tile, civ, nearbyCities) &&
                (&unitTile == tile || movement.canMoveTo(*tile))) {
                possibleCityLocations.push_back(tile);
            }
        }
    }

    BestTilesToFoundCity bestTilesToFoundCity;
    std::unordered_map<Tile*, float> baseTileMap;

    // Assume unexplored tiles are worth the average of the explored tiles around us
    std::unordered_set<const TileResource*> throwawayLuxuries;
    // onCoast does not change baseTileMap
    for (Tile* tile : unitTile.getTilesInDistance(range + 2)) {
        if (tile != nullptr && tile->isExplored(civ)) {
            rankTile(*tile, civ, false, throwawayLuxuries, baseTileMap);
        }
    }

    float unexploredTilePrior = 0.0f;
    if (!baseTileMap.empty()) {
        double sum = 0.0;
        for (const auto& [tilePtr, value] : baseTileMap) {
            (void)tilePtr;
            sum += static_cast<double>(value);
        }
        unexploredTilePrior = static_cast<float>(sum / static_cast<double>(baseTileMap.size()));
    }

    std::vector<std::pair<Tile*, float>> possibleTileLocationsWithRank;
    possibleTileLocationsWithRank.reserve(possibleCityLocations.size());
    for (Tile* tile : possibleCityLocations) {
        float tileValue =
            rankTileToSettle(*tile, civ, nearbyCities, baseTileMap, unexploredTilePrior);
        const float distanceScore = std::clamp(
            static_cast<float>(unitTile.aerialDistanceTo(*tile)) * distanceModifier,
            0.0f,
            99.0f);
        tileValue *= (100.0f - distanceScore) / 100.0f;
        if (tileValue >= minimumValue) {
            bestTilesToFoundCity.tileRankMap.insertOrAssign(tile, tileValue);
            possibleTileLocationsWithRank.emplace_back(tile, tileValue);
        }
    }

    std::stable_sort(
        possibleTileLocationsWithRank.begin(),
        possibleTileLocationsWithRank.end(),
        [](const std::pair<Tile*, float>& lhs, const std::pair<Tile*, float>& rhs) {
            return lhs.second > rhs.second;
        });

    for (const auto& [tile, value] : possibleTileLocationsWithRank) {
        if (movement.canReach(*tile)) {
            bestTilesToFoundCity.bestTile = tile;
            bestTilesToFoundCity.bestTileRank = value;
            break;
        }
    }

    if (utils::DebugUtils::SHOW_SETTLER_SCORES) {
        utils::DebugUtils::SETTLER_SCORES.clear();
        for (const auto& [tile, score] : bestTilesToFoundCity.tileRankMap) {
            if (tile != nullptr) {
                utils::DebugUtils::SETTLER_SCORES[utils::HexCoordKey(tile->position)] = score;
            }
        }
    }

    return bestTilesToFoundCity;
}

bool CityLocationTileRanker::canSettleTile(const Tile& tile,
                                           const Civilization& civ,
                                           const std::vector<City*>& nearbyCities) {
    const ModConstants& modConstants = civ.modConstants();
    if (!tile.isLand || tile.isImpassible()) {
        return false;
    }
    const Civilization* owner = tile.getOwner();
    if (owner != nullptr && owner != &civ) {
        return false;
    }

    for (const City* city : nearbyCities) {
        if (city == nullptr) {
            continue;
        }
        const int distance = city->getCenterTile().aerialDistanceTo(tile);
        const Civilization* cityCiv = city->civ;
        if (cityCiv != nullptr && distance <= 6 && civ.knows(*cityCiv) &&
            !civ.isAtWarWith(*cityCiv)) {
            // If the city owner knows that the unit owner agreed not to settle near them
            const DiplomacyManager* diplomacy = cityCiv->getDiplomacyManager(civ);
            if (diplomacy != nullptr &&
                diplomacy->hasFlag(DiplomacyFlags::AgreedToNotSettleNearUs)) {
                return false;
            }
        }
        if (tile.getContinent() == city->getCenterTile().getContinent()) {
            if (distance <= modConstants.minimalCityDistance) {
                return false;
            }
        } else {
            if (distance <= modConstants.minimalCityDistanceOnDifferentContinents) {
                return false;
            }
        }
    }
    return true;
}

float CityLocationTileRanker::rankTileToSettle(
    Tile& newCityTile,
    const Civilization& civ,
    const std::vector<City*>& nearbyCities,
    std::unordered_map<Tile*, float>& baseTileMap,
    float unexploredTilePrior) {
    float tileValue = 0.0f;
    tileValue += getDistanceToCityModifier(newCityTile, nearbyCities, civ);

    const bool onCoast = isAdjacentToExploredCoast(newCityTile, civ);
    const bool onHill = newCityTile.isHill();
    const bool isNextToMountain = newCityTile.isAdjacentTo(Constants::mountain);

    bool unImprovable = false;
    for (const Terrain* terrain : newCityTile.allTerrains) {
        if (terrain == nullptr) {
            continue;
        }
        for (const Unique* unique :
             terrain->getMatchingUniques(UniqueType::RestrictedBuildableImprovements)) {
            if (unique != nullptr && !unique->params.empty() &&
                unique->params[0] == Constants::allRoad) {
                unImprovable = true;
                break;
            }
        }
        if (unImprovable) {
            break;
        }
    }

    // Only count a luxury resource that we don't have yet as unique once
    std::unordered_set<const TileResource*> newUniqueLuxuryResources;

    if (onCoast) {
        tileValue += 3.0f;
    }
    // Hills are free production and defense
    if (onHill) {
        tileValue += 14.0f;
    }
    // Observatories are valuable next to mountains
    if (isNextToMountain) {
        tileValue += 5.0f;
    }
    // Strong river bonus prevents AI from settling 1 tile away from rivers
    if (newCityTile.isAdjacentToRiver()) {
        tileValue += 20.0f;
    }
    // Found cities directly on un-improvable tiles (such as oases)
    if (unImprovable) {
        tileValue += 3.0f;
    }

    const Terrain* lastTerrain =
        !newCityTile.allTerrains.empty() ? newCityTile.allTerrains.back() : newCityTile.lastTerrain;
    const TileResource* resource = getViewableResource(newCityTile, civ);
    if (resource != nullptr) {
        tileValue -= 4.0f;
        // Settling on bonus resources tends to waste food
        if (resource->resourceType == ResourceType::Bonus) {
            tileValue -= 8.0f;
        }
        // Build on jungle luxuries for tempo
        if (resource->resourceType == ResourceType::Luxury &&
            lastTerrain != nullptr &&
            lastTerrain->hasUnique(UniqueType::Vegetation) &&
            !lastTerrain->hasUnique(UniqueType::ProductionBonusWhenRemoved)) {
            tileValue += 10.0f;
        }
    }

    int tiles = 0;
    for (int i = 0; i <= 2; ++i) {
        // Center tile is also included so settlers do not oscillate between adjacent spots
        std::vector<Tile*> tilesAtDistance;
        if (i == 0) {
            tilesAtDistance.push_back(&newCityTile);
        } else {
            for (Tile* candidate : newCityTile.getTilesAtDistance(i)) {
                if (candidate != nullptr && candidate->isExplored(civ)) {
                    tilesAtDistance.push_back(candidate);
                }
            }
        }

        const float ringWeight = 3.0f / static_cast<float>(i + 1);
        for (Tile* nearbyTile : tilesAtDistance) {
            ++tiles;
            // Tiles close to the city can be worked more quickly, and thus gain higher weight
            tileValue +=
                rankTile(*nearbyTile, civ, onCoast, newUniqueLuxuryResources, baseTileMap) *
                ringWeight;
        }

        // Unexplored tiles are unknown - estimate them as an average tile instead of reading the map
        const int unexploredTiles =
            (i == 0) ? 0 : std::max(6 * i - static_cast<int>(tilesAtDistance.size()), 0);
        tiles += unexploredTiles;
        tileValue += unexploredTilePrior * static_cast<float>(unexploredTiles) * ringWeight;
    }

    // Placing cities on the edge of the map is bad because edge tiles cannot be improved
    tileValue -= static_cast<float>(HexMath::getNumberOfTilesInHexagon(2) - tiles) * 2.4f;
    return tileValue;
}

float CityLocationTileRanker::getDistanceToCityModifier(
    const Tile& newCityTile,
    const std::vector<City*>& nearbyCities,
    const Civilization& civ) {
    float modifier = 0.0f;
    for (const City* city : nearbyCities) {
        if (city == nullptr) {
            continue;
        }
        const int distanceToCity = newCityTile.aerialDistanceTo(city->getCenterTile());
        float distanceToCityModifier = 0.0f;
        // Note: the nearbyCities search radius (7 + range) must remain >= highest distance here + 1
        // so settlers do not oscillate as cities enter or leave consideration.
        if (distanceToCity == 7) {
            distanceToCityModifier = 2.0f;
        } else if (distanceToCity == 6) {
            distanceToCityModifier = 4.0f;
        } else if (distanceToCity == 5) {
            distanceToCityModifier = 8.0f; // Settling further away sacrifices tempo
        } else if (distanceToCity == 4) {
            distanceToCityModifier = 6.0f;
        } else if (distanceToCity == 3) {
            distanceToCityModifier = -25.0f;
        } else if (distanceToCity < 3) {
            distanceToCityModifier = -30.0f; // Avoid settling too close even in permissive mods
        }

        // Encourage a defensive ring around our capital
        if (city->civ == &civ) {
            distanceToCityModifier *= city->isCapital() ? 2.0f : 1.0f;
            modifier += distanceToCityModifier;
        }
    }
    return modifier;
}

float CityLocationTileRanker::rankTile(
    Tile& tile,
    const Civilization& civ,
    bool onCoast,
    std::unordered_set<const TileResource*>& newUniqueLuxuryResources,
    std::unordered_map<Tile*, float>& baseTileMap) {
    if (tile.getCity() != nullptr) {
        return -1.0f;
    }

    float locationSpecificTileValue = 0.0f;
    // Don't settle near water without being on the coast
    if (tile.isWater && !onCoast) {
        locationSpecificTileValue -= 1.0f;
    }

    // Check if there are any new unique luxury resources
    const TileResource* resource = getViewableResource(tile, civ);
    if (resource != nullptr &&
        resource->resourceType == ResourceType::Luxury &&
        !civ.hasResource(*resource) &&
        newUniqueLuxuryResources.find(resource) == newUniqueLuxuryResources.end()) {
        locationSpecificTileValue += 10.0f;
        newUniqueLuxuryResources.insert(resource);
    }

    // Check if base tile value has already been calculated
    if (const auto it = baseTileMap.find(&tile); it != baseTileMap.end()) {
        return locationSpecificTileValue + it->second;
    }

    const Civilization* owner = tile.getOwner();
    if (owner != nullptr && owner != &civ) {
        return 0.0f;
    }

    float rankTileValue = invokeRankStatsValue(tile.stats.getTileStats(tile.getCity(), &civ), civ);

    if (resource != nullptr) {
        switch (resource->resourceType) {
            case ResourceType::Bonus:
                rankTileValue += 1.0f;
                break;
            case ResourceType::Strategic:
                rankTileValue += 2.0f;
                break;
            case ResourceType::Luxury:
                rankTileValue += 10.0f; // Very important for strategic value and happiness
                break;
        }
    }

    // Account for freshwater farm food bonus
    if (tileTerrainHasUnique(tile, UniqueType::FreshWater)) {
        rankTileValue += 0.5f;
    }

    // Account for yields from forest/feature chopping
    if (!tile.terrainFeatures.empty() && !tile.allTerrains.empty() &&
        tile.allTerrains.back() != nullptr &&
        tile.allTerrains.back()->hasUnique(UniqueType::ProductionBonusWhenRemoved)) {
        rankTileValue += 0.7f;
    }

    if (tile.isNaturalWonder()) {
        rankTileValue += 4.0f;
    }

    baseTileMap[&tile] = rankTileValue;

    return rankTileValue + locationSpecificTileValue;
}

} // namespace unciv::logic::automation::unit
