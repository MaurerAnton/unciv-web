#pragma once

#include <algorithm>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "models/GameBasics.hpp"
#include "models/Terrain.hpp"
#include "models/TileInfo.hpp"
#include "models/TileMap.hpp"
#include "models/TileResource.hpp"

namespace unciv {

// 4d6b5c997: upstream took map making out of TileMap and gave it a class of its
// own. 031960209 had every tile rolled on its own, which is why the first maps
// looked like static; c4736f046 made the map out of *areas* instead - a handful
// of seeds, each one grown outwards over whatever ground lies next to it until
// there is nothing left, so that grassland, desert and tundra come in stretches
// the way they do on a real map. 5db527281 added the sweep afterwards that
// rubs out any area too small to be a country.
//
// 64359a794: upstream divides its map with a field of Perlin noise - the low
// ground is flooded and becomes sea, and the shape of the world is no longer a
// disc of land with nothing beyond it. There is no water in the port's map and
// no room in it for a height field, so every tile stays dry land here.
//
// This is the May 2018 shape of the algorithm: no sea (upstream only began
// putting water in during September 2018, with a waterPercent and later a Perlin
// height field), no rivers (there are none in 2018 at all), and a map of dry
// land the size upstream's radius-20 disc had.
class RandomMapGenerator {
public:
    // Upstream built its map as a disc twenty hexes across - about twelve
    // hundred tiles. The port's maps are rectangular, so the same size is asked
    // for here; the caller may ask for any other.
    inline static constexpr int kDefaultWidth = 40;
    inline static constexpr int kDefaultHeight = 26;

    explicit RandomMapGenerator(TileMap& map, unsigned int seed = 0) : map(map) {
        if (seed > 0) {
            rng.seed(seed);
        } else {
            std::random_device device;
            rng.seed(device());
        }
    }

    void generate() {
        // 9ad027b84: upstream offers a choice of how the map is made - a flat
        // desert of rolling green, or a height field that puts sea where the
        // ground lies low. Offering it is a screen's work, and the port's map is
        // made one way only, so the choice is not offered here.
        seedAreas();
        expandAreas();
        removeTinyAreas();
        expandAreas();
    }

    // 9c8e173f4 is upstream's GameStarter; everybody begins on passable ground
    // kept apart from rivals and away from the map edge, and on the same
    // connected landmass so land armies can always reach one another.
    std::vector<TileInfo*> chooseStartingLocations(int count) {
        std::vector<TileInfo*> chosen;
        std::vector<TileInfo*> pool;
        // Pick the largest connected passable landmass so no civilization spawns
        // boxed behind a mountain ring.
        std::vector<int> component(map.width * map.height, -1);
        int bestComp = -1;
        int bestSize = 0;
        int nextComp = 0;
        for (const auto& owned : map.tiles) {
            TileInfo* start = owned.get();
            if (!start || !isStartingGround(start)) continue;
            const int startIdx = indexOf(start);
            if (component[startIdx] != -1) continue;
            int compId = nextComp++;
            std::vector<TileInfo*> stack{start};
            component[startIdx] = compId;
            int size = 0;
            while (!stack.empty()) {
                TileInfo* cur = stack.back();
                stack.pop_back();
                ++size;
                for (const auto& near : map.getNeighbors(cur->x, cur->y)) {
                    TileInfo* nb = map.getTile(near.first, near.second);
                    if (!nb || !isStartingGround(nb)) continue;
                    const int nbIdx = indexOf(nb);
                    if (component[nbIdx] != -1) continue;
                    component[nbIdx] = compId;
                    stack.push_back(nb);
                }
            }
            if (size > bestSize) {
                bestSize = size;
                bestComp = compId;
            }
        }

        auto collectPool = [&](int separation, int margin) {
            std::vector<TileInfo*> result;
            for (const auto& owned : map.tiles) {
                TileInfo* tile = owned.get();
                if (!tile || !isStartingGround(tile)) continue;
                if (bestComp != -1 && component[indexOf(tile)] != bestComp) continue;
                if (farFromEdge(tile, margin) && farFromChosen(tile, chosen, separation))
                    result.push_back(tile);
            }
            return result;
        };

        int separation = kStartSeparation;
        if (count > 1) {
            // Spread civilizations evenly across the map.
            const int targetSep = std::max(kStartSeparation,
                std::min(map.width, map.height) / std::max(2, (count + 1) / 2) - 1);
            separation = std::min(targetSep, 10);
        }
        pool = collectPool(separation, kEdgeMargin);
        while ((int)chosen.size() < count) {
            if (pool.empty()) {
                if (separation > 4) {
                    --separation;
                    pool = collectPool(separation, std::max(1, kEdgeMargin - 1));
                    continue;
                }
                break;
            }
            const int pick = nextInt((int)pool.size());
            TileInfo* start = pool[pick];
            chosen.push_back(start);
            std::vector<TileInfo*> kept;
            for (TileInfo* tile : pool)
                if (tile != start && map.hexDistance(tile->x, tile->y, start->x, start->y) >
                                        separation)
                    kept.push_back(tile);
            pool = std::move(kept);
        }
        return chosen;
    }

private:
    // c4736f046: upstream sows distance*distance/2 areas, which for its
    // twelve-hundred-tile disc is one seed to every six tiles.
    struct Area {
        std::string terrain;
        std::vector<TileInfo*> tiles;
    };

    static constexpr int kMinimumAreaSize = 3;
    static constexpr int kEdgeMargin = 3;
    static constexpr int kStartSeparation = 6;

    TileMap& map;
    std::mt19937 rng;
    std::vector<Area> areas;
    std::vector<int> areaOfTile;

    int indexOf(const TileInfo* tile) const { return tile->y * map.width + tile->x; }

    int nextInt(int upTo) { return upTo <= 0 ? 0 : (int)(rng() % (unsigned)upTo); }

    float nextChance() {
        return (float)(rng() % 10000) / 10000.0f;
    }

    std::vector<Terrain*> baseTerrains() const {
        std::vector<Terrain*> result;
        for (const auto& [name, terrain] : GameBasics::instance().terrains) {
            if (name.rfind("TERRAIN_", 0) != 0) continue;  // a feature, not ground
            if (terrain->water) continue;  // no sea until September 2018
            result.push_back(terrain.get());
        }
        return result;
    }

    void seedAreas() {
        areaOfTile.assign(map.width * map.height, -1);
        areas.clear();

        const std::vector<Terrain*> ground = baseTerrains();
        if (ground.empty()) return;
        // one seed to every six tiles, as upstream's 200 seeds for 1200 tiles.
        const int seedCount = (int)map.tiles.size() / 6;
        for (int i = 0; i < seedCount; i++) {
            std::vector<TileInfo*> free;
            for (const auto& owned : map.tiles)
                if (owned && areaOfTile[indexOf(owned.get())] == -1) free.push_back(owned.get());
            if (free.empty()) break;
            TileInfo* seed = free[nextInt((int)free.size())];
            areas.push_back(Area{ground[nextInt((int)ground.size())]->name, {}});
            addTile(seed, (int)areas.size() - 1);
        }
    }

    void expandAreas() {
        // Every area takes one tile at a time from the free ground next to it,
        // so they grow into each other rather than in rings.
        std::vector<int> expandable(areas.size());
        for (int i = 0; i < (int)areas.size(); i++) expandable[i] = i;
        while (!expandable.empty()) {
            const int pick = nextInt((int)expandable.size());
            const int areaIndex = expandable[pick];
            std::vector<TileInfo*> border;
            for (TileInfo* tile : areas[areaIndex].tiles)
                for (const std::pair<int, int>& near : map.getNeighbors(tile->x, tile->y)) {
                    TileInfo* neighbour = map.getTile(near.first, near.second);
                    if (!neighbour) continue;
                    if (areaOfTile[indexOf(neighbour)] != -1) continue;
                    if (std::find(border.begin(), border.end(), neighbour) != border.end()) continue;
                    border.push_back(neighbour);
                }
            if (border.empty()) {
                expandable.erase(expandable.begin() + pick);
                continue;
            }
            addTile(border[nextInt((int)border.size())], areaIndex);
        }
        // Whatever was rubbed out by removeTinyAreas is swallowed now.
        std::vector<TileInfo*> left;
        for (const auto& owned : map.tiles)
            if (owned && areaOfTile[indexOf(owned.get())] == -1) left.push_back(owned.get());
        for (TileInfo* tile : left) {
            std::vector<TileInfo*> neighbours;
            for (const std::pair<int, int>& near : map.getNeighbors(tile->x, tile->y)) {
                TileInfo* neighbour = map.getTile(near.first, near.second);
                if (neighbour && areaOfTile[indexOf(neighbour)] != -1) neighbours.push_back(neighbour);
            }
            if (neighbours.empty()) continue;
            TileInfo* neighbour = neighbours[nextInt((int)neighbours.size())];
            addTile(tile, areaOfTile[indexOf(neighbour)]);
        }
    }

    // 5db527281: an area of one or two tiles is not a country, it is a speck -
    // rub it out and let its neighbours take the ground.
    void removeTinyAreas() {
        for (int i = 0; i < (int)areas.size(); i++) {
            if ((int)areas[i].tiles.size() >= kMinimumAreaSize) continue;
            for (TileInfo* tile : areas[i].tiles) {
                tile->terrain.clear();
                tile->feature.clear();
                tile->resource = "RESOURCE_NONE";
                areaOfTile[indexOf(tile)] = -1;
            }
            areas[i].tiles.clear();
        }
    }

    void addTile(TileInfo* tile, int areaIndex) {
        areas[areaIndex].tiles.push_back(tile);
        areaOfTile[indexOf(tile)] = areaIndex;
        tile->terrain = areas[areaIndex].terrain;
        addOverlay(tile);
        addResource(tile);
        maybeAddAncientRuins(tile);
    }

    // 031960209: rather more than a quarter of the ground carries something -
    // upstream overlays a feature whenever its roll is above 0.7.
    void addOverlay(TileInfo* tile) {
        if (nextChance() <= 0.7f) return;
        std::vector<Terrain*> possible;
        for (const auto& [name, feature] : GameBasics::instance().terrains) {
            if (name.rfind("FEATURE_", 0) != 0 || name == "FEATURE_NONE") continue;
            if (std::find(feature->occursOn.begin(), feature->occursOn.end(), tile->terrain) ==
                feature->occursOn.end())
                continue;
            possible.push_back(feature.get());
        }
        if (possible.empty()) return;
        tile->feature = possible[nextInt((int)possible.size())]->name;
    }

    // 4d6b5c997: bonus resources turn up on a fifth of the ground, strategic on
    // a seventh and luxuries on a fifteenth - that last figure having been one
    // in ten before this commit quietly changed it.
    // ba144be97: upstream's own map had lost both overlay and resources on the
    // way to making it land-only, and this is the commit that put them back -
    // the two sweeps above and this one, over ground that now has no sea in it.
    // The port never took them out, so they go on being laid down as they were.
    void addResource(TileInfo* tile) {
        const std::string last = tile->feature.empty() ? tile->terrain : tile->feature;
        if (nextChance() < 1.0f / 5.0f) tryPlaceResource(tile, last, "BONUS");
        else if (nextChance() < 1.0f / 7.0f) tryPlaceResource(tile, last, "STRATEGIC");
        else if (nextChance() < 1.0f / 15.0f) tryPlaceResource(tile, last, "LUXURY");
    }

    void tryPlaceResource(TileInfo* tile, const std::string& last, const std::string& wanted) {
        std::vector<TileResource*> possible;
        for (const auto& [name, resource] : GameBasics::instance().resources) {
            if (!resource) continue;
            std::string kind = resource->resourceClass;
            for (char& letter : kind) letter = (char)std::toupper(letter);
            if (kind.find(wanted) == std::string::npos) continue;
            const std::vector<std::string>& grounds = tile->feature.empty()
                                                          ? resource->terrains
                                                          : resource->features;
            if (std::find(grounds.begin(), grounds.end(), last) == grounds.end()) continue;
            possible.push_back(resource.get());
        }
        if (possible.empty()) return;
        tile->resource = possible[nextInt((int)possible.size())]->name;
    }

    // 895331e3f: one tile in a hundred turns out to hold the remains of whoever
    // was here before us. It is left lying on the ground rather than built, and
    // any unit that comes upon it takes what there is to take (see
    // Unit::takeAncientRuins).
    void maybeAddAncientRuins(TileInfo* tile) {
        if (nextChance() >= 1.0f / 100.0f) return;
        tile->improvement = "IMPROVEMENT_ANCIENT_RUINS";
    }

    bool isStartingGround(const TileInfo* tile) const {
        auto found = GameBasics::instance().terrains.find(tile->terrain);
        if (found == GameBasics::instance().terrains.end()) return false;
        return !found->second->water && !found->second->impassable;
    }

    bool farFromEdge(const TileInfo* tile, int margin) const {
        return tile->x >= margin && tile->y >= margin &&
               tile->x < map.width - margin && tile->y < map.height - margin;
    }

    bool farFromChosen(const TileInfo* tile, const std::vector<TileInfo*>& chosen,
                       int separation) const {
        for (TileInfo* start : chosen)
            if (map.hexDistance(tile->x, tile->y, start->x, start->y) <= separation) return false;
        return true;
    }
};

} // namespace unciv
