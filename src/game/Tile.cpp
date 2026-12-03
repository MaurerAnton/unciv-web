#include "game/Tile.hpp"
#include <nlohmann/json.hpp>

namespace unciv {
namespace game {

Tile::Tile(int x, int y) : x(x), y(y) {}

TileYield Tile::calculateYield() const {
    TileYield yield;
    
    // Base terrain yields
    switch (terrain) {
        case TerrainType::GRASSLAND:
            yield.food = 2;
            break;
        case TerrainType::PLAINS:
            yield.food = 1;
            yield.production = 1;
            break;
        case TerrainType::DESERT:
            // No base yield
            break;
        case TerrainType::TUNDRA:
            yield.food = 1;
            break;
        case TerrainType::SNOW:
            // No base yield
            break;
        case TerrainType::HILLS:
            yield.production = 2;
            break;
        case TerrainType::MOUNTAINS:
            // Impassable, no yield
            break;
        case TerrainType::COAST:
            yield.food = 1;
            yield.gold = 1;
            break;
        case TerrainType::OCEAN:
            yield.food = 1;
            break;
    }
    
    // Feature yields
    switch (feature) {
        case FeatureType::FOREST:
            yield.production += 1;
            break;
        case FeatureType::JUNGLE:
            yield.food += 1;
            yield.science += 1;
            break;
        case FeatureType::MARSH:
            // No extra yield
            break;
        case FeatureType::OASIS:
            yield.food += 3;
            yield.gold += 1;
            break;
        case FeatureType::FLOOD_PLAINS:
            yield.food += 2;
            break;
        case FeatureType::ICE:
            // Impassable
            break;
        case FeatureType::ATOLL:
            yield.food += 2;
            yield.production += 1;
            break;
        default:
            break;
    }
    
    // Resource yields
    switch (resource) {
        case ResourceType::WHEAT:
        case ResourceType::CATTLE:
        case ResourceType::SHEEP:
        case ResourceType::DEER:
        case ResourceType::BANANAS:
            yield.food += 1;
            break;
        case ResourceType::FISH:
            yield.food += 1;
            break;
        case ResourceType::STONE:
            yield.production += 1;
            break;
        case ResourceType::HORSES:
        case ResourceType::IRON:
        case ResourceType::COAL:
        case ResourceType::OIL:
        case ResourceType::ALUMINUM:
        case ResourceType::URANIUM:
            yield.production += 1;
            break;
        case ResourceType::SILK:
        case ResourceType::COTTON:
        case ResourceType::DYES:
        case ResourceType::FURS:
        case ResourceType::IVORY:
        case ResourceType::INCENSE:
        case ResourceType::MARBLE:
        case ResourceType::GOLD:
        case ResourceType::SILVER:
        case ResourceType::GEMS:
        case ResourceType::SPICES:
        case ResourceType::SUGAR:
        case ResourceType::WINE:
        case ResourceType::PORCELAIN:
            yield.gold += 1;
            break;
        default:
            break;
    }
    
    // Improvement yields
    if (improvement != ImprovementType::NONE && improvementOwner >= 0) {
        switch (improvement) {
            case ImprovementType::FARM:
                yield.food += 1;
                break;
            case ImprovementType::MINE:
                yield.production += 1;
                break;
            case ImprovementType::LUMBER_MILL:
                yield.production += 1;
                break;
            case ImprovementType::PASTURE:
                yield.food += 1;
                break;
            case ImprovementType::PLANTATION:
                yield.gold += 1;
                break;
            case ImprovementType::CAMP:
                yield.production += 1;
                break;
            case ImprovementType::QUARRY:
                yield.production += 1;
                break;
            case ImprovementType::TRADING_POST:
                yield.gold += 2;
                break;
            case ImprovementType::ACADEMY:
                yield.science += 4;
                break;
            case ImprovementType::CUSTOMS_HOUSE:
                yield.gold += 4;
                break;
            case ImprovementType::MANUFACTORY:
                yield.production += 4;
                break;
            case ImprovementType::LANDMARK:
                yield.culture += 4;
                break;
            default:
                break;
        }
    }
    
    return yield;
}

bool Tile::isPassable() const {
    return terrain != TerrainType::MOUNTAINS && terrain != TerrainType::OCEAN && feature != FeatureType::ICE;
}

bool Tile::isWater() const {
    return terrain == TerrainType::OCEAN || terrain == TerrainType::COAST;
}

bool Tile::canFoundCity() const {
    return !isWater() && terrain != TerrainType::MOUNTAINS && feature != FeatureType::ICE && owner == -1;
}

int Tile::movementCost() const {
    if (!isPassable()) return 999;
    
    int cost = 1;
    if (terrain == TerrainType::HILLS) cost = 2;
    if (feature == FeatureType::FOREST || feature == FeatureType::JUNGLE || feature == FeatureType::MARSH) cost = 2;
    
    if (hasRoad) cost = 1;
    if (hasRailroad) cost = 1;
    
    return cost;
}

nlohmann::json Tile::toJson() const {
    nlohmann::json j;
    j["x"] = x;
    j["y"] = y;
    j["terrain"] = static_cast<int>(terrain);
    j["feature"] = static_cast<int>(feature);
    j["resource"] = static_cast<int>(resource);
    j["resourceRevealed"] = resourceRevealed;
    j["improvement"] = static_cast<int>(improvement);
    j["improvementOwner"] = improvementOwner;
    j["owner"] = owner;
    j["workedBy"] = workedBy;
    j["unitIds"] = unitIds;
    j["hasRiver"] = hasRiver;
    j["hasRoad"] = hasRoad;
    j["hasRailroad"] = hasRailroad;
    return j;
}

std::unique_ptr<Tile> Tile::fromJson(const nlohmann::json& j) {
    auto tile = std::make_unique<Tile>(j["x"], j["y"]);
    tile->terrain = static_cast<TerrainType>(j["terrain"]);
    tile->feature = static_cast<FeatureType>(j["feature"]);
    tile->resource = static_cast<ResourceType>(j["resource"]);
    tile->resourceRevealed = j["resourceRevealed"];
    tile->improvement = static_cast<ImprovementType>(j["improvement"]);
    tile->improvementOwner = j["improvementOwner"];
    tile->owner = j["owner"];
    tile->workedBy = j["workedBy"];
    tile->unitIds = j["unitIds"].get<std::vector<int>>();
    tile->hasRiver = j["hasRiver"];
    tile->hasRoad = j["hasRoad"];
    tile->hasRailroad = j["hasRailroad"];
    return tile;
}

} // namespace game
} // namespace unciv
