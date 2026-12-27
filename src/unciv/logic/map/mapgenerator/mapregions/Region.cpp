#include "unciv/logic/map/mapgenerator/mapregions/Region.hpp"

#include "unciv/logic/map/mapgenerator/mapregions/MapGenTileData.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MapRegions.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <algorithm>
#include <mutex>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::logic::map::mapgenerator::mapregions {

namespace {

void ensureRegionRuntimeHooksRegistered() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { Region::registerRuntimeHooks(); });
}

} // namespace

Region::Region(TileMap& tileMapRef, const gdx::Rectangle& rectVal, int continentIdVal)
    : tileMap(tileMapRef), rect(rectVal), continentID(continentIdVal) {
    ensureRegionRuntimeHooksRegistered();
}

void Region::updateTiles(bool trim) {
    totalFertility = 0;
    float minColumn = 99999.0f;
    float maxColumn = -99999.0f;
    float minRow = 99999.0f;
    float maxRow = -99999.0f;

    std::unordered_set<int> columnHasTile;

    tiles.clear();
    const std::vector<tile::Tile*> tilesInRect = tileMap.getTilesInRectangle(rect);
    for (tile::Tile* tile : tilesInRect) {
        if (tile == nullptr) {
            continue;
        }
        if (continentID != -1 && tile->getContinent() != continentID) {
            continue;
        }

        const int fertility = getTileFertility(*tile, continentID != -1);
        tiles.add(tile);
        totalFertility += fertility;

        if (affectedByWorldWrap) {
            columnHasTile.insert(tile->getColumn());
        }

        if (trim) {
            const float row = static_cast<float>(tile->getRow());
            const float column = static_cast<float>(tile->getColumn());
            minColumn = std::min(minColumn, column);
            maxColumn = std::max(maxColumn, column);
            minRow = std::min(minRow, row);
            maxRow = std::max(maxRow, row);
        }
    }

    if (trim) {
        if (affectedByWorldWrap) {
            // Need to be more thorough with origin longitude
            std::optional<int> maxStartCol;
            for (int col : columnHasTile) {
                if (columnHasTile.find(col - 1) == columnHasTile.end()) {
                    if (!maxStartCol.has_value() || col > *maxStartCol) {
                        maxStartCol = col;
                    }
                }
            }
            if (!maxStartCol.has_value()) {
                throw std::runtime_error(
                    "Region::updateTiles could not determine origin column for world-wrapping region");
            }
            rect.x = static_cast<float>(*maxStartCol);
        } else {
            rect.x = minColumn; // easy way for non-wrapping regions
        }
        rect.y = minRow;
        rect.height = maxRow - minRow + 1.0f;
        if (affectedByWorldWrap && minColumn < rect.x) {
            // Thorough way
            rect.width = static_cast<float>(columnHasTile.size());
        } else {
            rect.width = maxColumn - minColumn + 1.0f; // easy way
            affectedByWorldWrap = false; // also we're not wrapping anymore
        }
    }
}

void Region::countTerrains() {
    // Count terrains in the region
    terrainCounts.clear();
    for (tile::Tile* tile : tiles) {
        if (tile == nullptr) {
            continue;
        }
        if (tile->terrainHasUnique(models::ruleset::unique::UniqueType::IgnoreBaseTerrainForRegion)) {
            for (const models::ruleset::tile::Terrain* feature : tile->terrainFeatureObjects) {
                if (feature != nullptr) {
                    terrainCounts[feature->name] = terrainCounts.getOrDefault(feature->name, 0) + 1;
                }
            }
        } else {
            for (const models::ruleset::tile::Terrain* terrain : tile->allTerrains) {
                if (terrain != nullptr) {
                    terrainCounts[terrain->name] = terrainCounts.getOrDefault(terrain->name, 0) + 1;
                }
            }
        }
        if (tile->isAdjacentToCoast()) {
            terrainCounts["Coastal"] = terrainCounts.getOrDefault("Coastal", 0) + 1;
        }
    }
}

int Region::getTerrainAmount(const std::string& name) const {
    return terrainCounts.getOrDefault(name, 0);
}

std::string Region::toString() const {
    std::ostringstream oss;
    oss << "Region(" << type << ", " << tiles.size() << " tiles, ";
    bool first = true;
    for (const auto& [terrainName, count] : terrainCounts) {
        if (!first) {
            oss << ", ";
        }
        first = false;
        oss << count << ' ' << terrainName;
    }
    oss << ')';
    return oss.str();
}

void Region::registerRuntimeHooks() {
    // 1. MapGenTileData tile inspection hook
    {
        auto hooks = MapGenTileData::getRuntimeHooks();
        if (!hooks.inspectTile) {
            hooks.inspectTile = [](const tile::Tile& tile) -> MapGenTileData::TileSnapshot {
                MapGenTileData::TileSnapshot snap;
                snap.isAdjacentToCoast = tile.isAdjacentToCoast();
                const auto& nbrs = tile.neighbors();
                snap.anyNeighborAdjacentToCoast = std::any_of(
                    nbrs.begin(),
                    nbrs.end(),
                    [](const tile::Tile* neighbor) {
                        return neighbor != nullptr && neighbor->isAdjacentToCoast();
                    });
                snap.hasTerrainFeatures = !tile.terrainFeatures.empty();
                snap.isWater = tile.isWater;
                snap.baseTerrain = tile.getBaseTerrainOrNull();
                snap.terrainFeatureObjects = tile.terrainFeatureObjects;
                return snap;
            };
        }
        MapGenTileData::setRuntimeHooks(std::move(hooks));
    }

    // 2. GameContext region hashing hook
    {
        auto hooks = models::ruleset::unique::GameContext::getRuntimeHooks();
        if (!hooks.getRegionRect) {
            hooks.getRegionRect = [](const Region* reg) -> std::optional<gdx::Rectangle> {
                if (reg == nullptr) {
                    return std::nullopt;
                }
                return reg->rect;
            };
        }
        models::ruleset::unique::GameContext::setRuntimeHooks(std::move(hooks));
    }

    // 3. Conditionals region queries
    {
        auto hooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
        if (!hooks.getRegionContinentId) {
            hooks.getRegionContinentId = [](const Region& reg) -> int { return reg.continentID; };
        }
        if (!hooks.getRegionType) {
            hooks.getRegionType = [](const Region& reg) -> std::string { return reg.type; };
        }
        models::ruleset::unique::Conditionals::setRuntimeHooks(std::move(hooks));
    }
}

std::ostream& operator<<(std::ostream& os, const Region& region) {
    return os << region.toString();
}

} // namespace unciv::logic::map::mapgenerator::mapregions
