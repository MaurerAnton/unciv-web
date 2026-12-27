#include "models/TileInfo.hpp"
#include "models/DisplayName.hpp"
#include "models/GameBasics.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/CityInfo.hpp"
#include "models/Terrain.hpp"
#include "models/TileResource.hpp"
#include "models/TileImprovement.hpp"
#include "models/Unit.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace unciv {

namespace {
    // Adds the yields of one game-basics entry into tile stats.
    template <typename T>
    void addYields(FullStats& stats, const T* source) {
        if (!source) return;
        stats.food += source->food;
        stats.production += source->production;
        stats.gold += source->gold;
        stats.science += source->science;
        stats.culture += source->culture;
        stats.faith += source->faith;
    }
} // namespace

TileInfo::TileInfo(int x, int y) : x(x), y(y) {}

Terrain* TileInfo::GetBaseTerrain() const {
    auto& terrains = GameBasics::instance().terrains;
    auto it = terrains.find(terrain);
    return it == terrains.end() ? nullptr : it->second.get();
}

Terrain* TileInfo::GetTerrainFeature() const {
    if (feature.empty() || feature == "FEATURE_NONE") return nullptr;
    auto& terrains = GameBasics::instance().terrains;
    auto it = terrains.find(feature);
    return it == terrains.end() ? nullptr : it->second.get();
}

float TileInfo::getDefensiveBonus() const {
    float bonus = 0.0f;
    Terrain* base = GetBaseTerrain();
    if (base) bonus += base->defenceBonus;
    Terrain* featureTerrain = GetTerrainFeature();
    if (featureTerrain) bonus += featureTerrain->defenceBonus;
    return bonus;
}

Terrain* TileInfo::GetLastTerrain() const {
    Terrain* terrainFeature = GetTerrainFeature();
    return terrainFeature ? terrainFeature : GetBaseTerrain();
}

TileResource* TileInfo::GetTileResource() const {
    if (resource.empty() || resource == "RESOURCE_NONE") return nullptr;
    auto& resources = GameBasics::instance().resources;
    auto it = resources.find(resource);
    return it == resources.end() ? nullptr : it->second.get();
}

TileImprovement* TileInfo::GetTileImprovement() const {
    if (improvement.empty() || improvement == "IMPROVEMENT_NONE") return nullptr;
    auto& improvements = GameBasics::instance().improvements;
    auto it = improvements.find(improvement);
    return it == improvements.end() ? nullptr : it->second.get();
}

CityInfo* TileInfo::GetCity() const {
    // Check the owning civilization first, then fall back across all civilizations
    // on the map so rival city centers always resolve cleanly.
    auto findInCiv = [&](CivilizationInfo* civ) -> CityInfo* {
        if (!civ) return nullptr;
        if (!workingCity.empty()) {
            for (auto& city : civ->Cities) {
                if (city && city->Name == workingCity) return city.get();
            }
        }
        for (auto& city : civ->Cities) {
            if (city && (int)city->cityLocation.x == x && (int)city->cityLocation.y == y) return city.get();
        }
        for (auto& city : civ->Cities) {
            if (!city) continue;
            for (const auto& location : city->CityTileLocations) {
                if ((int)location.x == x && (int)location.y == y) return city.get();
            }
        }
        return nullptr;
    };

    if (CityInfo* found = findInCiv(civInfo)) return found;
    if (civInfo && civInfo->tileMap) {
        for (CivilizationInfo* other : civInfo->tileMap->civilizations) {
            if (other == civInfo) continue;
            if (CityInfo* found = findInCiv(other)) return found;
        }
    }
    return nullptr;
}

bool TileInfo::IsCityCenter() const {
    CityInfo* city = GetCity();
    return city && (int)city->cityLocation.x == x && (int)city->cityLocation.y == y;
}

bool TileInfo::HasViewableResource() const {
    TileResource* tileResource = GetTileResource();
    if (!tileResource) return false;
    if (tileResource->requiredTech.empty()) return true;
    return civInfo && civInfo->Tech.IsResearched(tileResource->requiredTech);
}

FullStats TileInfo::GetTileStats() const { return GetTileStats(GetCity()); }

bool TileInfo::HasIdleUnit(int owner) const {
    for (int unitId : unitIds) {
        Unit* unit = UnitRegistry::instance().findById(unitId);
        if (!unit) continue;
        // a72c1c7d9: a unit belonging to somebody else is none of our business,
        // even when it is standing still.
        if (unit->owner != owner) continue;
        if (unit->movesLeft <= 0) continue;
        if (NameEquals(unit->getName(), "Worker") && !improvementInProgress.empty()) continue;
        return true;
    }
    return false;
}

bool TileInfo::HasWorker() const {
    for (int unitId : unitIds) {
        Unit* unit = UnitRegistry::instance().findById(unitId);
        if (unit && NameEquals(unit->getName(), "Worker")) return true;
    }
    return false;
}

FullStats TileInfo::GetTileStats(const CityInfo* city) const {
    FullStats stats;
    addYields(stats, GetBaseTerrain());

    Terrain* terrainFeature = GetTerrainFeature();
    if (terrainFeature) addYields(stats, terrainFeature);

    TileResource* tileResource = GetTileResource();
    if (HasViewableResource() && tileResource) {
        addYields(stats, tileResource);
        stats.happiness += tileResource->happiness;
    }

    TileImprovement* tileImprovement = GetTileImprovement();
    if (tileImprovement) {
        // Upstream: a resource whose improvement is the one built here gives its
        // improvement bonus instead of the improvement's own yields, and the
        // improvement's advancing tech adds its own bonus on top (2f9d6af69).
        // 8a7719e63: but only for a resource the watcher can see. A mine put on
        // iron nobody has found yet used to give what the mine and the iron give
        // together; it gives what a mine gives and no more until somebody finds
        // the iron.
        if (HasViewableResource() && tileResource && !tileResource->improvement.empty() &&
            tileResource->improvement == tileImprovement->name) {
            const FullStats& resStats = tileResource->improvementStats;
            const bool hasCustomResStats =
                resStats.food != 0 || resStats.production != 0 || resStats.gold != 0 ||
                resStats.science != 0 || resStats.culture != 0 || resStats.faith != 0;
            if (hasCustomResStats) stats.add(resStats);
            else addYields(stats, tileImprovement);
        } else {
            addYields(stats, tileImprovement);
        }

        if (!tileImprovement->improvingTech.empty() && civInfo &&
            civInfo->Tech.IsResearched(tileImprovement->improvingTech))
            stats.add(tileImprovement->improvingTechStats);
        if (civInfo) {
            // f7e7506b7: Free Thought makes every trading post a little school,
            // and finishing Freedom doubles what the great people left behind.
            if (civInfo->hasPolicy("Free Thought") &&
                NameEquals(tileImprovement->name, "Trading post"))
                stats.science += 1;
            if (civInfo->hasPolicy("Freedom Complete"))
                for (const char* greatPersonImprovement : {"Academy", "Landmark",
                                                           "Manufactory", "Customs house"})
                    if (NameEquals(tileImprovement->name, greatPersonImprovement))
                        addYields(stats, tileImprovement);
        }
    }

    if (city && (int)city->cityLocation.x == x && (int)city->cityLocation.y == y) {
        if (stats.food < 2) stats.food = 2;
        if (stats.production < 1) stats.production = 1;
    }
    if (stats.production < 0) stats.production = 0;

    // 3381cf84d: a university makes the jungle around the city worth 2 science.
    // Jungles provide +2 science once the right building stands in the city -
    // 398b612d8: named by its effect, as the player reads it.
    if (feature == "FEATURE_JUNGLE" && city && city->HasBuildingUnique("Jungles provide +2 science"))
        stats.science += 2;
    // 2d12f1fa8: everything that earns gold earns one more in a golden age.
    if (stats.gold != 0 && civInfo && civInfo->IsGoldenAge()) stats.gold += 1;

    return stats;
}

bool TileInfo::CanBuildImprovement(TileImprovement* improvement) const {
    if (!improvement) return false;
    // 3f20e9b82: nothing may be built in the middle of a city.
    if (IsCityCenter()) return false;
    if (!isPassable() || isWater()) return false;
    // Ruins and great person improvements are never built by regular workers.
    if (improvement->name == "IMPROVEMENT_ANCIENT_RUINS" ||
        improvement->name == "IMPROVEMENT_CITY_RUINS") return false;
    for (const std::string& ab : improvement->abilities) {
        if (ab == "GREAT_PERSON_IMPROVEMENT" || ab == "WATER_IMPROVEMENT") return false;
    }
    // 0b4542ff7: whatever already stands here may not be built again.
    if (!improvement->name.empty() && improvement->name == this->improvement) return false;
    if (!improvement->requiredTech.empty() &&
        !(civInfo && civInfo->Tech.IsResearched(improvement->requiredTech))) return false;

    // 6a73c3f37: a road or railroad may be laid through forest, jungle, and marsh.
    if (improvement->type == "IMPROVEMENT_ROAD" && roadStatus == RoadStatus::None) return true;
    if (improvement->type == "IMPROVEMENT_RAILROAD" && roadStatus != RoadStatus::Railroad) return true;
    if (improvement->type == "IMPROVEMENT_ROAD" || improvement->type == "IMPROVEMENT_RAILROAD") return false;

    Terrain* featureTerrain = GetTerrainFeature();
    const bool hasFeature = featureTerrain != nullptr;
    if (hasFeature && featureTerrain->unbuildable) {
        // Feature tiles (Forest, Jungle, Marsh) only accept improvements that
        // explicitly allow this feature (Lumber Mill, Camp, Trading Post, Plantation).
        const bool featureAllowed = std::find(improvement->features.begin(),
                                              improvement->features.end(),
                                              feature) != improvement->features.end();
        if (!featureAllowed) return false;
        // Resource-specific improvements (Camp, Plantation, Pasture) require a matching
        // viewable resource; Lumber Mill and Trading Post can be placed on any Forest/Jungle.
        if (improvement->name == "IMPROVEMENT_LUMBER_MILL" ||
            improvement->name == "IMPROVEMENT_TRADING_POST" ||
            improvement->name == "IMPROVEMENT_FORT") {
            return true;
        }
        if (!HasViewableResource()) return false;
        TileResource* tileResource = GetTileResource();
        return tileResource && tileResource->improvement == improvement->name;
    }

    // Resource-specific improvements require the matching viewable resource unless
    // the improvement is a general terrain improvement (Farm, Mine, Trading Post, Fort).
    if (HasViewableResource()) {
        TileResource* tileResource = GetTileResource();
        if (tileResource && tileResource->improvement == improvement->name) return true;
    }

    const bool isResourceOnly = !improvement->resources.empty() &&
                                improvement->name != "IMPROVEMENT_FARM" &&
                                improvement->name != "IMPROVEMENT_MINE";
    if (isResourceOnly) return false;

    for (const auto& terrainName : improvement->terrains) {
        if (terrainName == terrain) return true;
    }
    return false;
}

bool TileInfo::CanBuildImprovementFor(const std::string& improvementName,
                                      const CivilizationInfo* civ) const {
    if (improvementName.empty()) return false;
    if (IsCityCenter() || !isPassable() || isWater()) return false;

    // Synthetic feature removal actions: "Remove Forest", "Remove Jungle", "Remove Marsh".
    if (improvementName.rfind("Remove ", 0) == 0) {
        const std::string targetFeature =
            improvementName == "Remove Forest" ? "FEATURE_FOREST" :
            improvementName == "Remove Jungle" ? "FEATURE_JUNGLE" :
            improvementName == "Remove Marsh"  ? "FEATURE_MARSH"  : "";
        if (targetFeature.empty() || feature != targetFeature) return false;
        const Terrain* feat = GetTerrainFeature();
        if (!feat) return false;
        if (!feat->removeTech.empty() && !(civ && civ->Tech.IsResearched(feat->removeTech)))
            return false;
        return true;
    }

    const auto& improvements = GameBasics::instance().improvements;
    const auto it = improvements.find(improvementName);
    if (it == improvements.end()) return false;
    // Temporarily evaluate with the requesting civilization's tech tree.
    TileInfo* self = const_cast<TileInfo*>(this);
    CivilizationInfo* prevCiv = self->civInfo;
    if (civ) self->civInfo = const_cast<CivilizationInfo*>(civ);
    const bool ok = CanBuildImprovement(it->second.get());
    self->civInfo = prevCiv;
    return ok;
}

bool TileInfo::CanBuildImprovement(const std::string& improvementName) const {
    return CanBuildImprovementFor(improvementName, civInfo);
}

bool TileInfo::IsImproved() const {
    return !improvement.empty() && improvement != "IMPROVEMENT_NONE";
}

void TileInfo::StartWorkingOnImprovement(TileImprovement* improvement) {
    if (!improvement) return;
    improvementInProgress = improvement->name;
    // f7e7506b7: what a worker needs is not always what it says on the tin.
    turnsToImprovement = std::max(1, improvement->GetTurnsToBuild(civInfo));
    // 10bfdfc8b: a worker sent out to build something is awake again.
    for (int unitId : unitIds) {
        Unit* unit = UnitRegistry::instance().findById(unitId);
        if (unit && unit->action == "sleep") unit->action.clear();
    }
}

void TileInfo::StartRemovingFeature(const std::string& actionName, const CivilizationInfo* civ) {
    Terrain* feat = GetTerrainFeature();
    if (!feat) return;
    improvementInProgress = actionName;
    float turns = static_cast<float>(feat->removeTime > 0 ? feat->removeTime : 3);
    if (civ && civ->HasBuildingUnique("Worker construction increased 25%, provides 2 free workers"))
        turns *= 0.75f;
    if (civ && civ->hasPolicy("Citizenship")) turns *= 0.75f;
    turnsToImprovement = std::max(1, static_cast<int>(std::lround(turns)));
    for (int unitId : unitIds) {
        Unit* unit = UnitRegistry::instance().findById(unitId);
        if (unit && unit->action == "sleep") unit->action.clear();
    }
}

void TileInfo::StopWorkingOnImprovement() {
    improvementInProgress.clear();
}

// b6d235a4d: what used to happen in NextTurn is now done by the worker that
// stands on the tile - this overload only serves tiles nobody is standing on
// (an older save, say), so nothing is silently stuck forever.
void TileInfo::NextTurn() {
    if (improvementInProgress.empty()) return;
    if (!unitIds.empty()) return; // the worker here does the work, see below
    workOnImprovement();
}

void TileInfo::workOnImprovement() {
    if (--turnsToImprovement > 0) return;

    if (improvementInProgress.rfind("Remove", 0) == 0) {
        // Award chop production to the nearest city owned by this worker's civilization.
        Terrain* feat = GetTerrainFeature();
        const int chopProd = feat ? feat->removeProduction : 0;
        CivilizationInfo* workerCiv = civInfo;
        for (int unitId : unitIds) {
            Unit* unit = UnitRegistry::instance().findById(unitId);
            if (unit && NameEquals(unit->getName(), "Worker") && civInfo && civInfo->tileMap) {
                if (CivilizationInfo* ownerCiv = civInfo->tileMap->getCivByOwner(unit->owner)) {
                    workerCiv = ownerCiv;
                    break;
                }
            }
        }
        feature = "FEATURE_NONE";
        if (chopProd > 0 && workerCiv && !workerCiv->Cities.empty()) {
            CityInfo* nearest = nullptr;
            int bestDist = 999;
            for (auto& c : workerCiv->Cities) {
                if (!c) continue;
                int d = TileMap::hexDistance(x, y, (int)c->cityLocation.x, (int)c->cityLocation.y);
                if (d < bestDist) { bestDist = d; nearest = c.get(); }
            }
            if (nearest && bestDist <= 5) {
                nearest->cityBuildings.AddConstruction(chopProd);
                workerCiv->addNotification("Clearing terrain yielded +" + std::to_string(chopProd) +
                                           " production for " + nearest->Name + "!",
                                           Vector2((float)x, (float)y));
            }
        }
    } else if (improvementInProgress == "IMPROVEMENT_ROAD" || improvementInProgress == "Road") {
        // 996204e7f: roads are not really improvements, they change the tile.
        roadStatus = RoadStatus::Road;
    } else if (improvementInProgress == "IMPROVEMENT_RAILROAD" || improvementInProgress == "Railroad") {
        roadStatus = RoadStatus::Railroad;
    } else {
        improvement = improvementInProgress;
    }

    // 5253474ba: tell the player what their worker finished. d55297d7d adds the
    // city it belongs to, or the one it was built next to.
    std::string notification = improvementInProgress + " has been completed";
    const CityInfo* city = GetCity();
    if (city) {
        notification += " for " + city->Name;
    } else if (civInfo && civInfo->tileMap) {
        for (int distance = 1; distance < 3; distance++) {
            const CityInfo* nearby = nullptr;
            for (const TileInfo* nearbyTile : civInfo->tileMap->getTilesInDistance(
                     Vector2((float)x, (float)y), distance)) {
                if (nearbyTile && nearbyTile->IsCityCenter()) {
                    nearby = nearbyTile->GetCity();
                    break;
                }
            }
            if (nearby) {
                notification += " near " + nearby->Name;
                break;
            }
        }
    }
    notification += "!";
    if (civInfo) civInfo->addNotification(notification);

    improvementInProgress.clear();
}

std::string TileInfo::formatMovement(float value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << value;
    std::string text = out.str();
    while (text.size() > 2 && text.back() == '0' && text[text.size() - 2] != '.') text.pop_back();
    // bd1a191b1: both the tile description and the unit's own movement line want
    // a whole number to read as one - "2" rather than "2.0".
    if (text.size() > 2 && text.compare(text.size() - 2, 2, ".0") == 0) text.resize(text.size() - 2);
    if (!text.empty() && text.back() == '.') text.pop_back();
    return text;
}

std::string TileInfo::toString() const {
    std::ostringstream sb;
    // 832191d87: what the player really wants to know about his own city tile is
    // the city's name - and every city has a road anyway.
    if (IsCityCenter()) {
        const CityInfo* city = GetCity();
        if (city) sb << city->Name << ",\r\n";
    }
    sb << terrain;
    if (!feature.empty() && feature != "FEATURE_NONE") sb << ",\r\n" << feature;
    if (HasViewableResource()) sb << ",\r\n" << resource;
    if (roadStatus != RoadStatus::None && !IsCityCenter())
        sb << ",\r\n" << (roadStatus == RoadStatus::Railroad ? "Railroad" : "Road");
    if (!improvement.empty() && improvement != "IMPROVEMENT_NONE") sb << ",\r\n" << improvement;
    if (!improvementInProgress.empty())
        sb << ",\r\n" << improvementInProgress << " in " << turnsToImprovement << " turns";
    for (int unitId : unitIds) {
        sb << ",\r\nUnit #" << unitId;
        const Unit* unit = UnitRegistry::instance().findById(unitId);
        if (unit) sb << "(" << formatMovement(unit->movesLeft) << "/" << unit->maxMoves << ")";
    }
    return sb.str();
}

float TileInfo::getMovementCost() const {
    if (!isPassable()) return 999;

    // d47d59146: the cost of entering a tile is its topmost terrain's movement
    // cost, and any kind of road flattens it back down to 1.
    float cost = 1;
    const Terrain* lastTerrain = GetLastTerrain();
    if (lastTerrain) cost = lastTerrain->movement;

    if (roadStatus != RoadStatus::None) cost = 1;
    return cost;
}

bool TileInfo::isPassable() const {
    return terrain != "TERRAIN_MOUNTAIN" && terrain != "TERRAIN_OCEAN" && feature != "FEATURE_ICE";
}

bool TileInfo::isWater() const {
    return terrain == "TERRAIN_OCEAN" || terrain == "TERRAIN_COAST";
}

bool TileInfo::canFoundCity() const {
    return !isWater() && terrain != "TERRAIN_MOUNTAIN" && feature != "FEATURE_ICE" && owner.empty();
}

std::vector<TileInfo*> TileInfo::getTilesInDistance(int distance) const {
    std::vector<TileInfo*> tiles;
    // e9c69eed6: nothing to walk to without a map, and a tile in no map has no
    // neighbours either.
    if (!civInfo || !civInfo->tileMap) return tiles;
    return civInfo->tileMap->getTilesInDistance(Vector2((float)x, (float)y), distance);
}

std::vector<std::pair<int, int>> TileInfo::getNeighbors() const {
    std::vector<std::pair<int, int>> neighbors;
    
    const int evenQ_dx[6] = {+1, +1,  0, -1, -1,  0};
    const int evenQ_dy[6] = { 0, -1, -1, -1,  0, +1};
    const int oddQ_dx[6]  = {+1, +1,  0, -1, -1,  0};
    const int oddQ_dy[6]  = {+1,  0, -1,  0, +1, +1};
    
    const int* dx = ((x & 1) == 0) ? evenQ_dx : oddQ_dx;
    const int* dy = ((x & 1) == 0) ? evenQ_dy : oddQ_dy;
    
    for (int i = 0; i < 6; ++i) {
        neighbors.push_back({x + dx[i], y + dy[i]});
    }
    
    return neighbors;
}

nlohmann::json TileInfo::toJson() const {
    nlohmann::json j;
    j["x"] = x;
    j["y"] = y;
    j["terrain"] = terrain;
    j["feature"] = feature;
    j["resource"] = resource;
    j["resourceRevealed"] = resourceRevealed;
    j["improvement"] = improvement;
    j["improvementInProgress"] = improvementInProgress;
    j["turnsToImprovement"] = turnsToImprovement;
    j["owner"] = owner;
    j["workingCity"] = workingCity;
    j["unitIds"] = unitIds;
    j["hasRiver"] = hasRiver;
    j["roadStatus"] = (int)roadStatus;
    j["explored"] = explored;
    return j;
}

std::unique_ptr<TileInfo> TileInfo::fromJson(const nlohmann::json& j) {
    auto tile = std::make_unique<TileInfo>(j["x"], j["y"]);
    tile->terrain = j["terrain"];
    tile->feature = j["feature"];
    tile->resource = j["resource"];
    tile->resourceRevealed = j["resourceRevealed"];
    tile->improvement = j["improvement"];
    tile->improvementInProgress = j.value("improvementInProgress", "");
    tile->turnsToImprovement = j.value("turnsToImprovement", 0);
    tile->owner = j.value("owner", "");
    tile->workingCity = j.value("workingCity", "");
    tile->unitIds = j["unitIds"].get<std::vector<int>>();
    tile->hasRiver = j["hasRiver"];
    tile->roadStatus = (RoadStatus)j.value("roadStatus", 0);
    tile->explored = j.value("explored", false);
    return tile;
}

} // namespace unciv